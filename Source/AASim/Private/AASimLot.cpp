#include "AASimLot.h"

#include "AASimJson.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"

namespace
{
	using FPartArray = TArray<FAACompositionPart, TInlineAllocator<4>>;

	/** Sorts by component, adds up repeats, drops amounts that are not positive and finite and components outside 0 .. AALimits::MaxComponents - 1. */
	void Canonicalise(FPartArray& Parts)
	{
		Parts.RemoveAll([](const FAACompositionPart& Part) { return !(Part.Fraction > 0.0) || !FMath::IsFinite(Part.Fraction) || Part.Component < 0 || Part.Component >= AALimits::MaxComponents; });
		Parts.Sort([](const FAACompositionPart& A, const FAACompositionPart& B) { return A.Component < B.Component; });
		int32 Write = 0;
		for (int32 Read = 0; Read < Parts.Num(); ++Read)
		{
			if (Write > 0 && Parts[Write - 1].Component == Parts[Read].Component)
			{
				Parts[Write - 1].Fraction += Parts[Read].Fraction;
			}
			else
			{
				Parts[Write++] = Parts[Read];
			}
		}
		Parts.SetNum(Write, EAllowShrinking::No);
	}

	/** Divides by the sum so the fractions add up to 1. Returns false (and empties) if there is nothing. */
	bool Normalise(FPartArray& Parts)
	{
		double Sum = 0.0;
		for (const FAACompositionPart& Part : Parts)
		{
			Sum += Part.Fraction;
		}
		if (Sum > 0.0 && !FMath::IsFinite(Sum))
		{
			// Finite amounts whose sum is not: bring them down to at most 1 each and add again.
			double Largest = 0.0;
			for (const FAACompositionPart& Part : Parts)
			{
				Largest = FMath::Max(Largest, Part.Fraction);
			}
			if (!FMath::IsFinite(Largest))
			{
				Parts.Reset();
				return false;
			}
			Sum = 0.0;
			for (FAACompositionPart& Part : Parts)
			{
				Part.Fraction /= Largest;
				Sum += Part.Fraction;
			}
		}
		if (!(Sum > 0.0) || !FMath::IsFinite(Sum))
		{
			Parts.Reset();
			return false;
		}
		for (FAACompositionPart& Part : Parts)
		{
			Part.Fraction /= Sum;
		}
		// A part too small to show beside the others (its fraction rounds to 0) is not there.
		Parts.RemoveAll([](const FAACompositionPart& Part) { return !(Part.Fraction > 0.0); });
		return true;
	}

	/** Index of the largest part (lowest component on a tie), or -1. */
	int32 LargestPart(const FPartArray& Parts)
	{
		int32 Best = -1;
		for (int32 Index = 0; Index < Parts.Num(); ++Index)
		{
			if (Best < 0 || Parts[Index].Fraction > Parts[Best].Fraction)
			{
				Best = Index;
			}
		}
		return Best;
	}

	/** Amounts of every component of an input lot, split in two piles that add up to the input exactly. */
	struct FSplitAmounts
	{
		TArray<int32, TInlineAllocator<8>> Component;
		TArray<double, TInlineAllocator<8>> Input;
		TArray<double, TInlineAllocator<8>> Product;

		double Tailings(int32 Index) const { return Input[Index] - Product[Index]; }
	};

