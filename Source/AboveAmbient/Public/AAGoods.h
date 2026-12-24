#pragma once

#include "CoreMinimal.h"

/**
 * Goods as the game sees them: the name of an item in Data/items.json and a quantity, in kg for loose
 * material and in pieces for parts. Plain data, no sim types: the heat bridge turns lots into these.
 */
struct FAAGoodsLine
{
	FName Item;
	double Quantity = 0.0;
};

/** A list of goods: one line per item, in the order they were first added. */
struct ABOVEAMBIENT_API FAAGoods
{
	TArray<FAAGoodsLine> Lines;

	FAAGoods() = default;
	FAAGoods(std::initializer_list<FAAGoodsLine> InLines);

	/** Adds to (or, with a negative quantity, takes from) an item's line. A line that comes to nothing goes. */
	void Add(FName Item, double Quantity);
	void Add(const FAAGoods& Other, double Times = 1.0);
	double Count(FName Item) const;
	bool IsEmpty() const { return Lines.Num() == 0; }
	/** What this list lacks of another, in the order of the other: a price against what a store has. A part of a piece counts for nothing. */
	FAAGoods Lacks(const FAAGoods& Wanted) const;
	/** What can be handed out of it: whole pieces, and loose material as it is. */
	FAAGoods Whole() const;
	/** "27 bricks, 40 kg clay, 4 rods"; empty text for no goods. A part of a piece is not told of. */
	FText ToText() const;
};

namespace AAGoods
{
	/** Quantities closer to each other than this are the same: the sim rounds to 1e-6. */
	constexpr double Tolerance = 1.0e-5;

	/** Every item the game knows, in the order lists show them. The names are those of Data/items.json. */
	ABOVEAMBIENT_API const TArray<FName>& AllItems();
	/** True for things counted in pieces, false for loose material weighed in kg. */
	ABOVEAMBIENT_API bool IsPieces(FName Item);
	/**
	 * How much of a quantity can be handed out: whole pieces, loose material as it is. A machine keeps the part of a
	 * piece that is over until the next batch makes it whole, and leaves it to the store when it is taken down.
	 */
	ABOVEAMBIENT_API double WholeQuantity(FName Item, double Quantity);
	/** "iron plate", "crushed ore". bMany: "iron plates" (loose material has no plural). */
	ABOVEAMBIENT_API FText ItemName(FName Item, bool bMany = false);
	/** "40 kg clay", "1 rod", "27 bricks". Kilograms are whole numbers from 10 up, with one digit below; pieces are whole. */
	ABOVEAMBIENT_API FText AmountText(FName Item, double Quantity);
	/** "48 of 1,000 kg timber", "2 of 24 rods": what is asked, and what there is. */
	ABOVEAMBIENT_API FText AmountOfText(FName Item, double Quantity, double There);
}
