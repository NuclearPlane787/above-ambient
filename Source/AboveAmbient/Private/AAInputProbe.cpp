#include "AAInputProbe.h"

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAGameUserSettings.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AAThermalVisorComponent.h"
#include "AboveAmbient.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	enum class EAAInputStep : uint8
	{
		NotStarted,
		HoldW,
		RestAfterW,
		Mouse,
		Tap2Down,
		Tap2Up,
		TapQDown,
		TapQUp,
		TapVDown,
		TapVUp,
		TapVAgainDown,
		TapVAgainUp,
		Jump,
		Building,
		Done,
	};

	struct FAAInputState
	{
		FString OutPath;
		EAAInputStep Step = EAAInputStep::NotStarted;
		double StepStarted = 0.0;
		double SequenceStarted = 0.0;
		int32 StepFrames = 0;

		FVector StartLocation = FVector::ZeroVector;
		FVector StartForward = FVector::ForwardVector;
		FRotator StartView = FRotator::ZeroRotator;
		bool bVisorAtStart = false;
		double FloorZ = 0.0;

		// The frame-rate limit in force, and the frames a second while W is held.
		float FrameRateLimit = 0.0f;
		double FramesPerSecond = 0.0;

		double WForwardCm = 0.0;
		double WSidewaysCm = 0.0;
		double DriftAfterReleaseCm = 0.0;
		double YawDegrees = 0.0;
		double PitchDegrees = 0.0;
		int32 SlotAfter2 = -1;
		int32 SlotAfterQ = -1;
		bool bVisorAfterV = false;
		bool bVisorAfterSecondV = false;
		double JumpCm = 0.0;

		// The second half: building, the door and saving, as a list of key presses with frames to wait.
		struct FAction
		{
			TFunction<void()> Do;
			int32 WaitFrames = 3;
		};
		TArray<FAction> Actions;
		int32 ActionIndex = 0;
		int32 ActionWait = 0;
		int32 PiecesAtStart = 0;
		bool bStoveFits = false;
		int32 PiecesAfterPlace = 0;
		int32 PiecesAfterRemove = 0;
		bool bDoorAtStart = false;
		bool bDoorAfterE = false;
		bool bDoorAfterSecondE = false;
		bool bSaveFileWritten = false;
		int32 PiecesBeforeLoad = 0;
		int32 PiecesAfterLoad = 0;
		FString SaveNotice;
		FString LoadNotice;
		int32 ViewModeAtStart = -1;
		int32 ViewModeAtEnd = -1;
	};

	TUniquePtr<FAAInputState> GInputProbe;

	constexpr double InputProbeMaxSeconds = 10.0;
	constexpr int32 InputProbeMouseFrames = 20;

	void Send(AAAPlayerController* Controller, const FKey& Key, EInputEvent Event, float Amount)
	{
		Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, Event, Amount));
	}

	void Next(FAAInputState& State, EAAInputStep Step)
	{
		State.Step = Step;
		State.StepStarted = FPlatformTime::Seconds();
		State.StepFrames = 0;
	}

	/** The game viewport's view mode (lit, unlit, ...): the engine's own debug keys change it. */
	int32 CurrentViewMode()
	{
		return GEngine && GEngine->GameViewport ? GEngine->GameViewport->ViewModeIndex : -1;
	}

	void Finish(FAAInputState& State, const TCHAR* Problem)
	{
		State.ViewModeAtEnd = CurrentViewMode();
		// The limit of the settings must be the one that the engine keeps to.
		UAAGameUserSettings* Settings = GEngine ? Cast<UAAGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
		State.FrameRateLimit = GEngine ? GEngine->GetMaxFPS() : 0.0f;
		const bool bLimitOk = Settings && State.FrameRateLimit == Settings->GetEffectiveFrameRateLimit()
			&& (State.FrameRateLimit <= 0.0f || State.FramesPerSecond < State.FrameRateLimit * 1.05);
		if (Problem == nullptr && !bLimitOk)
		{
			Problem = TEXT("the frame-rate limit of the settings does not hold");
		}
		const bool bOk = Problem == nullptr
			&& State.WForwardCm > 150.0 && FMath::Abs(State.WSidewaysCm) < 20.0 && State.DriftAfterReleaseCm < 5.0
			&& State.YawDegrees > 2.0 && State.PitchDegrees > 1.0
			&& State.SlotAfter2 == 2 && State.SlotAfterQ == 0
			&& State.bVisorAfterV != State.bVisorAtStart && State.bVisorAfterSecondV == State.bVisorAtStart
			&& State.JumpCm > 50.0
			&& State.bStoveFits && State.PiecesAfterPlace == State.PiecesAtStart + 1 && State.PiecesAfterRemove == State.PiecesAtStart
			&& State.bDoorAfterE != State.bDoorAtStart && State.bDoorAfterSecondE == State.bDoorAtStart
			&& State.bSaveFileWritten && State.PiecesBeforeLoad == State.PiecesAtStart + 1 && State.PiecesAfterLoad == State.PiecesAtStart
			// No key of the game may also be one of the engine's debug keys (F5 would switch the view mode).
			&& State.ViewModeAtEnd == State.ViewModeAtStart;
		const FString Json = FString::Printf(
			TEXT("{\n  \"ok\": %s,\n  \"problem\": \"%s\",\n  \"frame_rate_limit\": %.1f,\n  \"frames_per_second\": %.1f,\n  \"w_forward_cm\": %.1f,\n  \"w_sideways_cm\": %.1f,\n  \"drift_after_release_cm\": %.1f,\n")
			TEXT("  \"mouse_counts_right\": %d,\n  \"mouse_counts_forward\": %d,\n  \"yaw_degrees\": %.2f,\n  \"pitch_degrees\": %.2f,\n")
			TEXT("  \"slot_after_2\": %d,\n  \"slot_after_q\": %d,\n  \"visor_at_start\": %s,\n  \"visor_after_v\": %s,\n  \"visor_after_second_v\": %s,\n  \"jump_cm\": %.1f,\n")
			TEXT("  \"pieces_at_start\": %d,\n  \"stove_fits\": %s,\n  \"pieces_after_5_and_click\": %d,\n  \"pieces_after_7_and_click\": %d,\n")
			TEXT("  \"door_open_at_start\": %s,\n  \"door_open_after_e\": %s,\n  \"door_open_after_second_e\": %s,\n")
			TEXT("  \"save_file_written\": %s,\n  \"save_notice\": \"%s\",\n  \"pieces_before_load\": %d,\n  \"pieces_after_load\": %d,\n  \"load_notice\": \"%s\",\n  \"view_mode_at_start\": %d,\n  \"view_mode_at_end\": %d\n}\n"),
			bOk ? TEXT("true") : TEXT("false"), Problem ? Problem : TEXT(""), State.FrameRateLimit, State.FramesPerSecond, State.WForwardCm, State.WSidewaysCm, State.DriftAfterReleaseCm,
			InputProbeMouseFrames * 10, InputProbeMouseFrames * 5, State.YawDegrees, State.PitchDegrees, State.SlotAfter2, State.SlotAfterQ,
			State.bVisorAtStart ? TEXT("true") : TEXT("false"), State.bVisorAfterV ? TEXT("true") : TEXT("false"),
			State.bVisorAfterSecondV ? TEXT("true") : TEXT("false"), State.JumpCm,
			State.PiecesAtStart, State.bStoveFits ? TEXT("true") : TEXT("false"), State.PiecesAfterPlace, State.PiecesAfterRemove,
			State.bDoorAtStart ? TEXT("true") : TEXT("false"), State.bDoorAfterE ? TEXT("true") : TEXT("false"), State.bDoorAfterSecondE ? TEXT("true") : TEXT("false"),
			State.bSaveFileWritten ? TEXT("true") : TEXT("false"), *State.SaveNotice.ReplaceCharWithEscapedChar(), State.PiecesBeforeLoad, State.PiecesAfterLoad, *State.LoadNotice.ReplaceCharWithEscapedChar(), State.ViewModeAtStart, State.ViewModeAtEnd);
		FFileHelper::SaveStringToFile(Json, *State.OutPath);
		if (bOk)
		{
			UE_LOG(LogAboveAmbient, Display, TEXT("AAInput: OK keys and mouse drive the player (W %.0f cm, yaw %.1f, pitch %.1f, jump %.0f cm) -> %s"),
				State.WForwardCm, State.YawDegrees, State.PitchDegrees, State.JumpCm, *State.OutPath);
		}
		else
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AAInput: FAILED %s (W %.0f cm, yaw %.1f, pitch %.1f, slot %d then %d, jump %.0f cm) -> %s"),
				Problem ? Problem : TEXT("a key or the mouse did not do its job"), State.WForwardCm, State.YawDegrees, State.PitchDegrees,
				State.SlotAfter2, State.SlotAfterQ, State.JumpCm, *State.OutPath);
		}
		State.Step = EAAInputStep::Done;
	}

	/**
	 * The second half of the sequence, in the Valley map: the player is put 3 m in front of the hut's
	 * door, places a stove with 5 and the left mouse button, removes it with 7 and the left mouse
	 * button, opens and shuts the door with E, saves with F6, places another stove and loads with F7.
	 * Aiming is done by setting the view; every action is a key event.
	 */
	void BuildActions(FAAInputState& State, UWorld* World)
	{
		auto GetController = [World]() { return Cast<AAAPlayerController>(World->GetFirstPlayerController()); };
		auto GetBuild = [World]() { return World->GetSubsystem<UAABuildSubsystem>(); };
		auto AimAt = [GetController](const FVector& WorldCm)
		{
			AAAPlayerController* Controller = GetController();
			if (const AAAPlayerCharacter* Avatar = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr)
			{
				Controller->SetControlRotation((WorldCm - Avatar->GetFirstPersonCamera()->GetComponentLocation()).Rotation());
			}
		};
		auto Key = [GetController](const FKey& InKey, bool bDown)
		{
			if (AAAPlayerController* Controller = GetController())
			{
				Send(Controller, InKey, bDown ? IE_Pressed : IE_Released, bDown ? 1.0f : 0.0f);
			}
		};
		auto Add = [&State](TFunction<void()> Do, int32 WaitFrames = 3)
		{
			FAAInputState::FAction Action;
			Action.Do = MoveTemp(Do);
			Action.WaitFrames = WaitFrames;
			State.Actions.Add(MoveTemp(Action));
		};
		auto AddTap = [&Add, Key](const FKey& InKey)
		{
			Add([Key, InKey]() { Key(InKey, true); });
			Add([Key, InKey]() { Key(InKey, false); });
		};
		// 3 m in front of the hut's door, and the snow two metres before that place, a little to the right of
		// the line to the door.
		FVector InFront = FVector::ZeroVector;
		FVector StoveSpot = FVector::ZeroVector;
		const UAABuildSubsystem* Now = GetBuild();
		if (const FAAPiece* Door = Now ? Now->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; }) : nullptr)
		{
			FVector Min;
			FVector Max;
			AABuild::GetOpeningHole(*Door, Min, Max);
			const FVector Out(AABuild::WallNormal(Door->Rotation));
			const FVector Doorstep = AABuild::GridToWorld(FVector((Min.X + Max.X) * 0.5, (Min.Y + Max.Y) * 0.5, 0.0));
			const FVector Right = FVector::CrossProduct(FVector::UpVector, -Out);
			InFront = Doorstep + Out * 300.0;
			StoveSpot = InFront - Out * 220.0 + Right * 200.0;
		}

		Add([&State, GetController, GetBuild, AimAt, InFront, StoveSpot]()
		{
			AAAPlayerController* Controller = GetController();
			const UAABuildSubsystem* Build = GetBuild();
			if (APawn* Avatar = Controller ? Controller->GetPawn() : nullptr)
			{
				Avatar->SetActorLocation(FVector(InFront.X, InFront.Y, Avatar->GetActorLocation().Z));
			}
			State.PiecesAtStart = Build ? Build->GetPieces().Num() : 0;
			AimAt(StoveSpot);
		}, 5);

		// 5 and the left mouse button: a stove where the player looks.
		AddTap(EKeys::Five);
		Add([&State, GetController]()
		{
			const AAAPlayerController* Controller = GetController();
			State.bStoveFits = Controller && Controller->GetBuildTool()->IsCandidateValid();
		}, 0);
		AddTap(EKeys::LeftMouseButton);
		Add([&State, GetBuild, AimAt]()
		{
			const UAABuildSubsystem* Build = GetBuild();
			State.PiecesAfterPlace = Build ? Build->GetPieces().Num() : 0;
			if (Build && Build->GetPieces().Num() > 0)
			{
				// Look at the middle of what was just placed.
				AimAt(AABuild::GridToWorld(FVector(Build->GetPieces().Last().Origin) + FVector(0.5, 0.5, 0.4)));
			}
		}, 0);

		// 7 and the left mouse button: remove it again. Q puts the tool away.
		AddTap(EKeys::Seven);
		AddTap(EKeys::LeftMouseButton);
		Add([&State, GetBuild]() { State.PiecesAfterRemove = GetBuild() ? GetBuild()->GetPieces().Num() : 0; }, 0);
		AddTap(EKeys::Q);

		// E on the door, twice.
		auto DoorOpen = [GetBuild]()
		{
			const UAABuildSubsystem* Build = GetBuild();
			const FAAPiece* Door = Build ? Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; }) : nullptr;
			return Door && Door->bDoorOpen;
		};
		Add([&State, GetBuild, AimAt, DoorOpen]()
		{
			State.bDoorAtStart = DoorOpen();
			const UAABuildSubsystem* Build = GetBuild();
			if (const FAAPiece* Door = Build ? Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; }) : nullptr)
			{
				FVector Min;
				FVector Max;
				AABuild::GetOpeningHole(*Door, Min, Max);
				AimAt(AABuild::GridToWorld((Min + Max) * 0.5));
			}
		}, 2);
		AddTap(EKeys::E);
		Add([&State, DoorOpen]() { State.bDoorAfterE = DoorOpen(); }, 0);
		AddTap(EKeys::E);
		Add([&State, DoorOpen]() { State.bDoorAfterSecondE = DoorOpen(); }, 0);

		// F6 saves. Then one more stove, and F7 brings the saved base back.
		Add([]() { IFileManager::Get().Delete(*UAABuildSubsystem::GetQuickSavePath()); }, 0);
		AddTap(EKeys::F6);
		Add([&State, GetController, AimAt, StoveSpot]()
		{
			State.bSaveFileWritten = IFileManager::Get().FileExists(*UAABuildSubsystem::GetQuickSavePath());
			State.SaveNotice = GetController() ? GetController()->GetNotice() : FString();
			AimAt(StoveSpot);
		}, 2);
		AddTap(EKeys::Five);
		AddTap(EKeys::LeftMouseButton);
		Add([&State, GetBuild]() { State.PiecesBeforeLoad = GetBuild() ? GetBuild()->GetPieces().Num() : 0; }, 0);
		AddTap(EKeys::F7);
		Add([&State, GetController, GetBuild]()
		{
			State.PiecesAfterLoad = GetBuild() ? GetBuild()->GetPieces().Num() : 0;
			State.LoadNotice = GetController() ? GetController()->GetNotice() : FString();
		}, 0);
		AddTap(EKeys::Q);
	}
}

