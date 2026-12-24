#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAGameSettings.h"
#include "AABuildToolComponent.h"
#include "AAHUD.h"
#include "AAThermalVisorComponent.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"

namespace
{
	struct FPlayerRig
	{
		AAAPlayerController* Controller = nullptr;
		AAAPlayerCharacter* Character = nullptr;
	};

	/** Spawns the player 1 m above the floor, possessed by its controller, and lets it land. */
	FPlayerRig SpawnPlayer(AATests::FTestWorld& World, const FVector& Location = FVector(0.0, 0.0, 190.0))
	{
		FPlayerRig Rig;
		FString Error;
		Rig.Controller = Cast<AAAPlayerController>(World.LogInPlayer(Error));
		Rig.Character = Rig.Controller ? Cast<AAAPlayerCharacter>(Rig.Controller->GetPawn()) : nullptr;
		if (Rig.Controller && Rig.Character)
		{
			Rig.Character->SetActorLocation(Location);
			Rig.Controller->SetControlRotation(FRotator::ZeroRotator);
			World.Tick(90);
		}
		return Rig;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerSpawnsAndWalksTest, "AboveAmbient.Player.SpawnsAndWalks", AATests::Flags)
bool FAAPlayerSpawnsAndWalksTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	FPlayerRig Rig = SpawnPlayer(World);
	if (!TestNotNull(TEXT("Controller"), Rig.Controller) || !TestNotNull(TEXT("Character"), Rig.Character))
	{
		return false;
	}

	// Standing on the floor: the capsule (half height 90 cm) rests on z = 0.
	const FVector Start = Rig.Character->GetActorLocation();
	TestTrue(TEXT("The player landed on the floor"), Rig.Character->GetCharacterMovement()->IsMovingOnGround());
	TestTrue(FString::Printf(TEXT("Standing height is about 90 cm (was %.1f)"), Start.Z), FMath::Abs(Start.Z - 90.0) < 5.0);
	TestTrue(TEXT("The camera is at eye height"), FMath::Abs(Rig.Character->GetFirstPersonCamera()->GetComponentLocation().Z - 160.0) < 6.0);

	// Walk forward (+X at yaw 0) for two seconds.
	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		Rig.Character->MoveInput(FVector2D(0.0, 1.0));
		World.Tick(1);
	}
	const FVector AfterWalk = Rig.Character->GetActorLocation();
	const double Walked = AfterWalk.X - Start.X;
	AddInfo(FString::Printf(TEXT("Walked %.0f cm forward in 2 s"), Walked));
	TestTrue(TEXT("Walking forward moves along +X by 6 to 9.5 m"), Walked > 600.0 && Walked < 950.0);
	TestTrue(TEXT("Walking forward does not drift sideways"), FMath::Abs(AfterWalk.Y - Start.Y) < 5.0);
	TestTrue(TEXT("Walking stays on the floor"), FMath::Abs(AfterWalk.Z - Start.Z) < 5.0);

	// Strafe right (+Y at yaw 0) for one second.
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		Rig.Character->MoveInput(FVector2D(1.0, 0.0));
		World.Tick(1);
	}
	const FVector AfterStrafe = Rig.Character->GetActorLocation();
	TestTrue(TEXT("Strafing right moves along +Y"), AfterStrafe.Y - AfterWalk.Y > 250.0);

	// Turn a quarter to the right; forward is then +Y.
	Rig.Character->LookInput(FVector2D(90.0 / UAAGameSettings::Get().LookSensitivity, 0.0));
	World.Tick(30);  // come to rest
	const FVector BeforeTurned = Rig.Character->GetActorLocation();
	for (int32 Frame = 0; Frame < 60; ++Frame)
	{
		Rig.Character->MoveInput(FVector2D(0.0, 1.0));
		World.Tick(1);
	}
	const FVector AfterTurned = Rig.Character->GetActorLocation();
	TestTrue(TEXT("After turning right, forward moves along +Y"), AfterTurned.Y - BeforeTurned.Y > 250.0);
	TestTrue(TEXT("After turning right, forward no longer moves along X"), FMath::Abs(AfterTurned.X - BeforeTurned.X) < 30.0);

	// Looking up is clamped short of straight up.
	Rig.Character->LookInput(FVector2D(0.0, 100000.0));
	TestTrue(TEXT("Pitch is clamped below 90 degrees"), Rig.Controller->GetControlRotation().Pitch <= 89.0 + KINDA_SMALL_NUMBER);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerSprintAndJumpTest, "AboveAmbient.Player.SprintAndJump", AATests::Flags)
bool FAAPlayerSprintAndJumpTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	FPlayerRig Rig = SpawnPlayer(World);
	if (!TestNotNull(TEXT("Character"), Rig.Character))
	{
		return false;
	}

	auto RunForward = [&](int32 Frames)
	{
		const double StartX = Rig.Character->GetActorLocation().X;
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Rig.Character->MoveInput(FVector2D(0.0, 1.0));
			World.Tick(1);
		}
		return Rig.Character->GetActorLocation().X - StartX;
	};

	const double Walked = RunForward(120);
	World.Tick(30);
	Rig.Character->SetSprinting(true);
	const double Sprinted = RunForward(120);
	Rig.Character->SetSprinting(false);
	World.Tick(30);
	AddInfo(FString::Printf(TEXT("2 s walking: %.0f cm, 2 s sprinting: %.0f cm"), Walked, Sprinted));
	TestTrue(TEXT("Sprinting covers at least 1.4 x the walking distance"), Sprinted > Walked * 1.4);
	TestFalse(TEXT("Sprint is off again"), Rig.Character->IsSprinting());

	// Jump: leaves the ground, rises 60 cm to 1.5 m, and lands at the height it started from.
	const double GroundZ = Rig.Character->GetActorLocation().Z;
	Rig.Character->Jump();
	double PeakZ = GroundZ;
	bool bLeftGround = false;
	bool bLanded = false;
	for (int32 Frame = 0; Frame < 240 && !bLanded; ++Frame)  // cap: 4 s
	{
		World.Tick(1);
		PeakZ = FMath::Max(PeakZ, Rig.Character->GetActorLocation().Z);
		const bool bOnGround = Rig.Character->GetCharacterMovement()->IsMovingOnGround();
		bLeftGround |= !bOnGround;
		bLanded = bLeftGround && bOnGround;
		if (Frame == 5)
		{
			Rig.Character->StopJumping();
		}
	}
	AddInfo(FString::Printf(TEXT("Jump height %.0f cm"), PeakZ - GroundZ));
	TestTrue(TEXT("The jump left the ground"), bLeftGround);
	TestTrue(TEXT("The jump rose 60 cm to 1.5 m"), PeakZ - GroundZ > 60.0 && PeakZ - GroundZ < 150.0);
	TestTrue(TEXT("The player landed again"), bLanded);
	TestTrue(TEXT("Landed at the starting height"), FMath::Abs(Rig.Character->GetActorLocation().Z - GroundZ) < 3.0);

	// A long fall (30 m) ends standing on the floor: there is no fall damage and nothing breaks.
	Rig.Character->SetActorLocation(FVector(500.0, 500.0, 3090.0));
	World.Tick(1);
	bool bFellAndLanded = false;
	for (int32 Frame = 0; Frame < 600 && !bFellAndLanded; ++Frame)  // cap: 10 s
	{
		World.Tick(1);
		bFellAndLanded = Rig.Character->GetCharacterMovement()->IsMovingOnGround();
	}
	TestTrue(TEXT("Landed after a 30 m fall"), bFellAndLanded);
	TestTrue(TEXT("Still a valid, standing player after the fall"), IsValid(Rig.Character) && FMath::Abs(Rig.Character->GetActorLocation().Z - GroundZ) < 3.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerInputMappingTest, "AboveAmbient.Player.InputMapping", AATests::Flags)
bool FAAPlayerInputMappingTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	AAAPlayerController* Controller = World->SpawnActor<AAAPlayerController>();
	if (!TestNotNull(TEXT("Controller"), Controller))
	{
		return false;
	}
	const UInputMappingContext* Context = Controller->GetMappingContext();
	if (!TestNotNull(TEXT("Mapping context"), Context))
	{
		return false;
	}

	auto ActionOf = [Context](const FKey& Key) -> FString
	{
		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			if (Mapping.Key == Key && Mapping.Action)
			{
				return Mapping.Action->GetName();
			}
		}
		return FString();
	};
	TestEqual(TEXT("W"), ActionOf(EKeys::W), FString(TEXT("IA_Move")));
	TestEqual(TEXT("A"), ActionOf(EKeys::A), FString(TEXT("IA_Move")));
	TestEqual(TEXT("S"), ActionOf(EKeys::S), FString(TEXT("IA_Move")));
	TestEqual(TEXT("D"), ActionOf(EKeys::D), FString(TEXT("IA_Move")));
	TestEqual(TEXT("Mouse"), ActionOf(EKeys::Mouse2D), FString(TEXT("IA_Look")));
	TestEqual(TEXT("Shift"), ActionOf(EKeys::LeftShift), FString(TEXT("IA_Sprint")));
	TestEqual(TEXT("Space"), ActionOf(EKeys::SpaceBar), FString(TEXT("IA_Jump")));
	TestEqual(TEXT("1"), ActionOf(EKeys::One), FString(TEXT("IA_Build1")));
	TestEqual(TEXT("4"), ActionOf(EKeys::Four), FString(TEXT("IA_Build4")));
	TestEqual(TEXT("7"), ActionOf(EKeys::Seven), FString(TEXT("IA_Build7")));
	TestEqual(TEXT("R"), ActionOf(EKeys::R), FString(TEXT("IA_Rotate")));
	TestEqual(TEXT("Left mouse"), ActionOf(EKeys::LeftMouseButton), FString(TEXT("IA_Primary")));
	TestEqual(TEXT("Q"), ActionOf(EKeys::Q), FString(TEXT("IA_PutAway")));
	TestEqual(TEXT("E"), ActionOf(EKeys::E), FString(TEXT("IA_Interact")));
	TestEqual(TEXT("V"), ActionOf(EKeys::V), FString(TEXT("IA_Visor")));
	TestNotNull(TEXT("The controller has the visor"), Controller->GetVisor());
	TestNotNull(TEXT("The controller has the build tool"), Controller->GetBuildTool());

	// The game mode hands out the project's classes.
	const AGameModeBase* GameMode = World->GetAuthGameMode();
	if (TestNotNull(TEXT("Game mode"), GameMode))
	{
		TestTrue(TEXT("Game mode class"), GameMode->IsA<AAAGameMode>());
		TestTrue(TEXT("Default pawn"), GameMode->DefaultPawnClass == AAAPlayerCharacter::StaticClass());
		TestTrue(TEXT("Player controller"), GameMode->PlayerControllerClass == AAAPlayerController::StaticClass());
		TestTrue(TEXT("HUD"), GameMode->HUDClass == AAAHUD::StaticClass());
	}

	TestEqual(TEXT("Clock text"), AAAHUD::FormatClock(16.5), FString(TEXT("16:30")));
	TestEqual(TEXT("Clock text wraps"), AAAHUD::FormatClock(24.0 + 5.25), FString(TEXT("05:15")));
	TestEqual(TEXT("Clock text at midnight"), AAAHUD::FormatClock(23.9999), FString(TEXT("23:59")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerKeysTest, "AboveAmbient.Player.KeysDriveThePlayer", AATests::Flags)
bool FAAPlayerKeysTest::RunTest(const FString& Parameters)
{
	// Key events go in where the viewport hands them to the player controller, and come out through
	// Enhanced Input: the mapping context, the actions and their bindings. Only the step from the
	// operating system to the viewport is left out.
	AATests::FTestWorld World;
	FPlayerRig Rig = SpawnPlayer(World);
	if (!TestNotNull(TEXT("Controller"), Rig.Controller) || !TestNotNull(TEXT("Character"), Rig.Character))
	{
		return false;
	}
	AAAPlayerController* Controller = Rig.Controller;
	auto Press = [Controller](const FKey& Key) { Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f)); };
	auto Release = [Controller](const FKey& Key) { Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.0f)); };
	auto Tap = [&](const FKey& Key)
	{
		Press(Key);
		World.Tick(2);
		Release(Key);
		World.Tick(2);
	};

	// W held for two seconds walks forward (+X at yaw 0), and stops when released.
	const FVector Start = Rig.Character->GetActorLocation();
	Press(EKeys::W);
	World.Tick(120);
	const FVector AfterW = Rig.Character->GetActorLocation();
	Release(EKeys::W);
	World.Tick(60);
	const FVector Rest = Rig.Character->GetActorLocation();
	World.Tick(30);
	AddInfo(FString::Printf(TEXT("W held for 2 s: %.0f cm forward, %.0f cm sideways"), AfterW.X - Start.X, AfterW.Y - Start.Y));
	TestTrue(TEXT("W walks forward 6 to 9.5 m in 2 s"), AfterW.X - Start.X > 600.0 && AfterW.X - Start.X < 950.0);
	TestTrue(TEXT("W does not walk sideways"), FMath::Abs(AfterW.Y - Start.Y) < 5.0);
	TestTrue(TEXT("Released, the player stands still"), FVector::Dist(Rig.Character->GetActorLocation(), Rest) < 1.0);

	// S goes back, D goes right (+Y at yaw 0), A goes left.
	Press(EKeys::S);
	World.Tick(60);
	Release(EKeys::S);
	World.Tick(60);
	TestTrue(TEXT("S walks backward"), Rig.Character->GetActorLocation().X < Rest.X - 200.0);
	const double YBefore = Rig.Character->GetActorLocation().Y;
	Press(EKeys::D);
	World.Tick(60);
	Release(EKeys::D);
	World.Tick(60);
	const double YAfterD = Rig.Character->GetActorLocation().Y;
	TestTrue(TEXT("D walks to the right"), YAfterD > YBefore + 200.0);
	Press(EKeys::A);
	World.Tick(60);
	Release(EKeys::A);
	World.Tick(60);
	TestTrue(TEXT("A walks to the left"), Rig.Character->GetActorLocation().Y < YAfterD - 200.0);

	// Opposite keys held together cancel: W with S stands still, and so does A with D, whichever
	// was pressed first. Letting one go walks the other way.
	{
		const FVector Before = Rig.Character->GetActorLocation();
		Press(EKeys::W);
		Press(EKeys::S);
		World.Tick(60);
		TestTrue(FString::Printf(TEXT("W and S together stand still (moved %.0f cm)"), FVector::Dist(Rig.Character->GetActorLocation(), Before)),
			FVector::Dist(Rig.Character->GetActorLocation(), Before) < 5.0);
		Release(EKeys::S);
		World.Tick(60);
		TestTrue(TEXT("S let go: W walks forward again"), Rig.Character->GetActorLocation().X > Before.X + 200.0);
		Release(EKeys::W);
		World.Tick(60);

		const FVector BeforeSide = Rig.Character->GetActorLocation();
		Press(EKeys::A);
		World.Tick(30);
		const double LeftY = Rig.Character->GetActorLocation().Y;
		TestTrue(TEXT("A walks left"), LeftY < BeforeSide.Y - 50.0);
		Press(EKeys::D);
		World.Tick(45);   // comes to rest
		const double RestY = Rig.Character->GetActorLocation().Y;
		World.Tick(45);
		TestTrue(FString::Printf(TEXT("A held, then D as well: stands still (drifted %.0f cm)"), FMath::Abs(Rig.Character->GetActorLocation().Y - RestY)),
			FMath::Abs(Rig.Character->GetActorLocation().Y - RestY) < 5.0);
		Release(EKeys::A);
		World.Tick(60);
		TestTrue(TEXT("A let go: D walks right"), Rig.Character->GetActorLocation().Y > RestY + 200.0);
		Release(EKeys::D);
		World.Tick(60);
	}

	// Shift with W sprints; Space jumps.
	const double XBeforeSprint = Rig.Character->GetActorLocation().X;
	Press(EKeys::LeftShift);
	Press(EKeys::W);
	World.Tick(120);
	TestTrue(TEXT("Shift held: sprinting"), Rig.Character->IsSprinting());
	const double Sprinted = Rig.Character->GetActorLocation().X - XBeforeSprint;
	Release(EKeys::W);
	Release(EKeys::LeftShift);
	World.Tick(60);
	TestFalse(TEXT("Shift released: not sprinting"), Rig.Character->IsSprinting());
	TestTrue(FString::Printf(TEXT("Shift and W cover at least 1.4 times the walk (%.0f cm against %.0f cm)"), Sprinted, AfterW.X - Start.X), Sprinted > 1.4 * (AfterW.X - Start.X));
	const double FloorZ = Rig.Character->GetActorLocation().Z;
	Press(EKeys::SpaceBar);
	double Highest = FloorZ;
	for (int32 Frame = 0; Frame < 90; ++Frame)
	{
		World.Tick(1);
		Highest = FMath::Max(Highest, Rig.Character->GetActorLocation().Z);
	}
	Release(EKeys::SpaceBar);
	World.Tick(30);
	TestTrue(FString::Printf(TEXT("Space jumps 0.6 to 1.5 m (%.0f cm)"), Highest - FloorZ), Highest - FloorZ > 60.0 && Highest - FloorZ < 150.0);

	// The mouse turns the view: to the right is a larger yaw, forward (away from the player) looks up.
	const FRotator ViewBefore = Controller->GetControlRotation();
	for (int32 Frame = 0; Frame < 10; ++Frame)
	{
		Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX, IE_Axis, 10.0f));
		Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseY, IE_Axis, 5.0f));
		World.Tick(1);
	}
	World.Tick(2);
	const FRotator ViewAfter = Controller->GetControlRotation();
	const double Yawed = FRotator::NormalizeAxis(ViewAfter.Yaw - ViewBefore.Yaw);
	const double Pitched = FRotator::NormalizeAxis(ViewAfter.Pitch - ViewBefore.Pitch);
	AddInfo(FString::Printf(TEXT("Mouse 100 counts right and 50 forward: yaw %+.1f degrees, pitch %+.1f degrees"), Yawed, Pitched));
	TestTrue(TEXT("Mouse to the right turns right"), Yawed > 2.0);
	TestTrue(TEXT("Mouse forward looks up"), Pitched > 1.0);
	TestEqual(TEXT("Twice the mouse travel sideways gives twice the angle"), Yawed, 2.0 * Pitched, 0.5);

	// Number keys select build slots, the same key again or Q puts the tool away, R turns the piece.
	UAABuildToolComponent* Tool = Controller->GetBuildTool();
	TestEqual(TEXT("No slot at first"), Tool->GetSlot(), 0);
	Tap(EKeys::Two);
	TestEqual(TEXT("2 selects the wall"), Tool->GetSlot(), 2);
	const uint8 RotationBefore = Tool->GetRotation();
	Tap(EKeys::R);
	TestEqual(TEXT("R turns the piece a quarter"), static_cast<int32>(Tool->GetRotation()), (RotationBefore + 1) % 4);
	Tap(EKeys::Seven);
	TestEqual(TEXT("7 selects remove"), Tool->GetSlot(), 7);
	Tap(EKeys::Seven);
	TestEqual(TEXT("7 again puts the tool away"), Tool->GetSlot(), 0);
	Tap(EKeys::Five);
	TestEqual(TEXT("5 selects the stove"), Tool->GetSlot(), 5);
	Tap(EKeys::Q);
	TestEqual(TEXT("Q puts the tool away"), Tool->GetSlot(), 0);

	// Left mouse places the piece under the crosshair: a stove on the floor two metres ahead.
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (TestNotNull(TEXT("Build subsystem"), Build))
	{
		World->GetSubsystem<UAAEconomySubsystem>()->AddCrates(EAAPieceType::Stove, 1);  // building costs something
		Controller->SetControlRotation(FRotator(-40.0, 0.0, 0.0));
		Tap(EKeys::Five);
		World.Tick(3);
		TestTrue(FString::Printf(TEXT("The stove fits where the player looks (%s)"), *Tool->GetBlockedReason()), Tool->IsCandidateValid());
		const int32 PiecesBefore = Build->GetPieces().Num();
		Tap(EKeys::LeftMouseButton);
		TestEqual(TEXT("Left mouse places the stove"), Build->GetPieces().Num(), PiecesBefore + 1);
		// Look at the middle of the stove, select remove, click.
		if (Build->GetPieces().Num() > 0)
		{
			const FVector StoveMiddle = AABuild::GridToWorld(FVector(Build->GetPieces().Last().Origin) + FVector(0.5, 0.5, 0.4));
			Controller->SetControlRotation((StoveMiddle - Rig.Character->GetFirstPersonCamera()->GetComponentLocation()).Rotation());
		}
		Tap(EKeys::Seven);
		World.Tick(3);
		Tap(EKeys::LeftMouseButton);
		TestEqual(TEXT("7 and left mouse remove it again"), Build->GetPieces().Num(), PiecesBefore);
		Tap(EKeys::Q);
	}

	// V switches the visor.
	TestFalse(TEXT("Visor off at first"), Controller->GetVisor()->IsVisorEnabled());
	Tap(EKeys::V);
	TestTrue(TEXT("V switches the visor on"), Controller->GetVisor()->IsVisorEnabled());
	Tap(EKeys::V);
	TestFalse(TEXT("V again switches it off"), Controller->GetVisor()->IsVisorEnabled());
	return true;
}

#endif
