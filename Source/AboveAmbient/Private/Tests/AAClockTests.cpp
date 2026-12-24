#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AAEnvironment.h"
#include "AAGameSettings.h"
#include "AAHeatBridgeSubsystem.h"
#include "AATimeOfDaySubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Math/RandomStream.h"

// The clock counts the sim's steps and nothing else (spec 004, B3).

namespace
{
	/** The clock in hours since midnight before the first day. */
	double ClockTotal(const UAATimeOfDaySubsystem* Clock)
	{
		return Clock->GetDay() * 24.0 + Clock->GetHours();
	}

	/** Sets the sim's time budget per frame for one test. */
	struct FBudget
	{
		explicit FBudget(float Ms) : Was(UAAGameSettings::Get().SimBudgetMsPerFrame) { GetMutableDefault<UAAGameSettings>()->SimBudgetMsPerFrame = Ms; }
		~FBudget() { GetMutableDefault<UAAGameSettings>()->SimBudgetMsPerFrame = Was; }
		float Was;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAClockFollowsSimTest, "AboveAmbient.TimeOfDay.ClockCountsTheSimsSteps", AATests::Flags)
bool FAAClockFollowsSimTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (!TestNotNull(TEXT("Heat bridge"), Heat) || !TestNotNull(TEXT("Clock"), Clock) || !TestTrue(TEXT("Ready"), Heat->IsReady()))
	{
		return false;
	}
	TestTrue(TEXT("The sim drives the clock"), Clock->IsDrivenBySim());
	// One second of the sim is one real second at normal speed and 36 seconds of the clock.
	TestEqual(TEXT("36 clock seconds in a second of the sim"), UAATimeOfDaySubsystem::ClockSecondsPerSimSecond(), 36.0, 1.0e-9);
	const double HoursPerStep = Heat->GetStepSeconds() * 36.0 / 3600.0;

	// Whoever listens to a step reads a clock that has moved on already.
	const double Start = 23.6;  // over midnight on the way
	Clock->SetHours(Start);
	int32 Heard = 0;
	int32 HeardWrong = 0;
	const FDelegateHandle Handle = Heat->OnSimStepped.AddLambda([&](double Dt)
	{
		++Heard;
		HeardWrong += FMath::Abs(ClockTotal(Clock) - (Start + Heard * HoursPerStep)) > 1.0e-9 || FMath::Abs(Dt - Heat->GetStepSeconds()) > 1.0e-9 ? 1 : 0;
	});

	// Speeds and frame lengths as they come, the F key among them (8 x).
	FRandomStream Random(4711);
	const uint64 StepsBefore = Heat->GetStepCount();
	const double Speeds[] = { 1.0, 8.0, 1.0, 10.0, 0.0, 8.0 };
	double Asked = 0.0;
	double Drawn = Start;
	int32 Wrong = 0;
	int32 Jerks = 0;
	for (const double Speed : Speeds)
	{
		Clock->SetGameSpeed(Speed);
		for (int32 Frame = 0; Frame < 200; ++Frame)
		{
			const float Seconds = Random.FRandRange(1.0f / 240.0f, 1.0f / 25.0f);
			World.Tick(1, Seconds);
			Asked += Seconds * Speed;
			const double Steps = static_cast<double>(Heat->GetStepCount() - StepsBefore);
			Wrong += FMath::Abs(ClockTotal(Clock) - (Start + Steps * HoursPerStep)) > 1.0e-9 ? 1 : 0;
			// The drawn time is the clock's plus a part of one step, and it never goes back or stands still while time runs.
			double Ahead = Clock->GetDrawnHours() - Clock->GetHours();
			Ahead += Ahead < -12.0 ? 24.0 : 0.0;
			Wrong += Ahead < 0.0 || Ahead > HoursPerStep + 1.0e-9 ? 1 : 0;
			const double Now = ClockTotal(Clock) + Ahead;
			Jerks += Now < Drawn - 1.0e-9 || (Speed > 0.0 && Now <= Drawn) ? 1 : 0;
			Drawn = Now;
		}
	}
	const FAAHeatBridgeStats Stats = Heat->GetStats();
	TestEqual(TEXT("frames in which clock and sim were apart"), Wrong, 0);
	TestEqual(TEXT("frames in which the drawn time did not go on"), Jerks, 0);
	TestEqual(TEXT("steps at which a listener read the wrong time"), HeardWrong, 0);
	TestEqual(TEXT("every step was heard"), static_cast<uint64>(Heard), Heat->GetStepCount() - StepsBefore);
	TestEqual(TEXT("one midnight has passed"), Clock->GetDay(), 1);
	// Nothing is lost on the way: what was asked for is what was drawn, less what the PC could not do.
	TestEqual(FString::Printf(TEXT("%.1f s asked for, %.1f s dropped"), Asked, Stats.SimSecondsDropped), (Drawn - Start) * 100.0 + Stats.SimSecondsDropped, Asked, 1.0e-3);
	Heat->OnSimStepped.Remove(Handle);

