#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAGameSettings.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHUD.h"
#include "AAPieceYard.h"
#include "AATimeOfDaySubsystem.h"

namespace
{
	const FAAGridBox NightTestInside(FIntVector(-3, -3, 0), FIntVector(3, 3, 4));
	const FAAGridBox NightTestOutside(FIntVector(24, -3, 0), FIntVector(30, 3, 4));

	struct FNightResult
	{
		FString Rows;            // "18:00 in 4.3 out -5.1; ..."
		double EndInside = 0.0;
		double EndOutside = 0.0;
		double EndAmbient = 0.0;
		double PeakInside = -1000.0;
		double EndClock = 0.0;
		int32 EndDay = 0;
		int64 Steps = 0;
		uint64 FramesBehind = 0;
		double SecondsDropped = 0.0;
		int32 Frames = 0;
		double MeanStepMs = 0.0;
	};

	/**
	 * The hut with its stove from 17:00, then 14 game hours at game speed 10 and 60 frames a second,
	 * ticked as the game ticks. The clock counts the sim's steps: on a busy PC it takes more frames, not
	 * fewer steps. Count cap: 14 hours, each at most three times the frames it should take.
	 */
	bool RunNight(FAutomationTestBase& Test, bool bWind, FNightResult& Out)
	{
		AATests::FTestWorld World(false);
		UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
		UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
		UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
		if (!Test.TestNotNull(TEXT("Build subsystem"), Build) || !Test.TestNotNull(TEXT("Heat bridge"), Heat)
			|| !Test.TestNotNull(TEXT("Clock"), Clock) || !Test.TestTrue(TEXT("The heat bridge is ready"), Heat->IsReady()))
		{
			return false;
		}
		Build->SetVisualsEnabled(false);
		Clock->SetGameSpeed(0.0);
		Clock->SetHours(17.0);
		const int32 StartDay = Clock->GetDay();
		Test.TestEqual(TEXT("Hut pieces placed"), FAAPieceYard::PlaceStoveHut(*Build, FIntVector(-4, -4, 0)), 17);
		Heat->SetOutdoorAirFollowsAmbient(bWind);
		Heat->ResetStats();
		const uint64 StepsBefore = Heat->GetStepCount();

		// One game hour is a 24th of a day of DayLengthMinutes real minutes; at speed 10 a tenth of that.
		const double RealSecondsPerHour = UAAGameSettings::Get().DayLengthMinutes * 60.0 / 24.0 / 10.0;
		const int32 FramesPerHour = FMath::RoundToInt32(RealSecondsPerHour * 60.0);
		Clock->SetGameSpeed(10.0);
		constexpr int32 Hours = 14;
		for (int32 Hour = 1; Hour <= Hours; ++Hour)
		{
			for (int32 Frame = 0; Frame < 3 * FramesPerHour && Clock->GetDay() * 24.0 + Clock->GetHours() < StartDay * 24.0 + 17.0 + Hour - 1.0e-6; ++Frame)
			{
				World.Tick(1);
				++Out.Frames;
			}
			const double Inside = Heat->GetMeanAirCelsius(NightTestInside);
			Out.PeakInside = FMath::Max(Out.PeakInside, Inside);
			Out.Rows += FString::Printf(TEXT("%s in %.1f out %.1f; "), *AAAHUD::FormatClock(Clock->GetHours()), Inside, Heat->GetMeanAirCelsius(NightTestOutside));
		}
		Out.EndInside = Heat->GetMeanAirCelsius(NightTestInside);
		Out.EndOutside = Heat->GetMeanAirCelsius(NightTestOutside);
		Out.EndAmbient = Heat->GetAmbientCelsius();
		Out.EndClock = Clock->GetHours();
		Out.EndDay = Clock->GetDay() - StartDay;
		Out.Steps = static_cast<int64>(Heat->GetStepCount() - StepsBefore);
		Out.FramesBehind = Heat->GetStats().FramesBehind;
		Out.SecondsDropped = Heat->GetStats().SimSecondsDropped;
		Out.MeanStepMs = Heat->GetStats().MeanStepMs;
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFirstNightTest, "AboveAmbient.Night.FirstNightAtTenTimesSpeed", AATests::Flags)
bool FAAFirstNightTest::RunTest(const FString& Parameters)
{
	// The sim as it is on main.
	FNightResult AsIs;
	if (!RunNight(*this, false, AsIs))
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("Sim as it is, mean air inside the hut and in the open, C: %s"), *AsIs.Rows));
	AddInfo(FString::Printf(TEXT("Sim as it is: %lld steps in %d frames, behind in %llu (%.1f sim seconds lost), %.3f ms per step; at 07:00 ambient %.1f C, open air %.1f C, inside %.1f C"),
		AsIs.Steps, AsIs.Frames, AsIs.FramesBehind, AsIs.SecondsDropped, AsIs.MeanStepMs, AsIs.EndAmbient, AsIs.EndOutside, AsIs.EndInside));
	TestEqual(TEXT("The clock reads 07:00 the next morning"), AsIs.EndClock, 7.0, 0.01);
	TestEqual(TEXT("...one day on"), AsIs.EndDay, 1);
	// 14 game hours are 1,400 s of sim time at 40 minutes a day: 14,000 steps of 0.1 s, however busy the PC is.
	// The last frame may bring one step more than the hour needs.
	TestTrue(FString::Printf(TEXT("14,000 sim steps, give or take 2 (got %lld)"), AsIs.Steps), FMath::Abs(AsIs.Steps - 14000) <= 2);
	// The PC has the time for ten times the speed: what it can't do is dropped, and that is next to nothing.
	TestTrue(FString::Printf(TEXT("The sim keeps up at ten times speed: %.1f of 1,400 s lost, limit 14"), AsIs.SecondsDropped), AsIs.SecondsDropped < 14.0);
	TestEqual(TEXT("Ambient at 07:00"), AsIs.EndAmbient, UAATimeOfDaySubsystem::AmbientCelsiusAt(7.0), 0.05);
	TestTrue(TEXT("The hut is at least 10 K warmer than the open air in the morning"), AsIs.EndInside > AsIs.EndOutside + 10.0);

	// With the stand-in for wind: the open air follows the clock, and the hut has a colder night.
	FNightResult Wind;
	if (!RunNight(*this, true, Wind))
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("With the stand-in for wind, mean air inside the hut and in the open, C: %s"), *Wind.Rows));
	AddInfo(FString::Printf(TEXT("With the stand-in for wind: %lld steps, behind in %llu frames, %.3f ms per step; at 07:00 ambient %.1f C, open air %.1f C, inside %.1f C (peak %.1f C)"),
		Wind.Steps, Wind.FramesBehind, Wind.MeanStepMs, Wind.EndAmbient, Wind.EndOutside, Wind.EndInside, Wind.PeakInside));
	TestTrue(FString::Printf(TEXT("With wind: the sim keeps up: %.1f of 1,400 s lost, limit 14"), Wind.SecondsDropped), Wind.SecondsDropped < 14.0);
	TestTrue(FString::Printf(TEXT("With wind: the open air is within 2 K of ambient (%.1f against %.1f C)"), Wind.EndOutside, Wind.EndAmbient),
		FMath::Abs(Wind.EndOutside - Wind.EndAmbient) < 2.0);
	TestTrue(TEXT("With wind: the hut is still at least 10 K warmer than the open air"), Wind.EndInside > Wind.EndOutside + 10.0);
	TestTrue(TEXT("With wind: the hut ends the night colder than without"), Wind.EndInside < AsIs.EndInside - 1.0);
	TestTrue(TEXT("With wind: the hut was warmer in the evening than in the morning"), Wind.PeakInside > Wind.EndInside + 1.0);
	return true;
}

#endif
