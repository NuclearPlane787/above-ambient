#include "AACaptureRunner.h"

#include "AAContentProbe.h"
#include "AAEvenings.h"
#include "AAHands.h"
#include "AAHarnessScenario.h"
#include "AAInputProbe.h"
#include "AAPerfProbe.h"
#include "AboveAmbient.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#if WITH_EDITOR
#include "HAL/PlatformProcess.h"
#include "ShaderCompiler.h"
#endif

namespace
{
	struct FAACaptureState
	{
		FString OutPath;
		int32 WarmupFrames = 90;
		int32 MaxFrames = 3000;
		double MaxSeconds = 120.0;

		int32 FramesSeen = 0;
		double StartSeconds = 0.0;
		bool bRequested = false;
		bool bFinished = false;
		bool bScenarioApplied = false;

		FTSTicker::FDelegateHandle TickHandle;
		FDelegateHandle CapturedHandle;
	};

	TUniquePtr<FAACaptureState> GCapture;

	void Finish(bool bSuccess, const FString& Message)
	{
		if (!GCapture.IsValid() || GCapture->bFinished)
		{
			return;
		}
		GCapture->bFinished = true;

		if (bSuccess)
		{
			UE_LOG(LogAboveAmbient, Display, TEXT("AACapture: OK %s"), *Message);
		}
		else
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AACapture: FAILED %s"), *Message);
		}
		FPlatformMisc::RequestExitWithStatus(false, bSuccess ? 0 : 1);
	}

	void OnCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors)
	{
		if (!GCapture.IsValid() || GCapture->bFinished)
		{
			return;
		}
		if (Width <= 0 || Height <= 0 || Colors.Num() != Width * Height)
		{
			Finish(false, FString::Printf(TEXT("bad frame %dx%d with %d pixels"), Width, Height, Colors.Num()));
			return;
		}

		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Colors.GetData(), Colors.Num()), Png);

		IFileManager::Get().MakeDirectory(*FPaths::GetPath(GCapture->OutPath), true);
		if (Png.Num() == 0 || !FFileHelper::SaveArrayToFile(Png, *GCapture->OutPath))
		{
			Finish(false, FString::Printf(TEXT("could not write %s"), *GCapture->OutPath));
			return;
		}

		Finish(true, FString::Printf(TEXT("%dx%d, %lld bytes, frame %d -> %s"),
			Width, Height, static_cast<int64>(Png.Num()), GCapture->FramesSeen, *GCapture->OutPath));
	}

	bool Tick(float /*DeltaSeconds*/)
	{
		if (!GCapture.IsValid() || GCapture->bFinished)
		{
			return false;
		}
		FAACaptureState& State = *GCapture;

		const double Elapsed = FPlatformTime::Seconds() - State.StartSeconds;
		if (Elapsed > State.MaxSeconds)
		{
			Finish(false, FString::Printf(TEXT("no frame captured after %.0f s"), Elapsed));
			return false;
		}

		// Count only frames where a game world is up and rendering into a viewport.
		UGameViewportClient* ViewportClient = GEngine ? GEngine->GameViewport.Get() : nullptr;
		UWorld* World = ViewportClient ? ViewportClient->GetWorld() : nullptr;
		if (ViewportClient == nullptr || ViewportClient->Viewport == nullptr || World == nullptr || !World->HasBegunPlay())
		{
			return true;
		}

		++State.FramesSeen;
		if (State.FramesSeen == 3)
		{
			// The game thread is at most a frame ahead, so the first picture has been drawn by now. The harness
			// reads the time of this line: from there back to the start of the process is the start-up time.
			UE_LOG(LogAboveAmbient, Display, TEXT("AACapture: first picture"));
		}

		// Scene set-up from the command line (-AAView and friends), once the player is in the world.
		if (!State.bScenarioApplied && State.FramesSeen >= 5)
		{
			const APlayerController* Controller = World->GetFirstPlayerController();
			if (Controller && Controller->GetPawn())
			{
				State.bScenarioApplied = true;
				FAAHarnessScenario::Apply(World);
			}
		}
		if (State.FramesSeen > State.MaxFrames)
		{
			Finish(false, FString::Printf(TEXT("no frame captured after %d frames"), State.FramesSeen));
			return false;
		}

#if WITH_EDITOR
		// A material that was made anew is compiled while the game runs, and drawn with the default material until
		// then. A picture taken too early shows that, and the next one again: the work is lost with the process.
		if (!State.bRequested && State.FramesSeen >= State.WarmupFrames && GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
		{
			State.WarmupFrames = State.FramesSeen + 10;
			FPlatformProcess::Sleep(0.05f);
			return true;
		}
#endif

		if (!State.bRequested && State.FramesSeen >= State.WarmupFrames)
		{
			// Measurements asked for with -AAPerfOut run first; the picture is taken when they are done.
			if (!FAAInputProbe::Tick(World))
			{
				return true;
			}
			if (!FAAPerfProbe::Tick(World))
			{
				return true;
			}
			FAAContentProbe::RunIfRequested();
			State.bRequested = true;
			State.CapturedHandle = UGameViewportClient::OnScreenshotCaptured().AddStatic(&OnCaptured);
			// The file name is unused (the delegate above receives the pixels) but must not be empty.
			FScreenshotRequest::RequestScreenshot(State.OutPath, /*bInShowUI*/ false, /*bAddFilenameSuffix*/ false);
		}
		return true;
	}
}

void FAACaptureRunner::StartIfRequested()
{
	FAAHands::StartIfRequested();    // a player from outside: -AAHands=<folder>
	FAAEvening::StartIfRequested();  // a scripted one: -AAEveningOut=<json>
	FString OutPath;
	if (!FParse::Value(FCommandLine::Get(), TEXT("AACapture="), OutPath) || OutPath.IsEmpty())
	{
		return;
	}
	if (IsRunningCommandlet() || GIsEditor || !FApp::CanEverRender())
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AACapture: needs a rendering game process (-game, no -nullrhi)."));
		FPlatformMisc::RequestExitWithStatus(false, 1);
		return;
	}

	GCapture = MakeUnique<FAACaptureState>();
	GCapture->OutPath = FPaths::ConvertRelativePathToFull(OutPath);
	FParse::Value(FCommandLine::Get(), TEXT("AACaptureWarmupFrames="), GCapture->WarmupFrames);
	FParse::Value(FCommandLine::Get(), TEXT("AACaptureMaxFrames="), GCapture->MaxFrames);
	FParse::Value(FCommandLine::Get(), TEXT("AACaptureMaxSeconds="), GCapture->MaxSeconds);
	GCapture->WarmupFrames = FMath::Clamp(GCapture->WarmupFrames, 1, 100000);
	GCapture->MaxFrames = FMath::Clamp(GCapture->MaxFrames, GCapture->WarmupFrames + 1, 200000);
	GCapture->MaxSeconds = FMath::Clamp(GCapture->MaxSeconds, 1.0, 3600.0);
	GCapture->StartSeconds = FPlatformTime::Seconds();

	UE_LOG(LogAboveAmbient, Display, TEXT("AACapture: will capture after %d frames (caps: %d frames, %.0f s) to %s"),
		GCapture->WarmupFrames, GCapture->MaxFrames, GCapture->MaxSeconds, *GCapture->OutPath);

	GCapture->TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
}

void FAACaptureRunner::Stop()
{
	if (!GCapture.IsValid())
	{
		return;
	}
	FTSTicker::GetCoreTicker().RemoveTicker(GCapture->TickHandle);
	if (GCapture->CapturedHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(GCapture->CapturedHandle);
	}
	GCapture.Reset();
}