	/**
	 * Makes sure the pile selected by bProduct is no purer than MaxPurity, by moving the smallest
	 * possible amount of its other components over from the other pile.
	 */
	void EnforcePurityLimit(FSplitAmounts& Amounts, bool bProduct)
	{
		const int32 Count = Amounts.Component.Num();
		const auto Mine = [&Amounts, bProduct](int32 Index) { return bProduct ? Amounts.Product[Index] : Amounts.Tailings(Index); };
		const auto Theirs = [&Amounts, bProduct](int32 Index) { return bProduct ? Amounts.Tailings(Index) : Amounts.Product[Index]; };

		// The largest component of each pile.
		int32 Main = -1;
		int32 TheirMain = -1;
		double MainAmount = 0.0;
		double TheirMainAmount = 0.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Mine(Index) > MainAmount)
			{
				MainAmount = Mine(Index);
				Main = Index;
			}
			if (Theirs(Index) > TheirMainAmount)
			{
				TheirMainAmount = Theirs(Index);
				TheirMain = Index;
			}
		}
		if (Main < 0)
		{
			return;
		}
		// Everything else in each pile, summed directly (total minus main would lose the small numbers).
		double Others = 0.0;
		double TheirOthers = 0.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Others += Index != Main ? FMath::Max(Mine(Index), 0.0) : 0.0;
			TheirOthers += Index != TheirMain ? FMath::Max(Theirs(Index), 0.0) : 0.0;
		}

		// Main / (Main + Others) <= 1 - Epsilon  <=>  Others >= Main * Epsilon / (1 - Epsilon).
		const double Epsilon = 1.0 - FAAComposition::MaxPurity;
		const double Least = MainAmount * Epsilon / (1.0 - Epsilon);
		if (Others >= Least)
		{
			return;
		}

		// The other pile gives a share of everything it has except this pile's main component, in
		// proportion, so its own mix stays as it is (and if it gives everything, it is simply
		// empty). One limit: when both piles have the same main component, the other pile keeps
		// its own least. Without that, two piles cut from one lot that is already at the limit
		// would each take the trace back from the other, and the one served last would leave the
		// other exactly pure.
		double Available = 0.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Available += Index != Main ? FMath::Max(Theirs(Index), 0.0) : 0.0;
		}
		if (!(Available > 0.0))
		{
			return;
		}
		double Limit = 1.0;
		if (TheirMain == Main)
		{
			const double TheirLeast = TheirMainAmount * Epsilon / (1.0 - Epsilon);
			Limit = TheirOthers > TheirLeast ? (TheirOthers - TheirLeast) / TheirOthers : 0.0;
		}
		// Aim for twice the least, so rounding cannot leave the pile a hair too pure; take less if
		// the other pile cannot spare that much.
		const double Share = FMath::Min((2.0 * Least - Others) / Available, Limit);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Index == Main)
			{
				continue;
			}
			const double Moved = Share * FMath::Max(Theirs(Index), 0.0);
			Amounts.Product[Index] += bProduct ? Moved : -Moved;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// FAAComposition
// ---------------------------------------------------------------------------------------------

double FAAComposition::GetFraction(int32 Component) const
{
	for (const FAACompositionPart& Part : Parts)
	{
		if (Part.Component == Component)
		{
			return Part.Fraction;
		}
	}
	return 0.0;
}

double FAAComposition::Sum() const
{
	double Total = 0.0;
	for (const FAACompositionPart& Part : Parts)
	{
		Total += Part.Fraction;
	}
	return Total;
}

int32 FAAComposition::GetMainComponent() const
{
	const int32 Index = LargestPart(Parts);
	return Index >= 0 ? Parts[Index].Component : -1;
}

int32 FAAComposition::NinesOf(double Fraction)
{
	// 1 - 10^-n for n = 1..12. Compared with a few float steps of slack, so that 0.999 written
	// in a data file counts as three nines even though no double is exactly 0.999.
	static const double Impurity[12] = { 1e-1, 1e-2, 1e-3, 1e-4, 1e-5, 1e-6, 1e-7, 1e-8, 1e-9, 1e-10, 1e-11, 1e-12 };
	for (int32 Nines = 12; Nines >= 1; --Nines)
	{
		if (Fraction >= (1.0 - Impurity[Nines - 1]) - 1.0e-15)
		{
			return Nines;
		}
	}
	return 0;
}