bool FAAInputProbe::IsRequested()
{
	return FCString::Stristr(FCommandLine::Get(), TEXT("AAInputProbeOut=")) != nullptr;
}

bool FAAInputProbe::Tick(UWorld* World)
{
	if (!IsRequested() || World == nullptr)
	{
		return true;
	}
	if (!GInputProbe.IsValid())
	{
		GInputProbe = MakeUnique<FAAInputState>();
		FParse::Value(FCommandLine::Get(), TEXT("AAInputProbeOut="), GInputProbe->OutPath);
		GInputProbe->OutPath = FPaths::ConvertRelativePathToFull(GInputProbe->OutPath);
	}
	FAAInputState& State = *GInputProbe;
	if (State.Step == EAAInputStep::Done)
	{
		return true;
	}

	AAAPlayerController* Controller = Cast<AAAPlayerController>(World->GetFirstPlayerController());
	AAAPlayerCharacter* Avatar = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr;
	if (Avatar == nullptr)
	{
		Finish(State, TEXT("no player in the world"));
		return true;
	}
	const double Now = FPlatformTime::Seconds();
	if (State.Step != EAAInputStep::NotStarted && Now - State.SequenceStarted > InputProbeMaxSeconds)
	{
		Finish(State, TEXT("the sequence took longer than 10 s"));
		return true;
	}
	const double StepSeconds = Now - State.StepStarted;
	++State.StepFrames;

	switch (State.Step)
	{
	case EAAInputStep::NotStarted:
		State.SequenceStarted = Now;
		State.StartLocation = Avatar->GetActorLocation();
		State.StartView = Controller->GetControlRotation();
		State.StartForward = FRotator(0.0, State.StartView.Yaw, 0.0).Vector();
		State.bVisorAtStart = Controller->GetVisor()->IsVisorEnabled();
		State.ViewModeAtStart = CurrentViewMode();
		Send(Controller, EKeys::W, IE_Pressed, 1.0f);
		Next(State, EAAInputStep::HoldW);
		break;

	case EAAInputStep::HoldW:
		if (StepSeconds >= 1.0)
		{
			State.FramesPerSecond = State.StepFrames / StepSeconds;
			Send(Controller, EKeys::W, IE_Released, 0.0f);
			Next(State, EAAInputStep::RestAfterW);
		}
		break;

	case EAAInputStep::RestAfterW:
		if (StepSeconds >= 0.5 && State.WForwardCm == 0.0)
		{
			const FVector Moved = Avatar->GetActorLocation() - State.StartLocation;
			State.WForwardCm = FVector::DotProduct(Moved, State.StartForward);
			State.WSidewaysCm = FVector::DotProduct(Moved, FVector::CrossProduct(FVector::UpVector, State.StartForward));
		}
		if (StepSeconds >= 0.8)
		{
			const FVector Moved = Avatar->GetActorLocation() - State.StartLocation;
			State.DriftAfterReleaseCm = FMath::Abs(FVector::DotProduct(Moved, State.StartForward) - State.WForwardCm);
			State.StartView = Controller->GetControlRotation();
			Next(State, EAAInputStep::Mouse);
		}
		break;

	case EAAInputStep::Mouse:
		if (State.StepFrames <= InputProbeMouseFrames)
		{
			Send(Controller, EKeys::MouseX, IE_Axis, 10.0f);
			Send(Controller, EKeys::MouseY, IE_Axis, 5.0f);
		}
		else if (State.StepFrames >= InputProbeMouseFrames + 3)
		{
			const FRotator View = Controller->GetControlRotation();
			State.YawDegrees = FRotator::NormalizeAxis(View.Yaw - State.StartView.Yaw);
			State.PitchDegrees = FRotator::NormalizeAxis(View.Pitch - State.StartView.Pitch);
			Send(Controller, EKeys::Two, IE_Pressed, 1.0f);
			Next(State, EAAInputStep::Tap2Down);
		}
		break;

	case EAAInputStep::Tap2Down:
		if (State.StepFrames >= 3)
		{
			Send(Controller, EKeys::Two, IE_Released, 0.0f);
			Next(State, EAAInputStep::Tap2Up);
		}
		break;

	case EAAInputStep::Tap2Up:
		if (State.StepFrames >= 3)
		{
			State.SlotAfter2 = Controller->GetBuildTool()->GetSlot();
			Send(Controller, EKeys::Q, IE_Pressed, 1.0f);
			Next(State, EAAInputStep::TapQDown);
		}
		break;

	case EAAInputStep::TapQDown:
		if (State.StepFrames >= 3)
		{
			Send(Controller, EKeys::Q, IE_Released, 0.0f);
			Next(State, EAAInputStep::TapQUp);
		}
		break;

	case EAAInputStep::TapQUp:
		if (State.StepFrames >= 3)
		{
			State.SlotAfterQ = Controller->GetBuildTool()->GetSlot();
			Send(Controller, EKeys::V, IE_Pressed, 1.0f);
			Next(State, EAAInputStep::TapVDown);
		}
		break;

	case EAAInputStep::TapVDown:
		if (State.StepFrames >= 3)
		{
			Send(Controller, EKeys::V, IE_Released, 0.0f);
			Next(State, EAAInputStep::TapVUp);
		}
		break;

	case EAAInputStep::TapVUp:
		if (State.StepFrames >= 3)
		{
			State.bVisorAfterV = Controller->GetVisor()->IsVisorEnabled();
			Send(Controller, EKeys::V, IE_Pressed, 1.0f);
			Next(State, EAAInputStep::TapVAgainDown);
		}
		break;

	case EAAInputStep::TapVAgainDown:
		if (State.StepFrames >= 3)
		{
			Send(Controller, EKeys::V, IE_Released, 0.0f);
			Next(State, EAAInputStep::TapVAgainUp);
		}
		break;

	case EAAInputStep::TapVAgainUp:
		if (State.StepFrames >= 3)
		{
			State.bVisorAfterSecondV = Controller->GetVisor()->IsVisorEnabled();
			State.FloorZ = Avatar->GetActorLocation().Z;
			Send(Controller, EKeys::SpaceBar, IE_Pressed, 1.0f);
			Next(State, EAAInputStep::Jump);
		}
		break;

	case EAAInputStep::Jump:
		State.JumpCm = FMath::Max(State.JumpCm, Avatar->GetActorLocation().Z - State.FloorZ);
		if (StepSeconds >= 1.2)
		{
			Send(Controller, EKeys::SpaceBar, IE_Released, 0.0f);
			BuildActions(State, World);
			Next(State, EAAInputStep::Building);
		}
		break;

	case EAAInputStep::Building:
		if (State.ActionWait > 0)
		{
			--State.ActionWait;
		}
		else if (State.ActionIndex < State.Actions.Num())
		{
			const FAAInputState::FAction& Action = State.Actions[State.ActionIndex++];
			State.ActionWait = Action.WaitFrames;
			Action.Do();
		}
		else
		{
			Finish(State, nullptr);
			return true;
		}
		break;

	default:
		break;
	}
	return false;
}
