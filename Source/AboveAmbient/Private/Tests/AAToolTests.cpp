#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAGameSettings.h"
#include "AAGoods.h"
#include "AAHUD.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudPainter.h"
#include "AAMachineModels.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AAThermalVisorComponent.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"

#include <limits>

namespace AAToolTest
{
	const FVector Up(0.0, 0.0, 1.0);

	/** ComputePlacement with the crosshair on a point in grid metres. */
	bool Aim(EAAPieceType Type, uint8 Rotation, const FVector& At, const FVector& Normal, const UAABuildSubsystem* Build, FAAPiece& Out)
	{
		return UAABuildToolComponent::ComputePlacement(Type, Rotation, AABuild::GridToWorld(At), Normal, Build, Out);
	}

	FString ToText(const FAAPiece& Piece)
	{
		return FString::Printf(TEXT("%s at %d %d %d turned %d"), AABuild::TypeId(Piece.Type), Piece.Origin.X, Piece.Origin.Y, Piece.Origin.Z, Piece.Rotation);
	}

	/** Every piece but the stores, in an order of its own, to compare what was built with what should have been. */
	FString AllPieces(const UAABuildSubsystem* Build)
	{
		TArray<FString> Lines;
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			if (Piece.Type != EAAPieceType::Store)
			{
				Lines.Add(ToText(Piece));
			}
		}
		Lines.Sort();
		return FString::Join(Lines, TEXT("\n"));
	}

	/**
	 * A player on a flat floor, with a store beside the building site. Everything he does goes through the
	 * keys, the mouse button and the direction of his view, and takes the time a hand needs.
	 */
	struct FToolRig
	{
		AATests::FTestWorld World;
		UAABuildSubsystem* Build = nullptr;
		UAAHeatBridgeSubsystem* Heat = nullptr;
		UAAEconomySubsystem* Economy = nullptr;
		AAAPlayerController* Controller = nullptr;
		AAAPlayerCharacter* Player = nullptr;
		UAABuildToolComponent* Tool = nullptr;
		int32 StoreId = 0;
		double Seconds = 0.0;
		int32 Clicks = 0;

		explicit FToolRig(const FAAGoods& Goods)
		{
			Build = World->GetSubsystem<UAABuildSubsystem>();
			Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
			Economy = World->GetSubsystem<UAAEconomySubsystem>();
			FString Error;
			Controller = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(0.0, -300.0, 200.0)));
			Player = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr;
			Tool = Controller ? Controller->GetBuildTool() : nullptr;
			if (IsReady())
			{
				StoreId = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(12, 4, 0)));
				Heat->PutGoods(StoreId, Goods);
				World.Tick(90);  // land
			}
		}

		bool IsReady() const { return Build && Heat && Economy && Player && Tool; }

		void Wait(double For)
		{
			World.Tick(FMath::Max(1, FMath::RoundToInt32(For * 60.0)));
			Seconds += For;
		}

		void Press(const FKey& Key) { Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f)); }
		void Release(const FKey& Key) { Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.0f)); }
		/** Finding and pressing a key. */
		void Tap(const FKey& Key)
		{
			Wait(0.4);
			Press(Key);
			Wait(0.05);
			Release(Key);
			Wait(0.05);
		}
		void Click()
		{
			++Clicks;
			Press(EKeys::LeftMouseButton);
			Wait(0.1);
			Release(EKeys::LeftMouseButton);
			Wait(0.05);
		}

		/** Goes to another place; walking there is not simulated, but its time counts. */
		void WalkTo(double X, double Y)
		{
			const FVector To = AABuild::GridToWorld(FVector(X, Y, 0.0)) + FVector(0.0, 0.0, 100.0);
			Seconds += FVector::Dist2D(To, Player->GetActorLocation()) / UAAGameSettings::Get().WalkSpeed;
			Player->SetActorLocation(To);
			Wait(0.4);
		}

		/** Turns the view to a point in grid metres: half a turn a second, and a moment to aim. */
		void LookAt(double X, double Y, double Z)
		{
			for (int32 Frame = 0; Frame < 120; ++Frame)
			{
				FVector Eye;
				FVector Direction;
				Player->GetAim(Eye, Direction);
				const FRotator Wanted = (AABuild::GridToWorld(FVector(X, Y, Z)) - Eye).Rotation();
				// Straight across the screen, 3 degrees a frame.
				const FRotator Left = (Wanted - Controller->GetControlRotation()).GetNormalized();
				const double Angle = FMath::Sqrt(FMath::Square(Left.Yaw) + FMath::Square(Left.Pitch));
				Controller->SetControlRotation(Controller->GetControlRotation() + Left * FMath::Min(1.0, 3.0 / FMath::Max(Angle, 1.0e-6)));
				Wait(1.0 / 60.0);
				if (Angle < 0.05)
				{
					break;
				}
			}
			Wait(0.25);
		}

		/** Presses the button at one point and lets it go at another. */
		void Sweep(const FVector& From, const FVector& To)
		{
			LookAt(From.X, From.Y, From.Z);
			++Clicks;
			Press(EKeys::LeftMouseButton);
			Wait(0.1);
			LookAt(To.X, To.Y, To.Z);
			Release(EKeys::LeftMouseButton);
			Wait(0.05);
		}

		FString Stock() const
		{
			FAAGoods Goods;
			Heat->GetStoreGoods(StoreId, Goods);
			return Goods.ToText().ToString();
		}
	};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolHandTest, "AboveAmbient.Tool.WhatIsInTheHand", AATests::Flags)
bool FAAToolHandTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(UAAEconomySubsystem::StartingGoods());
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	UAABuildToolComponent* Tool = Rig.Tool;
	TestTrue(TEXT("Nothing at first"), Tool->IsAway() && Tool->GetSlot() == 0 && !Tool->IsRemoving() && Tool->GetSelected() == EAAPieceType::Count);

	// Every type can be taken, and stays in the hand when it is taken again.
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		const FString Name = AABuild::TypeId(Type);
		for (int32 Time = 0; Time < 2; ++Time)
		{
			Tool->SelectPiece(Type);
			if (Type == EAAPieceType::Board)
			{
				TestTrue(Name + TEXT(": can't be built, so the hand is empty"), Tool->IsAway());
				continue;
			}
			TestTrue(Name + TEXT(" is in the hand"), Tool->GetSelected() == Type && !Tool->IsAway() && !Tool->IsRemoving());
			TestEqual(Name + TEXT(": its slot"), Tool->GetSlot(), Index < 6 ? Index + 1 : UAABuildToolComponent::MenuSlot);
		}
	}
	Tool->SelectPiece(EAAPieceType::Kiln);
	Tool->SelectPiece(EAAPieceType::Count);
	TestTrue(TEXT("No type at all: the hand is empty"), Tool->IsAway());

	// The remover, and the number keys, of which the same again puts the tool away.
	Tool->SelectRemove();
	Tool->SelectRemove();
	TestTrue(TEXT("The remover is in the hand"), Tool->IsRemoving() && Tool->GetSlot() == UAABuildToolComponent::RemoveSlot && Tool->GetSelected() == EAAPieceType::Count);
	Tool->SelectPiece(EAAPieceType::Wall);
	TestFalse(TEXT("A piece takes its place"), Tool->IsRemoving());
	Tool->SelectSlot(2);
	TestTrue(TEXT("The wall's key puts it away, also if it came from the menu"), Tool->IsAway());
	Tool->SelectSlot(7);
	Tool->SelectSlot(7);
	TestTrue(TEXT("7 twice"), Tool->IsAway());
	for (const int32 Slot : { 8, 9, -1, 0, 1000 })
	{
		Tool->SelectPiece(EAAPieceType::Press);
		Tool->SelectSlot(Slot);
		TestTrue(FString::Printf(TEXT("Slot %d puts the tool away"), Slot), Tool->IsAway());
	}

	// Away means that nothing is left over from before.
	Tool->SelectPiece(EAAPieceType::Crusher);
	Rig.LookAt(0.0, 1.0, 0.0);
	TestTrue(TEXT("A crusher follows the crosshair"), Tool->HasCandidate() && Tool->GetVisibleGhostParts() > 0);
	FVector Front;
	TestTrue(TEXT("with a mark at its front"), Tool->GetFrontMark(Front));
	Tool->PutAway();
	TestFalse(TEXT("Put away: no candidate"), Tool->HasCandidate());
	TestEqual(TEXT("no ghost"), Tool->GetVisibleGhostParts(), 0);
	TestFalse(TEXT("no mark"), Tool->GetFrontMark(Front));
	TestTrue(TEXT("no reason"), Tool->GetBlockedReason().IsEmpty());
	TestFalse(TEXT("nothing to place"), Tool->PrimaryAction());

	// Rays that make no sense.
	const double Bad = std::numeric_limits<double>::quiet_NaN();
	for (const EAAPieceType Type : { EAAPieceType::Foundation, EAAPieceType::Wall, EAAPieceType::Roof, EAAPieceType::Kiln })
	{
		Tool->SelectPiece(Type);
		Tool->UpdateAim(FVector::ZeroVector, FVector::ZeroVector);
		TestFalse(TEXT("No direction: no candidate"), Tool->IsCandidateValid());
		Tool->UpdateAim(FVector(0.0, 0.0, 1.0e12), Up);
		TestFalse(TEXT("From far outside the world: no candidate"), Tool->IsCandidateValid());
		TestFalse(TEXT("and a reason"), Tool->GetBlockedReason().IsEmpty());
		FAAPiece Piece;
		TestFalse(TEXT("A point that is no number: no placement"), Aim(Type, 0, FVector(Bad, 0.0, 0.0), Up, Rig.Build, Piece));
		TestFalse(TEXT("No normal: no placement"), Aim(Type, 0, FVector::ZeroVector, FVector::ZeroVector, Rig.Build, Piece));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolEveryPieceTest, "AboveAmbient.Tool.EveryPieceOnAFoundation", AATests::Flags)
