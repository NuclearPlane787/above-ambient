#include "AAPlayerController.h"

#include "AABuildMenu.h"
#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAFastTime.h"
#include "AAGameSettings.h"
#include "AAGameWindows.h"
#include "AAHUD.h"
#include "AAPanels.h"
#include "AAPlayerCharacter.h"
#include "AASaveSubsystem.h"
#include "AAThermalVisorComponent.h"
#include "AboveAmbient.h"
#include "Dom/JsonObject.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

namespace
{
	const FName PlayerSectionName(TEXT("player"));
	constexpr int32 PlayerSectionOrder = 900;  // last: the player stands on what the others have put there
	/** For so long after a click has shut a window the next one does nothing in the world. */
	constexpr double WindowPauseSeconds = 1.0 / 3.0;
}

AAAPlayerController::AAAPlayerController()
{
	// The controller must tick: APlayerController::TickActor is where key and mouse input is processed.
	BuildTool = CreateDefaultSubobject<UAABuildToolComponent>(TEXT("BuildTool"));
	Visor = CreateDefaultSubobject<UAAThermalVisorComponent>(TEXT("Visor"));
	FastTime = CreateDefaultSubobject<UAAFastTimeComponent>(TEXT("FastTime"));
}

UInputAction* AAAPlayerController::MakeAction(const TCHAR* Name, bool bAxis2D)
{
	UInputAction* Action = NewObject<UInputAction>(this, FName(Name));
	Action->ValueType = bAxis2D ? EInputActionValueType::Axis2D : EInputActionValueType::Boolean;
	if (bAxis2D)
	{
		// Several keys feed one axis: add them up, so W with S (or A with D) cancel. The default takes
		// the largest value, and then one of two opposite keys simply wins.
		Action->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
	}
	return Action;
}

UInputAction* AAAPlayerController::MakeKeyAction(const TCHAR* Name, const FKey& Key)
{
	UInputAction* Action = MakeAction(Name, false);
	MappingContext->MapKey(Action, Key);
	return Action;
}

void AAAPlayerController::BuildInputAssets()
{
	if (MappingContext)
	{
		return;
	}
	MappingContext = NewObject<UInputMappingContext>(this, TEXT("AAGameplayMapping"));
	MoveAction = MakeAction(TEXT("IA_Move"), true);
	LookAction = MakeAction(TEXT("IA_Look"), true);
	SprintAction = MakeAction(TEXT("IA_Sprint"), false);
	JumpAction = MakeAction(TEXT("IA_Jump"), false);

	// A key gives +X. Forward and back go to Y (swizzle), left and back are negated.
	auto MapMoveKey = [this](const FKey& Key, bool bToY, bool bNegate)
	{
		FEnhancedActionKeyMapping& Mapping = MappingContext->MapKey(MoveAction, Key);
		if (bToY)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(MappingContext);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}
		if (bNegate)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(MappingContext));
		}
	};
	MapMoveKey(EKeys::W, true, false);
	MapMoveKey(EKeys::S, true, true);
	MapMoveKey(EKeys::D, false, false);
	MapMoveKey(EKeys::A, false, true);

	// Mouse: X right is positive; Y forward (up) is positive.
	MappingContext->MapKey(LookAction, EKeys::Mouse2D);
	MappingContext->MapKey(SprintAction, EKeys::LeftShift);
	MappingContext->MapKey(JumpAction, EKeys::SpaceBar);

	// Build tool.
	const FKey NumberKeys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven };
	BuildSlotActions.Reset();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(NumberKeys); ++Index)
	{
		BuildSlotActions.Add(MakeKeyAction(*FString::Printf(TEXT("IA_Build%d"), Index + 1), NumberKeys[Index]));
	}
	RotateAction = MakeKeyAction(TEXT("IA_Rotate"), EKeys::R);
	PrimaryAction = MakeKeyAction(TEXT("IA_Primary"), EKeys::LeftMouseButton);
	PutAwayAction = MakeKeyAction(TEXT("IA_PutAway"), EKeys::Q);
	InteractAction = MakeKeyAction(TEXT("IA_Interact"), EKeys::E);
	VisorAction = MakeKeyAction(TEXT("IA_Visor"), EKeys::V);
	BuildMenuAction = MakeKeyAction(TEXT("IA_BuildMenu"), EKeys::B);
	FastAction = MakeKeyAction(TEXT("IA_Fast"), EKeys::F);
	// F6 and F7: the engine keeps F1 to F5, F9 and F11 for its own debug keys in development builds
	// (F5 switches to the shader complexity view), and F8 leaves the player in Play-in-editor.
	QuickSaveAction = MakeKeyAction(TEXT("IA_QuickSave"), EKeys::F6);
	QuickLoadAction = MakeKeyAction(TEXT("IA_QuickLoad"), EKeys::F7);
	KeyListAction = MakeKeyAction(TEXT("IA_KeyList"), EKeys::H);
	// The engine's own F3 sets the lit view, which is the one that is on anyway.
	DeveloperBoxAction = MakeKeyAction(TEXT("IA_DeveloperBox"), EKeys::F3);

	// The other keys that the build menu shows on its tiles work without it too: whoever has read them there
	// presses them. A key with a job of its own keeps that.
	BuildPieceActions.Reset();
	BuildPieceTypes.Reset();
	for (const FAABuildMenuLayout::FTile& Tile : FAABuildMenuLayout(1920.0).Tiles)
	{
		const bool bTaken = MappingContext->GetMappings().ContainsByPredicate([&Tile](const FEnhancedActionKeyMapping& Mapping) { return Mapping.Key == Tile.Key; });
		if (!bTaken && Tile.Type != EAAPieceType::Count)
		{
			BuildPieceActions.Add(MakeKeyAction(*FString::Printf(TEXT("IA_Build%s"), AABuild::TypeId(Tile.Type)), Tile.Key));
			BuildPieceTypes.Add(Tile.Type);
		}
	}
}

