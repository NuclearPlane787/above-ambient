#include "AAToolRig.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildMenu.h"
#include "AAGameWindows.h"
#include "AAHudPainter.h"
#include "AASaveSubsystem.h"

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

	// Whether the crosshair's ray stays off everything the piece is made of.
	auto PassesBy = [&Rig](const FAAPiece& Piece)
	{
		FVector Eye;
		FVector Direction;
		Rig.Player->GetAim(Eye, Direction);
		const FVector From = AABuild::WorldToGrid(Eye);
		const FVector To = AABuild::WorldToGrid(Eye + Direction * UAAGameSettings::Get().ReachDistance);
		TArray<FAAPiecePart> Parts;
		AABuild::GetParts(Piece, Parts);
		return !Parts.ContainsByPredicate([&](const FAAPiecePart& Part)
		{
			return FMath::LineBoxIntersection(FBox(Part.Min, Part.Max).ExpandBy(0.05), From, To, To - From);
		});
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

		// Once he has looked elsewhere, it is news again. Elsewhere is well away from it: where its edge touches another
		// piece the crosshair is on both.
		Look(FRotator(Random.FRandRange(-75.0, 75.0), View.Yaw + Random.FRandRange(90.0, 270.0), 0.0));
		const bool bElsewhere = PassesBy(Piece) && !OnIt(Id) && !(Tool->HasCandidate() && Tool->GetCandidate().Origin == Piece.Origin);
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

namespace AAToolSaysTest
{
	/** A row of machines of every kind, all with work from the one store, and what became of them. */
	struct FWorkshop
	{
		const TArray<EAAPieceType> Kinds = { EAAPieceType::Stove, EAAPieceType::Bloomery, EAAPieceType::Kiln, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler };

		explicit FWorkshop(FToolRig& InRig) : Rig(InRig)
		{
			Rig.Heat->SetPaused(true);
		}

		/** One of each kind side by side towards +Y, with work to do. */
		TArray<int32> Place(int32 X, uint8 Turns, bool bOnFloor)
		{
			TArray<int32> Ids;
			int32 Y = -16;
			for (const EAAPieceType Kind : Kinds)
			{
				if (bOnFloor)
				{
					Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(X, Y, 0)));
				}
				const int32 Id = Rig.Build->PlacePiece(FAAPiece(Kind, FIntVector(X, Y, 0), Turns));
				Ids.Add(Id);
				const TArray<FAARecipeView> Recipes = Rig.Heat->GetRecipesFor(Kind);
				if (Recipes.Num() > 0)
				{
					FAAGoods Goods;
					Goods.Add(Recipes[0].In, 24.0);  // more than one of them uses up here
					Rig.Heat->PutGoods(Rig.StoreId, Goods);
					Rig.Heat->SetRecipes(Id, { Recipes[0].Id });
				}
				Rig.Heat->PutGoods(Rig.StoreId, { { TEXT("charcoal"), 40.0 }, { TEXT("timber"), 60.0 } });
				Rig.Heat->SetMachineOn(Id, true);
				Y += 5;
			}
			return Ids;
		}

		FAAMachineView See(int32 Id) const
		{
			FAAMachineView View;
			Rig.Heat->GetMachineView(Id, View);
			return View;
		}

		FToolRig& Rig;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFrontTest, "AboveAmbient.Tool.AMachineWorksFacingAnyWay", AATests::Flags)