bool FAAToolEveryPieceTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(/*bWithFloor*/ false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAEconomySubsystem* Economy = World->GetSubsystem<UAAEconomySubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	if (!TestTrue(TEXT("Subsystems"), Build && Economy && Heat))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);
	// A floor of 8 x 8 m that does not start at zero, and a store with plenty of everything.
	const FIntVector Floor(-5, 3, 0);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, Floor + FIntVector((Index & 1) * 4, (Index >> 1) * 4, 0)));
	}
	FAAGoods Plenty;
	for (const FName Item : AAGoods::AllItems())
	{
		Plenty.Add(Item, 100.0);
	}
	const int32 StoreId = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(20, 20, 0)));
	Heat->PutGoods(StoreId, Plenty);

	int32 Checked = 0;
	int32 Wrong = 0;
	auto Expect = [&](bool bRight, const FAAPiece& Piece, const FVector& At, const TCHAR* What)
	{
		++Checked;
		if (!bRight && ++Wrong <= 10)
		{
			AddError(FString::Printf(TEXT("%s: %s, aimed at %.2f %.2f"), What, *ToText(Piece), At.X, At.Y));
		}
	};
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		if (!UAAEconomySubsystem::CanBeBuilt(Type) || Type == EAAPieceType::Foundation)
		{
			continue;
		}
		for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
		{
			for (double X = Floor.X + 0.05; X < Floor.X + 8.0; X += 0.37)
			{
				for (double Y = Floor.Y + 0.05; Y < Floor.Y + 8.0; Y += 0.41)
				{
					const FVector At(X, Y, 0.05);
					FAAPiece Piece;
					if (!Aim(Type, Rotation, At, Up, Build, Piece))
					{
						Expect(false, FAAPiece(Type, FIntVector::ZeroValue, Rotation), At, TEXT("No placement"));
						continue;
					}
					Expect(Piece.Type == Type && Build->CanPlace(Piece), Piece, At, TEXT("Does not fit on an empty floor"));
					// The foundation under the crosshair.
					const FIntVector Slab(Floor.X + 4 * FMath::FloorToInt32((X - Floor.X) / 4.0), Floor.Y + 4 * FMath::FloorToInt32((Y - Floor.Y) / 4.0), 0);
					const FVector Middle = UAAEconomySubsystem::FootprintMiddle(Piece);
					if (AABuild::IsWall(Type))
					{
						const double ToEdge = FMath::Min(FMath::Min(X - Slab.X, Slab.X + 4.0 - X), FMath::Min(Y - Slab.Y, Slab.Y + 4.0 - Y));
						const FVector Out(AABuild::WallNormal(Piece.Rotation));
						Expect(FMath::IsNearlyEqual(FMath::Abs(FVector::DotProduct(Middle - At, Out)), ToEdge, 1.0e-6), Piece, At, TEXT("Not on the nearest edge"));
						Expect(Middle.Equals(FVector(Slab) + FVector(2.0, 2.0, 0.0) + Out * 2.0), Piece, At, TEXT("Does not face outwards"));
					}
					else if (AABuild::IsRoof(Type))
					{
						Expect(Piece.Origin == Slab + FIntVector(0, 0, 4), Piece, At, TEXT("Not over its foundation"));
					}
					else
					{
						FIntVector Size = AABuild::MachineCells(Type);
						if (Rotation & 1)
						{
							Swap(Size.X, Size.Y);
						}
						const FAAGridBox Cells = AABuild::GetCells(Piece);
						Expect(Cells.Min == Piece.Origin && Cells.Max == Piece.Origin + Size && Piece.Origin.Z == 0 && Piece.Rotation == Rotation, Piece, At, TEXT("Not its turned footprint"));
						Expect(FMath::Abs(Middle.X - X) <= 0.501 && FMath::Abs(Middle.Y - Y) <= 0.501, Piece, At, TEXT("Not with its middle under the crosshair"));
					}
				}
			}

			// One of them is really built, and removed again.
			FAAPiece Piece;
			Aim(Type, Rotation, FVector(Floor) + FVector(3.1, 1.2, 0.05), Up, Build, Piece);
			FText Why;
			const int32 Id = Economy->Build(Piece, &Why);
			TestTrue(FString::Printf(TEXT("%s is built (%s)"), *ToText(Piece), *Why.ToString()), Id != 0);
			TestTrue(FString::Printf(TEXT("%s is removed"), *ToText(Piece)), Economy->Remove(Id));
		}
	}
	AddInfo(FString::Printf(TEXT("%d checks, %d wrong"), Checked, Wrong));

	// More floor goes on in the same squares, whichever way it is turned and wherever it is aimed beside them.
	for (double X = Floor.X - 3.9; X < Floor.X + 12.0; X += 0.43)
	{
		for (double Y = Floor.Y - 3.9; Y < Floor.Y + 12.0; Y += 0.47)
		{
			const FIntVector Square(FMath::FloorToInt32((X - Floor.X) / 4.0), FMath::FloorToInt32((Y - Floor.Y) / 4.0), 0);
			FAAPiece Piece;
			Aim(EAAPieceType::Foundation, static_cast<uint8>(Checked & 3), FVector(X, Y, 0.0), Up, Build, Piece);
			const bool bTaken = Square.X >= 0 && Square.X < 2 && Square.Y >= 0 && Square.Y < 2;
			Expect(Piece.Origin == Floor + Square * 4 && Build->CanPlace(Piece) != bTaken, Piece, FVector(X, Y, 0.0), TEXT("Foundation not in its square"));
		}
	}
	TestEqual(TEXT("Wrong placements"), Wrong, 0);
	FAAPiece Far;
	Aim(EAAPieceType::Foundation, 0, FVector(-20.3, -9.6, 0.0), Up, Build, Far);
	TestEqual(TEXT("Far from any other a foundation is centred on the crosshair"), Far.Origin, FIntVector(-22, -12, 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolRoofHeightTest, "AboveAmbient.Tool.RoofsFindTheirHeight", AATests::Flags)
bool FAAToolRoofHeightTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(/*bWithFloor*/ false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	Build->SetVisualsEnabled(false);
	auto Place = [Build](EAAPieceType Type, int32 X, int32 Y, int32 Z, uint8 Rotation = 0) { return Build->PlacePiece(FAAPiece(Type, FIntVector(X, Y, Z), Rotation)); };
	auto RoofAt = [this, Build](const TCHAR* What, const FVector& At, const FVector& Normal, const FIntVector& Expected)
	{
		for (const EAAPieceType Type : { EAAPieceType::Roof, EAAPieceType::RoofVent })
		{
			FAAPiece Piece;
			TestTrue(What, Aim(Type, 3, At, Normal, Build, Piece));
			TestTrue(FString::Printf(TEXT("%s: %s, expected %d %d %d"), What, *ToText(Piece), Expected.X, Expected.Y, Expected.Z), Piece.Origin == Expected && Piece.Type == Type);
		}
	};
	const FVector OnFloor(1.0, 1.5, 0.05);
	const double Half = AABuild::GetHalfThickness(EAAPieceType::Wall);  // a wall reaches that far on both sides of the cells' faces
	FAAPiece None;
	TestFalse(TEXT("On bare ground there is no place for a roof"), Aim(EAAPieceType::Roof, 0, FVector(30.0, 30.0, 0.0), Up, Build, None));

	Place(EAAPieceType::Foundation, 0, 0, 0);
	RoofAt(TEXT("No walls: as high as one"), OnFloor, Up, FIntVector(0, 0, 4));
	const int32 East = Place(EAAPieceType::Wall, 4, 0, 0, 0);
	Place(EAAPieceType::BrickWall, 0, 4, 0, 1);
	Place(EAAPieceType::DoorWall, 0, 0, 0, 2);
	Place(EAAPieceType::WallVent, 0, 0, 0, 3);
	RoofAt(TEXT("Looking at the floor inside"), OnFloor, Up, FIntVector(0, 0, 4));
	RoofAt(TEXT("Looking at a wall from inside"), FVector(4.0 - Half, 2.0, 1.0), FVector(-1.0, 0.0, 0.0), FIntVector(0, 0, 4));
	RoofAt(TEXT("Looking at a wall from outside"), FVector(4.0 + Half, 2.0, 3.0), FVector(1.0, 0.0, 0.0), FIntVector(0, 0, 4));
	RoofAt(TEXT("Looking at a wall's top"), FVector(4.0 - Half * 0.5, 2.0, 4.0), Up, FIntVector(0, 0, 4));

	// One edge higher than the others does not lift the roof; two against two: the lower.
	Place(EAAPieceType::Wall, 4, 0, 4, 0);
	RoofAt(TEXT("One wall of two storeys"), OnFloor, Up, FIntVector(0, 0, 4));
	RoofAt(TEXT("but aimed at its top: there"), FVector(4.0 - Half * 0.5, 2.0, 8.0), Up, FIntVector(0, 0, 8));
	Place(EAAPieceType::Wall, 0, 0, 4, 2);
	RoofAt(TEXT("Two of two storeys"), OnFloor, Up, FIntVector(0, 0, 4));
	Place(EAAPieceType::Wall, 0, 4, 4, 1);
	RoofAt(TEXT("Three of two storeys"), OnFloor, Up, FIntVector(0, 0, 8));
	// With its lower wall gone, the east side is no wall that starts at the floor.
	Build->RemovePiece(East);
	RoofAt(TEXT("Two of two storeys, one of one"), OnFloor, Up, FIntVector(0, 0, 8));

	// Beside a roof, without walls of its own: as high as that one.
	Place(EAAPieceType::Roof, 0, 0, 8);
	Place(EAAPieceType::Foundation, 4, 0, 0);
	Place(EAAPieceType::Foundation, 8, 0, 0);
	Build->RemovePiece(Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Wall && Piece.Origin == FIntVector(4, 0, 4); })->Id);
	RoofAt(TEXT("Beside a roof"), FVector(6.0, 2.0, 0.05), Up, FIntVector(4, 0, 8));
	RoofAt(TEXT("Not beside it"), FVector(10.0, 2.0, 0.05), Up, FIntVector(8, 0, 4));
	RoofAt(TEXT("Looking up at the roof that is there"), FVector(1.0, 1.0, 8.0), FVector(0.0, 0.0, -1.0), FIntVector(0, 0, 8));

	// Looking a little past the edge of the floor still means that floor.
	RoofAt(TEXT("Just outside the floor"), FVector(9.0, 4.3, 0.0), Up, FIntVector(8, 0, 4));
	TestFalse(TEXT("A metre outside"), Aim(EAAPieceType::Roof, 0, FVector(9.0, 5.0, 0.0), Up, Build, None));

	// A wall in the open carries a roof behind it.
	Place(EAAPieceType::Wall, 20, 20, 0, 0);
	RoofAt(TEXT("On a wall in the open"), FVector(20.0 - Half * 0.5, 22.0, 4.0), Up, FIntVector(16, 20, 4));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolAgainstThingsTest, "AboveAmbient.Tool.MachinesStandAgainstThings", AATests::Flags)
bool FAAToolAgainstThingsTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(/*bWithFloor*/ false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	Build->SetVisualsEnabled(false);
	auto Place = [Build](EAAPieceType Type, int32 X, int32 Y, uint8 Rotation = 0) { return Build->PlacePiece(FAAPiece(Type, FIntVector(X, Y, 0), Rotation)); };
	// Walls around one foundation, and a crusher in the open, three metres along x and two along y.
	Place(EAAPieceType::Foundation, 0, 0);
	for (uint8 Edge = 0; Edge < 4; ++Edge)
	{
		Place(EAAPieceType::Wall, Edge == 0 ? 4 : 0, Edge == 1 ? 4 : 0, Edge);
	}
	Place(EAAPieceType::Crusher, 20, 20, 1);
	const double Half = AABuild::GetHalfThickness(EAAPieceType::Wall);
	const FAAGridBox Crusher = AABuild::GetCells(Build->GetPieces().Last());
	TestTrue(TEXT("The crusher is turned"), Crusher.Max == FIntVector(23, 22, 2));

	for (const EAAPieceType Type : { EAAPieceType::Stove, EAAPieceType::Bloomery, EAAPieceType::Kiln, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler, EAAPieceType::Store })
	{
		for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
		{
			auto Against = [&](const TCHAR* Where, const FVector& At, const FVector& Normal, int32 Axis, bool bAbove, int32 Side)
			{
				FAAPiece Piece;
				const bool bPlaced = Aim(Type, Rotation, At, Normal, Build, Piece);
				const FAAGridBox Cells = AABuild::GetCells(Piece);
				const bool bTouches = (bAbove ? Cells.Min[Axis] : Cells.Max[Axis]) == Side;
				const double Along = UAAEconomySubsystem::FootprintMiddle(Piece)[1 - Axis] - At[1 - Axis];
				TestTrue(FString::Printf(TEXT("%s: %s stands right against it"), Where, *ToText(Piece)), bPlaced && bTouches && Piece.Origin.Z == 0 && Piece.Rotation == Rotation && FMath::Abs(Along) <= 0.501);
			};
			// A wall reaches as far inwards as outwards from the faces it stands on.
			Against(TEXT("East wall, inside"), FVector(4.0 - Half, 1.7, 2.6), FVector(-1.0, 0.0, 0.0), 0, false, 4);
			Against(TEXT("East wall, outside"), FVector(4.0 + Half, 1.7, 0.4), FVector(1.0, 0.0, 0.0), 0, true, 4);
			Against(TEXT("West wall, inside"), FVector(Half, 1.7, 1.0), FVector(1.0, 0.0, 0.0), 0, true, 0);
			Against(TEXT("West wall, outside"), FVector(-Half, 1.7, 1.0), FVector(-1.0, 0.0, 0.0), 0, false, 0);
			Against(TEXT("North wall, inside"), FVector(1.7, 4.0 - Half, 1.0), FVector(0.0, -1.0, 0.0), 1, false, 4);
			Against(TEXT("South wall, outside"), FVector(1.7, -Half, 3.9), FVector(0.0, -1.0, 0.0), 1, false, 0);
			// A machine: at the side of its cells, also where its model stands back from them a little.
			Against(TEXT("Crusher, high x"), FVector(23.0, 21.2, 1.0), FVector(1.0, 0.0, 0.0), 0, true, 23);
			Against(TEXT("Crusher, low x"), FVector(20.15, 21.2, 1.0), FVector(-1.0, 0.0, 0.0), 0, false, 20);
			Against(TEXT("Crusher, high y"), FVector(21.4, 21.7, 1.5), FVector(0.0, 1.0, 0.0), 1, true, 22);
			Against(TEXT("Crusher, low y"), FVector(21.4, 20.0, 0.2), FVector(0.0, -1.0, 0.0), 1, false, 20);
		}
	}

	// A wall aimed at the side of a wall in the open means the wall itself; on top of it, the next one up.
	Place(EAAPieceType::Wall, -20, 10, 0);
	FAAPiece Piece;
	Aim(EAAPieceType::BrickWall, 1, FVector(-20.0 + Half, 12.0, 2.0), FVector(1.0, 0.0, 0.0), Build, Piece);
	TestEqual(TEXT("At its side"), ToText(Piece), ToText(FAAPiece(EAAPieceType::BrickWall, FIntVector(-20, 10, 0))));
	Aim(EAAPieceType::WallVent, 1, FVector(-20.0 - Half * 0.5, 12.0, 4.0), Up, Build, Piece);
	TestEqual(TEXT("On its top"), ToText(Piece), ToText(FAAPiece(EAAPieceType::WallVent, FIntVector(-20, 10, 4))));
	// Walls in the open keep the direction that R gave them.
	for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
	{
		Aim(EAAPieceType::BrickWall, Rotation, FVector(-10.2, -20.4, 0.0), Up, Build, Piece);
		TestEqual(TEXT("In the open"), Piece.Origin, (Rotation & 1) == 0 ? FIntVector(-10, -22, 0) : FIntVector(-12, -20, 0));
		TestEqual(TEXT("turned as chosen"), static_cast<int32>(Piece.Rotation), static_cast<int32>(Rotation));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolCornerTest, "AboveAmbient.Tool.MachinesFitIntoCorners", AATests::Flags)
bool FAAToolCornerTest::RunTest(const FString& Parameters)
{
	// An empty room of 8 x 8 m. Wherever one points at its floor, or at the foot of its walls, a machine has room.
	AATests::FTestWorld World(/*bWithFloor*/ false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	Build->SetVisualsEnabled(false);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(Index % 2 * 4, Index / 2 * 4, 0)));
		Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(Index / 2 * 8, Index % 2 * 4, 0), Index < 2 ? 2 : 0));
		Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(Index % 2 * 4, Index / 2 * 8, 0), Index < 2 ? 3 : 1));
	}
	const double Half = AABuild::GetHalfThickness(EAAPieceType::Wall);
	FRandomStream Random(1704);
	const TArray<EAAPieceType> Machines = { EAAPieceType::Stove, EAAPieceType::Bloomery, EAAPieceType::Kiln, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler, EAAPieceType::Store };
	int32 Moved = 0;
	for (int32 Try = 0; Try < 600; ++Try)
	{
		const EAAPieceType Type = Machines[Try % Machines.Num()];
		const uint8 Rotation = static_cast<uint8>(Random.RandRange(0, 3));
		FVector At(Random.FRandRange(Half, 8.0 - Half), Random.FRandRange(Half, 8.0 - Half), 0.0);
		FVector Normal = Up;
		if (Try % 3 == 0)
		{
			// At the inside of a wall.
			const int32 Axis = Random.RandRange(0, 1);
			const bool bHigh = Random.RandRange(0, 1) == 1;
			At[Axis] = bHigh ? 8.0 - Half : Half;
			At.Z = Random.FRandRange(0.0, 3.9);
			Normal = FVector::ZeroVector;
			Normal[Axis] = bHigh ? -1.0 : 1.0;
		}
		FAAPiece Piece;
		FString Why;
		const bool bFits = Aim(Type, Rotation, At, Normal, Build, Piece) && Build->CanPlace(Piece, &Why);
		const FAAGridBox Cells = AABuild::GetCells(Piece);
		const bool bHoldsPoint = At.X >= Cells.Min.X && At.X <= Cells.Max.X && At.Y >= Cells.Min.Y && At.Y <= Cells.Max.Y;
		if (!bFits || !bHoldsPoint || Piece.Rotation != Rotation)
		{
			AddError(FString::Printf(TEXT("Pointed at %s: %s (%s)"), *At.ToString(), *ToText(Piece), *Why));
			return false;
		}
		// It goes no farther than it must: without the walls it would stand at most a metre away.
		FAAPiece Free;
		Aim(Type, Rotation, At, Normal, nullptr, Free);
		const FIntVector Step = Piece.Origin - Free.Origin;
		TestTrue(TEXT("At most a metre"), FMath::Abs(Step.X) <= 1 && FMath::Abs(Step.Y) <= 1);
		TestTrue(TEXT("and only if something is in the way"), Step == FIntVector::ZeroValue || !Build->CanPlace(Free) || Normal != Up);
		Moved += Step != FIntVector::ZeroValue ? 1 : 0;
	}
	TestTrue(TEXT("That happens"), Moved > 100);

	// Between two machines with two metres between them, a press finds its place, and an assembler does not.
	Build->PlacePiece(FAAPiece(EAAPieceType::Press, FIntVector(0, 0, 0)));
	Build->PlacePiece(FAAPiece(EAAPieceType::Press, FIntVector(4, 0, 0)));
	for (double X = 2.05; X < 4.0; X += 0.1)
	{
		FAAPiece Piece;
		Aim(EAAPieceType::Press, 0, FVector(X, 0.4, 0.0), Up, Build, Piece);
		TestEqual(TEXT("Between the two"), ToText(Piece), ToText(FAAPiece(EAAPieceType::Press, FIntVector(2, 0, 0))));
		Aim(EAAPieceType::Assembler, 0, FVector(X, 0.4, 0.0), Up, Build, Piece);
		FString Why;
		TestTrue(TEXT("No room"), !Build->CanPlace(Piece, &Why));
		TestTrue(FString::Printf(TEXT("and why: %s"), *Why), Why.StartsWith(TEXT("In the way: ")));
	}
	return true;
}

