#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "AAGoods.h"

class FJsonObject;

/** An order of the survey, as it stands now. */
struct FAAOrder
{
	FName Id;
	int32 Number = 0;            // 1 for the first
	FText Title;                 // "Ten frames"
	FText Text;                  // "The survey asks for ten frames, for its relay masts."
	FAAGoods Want;
	FAAGoods Have;               // counted towards it so far
	double DueHours = -1.0;      // hours from now, or -1 if it has no end
};

/** What the survey says and sends when an order is given, met or missed. */
struct FAAOrderNews
{
	FText Text;
	FText Besides;                                 // said right after it, as a message of its own; mostly empty
	FText Ended;                                   // if an order is over with this, done or missed: that, in a few words
	FAAGoods Goods;                                // for the station's store
	TArray<TPair<EAAPieceType, int32>> Crates;     // machines in crates
};

/**
 * The survey's orders, one after the other (spec 004, B6), as plain data like the night's test. The
 * orders, their words and their thanks are the mockup's:
 *  1. make iron: the first bloom, which stays here;
 *  2. ten frames, for a second bloomery, a second press and 600 kg timber;
 *  3. twenty more by the first 07:30 or 17:30 that is at least 72 hours away: so long the ore for them takes to come.
 *
 * What the survey takes with it counts if it was made since the order was given and lies in a store now:
 * frames that went into a machine can't be handed over. It is taken at once when all of it is there.
 */
class ABOVEAMBIENT_API FAAOrderBook
{
public:
	/** How much there is of an item. */
	using FCount = TFunctionRef<double(FName)>;

	/** The number of orders there are. */
	static int32 Num();
	/** Whether any of them asks for an item. */
	static bool AsksFor(FName Item);

	/**
	 * Moves on by one step of the sim. Hours is the clock since the start (see AANightRules.h), Made
	 * what machines have finished since the game began, InStores what lies in all stores together. Take
	 * is asked once, when an order is met, to fetch what the survey takes with it: true if it could.
	 * Returns true if there is news: the first order at the first step, by day with what the coming night
	 * asks for, then each time one is met or missed.
	 */
	bool Step(double Hours, FCount Made, FCount InStores, TFunctionRef<bool(const FAAGoods&)> Take, FAAOrderNews& OutNews);

	/** The order that stands, or null if there is none (yet, or any more). */
	const FAAOrder* GetOrder() const { return bStands ? &Order : nullptr; }
	/** All orders are behind us. */
	bool IsDone() const { return bBegun && !bStands; }
	/** What the survey said to the last order that was met or missed; empty before. */
	const FText& GetLastAnswer() const { return LastAnswer; }
	/** What became of that order, for the board: "The order before: the first iron, done." Empty before. */
	FText LastOrderText() const;

	void Save(FJsonObject& Out) const;
	/** False, with the reason, if what was saved is damaged; Out is then not to be used. */
	static bool Load(const FJsonObject& Saved, FAAOrderBook& Out, FString& OutError);

	/** The first 07:30 or 17:30 that is at least so many hours after a time. Both since the start. */
	static double DueAfter(double Hours, double AtLeast);
	/** "26 h left", "40 min left". */
	static FText TimeLeftText(double Hours);
	/** What is said after the last order. */
	static FText NoMoreText();

private:
	void Give(int32 InIndex, double Hours, FCount Made);

	bool bBegun = false;
	bool bStands = false;
	int32 Index = 0;
	double Due = -1.0;           // since the start; -1: no end
	FAAGoods MadeBefore;         // of what it asks for, made before it was given
	FAAOrder Order;
	FText LastAnswer;
};
