#include "AAFirstNight.h"

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHUD.h"
#include "AAPieceYard.h"
#include "AAPlayerController.h"
#include "AAThermalVisorComponent.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	// The hut with a stove that is built for this run, 8 m east of the field station: its air, its stove,
	// and open air well away from it.
	const FIntVector NightHutOrigin(8, -4, 0);
	const FAAGridBox NightHutInside(NightHutOrigin + FIntVector(1, 1, 0), NightHutOrigin + FIntVector(7, 7, 4));
	const FIntVector NightStoveCell(NightHutOrigin + FIntVector(5, 2, 0));
	const FAAGridBox NightOutside(FIntVector(36, -3, 0), FIntVector(42, 3, 4));

	struct FAANightRow
	{
		double ClockHours = 0.0;
		double AmbientC = 0.0;
		double OutsideC = 0.0;
		double InsideMeanC = 0.0;
		double InsideMinC = 0.0;
		double InsideMaxC = 0.0;
		double StoveC = 0.0;
		uint64 SimSteps = 0;
		FString File;
	};

	enum class EAANightPhase : uint8
	{
		NotStarted,
		Settle,       // a few frames standing still, so the picture shows the row's temperatures
		WaitPicture,
		Run,
		Done,
	};

	struct FAANightState
	{
		FString OutDir;
		double StartHour = 17.0;
		int32 Hours = 14;
		double Speed = 10.0;

		EAANightPhase Phase = EAANightPhase::NotStarted;
		int32 SettleFrames = 0;
		bool bPicturePending = false;
		bool bFailed = false;
		FString PendingFile;
		FDelegateHandle CapturedHandle;

		double LastClockHours = 0.0;
		double HoursRun = 0.0;
		uint64 StepsAtStart = 0;
		double RealStart = 0.0;
		double RealRunning = 0.0;   // real seconds with the clock running, pictures left out
		double RunStarted = 0.0;
		TArray<FAANightRow> Rows;
	};

	TUniquePtr<FAANightState> GNight;

	constexpr int32 NightSettleFrames = 4;

	void OnNightPicture(int32 Width, int32 Height, const TArray<FColor>& Colors)
	{
		if (!GNight.IsValid() || !GNight->bPicturePending)
		{
			return;
		}
		FAANightState& State = *GNight;
		State.bPicturePending = false;
		UGameViewportClient::OnScreenshotCaptured().Remove(State.CapturedHandle);
		State.CapturedHandle.Reset();

		TArray64<uint8> Png;
		if (Width > 0 && Height > 0 && Colors.Num() == Width * Height)
		{
			FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Colors.GetData(), Colors.Num()), Png);
		}
		if (Png.Num() == 0 || !FFileHelper::SaveArrayToFile(Png, *State.PendingFile))
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AANight: could not write %s"), *State.PendingFile);
			State.bFailed = true;
		}
	}

	/** Reads the temperatures of this moment into a new row. */
	void AddRow(FAANightState& State, const UAAHeatBridgeSubsystem* Heat, const UAATimeOfDaySubsystem* Clock)
	{
		FAANightRow Row;
		Row.ClockHours = Clock->GetHours();
		// The clock's own value: the sim only takes it over at its next step.
		Row.AmbientC = Clock->GetAmbientKelvin() - 273.15;
		Row.OutsideC = Heat->GetMeanAirCelsius(NightOutside);
		Row.InsideMeanC = Heat->GetMeanAirCelsius(NightHutInside);
		Row.InsideMinC = TNumericLimits<double>::Max();
		Row.InsideMaxC = TNumericLimits<double>::Lowest();
		for (int32 Z = NightHutInside.Min.Z; Z < NightHutInside.Max.Z; ++Z)
		{
			for (int32 Y = NightHutInside.Min.Y; Y < NightHutInside.Max.Y; ++Y)
			{
				for (int32 X = NightHutInside.Min.X; X < NightHutInside.Max.X; ++X)
				{
					const FIntVector Cell(X, Y, Z);
					if (Heat->IsAirCell(Cell))
					{
						const double Celsius = Heat->GetCellCelsius(Cell);
						Row.InsideMinC = FMath::Min(Row.InsideMinC, Celsius);
						Row.InsideMaxC = FMath::Max(Row.InsideMaxC, Celsius);
					}
				}
			}
		}
		Row.StoveC = Heat->GetCellCelsius(NightStoveCell);
		Row.SimSteps = Heat->GetStepCount() - State.StepsAtStart;
		Row.File = FString::Printf(TEXT("night-%02d.png"), State.Rows.Num());
		State.Rows.Add(Row);
		UE_LOG(LogAboveAmbient, Display, TEXT("AANight: %s ambient %.1f C, outside %.1f C, inside %.1f C (%.1f to %.1f), stove %.0f C"),
			*AAAHUD::FormatClock(Row.ClockHours), Row.AmbientC, Row.OutsideC, Row.InsideMeanC, Row.InsideMinC, Row.InsideMaxC, Row.StoveC);
	}

	void WriteJson(const FAANightState& State, const FAAHeatBridgeStats& Sim, int32 Pieces)
	{
		FString Json = TEXT("{\n");
		Json += FString::Printf(TEXT("  \"start_hour\": %.3f,\n  \"hours\": %d,\n  \"game_speed\": %.1f,\n  \"pieces\": %d,\n"), State.StartHour, State.Hours, State.Speed, Pieces);
		Json += FString::Printf(TEXT("  \"real_seconds_running\": %.2f,\n  \"real_seconds_total\": %.2f,\n"), State.RealRunning, FPlatformTime::Seconds() - State.RealStart);
		Json += FString::Printf(TEXT("  \"sim_steps\": %llu,\n  \"sim_ms_per_tick_mean\": %.4f,\n  \"sim_ms_per_tick_max\": %.4f,\n  \"sim_frames\": %llu,\n  \"sim_frames_behind\": %llu,\n  \"sim_seconds_dropped\": %.2f,\n"),
			Sim.Steps, Sim.MeanStepMs, Sim.MaxStepMs, Sim.Frames, Sim.FramesBehind, Sim.SimSecondsDropped);
		Json += TEXT("  \"rows\": [");
		for (int32 Index = 0; Index < State.Rows.Num(); ++Index)
		{
			const FAANightRow& Row = State.Rows[Index];
			Json += FString::Printf(
				TEXT("%s\n    { \"clock\": \"%s\", \"clock_hours\": %.4f, \"ambient_c\": %.2f, \"outside_c\": %.2f, \"inside_mean_c\": %.2f, \"inside_min_c\": %.2f, \"inside_max_c\": %.2f, \"stove_c\": %.1f, \"sim_steps\": %llu, \"file\": \"%s\" }"),
				Index == 0 ? TEXT("") : TEXT(","), *AAAHUD::FormatClock(Row.ClockHours), Row.ClockHours, Row.AmbientC, Row.OutsideC,
				Row.InsideMeanC, Row.InsideMinC, Row.InsideMaxC, Row.StoveC, Row.SimSteps, *Row.File);
		}
		Json += TEXT("\n  ]\n}\n");
		const FString Path = FPaths::Combine(State.OutDir, TEXT("night.json"));
		if (FFileHelper::SaveStringToFile(Json, *Path))
		{
			UE_LOG(LogAboveAmbient, Display, TEXT("AANight: OK wrote %s"), *Path);
		}
		else
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AANight: could not write %s"), *Path);
		}
	}
}