/** The hut of the spec, 8 x 12 m, built by a player who stands in two places. Returns the pieces and the goods it left. */
static bool BuildHut(FAutomationTestBase& Test, FToolRig& Rig, bool bInRows)
{
	// Each strip of pieces: from the middle of its first to the middle of its last.
	auto Lay = [&](const FVector& First, const FVector& Last)
	{
		if (bInRows)
		{
			Rig.Sweep(First, Last);
			return;
		}
		const int32 Steps = FMath::RoundToInt32((Last - First).Size() / 4.0);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const FVector At = First + (Last - First) * (Steps > 0 ? static_cast<double>(Step) / Steps : 0.0);
			Rig.LookAt(At.X, At.Y, At.Z);
			Rig.Click();
		}
	};

	// The floor, from its edge.
	Rig.WalkTo(0.0, -0.5);
	Rig.Tap(EKeys::One);
	Lay(FVector(-2.0, 2.0, 0.0), FVector(-2.0, 10.0, 0.0));
	Lay(FVector(2.0, 2.0, 0.0), FVector(2.0, 10.0, 0.0));
	Test.TestEqual(TEXT("Six foundations"), Rig.Build->CountPieces(EAAPieceType::Foundation), 6);

	// Everything else from the middle of the floor. The walls: just looking where they will stand.
	Rig.WalkTo(0.3, 6.1);
	Rig.Tap(EKeys::Two);
	Lay(FVector(-4.0, 2.0, 1.5), FVector(-4.0, 10.0, 1.5));
	Lay(FVector(4.0, 2.0, 1.5), FVector(4.0, 10.0, 1.5));
	Lay(FVector(-2.0, 0.0, 1.5), FVector(2.0, 0.0, 1.5));
	Lay(FVector(2.0, 12.0, 1.5), FVector(2.0, 12.0, 1.5));
	Rig.Tap(EKeys::Three);
	Lay(FVector(-2.0, 12.0, 1.5), FVector(-2.0, 12.0, 1.5));
	Test.TestEqual(TEXT("Nine walls"), Rig.Build->CountPieces(EAAPieceType::Wall), 9);
	Test.TestEqual(TEXT("and one with a door"), Rig.Build->CountPieces(EAAPieceType::DoorWall), 1);

	// The roof, looking up at where it will be.
	Rig.Tap(EKeys::Four);
	Lay(FVector(-2.0, 2.0, 4.0), FVector(-2.0, 10.0, 4.0));
	Lay(FVector(2.0, 2.0, 4.0), FVector(2.0, 10.0, 4.0));
	return Test.TestEqual(TEXT("Six roofs"), Rig.Build->CountPieces(EAAPieceType::Roof), 6);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolHutTest, "AboveAmbient.Tool.AHutByHand", AATests::Flags)
bool FAAToolHutTest::RunTest(const FString& Parameters)
{
	TArray<FString> Expected;
	for (int32 X = -4; X < 4; X += 4)
	{
		for (int32 Y = 0; Y < 12; Y += 4)
		{
			Expected.Add(ToText(FAAPiece(EAAPieceType::Foundation, FIntVector(X, Y, 0))));
			Expected.Add(ToText(FAAPiece(EAAPieceType::Roof, FIntVector(X, Y, 4))));
		}
		Expected.Add(ToText(FAAPiece(EAAPieceType::Wall, FIntVector(X, 0, 0), 3)));
		Expected.Add(ToText(FAAPiece(X < 0 ? EAAPieceType::DoorWall : EAAPieceType::Wall, FIntVector(X, 12, 0), 1)));
	}
	for (int32 Y = 0; Y < 12; Y += 4)
	{
		Expected.Add(ToText(FAAPiece(EAAPieceType::Wall, FIntVector(-4, Y, 0), 2)));
		Expected.Add(ToText(FAAPiece(EAAPieceType::Wall, FIntVector(4, Y, 0), 0)));
	}
	Expected.Sort();

	for (const bool bInRows : { false, true })
	{
		const TCHAR* How = bInRows ? TEXT("in rows") : TEXT("piece by piece");
		FToolRig Rig(UAAEconomySubsystem::StartingGoods());
		if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
		{
			return false;
		}
		Rig.Seconds = 0.0;
		BuildHut(*this, Rig, bInRows);
		TestEqual(FString::Printf(TEXT("The whole hut, %s"), How), AllPieces(Rig.Build), FString::Join(Expected, TEXT("\n")));
		// 6 x 16 + 9 x 48 + 58 + 6 x 48 = 874 kg timber and 2 rods, of 1,000 kg and 24.
		TestEqual(TEXT("What is left"), Rig.Stock(), FString(TEXT("126 kg timber, 150 kg charcoal, 260 kg ore, 80 kg crushed ore, 22 rods")));
		AddInfo(FString::Printf(TEXT("A hut of 8 x 12 m %s: %d times the button, %.0f s at half a turn a second"), How, Rig.Clicks, Rig.Seconds));
		TestTrue(TEXT("In less than two minutes"), Rig.Seconds < 120.0);
		TestEqual(TEXT("Times the button was pressed"), Rig.Clicks, bInRows ? 9 : 22);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolRoofFromAnywhereTest, "AboveAmbient.Tool.ARoofFromTheGround", AATests::Flags)
bool FAAToolRoofFromAnywhereTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(UAAEconomySubsystem::StartingGoods());
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	// Two foundations with walls around both.
	for (int32 Y = 0; Y < 8; Y += 4)
	{
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(0, Y, 0)));
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(0, Y, 0), 2));
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(4, Y, 0), 0));
	}
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(0, 0, 0), 3));
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(0, 8, 0), 1));

	struct FLook
	{
		const TCHAR* What;
		FVector2D Stand;
		FVector At;
		int32 RoofY;  // -1: no place
	};
	const FLook Looks[] = {
		{ TEXT("inside, at the floor ahead"), { 2.0, 1.5 }, { 2.0, 6.0, 0.05 }, 4 },
		{ TEXT("inside, at his own feet"), { 2.0, 1.5 }, { 2.0, 1.6, 0.05 }, 0 },
		{ TEXT("inside, at the wall ahead, low"), { 2.0, 1.5 }, { 2.0, 7.8, 0.6 }, 4 },
		{ TEXT("inside, at the wall ahead, high"), { 2.0, 1.5 }, { 2.0, 7.8, 3.7 }, 4 },
		{ TEXT("inside, at the wall beside him"), { 2.0, 1.5 }, { 3.8, 1.5, 1.6 }, 0 },
		{ TEXT("inside, up at the sky over him"), { 2.0, 1.5 }, { 2.1, 1.6, 4.0 }, 0 },
		{ TEXT("inside, up at the sky over the other half"), { 2.0, 1.5 }, { 2.0, 6.0, 4.0 }, 4 },
		{ TEXT("outside, at the near wall"), { 2.0, -5.0 }, { 2.0, 0.0, 1.0 }, 0 },
		{ TEXT("outside, at the long side"), { 9.0, 6.0 }, { 4.0, 6.0, 2.0 }, 4 },
		{ TEXT("outside, at the ground far from it"), { 9.0, -6.0 }, { 9.0, -9.0, 0.0 }, -1 },
		{ TEXT("outside, at the sky"), { 9.0, -6.0 }, { 9.0, -9.0, 20.0 }, -1 },
	};
	for (const EAAPieceType Type : { EAAPieceType::Roof, EAAPieceType::RoofVent })
	{
		Rig.Tool->SelectPiece(Type);
		for (const FLook& Look : Looks)
		{
			const FString What = FString::Printf(TEXT("%s, %s"), AABuild::TypeId(Type), Look.What);
			Rig.WalkTo(Look.Stand.X, Look.Stand.Y);
			Rig.LookAt(Look.At.X, Look.At.Y, Look.At.Z);
			if (Look.RoofY < 0)
			{
				TestFalse(What + TEXT(": no place"), Rig.Tool->HasCandidate());
				TestFalse(What + TEXT(": and why"), Rig.Tool->GetBlockedReason().IsEmpty());
				continue;
			}
			TestEqual(What, ToText(Rig.Tool->GetCandidate()), ToText(FAAPiece(Type, FIntVector(0, Look.RoofY, 4))));
			TestTrue(FString::Printf(TEXT("%s: it fits (%s)"), *What, *Rig.Tool->GetBlockedReason()), Rig.Tool->IsCandidateValid() && Rig.Tool->IsGhostGreen());
		}
	}

	// Once it is on, the same look says that a roof is there.
	Rig.WalkTo(2.0, 1.5);
	Rig.Tool->SelectPiece(EAAPieceType::Roof);
	Rig.LookAt(2.1, 1.6, 4.0);
	Rig.Click();
	TestEqual(TEXT("One roof"), Rig.Build->CountPieces(EAAPieceType::Roof), 1);
	TestTrue(TEXT("Its place is not shown as an error while the crosshair stays"), Rig.Tool->IsOnLastPlaced() && Rig.Tool->GetVisibleGhostParts() == 0);
	Rig.LookAt(2.0, 6.0, 0.05);
	TestTrue(TEXT("The other half is free"), Rig.Tool->IsCandidateValid());
	Rig.LookAt(2.1, 1.6, 4.0);
	TestTrue(TEXT("Back at the roof: taken, in red"), Rig.Tool->HasCandidate() && !Rig.Tool->IsCandidateValid() && !Rig.Tool->IsOnLastPlaced() && Rig.Tool->GetVisibleGhostParts() > 0 && !Rig.Tool->IsGhostGreen());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolRowsTest, "AboveAmbient.Tool.RowsArePaidPieceByPiece", AATests::Flags)