FAAComposition FAAComposition::Make(TConstArrayView<FAACompositionPart> Amounts)
{
	FAAComposition Result;
	Result.Parts.Append(Amounts.GetData(), Amounts.Num());
	Canonicalise(Result.Parts);
	if (!Normalise(Result.Parts))
	{
		return Result;
	}
	const int32 Main = LargestPart(Result.Parts);
	if (Result.Parts[Main].Fraction > MaxPurity)
	{
		// Too pure to be true: the excess is counted as unidentified trace impurities.
		if (Result.Parts[Main].Component == TraceComponent)
		{
			// Nothing but unidentified impurities is the same as "not specified".
			Result.Parts.Reset();
			return Result;
		}
		const double Excess = Result.Parts[Main].Fraction - MaxPurity;
		Result.Parts[Main].Fraction = MaxPurity;
		Result.Parts.Add(FAACompositionPart{ TraceComponent, Excess });
		Canonicalise(Result.Parts);
	}
	return Result;
}

FAAComposition FAAComposition::MakePure(int32 Component)
{
	const FAACompositionPart Part{ Component, 1.0 };
	return Make(MakeArrayView(&Part, 1));
}

FAAComposition FAAComposition::Mix(const FAAComposition& A, double QuantityA, const FAAComposition& B, double QuantityB)
{
	const bool bValidA = A.IsValid();
	const bool bValidB = B.IsValid();
	const bool bUseA = bValidA && QuantityA > 0.0 && FMath::IsFinite(QuantityA) && !A.IsEmpty();
	const bool bUseB = bValidB && QuantityB > 0.0 && FMath::IsFinite(QuantityB) && !B.IsEmpty();
	if (!bUseA && !bUseB)
	{
		// Nothing with a known composition is being mixed. Keep whichever is specified (and valid).
		if (bValidA && !A.IsEmpty())
		{
			return A;
		}
		return bValidB ? B : FAAComposition();
	}
	if (!bUseB)
	{
		return A;
	}
	if (!bUseA)
	{
		return B;
	}

	// Quantities far from 1 are brought near it first, so that quantity x fraction can neither
	// overflow nor vanish. Ordinary quantities are left alone (and give the same bits as ever).
	const double Larger = FMath::Max(QuantityA, QuantityB);
	if (Larger < 1.0e-100 || Larger > 1.0e100)
	{
		QuantityA /= Larger;
		QuantityB /= Larger;
	}

	// Both lists are sorted by component: merge them.
	FAAComposition Result;
	int32 Ia = 0;
	int32 Ib = 0;
	while (Ia < A.Parts.Num() || Ib < B.Parts.Num())
	{
		const bool bTakeA = Ib >= B.Parts.Num() || (Ia < A.Parts.Num() && A.Parts[Ia].Component <= B.Parts[Ib].Component);
		const bool bTakeB = Ia >= A.Parts.Num() || (Ib < B.Parts.Num() && B.Parts[Ib].Component <= A.Parts[Ia].Component);
		FAACompositionPart Part;
		Part.Component = bTakeA ? A.Parts[Ia].Component : B.Parts[Ib].Component;
		Part.Fraction = 0.0;
		if (bTakeA)
		{
			Part.Fraction += QuantityA * A.Parts[Ia++].Fraction;
		}
		if (bTakeB)
		{
			Part.Fraction += QuantityB * B.Parts[Ib++].Fraction;
		}
		Result.Parts.Add(Part);
	}
	Normalise(Result.Parts);
	return Result;
}

bool FAAComposition::IsValid(int32 NumComponents) const
{
	if (Parts.Num() > AALimits::MaxCompositionParts || NumComponents > AALimits::MaxComponents)
	{
		return false;
	}
	double Total = 0.0;
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		const FAACompositionPart& Part = Parts[Index];
		// Written so that a NaN fraction fails.
		if (Part.Component < 0 || Part.Component >= NumComponents || (Index > 0 && Part.Component <= Parts[Index - 1].Component) || !(Part.Fraction > 0.0) || !(Part.Fraction <= 1.0))
		{
			return false;
		}
		Total += Part.Fraction;
	}
	return Parts.Num() == 0 || FMath::Abs(Total - 1.0) <= AALimits::FractionSumTolerance;
}