const UInputMappingContext* AAAPlayerController::GetMappingContext()
{
	BuildInputAssets();
	return MappingContext;
}

void AAAPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	BuildInputAssets();

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (Input == nullptr)
	{
		return;
	}
	Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AAAPlayerController::OnMove);
	Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &AAAPlayerController::OnLook);
	Input->BindAction(SprintAction, ETriggerEvent::Started, this, &AAAPlayerController::OnSprintStarted);
	Input->BindAction(SprintAction, ETriggerEvent::Completed, this, &AAAPlayerController::OnSprintCompleted);
	Input->BindAction(JumpAction, ETriggerEvent::Started, this, &AAAPlayerController::OnJumpStarted);
	Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &AAAPlayerController::OnJumpCompleted);

	for (int32 Index = 0; Index < BuildSlotActions.Num(); ++Index)
	{
		const int32 Slot = Index + 1;
		Input->BindActionValueLambda(BuildSlotActions[Index], ETriggerEvent::Started, [this, Slot](const FInputActionValue&) { OnBuildSlot(Slot); });
	}
	for (int32 Index = 0; Index < BuildPieceActions.Num(); ++Index)
	{
		const EAAPieceType Type = BuildPieceTypes[Index];
		Input->BindActionValueLambda(BuildPieceActions[Index], ETriggerEvent::Started, [this, Type](const FInputActionValue&) { OnBuildPiece(Type); });
	}
	Input->BindAction(RotateAction, ETriggerEvent::Started, this, &AAAPlayerController::OnRotate);
	Input->BindAction(PrimaryAction, ETriggerEvent::Started, this, &AAAPlayerController::OnPrimary);
	Input->BindAction(PutAwayAction, ETriggerEvent::Started, this, &AAAPlayerController::OnPutAway);
	Input->BindAction(InteractAction, ETriggerEvent::Started, this, &AAAPlayerController::OnInteract);
	Input->BindAction(VisorAction, ETriggerEvent::Started, this, &AAAPlayerController::OnVisor);
	Input->BindAction(BuildMenuAction, ETriggerEvent::Started, this, &AAAPlayerController::OnBuildMenu);
	Input->BindAction(KeyListAction, ETriggerEvent::Started, this, &AAAPlayerController::OnKeyList);
	Input->BindAction(DeveloperBoxAction, ETriggerEvent::Started, this, &AAAPlayerController::OnDeveloperBox);
	Input->BindAction(FastAction, ETriggerEvent::Started, this, &AAAPlayerController::OnFastStarted);
	Input->BindAction(FastAction, ETriggerEvent::Completed, this, &AAAPlayerController::OnFastCompleted);
	Input->BindAction(QuickSaveAction, ETriggerEvent::Started, this, &AAAPlayerController::OnQuickSave);
	Input->BindAction(QuickLoadAction, ETriggerEvent::Started, this, &AAAPlayerController::OnQuickLoad);
}

