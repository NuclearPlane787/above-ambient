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

#endif
