#include "AAToolRig.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildMenu.h"
#include "AAGameWindows.h"
#include "AAHudPainter.h"

/** What the tool shows and says about a place, and when it keeps quiet. */
namespace AAToolSaysTest
{
	using AAToolTest::FToolRig;
	using AAToolTest::ToText;

	/** More of everything than a test can use up. */
	void StockEverything(FToolRig& Rig)
	{
		for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
		{
			const EAAPieceType Type = static_cast<EAAPieceType>(Index);
			FAAGoods Goods;
			Goods.Add(UAAEconomySubsystem::PriceOf(Type), 1000.0);
			Rig.Heat->PutGoods(Rig.StoreId, Goods);
		}
	}

	/** What stands at the bottom of the screen about the piece in the hand, one text a line. */
	FString ToolLine(const FToolRig& Rig)
	{
		FAAHudPainter Painter(1920.0, 1080.0);
		AAGameWindows::DrawToolLine(*Rig.Controller, Painter);
		FString All;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			All += Mark.Text.IsEmpty() ? FString() : Mark.Text.Replace(TEXT("\u00A0"), TEXT(" ")) + TEXT("\n");
		}
		return All;
	}

	/** The tool shows red, or writes why the piece doesn't fit where one aims. */
	bool SaysNo(const FToolRig& Rig)
	{
		TArray<FAAPiece> Green;
		TArray<FAAPiece> Red;
		Rig.Tool->GetGhost(Green, Red);
		const FString& Why = Rig.Tool->GetBlockedReason();
		return Red.Num() > 0 || (!Why.IsEmpty() && ToolLine(Rig).Contains(Why));
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAJustPlacedTest, "AboveAmbient.Tool.NothingIsSaidAboutAPieceJustPlaced", AATests::Flags)
bool FAAJustPlacedTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(UAAEconomySubsystem::StartingGoods());
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	StockEverything(Rig);
	UAABuildToolComponent* Tool = Rig.Tool;
	auto Look = [&Rig](const FRotator& To)
	{
		Rig.Controller->SetControlRotation(To);
		Rig.World.Tick(2);
	};
	auto OnIt = [&Rig](int32 Id)
	{
		FVector Eye;
		FVector Direction;
		Rig.Player->GetAim(Eye, Direction);
		return Rig.Build->PickPiece(Eye, Direction, UAAGameSettings::Get().ReachDistance) == Id;
	};

	// Everywhere in and around a half finished hut, with everything there is to build.
	for (int32 X = 0; X < 8; X += 4)
	{
		for (int32 Y = 0; Y < 12; Y += 4)
		{
			Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(X, Y, 0)));
		}
	}
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(0, 0, 0), 2));
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::DoorWall, FIntVector(8, 4, 0), 0));
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(0, 12, 0), 1));

	FRandomStream Random(2512);
	int32 Placed = 0;
	int32 Glances = 0;
	int32 Taken = 0;
	int32 Faults = 0;
	TSet<EAAPieceType> Types;
	for (int32 Case = 0; Case < 1500 && Faults < 10; ++Case)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Random.RandRange(0, static_cast<int32>(EAAPieceType::Count) - 1));
		Tool->SelectPiece(Type);
		if (Tool->IsAway())
		{
			continue;
		}
		const FVector Stand(Random.FRandRange(-3.0, 11.0), Random.FRandRange(-3.0, 15.0), 0.0);
		Rig.Player->SetActorLocation(AABuild::GridToWorld(Stand) + FVector(0.0, 0.0, 105.0));
		const FRotator View(Random.FRandRange(-75.0, 45.0), Random.FRandRange(0.0, 360.0), 0.0);
		Look(View);
		Rig.World.Tick(10);
		if (!Tool->IsCandidateValid())
		{
			continue;
		}
		const FAAPiece Piece = Tool->GetCandidate();
		const int32 Before = Rig.Build->GetPieces().Num();
		Rig.Press(EKeys::LeftMouseButton);
		Rig.World.Tick(2);
		const FString What = FString::Printf(TEXT("%s, from (%.2f, %.2f) at pitch %.1f, yaw %.1f"), *ToText(Piece), Stand.X, Stand.Y, View.Pitch, View.Yaw);
		Faults += SaysNo(Rig) ? 1 : 0;
		TestFalse(What + TEXT(": with the button still down it says no: ") + Tool->GetBlockedReason(), SaysNo(Rig));
		Rig.Release(EKeys::LeftMouseButton);
		Rig.World.Tick(2);
		const int32 Id = Rig.Build->GetPieces().Last().Id;
		if (!TestTrue(What + TEXT(": it stands"), ToText(Rig.Build->GetPieces().Last()) == ToText(Piece)))
		{
			break;
		}
		++Placed;
		Types.Add(Type);
		Faults += SaysNo(Rig) ? 1 : 0;
		TestFalse(What + TEXT(": once it stands it says no: ") + Tool->GetBlockedReason(), SaysNo(Rig));

		// As long as the crosshair only wanders about on it.
		for (int32 Glance = 0; Glance < 6 && !Tool->IsAway(); ++Glance)
		{
			Look(View + FRotator(Random.FRandRange(-6.0, 6.0), Random.FRandRange(-6.0, 6.0), 0.0));
			if (!OnIt(Id))
			{
				break;
			}
			++Glances;
			Faults += SaysNo(Rig) ? 1 : 0;
			TestFalse(What + TEXT(": with the crosshair still on it, it says no: ") + Tool->GetBlockedReason(), SaysNo(Rig));
		}

		// Once he has looked elsewhere, it is news again.
		Look(FRotator(Random.FRandRange(-75.0, 75.0), View.Yaw + Random.FRandRange(90.0, 270.0), 0.0));
		const bool bElsewhere = !OnIt(Id) && !(Tool->HasCandidate() && Tool->GetCandidate().Origin == Piece.Origin);
		Look(View);
		if (bElsewhere && !Tool->IsAway() && !Tool->IsCandidateValid())
		{
			++Taken;
			TestTrue(What + TEXT(": back at it, it says no"), SaysNo(Rig) && !Tool->GetBlockedReason().IsEmpty());
		}
		if (Rig.Build->GetPieces().Num() > Before && (Rig.Build->GetPieces().Num() > 24 || Random.FRand() < 0.5))
		{
			Rig.Build->RemovePiece(Id);
		}
	}
	AddInfo(FString::Printf(TEXT("%d pieces of %d kinds placed; the crosshair moved %d times on one just placed; %d times its place was taken when he came back"), Placed, Types.Num(), Glances, Taken));
	TestTrue(TEXT("Enough of each"), Placed > 300 && Types.Num() == static_cast<int32>(EAAPieceType::Count) - 1 && Glances > 300 && Taken > 100);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWhatItStandsOnTest, "AboveAmbient.Tool.SaysWhatAMachineStandsOn", AATests::Flags)
bool FAAWhatItStandsOnTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(UAAEconomySubsystem::StartingGoods());
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	StockEverything(Rig);
	// An L of three foundations.
	TSet<FIntVector> Floor;
	for (const FIntVector& Slab : { FIntVector(0, 0, 0), FIntVector(4, 0, 0), FIntVector(0, 4, 0) })
	{
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, Slab));
		for (int32 X = 0; X < 4; ++X)
		{
			for (int32 Y = 0; Y < 4; ++Y)
			{
				Floor.Add(Slab + FIntVector(X, Y, 0));
			}
		}
	}

	// Every machine and the store, turned every way, wherever one looks: the cells are counted one by one.
	FRandomStream Random(99);
	TMap<FString, int32> Said;
	int32 Faults = 0;
	for (const EAAPieceType Type : { EAAPieceType::Stove, EAAPieceType::Bloomery, EAAPieceType::Kiln, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler, EAAPieceType::Store })
	{
		Rig.Tool->SelectPiece(Type);
		for (int32 Look = 0; Look < 200 && Faults < 10; ++Look)
		{
			if (Random.RandRange(0, 3) == 0)
			{
				Rig.Tool->Rotate();
			}
			const FVector Eye(Random.FRandRange(-4.0, 11.0), Random.FRandRange(-4.0, 11.0), 2.5);
			const FVector At(Random.FRandRange(-3.0, 10.0), Random.FRandRange(-3.0, 10.0), 0.0);
			Rig.Tool->UpdateAim(AABuild::GridToWorld(Eye), (At - Eye).GetSafeNormal());
			if (!Rig.Tool->HasCandidate() || !Rig.Build->CanPlace(Rig.Tool->GetCandidate()))
			{
				continue;
			}
			const FAAGridBox Cells = AABuild::GetCells(Rig.Tool->GetCandidate());
			int32 OnFloor = 0;
			int32 All = 0;
			for (int32 X = Cells.Min.X; X < Cells.Max.X; ++X)
			{
				for (int32 Y = Cells.Min.Y; Y < Cells.Max.Y; ++Y)
				{
					++All;
					OnFloor += Floor.Contains(FIntVector(X, Y, 0)) ? 1 : 0;
				}
			}
			const FString Expected = OnFloor == All ? TEXT("") : OnFloor == 0 ? TEXT("on the snow") : TEXT("over the edge of the floor");
			++Said.FindOrAdd(Expected);
			const FString What = FString::Printf(TEXT("%s, %d of %d cells on the floor"), *ToText(Rig.Tool->GetCandidate()), OnFloor, All);
			const FString Line = ToolLine(Rig);
			const bool bRight = Rig.Tool->GetRemark().ToString() == Expected
				&& Line.Contains(TEXT("on the snow")) == (OnFloor == 0) && Line.Contains(TEXT("over the edge of the floor")) == (OnFloor > 0 && OnFloor < All);
			Faults += bRight ? 0 : 1;
			TestTrue(What + TEXT(": ") + Rig.Tool->GetRemark().ToString(), bRight);
		}
	}
	for (const TPair<FString, int32>& Text : Said)
	{
		AddInfo(FString::Printf(TEXT("'%s': %d times"), *Text.Key, Text.Value));
		TestTrue(TEXT("Often enough: ") + Text.Key, Text.Value > 50);
	}
	TestEqual(TEXT("All three were met"), Said.Num(), 3);

	// It stops nobody, and where it can't stand, that alone is said.
	Rig.Tool->SelectPiece(EAAPieceType::Stove);
	Rig.WalkTo(-6.0, 2.0);
	Rig.LookAt(-3.0, 2.0, 0.0);
	TestTrue(TEXT("On the snow: allowed"), Rig.Tool->IsCandidateValid() && Rig.Tool->GetRemark().ToString() == TEXT("on the snow"));
	Rig.Click();
	TestEqual(TEXT("It stands"), Rig.Build->CountPieces(EAAPieceType::Stove), 1);
	Rig.LookAt(-3.0, -40.0, 0.0);
	TestTrue(TEXT("Out of reach: nothing about the ground"), !Rig.Tool->HasCandidate() && Rig.Tool->GetRemark().IsEmpty());
	Rig.Tool->SelectPiece(EAAPieceType::Foundation);
	Rig.LookAt(-4.0, -4.0, 0.0);
	TestTrue(TEXT("Nor for a foundation"), Rig.Tool->HasCandidate() && Rig.Tool->GetRemark().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWallBeforeAFloorTest, "AboveAmbient.Tool.BeforeAFloorAWallGoesToItsEdge", AATests::Flags)
bool FAAWallBeforeAFloorTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 1000.0 }, { TEXT("iron_rod"), 100.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	// A floor of 8 x 8 m with one wall, on its -Y side from x = 4 to 8.
	const FIntVector Floor(-12, -8, 0);
	for (const FIntVector& Slab : { FIntVector(0, 0, 0), FIntVector(4, 0, 0), FIntVector(0, 4, 0), FIntVector(4, 4, 0) })
	{
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, Floor + Slab));
	}
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, Floor + FIntVector(4, 0, 0), 3));

	// Every 13 cm of the ground around it, whichever way R has turned the wall.
	int32 Checked = 0;
	int32 AtEdge = 0;
	int32 Free = 0;
	int32 Faults = 0;
	for (const EAAPieceType Type : { EAAPieceType::Wall, EAAPieceType::DoorWall, EAAPieceType::WallVent, EAAPieceType::BrickWall })
	{
		for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
		{
			for (double X = -4.0; X <= 12.0; X += 0.13)
			{
				for (double Y = -4.0; Y <= 12.0; Y += 0.13)
				{
					const FVector2D Beside(FMath::Max3(-X, X - 8.0, 0.0), FMath::Max3(-Y, Y - 8.0, 0.0));
					const double Before = Beside.Size();
					if (Before <= 0.0 || FMath::Abs(Before - 1.5) < 0.02 || FMath::Abs(Before - 0.5) < 0.02 || FMath::Abs(Beside.X - Beside.Y) < 0.02)
					{
						continue;  // on the floor, or so close to a limit that a centimetre decides
					}
					const FVector At = FVector(Floor) + FVector(X, Y, 0.0);
					FAAPiece Piece;
					const bool bFound = UAABuildToolComponent::ComputePlacement(Type, Rotation, AABuild::GridToWorld(At), FVector::UpVector, Rig.Build, Piece);
					// The edge he stands before: the one beyond which the point lies farther.
					const uint8 Edge = Beside.X > Beside.Y ? (X < 0.0 ? 2 : 0) : (Y < 0.0 ? 3 : 1);
					const bool bBeforeWall = Edge == 3 && X > 4.0;
					const FVector Out(AABuild::WallNormal(Piece.Rotation));
					const FVector Middle = UAAEconomySubsystem::FootprintMiddle(Piece) - FVector(Floor);
					const bool bOnThatEdge = Piece.Rotation == Edge && Middle.Equals(FVector(
						Edge == 0 ? 8.0 : Edge == 2 ? 0.0 : X < 4.0 ? 2.0 : 6.0,
						Edge == 1 ? 8.0 : Edge == 3 ? 0.0 : Y < 4.0 ? 2.0 : 6.0, 0.0));
					bool bRight = bFound;
					if (Before < (bBeforeWall ? 0.5 : 1.5))
					{
						bRight = bRight && bOnThatEdge;
						++AtEdge;
					}
					else
					{
						// Free, as R has turned it, with its middle at the crosshair.
						bRight = bRight && Piece.Rotation == Rotation && FMath::Abs(Middle.X - X) <= 0.501 && FMath::Abs(Middle.Y - Y) <= 0.501;
						++Free;
					}
					++Checked;
					if (!bRight && ++Faults <= 10)
					{
						AddError(FString::Printf(TEXT("%.2f m before the floor, at %.2f %.2f, turned %d: %s"), Before, X, Y, Rotation, *ToText(Piece)));
					}
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d places on the ground: %d at the floor's edge, %d in the open; %d wrong"), Checked, AtEdge, Free, Faults));
	TestTrue(TEXT("Enough of both"), AtEdge > 20000 && Free > 100000);
	TestEqual(TEXT("Wrong ones"), Faults, 0);

	// By the mouse, from outside: a metre before the edge the wall stands at the floor, and so does the row.
	Rig.WalkTo(-8.0, 5.0);
	Rig.Tap(EKeys::Two);
	Rig.Sweep(FVector(-10.0, 1.0, 0.0), FVector(-6.0, 1.0, 0.0));
	TestEqual(TEXT("Two walls more"), Rig.Build->CountPieces(EAAPieceType::Wall), 3);
	TestEqual(TEXT("Both at the floor's +Y side"), Rig.Build->GetPieces().FilterByPredicate([](const FAAPiece& Piece)
	{
		return Piece.Type == EAAPieceType::Wall && Piece.Rotation == 1 && Piece.Origin.Y == 0;
	}).Num(), 2);
	// Two metres before it a fence can stand.
	Rig.Tap(EKeys::Q);
	Rig.WalkTo(-10.0, -14.0);
	Rig.LookAt(-10.0, -10.0, 0.0);
	Rig.Tap(EKeys::Two);
	TestTrue(TEXT("Two metres before the floor: ") + ToText(Rig.Tool->GetCandidate()), Rig.Tool->IsCandidateValid() && Rig.Tool->GetCandidate().Origin.Y == -10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARowTakenBackTest, "AboveAmbient.Tool.ARowTakenBackIsNoFault", AATests::Flags)
bool FAARowTakenBackTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 1000.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	for (int32 Y = 0; Y < 12; Y += 4)
	{
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(0, Y, 0)));
	}
	// The button held, along the wall and back again: only the first stands, and that is no fault.
	Rig.WalkTo(2.0, 2.0);
	Rig.Tap(EKeys::Two);
	Rig.LookAt(0.0, 2.0, 1.5);
	Rig.Press(EKeys::LeftMouseButton);
	Rig.Wait(0.4);
	TestFalse(TEXT("The first stands: ") + Rig.Tool->GetBlockedReason(), SaysNo(Rig));
	Rig.LookAt(0.0, 6.0, 1.5);
	TestEqual(TEXT("One more"), Rig.Tool->GetRow().Num(), 1);
	TestFalse(TEXT("One more: ") + Rig.Tool->GetBlockedReason(), SaysNo(Rig));
	Rig.LookAt(0.0, 2.0, 1.5);
	TestEqual(TEXT("None again"), Rig.Tool->GetRow().Num(), 0);
	TestFalse(TEXT("Back at the first: ") + Rig.Tool->GetBlockedReason(), SaysNo(Rig));
	Rig.Release(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestFalse(TEXT("Let go: ") + Rig.Tool->GetBlockedReason(), SaysNo(Rig));
	TestEqual(TEXT("One wall"), Rig.Build->CountPieces(EAAPieceType::Wall), 1);

	// R asks where another one would go: that is answered.
	Rig.Tap(EKeys::R);
	TestTrue(TEXT("R at the wall that stands: its place is taken"), SaysNo(Rig) && Rig.Tool->GetBlockedReason() == TEXT("A wall is already there"));
	return true;
}
}

#endif