void AAAPlayerController::ApplyMappingContext()
{
	BuildInputAssets();
	if (const ULocalPlayer* LocalPlayer = GetLocalPlayer())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
		{
			if (!Subsystem->HasMappingContext(MappingContext))
			{
				// Built at once, not at Enhanced Input's next tick: the keys work from the first frame.
				FModifyContextOptions Options;
				Options.bForceImmediately = true;
				Subsystem->AddMappingContext(MappingContext, 0, Options);
			}
		}
	}
}

void AAAPlayerController::BeginPlay()
{
	Super::BeginPlay();
	AddSaveSection();
	ApplyMappingContext();
	if (IsLocalController() && GetLocalPlayer() != nullptr)
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
	}
}

void AAAPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UAASaveSubsystem* Saves = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr)
	{
		Saves->RemoveSection(PlayerSectionName);
	}
	Super::EndPlay(Reason);
}

void AAAPlayerController::AddSaveSection()
{
	UAASaveSubsystem* Saves = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr;
	if (Saves == nullptr)
	{
		return;
	}
	struct FPlace
	{
		bool bHasBody = false;  // false for a controller without a pawn
		FVector At = FVector::ZeroVector;
		FRotator View = FRotator::ZeroRotator;
	};
	auto Read = [](const FJsonObject& Saved, FPlace& Out)
	{
		constexpr double Far = 1.0e6;  // 10 km in centimetres
		return Saved.TryGetBoolField(TEXT("has_body"), Out.bHasBody)
			&& (!Out.bHasBody || (AASaved::ReadNumber(Saved, TEXT("x"), -Far, Far, Out.At.X) && AASaved::ReadNumber(Saved, TEXT("y"), -Far, Far, Out.At.Y)
				&& AASaved::ReadNumber(Saved, TEXT("z"), -Far, Far, Out.At.Z) && AASaved::ReadNumber(Saved, TEXT("pitch"), -90.0, 90.0, Out.View.Pitch)
				&& AASaved::ReadNumber(Saved, TEXT("yaw"), -360.0, 360.0, Out.View.Yaw)));
	};
	// The machines that fast time has told of as slow (UAAFastTimeComponent::GetToldSlow). Not in a save if there are none,
	// nor in one from before they were in it.
	auto ReadToldSlow = [](const FJsonObject& Saved, TMap<int32, int32>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Saved.HasField(TEXT("told_slow")))
		{
			return true;
		}
		if (!Saved.TryGetArrayField(TEXT("told_slow"), List))
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			const TSharedPtr<FJsonObject>* Machine = nullptr;
			int32 Id = 0;
			int32 Speeds = 0;
			if (!Value.IsValid() || !Value->TryGetObject(Machine) || !AASaved::ReadWhole(**Machine, TEXT("id"), 1, MAX_int32, Id)
				|| !AASaved::ReadWhole(**Machine, TEXT("speeds"), 1, 2, Speeds) || Out.Contains(Id))
			{
				return false;
			}
			Out.Add(Id, Speeds);
		}
		return true;
	};
	FAASaveSection Section;
	Section.Name = PlayerSectionName;
	Section.Order = PlayerSectionOrder;
	Section.Save = [this]()
	{
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		const APawn* Body = GetPawn();
		Out->SetBoolField(TEXT("has_body"), Body != nullptr);
		if (Body)
		{
			const FVector At = Body->GetActorLocation();
			const FRotator View = GetControlRotation().GetNormalized();
			Out->SetNumberField(TEXT("x"), At.X);
			Out->SetNumberField(TEXT("y"), At.Y);
			Out->SetNumberField(TEXT("z"), At.Z);
			Out->SetNumberField(TEXT("pitch"), View.Pitch);
			Out->SetNumberField(TEXT("yaw"), View.Yaw);
		}
		TMap<int32, int32> ToldSlow = FastTime->GetToldSlow();
		if (ToldSlow.Num() > 0)
		{
			ToldSlow.KeySort(TLess<int32>());  // the same game is saved in the same words
			TArray<TSharedPtr<FJsonValue>> List;
			for (const TPair<int32, int32>& Told : ToldSlow)
			{
				const TSharedRef<FJsonObject> Machine = MakeShared<FJsonObject>();
				Machine->SetNumberField(TEXT("id"), Told.Key);
				Machine->SetNumberField(TEXT("speeds"), Told.Value);
				List.Add(MakeShared<FJsonValueObject>(Machine));
			}
			Out->SetArrayField(TEXT("told_slow"), List);
		}
		return Out;
	};
	Section.Check = [Read, ReadToldSlow](const FJsonObject& Saved, FString& OutError, FText&)
	{
		FPlace NotUsed;
		TMap<int32, int32> NotUsedEither;
		OutError = TEXT("there is no usable place and view");
		if (!Read(Saved, NotUsed))
		{
			return false;
		}
		OutError = TEXT("the list of machines that were told of as slow is not usable");
		return ReadToldSlow(Saved, NotUsedEither);
	};
	Section.Load = [this, Read, ReadToldSlow](const FJsonObject& Saved)
	{
		// A window or a tool may speak of a piece that is gone, and fast time watches machines that are.
		Windows.Close();
		BuildTool->SelectSlot(0);
		TMap<int32, int32> ToldSlow;
		ReadToldSlow(Saved, ToldSlow);
		FastTime->StartOver(ToldSlow);
		FPlace Place;
		APawn* Body = GetPawn();
		if (!Read(Saved, Place) || !Place.bHasBody || Body == nullptr)
		{
			return;
		}
		Body->SetActorLocation(Place.At, /*bSweep*/ false, nullptr, ETeleportType::TeleportPhysics);
		SetControlRotation(Place.View);
		if (UPawnMovementComponent* Movement = Body->GetMovementComponent())
		{
			Movement->StopMovementImmediately();
		}
	};
	Saves->AddSection(Section);
}