bool FAAComposition::Equals(const FAAComposition& Other) const
{
	if (Parts.Num() != Other.Parts.Num())
	{
		return false;
	}
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		if (Parts[Index].Component != Other.Parts[Index].Component || Parts[Index].Fraction != Other.Parts[Index].Fraction)
		{
			return false;
		}
	}
	return true;
}

void FAAComposition::Serialize(FArchive& Ar)
{
	int32 Count = Parts.Num();
	Ar << Count;
	if (Ar.IsLoading())
	{
		Parts.Reset();
		if (Ar.IsError() || Count < 0 || Count > AALimits::MaxCompositionParts)
		{
			Ar.SetError();
			return;
		}
		Parts.SetNum(Count);
	}
	for (FAACompositionPart& Part : Parts)
	{
		Ar << Part.Component << Part.Fraction;
	}
}

void FAAComposition::AppendHash(uint64& Hash) const
{
	const auto Bytes = [&Hash](const void* Data, int32 Num)
	{
		const uint8* Ptr = static_cast<const uint8*>(Data);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Hash ^= Ptr[Index];
			Hash *= 1099511628211ull;
		}
	};
	const int32 Count = Parts.Num();
	Bytes(&Count, sizeof(Count));
	for (const FAACompositionPart& Part : Parts)
	{
		Bytes(&Part.Component, sizeof(Part.Component));
		Bytes(&Part.Fraction, sizeof(Part.Fraction));
	}
}

// ---------------------------------------------------------------------------------------------
// Lots
// ---------------------------------------------------------------------------------------------

bool AALots::IsValid(const FAALot& Lot)
{
	return AALimits::InRange(Lot.Quantity, 0.0, AALimits::MaxLotQuantity) && Lot.Composition.IsValid() &&
		(Lot.Quantity == 0.0 || !Lot.Composition.IsEmpty()) && Lot.Item >= -1 && Lot.Energy >= 0.0 && FMath::IsFinite(Lot.Energy);
}

bool AALots::IsValid(const FAALot& Lot, int32 NumComponents)
{
	return AALimits::InRange(Lot.Quantity, 0.0, AALimits::MaxLotQuantity) && Lot.Composition.IsValid(NumComponents) &&
		(Lot.Quantity == 0.0 || !Lot.Composition.IsEmpty()) && Lot.Item >= -1 && Lot.Energy >= 0.0 && FMath::IsFinite(Lot.Energy);
}

bool AALots::TryMerge(const FAALot& A, const FAALot& B, FAALot& Out)
{
	if (!CanMerge(A, B))
	{
		return false;  // refused: Out is untouched, the caller still has both lots
	}
	// A lot with quantity 0 is nothing: the result is the other lot, unchanged.
	if (B.Quantity == 0.0)
	{
		FAALot Result = A;
		Out = MoveTemp(Result);
		return true;
	}
	if (A.Quantity == 0.0)
	{
		FAALot Result = B;
		Out = MoveTemp(Result);
		return true;
	}
	FAALot Result;
	Result.Quantity = A.Quantity + B.Quantity;
	Result.Item = A.Item;
	Result.Energy = A.Energy + B.Energy;
	Result.Composition = FAAComposition::Mix(A.Composition, A.Quantity, B.Composition, B.Quantity);
	Out = MoveTemp(Result);
	return true;
}

bool AALots::CanMerge(const FAALot& A, const FAALot& B)
{
	return IsValid(A) && IsValid(B) && A.Quantity + B.Quantity <= AALimits::MaxLotQuantity &&
		(A.Item == B.Item || A.Quantity == 0.0 || B.Quantity == 0.0);
}