bool FAAToolRowsTest::RunTest(const FString& Parameters)
{
	// Timber for two foundations and a half.
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 40.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	auto Foundations = [&Rig]() { return Rig.Build->CountPieces(EAAPieceType::Foundation); };
	Rig.WalkTo(-6.0, -4.0);
	Rig.Tap(EKeys::One);
	Rig.LookAt(-10.0, 0.0, 0.0);
	Rig.Press(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestEqual(TEXT("The first piece stands as soon as the button is down"), Foundations(), 1);
	Rig.LookAt(2.0, 0.0, 0.0);
	TestEqual(TEXT("While it is held the others are only shown"), Foundations(), 1);
	TestEqual(TEXT("as many as can be paid"), Rig.Tool->GetRow().Num(), 1);
	TestEqual(TEXT("and the next in red"), Rig.Tool->GetVisibleGhostParts(), 2);
	TestFalse(TEXT("So the ghost is not all green"), Rig.Tool->IsGhostGreen());
	TestEqual(TEXT("It says why"), Rig.Tool->GetBlockedReason(), FString(TEXT("8 kg timber missing")));
	TestEqual(TEXT("Only the first is paid for"), Rig.Stock(), FString(TEXT("24 kg timber")));
	Rig.Release(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestEqual(TEXT("The row ends where the timber does"), Foundations(), 2);
	TestEqual(TEXT("Two are paid for"), Rig.Stock(), FString(TEXT("8 kg timber")));
	TestEqual(TEXT("and it still says why"), Rig.Tool->GetBlockedReason(), FString(TEXT("8 kg timber missing")));
	TestFalse(TEXT("The row is over"), Rig.Tool->IsLayingRow());

	// One click is one piece, however long, if the view rests; and a quick one, however far the view goes.
	Rig.Heat->PutGoods(Rig.StoreId, FAAGoods({ { TEXT("timber"), 1000.0 } }));
	Rig.LookAt(-10.0, 4.0, 0.0);
	TestTrue(FString::Printf(TEXT("%s fits (%s)"), *ToText(Rig.Tool->GetCandidate()), *Rig.Tool->GetBlockedReason()), Rig.Tool->IsCandidateValid());
	Rig.Press(EKeys::LeftMouseButton);
	Rig.Wait(1.5);
	TestTrue(TEXT("The button is held"), Rig.Tool->IsLayingRow());
	Rig.Release(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestEqual(TEXT("Held for long without moving: one piece"), Foundations(), 3);
	Rig.LookAt(-6.0, 4.0, 0.0);
	Rig.Click();
	Rig.LookAt(2.0, 4.0, 0.0);
	TestEqual(TEXT("A click, then moving on: one piece"), Foundations(), 4);

	// A row passes over what stands there, and stays in line though the hand does not.
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(-4, 6, 0)));
	const FIntVector First(-12, 6, 0);
	Rig.WalkTo(-6.0, 1.0);
	Rig.LookAt(-10.0, 8.0, 0.0);
	TestEqual(TEXT("The first of the third row"), Rig.Tool->GetCandidate().Origin, First);
	Rig.Press(EKeys::LeftMouseButton);
	Rig.LookAt(-10.0, 0.5, 0.0);
	Rig.LookAt(-6.0, 9.5, 0.0);
	Rig.LookAt(1.0, 3.0, 0.0);
	TestEqual(TEXT("Two more: the third was there"), Rig.Tool->GetRow().Num(), 2);
	Rig.LookAt(1.0, 5.0, 20.0);
	TestEqual(TEXT("Raising the view over the horizon: as far as the arm reaches"), Rig.Tool->GetRow().Num(), 3);
	Rig.LookAt(-20.0, 5.0, 40.0);
	TestEqual(TEXT("The sky changes nothing"), Rig.Tool->GetRow().Num(), 3);
	Rig.LookAt(-10.0, 8.0, 0.0);
	TestEqual(TEXT("Back at the first: no row"), Rig.Tool->GetRow().Num(), 0);
	Rig.LookAt(1.0, 8.0, 0.0);
	Rig.Release(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestEqual(TEXT("Three more: the fourth was there"), Foundations(), 4 + 1 + 3);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FIntVector At = First + FIntVector(4 * Index, 0, 0);
		TestTrue(TEXT("In line"), Rig.Build->GetPieces().ContainsByPredicate([&At](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Foundation && Piece.Origin == At; }));
	}
	// Opening a window, or putting the tool away, forgets the row.
	for (const FKey& Key : { EKeys::B, EKeys::Q, EKeys::R })
	{
		const int32 Before = Foundations();
		Rig.LookAt(-10.0, -4.0, 0.0);
		Rig.Press(EKeys::LeftMouseButton);
		Rig.LookAt(-2.0, -4.0, 0.0);
		TestEqual(TEXT("Two would follow"), Rig.Tool->GetRow().Num(), 2);
		Rig.Tap(Key);
		TestFalse(Key.ToString() + TEXT(" ends the row"), Rig.Tool->IsLayingRow() || Rig.Tool->GetRow().Num() > 0);
		Rig.Release(EKeys::LeftMouseButton);
		Rig.Wait(0.1);
		TestEqual(TEXT("Only the first was built"), Foundations(), Before + 1);
		Rig.Economy->Remove(Rig.Build->GetPieces().Last().Id);
		if (Key == EKeys::B)
		{
			Rig.Tap(EKeys::B);
		}
		Rig.Tool->SelectPiece(EAAPieceType::Foundation);
	}

	// Walls end where the floor does: the button is held and the view goes on past the corner.
	Rig.WalkTo(-6.0, 5.0);
	Rig.Tap(EKeys::Two);
	Rig.Sweep(FVector(-10.0, 10.0, 1.5), FVector(9.0, 10.0, 1.5));
	TestEqual(TEXT("Four walls along four foundations"), Rig.Build->CountPieces(EAAPieceType::Wall), 4);
	TestFalse(TEXT("None beyond"), Rig.Build->GetPieces().ContainsByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Wall && Piece.Origin.X >= 4; }));

	// Doors and machines never come in rows.
	Rig.Economy->AddCrates(EAAPieceType::Stove, 5);
	Rig.WalkTo(-6.0, 5.0);
	Rig.Tap(EKeys::Five);
	Rig.Sweep(FVector(-9.5, 7.5, 0.05), FVector(-3.5, 7.5, 0.05));
	TestEqual(TEXT("One stove"), Rig.Build->CountPieces(EAAPieceType::Stove), 1);
	TestEqual(TEXT("Four crates left"), Rig.Economy->GetCrates(EAAPieceType::Stove), 4);
	Rig.Heat->PutGoods(Rig.StoreId, FAAGoods({ { TEXT("iron_rod"), 10.0 } }));
	Rig.Tap(EKeys::Three);
	Rig.Sweep(FVector(-12.0, 4.0, 1.5), FVector(-12.0, 8.0, 1.5));
	TestEqual(TEXT("One door"), Rig.Build->CountPieces(EAAPieceType::DoorWall), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolReasonsTest, "AboveAmbient.Tool.SaysWhyAndWhatItCosts", AATests::Flags)
