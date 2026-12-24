#include "AAPerfProbe.h"

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAMachineRenderer.h"
#include "AAPlayerController.h"
#include "AAThermalVisorComponent.h"
#include "AboveAmbient.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "UnrealClient.h"

namespace
{
	/** What the actors that draw the machine models did on the game thread, all together. */
	struct FAAMachineStats
	{
		int32 Machines = 0;
		int32 PartsMoved = 0;    // in the last frame
		double MeanFrameMs = 0.0;

		static FAAMachineStats Read(UWorld* World)
		{
			FAAMachineStats Stats;
			for (TActorIterator<AAAMachineRenderer> It(World); It; ++It)
			{
				Stats.Machines += It->GetMachineCount();
				Stats.PartsMoved += It->GetMovedPartCount();
				Stats.MeanFrameMs += It->GetMeanTickMs();
			}
			return Stats;
		}

		static void Reset(UWorld* World)
		{
			for (TActorIterator<AAAMachineRenderer> It(World); It; ++It)
			{
				It->ResetStats();
			}
		}
	};

	/** One half of the measurement: visor off, or visor on. */
	struct FAAPerfHalf
	{
		TArray<double> FrameMs;
		double GpuMs = 0.0;
		double GameThreadMs = 0.0;
		double RenderThreadMs = 0.0;
		FAAHeatBridgeStats Sim;
		FAAVisorStats Visor;
		FAAMachineStats Machines;

		void AddFrame()
		{
			FrameMs.Add(FApp::GetDeltaTime() * 1000.0);
			GpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
			GameThreadMs += FPlatformTime::ToMilliseconds(GGameThreadTime);
			RenderThreadMs += FPlatformTime::ToMilliseconds(GRenderThreadTime);
		}

		FString ToJson() const
		{
			TArray<double> Sorted = FrameMs;
			Sorted.Sort();
			const int32 Count = FMath::Max(1, Sorted.Num());
			double Sum = 0.0;
			for (const double Value : Sorted)
			{
				Sum += Value;
			}
			auto Percentile = [&Sorted](double P)
			{
				return Sorted.Num() > 0 ? Sorted[FMath::Clamp(FMath::FloorToInt32(P * (Sorted.Num() - 1) + 0.5), 0, Sorted.Num() - 1)] : 0.0;
			};
			return FString::Printf(
				TEXT("{ \"frames\": %d, \"frame_ms_mean\": %.3f, \"frame_ms_p50\": %.3f, \"frame_ms_p99\": %.3f, \"frame_ms_max\": %.3f, ")
				TEXT("\"gpu_ms_mean\": %.3f, \"game_thread_ms_mean\": %.3f, \"render_thread_ms_mean\": %.3f, ")
				TEXT("\"sim_steps\": %llu, \"sim_ms_per_tick_mean\": %.4f, \"sim_ms_per_tick_max\": %.4f, \"sim_frames_behind\": %llu, \"sim_seconds_dropped\": %.2f, ")
				TEXT("\"visor_passes\": %llu, \"visor_last_pass_chunks\": %d, \"visor_last_pass_ms\": %.3f, \"visor_last_pass_frames\": %d, ")
				TEXT("\"visor_frame_ms_mean\": %.4f, \"visor_frame_ms_max\": %.4f, ")
				TEXT("\"machine_frame_ms_mean\": %.4f, \"machine_parts_moved\": %d }"),
				Sorted.Num(), Sum / Count, Percentile(0.5), Percentile(0.99), Sorted.Num() > 0 ? Sorted.Last() : 0.0,
				GpuMs / Count, GameThreadMs / Count, RenderThreadMs / Count,
				Sim.Steps, Sim.MeanStepMs, Sim.MaxStepMs, Sim.FramesBehind, Sim.SimSecondsDropped,
				Visor.Passes, Visor.LastPassChunks, Visor.LastPassMs, Visor.LastPassFrames, Visor.MeanFrameMs, Visor.MaxFrameMs,
				Machines.MeanFrameMs, Machines.PartsMoved);
		}
	};

	enum class EAAPerfPhase : uint8
	{
		NotStarted,
		SettleOff,
		MeasureOff,
		SettleOn,
		MeasureOn,
		Done,
	};

	struct FAAPerfState
	{
		FString OutPath;
		int32 Frames = 300;
		EAAPerfPhase Phase = EAAPerfPhase::NotStarted;
		int32 PhaseFrames = 0;
		bool bVisorWasOn = false;
		FAAPerfHalf Off;
		FAAPerfHalf On;
	};

	TUniquePtr<FAAPerfState> GPerf;

	// Frames to let things settle before each half: after switching the visor the first frames
	// carry the switch itself (and, the first time on this PC, the visor's shader being compiled).
	constexpr int32 SettleFramesOff = 30;
	constexpr int32 SettleFramesOn = 150;
}