bool FAAFrontTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(UAAEconomySubsystem::StartingGoods());
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	// The line at the bottom says so: whatever hangs on the front one day, it has to say then.
	AAToolSaysTest::FWorkshop Workshop(Rig);
	TArray<TArray<int32>> Rows;
	for (uint8 Turns = 0; Turns < 4; ++Turns)
	{
		Rows.Add(Workshop.Place(20 + 6 * Turns, Turns, /*bOnFloor*/ false));
	}
	for (int32 Look = 0; Look < 8; ++Look)
	{
		Rig.Heat->AdvanceSim(Look == 0 ? 5.0 : 45.0, false);
		for (int32 Kind = 0; Kind < Workshop.Kinds.Num(); ++Kind)
		{
			const FAAMachineView First = Workshop.See(Rows[0][Kind]);
			for (int32 Turns = 1; Turns < 4; ++Turns)
			{
				const FAAMachineView View = Workshop.See(Rows[Turns][Kind]);
				const FString What = FString::Printf(TEXT("%s turned %d, look %d: work %d and %d, progress %.4f and %.4f, %lld and %lld done, hearth %.2f and %.2f, room %.4f and %.4f kW, body %.2f and %.2f"),
					AABuild::TypeId(Workshop.Kinds[Kind]), Turns, Look, int32(First.Work), int32(View.Work), First.Progress, View.Progress, First.BatchesDone, View.BatchesDone,
					First.HearthCelsius, View.HearthCelsius, First.RoomKilowatts, View.RoomKilowatts, First.BodyCelsius, View.BodyCelsius);
				TestTrue(What, View.PieceId != 0 && View.Work == First.Work && View.BatchesDone == First.BatchesDone && View.StorePieceId == First.StorePieceId
					&& FMath::IsNearlyEqual(View.Speed, First.Speed, 1.0e-6) && FMath::IsNearlyEqual(View.Progress, First.Progress, 1.0e-3)
					&& FMath::IsNearlyEqual(View.HearthCelsius, First.HearthCelsius, 0.1) && FMath::IsNearlyEqual(View.FireKilowatts, First.FireKilowatts, 0.01)
					&& FMath::IsNearlyEqual(View.RoomKilowatts, First.RoomKilowatts, 0.01) && FMath::IsNearlyEqual(View.BodyCelsius, First.BodyCelsius, 0.1));
			}
		}
	}
	for (int32 Kind = 0; Kind < Workshop.Kinds.Num(); ++Kind)
	{
		const FAAMachineView View = Workshop.See(Rows[0][Kind]);
		TestTrue(FString::Printf(TEXT("%s was at work: %lld batches, %.0f kW of fire"), AABuild::TypeId(Workshop.Kinds[Kind]), View.BatchesDone, View.FireKilowatts), View.BatchesDone > 0 || View.Progress > 0.0 || View.FireKilowatts > 5.0);
		// E finds it from every side.
		for (int32 Turns = 0; Turns < 4; ++Turns)
		{
			const FAAPiece Piece = *Rig.Build->FindPiece(Rows[Turns][Kind]);
			const FVector Middle = AABuild::GetFootprintMiddle(Piece);
			for (int32 Side = 0; Side < 4; ++Side)
			{
				const FVector Eye = Middle + FRotator(0.0, 90.0 * Side, 0.0).RotateVector(FVector(2.4, 0.0, 1.6));
				const FVector To = Middle + FVector(0.0, 0.0, 0.7) - Eye;
				TestEqual(FString::Printf(TEXT("%s turned %d, from side %d"), AABuild::TypeId(Piece.Type), Turns, Side), Rig.Build->PickForUse(AABuild::GridToWorld(Eye), To, 300.0), Piece.Id);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAOnTheSnowTest, "AboveAmbient.Tool.OnTheSnowAMachineWorksAsWell", AATests::Flags)
bool FAAOnTheSnowTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(UAAEconomySubsystem::StartingGoods());
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	// The line at the bottom says "on the snow" as a mere fact. Nothing may come of it.
	AAToolSaysTest::FWorkshop Workshop(Rig);
	const TArray<int32> OnSnow = Workshop.Place(20, 0, /*bOnFloor*/ false);
	const TArray<int32> OnFloor = Workshop.Place(28, 0, /*bOnFloor*/ true);
	for (int32 Look = 0; Look < 10; ++Look)
	{
		Rig.Heat->AdvanceSim(Look == 0 ? 5.0 : 45.0, false);
		for (int32 Kind = 0; Kind < Workshop.Kinds.Num(); ++Kind)
		{
			const FAAMachineView Snow = Workshop.See(OnSnow[Kind]);
			const FAAMachineView Floor = Workshop.See(OnFloor[Kind]);
			const FString What = FString::Printf(TEXT("%s, look %d, on the snow and on a floor: work %d and %d, speed %.3f and %.3f, progress %.4f and %.4f, %lld and %lld done, hearth %.2f and %.2f, room %.3f and %.3f kW, body %.2f and %.2f"),
				AABuild::TypeId(Workshop.Kinds[Kind]), Look, int32(Snow.Work), int32(Floor.Work), Snow.Speed, Floor.Speed, Snow.Progress, Floor.Progress, Snow.BatchesDone, Floor.BatchesDone,
				Snow.HearthCelsius, Floor.HearthCelsius, Snow.RoomKilowatts, Floor.RoomKilowatts, Snow.BodyCelsius, Floor.BodyCelsius);
			if (Look == 9)
			{
				AddInfo(What);
			}
			TestTrue(What, Snow.PieceId != 0 && Floor.PieceId != 0 && Snow.Work == Floor.Work && Snow.BatchesDone == Floor.BatchesDone && Snow.Speed >= Floor.Speed - 1.0e-6
				&& FMath::IsNearlyEqual(Snow.Progress, Floor.Progress, 1.0e-3) && FMath::IsNearlyEqual(Snow.HearthCelsius, Floor.HearthCelsius, 0.1)
				&& FMath::IsNearlyEqual(Snow.FuelKgPerMinute, Floor.FuelKgPerMinute, 1.0e-3));
		}
	}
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

	// The outer edges of the floor that a wall would fit on.
	auto CountFreeEdges = [&]()
	{
		int32 Free = 0;
		for (const FIntVector& Slab : { FIntVector(0, 0, 0), FIntVector(4, 0, 0), FIntVector(0, 4, 0) })
		{
			for (uint8 Edge = 0; Edge < 4; ++Edge)
			{
				const FIntVector Out = AABuild::WallNormal(Edge);
				const FAAPiece Wall(EAAPieceType::Wall, Slab + FIntVector(Edge == 0 ? 4 : 0, Edge == 1 ? 4 : 0, 0), Edge);
				Free += !Floor.Contains(Slab + Out * 4) && Rig.Build->CanPlace(Wall) ? 1 : 0;
			}
		}
		return Free;
	};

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
			const TCHAR* const OverTheEdge = TEXT("over the edge of the floor, no wall fits there");
			const FString Expected = OnFloor == All ? TEXT("") : OnFloor == 0 ? TEXT("on the snow") : OverTheEdge;
			++Said.FindOrAdd(Expected);
			const FString What = FString::Printf(TEXT("%s, %d of %d cells on the floor"), *ToText(Rig.Tool->GetCandidate()), OnFloor, All);
			const FString Line = ToolLine(Rig);
			const bool bRight = Rig.Tool->GetRemark().ToString() == Expected
				&& Line.Contains(TEXT("on the snow")) == (OnFloor == 0) && Line.Contains(OverTheEdge) == (OnFloor > 0 && OnFloor < All);
			Faults += bRight ? 0 : 1;
			TestTrue(What + TEXT(": ") + Rig.Tool->GetRemark().ToString(), bRight);

			// On the snow that is all: a quiet word. Over the edge it is as it says: at some edge a wall fitted, and no longer does.
			FAAHudPainter Painter(1920.0, 1080.0);
			AAGameWindows::DrawToolLine(*Rig.Controller, Painter);
			const FAAHudPainter::FMark* Mark = Painter.GetMarks().FindByPredicate([&Expected](const FAAHudPainter::FMark& Each) { return !Expected.IsEmpty() && Each.Text == Expected; });
			const bool bColour = Expected.IsEmpty() || (Mark && Mark->TextColor == (OnFloor == 0 ? FAAHudPainter::Dim() : FAAHudPainter::Accent()));
			TestTrue(What + TEXT(": the colour of the words"), bColour);
			const int32 Free = CountFreeEdges();
			const int32 Id = Rig.Build->PlacePiece(Rig.Tool->GetCandidate());
			const int32 Lost = Free - CountFreeEdges();
			Rig.Build->RemovePiece(Id);
			const bool bTrue = Id != 0 && Free > 0 && (Lost > 0) == (OnFloor > 0 && OnFloor < All);
			TestTrue(FString::Printf(TEXT("%s: of %d outer edges without a wall %d can't get one now"), *What, Free, Lost), bTrue);
			Faults += bColour && bTrue ? 0 : 1;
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
	Rig.LookAt(-2.0, 2.0, 0.0);
	TestTrue(TEXT("Nor for a foundation"), Rig.Tool->HasCandidate() && Rig.Tool->GetRemark().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFoundationJoinsTest, "AboveAmbient.Tool.AFoundationJoinsOrSaysThatItDoesNot", AATests::Flags)
bool FAAFoundationJoinsTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(UAAEconomySubsystem::StartingGoods());
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	StockEverything(Rig);
	Rig.Tool->SelectPiece(EAAPieceType::Foundation);
	auto Aim = [&Rig](double X, double Y)
	{
		const FVector Eye(X - 3.0, Y - 2.0, 2.5);
		Rig.Tool->UpdateAim(AABuild::GridToWorld(Eye), (FVector(X, Y, 0.0) - Eye).GetSafeNormal());
		return Rig.Tool->HasCandidate() ? Rig.Tool->GetCandidate().Origin : FIntVector(-999);
	};
	auto Says = [&Rig]() { return Rig.Tool->GetRemark().ToString(); };
	const auto Quiet = FString();

	// One floor. The player's own case: 5 m beside it, a little off its line.
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(0, 0, 0)));
	TestTrue(TEXT("5 m beside it: joined"), Aim(9.0, 3.5) == FIntVector(4, 0, 0) && Says() == Quiet && Rig.Tool->IsCandidateValid());
	TestTrue(TEXT("also a step past its corner"), Aim(9.0, 4.8) == FIntVector(4, 0, 0) && Says() == Quiet);
	TestTrue(TEXT("5.4 m on the other side"), Aim(-5.4, 1.0) == FIntVector(-4, 0, 0) && Says() == Quiet);
	TestTrue(TEXT("6 m beside it: apart, and it says how far. ") + Says(), Aim(10.0, 2.0) == FIntVector(8, 0, 0) && Says() == TEXT("not joined: 4 m from the next floor") && Rig.Tool->IsCandidateValid());
	TestTrue(TEXT("Off the corner. ") + Says(), Aim(6.0, 6.0) == FIntVector(4, 4, 0) && Says() == TEXT("joined only at a corner"));
	TestFalse(TEXT("That is worth a warning"), Rig.Tool->IsRemarkIdle());
	TestTrue(TEXT("9 m beside it: he sees it, a quiet word. ") + Says(), Aim(13.0, 2.0) == FIntVector(11, 0, 0) && Says() == TEXT("not joined: 7 m from the next floor") && Rig.Tool->IsRemarkIdle());
	TestTrue(TEXT("Farther away: none"), Aim(14.0, 2.0) == FIntVector(12, 0, 0) && Says() == Quiet);

	// A floor with a corner in it, and one a metre off its lines.
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(4, 0, 0)));
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(0, 4, 0)));
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(5, 12, 0)));
	TArray<FIntVector> Floors;
	TSet<FIntPoint> Cells;
	for (const FAAPiece& Piece : Rig.Build->GetPieces())
	{
		if (Piece.Type == EAAPieceType::Foundation)
		{
			Floors.Add(Piece.Origin);
			for (int32 Cell = 0; Cell < 16; ++Cell)
			{
				Cells.Add(FIntPoint(Piece.Origin.X + Cell % 4, Piece.Origin.Y + Cell / 4));
			}
		}
	}
	int32 Said[4] = {};
	int32 Faults = 0;
	for (double X = -9.8; X < 18.0; X += 0.37)
	{
		for (double Y = -9.8; Y < 24.0; Y += 0.41)
		{
			const FIntVector At = Aim(X, Y);
			if (!Rig.Build->CanPlace(FAAPiece(EAAPieceType::Foundation, At)))
			{
				continue;  // on a floor, or in the gap between the two
			}
			// Counted cell by cell: how many metres of its edge touch a floor, and else how far the nearest one is.
			int32 Edge = 0;
			int32 Apart = 99;
			for (const FIntPoint& Cell : Cells)
			{
				const int32 DX = FMath::Max3(At.X - Cell.X, Cell.X - (At.X + 3), 0);
				const int32 DY = FMath::Max3(At.Y - Cell.Y, Cell.Y - (At.Y + 3), 0);
				Edge += DX + DY == 1 ? 1 : 0;
				Apart = FMath::Min(Apart, FMath::Max(DX, DY) - 1);
			}
			const FString Expected = Edge > 0 || Apart >= 8 ? Quiet : Apart == 0 ? TEXT("joined only at a corner") : FString::Printf(TEXT("not joined: %d m from the next floor"), Apart);
			++Said[Edge > 0 ? 0 : Apart == 0 ? 1 : Apart <= 4 ? 2 : 3];
			// Whoever aims no more than 1.5 m past a place along an edge gets one along an edge, if he doesn't point into a square at a corner.
			bool bNear = false;
			bool bPointsAtOne = false;
			for (const FIntVector& Floor : Floors)
			{
				bPointsAtOne |= FMath::Max3(Floor.X - X, X - Floor.X - 4.0, FMath::Max(Floor.Y - Y, Y - Floor.Y - 4.0)) < 4.0;
				for (uint8 Side = 0; Side < 4; ++Side)
				{
					const FIntVector Place = Floor + AABuild::WallNormal(Side) * 4;
					const double Away = FVector2D(FMath::Max3(Place.X - X, X - Place.X - 4.0, 0.0), FMath::Max3(Place.Y - Y, Y - Place.Y - 4.0, 0.0)).Size();
					bNear |= Away < 1.45 && Rig.Build->CanPlace(FAAPiece(EAAPieceType::Foundation, Place));
				}
			}
			const bool bRight = Says() == Expected && (Says() == Quiet || Rig.Tool->IsRemarkIdle() == (Apart > 4)) && (bPointsAtOne || !bNear || Edge > 0) && (Edge > 0 || Apart == 0 || Apart >= 3);
			Faults += bRight ? 0 : 1;
			if (Faults <= 5)
			{
				TestTrue(FString::Printf(TEXT("Aimed at (%.2f, %.2f): at %d %d, %d m of edge, %d m apart; it says '%s'"), X, Y, At.X, At.Y, Edge, Apart, *Says()), bRight);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d along an edge, %d at a corner, %d near but apart, %d far away; %d wrong"), Said[0], Said[1], Said[2], Said[3], Faults));
	TestTrue(TEXT("Enough of each, none wrong"), Said[0] > 500 && Said[1] > 100 && Said[2] > 100 && Said[3] > 100 && Faults == 0);
	return true;
}

	/** Where a ray enters a box, in multiples of its direction; negative if it doesn't, or starts inside. */
	double Enters(const FBox& Box, const FVector& From, const FVector& Along)
	{
		double In = 0.0;
		double Out = 1.0e9;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (FMath::Abs(Along[Axis]) < 1.0e-12)
			{
				if (From[Axis] < Box.Min[Axis] || From[Axis] > Box.Max[Axis])
				{
					return -1.0;
				}
				continue;
			}
			const double A = (Box.Min[Axis] - From[Axis]) / Along[Axis];
			const double B = (Box.Max[Axis] - From[Axis]) / Along[Axis];
			In = FMath::Max(In, FMath::Min(A, B));
			Out = FMath::Min(Out, FMath::Max(A, B));
		}
		return In <= Out && In > 0.0 ? In : -1.0;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoofOutOfViewTest, "AboveAmbient.Tool.SaysWhenARoofGoesOutOfView", AATests::Flags)
bool FAARoofOutOfViewTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 1000.0 }, { TEXT("iron_rod"), 100.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	// A hut of 4 x 8 m with half its roof, and beside it a floor with one wall.
	for (const FAAPiece& Piece : {
		FAAPiece(EAAPieceType::Foundation, FIntVector(0, 0, 0)), FAAPiece(EAAPieceType::Foundation, FIntVector(0, 4, 0)), FAAPiece(EAAPieceType::Foundation, FIntVector(-8, 0, 0)),
		FAAPiece(EAAPieceType::DoorWall, FIntVector(0, 0, 0), 3), FAAPiece(EAAPieceType::Wall, FIntVector(0, 8, 0), 1), FAAPiece(EAAPieceType::Wall, FIntVector(0, 0, 0), 2),
		FAAPiece(EAAPieceType::WallVent, FIntVector(0, 4, 0), 2), FAAPiece(EAAPieceType::Wall, FIntVector(4, 0, 0), 0), FAAPiece(EAAPieceType::BrickWall, FIntVector(4, 4, 0), 0),
		FAAPiece(EAAPieceType::Roof, FIntVector(0, 4, 4)), FAAPiece(EAAPieceType::Wall, FIntVector(-8, 0, 0), 2) })
	{
		TestTrue(TEXT("It stands: ") + ToText(Piece), Rig.Build->PlacePiece(Piece) != 0);
	}
	auto SaysOutOfView = [&Rig]() { return ToolLine(Rig).Contains(TEXT("out of view")); };

	// Against a picture of 64 x 36 rays: what each of them meets first.
	TArray<FBox> Solid;
	TArray<FAAPiecePart> Parts;
	for (const FAAPiece& Piece : Rig.Build->GetPieces())
	{
		if (Piece.Type != EAAPieceType::Store)
		{
			AABuild::GetParts(Piece, Parts);
			for (const FAAPiecePart& Part : Parts)
			{
				Solid.Add(FBox(Part.Min, Part.Max));
			}
		}
	}
	FRandomStream Random(108);
	int32 Seen = 0;
	int32 Unseen = 0;
	int32 Slivers = 0;
	int32 Faults = 0;
	Rig.Tool->SelectPiece(EAAPieceType::Roof);
	for (int32 Look = 0; Look < 2400 && Faults < 10; ++Look)
	{
		if (Look == 1200)
		{
			Rig.Tool->SelectPiece(EAAPieceType::RoofVent);
		}
		const FVector Eye(Random.FRandRange(-12.0, 9.0), Random.FRandRange(-6.0, 13.0), Random.RandRange(0, 5) == 0 ? 6.0 : 1.7);
		const FVector Direction = FRotator(Random.FRandRange(-60.0, 60.0), Random.FRandRange(0.0, 360.0), 0.0).Vector();
		if (Solid.ContainsByPredicate([&Eye](const FBox& Box) { return Box.ExpandBy(0.1).IsInside(Eye); }))
		{
			continue;
		}
		Rig.Tool->UpdateAim(AABuild::GridToWorld(Eye), Direction);
		if (!Rig.Tool->HasCandidate())
		{
			TestFalse(TEXT("No place at all: that is said, not that it can't be seen"), SaysOutOfView());
			continue;
		}
		AABuild::GetParts(Rig.Tool->GetCandidate(), Parts);
		const FVector Right = FVector(-Direction.Y, Direction.X, 0.0).GetSafeNormal();
		const FVector Up = Direction ^ Right;
		int32 Hits = 0;
		for (int32 X = 0; X < 64; ++X)
		{
			for (int32 Y = 0; Y < 36; ++Y)
			{
				const FVector Along = Direction + Right * ((X + 0.5) / 32.0 - 1.0) + Up * ((Y + 0.5) / 32.0 - 0.5625);
				double Ghost = 1.0e9;
				for (const FAAPiecePart& Part : Parts)
				{
					const double At = Enters(FBox(Part.Min, Part.Max), Eye, Along);
					Ghost = At > 0.0 ? FMath::Min(Ghost, At) : Ghost;
				}
				Hits += Ghost < 1.0e9 && !Solid.ContainsByPredicate([&](const FBox& Box)
				{
					const double At = Enters(Box, Eye, Along);
					return At > 0.0 && At < Ghost - 0.02;
				}) ? 1 : 0;
			}
		}
		const FString What = FString::Printf(TEXT("%s from (%.2f, %.2f, %.1f) at pitch %.1f, yaw %.1f, %d of 2304 rays meet it"), *ToText(Rig.Tool->GetCandidate()),
			Eye.X, Eye.Y, Eye.Z, Direction.Rotation().Pitch, Direction.Rotation().Yaw, Hits);
		if (Hits > 20)
		{
			++Seen;
			Faults += SaysOutOfView() ? 1 : 0;
			TestFalse(What + TEXT(": in view"), SaysOutOfView());
		}
		else if (Hits == 0 && SaysOutOfView())
		{
			++Unseen;
			TestEqual(What, ToolLine(Rig).Contains(TEXT("above, out of view")), Rig.Tool->GetCandidate().Origin.Z > Eye.Z);
		}
		else
		{
			++Slivers;  // a strip narrower than a ray: either is right
		}
	}
	AddInfo(FString::Printf(TEXT("A roof's place: %d times in view, %d times not, %d times as good as not"), Seen, Unseen, Slivers));
	TestTrue(TEXT("Enough of both, and few in between"), Seen > 100 && Unseen > 100 && Slivers < (Seen + Unseen) / 10);

	// The way of the player who found it: a wall is set, then the roof taken, and he looks up at the wall before him.
	Rig.WalkTo(2.0, -1.4);
	Rig.Tap(EKeys::Four);
	Rig.LookAt(2.4, 0.0, 2.2);
	TestTrue(TEXT("Below the wall: ") + ToolLine(Rig), Rig.Tool->IsCandidateValid() && ToolLine(Rig).Contains(TEXT("Timber roof\nabove, out of view\n48 of 1,000 kg timber")));
	Rig.Click();
	TestEqual(TEXT("It is placed"), Rig.Build->CountPieces(EAAPieceType::Roof), 2);
	TestTrue(TEXT("And that is said: ") + ToolLine(Rig), ToolLine(Rig).Contains(TEXT("Timber roof\nplaced above, out of view\n48 of 952 kg timber")) && !SaysNo(Rig));
	// Another kind in its place, and from farther away, where one sees its edge.
	Rig.Tap(EKeys::Zero);
	TestTrue(TEXT("In place of the roof he doesn't see: ") + ToolLine(Rig), ToolLine(Rig).Contains(TEXT("in place of the timber roof, above, out of view")));
	Rig.WalkTo(2.0, -8.0);
	Rig.LookAt(2.0, 0.0, 2.2);
	TestTrue(TEXT("From farther away: ") + ToolLine(Rig), Rig.Tool->IsCandidateValid() && ToolLine(Rig).Contains(TEXT("in place of the timber roof\n")) && !SaysOutOfView());
	// Inside, at the floor before his feet, and up.
	Rig.WalkTo(2.0, 2.0);
	Rig.LookAt(2.0, 3.0, 0.0);
	TestTrue(TEXT("Inside, looking down: ") + ToolLine(Rig), SaysOutOfView());
	Rig.LookAt(2.0, 3.0, 4.0);
	TestFalse(TEXT("Inside, looking up: ") + ToolLine(Rig), SaysOutOfView());

	// Beside a base of a thousand walls the looks that find nothing in view, which are the longest, stay short.
	for (int32 Index = 0; Index < 1000; ++Index)
	{
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(-60 + 4 * (Index % 25), 20 + Index / 25, 0), 1));
	}
	TestTrue(TEXT("A large base"), Rig.Build->GetPieces().Num() > 1000);
	const FVector Eye(2.0, -1.4, 1.7);
	double Shortest = 1.0e9;
	for (int32 Try = 0; Try < 30; ++Try)
	{
		const double Began = FPlatformTime::Seconds();
		for (int32 Look = 0; Look < 10; ++Look)
		{
			Rig.Tool->UpdateAim(AABuild::GridToWorld(Eye), (FVector(2.4, 0.0, 2.2) - Eye).GetSafeNormal());
		}
		Shortest = FMath::Min(Shortest, (FPlatformTime::Seconds() - Began) * 100.0);
	}
	AddInfo(FString::Printf(TEXT("A look with a roof in the hand, %d pieces: %.3f ms"), Rig.Build->GetPieces().Num(), Shortest));
	TestTrue(TEXT("Still out of view"), SaysOutOfView());
	TestTrue(FString::Printf(TEXT("A look takes %.3f ms, at most 1"), Shortest), Shortest < 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAADoubleClickRemovesOneTest, "AboveAmbient.Tool.ADoubleClickRemovesOnePiece", AATests::Flags)
bool FAADoubleClickRemovesOneTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 1000.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	// The press behind a wall, and behind that two walls more, one after another in the same look.
	auto Stands = [&Rig](EAAPieceType Type) { return Rig.Build->CountPieces(Type); };
	auto Set = [&]()
	{
		Rig.Tool->PutAway();
		for (const FAAPiece& Piece : { FAAPiece(EAAPieceType::Wall, FIntVector(-2, 0, 0), 1), FAAPiece(EAAPieceType::Press, FIntVector(-1, 1, 0)),
			FAAPiece(EAAPieceType::DoorWall, FIntVector(-2, 5, 0), 1), FAAPiece(EAAPieceType::BrickWall, FIntVector(-2, 7, 0), 1) })
		{
			if (Stands(Piece.Type) == 0)
			{
				TestTrue(TEXT("It stands: ") + ToText(Piece), Rig.Build->PlacePiece(Piece) != 0);
			}
		}
	};
	auto Click = [&Rig](double Hold, double Then)
	{
		Rig.Press(EKeys::LeftMouseButton);
		Rig.Wait(Hold);
		Rig.Release(EKeys::LeftMouseButton);
		Rig.Wait(Then);
	};
	Set();
	Rig.WalkTo(0.0, -3.0);
	Rig.LookAt(0.0, 2.0, 1.2);
	Rig.Tap(EKeys::Seven);
	TestTrue(TEXT("The wall is in the way"), Rig.Tool->GetRemoveTargetId() != 0 && Rig.Build->FindPiece(Rig.Tool->GetRemoveTargetId())->Type == EAAPieceType::Wall);

	// Double clicks of every speed a hand has: the wall goes, the press stays, though it is under the crosshair at once.
	for (const double Between : { 0.05, 0.1, 0.15, 0.2, 0.28 })
	{
		Set();
		Rig.Tap(EKeys::Seven);
		const FString What = FString::Printf(TEXT("Two clicks %.2f s apart: "), Between);
		Click(Between * 0.5, Between * 0.5);
		TestTrue(What + TEXT("the wall is gone, and the press is aimed at"), Stands(EAAPieceType::Wall) == 0 && Rig.Build->FindPiece(Rig.Tool->GetRemoveTargetId())->Type == EAAPieceType::Press);
		Click(0.05, 0.05);
		TestEqual(What + TEXT("the press stands"), Stands(EAAPieceType::Press), 1);
	}
	// A button held down is one click, however long.
	Set();
	Rig.Tap(EKeys::Seven);
	Click(1.5, 0.1);
	TestTrue(TEXT("Held for a second and a half: one piece"), Stands(EAAPieceType::Wall) == 0 && Stands(EAAPieceType::Press) == 1);
	// Whoever clicks on purpose gets on: one after another, half a second apart.
	Set();
	Rig.Tap(EKeys::Seven);
	for (const EAAPieceType Type : { EAAPieceType::Wall, EAAPieceType::Press, EAAPieceType::DoorWall, EAAPieceType::BrickWall })
	{
		TestEqual(FString(TEXT("Before the click: ")) + AABuild::TypeId(Type), Stands(Type), 1);
		Click(0.1, 0.4);
		TestEqual(FString(TEXT("Clicks half a second apart: ")) + AABuild::TypeId(Type), Stands(Type), 0);
	}
	// A click beside everything starts no pause, and the key that takes the remover anew ends one.
	Set();
	Rig.Tap(EKeys::Seven);
	Rig.LookAt(0.0, -4.0, 6.0);
	Click(0.05, 0.05);
	Rig.LookAt(0.0, 2.0, 1.2);
	Click(0.05, 0.05);
	TestEqual(TEXT("After a click at nothing"), Stands(EAAPieceType::Wall), 0);
	Rig.Tool->SelectRemove();
	Rig.Wait(0.05);
	Click(0.05, 0.05);
	TestEqual(TEXT("The remover taken anew"), Stands(EAAPieceType::Press), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAADoubleClickPlacesOneTest, "AboveAmbient.Tool.ADoubleClickPlacesOneMachine", AATests::Flags)
bool FAADoubleClickPlacesOneTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(FAAGoods{});
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	for (int32 X = -4; X < 8; X += 4)
	{
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(X, 0, 0)));
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(X, 4, 0)));
	}
	auto Click = [&Rig](double Hold, double Then)
	{
		Rig.Press(EKeys::LeftMouseButton);
		Rig.Wait(Hold);
		Rig.Release(EKeys::LeftMouseButton);
		Rig.Wait(Then);
	};
	Rig.WalkTo(0.0, -2.0);
	Rig.LookAt(0.5, 4.0, 0.05);
	const FRotator Ahead = Rig.Controller->GetControlRotation();
	int32 Machines = 0;
	int32 InFront = 0;
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		if (UAABuildToolComponent::GoesInRows(Type) || !UAAEconomySubsystem::CanBeBuilt(Type))
		{
			continue;
		}
		++Machines;
		// Goods for many, so the tool stays in the hand after the first.
		FAAGoods Goods;
		Goods.Add(UAAEconomySubsystem::PriceOf(Type), 40.0);
		Rig.Heat->PutGoods(Rig.StoreId, Goods);
		const TArray<FAAPiece> Before = Rig.Build->GetPieces();
		auto Placed = [&]() { return Rig.Build->GetPieces().Num() - Before.Num(); };
		auto Again = [&]()
		{
			for (const FAAPiece& Piece : TArray<FAAPiece>(Rig.Build->GetPieces()))
			{
				if (!Before.ContainsByPredicate([&Piece](const FAAPiece& Old) { return Old.Id == Piece.Id; }))
				{
					Rig.Build->RemovePiece(Piece.Id);
				}
			}
			Rig.Controller->SetControlRotation(Ahead);
			Rig.Tool->SelectPiece(Type);
			Rig.Wait(0.1);
		};
		// Double clicks of every speed a hand has: one stands, though the crosshair is on it at once and another one would go in front of it.
		for (const double Between : { 0.05, 0.1, 0.15, 0.2, 0.28 })
		{
			const FString What = FString::Printf(TEXT("%s, two clicks %.2f s apart: "), AABuild::TypeId(Type), Between);
			Again();
			Click(Between * 0.5, Between * 0.5);
			TestTrue(What + TEXT("one stands, and there is enough for the next"), Placed() == 1 && Rig.Tool->GetSelected() == Type);
			Click(0.05, 0.05);
			TestEqual(What + TEXT("no second one"), Placed(), 1);
		}
		// Whoever clicks on purpose gets on: half a second later in the same look, or at once at another place.
		Again();
		Click(0.1, 0.4);
		const bool bFits = Rig.Tool->IsCandidateValid();
		Click(0.1, 0.1);
		TestEqual(FString::Printf(TEXT("%s, half a second later: the next one, if it fits"), AABuild::TypeId(Type)), Placed(), bFits ? 2 : 1);
		InFront += bFits ? 1 : 0;
		Again();
		Click(0.05, 0.05);
		Rig.Controller->SetControlRotation(Ahead + FRotator(0.0, 40.0, 0.0));
		Rig.Wait(0.05);
		TestTrue(FString::Printf(TEXT("%s: there is room beside it"), AABuild::TypeId(Type)), Rig.Tool->IsCandidateValid());
		Click(0.05, 0.05);
		TestEqual(FString::Printf(TEXT("%s, at once at another place"), AABuild::TypeId(Type)), Placed(), 2);
		// And the key that takes it anew ends the pause.
		if (bFits)
		{
			Again();
			Click(0.05, 0.05);
			Rig.Tool->SelectPiece(Type);
			Rig.Wait(0.05);
			Click(0.05, 0.05);
			TestEqual(FString::Printf(TEXT("%s, taken anew"), AABuild::TypeId(Type)), Placed(), 2);
		}
		Again();
		Rig.Tool->PutAway();
	}
	AddInfo(FString::Printf(TEXT("%d machines, %d of them with room for another in front"), Machines, InFront));
	TestTrue(TEXT("Some have room in front"), InFront >= 4);
	return true;
}

	/** A game by its save: whatever a test does to it can be taken back. */
	struct FTakenBack
	{
		UAASaveSubsystem* Saves = nullptr;
		FString Saved;

		explicit FTakenBack(const FToolRig& Rig) : Saves(Rig.World->GetSubsystem<UAASaveSubsystem>()), Saved(Saves->SaveToString()) {}
		bool Load() const
		{
			FString Error;
			return Saves->LoadFromString(Saved, Error);
		}
	};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARemoveOpensTest, "AboveAmbient.Tool.RemoveSaysWhichWarmRoomItOpens", AATests::Flags)
