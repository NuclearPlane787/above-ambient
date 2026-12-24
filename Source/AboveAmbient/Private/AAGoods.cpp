#include "AAGoods.h"

#define LOCTEXT_NAMESPACE "AboveAmbient"

namespace
{
	struct FItemWords
	{
		FName Id;
		bool bPieces = false;
		FText One;
		FText Many;
	};

	const TArray<FItemWords>& Words()
	{
		static const TArray<FItemWords> Table = {
			{ TEXT("timber"), false, NSLOCTEXT("AboveAmbient", "Item_timber", "timber"), FText() },
			{ TEXT("charcoal"), false, NSLOCTEXT("AboveAmbient", "Item_charcoal", "charcoal"), FText() },
			{ TEXT("coal"), false, NSLOCTEXT("AboveAmbient", "Item_coal", "coal"), FText() },
			{ TEXT("hematite_ore"), false, NSLOCTEXT("AboveAmbient", "Item_hematite_ore", "ore"), FText() },
			{ TEXT("crushed_hematite"), false, NSLOCTEXT("AboveAmbient", "Item_crushed_hematite", "crushed ore"), FText() },
			{ TEXT("clay"), false, NSLOCTEXT("AboveAmbient", "Item_clay", "clay"), FText() },
			{ TEXT("limestone"), false, NSLOCTEXT("AboveAmbient", "Item_limestone", "limestone"), FText() },
			{ TEXT("quicklime"), false, NSLOCTEXT("AboveAmbient", "Item_quicklime", "quicklime"), FText() },
			{ TEXT("native_copper"), false, NSLOCTEXT("AboveAmbient", "Item_native_copper", "copper"), FText() },
			{ TEXT("slag"), false, NSLOCTEXT("AboveAmbient", "Item_slag", "slag"), FText() },
			{ TEXT("brick"), true, NSLOCTEXT("AboveAmbient", "Item_brick", "brick"), NSLOCTEXT("AboveAmbient", "Items_brick", "bricks") },
			{ TEXT("iron_bloom"), true, NSLOCTEXT("AboveAmbient", "Item_iron_bloom", "bloom"), NSLOCTEXT("AboveAmbient", "Items_iron_bloom", "blooms") },
			{ TEXT("wrought_iron_bar"), true, NSLOCTEXT("AboveAmbient", "Item_wrought_iron_bar", "iron bar"), NSLOCTEXT("AboveAmbient", "Items_wrought_iron_bar", "iron bars") },
			{ TEXT("iron_plate"), true, NSLOCTEXT("AboveAmbient", "Item_iron_plate", "plate"), NSLOCTEXT("AboveAmbient", "Items_iron_plate", "plates") },
			{ TEXT("iron_rod"), true, NSLOCTEXT("AboveAmbient", "Item_iron_rod", "rod"), NSLOCTEXT("AboveAmbient", "Items_iron_rod", "rods") },
			{ TEXT("soft_copper"), true, NSLOCTEXT("AboveAmbient", "Item_soft_copper", "soft copper bar"), NSLOCTEXT("AboveAmbient", "Items_soft_copper", "soft copper bars") },
			{ TEXT("copper_wire"), true, NSLOCTEXT("AboveAmbient", "Item_copper_wire", "copper wire"), NSLOCTEXT("AboveAmbient", "Items_copper_wire", "copper wires") },
			{ TEXT("frame"), true, NSLOCTEXT("AboveAmbient", "Item_frame", "frame"), NSLOCTEXT("AboveAmbient", "Items_frame", "frames") },
			{ TEXT("coil"), true, NSLOCTEXT("AboveAmbient", "Item_coil", "coil"), NSLOCTEXT("AboveAmbient", "Items_coil", "coils") },
		};
		return Table;
	}

	const FItemWords* FindWords(FName Item)
	{
		return Words().FindByPredicate([Item](const FItemWords& Entry) { return Entry.Id == Item; });
	}

	bool IsOne(double Quantity)
	{
		return FMath::Abs(Quantity - 1.0) <= AAGoods::Tolerance;
	}

	/** The number alone: "1,000", "6.4". A little loose material is not nothing: 30 g are "0.1" kg, and not "0". */
	FText GoodsNumber(FName Item, double Quantity)
	{
		const bool bPieces = AAGoods::IsPieces(Item);
		FNumberFormattingOptions Format;
		Format.UseGrouping = true;
		Format.MaximumFractionalDigits = !bPieces && FMath::Abs(Quantity) < 10.0 ? 1 : 0;
		return FText::AsNumber(!bPieces && Quantity > AAGoods::Tolerance ? FMath::Max(Quantity, 0.1) : AAGoods::WholeQuantity(Item, Quantity), &Format);
	}
}

