#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAGameWindows.h"
#include "AAHUD.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AAPlayerController.h"
#include "AARandomPlayer.h"
#include "AASaveSubsystem.h"
#include "AASimWorld.h"
#include "AAThermalVisorComponent.h"
#include "GameFramework/Pawn.h"

// What the random players (AARandomPlayer.h) have found, each once more as a test of its own.

namespace AAFoundAtRandom
{
	/** All heat there is and all that has gone, less what came with building: the same for ever, but for fires. */
	double HeatBook(const AARandom::FGame& Game)
	{
		const FAAHeatWorld& Heat = Game.Sim().Heat;
		return Heat.GetTotalEnergy() + Heat.GetEnergyLostToAmbient() - Heat.GetBooks().FromBuilding;
	}

	const FIntPoint Screens[] = { { 1280, 720 }, { 1280, 800 }, { 1920, 1080 }, { 3440, 1440 } };

	/** The screen as the HUD draws it every frame. */
	FAAHudPainter DrawHud(const AARandom::FGame& Game, const FIntPoint& Screen)
	{
		FAAHudPainter Painter(Screen.X, Screen.Y);
		if (AAAHUD* Hud = Cast<AAAHUD>(Game.Player->GetHUD()))
		{
			Hud->DrawAll(Painter);
		}
		return Painter;
	}

	/** Puts the player there, m, looking at a point. */
	void Stand(AARandom::FGame& Game, const FVector2D& At, const FVector& LookAt)
	{
		Game.Player->GetPawn()->SetActorLocation(AABuild::GridToWorld(FVector(At.X, At.Y, 0.98)), false, nullptr, ETeleportType::TeleportPhysics);
		Game.World.Tick(2);
		FVector Eye;
		FRotator Before;
		Game.Player->GetPlayerViewPoint(Eye, Before);
		Game.Player->SetControlRotation((AABuild::GridToWorld(LookAt) - Eye).Rotation());
		Game.World.Tick(2);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFoundSaveAfterBuilding, "AboveAmbient.Random.Found.ASaveRightAfterBuildingKeepsTheHeatBook", AATests::Flags)
bool FAAFoundSaveAfterBuilding::RunTest(const FString& /*Parameters*/)
{
	// Player 4: a wall of the closed station was taken down, and the game saved before the sim's next step. The air
	// that got out was missing from the saved book of heat: 0.6 MJ from nothing in the loaded game.
	using namespace AARandom;
	FGame Game;
	FGame Loaded;
	if (!TestTrue(TEXT("two games"), Game.IsReady() && Loaded.IsReady()) || !TestTrue(TEXT("the station stands"), PlaceStation(Game)))
	{
		return false;
	}
	Game.Heat->AdvanceSim(20.0, true);
	const double Before = AAFoundAtRandom::HeatBook(Game);
	const FAAPiece* Wall = Game.Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Wall; });
	TestTrue(TEXT("a wall comes down"), Wall != nullptr && Game.Build->RemovePiece(Wall->Id));
	const FString Text = Game.Saves->SaveToString();
	FString Error;
	if (!TestTrue(TEXT("the save loads"), Loaded.Saves->LoadFromString(Text, Error)))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("nothing from nothing: the book of heat stood at %g J, and now at %g J"), Before, AAFoundAtRandom::HeatBook(Game)), FMath::Abs(AAFoundAtRandom::HeatBook(Game) - Before) < 1.0);
	TestTrue(FString::Printf(TEXT("the same book in the loaded game: %.17g J and %.17g J"), AAFoundAtRandom::HeatBook(Game), AAFoundAtRandom::HeatBook(Loaded)),
		AAFoundAtRandom::HeatBook(Game) == AAFoundAtRandom::HeatBook(Loaded));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFoundFlueFlash, "AboveAmbient.Random.Found.TheFlueDoesNotFlashWhenABatchEnds", AATests::Flags)