bool FAARemoveOpensTest::RunTest(const FString& Parameters)
{
	FToolRig Rig(UAAEconomySubsystem::StartingGoods());
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	// A hut of 8 x 12 m with a warm room of 8 x 4 m, a cold one of 8 x 8 m behind a partition, a wall that stands free
	// in the cold one, a yard without a roof beside the warm one, and a wall in the open.
	const FIntVector Hut(-12, 0, 0);
	auto Set = [&](EAAPieceType Type, int32 X, int32 Y, int32 Z, uint8 Rotation)
	{
		const int32 Id = Rig.Build->PlacePiece(FAAPiece(Type, Hut + FIntVector(X, Y, Z), Rotation));
		TestTrue(FString::Printf(TEXT("%s at %d %d %d stands"), AABuild::TypeId(Type), X, Y, Z), Id != 0);
		return Id;
	};
	for (int32 X = 0; X < 8; X += 4)
	{
		for (int32 Y = 0; Y < 12; Y += 4)
		{
			Set(EAAPieceType::Foundation, X, Y, 0, 0);
			Set(X == 0 && Y == 0 ? EAAPieceType::RoofVent : EAAPieceType::Roof, X, Y, 4, 0);
		}
		Set(EAAPieceType::Wall, X, 0, 0, 3);
		Set(X == 0 ? EAAPieceType::BrickWall : EAAPieceType::Wall, X, 4, 0, 1);  // the partition
		Set(EAAPieceType::Wall, X, 12, 0, 1);
	}
	for (int32 Y = 0; Y < 12; Y += 4)
	{
		Set(Y == 0 ? EAAPieceType::DoorWall : EAAPieceType::Wall, 0, Y, 0, 2);
		Set(Y == 4 ? EAAPieceType::WallVent : EAAPieceType::Wall, 8, Y, 0, 0);
	}
	Set(EAAPieceType::Wall, 4, 7, 0, 0);    // free in the cold room
	Set(EAAPieceType::Wall, 8, 0, 0, 3);    // the yard
	Set(EAAPieceType::Wall, 8, 4, 0, 1);
	Set(EAAPieceType::Wall, 12, 0, 0, 0);
	Set(EAAPieceType::Wall, -4, 6, 0, 0);   // in the open
	const int32 Heater = Set(EAAPieceType::Bloomery, 4, 1, 0, 0);
	const FVector InWarm = AABuild::GridToWorld(FVector(Hut) + FVector(2.5, 2.5, 1.5));
	const FVector InCold = AABuild::GridToWorld(FVector(Hut) + FVector(2.5, 8.5, 1.5));
	auto RoomAt = [&Rig](const FVector& At)
	{
		FAARoomView Room;
		Rig.Heat->GetRoomView(At, Room);
		return Room;
	};
	auto WarmTo = [&](double Celsius)
	{
		Rig.Heat->SetSteadyHeat(Heater, 60000.0);
		for (int32 Second = 0; Second < 3000 && RoomAt(InWarm).Celsius < Celsius; ++Second)
		{
			Rig.Heat->AdvanceSim(1.0, false);
		}
		Rig.Heat->SetSteadyHeat(Heater, 0.0);
	};

	// The remover at a piece, wherever that is: from two metres in front of its middle.
	auto AimAt = [&](const FAAPiece& Piece)
	{
		const FAAGridBox Cells = AABuild::GetCells(Piece);
		const FVector Middle = (FVector(Cells.Min) + FVector(Cells.Max)) * 0.5 + FVector(0.0, 0.0, AABuild::IsWall(Piece.Type) ? 1.0 : 0.0);
		const int32 Across = AABuild::IsWall(Piece.Type) ? (Piece.Rotation & 1) : 2;
		for (const double Side : { -1.6, 1.6, -0.7, 0.7 })
		{
			FVector Eye = Middle;
			Eye[Across] += Side;
			Rig.Tool->UpdateAim(AABuild::GridToWorld(Eye), (Middle - Eye).GetSafeNormal());
			if (Rig.Tool->GetRemoveTargetId() == Piece.Id)
			{
				return true;
			}
		}
		return false;
	};

	int32 ToOutside = 0;
	int32 ToRoom = 0;
	int32 Nothing = 0;
	auto TryAll = [&](const TCHAR* State)
	{
		const FTakenBack Before(Rig);
		const TArray<FAAPiece> Pieces = Rig.Build->GetPieces();
		for (const FAAPiece& Piece : Pieces)
		{
			Rig.Tool->SelectRemove();
			const FString What = FString::Printf(TEXT("%s, %s"), State, *ToText(Piece));
			if (!TestTrue(What + TEXT(": the remover finds it"), AimAt(Piece)))
			{
				continue;
			}
			const FAARoomView Warm = RoomAt(InWarm);
			const FAARoomView Cold = RoomAt(InCold);
			const FString Said = Rig.Tool->GetRemark().ToString();
			TestEqual(What + TEXT(": what it says stands on the screen"), ToolLine(Rig).Contains(TEXT("Opens the room")), !Said.IsEmpty());
			if (!Rig.Tool->GetRefund().bPossible)
			{
				TestTrue(What + TEXT(": can't be removed, so it opens nothing"), Said.IsEmpty() && Piece.Type == EAAPieceType::Store);
				continue;
			}
			// What happens when it is done.
			TestTrue(What + TEXT(": removed"), Rig.Economy->Remove(Piece.Id));
			const FAARoomView WarmAfter = RoomAt(InWarm);
			const FAARoomView ColdAfter = RoomAt(InCold);
			const bool bWarmOpen = Warm.Kind == FAARoomView::EKind::Room && WarmAfter.Kind != FAARoomView::EKind::Room && Warm.Celsius > Rig.Heat->GetAmbientCelsius() + 5.0;
			const bool bColdOpen = Cold.Kind == FAARoomView::EKind::Room && ColdAfter.Kind != FAARoomView::EKind::Room && Cold.Celsius > Rig.Heat->GetAmbientCelsius() + 5.0;
			const bool bJoined = Warm.Room != Cold.Room && WarmAfter.Kind == FAARoomView::EKind::Room && WarmAfter.Room == ColdAfter.Room && FMath::Abs(Warm.Celsius - Cold.Celsius) > 5.0;
			FString Right;
			if (bWarmOpen || bColdOpen)
			{
				Right = FString::Printf(TEXT("Opens the room (%d \u00B0C) to the outside"), FMath::RoundToInt32(bWarmOpen ? Warm.Celsius : Cold.Celsius));
			}
			else if (bJoined)
			{
				Right = FString::Printf(TEXT("Opens the room (%d \u00B0C) to the next one (%d \u00B0C)"), FMath::RoundToInt32(FMath::Max(Warm.Celsius, Cold.Celsius)), FMath::RoundToInt32(FMath::Min(Warm.Celsius, Cold.Celsius)));
			}
			TestEqual(What, Said, Right);
			(Right.IsEmpty() ? Nothing : bJoined ? ToRoom : ToOutside) += 1;
			if (!TestTrue(What + TEXT(": and taken back"), Before.Load()))
			{
				return;
			}
		}
	};

	TryAll(TEXT("As cold as outdoors"));
	TestEqual(TEXT("As cold as outdoors: nothing to say about any piece"), ToOutside + ToRoom, 0);
	WarmTo(45.0);
	AddInfo(FString::Printf(TEXT("%.1f C in the warm room, %.1f C in the other, %.1f C outdoors"), RoomAt(InWarm).Celsius, RoomAt(InCold).Celsius, Rig.Heat->GetAmbientCelsius()));
	TestTrue(TEXT("Two rooms, one of them warm"), RoomAt(InWarm).Celsius > 44.0 && RoomAt(InCold).Kind == FAARoomView::EKind::Room && RoomAt(InCold).Room != RoomAt(InWarm).Room);
	TryAll(TEXT("Warm"));
	AddInfo(FString::Printf(TEXT("%d pieces open a warm room to the outside, %d to the next, %d do neither"), ToOutside, ToRoom, Nothing));
	TestTrue(TEXT("Four walls, two roofs and two foundations round the warm room, the partition's two walls, and all the rest"), ToOutside == 8 && ToRoom == 2 && Nothing > 40);

	// With the button and the eyes of a player: it stands above the piece's own line, and the click still does it.
	Rig.WalkTo(-14.0, 2.0);
	Rig.Tap(EKeys::Q);
	Rig.LookAt(-12.0, 3.4, 1.5);
	Rig.Tap(EKeys::Seven);
	const FString Line = ToolLine(Rig);
	TestTrue(TEXT("The hut's side: ") + Line, Line.Find(TEXT("to the outside")) != INDEX_NONE && Line.Find(TEXT("to the outside")) < Line.Find(TEXT("gives nothing back")));
	Rig.Click();
	TestTrue(TEXT("It is open"), RoomAt(InWarm).Kind != FAARoomView::EKind::Room);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARowFromTwoStoresTest, "AboveAmbient.Tool.ARowThatTwoStoresPay", AATests::Flags)