FAALot AALots::Merge(const FAALot& A, const FAALot& B)
{
	const bool bValidA = IsValid(A);
	const bool bValidB = IsValid(B);
	if (!bValidA || !bValidB)
	{
		// A lot that is not valid is refused: the other one is the result, unchanged.
		return bValidA ? A : (bValidB ? B : FAALot());
	}
	// A lot with quantity 0 is nothing: merging it changes nothing.
	if (B.Quantity == 0.0)
	{
		return A;
	}
	if (A.Quantity == 0.0)
	{
		return B;
	}
	if (A.Quantity + B.Quantity > AALimits::MaxLotQuantity || A.Item != B.Item)
	{
		return A;  // too much for one lot, or another item: B is refused
	}
	FAALot Result;
	Result.Quantity = A.Quantity + B.Quantity;
	Result.Item = A.Item;
	Result.Energy = A.Energy + B.Energy;
	Result.Composition = FAAComposition::Mix(A.Composition, A.Quantity, B.Composition, B.Quantity);
	return Result;
}

FAALot AALots::Split(FAALot& Lot, double Quantity)
{
	FAALot Taken;
	if (!IsValid(Lot) || !(Quantity >= 0.0) || !FMath::IsFinite(Quantity))
	{
		return Taken;  // refused: nothing is taken and the lot is left as it was
	}
	Taken.Quantity = FMath::Min(Quantity, Lot.Quantity);
	Taken.Composition = Lot.Composition;
	Taken.Item = Lot.Item;
	// The heat goes with the material, in proportion; all of it if all is taken.
	Taken.Energy = Taken.Quantity >= Lot.Quantity ? Lot.Energy : Lot.Energy * (Taken.Quantity / Lot.Quantity);
	Lot.Energy = FMath::Max(Lot.Energy - Taken.Energy, 0.0);
	Lot.Quantity -= Taken.Quantity;
	return Taken;
}

void AALots::Serialize(FArchive& Ar, FAALot& Lot)
{
	Ar << Lot.Quantity << Lot.Item << Lot.Energy;
	Lot.Composition.Serialize(Ar);
}

void AALots::AppendHash(const FAALot& Lot, uint64& Hash)
{
	const auto Bytes = [&Hash](const void* Data, int32 Num)
	{
		const uint8* P = static_cast<const uint8*>(Data);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Hash ^= P[Index];
			Hash *= 1099511628211ull;
		}
	};
	Bytes(&Lot.Quantity, sizeof(double));
	Lot.Composition.AppendHash(Hash);
	if (Lot.Item >= 0)
	{
		Bytes(&Lot.Item, sizeof(int32));
		Bytes(&Lot.Energy, sizeof(double));
	}
}

bool AALots::Separate(const FAALot& Input, TConstArrayView<FAACompositionPart> Recovery, double DefaultRecovery,
	FAALot& OutProduct, FAALot& OutTailings)
{
	OutProduct = FAALot();
	OutTailings = FAALot();
	if (!IsValid(Input) || !AALimits::InRange(DefaultRecovery, 0.0, 1.0))
	{
		return false;
	}
	for (const FAACompositionPart& Entry : Recovery)
	{
		if (!AALimits::InRange(Entry.Fraction, 0.0, 1.0))
		{
			return false;
		}
	}
	if (Input.Quantity == 0.0)
	{
		return true;  // nothing in, nothing out
	}

	FSplitAmounts Amounts;
	for (const FAACompositionPart& Part : Input.Composition.Parts)
	{
		double Rate = DefaultRecovery;
		for (const FAACompositionPart& Entry : Recovery)
		{
			if (Entry.Component == Part.Component)
			{
				Rate = Entry.Fraction;
				break;
			}
		}
		const double Amount = Input.Quantity * Part.Fraction;
		Amounts.Component.Add(Part.Component);
		Amounts.Input.Add(Amount);
		Amounts.Product.Add(Rate * Amount);
	}

	// Twice: fixing one pile takes a little from the other, which is then checked again.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		EnforcePurityLimit(Amounts, true);
		EnforcePurityLimit(Amounts, false);
	}

	FPartArray ProductParts;
	FPartArray TailingsParts;
	double ProductTotal = 0.0;
	double TailingsTotal = 0.0;
	for (int32 Index = 0; Index < Amounts.Component.Num(); ++Index)
	{
		const double Product = Amounts.Product[Index];
		const double Tailings = Amounts.Tailings(Index);
		ProductTotal += Product;
		TailingsTotal += Tailings;
		ProductParts.Add(FAACompositionPart{ Amounts.Component[Index], Product });
		TailingsParts.Add(FAACompositionPart{ Amounts.Component[Index], Tailings });
	}
	// The amounts are already in component order with no repeats; only zeros need dropping.
	Canonicalise(ProductParts);
	Canonicalise(TailingsParts);
	OutProduct.Quantity = ProductTotal;
	OutTailings.Quantity = TailingsTotal;
	if (Normalise(ProductParts))
	{
		OutProduct.Composition.Parts = MoveTemp(ProductParts);
	}
	if (Normalise(TailingsParts))
	{
		OutTailings.Composition.Parts = MoveTemp(TailingsParts);
	}
	return true;
}