FAAGoods::FAAGoods(std::initializer_list<FAAGoodsLine> InLines)
{
	for (const FAAGoodsLine& Line : InLines)
	{
		Add(Line.Item, Line.Quantity);
	}
}

void FAAGoods::Add(FName Item, double Quantity)
{
	if (Item.IsNone() || !FMath::IsFinite(Quantity))
	{
		return;
	}
	const int32 Index = Lines.IndexOfByPredicate([Item](const FAAGoodsLine& Line) { return Line.Item == Item; });
	if (Index == INDEX_NONE)
	{
		if (FMath::Abs(Quantity) > AAGoods::Tolerance)
		{
			Lines.Add(FAAGoodsLine{ Item, Quantity });
		}
		return;
	}
	Lines[Index].Quantity += Quantity;
	if (FMath::Abs(Lines[Index].Quantity) <= AAGoods::Tolerance)
	{
		Lines.RemoveAt(Index);
	}
}

void FAAGoods::Add(const FAAGoods& Other, double Times)
{
	// By value: adding a list to itself must not walk the lines it is changing.
	const TArray<FAAGoodsLine> Source = Other.Lines;
	for (const FAAGoodsLine& Line : Source)
	{
		Add(Line.Item, Line.Quantity * Times);
	}
}

double FAAGoods::Count(FName Item) const
{
	const FAAGoodsLine* Line = Lines.FindByPredicate([Item](const FAAGoodsLine& Candidate) { return Candidate.Item == Item; });
	return Line ? Line->Quantity : 0.0;
}

FAAGoods FAAGoods::Lacks(const FAAGoods& Wanted) const
{
	FAAGoods Result;
	for (const FAAGoodsLine& Line : Wanted.Lines)
	{
		Result.Add(Line.Item, FMath::Max(0.0, Line.Quantity - AAGoods::WholeQuantity(Line.Item, Count(Line.Item))));
	}
	return Result;
}

FAAGoods FAAGoods::Whole() const
{
	FAAGoods Result;
	for (const FAAGoodsLine& Line : Lines)
	{
		Result.Add(Line.Item, AAGoods::WholeQuantity(Line.Item, Line.Quantity));
	}
	return Result;
}

FText FAAGoods::ToText() const
{
	TArray<FText> Parts;
	for (const FAAGoodsLine& Line : Whole().Lines)
	{
		Parts.Add(AAGoods::AmountText(Line.Item, Line.Quantity));
	}
	return Parts.Num() > 0 ? FText::Join(NSLOCTEXT("AboveAmbient", "ListComma", ", "), Parts) : FText::GetEmpty();
}

const TArray<FName>& AAGoods::AllItems()
{
	static const TArray<FName> Names = []
	{
		TArray<FName> Result;
		for (const FItemWords& Entry : Words())
		{
			Result.Add(Entry.Id);
		}
		return Result;
	}();
	return Names;
}

bool AAGoods::IsPieces(FName Item)
{
	const FItemWords* Entry = FindWords(Item);
	return Entry && Entry->bPieces;
}

double AAGoods::WholeQuantity(FName Item, double Quantity)
{
	return IsPieces(Item) ? FMath::FloorToDouble(Quantity + Tolerance) : Quantity;
}

FText AAGoods::ItemName(FName Item, bool bMany)
{
	const FItemWords* Entry = FindWords(Item);
	if (Entry == nullptr)
	{
		return FText::FromName(Item);
	}
	return bMany && Entry->bPieces ? Entry->Many : Entry->One;
}

FText AAGoods::AmountText(FName Item, double Quantity)
{
	return IsPieces(Item)
		? FText::Format(NSLOCTEXT("AboveAmbient", "AmountPieces", "{0} {1}"), GoodsNumber(Item, Quantity), ItemName(Item, !IsOne(WholeQuantity(Item, Quantity))))
		: FText::Format(NSLOCTEXT("AboveAmbient", "AmountKg", "{0} kg {1}"), GoodsNumber(Item, Quantity), ItemName(Item));
}

FText AAGoods::AmountOfText(FName Item, double Quantity, double There)
{
	return IsPieces(Item)
		? FText::Format(NSLOCTEXT("AboveAmbient", "AmountOfPieces", "{0} of {1} {2}"), GoodsNumber(Item, Quantity), GoodsNumber(Item, There), ItemName(Item, !IsOne(WholeQuantity(Item, There))))
		: FText::Format(NSLOCTEXT("AboveAmbient", "AmountOfKg", "{0} of {1} kg {2}"), GoodsNumber(Item, Quantity), GoodsNumber(Item, There), ItemName(Item));
}

#undef LOCTEXT_NAMESPACE