bool FAAToolReasonsTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 100.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	UAABuildToolComponent* Tool = Rig.Tool;
	Rig.WalkTo(0.0, -4.0);

	// What is missing, before anything is clicked. The ghost is red, and a click does nothing.
	Tool->SelectPiece(EAAPieceType::Bloomery);
	Rig.LookAt(0.0, 0.0, 0.0);
	TestTrue(TEXT("There is a place"), Tool->HasCandidate());
	TestEqual(TEXT("What is missing"), Tool->GetBlockedReason(), Tool->GetPayment().Why.ToString());
	TestTrue(TEXT("27 bricks are missing: ") + Tool->GetBlockedReason(), Tool->GetBlockedReason().Contains(TEXT("27 bricks")) && Tool->GetBlockedReason().EndsWith(TEXT("missing")));
	TestTrue(TEXT("The ghost is red"), Tool->GetVisibleGhostParts() > 0 && !Tool->IsGhostGreen());
	Rig.Click();
	TestEqual(TEXT("Nothing was built"), Rig.Build->CountPieces(EAAPieceType::Bloomery), 0);

	// With a crate the same place is fine.
	Rig.Economy->AddCrates(EAAPieceType::Bloomery, 1);
	Rig.Wait(0.05);
	TestTrue(TEXT("From its crate"), Tool->IsCandidateValid() && Tool->IsGhostGreen() && Tool->GetPayment().bFromCrate);
	Rig.Click();
	TestEqual(TEXT("Built"), Rig.Build->CountPieces(EAAPieceType::Bloomery), 1);
	TestEqual(TEXT("The crate is empty"), Rig.Economy->GetCrates(EAAPieceType::Bloomery), 0);
	TestTrue(TEXT("and so is the hand: nothing covers the new bloomery"), Tool->IsAway() && Tool->GetVisibleGhostParts() == 0);

	// As long as there is something for another one, it stays in the hand.
	Rig.Economy->AddCrates(EAAPieceType::Stove, 2);
	Tool->SelectPiece(EAAPieceType::Stove);
	Rig.LookAt(3.0, -2.0, 0.0);
	Rig.Click();
	TestTrue(TEXT("The second stove is in the hand"), Tool->GetSelected() == EAAPieceType::Stove);
	Rig.LookAt(-3.0, -2.0, 0.0);
	Rig.Click();
	TestEqual(TEXT("Two stoves stand"), Rig.Build->CountPieces(EAAPieceType::Stove), 2);
	TestTrue(TEXT("and the hand is empty"), Tool->IsAway());
	TArray<int32> Stoves;
	for (const FAAPiece& Piece : Rig.Build->GetPieces())
	{
		if (Piece.Type == EAAPieceType::Stove)
		{
			Stoves.Add(Piece.Id);
		}
	}
	for (const int32 Id : Stoves)
	{
		Rig.Build->RemovePiece(Id);
	}

	// What stands in the way comes before what is missing: two metres are free there, and an assembler takes three.
	const int32 Beside = Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Press, FIntVector(3, -1, 0)));
	Tool->SelectPiece(EAAPieceType::Assembler);
	Rig.LookAt(2.0, 0.0, 0.0);
	Rig.Wait(0.05);
	const FString Blocked = Tool->GetBlockedReason();
	TestTrue(TEXT("Blocked by the bloomery or the press: ") + Blocked, !Tool->IsCandidateValid() && Blocked.StartsWith(TEXT("In the way: ")));
	Rig.Build->RemovePiece(Beside);
	Tool->SelectPiece(EAAPieceType::Press);
	Rig.LookAt(0.0, -1.2, 0.0);
	Rig.Wait(0.05);
	TestTrue(TEXT("Beside the bloomery there is room: ") + Tool->GetBlockedReason(), !Tool->IsCandidateValid() && Tool->GetBlockedReason().Contains(TEXT("missing")));

	// Which pieces R turns where the crosshair is.
	TestTrue(TEXT("R turns a machine"), Tool->CanTurn());
	Tool->SelectPiece(EAAPieceType::Foundation);
	Rig.LookAt(-6.0, -2.0, 0.0);
	TestFalse(TEXT("R does not turn a foundation"), Tool->CanTurn());
	Rig.Click();
	Tool->SelectPiece(EAAPieceType::Wall);
	Rig.LookAt(-5.0, -2.0, 0.05);
	TestTrue(TEXT("A wall at the foundation"), Tool->HasCandidate());
	TestFalse(TEXT("R does not turn a wall at a foundation's edge"), Tool->CanTurn());
	Rig.LookAt(4.0, -3.0, 0.0);
	TestTrue(TEXT("R turns a wall in the open"), Tool->CanTurn());
	const FAAPiece Before = Tool->GetCandidate();
	Rig.Tap(EKeys::R);
	TestTrue(TEXT("and it does"), Tool->GetCandidate().Rotation != Before.Rotation);

	// No place at all: still what it costs and whether that is there.
	Rig.LookAt(0.0, -4.0, 30.0);
	TestFalse(TEXT("The sky is no place"), Tool->HasCandidate());
	TestEqual(TEXT("Why"), Tool->GetBlockedReason(), FString(TEXT("Nothing within reach")));
	TestTrue(TEXT("The payment is known"), Tool->GetPayment().bPossible && Tool->GetPayment().StoreId == Rig.StoreId);
	Tool->SelectPiece(EAAPieceType::Roof);
	Rig.LookAt(6.0, -6.0, 0.0);
	TestEqual(TEXT("A roof on bare ground"), Tool->GetBlockedReason(), FString(TEXT("No foundation or wall there")));

	// What is taken into the hand looks at the player if it has a front, and stands across his view if it is a wall.
	const FVector2D Views[] = { { 6.0, -4.0 }, { 0.0, 2.0 }, { -6.0, -4.0 }, { 0.0, -10.0 } };  // to +X, +Y, -X, -Y
	for (int32 Quarter = 0; Quarter < 4; ++Quarter)
	{
		Tool->PutAway();
		Rig.LookAt(Views[Quarter].X, Views[Quarter].Y, 0.0);
		const FVector Ahead = FVector(Views[Quarter].X, Views[Quarter].Y + 4.0, 0.0).GetSafeNormal();
		Tool->SelectPiece(EAAPieceType::BrickWall);
		TestTrue(TEXT("A wall's outer side looks away from him"), FVector(AABuild::WallNormal(Tool->GetRotation())).Equals(Ahead));
		Tool->SelectPiece(EAAPieceType::Press);
		Rig.Wait(0.05);
		FVector Mark;
		if (TestTrue(TEXT("A press in the hand"), Tool->GetFrontMark(Mark)))
		{
			const FVector ToFront = AABuild::WorldToGrid(Mark) - UAAEconomySubsystem::FootprintMiddle(Tool->GetCandidate());
			TestTrue(TEXT("Its front looks at him"), FVector::DotProduct(ToFront, Ahead) < -0.9);
		}
	}

	// The front mark is before the front, however the machine is turned: +Y, -X, -Y, +X.
	Rig.LookAt(5.5, -2.5, 0.0);
	Tool->SelectPiece(EAAPieceType::Assembler);
	Rig.Wait(0.05);
	for (int32 Turn = 0; Turn < 4; ++Turn)
	{
		FVector Mark;
		if (TestTrue(TEXT("The front is marked"), Tool->GetFrontMark(Mark)))
		{
			const FAAPiece& Piece = Tool->GetCandidate();
			const FAAGridBox Cells = AABuild::GetCells(Piece);
			const FVector Out = AABuild::WorldToGrid(Mark) - (FVector(Cells.Min) + FVector(Cells.Max)) * 0.5;
			const FVector Fronts[] = { FVector(0.0, 1.0, 0.0), FVector(-1.0, 0.0, 0.0), FVector(0.0, -1.0, 0.0), FVector(1.0, 0.0, 0.0) };
			const FVector Front = Fronts[Piece.Rotation & 3];
			const double HalfDepth = 1.5;
			TestTrue(FString::Printf(TEXT("%s: its front mark is %.2f m before its middle"), *ToText(Piece), FVector::DotProduct(Out, Front)),
				FVector::DotProduct(Out, Front) > HalfDepth && FVector::DotProduct(Out, Front) < HalfDepth + 1.2 && FMath::Abs(Out.X * Front.Y + Out.Y * Front.X) < 0.01);
		}
		Rig.Tap(EKeys::R);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolGhostTest, "AboveAmbient.Tool.TheGhostHasTheShape", AATests::Flags)