void AAAPlayerController::ReceivedPlayer()
{
	Super::ReceivedPlayer();
	ApplyMappingContext();
}

void AAAPlayerController::OnMove(const FInputActionValue& Value)
{
	if (AAAPlayerCharacter* Avatar = Cast<AAAPlayerCharacter>(GetPawn()))
	{
		Avatar->MoveInput(Value.Get<FVector2D>());
	}
}

bool AAAPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// A window comes first: a number typed into the build menu must not pick a tool as well. A key let go
	// is always passed on, so that nothing stays held down.
	if (Params.Event == IE_Repeat)
	{
		// Held for longer than half a second, the keyboard sends it again and again. For the game, which has not
		// heard of the first time, that would be a press.
		if (KeysOfWindows.Contains(Params.Key))
		{
			return true;
		}
	}
	else
	{
		KeysOfWindows.Remove(Params.Key);
	}
	if (Windows.IsOpen() && Params.Event == IE_Pressed && Params.Key != EKeys::LeftMouseButton)
	{
		bool bTaken = Windows.Key(Params.Key);
		if (!bTaken && Params.Key == EKeys::Escape)
		{
			Windows.Close();
			bTaken = true;
		}
		if (bTaken)
		{
			KeysOfWindows.Add(Params.Key);
			return true;
		}
	}
	return Super::InputKey(Params);
}

void AAAPlayerController::OnLook(const FInputActionValue& Value)
{
	if (Windows.IsOpen())
	{
		Windows.MoveCursor(Value.Get<FVector2D>());
		return;
	}
	if (AAAPlayerCharacter* Avatar = Cast<AAAPlayerCharacter>(GetPawn()))
	{
		Avatar->LookInput(Value.Get<FVector2D>());
	}
}