bool FAAPerfProbe::IsRequested()
{
	return FCString::Stristr(FCommandLine::Get(), TEXT("AAPerfOut=")) != nullptr;
}

bool FAAPerfProbe::Tick(UWorld* World)
{
	if (!IsRequested() || World == nullptr)
	{
		return true;
	}
	if (!GPerf.IsValid())
	{
		GPerf = MakeUnique<FAAPerfState>();
		FParse::Value(FCommandLine::Get(), TEXT("AAPerfOut="), GPerf->OutPath);
		GPerf->OutPath = FPaths::ConvertRelativePathToFull(GPerf->OutPath);
		FParse::Value(FCommandLine::Get(), TEXT("AAPerfFrames="), GPerf->Frames);
		GPerf->Frames = FMath::Clamp(GPerf->Frames, 30, 5000);
	}
	FAAPerfState& State = *GPerf;
	if (State.Phase == EAAPerfPhase::Done)
	{
		return true;
	}

	AAAPlayerController* Controller = Cast<AAAPlayerController>(World->GetFirstPlayerController());
	UAAThermalVisorComponent* Visor = Controller ? Controller->GetVisor() : nullptr;
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	if (Visor == nullptr || Heat == nullptr)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AAPerf: no player or no heat bridge; nothing measured"));
		State.Phase = EAAPerfPhase::Done;
		return true;
	}

	++State.PhaseFrames;
	switch (State.Phase)
	{
	case EAAPerfPhase::NotStarted:
		State.bVisorWasOn = Visor->IsVisorEnabled();
		Visor->SetVisorEnabled(false);
		State.Phase = EAAPerfPhase::SettleOff;
		State.PhaseFrames = 0;
		break;

	case EAAPerfPhase::SettleOff:
		if (State.PhaseFrames >= SettleFramesOff)
		{
			Heat->ResetStats();
			Visor->ResetStats();
			FAAMachineStats::Reset(World);
			State.Phase = EAAPerfPhase::MeasureOff;
			State.PhaseFrames = 0;
		}
		break;

	case EAAPerfPhase::MeasureOff:
		State.Off.AddFrame();
		if (State.PhaseFrames >= State.Frames)
		{
			State.Off.Sim = Heat->GetStats();
			State.Off.Visor = Visor->GetStats();
			State.Off.Machines = FAAMachineStats::Read(World);
			Visor->SetVisorEnabled(true);
			State.Phase = EAAPerfPhase::SettleOn;
			State.PhaseFrames = 0;
		}
		break;

	case EAAPerfPhase::SettleOn:
		if (State.PhaseFrames >= SettleFramesOn)
		{
			Heat->ResetStats();
			Visor->ResetStats();
			FAAMachineStats::Reset(World);
			State.Phase = EAAPerfPhase::MeasureOn;
			State.PhaseFrames = 0;
		}
		break;

	case EAAPerfPhase::MeasureOn:
		State.On.AddFrame();
		if (State.PhaseFrames >= State.Frames)
		{
			State.On.Sim = Heat->GetStats();
			State.On.Visor = Visor->GetStats();
			State.On.Machines = FAAMachineStats::Read(World);
			Visor->SetVisorEnabled(State.bVisorWasOn);

			const UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
			FIntPoint Size(0, 0);
			if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
			{
				Size = GEngine->GameViewport->Viewport->GetSizeXY();
			}
			const double OffGpu = State.Off.GpuMs / FMath::Max(1, State.Off.FrameMs.Num());
			const double OnGpu = State.On.GpuMs / FMath::Max(1, State.On.FrameMs.Num());
			const FAAHeatBridgeStats Sim = Heat->GetStats();
			const FString Json = FString::Printf(
				TEXT("{\n  \"width\": %d,\n  \"height\": %d,\n  \"pieces\": %d,\n  \"sim_chunks\": %d,\n  \"sim_chunks_awake\": %d,\n  \"sim_machines\": %d,\n  \"machine_models\": %d,\n")
				TEXT("  \"visor_gpu_ms\": %.3f,\n  \"visor_off\": %s,\n  \"visor_on\": %s\n}\n"),
				Size.X, Size.Y, Build ? Build->GetPieces().Num() : 0, Sim.Chunks, Sim.ChunksAwake, Sim.Machines, State.On.Machines.Machines,
				OnGpu - OffGpu, *State.Off.ToJson(), *State.On.ToJson());
			if (FFileHelper::SaveStringToFile(Json, *State.OutPath))
			{
				UE_LOG(LogAboveAmbient, Display, TEXT("AAPerf: OK wrote %s"), *State.OutPath);
			}
			else
			{
				UE_LOG(LogAboveAmbient, Error, TEXT("AAPerf: could not write %s"), *State.OutPath);
			}
			State.Phase = EAAPerfPhase::Done;
			return true;
		}
		break;

	default:
		break;
	}
	return false;
}
