#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAEconomySubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AARandomPlayer.h"
#include "AASaveSubsystem.h"
#include "AASimWorld.h"

// What the random players (AARandomPlayer.h) have found, each once more as a test of its own.

namespace AAFoundAtRandom
{
	/** All heat there is and all that has gone, less what came with building: the same for ever, but for fires. */
	double HeatBook(const AARandom::FGame& Game)
	{
		const FAAHeatWorld& Heat = Game.Sim().Heat;
		return Heat.GetTotalEnergy() + Heat.GetEnergyLostToAmbient() - Heat.GetBooks().FromBuilding;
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

#endif
