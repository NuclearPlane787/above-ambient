#include "AASimLot.h"
#include "AASimFluid.h"
#include "AASimTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	using namespace AASimTests;

	bool LoadComponents(FAutomationTestBase& Test, FAAComponentTable& Table)
	{
		FString Error;
		if (!Table.LoadDefault(Error))
		{
			Test.AddError(FString::Printf(TEXT("Data/components.json did not load: %s"), *Error));
			return false;
		}
		return true;
	}

	FAALot MakeLot(double Quantity, std::initializer_list<FAACompositionPart> Amounts)
	{
		FAALot Lot;
		Lot.Quantity = Quantity;
		Lot.Composition = FAAComposition::Make(MakeArrayView(Amounts.begin(), static_cast<int32>(Amounts.size())));
		return Lot;
	}

	/** Small repeatable generator, so the random tests give the same sequence on every run. */
	struct FLcg
	{
		uint64 State;
		explicit FLcg(uint64 Seed) : State(Seed) {}
		uint32 Next()
		{
			State = State * 6364136223846793005ull + 1442695040888963407ull;
			return static_cast<uint32>(State >> 33);
		}
		double Unit() { return Next() / 2147483648.0; }  // 0 <= value < 1
	};

	/** Checks the standing rules of a composition; returns the largest fraction. */
	double CheckRules(FAutomationTestBase& Test, const FAAComposition& Composition, const TCHAR* What)
	{
		if (Composition.IsEmpty())
		{
			return 0.0;
		}
		double Largest = 0.0;
		bool bSorted = true;
		bool bPositive = true;
		for (int32 Index = 0; Index < Composition.Parts.Num(); ++Index)
		{
			Largest = FMath::Max(Largest, Composition.Parts[Index].Fraction);
			bPositive &= Composition.Parts[Index].Fraction > 0.0;
			bSorted &= Index == 0 || Composition.Parts[Index - 1].Component < Composition.Parts[Index].Component;
		}
		if (FMath::Abs(Composition.Sum() - 1.0) > 1.0e-12)
		{
			Test.AddError(FString::Printf(TEXT("%s: fractions sum to %.17g, not 1 (tolerance 1e-12)"), What, Composition.Sum()));
		}
		if (!(Largest < 1.0))
		{
			Test.AddError(FString::Printf(TEXT("%s: a component reached exactly 100 %%"), What));
		}
		if (!bSorted || !bPositive)
		{
			Test.AddError(FString::Printf(TEXT("%s: parts must be sorted by component and positive"), What));
		}
		return Largest;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAALotComponentsTest, "AASim.Lot.ComponentsLoad", AASimTests::Flags)
bool FAALotComponentsTest::RunTest(const FString& Parameters)
{
	FAAComponentTable Table;
	if (!LoadComponents(*this, Table))
	{
		return false;
	}
	TestEqual(TEXT("'trace' is component 0"), Table.Find(TEXT("trace")), FAAComposition::TraceComponent);
	TestTrue(TEXT("There is a handful of components"), Table.Num() >= 5);
	TestTrue(TEXT("hematite, quartz and copper exist"), Table.Find(TEXT("hematite")) > 0 && Table.Find(TEXT("quartz")) > 0 && Table.Find(TEXT("copper")) > 0);

	// Grade bands group lots by how much of a component they hold.
	TestTrue(TEXT("There are grade bands"), Table.GetGradeBands().Num() >= 3);
	const int32 Rich = Table.FindGradeBand(0.65);
	const int32 Poor = Table.FindGradeBand(0.10);
	TestTrue(TEXT("65 % and 10 % fall in different bands, the richer one first"), Rich >= 0 && Poor > Rich);
	TestEqual(TEXT("Two lots of similar grade fall in the same band"), Table.FindGradeBand(0.62), Rich);
	TestEqual(TEXT("A band's lower edge belongs to it"), Table.FindGradeBand(Table.GetGradeBands()[Rich].MinFraction), Rich);
	TestEqual(TEXT("The best band is index 0"), Table.FindGradeBand(FAAComposition::MaxPurity), 0);

	FAAComponentTable Bad;
	FString Error;
	TestFalse(TEXT("A table that does not start with 'trace' is refused"), Bad.LoadFromJsonString(TEXT("{ \"components\": [ { \"name\": \"iron\" } ] }"), Error));
	return true;
}