bool FAAFirstNight::IsRequested()
{
	return FCString::Stristr(FCommandLine::Get(), TEXT("AANightOut=")) != nullptr;
}

bool FAAFirstNight::Tick(UWorld* World)
{
	if (!IsRequested() || World == nullptr)
	{
		return true;
	}
	if (!GNight.IsValid())
	{
		GNight = MakeUnique<FAANightState>();
		FParse::Value(FCommandLine::Get(), TEXT("AANightOut="), GNight->OutDir);
		GNight->OutDir = FPaths::ConvertRelativePathToFull(GNight->OutDir);
		FParse::Value(FCommandLine::Get(), TEXT("AANightStart="), GNight->StartHour);
		FParse::Value(FCommandLine::Get(), TEXT("AANightHours="), GNight->Hours);
		FParse::Value(FCommandLine::Get(), TEXT("AANightSpeed="), GNight->Speed);
		GNight->StartHour = FMath::Clamp(GNight->StartHour, 0.0, 23.999);
		GNight->Hours = FMath::Clamp(GNight->Hours, 1, 24);
		GNight->Speed = FMath::Clamp(GNight->Speed, 1.0, 100.0);
	}
	FAANightState& State = *GNight;
	if (State.Phase == EAANightPhase::Done)
	{
		return true;
	}

	AAAPlayerController* Controller = Cast<AAAPlayerController>(World->GetFirstPlayerController());
	UAAThermalVisorComponent* Visor = Controller ? Controller->GetVisor() : nullptr;
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (Visor == nullptr || Heat == nullptr || Clock == nullptr || !Heat->IsReady() || State.bFailed)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AANight: FAILED (no player, no heat bridge, or a picture could not be written)"));
		State.Phase = EAANightPhase::Done;
		return true;
	}

	switch (State.Phase)
	{
	case EAANightPhase::NotStarted:
		IFileManager::Get().MakeDirectory(*State.OutDir, true);
		if (UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>())
		{
			FAAPieceYard::PlaceStoveHut(*Build, NightHutOrigin);
		}
		Clock->SetGameSpeed(0.0);
		Clock->SetHours(State.StartHour);
		Visor->SetVisorEnabled(true);
		Heat->ResetStats();
		State.StepsAtStart = Heat->GetStepCount();
		State.LastClockHours = Clock->GetHours();
		State.RealStart = FPlatformTime::Seconds();
		AddRow(State, Heat, Clock);
		State.Phase = EAANightPhase::Settle;
		State.SettleFrames = 0;
		break;

	case EAANightPhase::Settle:
		// The clock stands still. Bring the visor's texture up to date, give the renderer a few frames
		// (the sun has moved), then take the picture.
		Visor->UpdateTextureNow();
		if (++State.SettleFrames >= NightSettleFrames)
		{
			State.PendingFile = FPaths::Combine(State.OutDir, State.Rows.Last().File);
			State.bPicturePending = true;
			State.SettleFrames = NightSettleFrames;
			State.CapturedHandle = UGameViewportClient::OnScreenshotCaptured().AddStatic(&OnNightPicture);
			FScreenshotRequest::RequestScreenshot(State.PendingFile, /*bInShowUI*/ false, /*bAddFilenameSuffix*/ false);
			State.Phase = EAANightPhase::WaitPicture;
		}
		break;

	case EAANightPhase::WaitPicture:
		// Writing the picture makes one long frame. Let two frames pass before the clock runs again, so
		// that frame is not counted as game time (at ten times speed it would be a second of sim time).
		if (!State.bPicturePending && ++State.SettleFrames >= NightSettleFrames + 2)
		{
			if (State.Rows.Num() > State.Hours)
			{
				const UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
				WriteJson(State, Heat->GetStats(), Build ? Build->GetPieces().Num() : 0);
				State.Phase = EAANightPhase::Done;
				return true;
			}
			Clock->SetGameSpeed(State.Speed);
			State.RunStarted = FPlatformTime::Seconds();
			State.LastClockHours = Clock->GetHours();
			State.Phase = EAANightPhase::Run;
		}
		break;

	case EAANightPhase::Run:
	{
		// Clock hours passed since the last frame, across midnight.
		const double Now = Clock->GetHours();
		double Passed = Now - State.LastClockHours;
		if (Passed < 0.0)
		{
			Passed += 24.0;
		}
		State.LastClockHours = Now;
		State.HoursRun += Passed;
		if (State.HoursRun >= static_cast<double>(State.Rows.Num()))
		{
			Clock->SetGameSpeed(0.0);
			State.RealRunning += FPlatformTime::Seconds() - State.RunStarted;
			AddRow(State, Heat, Clock);
			State.Phase = EAANightPhase::Settle;
			State.SettleFrames = 0;
		}
		break;
	}

	default:
		break;
	}
	return false;
}