void AAAPlayerController::OnSprintStarted(const FInputActionValue& /*Value*/)
{
	if (AAAPlayerCharacter* Avatar = Cast<AAAPlayerCharacter>(GetPawn()))
	{
		Avatar->SetSprinting(true);
	}
}

void AAAPlayerController::OnSprintCompleted(const FInputActionValue& /*Value*/)
{
	if (AAAPlayerCharacter* Avatar = Cast<AAAPlayerCharacter>(GetPawn()))
	{
		Avatar->SetSprinting(false);
	}
}

void AAAPlayerController::OnJumpStarted(const FInputActionValue& /*Value*/)
{
	if (ACharacter* Avatar = Cast<ACharacter>(GetPawn()))
	{
		Avatar->Jump();
	}
}

void AAAPlayerController::OnJumpCompleted(const FInputActionValue& /*Value*/)
{
	if (ACharacter* Avatar = Cast<ACharacter>(GetPawn()))
	{
		Avatar->StopJumping();
	}
}

void AAAPlayerController::OnBuildSlot(int32 Slot)
{
	// A window that has no use for the number makes room: whoever takes a piece wants to see where it goes.
	Windows.Close();
	BuildTool->SelectSlot(Slot);
}

void AAAPlayerController::OnBuildPiece(EAAPieceType Type)
{
	Windows.Close();
	BuildTool->TogglePiece(Type);
}

void AAAPlayerController::OnRotate(const FInputActionValue& /*Value*/)
{
	BuildTool->Rotate();
}

void AAAPlayerController::OnPrimary(const FInputActionValue& /*Value*/)
{
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Windows.Click())
	{
		// Of a double click on a tile, or beside the window, the second comes when the window has shut. It would build
		// what the first has put into the hand, or remove what happens to stand there.
		NextClickAt = Windows.IsOpen() ? 0.0 : Now + WindowPauseSeconds;
		return;
	}
	if (Now >= NextClickAt)
	{
		BuildTool->PrimaryAction();
	}
}

void AAAPlayerController::OnPutAway(const FInputActionValue& /*Value*/)
{
	if (Windows.IsOpen())
	{
		Windows.Close();
		return;
	}
	BuildTool->SelectSlot(0);
}

void AAAPlayerController::OnInteract(const FInputActionValue& /*Value*/)
{
	Interact();
}

const FAAPiece* AAAPlayerController::PickForUse() const
{
	const AAAPlayerCharacter* Avatar = Cast<AAAPlayerCharacter>(GetPawn());
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Avatar == nullptr || Build == nullptr)
	{
		return nullptr;
	}
	FVector Start;
	FVector Direction;
	Avatar->GetAim(Start, Direction);
	const int32 Id = Build->PickForUse(Start, Direction, UAAGameSettings::Get().ReachDistance * 0.5);
	return Id != 0 && Id != Build->FindDoorwayAround(Start) ? Build->FindPiece(Id) : nullptr;
}

const FAAPiece* AAAPlayerController::GetDoorwayStoodIn() const
{
	const AAAPlayerCharacter* Avatar = Cast<AAAPlayerCharacter>(GetPawn());
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Avatar == nullptr || Build == nullptr)
	{
		return nullptr;
	}
	FVector Eye;
	FVector Direction;
	Avatar->GetAim(Eye, Direction);
	const int32 Id = Build->FindDoorwayAround(Eye);
	return Id != 0 ? Build->FindPiece(Id) : nullptr;
}

bool AAAPlayerController::Interact()
{
	if (Windows.IsOpen())
	{
		Windows.Close();  // E again: enough seen
		return true;
	}
	const FAAPiece* Piece = PickForUse();
	if (Piece == nullptr)
	{
		return false;
	}
	if (AABuild::HasOpening(Piece->Type))
	{
		return GetWorld()->GetSubsystem<UAABuildSubsystem>()->SetDoorOpen(Piece->Id, !Piece->bDoorOpen);
	}
	Windows.Open(Piece->Type == EAAPieceType::Board ? AAGameWindows::MakeBoardWindow(*this) : AAGameWindows::MakeMachineWindow(*this, Piece->Id));
	return true;
}