bool FAAToolGhostTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 1000.0 }, { TEXT("iron_rod"), 100.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	UAABuildToolComponent* Tool = Rig.Tool;
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(0, 0, 0)));
	Rig.WalkTo(2.0, -4.0);
	Rig.LookAt(2.0, 2.0, 0.0);
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		if (!UAAEconomySubsystem::CanBeBuilt(Type))
		{
			continue;
		}
		const FString Name = AABuild::TypeId(Type);
		Tool->SelectPiece(Type);
		Rig.Wait(0.1);
		if (!TestTrue(Name + TEXT(" follows the crosshair"), Tool->HasCandidate()))
		{
			continue;
		}
		TArray<FAAPiecePart> Parts;
		AABuild::GetParts(Tool->GetCandidate(), Parts);
		int32 Fixed = 0;
		for (const FAAPiecePart& Part : Parts)
		{
			Fixed += Part.Moves() ? 0 : 1;
		}
		const FAAMachineModels& Models = FAAMachineModels::Get();
		const FAAMachineModel* Model = Models.IsAvailable() ? Models.Find(AABuild::ModelName(Type)) : nullptr;
		TestEqual(Name + TEXT(": a machine by its model, a door and a vent as holes"), Tool->GetVisibleGhostParts(), Model ? 1 + Model->Parts.Num() : Fixed);
		TestEqual(Name + TEXT(": only what has an opening leaves something out"), Fixed < Parts.Num(), AABuild::HasOpening(Type));
	}

	// In red over a piece that is to be removed, with everything it has.
	const int32 DoorId = Rig.Build->PlacePiece(FAAPiece(EAAPieceType::DoorWall, FIntVector(0, 0, 0), 3));
	Rig.Tap(EKeys::Seven);
	Rig.LookAt(2.0, 0.0, 3.0);
	const FAAPiece* Door = Tool->GetRemoveTargetId() == DoorId ? Rig.Build->FindPiece(DoorId) : nullptr;
	if (TestTrue(TEXT("The wall with the door can be removed"), Door && Door->Type == EAAPieceType::DoorWall))
	{
		TArray<FAAPiecePart> Parts;
		AABuild::GetParts(*Door, Parts);
		TestEqual(TEXT("All of it is marked"), Tool->GetVisibleGhostParts(), Parts.Num());
	}

#if WITH_EDITORONLY_DATA
	// Its colours are those of the screen: by day, and in a dark hut to which the eye has got used.
	const UMaterial* Ghost = LoadObject<UMaterial>(nullptr, TEXT("/Game/Materials/M_AA_Ghost.M_AA_Ghost"));
	TestTrue(TEXT("The preview does not glare in the dark"), Ghost && Ghost->GetExpressions().ContainsByPredicate(
		[](const TObjectPtr<UMaterialExpression>& Expression) { return Expression && Expression->GetClass()->GetName() == TEXT("MaterialExpressionEyeAdaptationInverse"); }));