	// Paused, both stand still. Steps taken for a test may leave the clock where it is, or take it along.
	Clock->SetGameSpeed(1.0);
	const double Before = ClockTotal(Clock);
	Heat->SetPaused(true);
	World.Tick(60);
	TestEqual(TEXT("paused: the clock stands"), ClockTotal(Clock), Before);
	TestEqual(TEXT("steps ahead without the clock"), Heat->AdvanceSim(10.0, false), 100);
	TestEqual(TEXT("the clock stands"), ClockTotal(Clock), Before);
	TestEqual(TEXT("steps ahead with the clock"), Heat->AdvanceSim(10.0, true), 100);
	TestEqual(TEXT("the clock went along"), ClockTotal(Clock), Before + 0.1, 1.0e-9);

	// Without a sim the clock runs by itself, and only then.
	Clock->SetDrivenBySim(false);
	const double Alone = ClockTotal(Clock);
	World.Tick(60);
	TestEqual(TEXT("without a sim: a second of frames is 0.01 h"), ClockTotal(Clock), Alone + 0.01, 1.0e-6);
	TestEqual(TEXT("and is drawn as it is"), Clock->GetDrawnHours(), Clock->GetHours());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAClockSlowsTest, "AboveAmbient.TimeOfDay.ClockAndSimSlowDownTogether", AATests::Flags)
bool FAAClockSlowsTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (!TestNotNull(TEXT("Heat bridge"), Heat) || !TestNotNull(TEXT("Clock"), Clock) || !TestTrue(TEXT("Ready"), Heat->IsReady()))
	{
		return false;
	}
	// A PC that manages one step a frame, asked for eight times the speed at 10 frames a second: 8 steps a frame.
	const FBudget Budget(0.0f);
	const double HoursPerStep = Heat->GetStepSeconds() * 36.0 / 3600.0;
	const double Start = ClockTotal(Clock);
	Clock->SetGameSpeed(8.0);
	Heat->ResetStats();
	const uint64 StepsBefore = Heat->GetStepCount();
	double Drawn = Clock->GetDrawnHours();
	for (int32 Frame = 1; Frame <= 100; ++Frame)
	{
		World.Tick(1, 0.1f);
		const double Steps = static_cast<double>(Heat->GetStepCount() - StepsBefore);
		if (FMath::Abs(ClockTotal(Clock) - (Start + Steps * HoursPerStep)) > 1.0e-9 || Steps != Frame)
		{
			AddError(FString::Printf(TEXT("frame %d: %.0f steps, the clock went %.5f h"), Frame, Steps, ClockTotal(Clock) - Start));
			break;
		}
		TestTrue(TEXT("The sun still goes on, never back"), Clock->GetDrawnHours() > Drawn);
		Drawn = Clock->GetDrawnHours();
	}
	TestEqual(TEXT("What was not done is counted: 70 of 80 s"), Heat->GetStats().SimSecondsDropped, 70.0, 0.2);

	// Time to spare again: the lost time is not made up for.
	Clock->SetGameSpeed(1.0);
	const uint64 StepsThen = Heat->GetStepCount();
	const double Then = ClockTotal(Clock);
	World.Tick(60);
	TestTrue(TEXT("A second at normal speed is ten steps, give or take one"), FMath::Abs(static_cast<int32>(Heat->GetStepCount() - StepsThen) - 10) <= 1);
	TestEqual(TEXT("And 36 s on the clock, give or take a step"), ClockTotal(Clock) - Then, 0.01, HoursPerStep + 1.0e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASunMovesSmoothlyTest, "AboveAmbient.TimeOfDay.TheSunMovesSmoothly", AATests::Flags)
bool FAASunMovesSmoothlyTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	AAAEnvironment* Environment = World->SpawnActor<AAAEnvironment>();
	if (!TestNotNull(TEXT("Clock"), Clock) || !TestNotNull(TEXT("Environment"), Environment))
	{
		return false;
	}
	// At 120 pictures a second the sun turns a little in every one, not ten times a second.
	Clock->SetHours(10.0);
	World.Tick(5, 1.0f / 120.0f);
	int32 Still = 0;
	double Largest = 0.0;
	double Smallest = 1000.0;
	FVector Last = Environment->GetSun()->GetForwardVector();
	for (int32 Frame = 0; Frame < 240; ++Frame)
	{
		World.Tick(1, 1.0f / 120.0f);
		const FVector Now = Environment->GetSun()->GetForwardVector();
		const double Degrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Now | Last, -1.0, 1.0)));
		const double Turned = FMath::Max(Degrees, (Now - Last).Size() * 180.0 / UE_DOUBLE_PI);
		Still += Now == Last ? 1 : 0;
		Largest = FMath::Max(Largest, Turned);
		Smallest = FMath::Min(Smallest, Turned);
		Last = Now;
	}
	TestEqual(TEXT("pictures in which the sun stood still"), Still, 0);
	TestTrue(FString::Printf(TEXT("it turns evenly: %.6f to %.6f degrees a picture"), Smallest, Largest), Largest < Smallest * 1.5);
	return true;
}

#endif
