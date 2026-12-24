#include "AAPlayerController.h"

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAFastTime.h"
#include "AAGameSettings.h"
#include "AAGameWindows.h"
#include "AAHUD.h"
#include "AAPanels.h"
#include "AAPlayerCharacter.h"
#include "AAThermalVisorComponent.h"
#include "AboveAmbient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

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
	ApplyMappingContext();
	if (IsLocalController() && GetLocalPlayer() != nullptr)
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
	}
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
	// A window comes first: a number typed into the build menu must not pick a tool as well. Only
	// presses: a key let go is always passed on, so that nothing stays held down.
	if (Windows.IsOpen() && Params.Event == IE_Pressed && Params.Key != EKeys::LeftMouseButton)
	{
		if (Windows.Key(Params.Key))
		{
			return true;
		}
		if (Params.Key == EKeys::Escape)
		{
			Windows.Close();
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
	BuildTool->SelectSlot(Slot);
}

void AAAPlayerController::OnRotate(const FInputActionValue& /*Value*/)
{
	BuildTool->Rotate();
}

void AAAPlayerController::OnPrimary(const FInputActionValue& /*Value*/)
{
	if (Windows.Click())
	{
		return;
	}
	BuildTool->PrimaryAction();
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
	const int32 Id = Build->PickPiece(Start, Direction, UAAGameSettings::Get().ReachDistance * 0.5, nullptr, /*bDoorwaysCount*/ true);
	const FAAPiece* Piece = Id != 0 ? Build->FindPiece(Id) : nullptr;
	const bool bUse = Piece && (AABuild::IsMachine(Piece->Type) || Piece->Type == EAAPieceType::Store || Piece->Type == EAAPieceType::Board || AABuild::HasOpening(Piece->Type));
	return bUse ? Piece : nullptr;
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
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Build == nullptr)
	{
		SetNotice(TEXT("Not saved: nothing to build with here"));
		return false;
	}
	FString Error;
	if (!Build->SavePiecesToFile(UAABuildSubsystem::GetQuickSavePath(), Error))
	{
		SetNotice(FString::Printf(TEXT("Not saved: %s"), *Error));
		return false;
	}
	SetNotice(FString::Printf(TEXT("Saved %d pieces"), Build->GetPieces().Num()));
	return true;
}

bool AAAPlayerController::QuickLoad()
{
	UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Build == nullptr)
	{
		SetNotice(TEXT("Not loaded: nothing to build with here"));
		return false;
	}
	FString Error;
	int32 Skipped = 0;
	if (!Build->LoadPiecesFromFile(UAABuildSubsystem::GetQuickSavePath(), Error, &Skipped))
	{
		SetNotice(FString::Printf(TEXT("Not loaded: %s"), *Error));
		return false;
	}
	SetNotice(Skipped > 0
		? FString::Printf(TEXT("Loaded %d pieces; %d did not fit and were left out"), Build->GetPieces().Num(), Skipped)
		: FString::Printf(TEXT("Loaded %d pieces"), Build->GetPieces().Num()));
	return true;
}

void AAAPlayerController::SetNotice(const FString& Text)
{
	Notice = Text;
	NoticeRealSeconds = FPlatformTime::Seconds();
	UE_LOG(LogAboveAmbient, Display, TEXT("%s"), *Text);
}

FString AAAPlayerController::GetNotice() const
{
	// PLACEHOLDER: a notice stays for four seconds.
	return FPlatformTime::Seconds() - NoticeRealSeconds < 4.0 ? Notice : FString();
}
