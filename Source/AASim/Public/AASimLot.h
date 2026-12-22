#pragma once

#include "CoreMinimal.h"
#include "AASimLimits.h"

class FArchive;

/** One entry of a composition: how much of the whole is this component, as a fraction 0..1. */
struct FAACompositionPart
{
	int32 Component = 0;
	double Fraction = 0.0;
};

/**
 * What a material is made of: a short list of (component, fraction), sorted by component, whose
 * fractions sum to 1. An empty composition means "not specified".
 *
 * Nothing is ever exactly 100 % pure: the largest fraction of any composition made through this
 * interface is at most MaxPurity. Making a composition from a single component adds a trace of
 * component 0 ("trace", unidentified impurities) to hold that.
 */
struct AASIM_API FAAComposition
{
	/** Twelve nines. No fraction is ever above this. */
	static constexpr double MaxPurity = 1.0 - 1.0e-12;
	/** Component 0 is reserved for unidentified trace impurities. */
	static constexpr int32 TraceComponent = 0;

	TArray<FAACompositionPart, TInlineAllocator<4>> Parts;

	bool IsEmpty() const { return Parts.Num() == 0; }
	int32 Num() const { return Parts.Num(); }

	/** Fraction of a component; 0 if it is not present. */
	double GetFraction(int32 Component) const;
	/** Sum of all fractions: 1 within rounding, or 0 for an empty composition. */
	double Sum() const;
	/** The component with the largest fraction (lowest id on a tie), or -1 if empty. */
	int32 GetMainComponent() const;

	/**
	 * "Nines" of purity of a component: 0.9 gives 1, 0.99 gives 2, 0.999 gives 3, and so on,
	 * up to 12. Less than 0.9, or absent, gives 0.
	 */
	int32 GetNines(int32 Component) const { return NinesOf(GetFraction(Component)); }
	static int32 NinesOf(double Fraction);

	/**
	 * Builds a composition from amounts (any positive unit: they are normalised to fractions).
	 * Repeated components are added up, amounts that are not positive are dropped, and the
	 * MaxPurity rule is applied. Returns an empty composition if nothing positive was given.
	 */
	static FAAComposition Make(TConstArrayView<FAACompositionPart> Amounts);
	/** A composition that is as pure in one component as the rules allow. */
	static FAAComposition MakePure(int32 Component);

	/**
	 * The composition of QuantityA of A mixed with QuantityB of B: the weighted average.
	 * An empty composition is neutral: mixing it with a specified one gives the specified one.
	 * So is a side that is refused: one whose quantity is not a finite number above 0, or whose
	 * composition is not valid. If neither side counts, the result is A if A is valid and
	 * specified, else B if B is valid, else empty. The result is always valid.
	 */
	static FAAComposition Mix(const FAAComposition& A, double QuantityA, const FAAComposition& B, double QuantityB);

	/**
	 * True for an empty composition, and for one that Make could have built: at most
	 * AALimits::MaxCompositionParts parts, sorted by component with none repeated, none below 0 and
	 * none at or above AALimits::MaxComponents (the most a component table holds),
	 * every fraction a number above 0 and at most 1, the fractions summing to 1. Parts is public, so
	 * a composition that comes from outside is checked with this before the sim takes it in.
	 */
	bool IsValid() const { return IsValid(AALimits::MaxComponents); }
	/** The same, for a component table of NumComponents entries: no part may name a component outside 0 .. NumComponents - 1. */
	bool IsValid(int32 NumComponents) const;

	bool Equals(const FAAComposition& Other) const;

	void Serialize(FArchive& Ar);
	void AppendHash(uint64& Hash) const;
};

/**
 * A quantity of material and what it is made of.
 *
 * Item says what kind of thing it is (an index into the item table, spec 003a), and with it the
 * unit of Quantity: kg for a bulk item, pieces for a part. A lot with Item -1 has no item: its
 * Quantity is in whatever one unit its owner uses (m3 in a fluid network, kg in spec 002 code).
 * Composition fractions are by mass.
 *
 * Energy is the lot's heat in joules above 0 K (spec 003a, stage F): a lot carries its temperature
 * as energy, like a cell. Only a lot with an item has a temperature (the item table knows its
 * specific heat: FAAItemTable::TemperatureOf); for a lot with no item Energy stays 0 and means
 * nothing. Energies add when lots are poured together and divide in proportion on a split.
 */
struct FAALot
{
	double Quantity = 0.0;
	FAAComposition Composition;
	int32 Item = -1;
	double Energy = 0.0;

	/** Amount of one component in the lot: quantity x fraction. */
	double GetAmount(int32 Component) const { return Quantity * Composition.GetFraction(Component); }
};

/** A named range of purity, for grouping lots ("ore grade"). */
struct FAAGradeBand
{
	FString Name;
	double MinFraction = 0.0;  // a lot is in the band if its fraction of the component is at least this
};