// ---------------------------------------------------------------------------------------------
// Component table
// ---------------------------------------------------------------------------------------------

bool FAAComponentTable::LoadFromJsonString(const FString& Json, FString& OutError)
{
	Components.Reset();
	GradeBands.Reset();

	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	const FAAJsonValue* List = Root.Find(TEXT("components"));
	if (List != nullptr && List->IsArray() && List->Items.Num() > AALimits::MaxComponents)
	{
		OutError = FString::Printf(TEXT("components: the table holds at most %d components (this one has %d)"), AALimits::MaxComponents, List->Items.Num());
		return false;
	}
	if (List == nullptr || !List->IsArray() || List->Items.Num() == 0)
	{
		OutError = TEXT("components: 'components' must be a non-empty array");
		return false;
	}
	for (const FAAJsonValue& Entry : List->Items)
	{
		FAAComponent Component;
		if (!Entry.GetString(TEXT("name"), Component.Name) || !AASim::NameIsUsable(Component.Name) || Find(*Component.Name) >= 0)
		{
			OutError = FString::Printf(TEXT("components: entry %d needs a unique name"), Components.Num());
			Components.Reset();
			return false;
		}
		Entry.GetString(TEXT("kind"), Component.Kind);
		Entry.GetString(TEXT("formula"), Component.Formula);
		Components.Add(MoveTemp(Component));
	}
	if (!Components[FAAComposition::TraceComponent].Name.Equals(TEXT("trace"), ESearchCase::IgnoreCase))
	{
		OutError = TEXT("components: the first component must be 'trace' (unidentified impurities)");
		Components.Reset();
		return false;
	}

	if (const FAAJsonValue* Bands = Root.Find(TEXT("gradeBands")))
	{
		for (const FAAJsonValue& Entry : Bands->Items)
		{
			FAAGradeBand Band;
			if (!Entry.GetString(TEXT("name"), Band.Name) || !Entry.GetNumber(TEXT("minFraction"), Band.MinFraction) ||
				Band.MinFraction < 0.0 || Band.MinFraction > 1.0)
			{
				OutError = TEXT("components: every grade band needs a name and a minFraction between 0 and 1");
				Components.Reset();
				GradeBands.Reset();
				return false;
			}
			GradeBands.Add(MoveTemp(Band));
		}
		GradeBands.StableSort([](const FAAGradeBand& A, const FAAGradeBand& B) { return A.MinFraction > B.MinFraction; });
	}
	return true;
}

bool FAAComponentTable::LoadFromFile(const FString& Path, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	if (!LoadFromJsonString(Text, OutError))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}

bool FAAComponentTable::LoadDefault(FString& OutError)
{
	return LoadFromFile(FPaths::Combine(AASim::GetDataDir(), TEXT("components.json")), OutError);
}

int32 FAAComponentTable::Find(const TCHAR* Name) const
{
	for (int32 Index = 0; Index < Components.Num(); ++Index)
	{
		if (Components[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Index;
		}
	}
	return -1;
}

int32 FAAComponentTable::FindGradeBand(double Fraction) const
{
	for (int32 Index = 0; Index < GradeBands.Num(); ++Index)
	{
		if (Fraction >= GradeBands[Index].MinFraction)
		{
			return Index;
		}
	}
	return -1;
}