void AAAPlayerController::ToggleKeyList()
{
	if (Windows.IsOpen(TEXT("Keys")))
	{
		Windows.Close();
		return;
	}
	Windows.Open(AAPanels::MakeKeyList());
}

void AAAPlayerController::OnKeyList(const FInputActionValue& /*Value*/)
{
	ToggleKeyList();
}

void AAAPlayerController::OnDeveloperBox(const FInputActionValue& /*Value*/)
{
	if (AAAHUD* Hud = Cast<AAAHUD>(GetHUD()))
	{
		Hud->ToggleDeveloperBox();
	}
}

void AAAPlayerController::ToggleBuildMenu()
{
	if (Windows.IsOpen(TEXT("Build")))
	{
		Windows.Close();
		return;
	}
	Windows.Open(AAGameWindows::MakeBuildMenu(*this));
}

void AAAPlayerController::OnBuildMenu(const FInputActionValue& /*Value*/)
{
	ToggleBuildMenu();
}

void AAAPlayerController::OnFastStarted(const FInputActionValue& /*Value*/)
{
	FastTime->SetHeld(true);
}

void AAAPlayerController::OnFastCompleted(const FInputActionValue& /*Value*/)
{
	FastTime->SetHeld(false);
}

void AAAPlayerController::OnVisor(const FInputActionValue& /*Value*/)
{
	Visor->Toggle();
}

void AAAPlayerController::OnQuickSave(const FInputActionValue& /*Value*/)
{
	QuickSave();
}

void AAAPlayerController::OnQuickLoad(const FInputActionValue& /*Value*/)
{
	QuickLoad();
}

bool AAAPlayerController::QuickSave()
{
	UAASaveSubsystem* Saves = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr;
	FString Error(TEXT("this world has no save subsystem"));
	FText Why = NSLOCTEXT("AboveAmbient", "Save_NoGame", "there is no game here");
	if (Saves == nullptr || !Saves->SaveToFile(UAASaveSubsystem::GetQuickSavePath(), Error, &Why))
	{
		UE_LOG(LogAboveAmbient, Display, TEXT("The game was not saved: %s"), *Error);
		SetNotice(FText::Format(NSLOCTEXT("AboveAmbient", "NotSaved", "Not saved: {0}"), Why).ToString());
		return false;
	}
	SetNotice(NSLOCTEXT("AboveAmbient", "GameSaved", "Game saved").ToString());
	return true;
}

bool AAAPlayerController::QuickLoad()
{
	UAASaveSubsystem* Saves = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr;
	const FString Path = UAASaveSubsystem::GetQuickSavePath();
	if (Saves && !IFileManager::Get().FileExists(*Path))
	{
		SetNotice(NSLOCTEXT("AboveAmbient", "NoSavedGame", "There is no saved game yet").ToString());
		return false;
	}
	FString Error(TEXT("this world has no save subsystem"));
	FText Why = NSLOCTEXT("AboveAmbient", "Save_NoGame", "there is no game here");
	if (Saves == nullptr || !Saves->LoadFromFile(Path, Error, &Why))
	{
		UE_LOG(LogAboveAmbient, Display, TEXT("The saved game was not loaded: %s"), *Error);
		SetNotice(FText::Format(NSLOCTEXT("AboveAmbient", "NotLoaded", "Not loaded: {0}"), Why).ToString());
		return false;
	}
	SetNotice(NSLOCTEXT("AboveAmbient", "GameLoaded", "Game loaded").ToString());
	return true;
}

void AAAPlayerController::SetNotice(const FString& Text)
{
	// PLACEHOLDER: at least four seconds, and longer the more there is to read, as for the survey's messages.
	// By the world's time: a picture that stands still, while the PC is busy or in a harness run, takes nothing from it.
	Notice = Text;
	NoticeUntil = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) + FMath::Max(4.0, 2.0 + Text.Len() / 13.0);
	UE_LOG(LogAboveAmbient, Display, TEXT("%s"), *Text);
}

FString AAAPlayerController::GetNotice() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < NoticeUntil ? Notice : FString();
}
