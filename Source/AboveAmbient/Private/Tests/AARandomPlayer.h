#pragma once

#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildTypes.h"
#include "AAGoods.h"

class AAAPlayerController;
class FAAHudPainter;
class FAASimWorld;
class UAABuildSubsystem;
class UAAEconomySubsystem;
class UAAHeatBridgeSubsystem;
class UAANightSubsystem;
class UAASaveSubsystem;
class UAATimeOfDaySubsystem;

/**
 * Players who do whatever comes into their heads (spec 004, B9), the same for the same seed. Some build a hut
 * with working machines first and then go on at random, others leave rubble. What they do goes through the calls
 * that the keys and the windows end in. After everything they do the world is looked over: see FBooks and the
 * Check functions. They run in a test (AARandomPlayerTests.cpp); Tools/harness/random-players.ps1 starts forty.
 */
namespace AARandom
{
	/** A game with a player, a floor to stand on and the field station. */
	struct FGame
	{
		/** Without visuals the pieces cannot be aimed at: they have no collision. */
		explicit FGame(bool bVisuals = false);
		bool IsReady() const;
		/** The sim itself, for the checks. The game's own code never sees it. */
		const FAASimWorld& Sim() const;
		/** Hours since the midnight before the first day. */
		double Now() const;

		AATests::FTestWorld World;
		UAABuildSubsystem* Build = nullptr;
		UAAEconomySubsystem* Economy = nullptr;
		UAAHeatBridgeSubsystem* Heat = nullptr;
		UAANightSubsystem* Night = nullptr;
		UAASaveSubsystem* Saves = nullptr;
		UAATimeOfDaySubsystem* Clock = nullptr;
		AAAPlayerController* Player = nullptr;
	};

	/** The station at its place, with what the player arrives with in its store. */
	bool PlaceStation(FGame& Game);
	/** The hut of the second evening, 12 x 8 m from Site on, door shut, with one of each machine; the kiln makes charcoal, the stove stays unlit. False if a piece was refused. */
	bool BuildEveningHut(FGame& Game, const FIntVector& Site = FIntVector(-4, 4, 0));

	/**
	 * What must lie in all stores and machines together, item by item, kept from outside: what was given, came
	 * with the sledge or as thanks, what the pieces cost and gave back, what batches used and made, what
	 * burnt. It looks at the sim after every step, so it knows which batch was finished with which goods.
	 * And it judges the nights a second time, by its own count of their steps.
	 */
	class FBooks
	{
	public:
		/** Begins with what is there now. The pieces that stand cost nothing and give nothing back. */
		explicit FBooks(FGame& InGame);
		~FBooks();
		FBooks(const FBooks&) = delete;
		FBooks& operator=(const FBooks&) = delete;

		void Given(const FAAGoods& Goods);
		/** To be called after everything that is not a step of the sim: books the pieces that came and went. */
		void Settle();
		/** What is wrong, or nothing: the goods to 1e-6 kg, the crates, the sledges by the clock, each night's verdict. */
		FString Check() const;
		/** The most that an item was off so far, kg. */
		double GetWorstKg() const { return WorstKg; }

		/** A night as its steps showed it. */
		struct FNight
		{
			int32 Steps = 0;
			int32 Iron = 0;        // steps in which a bloomery moved on
			double Frames = 0.0;
			double Slowest = 1.0;  // of the machines that had work: the lowest mean over the steps with work of one slot
			struct FSlot
			{
				int32 Slot = -1;
				int32 Steps = 0;
				double Sum = 0.0;
			};
			TMap<int32, FSlot> Slots;  // the last one of each machine
		};
		/** What belongs to a saved game: kept with it, and put back when it is loaded. */
		struct FPage
		{
			TArray<double> Items;             // by the sim's item: kg or pieces
			TMap<int32, EAAPieceType> Known;  // pieces that stand
			TSet<int32> Free;                 // those that nobody paid for
			TSet<int32> FromCrate;
			TMap<EAAPieceType, int32> Crates;
			int32 Order = 0;                  // the order that stands, 1 for the first; one more than there are when all are over
			int32 Sledges = 0;
			TArray<FNight> Nights;  // the last one is still under way if bNight
			bool bNight = false;
		};
		const FPage& GetPage() const { return Page; }
		void PutBack(const FPage& Saved);

	private:
		/** A machine of the sim as it was after the last step. */
		struct FHand;
		void HandleStep(double DtSeconds);
		void HandleSledge(const FAAGoods& Goods);
		void LookAtMachines(bool bBook);
		void LookAtNight();
		void LookAtOrders();
		void Add(const FAAGoods& Goods, double Times);

		FGame& Game;
		FPage Page;
		TArray<FHand> Hands;
		bool bIron = false;        // in the step just taken
		double FramesMade = 0.0;
		FString Fault;
		mutable double WorstKg = 0.0;
		double Began = 0.0;
		FDelegateHandle StepHandle;
		FDelegateHandle SledgeHandle;
	};

	// Each says what is wrong, or nothing.

	/** Every piece as the game shows it: machines, stores, doors and vents. */
	FString CheckPieces(const FGame& Game);
	/** Every cell and face where something stands or might stand: what the sim has there, and which cells are rooms, worked out anew from the pieces. */
	FString CheckCells(const FGame& Game);
	/** Every temperature: a number, no colder than the coldest hour, no hotter than the hottest fire. And the books of heat: what is there came in and has not gone. */
	FString CheckTemperatures(const FGame& Game);
	/** What the thermal visor is told about each chunk. It keeps the copies it was given, as the visor does. */
	class FVisorWatch
	{
	public:
		/** Every cell in the right zone, and every earlier copy still good while its chunk's number has stayed. */
		FString Check(const FGame& Game);

	private:
		struct FCopy
		{
			uint32 Revision = 0;
			TArray<FVector4f> Cells;
		};
		TMap<FIntVector, FCopy> Copies;
	};
	/** What a painter without a canvas was asked to write: on the screen, large enough, none over another, and no number gone wrong. */
	FString CheckScreen(const FAAHudPainter& Painter);
	/** Whether two games are the same to the last bit, and if not, what differs. Where the player stands does not count. */
	FString CompareGames(const FGame& A, const FGame& B);

	/** What one player did. */
	struct FRun
	{
		int32 Seed = 0;
		FString Kind;
		int32 Asked = 0;
		int32 Done = 0;         // things done or tried
		int32 Refused = 0;      // of those: the game said no
		int32 Pieces = 0;       // at the end
		int32 NightsPassed = 0;
		int32 NightsJudged = 0;
		int32 Order = 0;        // the survey's order that stands
		int32 Compared = 0;     // how often a loaded copy of the game was compared with it
		uint64 Steps = 0;       // of the sim
		double StepMs = 0.0;    // the mean
		double WorstStepMs = 0.0;  // the highest mean over one stretch of time
		double WorstActMs = 0.0;   // the slowest placing or removing, with the step after it
		FString WorstAct;
		double WorstKg = 0.0;
		double Megabytes = 0.0;    // what the program holds more at the end than before he came
		double Seconds = 0.0;
		/** What went wrong, with the last twenty things he did; empty if nothing did. */
		FString Fault;
		TArray<FString> Last;

		/** One line for the log. */
		FString ToString() const;
	};
	/**
	 * Lets one player play. Stops at the first fault, or after so many seconds of real time. A copy of the game
	 * that was loaded from a save does the same things for a while and is compared at the end; bCareful: after each.
	 */
	FRun Play(int32 Seed, int32 Acts, double MostSeconds, bool bCareful = false);
}

#endif