/** One entry of Data/components.json. */
struct FAAComponent
{
	FString Name;
	FString Kind;      // "mineral", "element", "trace"
	FString Formula;
};

/** The components a composition can refer to, and the grade bands. Loaded from Data/components.json. */
class AASIM_API FAAComponentTable
{
public:
	bool LoadFromJsonString(const FString& Json, FString& OutError);
	bool LoadFromFile(const FString& Path, FString& OutError);
	/** Loads <project>/Data/components.json. */
	bool LoadDefault(FString& OutError);

	int32 Find(const TCHAR* Name) const;
	int32 Num() const { return Components.Num(); }
	const FAAComponent& operator[](int32 Index) const { return Components[Index]; }

	/** Grade bands, best first. */
	const TArray<FAAGradeBand>& GetGradeBands() const { return GradeBands; }
	/** Index of the best band a fraction reaches, or -1 if it is below every band. */
	int32 FindGradeBand(double Fraction) const;

private:
	TArray<FAAComponent> Components;
	TArray<FAAGradeBand> GradeBands;
};

namespace AALots
{
	/**
	 * A lot the sim accepts: the quantity is a number from 0 to AALimits::MaxLotQuantity, the
	 * composition is valid, and a lot with a quantity above 0 has a composition (it is specified).
	 * A lot with quantity 0 is nothing, whatever its composition says.
	 */
	AASIM_API bool IsValid(const FAALot& Lot);
	/** The same, for a component table of NumComponents entries (see FAAComposition::IsValid). */
	AASIM_API bool IsValid(const FAALot& Lot, int32 NumComponents);

	/**
	 * Whether TryMerge(A, B) would pour the two together: both valid, the total within the limit, and
	 * both the same item (two lots of different items are never poured together; a lot of quantity
	 * 0 is nothing and has no say).
	 */
	AASIM_API bool CanMerge(const FAALot& A, const FAALot& B);

	/**
	 * OLD CALL, kept so that code written against spec 002 still builds: use TryMerge.
	 * Two lots poured together: quantities add, the composition is the weighted average.
	 * A lot with quantity 0 is nothing: merging it changes nothing, the result is the other lot.
	 * A lot that is not valid is refused, and so is B if the total would be above
	 * AALimits::MaxLotQuantity: the result is then the other lot alone (A, in the second case),
	 * or nothing if neither is valid. Nothing valid is ever lost by a refusal; CanMerge tells
	 * beforehand.
	 */
	AASIM_API FAALot Merge(const FAALot& A, const FAALot& B);

	/**
	 * Two lots poured together, saying whether it happened (spec 003a). Use this, not Merge: Merge
	 * cannot tell a caller that it refused, so a caller can drop the refused lot without noticing.
	 *
	 * Merged (true): Out holds both; quantities add, the composition is the weighted average. A lot
	 * with quantity 0 is nothing, so merging one with a valid lot succeeds and gives the other lot.
	 * Refused (false): one of the lots is not valid, they are different items, or the total would be above
	 * AALimits::MaxLotQuantity. Out is then left exactly as it was, and the caller still owns A and B.
	 * Out may be the same object as A or B.
	 */
	AASIM_API bool TryMerge(const FAALot& A, const FAALot& B, FAALot& Out);

	/**
	 * Takes Quantity out of a lot, or all of it if it holds less. The part taken and the part left
	 * are the same item and have the same composition as the lot had. Refused (nothing is taken, the lot is left as it
	 * was) if the lot is not valid or Quantity is negative, NaN or infinite.
	 */
	AASIM_API FAALot Split(FAALot& Lot, double Quantity);

	/** Saves or loads one lot (quantity, item, energy, composition). The caller checks a loaded lot with IsValid. */
	AASIM_API void Serialize(FArchive& Ar, FAALot& Lot);
	/** Adds a lot to a hash. A lot with no item hashes as it did before lots had items. */
	AASIM_API void AppendHash(const FAALot& Lot, uint64& Hash);

	/**
	 * One separator step. Recovery gives, per component, the share (0..1) of that component that
	 * goes to the product; the rest goes to the tailings. Components not listed use DefaultRecovery.
	 * Mass is conserved per component: product + tailings = input, for every component.
	 * No output is ever purer than FAAComposition::MaxPurity: if the rates would make one so, the
	 * smallest possible amount of the other components is kept with it.
	 *
	 * Returns false, with both outputs nothing, if it is refused: the input is not a valid lot, or
	 * DefaultRecovery or a listed rate is not a number from 0 to 1. An input of quantity 0 is
	 * nothing and gives nothing twice (true). The two outputs have no item (-1): the caller says what they are.
	 */
	AASIM_API bool Separate(const FAALot& Input, TConstArrayView<FAACompositionPart> Recovery, double DefaultRecovery,
		FAALot& OutProduct, FAALot& OutTailings);
}