bool FAAFoundFlueFlash::RunTest(const FString& /*Parameters*/)
{
	// Player 3: a kiln that makes charcoal said "4,599 kW up the flue" for a tenth of a second at the end of each batch.
	using namespace AARandom;
	FGame Game;
	if (!TestTrue(TEXT("a game with the station"), Game.IsReady() && PlaceStation(Game)))
	{
		return false;
	}
	const int32 Kiln = Game.Economy->Build(FAAPiece(EAAPieceType::Kiln, FIntVector(3, 1, 0)));
	TestTrue(TEXT("a kiln that makes charcoal"), Kiln != 0 && Game.Heat->SetRecipes(Kiln, { TEXT("charcoal") }));
	FAAMachineView View;
	double MostFire = 0.0;
	double MostFlue = 0.0;
	for (int32 Step = 0; Step < 12000 && View.BatchesDone < 3; ++Step)
	{
		Game.Heat->AdvanceSim(Game.Heat->GetStepSeconds(), true);
		Game.Heat->GetMachineView(Kiln, View);
		MostFire = FMath::Max(MostFire, View.FireKilowatts);
		MostFlue = FMath::Max(MostFlue, View.FlueKilowatts);
	}
	TestEqual(TEXT("batches"), View.BatchesDone, static_cast<int64>(3));
	// 50 MJ of wood gas in 120 s are 11.6 kW on the game's clock. No more than that and the fire can go up the flue.
	TestTrue(FString::Printf(TEXT("the fire gives %.1f kW at the most, the flue takes %.1f"), MostFire, MostFlue), MostFlue > 1.0 && MostFlue <= MostFire + 12.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFoundRemoverLine, "AboveAmbient.Random.Found.WhatIsInsideFitsTheScreen", AATests::Flags)
bool FAAFoundRemoverLine::RunTest(const FString& /*Parameters*/)
{
	// Player 9 pointed the remover at a machine with much in it: the line that lists what comes back ran out of the screen on both sides.
	using namespace AAFoundAtRandom;
	AARandom::FGame Game(true);
	if (!TestTrue(TEXT("a game with the station"), Game.IsReady() && AARandom::PlaceStation(Game)))
	{
		return false;
	}
	FAAGoods Much;
	for (const FName Item : AAGoods::AllItems())
	{
		Much.Add(Item, 120.0);
	}
	UAABuildToolComponent* Tool = Game.Player->GetBuildTool();
	for (const bool bOther : { true, false })
	{
		// Once the station's store takes it all; once that is too far away, and the line says for what there is no room.
		const int32 Store = Game.Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(bOther ? 6 : 60, 1, 0)));
		if (!TestTrue(TEXT("a store with some of everything"), Store != 0 && Game.Heat->PutGoods(Store, Much)))
		{
			return false;
		}
		const FAAGridBox Box = AABuild::GetCells(*Game.Build->FindPiece(Store));
		const FVector Middle = (FVector(Box.Min) + FVector(Box.Max)) * 0.5;
		Stand(Game, FVector2D(Middle.X + 3.0, Middle.Y), Middle);
		Tool->SelectSlot(UAABuildToolComponent::RemoveSlot);
		Game.World.Tick(2);
		TestEqual(TEXT("the store under the crosshair"), Tool->GetRemoveTargetId(), Store);
		TestEqual(TEXT("it can be removed"), Tool->GetRefund().bPossible, bOther);
		for (const FIntPoint& Screen : Screens)
		{
			const FAAHudPainter Painter = DrawHud(Game, Screen);
			TestEqual(FString::Printf(TEXT("%d x %d"), Screen.X, Screen.Y), AARandom::CheckScreen(Painter), FString());
			FString All;
			for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
			{
				All += Mark.Text + TEXT(" ");
			}
			for (const FAAGoodsLine& Line : Much.Lines)
			{
				const FString Amount = AAGoods::AmountText(Line.Item, Line.Quantity).ToString();
				TestTrue(FString::Printf(TEXT("%d x %d: says '%s'"), Screen.X, Screen.Y, *Amount), All.Contains(Amount));
			}
		}
		Tool->PutAway();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFoundBoardOverRoom, "AboveAmbient.Random.Found.TheNoticeBoardLiesOverNoPanel", AATests::Flags)
bool FAAFoundBoardOverRoom::RunTest(const FString& /*Parameters*/)
{
	// Players 6, 10 and 36 read the notice board inside a room: the panel of the room stuck out from under it, cut in half.
	using namespace AAFoundAtRandom;
	AARandom::FGame Game(true);
	if (!TestTrue(TEXT("a hut"), Game.IsReady() && AARandom::PlaceStation(Game) && AARandom::BuildEveningHut(Game)))
	{
		return false;
	}
	Stand(Game, FVector2D(2.0, 8.0), FVector(2.0, 12.0, 1.0));
	Game.Player->GetVisor()->SetVisorEnabled(true);
	Game.World.Tick(2);
	auto Says = [](const FAAHudPainter& Painter, const TCHAR* Text)
	{
		return Painter.GetMarks().ContainsByPredicate([Text](const FAAHudPainter::FMark& Mark) { return Mark.Text.Contains(Text); });
	};
	for (const FIntPoint& Screen : Screens)
	{
		const FString What = FString::Printf(TEXT("%d x %d"), Screen.X, Screen.Y);
		Game.Player->GetWindows().Close();
		TestTrue(What + TEXT(": the room is shown"), Says(DrawHud(Game, Screen), TEXT("average of")));
		Game.Player->GetWindows().Open(AAGameWindows::MakeBoardWindow(*Game.Player));
		const FAAHudPainter Painter = DrawHud(Game, Screen);
		TestTrue(What + TEXT(": the board"), Says(Painter, TEXT("Order")));
		TestFalse(What + TEXT(": the room's panel is under it"), Says(Painter, TEXT("average of")));
		TestFalse(What + TEXT(": the visor's scale is under it"), Painter.GetMarks().ContainsByPredicate([](const FAAHudPainter::FMark& Mark) { return Mark.Text == TEXT("-30"); }));
		TestEqual(What, AARandom::CheckScreen(Painter), FString());
	}
	return true;
}

#endif