/** "Nines" of purity: 99.9 % gives 3. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAALotNinesTest, "AASim.Lot.Nines", AASimTests::Flags)
bool FAALotNinesTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("50 %"), FAAComposition::NinesOf(0.5), 0);
	TestEqual(TEXT("89.9 %"), FAAComposition::NinesOf(0.899), 0);
	TestEqual(TEXT("90 %"), FAAComposition::NinesOf(0.9), 1);
	TestEqual(TEXT("98.9 %"), FAAComposition::NinesOf(0.989), 1);
	TestEqual(TEXT("99 %"), FAAComposition::NinesOf(0.99), 2);
	TestEqual(TEXT("99.9 %"), FAAComposition::NinesOf(0.999), 3);
	TestEqual(TEXT("99.95 %"), FAAComposition::NinesOf(0.9995), 3);
	TestEqual(TEXT("99.99 %"), FAAComposition::NinesOf(0.9999), 4);
	TestEqual(TEXT("99.9999 %"), FAAComposition::NinesOf(0.999999), 6);
	TestEqual(TEXT("99.9999999 %"), FAAComposition::NinesOf(0.999999999), 9);
	TestEqual(TEXT("The purest allowed is twelve nines"), FAAComposition::NinesOf(FAAComposition::MaxPurity), 12);
	TestEqual(TEXT("Nothing counts more than twelve"), FAAComposition::NinesOf(1.0), 12);

	const FAALot Lot = MakeLot(10.0, { { 6, 999.0 }, { 4, 1.0 } });  // 99.9 % iron, 0.1 % quartz
	TestEqual(TEXT("A 99.9 % lot has three nines of its main component"), Lot.Composition.GetNines(6), 3);
	TestEqual(TEXT("...and none of the other"), Lot.Composition.GetNines(4), 0);
	TestEqual(TEXT("...and none of one it does not hold"), Lot.Composition.GetNines(7), 0);
	TestEqual(TEXT("The main component is found"), Lot.Composition.GetMainComponent(), 6);
	return true;
}

/**
 * Conservation per component through merge, split and separation, and fractions always sum to 1.
 * Tolerances: amounts of every component within 1e-12 of the amount involved; fraction sums
 * within 1e-12 of 1.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAALotConservationTest, "AASim.Lot.ConservedPerComponent", AASimTests::Flags)
bool FAALotConservationTest::RunTest(const FString& Parameters)
{
	// Components: 1 hematite, 4 quartz, 5 calcite, 3 chalcopyrite (ids as in the data file).
	const FAALot Ore = MakeLot(120.0, { { 1, 0.42 }, { 4, 0.50 }, { 5, 0.08 } });
	const FAALot Other = MakeLot(30.0, { { 1, 0.10 }, { 3, 0.25 }, { 4, 0.65 } });
	CheckRules(*this, Ore.Composition, TEXT("ore"));
	CheckRules(*this, Other.Composition, TEXT("other"));
	TestEqual(TEXT("Amounts given as shares come out as fractions"), Ore.Composition.GetFraction(4), 0.50, 1.0e-15);
	TestEqual(TEXT("Amount of a component = quantity x fraction"), Ore.GetAmount(1), 50.4, 1.0e-12);

	// Merge: weighted average.
	const FAALot Merged = MergeMust(*this, Ore, Other);
	CheckRules(*this, Merged.Composition, TEXT("merged"));
	TestEqual(TEXT("Merge adds quantities"), Merged.Quantity, 150.0, 1.0e-12);
	for (const int32 Component : { 1, 3, 4, 5 })
	{
		TestEqual(TEXT("Merge conserves every component"), Merged.GetAmount(Component), Ore.GetAmount(Component) + Other.GetAmount(Component), 1.0e-12 * 150.0);
	}
	TestEqual(TEXT("Merged fraction is the weighted average"), Merged.Composition.GetFraction(1), (120.0 * 0.42 + 30.0 * 0.10) / 150.0, 1.0e-15);
	const FAALot Empty;
	TestTrue(TEXT("Merging with nothing changes nothing"), MergeMust(*this, Ore, Empty).Composition.Equals(Ore.Composition) && MergeMust(*this, Ore, Empty).Quantity == 120.0);

	// Split: both parts keep the composition.
	FAALot Rest = Merged;
	const FAALot Taken = AALots::Split(Rest, 40.0);
	TestEqual(TEXT("Split takes what was asked"), Taken.Quantity, 40.0);
	TestEqual(TEXT("Split leaves the rest"), Rest.Quantity, 110.0, 1.0e-12);
	TestTrue(TEXT("Both parts have the composition of the whole"), Taken.Composition.Equals(Merged.Composition) && Rest.Composition.Equals(Merged.Composition));
	for (const int32 Component : { 1, 3, 4, 5 })
	{
		TestEqual(TEXT("Split conserves every component"), Taken.GetAmount(Component) + Rest.GetAmount(Component), Merged.GetAmount(Component), 1.0e-12 * 150.0);
	}
	FAALot Small = MakeLot(5.0, { { 1, 1.0 }, { 4, 1.0 } });
	TestEqual(TEXT("Split cannot take more than there is"), AALots::Split(Small, 8.0).Quantity, 5.0);
	TestEqual(TEXT("...and then nothing is left"), Small.Quantity, 0.0);

	// Separate: recovery rates say how much of each component goes to the product.
	const FAACompositionPart Recovery[] = { { 1, 0.90 }, { 3, 0.75 }, { 4, 0.05 } };  // calcite (5) uses the default
	FAALot Product;
	FAALot Tailings;
	AALots::Separate(Merged, Recovery, 0.20, Product, Tailings);
	CheckRules(*this, Product.Composition, TEXT("product"));
	CheckRules(*this, Tailings.Composition, TEXT("tailings"));
	TestEqual(TEXT("Separation conserves total mass"), Product.Quantity + Tailings.Quantity, Merged.Quantity, 1.0e-12 * 150.0);
	for (const int32 Component : { 1, 3, 4, 5 })
	{
		TestEqual(TEXT("Separation conserves every component"), Product.GetAmount(Component) + Tailings.GetAmount(Component), Merged.GetAmount(Component), 1.0e-12 * 150.0);
	}
	TestEqual(TEXT("90 % of the hematite is recovered"), Product.GetAmount(1), 0.90 * Merged.GetAmount(1), 1.0e-12 * 150.0);
	TestEqual(TEXT("5 % of the quartz comes along"), Product.GetAmount(4), 0.05 * Merged.GetAmount(4), 1.0e-12 * 150.0);
	TestEqual(TEXT("Calcite uses the default rate"), Product.GetAmount(5), 0.20 * Merged.GetAmount(5), 1.0e-12 * 150.0);
	TestTrue(TEXT("The product is richer in hematite than the feed"), Product.Composition.GetFraction(1) > Merged.Composition.GetFraction(1));
	TestTrue(TEXT("The tailings are poorer in hematite than the feed"), Tailings.Composition.GetFraction(1) < Merged.Composition.GetFraction(1));

	// A long random mix of the three operations: the rules hold all the way, and what went in is what is there.
	FLcg Random(20261219);
	TArray<FAALot> Lots;
	double Total[10] = {};
	for (int32 Index = 0; Index < 8; ++Index)
	{
		FAALot Lot = MakeLot(10.0 + 90.0 * Random.Unit(),
			{ { 1 + static_cast<int32>(Random.Next() % 3), 0.1 + Random.Unit() }, { 4 + static_cast<int32>(Random.Next() % 3), 0.1 + Random.Unit() }, { 7 + static_cast<int32>(Random.Next() % 3), Random.Unit() } });
		for (int32 Component = 0; Component < 10; ++Component)
		{
			Total[Component] += Lot.GetAmount(Component);
		}
		Lots.Add(MoveTemp(Lot));
	}
	for (int32 Step = 0; Step < 20000; ++Step)
	{
		const int32 A = static_cast<int32>(Random.Next() % Lots.Num());
		const int32 B = static_cast<int32>(Random.Next() % Lots.Num());
		const uint32 Operation = Random.Next() % 3;
		if (Operation == 0 && A != B)
		{
			Lots[A] = MergeMust(*this, Lots[A], AALots::Split(Lots[B], Lots[B].Quantity * Random.Unit()));
		}
		else if (Operation == 1 && A != B)
		{
			FAALot Taken2 = AALots::Split(Lots[A], Lots[A].Quantity * Random.Unit());
			Lots[B] = MergeMust(*this, Lots[B], Taken2);
		}
		else
		{
			const FAACompositionPart Rates[] = { { static_cast<int32>(Random.Next() % 10), Random.Unit() }, { static_cast<int32>(Random.Next() % 10), Random.Unit() } };
			FAALot P;
			FAALot T;
			AALots::Separate(Lots[A], Rates, Random.Unit(), P, T);
			Lots[A] = P;
			Lots[B] = MergeMust(*this, Lots[B], T);
		}
	}
	double Now[10] = {};
	double WorstSum = 0.0;
	for (const FAALot& Lot : Lots)
	{
		CheckRules(*this, Lot.Composition, TEXT("random sequence"));
		if (!Lot.Composition.IsEmpty())
		{
			WorstSum = FMath::Max(WorstSum, FMath::Abs(Lot.Composition.Sum() - 1.0));
		}
		for (int32 Component = 0; Component < 10; ++Component)
		{
			Now[Component] += Lot.GetAmount(Component);
		}
	}
	double WorstDrift = 0.0;
	for (int32 Component = 0; Component < 10; ++Component)
	{
		if (Total[Component] > 0.0)
		{
			WorstDrift = FMath::Max(WorstDrift, FMath::Abs(Now[Component] - Total[Component]) / Total[Component]);
		}
	}
	AddInfo(FString::Printf(TEXT("20,000 random merges, splits and separations: worst drift of any component %.3e of its amount (tolerance 1e-9), worst fraction sum error %.3e (tolerance 1e-12)"), WorstDrift, WorstSum));
	TestTrue(TEXT("Every component is conserved through 20,000 random operations (1e-9 relative)"), WorstDrift <= 1.0e-9);
	return true;
}

/** Nothing ever reaches exactly 100 %. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAALotNeverPureTest, "AASim.Lot.NeverExactlyPure", AASimTests::Flags)
bool FAALotNeverPureTest::RunTest(const FString& Parameters)
{
	// Asking for a pure material gives the purest allowed, with a trace of impurities.
	const FAAComposition Pure = FAAComposition::MakePure(6);
	CheckRules(*this, Pure, TEXT("MakePure"));
	TestEqual(TEXT("A 'pure' composition is at the limit"), Pure.GetFraction(6), FAAComposition::MaxPurity);
	TestTrue(TEXT("...with the rest counted as trace impurities"), Pure.GetFraction(FAAComposition::TraceComponent) > 0.0);
	TestTrue(TEXT("...and is below 100 %"), Pure.GetFraction(6) < 1.0);

	// Merging two lots at the limit stays below 100 %.
	FAALot A;
	A.Quantity = 3.0;
	A.Composition = Pure;
	FAALot B;
	B.Quantity = 7.0;
	B.Composition = Pure;
	const FAALot Merged = MergeMust(*this, A, B);
	CheckRules(*this, Merged.Composition, TEXT("merge at the limit"));

	// A separator that claims to be perfect, applied again and again to its own product.
	FAALot Feed = MakeLot(1000.0, { { 6, 0.7 }, { 4, 0.2 }, { 8, 0.1 } });
	const double IronAtStart = Feed.GetAmount(6);
	const double QuartzAtStart = Feed.GetAmount(4);
	const FAACompositionPart Perfect[] = { { 6, 1.0 } };
	FAALot AllTailings;
	double Purest = 0.0;
	for (int32 Round = 0; Round < 60; ++Round)
	{
		FAALot Product;
		FAALot Tailings;
		AALots::Separate(Feed, Perfect, 0.0, Product, Tailings);
		Purest = FMath::Max(Purest, CheckRules(*this, Product.Composition, TEXT("perfect separator product")));
		CheckRules(*this, Tailings.Composition, TEXT("perfect separator tailings"));
		AllTailings = MergeMust(*this, AllTailings, Tailings);
		Feed = Product;
	}
	AddInfo(FString::Printf(TEXT("after 60 'perfect' separations: purity %.15f (%d nines), impurity %.3e"),
		Feed.Composition.GetFraction(6), Feed.Composition.GetNines(6), 1.0 - Feed.Composition.GetFraction(6)));
	TestTrue(TEXT("The product never reaches 100 %"), Purest < 1.0);
	TestTrue(TEXT("...and never passes the limit of twelve nines (within 1e-15)"), Purest <= FAAComposition::MaxPurity + 1.0e-15);
	TestTrue(TEXT("It does get very pure"), Feed.Composition.GetNines(6) >= 11);
	TestEqual(TEXT("Iron is conserved through all of it"), Feed.GetAmount(6) + AllTailings.GetAmount(6), IronAtStart, 1.0e-9 * IronAtStart);
	TestEqual(TEXT("Quartz is conserved through all of it"), Feed.GetAmount(4) + AllTailings.GetAmount(4), QuartzAtStart, 1.0e-9 * QuartzAtStart);

	// The other way round: tailings from which everything but one component was taken.
	FAALot Mixed = MakeLot(100.0, { { 6, 0.5 }, { 4, 0.5 } });
	const FAACompositionPart TakeIron[] = { { 6, 1.0 }, { 4, 0.0 } };
	FAALot Product;
	FAALot Tailings;
	AALots::Separate(Mixed, TakeIron, 0.0, Product, Tailings);
	CheckRules(*this, Product.Composition, TEXT("product of a clean cut"));
	CheckRules(*this, Tailings.Composition, TEXT("tailings of a clean cut"));
	TestTrue(TEXT("Both outputs of a clean cut keep a trace of the other component"), Product.Composition.GetFraction(4) > 0.0 && Tailings.Composition.GetFraction(6) > 0.0);
	TestEqual(TEXT("...and the cut still conserves iron"), Product.GetAmount(6) + Tailings.GetAmount(6), 50.0, 1.0e-10);
	return true;
}

/** Determinism: the same operations give the same bits. Also covers compositions carried by fluids. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAALotDeterminismTest, "AASim.Lot.Deterministic", AASimTests::Flags)
bool FAALotDeterminismTest::RunTest(const FString& Parameters)
{
	auto Run = [this]()
	{
		FLcg Random(77);
		FAALot Lot = MakeLot(500.0, { { 1, 0.3 }, { 2, 0.2 }, { 4, 0.4 }, { 5, 0.1 } });
		FAALot Pile;
		for (int32 Step = 0; Step < 5000; ++Step)
		{
			const FAACompositionPart Rates[] = { { 1, Random.Unit() }, { 4, Random.Unit() } };
			FAALot P;
			FAALot T;
			AALots::Separate(Lot, Rates, Random.Unit(), P, T);
			Pile = MergeMust(*this, Pile, T);
			Lot = MergeMust(*this, P, AALots::Split(Pile, Pile.Quantity * Random.Unit()));
		}
		uint64 Hash = 14695981039346656037ull;
		Lot.Composition.AppendHash(Hash);
		Pile.Composition.AppendHash(Hash);
		Hash ^= static_cast<uint64>(Lot.Quantity * 1.0e9);
		return Hash;
	};
	TestEqual(TEXT("Two runs of 5,000 operations are bitwise identical"), Run(), Run());

	// Merging is the same whichever lot comes first.
	const FAALot A = MakeLot(12.5, { { 1, 0.3 }, { 4, 0.7 } });
	const FAALot B = MakeLot(40.0, { { 1, 0.6 }, { 5, 0.4 } });
	TestTrue(TEXT("Merge(A, B) and Merge(B, A) give the same composition"), MergeMust(*this, A, B).Composition.Equals(MergeMust(*this, B, A).Composition));
	return true;
}

/**
 * Fluids may carry a composition, mixed at junctions.
 * Tolerance: the mix of two equal flows is the average of their compositions within 1e-9 once
 * the pipes have flushed; fractions sum to 1 within 1e-12 everywhere.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAALotFluidMixTest, "AASim.Lot.FluidsMixAtJunctions", AASimTests::Flags)
bool FAALotFluidMixTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Fluids;
	FString Error;
	if (!Fluids.LoadDefault(Error))
	{
		AddError(Error);
		return false;
	}
	const int32 Water = 9;   // component ids as in Data/components.json
	const int32 Calcite = 5;
	const int32 Sulfur = 8;

	FAAFluidSystem System;
	System.Init(Fluids);
	const int32 Hard = System.AddSource(0, 0.0, 60.0, 10.0, 290.0);
	const int32 Sour = System.AddSource(0, 0.0, 20.0, 10.0, 290.0);
	const FAACompositionPart HardWater[] = { { Water, 0.98 }, { Calcite, 0.02 } };
	const FAACompositionPart SourWater[] = { { Water, 0.90 }, { Sulfur, 0.10 } };
	System.SetNodeComposition(Hard, FAAComposition::Make(HardWater));
	System.SetNodeComposition(Sour, FAAComposition::Make(SourWater));
	const int32 Mixer = System.AddJunction(0, 0.0);
	const int32 Tank = System.AddBuffer(0, 0.0, 5.0, 2.0, 290.0);
	const int32 Sink = System.AddSink(0, 0.0, 80.0);
	System.AddPipe(Hard, Mixer, 100.0, 5.0);
	System.AddPipe(Sour, Mixer, 100.0, 5.0);
	const int32 ToTank = System.AddPipe(Mixer, Tank, 100.0, 5.0);
	System.AddPipe(Tank, Sink, 100.0, 5.0);

	for (int32 Step = 0; Step < 6000; ++Step)
	{
		System.Step(0.1f);
	}
	// 60 parts hard water and 20 parts sour water.
	const double ExpectedCalcite = 60.0 * 0.02 / 80.0;
	const double ExpectedSulfur = 20.0 * 0.10 / 80.0;
	const FAAComposition& AtSink = System.GetNode(Sink).Composition;
	AddInfo(FString::Printf(TEXT("at the sink: water %.9f, calcite %.9f (expected %.9f), sulfur %.9f (expected %.9f)"),
		AtSink.GetFraction(Water), AtSink.GetFraction(Calcite), ExpectedCalcite, AtSink.GetFraction(Sulfur), ExpectedSulfur));
	TestEqual(TEXT("Both sources run flat out"), System.GetNode(Sink).Flow, 80.0, 1.0e-9);
	TestEqual(TEXT("Calcite arrives diluted by the other stream"), AtSink.GetFraction(Calcite), ExpectedCalcite, 1.0e-9);
	TestEqual(TEXT("Sulfur arrives diluted by the other stream"), AtSink.GetFraction(Sulfur), ExpectedSulfur, 1.0e-9);
	CheckRules(*this, AtSink, TEXT("fluid at the sink"));
	CheckRules(*this, System.GetNode(Tank).Composition, TEXT("fluid in the tank"));
	CheckRules(*this, System.GetSegment(ToTank).Composition, TEXT("fluid in a pipe"));
	CheckRules(*this, System.GetNode(Mixer).Composition, TEXT("fluid at the junction"));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
