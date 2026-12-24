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