#endif
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolVisorTest, "AboveAmbient.Tool.TheVisorShowsTheSame", AATests::Flags)
bool FAAToolVisorTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 500.0 } }));
	AAAHUD* Hud = Rig.IsReady() ? Cast<AAAHUD>(Rig.Controller->GetHUD()) : nullptr;
	if (!TestNotNull(TEXT("A player with a build tool and a HUD"), Hud))
	{
		return false;
	}
	UAABuildToolComponent* Tool = Rig.Tool;
	Rig.Controller->GetVisor()->SetVisorEnabled(true);
	// The outlines come before everything else on the screen, and each line twice: its dark edge and itself.
	auto Outlined = [&Rig, Hud]()
	{
		FAAHudPainter Painter(1920.0, 1080.0);
		Painter.SetProjection([&Rig](const FVector& WorldCm, FVector2D& Out)
		{
			FVector Eye;
			FVector Direction;
			Rig.Player->GetAim(Eye, Direction);
			const FVector Local = Direction.Rotation().UnrotateVector(WorldCm - Eye);
			Out = FVector2D(960.0 + 960.0 * Local.Y / Local.X, 540.0 - 960.0 * Local.Z / Local.X);
			return Local.X > 1.0;
		});
		Hud->DrawAll(Painter);
		const TArray<FAAHudPainter::FMark>& Marks = Painter.GetMarks();
		int32 Lines = 0;
		while (Marks.IsValidIndex(2 * Lines + 1) && Marks[2 * Lines].Text.IsEmpty() && Marks[2 * Lines].Area == Marks[2 * Lines + 1].Area)
		{
			++Lines;
		}
		return Lines;
	};
	TestEqual(TEXT("Nothing in the hand, no outline"), Outlined(), 0);

	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(0, 0, 0)));
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(4, 0, 0)));
	Rig.WalkTo(3.0, -6.0);
	Rig.Tap(EKeys::Two);
	Rig.LookAt(2.0, 0.3, 0.05);
	const int32 One = Outlined();
	TestTrue(TEXT("A wall that fits"), Tool->IsCandidateValid() && One > 0);

	// A row: all of it.
	Rig.Press(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestEqual(TEXT("Nothing over the wall that has just been built"), Outlined(), 0);
	TestEqual(TEXT("as without the visor"), Tool->GetVisibleGhostParts(), 0);
	Rig.LookAt(6.0, 0.3, 0.05);
	TestTrue(TEXT("The rest of the row"), Tool->GetRow().Num() == 1 && Outlined() > 0);
	Rig.Release(EKeys::LeftMouseButton);
	Rig.Wait(0.05);
	TestEqual(TEXT("Two walls"), Rig.Build->CountPieces(EAAPieceType::Wall), 2);

	// What can be removed, and the station's store, which can't.
	Rig.Tap(EKeys::Seven);
	Rig.LookAt(2.0, 0.0, 2.0);
	TestTrue(TEXT("A wall that would be removed"), Tool->GetRefund().bPossible && Outlined() > 0);
	Rig.WalkTo(8.0, 5.0);
	Rig.LookAt(12.5, 5.0, 0.8);
	TestEqual(TEXT("The station's store"), Tool->GetRemoveTargetId(), Rig.StoreId);
	TestTrue(TEXT("is not marked"), Tool->GetVisibleGhostParts() == 0 && Outlined() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolRemoveTest, "AboveAmbient.Tool.RemovingSaysWhatComesBack", AATests::Flags)
bool FAAToolRemoveTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 200.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	UAABuildToolComponent* Tool = Rig.Tool;
	Rig.WalkTo(0.0, -4.0);
	Rig.Tap(EKeys::Two);
	Rig.LookAt(0.0, 0.0, 0.0);
	Rig.Tap(EKeys::R);
	Rig.Click();
	TestEqual(TEXT("A wall for 48 kg"), Rig.Stock(), FString(TEXT("152 kg timber")));

	Rig.Tap(EKeys::Seven);
	TestTrue(TEXT("The wall is marked in red"), Tool->GetRemoveTargetId() != 0 && Tool->GetVisibleGhostParts() > 0 && !Tool->IsGhostGreen());
	TestEqual(TEXT("What comes back"), Tool->GetRefund().Paid.ToText().ToString(), FString(TEXT("48 kg timber")));
	TestTrue(TEXT("No reason against it"), Tool->GetRefund().bPossible && Tool->GetBlockedReason().IsEmpty());
	Rig.Click();
	TestEqual(TEXT("The wall is gone"), Rig.Build->CountPieces(EAAPieceType::Wall), 0);
	TestEqual(TEXT("The timber is back"), Rig.Stock(), FString(TEXT("200 kg timber")));
	TestTrue(TEXT("Nothing more under the crosshair"), Tool->GetRemoveTargetId() == 0 && Tool->GetVisibleGhostParts() == 0);
	Rig.Click();

	// The station's store: no mark, a reason, and a click changes nothing.
	Rig.WalkTo(8.0, 5.0);
	Rig.LookAt(12.5, 5.0, 0.8);
	TestEqual(TEXT("It points at the store"), Tool->GetRemoveTargetId(), Rig.StoreId);
	TestFalse(TEXT("which can't be removed"), Tool->GetRefund().bPossible);
	TestEqual(TEXT("Why"), Tool->GetBlockedReason(), FString(TEXT("The station's store can't be removed")));
	TestEqual(TEXT("so it is not marked"), Tool->GetVisibleGhostParts(), 0);
	Rig.Click();
	TestEqual(TEXT("It is still there"), Rig.Build->CountPieces(EAAPieceType::Store), 1);

	// A machine from its crate goes back into it.
	Rig.Economy->AddCrates(EAAPieceType::Press, 1);
	Tool->SelectPiece(EAAPieceType::Press);
	Rig.LookAt(8.0, 9.0, 0.0);
	Rig.Click();
	TestEqual(TEXT("The crate is used"), Rig.Economy->GetCrates(EAAPieceType::Press), 0);
	Tool->SelectRemove();
	Rig.LookAt(8.0, 9.0, 0.8);
	TestTrue(TEXT("It goes back into its crate"), Tool->GetRefund().bPossible && Tool->GetRefund().bToCrate);
	Rig.Click();
	TestEqual(TEXT("The crate is back"), Rig.Economy->GetCrates(EAAPieceType::Press), 1);
	TestEqual(TEXT("The store as before"), Rig.Stock(), FString(TEXT("200 kg timber")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolInPlaceOfTest, "AboveAmbient.Tool.AnotherKindInPlaceOfAWall", AATests::Flags)
bool FAAToolInPlaceOfTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 1000.0 }, { TEXT("iron_rod"), 12.0 }, { TEXT("brick"), 40.0 }, { TEXT("quicklime"), 60.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	UAABuildToolComponent* Tool = Rig.Tool;
	// A hut of 4 x 12 m with a door in the middle of its west side, all of it paid for.
	bool bAll = true;
	auto Put = [&](EAAPieceType Type, const FIntVector& At, uint8 Turn = 0) { bAll &= Rig.Economy->Build(FAAPiece(Type, At, Turn)) != 0; };
	for (int32 Y = 0; Y < 12; Y += 4)
	{
		Put(EAAPieceType::Foundation, FIntVector(0, Y, 0));
		Put(Y == 4 ? EAAPieceType::DoorWall : EAAPieceType::Wall, FIntVector(0, Y, 0), 2);
		Put(EAAPieceType::Wall, FIntVector(4, Y, 0), 0);
		Put(EAAPieceType::Roof, FIntVector(0, Y, 4));
	}
	Put(EAAPieceType::Wall, FIntVector(0, 0, 0), 3);
	Put(EAAPieceType::Wall, FIntVector(0, 12, 0), 1);
	const int32 Pieces = Rig.Build->GetPieces().Num();
	TestTrue(TEXT("The hut"), bAll && Pieces == 15);
	TestEqual(TEXT("What is left"), Rig.Stock(), FString(TEXT("414 kg timber, 40 bricks, 60 kg quicklime, 10 rods")));

	/** What stands on the faces of a wall's or a roof's place. */
	auto At = [&](const FIntVector& Origin, uint8 Turn) -> FString
	{
		TArray<FString> There;
		for (const FAAPiece& Piece : Rig.Build->GetPieces())
		{
			if ((AABuild::IsWall(Piece.Type) || AABuild::IsRoof(Piece.Type)) && Piece.Origin == Origin && ((Piece.Rotation ^ Turn) & 1) == 0)
			{
				There.Add(AABuild::TypeId(Piece.Type));
			}
		}
		return FString::Join(There, TEXT(" and "));
	};
	auto Shows = [&](const TCHAR* Where, EAAPieceType Type, const FIntVector& Origin, const TCHAR* Remark, const TCHAR* Price, const TCHAR* Back)
	{
		const FAAPiece& Piece = Tool->GetCandidate();
		TestTrue(FString::Printf(TEXT("%s: %s fits (%s)"), Where, *ToText(Piece), *Tool->GetBlockedReason()), Tool->IsCandidateValid() && Tool->IsGhostGreen() && Piece.Type == Type && Piece.Origin == Origin);
		TestEqual(FString(Where) + TEXT(": in place of what"), Tool->GetRemark().ToString(), FString(Remark));
		TestEqual(FString(Where) + TEXT(": what it costs"), Tool->GetCost().Price.ToText().ToString(), FString(Price));
		TestEqual(FString(Where) + TEXT(": what comes back"), Tool->GetCost().GivenBack.ToText().ToString(), FString(Back));
	};

	// From inside, looking at the wall.
	Rig.WalkTo(2.0, 6.0);
	Tool->SelectPiece(EAAPieceType::WallVent);
	Rig.LookAt(4.0, 2.0, 1.5);
	Shows(TEXT("A vent from inside"), EAAPieceType::WallVent, FIntVector(4, 0, 0), TEXT("in place of the timber wall"), TEXT("5 kg timber, 1 rod"), TEXT(""));
	Rig.Click();
	TestEqual(TEXT("One vent for one wall"), At(FIntVector(4, 0, 0), 0), FString(TEXT("WallVent")));
	TestEqual(TEXT("for the difference"), Rig.Stock(), FString(TEXT("409 kg timber, 40 bricks, 60 kg quicklime, 9 rods")));
	Rig.LookAt(4.0, 6.0, 1.5);
	Rig.LookAt(4.0, 2.0, 1.5);
	TestTrue(TEXT("The same again: ") + Tool->GetBlockedReason(), !Tool->IsCandidateValid() && Tool->GetBlockedReason() == TEXT("A wall is already there") && Tool->GetRemark().IsEmpty());
	Tool->SelectPiece(EAAPieceType::Wall);
	Rig.LookAt(4.0, 2.2, 1.0);
	Shows(TEXT("A plain wall again"), EAAPieceType::Wall, FIntVector(4, 0, 0), TEXT("in place of the timber wall with vent"), TEXT(""), TEXT("5 kg timber, 1 rod"));
	Rig.Click();
	TestEqual(TEXT("One wall for the vent"), At(FIntVector(4, 0, 0), 0), FString(TEXT("Wall")));
	TestEqual(TEXT("and all is as it was"), Rig.Stock(), FString(TEXT("414 kg timber, 40 bricks, 60 kg quicklime, 10 rods")));

	// Looking up at the roof.
	Tool->SelectPiece(EAAPieceType::RoofVent);
	Rig.LookAt(2.0, 9.0, 4.0);
	Shows(TEXT("A roof with a vent"), EAAPieceType::RoofVent, FIntVector(0, 8, 4), TEXT("in place of the timber roof"), TEXT("8 kg timber, 2 rods"), TEXT(""));
	Rig.Click();
	TestEqual(TEXT("One roof for the other"), At(FIntVector(0, 8, 4), 0), FString(TEXT("RoofVent")));

	// Leaning on a wall that bricks take the place of: they are a little thicker, and he is not stuck in them.
	Rig.WalkTo(2.0, 2.0);
	Rig.LookAt(2.0, 0.0, 1.6);
	Rig.Press(EKeys::W);
	Rig.Wait(1.0);
	Rig.Release(EKeys::W);
	Rig.Wait(0.3);
	const double Leaning = AABuild::WorldToGrid(Rig.Player->GetActorLocation()).Y;
	Tool->SelectPiece(EAAPieceType::BrickWall);
	Rig.Wait(0.1);
	Shows(TEXT("Bricks"), EAAPieceType::BrickWall, FIntVector(0, 0, 0), TEXT("in place of the timber wall"), TEXT("4 bricks, 6.4 kg quicklime"), TEXT("48 kg timber"));
	Rig.Click();
	TestEqual(TEXT("Bricks for timber"), At(FIntVector(0, 0, 0), 3), FString(TEXT("BrickWall")));
	Rig.Press(EKeys::S);
	Rig.Wait(0.5);
	Rig.Release(EKeys::S);
	const double Free = AABuild::WorldToGrid(Rig.Player->GetActorLocation()).Y;
	AddInfo(FString::Printf(TEXT("He leans on the wall at %.3f m, and half a second of walking back takes him to %.3f m"), Leaning, Free));
	TestTrue(TEXT("He leant on it, and can walk away"), Leaning < 0.6 && Free > Leaning + 1.0);

	// A row along the west side from outside: the door in the middle stays.
	Rig.WalkTo(-5.0, 6.0);
	Tool->SelectPiece(EAAPieceType::BrickWall);
	Rig.LookAt(0.0, 2.0, 1.5);
	const FString Before = Rig.Stock();
	Rig.Press(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestEqual(TEXT("The first gives way at once"), At(FIntVector(0, 0, 0), 2), FString(TEXT("BrickWall")));
	Rig.LookAt(0.0, 6.0, 1.5);
	TestEqual(TEXT("Nothing for the door"), Tool->GetRow().Num(), 0);
	Rig.LookAt(0.0, 10.0, 1.5);
	TestEqual(TEXT("The last of them too"), Tool->GetRow().Num(), 1);
	Shows(TEXT("A row"), EAAPieceType::BrickWall, FIntVector(0, 8, 0), TEXT("in place of the timber wall"), TEXT("4 bricks, 6.4 kg quicklime"), TEXT("48 kg timber"));
	Rig.Release(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestEqual(TEXT("West side"), At(FIntVector(0, 0, 0), 2) + TEXT(", ") + At(FIntVector(0, 4, 0), 2) + TEXT(", ") + At(FIntVector(0, 8, 0), 2), FString(TEXT("BrickWall, DoorWall, BrickWall")));
	AddInfo(Before + TEXT(" before the row, and after it ") + Rig.Stock());

	// All of the east side.
	Rig.WalkTo(9.0, 6.0);
	Rig.LookAt(4.0, 2.0, 1.5);
	Rig.Press(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	Rig.LookAt(4.0, 10.0, 1.5);
	Shows(TEXT("A longer row"), EAAPieceType::BrickWall, FIntVector(4, 8, 0), TEXT("in place of the timber walls"), TEXT("8 bricks, 13 kg quicklime"), TEXT("96 kg timber"));
	Rig.Release(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestEqual(TEXT("East side"), At(FIntVector(4, 0, 0), 0) + TEXT(", ") + At(FIntVector(4, 4, 0), 0) + TEXT(", ") + At(FIntVector(4, 8, 0), 0), FString(TEXT("BrickWall, BrickWall, BrickWall")));

	// Through the open door at the wall behind it; and at the shut door itself.
	Rig.WalkTo(-3.0, 5.5);
	Tool->SelectPiece(EAAPieceType::WallVent);
	Rig.LookAt(0.0, 5.5, 1.2);
	Shows(TEXT("The shut door"), EAAPieceType::WallVent, FIntVector(0, 4, 0), TEXT("in place of the timber wall with door"), TEXT(""), TEXT("5 kg timber, 1 rod"));
	const FAAPiece* Door = Rig.Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; });
	TestTrue(TEXT("The door opens"), Door && Rig.Build->SetDoorOpen(Door->Id, true));
	Rig.LookAt(4.0, 5.5, 1.2);
	Shows(TEXT("The wall behind the open door"), EAAPieceType::WallVent, FIntVector(4, 4, 0), TEXT("in place of the brick wall"), TEXT("53 kg timber, 1 rod"), TEXT("4 bricks, 6.4 kg quicklime"));
	TestEqual(TEXT("As many pieces as at the start"), Rig.Build->GetPieces().Num(), Pieces);
	return true;
}

}

#endif