bool FAARowFromTwoStoresTest::RunTest(const FString& Parameters)
{
	// Timber for two walls in the store beside the site, for one more in another farther away.
	FToolRig Rig(FAAGoods({ { TEXT("timber"), 100.0 } }));
	if (!TestTrue(TEXT("A player with a build tool"), Rig.IsReady()))
	{
		return false;
	}
	const int32 Far = Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(24, 4, 0)));
	Rig.Heat->PutGoods(Far, FAAGoods({ { TEXT("timber"), 60.0 } }));
	for (int32 X = -8; X < 8; X += 4)
	{
		Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(X, 0, 0)));
	}
	Rig.WalkTo(0.0, -6.0);
	Rig.Tap(EKeys::Two);
	Rig.LookAt(-6.0, 0.0, 1.5);
	Rig.Press(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	Rig.LookAt(-2.0, 0.0, 1.5);
	FString Line = ToolLine(Rig);
	TestTrue(TEXT("One more, from the store beside it: ") + Line, Rig.Tool->GetRow().Num() == 1 && Line.Contains(TEXT("\n48 of 52 kg timber\n")));
	Rig.LookAt(2.0, 0.0, 1.5);
	Line = ToolLine(Rig);
	TestTrue(TEXT("Two more, all green"), Rig.Tool->IsGhostGreen() && Rig.Tool->GetRow().Num() == 2);
	TestTrue(TEXT("The two stores have it, so nothing says that it isn't there: ") + Line, Line.Contains(TEXT("\n96 kg timber\n")) && !Line.Contains(TEXT("there)")));
	Rig.LookAt(6.0, 0.0, 1.5);
	Line = ToolLine(Rig);
	TestTrue(TEXT("A fourth can't be paid: ") + Line, !Rig.Tool->IsGhostGreen() && Rig.Tool->GetRow().Num() == 2 && Line.Contains(TEXT("kg timber missing")));
	Rig.Release(EKeys::LeftMouseButton);
	Rig.Wait(0.1);
	TestEqual(TEXT("Three stand"), Rig.Build->CountPieces(EAAPieceType::Wall), 3);
	TestTrue(TEXT("and both stores have paid"), Rig.Heat->CountGoods(Rig.StoreId, TEXT("timber")) == 4.0 && Rig.Heat->CountGoods(Far, TEXT("timber")) == 12.0);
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
