#include "AASimWorld.h"
#include "AASimTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 003a, stage A: the carry-overs from the 002c review.
//   1. Fluid above zero volume has a valid composition, or it is refused.
//   2. A composition names only components of the component table; the table holds at most 1,024.
//   3. AALots::TryMerge says whether it merged.
//   4. A step is at most 60 s and needs at most 1,024 conduction substeps.

namespace
{
	using namespace AASimTests;

	bool CarryLoadTables(FAutomationTestBase& Test, FAAComponentTable& Components, FAAFluidTable& Fluids)
	{
		FString Error;
		if (!Components.LoadDefault(Error) || !LoadFastFluids(Fluids, Error))
		{
			Test.AddError(FString::Printf(TEXT("Data did not load: %s"), *Error));
			return false;
		}
		return true;
	}

	/** Every live node and pipe holds a composition that is there, is valid and names only known components. */
	bool EveryFluidHasComposition(const FAAFluidSystem& System, int32 NumComponents, FString& OutWhy)
	{
		for (int32 Index = 0; Index < System.NumNodes(); ++Index)
		{
			const FAAFluidNode& Node = System.GetNode(Index);
			if (Node.bAlive && (Node.Composition.IsEmpty() || !Node.Composition.IsValid(NumComponents)))
			{
				OutWhy = FString::Printf(TEXT("node %d"), Index);
				return false;
			}
		}
		for (int32 Index = 0; Index < System.NumSegments(); ++Index)
		{
			const FAAFluidSegment& Segment = System.GetSegment(Index);
			if (Segment.bAlive && (Segment.Composition.IsEmpty() || !Segment.Composition.IsValid(NumComponents)))
			{
				OutWhy = FString::Printf(TEXT("segment %d"), Index);
				return false;
			}
		}
		return true;
	}
}

/**
 * 1. Fluid always has a composition. Tolerances: none on the refusals; fractions of a mix within
 * 1e-9; the run with every composition given by hand must end in the same bits as the run that
 * leaves them alone.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAACarryFluidCompositionTest, "AASim.Fluid.AlwaysHasComposition", AASimTests::Flags)
bool FAACarryFluidCompositionTest::RunTest(const FString& Parameters)
{
	FAAComponentTable Components;
	FAAFluidTable Table;
	if (!CarryLoadTables(*this, Components, Table))
	{
		return false;
	}
	const int32 Water = Table.Find(TEXT("water"));
	const int32 WaterComponent = Components.Find(TEXT("water"));
	const int32 Calcite = Components.Find(TEXT("calcite"));
	if (Water < 0 || WaterComponent < 0 || Calcite < 0)
	{
		AddError(TEXT("placeholder data is missing water or calcite"));
		return false;
	}

	// The table: a fluid comes with a composition or it is not a fluid.
	TestTrue(TEXT("Every fluid of the data file has a composition"), !Table[Water].Composition.IsEmpty() && Table[Water].Composition.IsValid(Components.Num()));
	TestTrue(TEXT("Water is mostly water"), Table[Water].Composition.GetMainComponent() == WaterComponent);
	{
		FAAFluidTable Hand;
		FAAFluid Nameless;
		Nameless.Name = TEXT("mystery");
		Nameless.Density = 900.0;
		Nameless.SpecificHeat = 20.0;
		TestEqual(TEXT("A fluid with no composition cannot be added to a table"), Hand.Add(Nameless), -1);
		Nameless.Composition.Parts.Add(FAACompositionPart{ 3, 0.4 });  // does not sum to 1
		TestEqual(TEXT("A fluid with a composition that is not valid cannot be added"), Hand.Add(Nameless), -1);
		Nameless.Composition = FAAComposition::MakePure(3);
		TestEqual(TEXT("With a composition it can"), Hand.Add(Nameless), 0);

		FString Error;
		FAAFluidTable Bad;
		TestFalse(TEXT("A fluid entry without 'composition' is refused"),
			Bad.LoadFromJsonString(TEXT("{ \"fluids\": [ { \"name\": \"x\", \"density\": 1000, \"specificHeat\": 4000 } ] }"), Error, &Components));
		TestFalse(TEXT("A composition naming an unknown component is refused"),
			Bad.LoadFromJsonString(TEXT("{ \"fluids\": [ { \"name\": \"x\", \"density\": 1000, \"specificHeat\": 4000, \"composition\": { \"unobtainium\": 1 } } ] }"), Error, &Components));
		TestTrue(TEXT("A composition of known components loads"),
			Bad.LoadFromJsonString(TEXT("{ \"fluids\": [ { \"name\": \"x\", \"density\": 1000, \"specificHeat\": 4000, \"composition\": { \"water\": 97, \"calcite\": 3 } } ] }"), Error, &Components));
		if (Bad.Num() == 1)
		{
			TestEqual(TEXT("Amounts are normalised to fractions"), Bad[0].Composition.GetFraction(Calcite), 0.03, 1.0e-12);
		}
	}

	// The system: everything that can hold fluid has a composition from the moment it exists.
	const auto Build = [&](FAAFluidSystem& System, int32& OutSource, int32& OutSecond, int32& OutTank, int32& OutSink)
	{
		System.Init(Table);
		System.SetComponentCount(Components.Num());
		OutSource = System.AddSource(Water, 0.0, 60.0, 10.0, 290.0);
		OutSecond = System.AddSource(Water, 0.0, 20.0, 10.0, 300.0);
		const int32 Joint = System.AddJunction(Water, 0.0);
		OutTank = System.AddBuffer(Water, 0.0, 40.0, 5.0, 295.0);
		OutSink = System.AddSink(Water, 0.0, 80.0);  // takes all that both sources make
		System.AddPipe(OutSource, Joint, 120.0, 4.0, 0.5);  // small pipes: the first fill is flushed out within seconds
		System.AddPipe(OutSecond, Joint, 120.0, 4.0, 0.5);
		System.AddPipe(Joint, OutSink, 120.0, 4.0, 0.5);
		System.AddPipe(Joint, OutTank, 120.0, 4.0, 0.5);  // a side branch with a tank
	};

	FAAFluidSystem System;
	int32 Source = -1;
	int32 Second = -1;
	int32 Tank = -1;
	int32 Sink = -1;
	Build(System, Source, Second, Tank, Sink);
	FString Why;
	TestTrue(FString::Printf(TEXT("A new network: everything holds its fluid's composition (%s)"), *Why), EveryFluidHasComposition(System, Components.Num(), Why));
	TestTrue(TEXT("A new source makes its fluid's own composition"), System.GetNode(Source).Composition.Equals(Table[Water].Composition));

	// Setting a composition: another one, never none, never one from outside the component table.
	const FAAComposition Before = System.GetNode(Source).Composition;
	TestFalse(TEXT("An empty composition is refused"), System.SetNodeComposition(Source, FAAComposition()));
	FAAComposition Unknown = FAAComposition::MakePure(Components.Num());  // one past the table
	TestTrue(TEXT("(the composition used next is valid in itself)"), Unknown.IsValid() && !Unknown.IsEmpty());
	TestFalse(TEXT("A composition naming a component outside the table is refused"), System.SetNodeComposition(Source, Unknown));
	TestTrue(TEXT("A refused composition changes nothing"), System.GetNode(Source).Composition.Equals(Before));
	const FAACompositionPart HardParts[] = { { WaterComponent, 0.97 }, { Calcite, 0.03 } };
	const FAAComposition Hard = FAAComposition::Make(HardParts);
	TestTrue(TEXT("A valid composition is taken"), System.SetNodeComposition(Second, Hard));

	for (int32 Step = 0; Step < 600; ++Step)
	{
		System.Step(0.1f);
		if (!EveryFluidHasComposition(System, Components.Num(), Why))
		{
			AddError(FString::Printf(TEXT("step %d: %s holds fluid with no valid composition"), Step, *Why));
			return false;
		}
	}
	// 60 of plain water and 20 of hard water meet: three quarters plain. The sink takes all of it.
	const double Expected = 0.03 * 20.0 / 80.0;
	TestEqual(TEXT("Both sources run flat out"), System.GetNode(Source).Flow + System.GetNode(Second).Flow, 80.0, 1.0e-9);
	TestEqual(TEXT("What reaches the sink is the volume-weighted mix"), System.GetNode(Sink).Composition.GetFraction(Calcite), Expected, 1.0e-9);

	// Giving every source by hand the composition it has anyway changes no bit.
	FAAFluidSystem Plain;
	FAAFluidSystem ByHand;
	int32 A = -1;
	int32 B = -1;
	int32 C = -1;
	int32 D = -1;
	Build(Plain, A, B, C, D);
	Build(ByHand, A, B, C, D);
	TestTrue(TEXT("Its own composition can be set"), ByHand.SetNodeComposition(A, Table[Water].Composition));
	// And one that differs, set and taken back, so that ByHand really does the mixing work.
	TestTrue(TEXT("Another composition can be set and taken back"), ByHand.SetNodeComposition(B, Hard) && ByHand.SetNodeComposition(B, Table[Water].Composition));
	for (int32 Step = 0; Step < 300; ++Step)
	{
		Plain.Step(0.1f);
		ByHand.Step(0.1f);
	}
	TestEqual(TEXT("Same bits whether compositions were left alone or set to the same thing"), ByHand.ComputeStateHash(), Plain.ComputeStateHash());
	TestTrue(TEXT("...and the composition is still exactly the fluid's own"), ByHand.GetNode(C).Composition.Equals(Table[Water].Composition));

	// Save and load keep it, and keep refusing.
	FAASimWorld World;
	World.Fluids.Init(Table);
	TestTrue(TEXT("The world takes the component table"), World.SetComponentTable(Components));
	const int32 Src = World.Fluids.AddSource(Water, 0.0, 30.0, 5.0, 290.0);
	const int32 Snk = World.Fluids.AddSink(Water, 0.0, 30.0);
	World.Fluids.AddPipe(Src, Snk, 60.0, 3.0);
	World.Fluids.SetNodeComposition(Src, Hard);
	for (int32 Step = 0; Step < 50; ++Step)
	{
		World.Step(0.1f);
	}
	TArray<uint8> Bytes;
	FAASimWorld Loaded;
	FString Error;
	TestTrue(FString::Printf(TEXT("Saves and loads (%s)"), *Error), World.Save(Bytes) && Loaded.Load(Bytes, Error));
	TestTrue(TEXT("The loaded world has every composition"), EveryFluidHasComposition(Loaded.Fluids, Components.Num(), Why));
	TestEqual(TEXT("The loaded world knows the size of the component table"), Loaded.Fluids.GetComponentCount(), Components.Num());
	TestFalse(TEXT("The loaded world still refuses an unknown component"), Loaded.Fluids.SetNodeComposition(Src, Unknown));
	World.Step(0.1f);
	Loaded.Step(0.1f);
	TestEqual(TEXT("The loaded world continues bit for bit"), Loaded.ComputeStateHash(), World.ComputeStateHash());
	return true;
}

/** 2. Compositions name only components of the table, and the table holds at most 1,024. No tolerances: exact. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAACarryComponentLimitTest, "AASim.Lot.ComponentsInTable", AASimTests::Flags)
bool FAACarryComponentLimitTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("The table holds at most 1,024 components"), AALimits::MaxComponents, 1024);

	// The table itself.
	const auto TableJson = [](int32 Count)
	{
		FString Json = TEXT("{ \"components\": [ { \"name\": \"trace\" }");
		for (int32 Index = 1; Index < Count; ++Index)
		{
			Json += FString::Printf(TEXT(", { \"name\": \"c%d\" }"), Index);
		}
		return Json + TEXT(" ] }");
	};
	FString Error;
	FAAComponentTable Full;
	TestTrue(TEXT("A table of 1,024 components loads"), Full.LoadFromJsonString(TableJson(1024), Error) && Full.Num() == 1024);
	FAAComponentTable TooMany;
	TestFalse(TEXT("A table of 1,025 components is refused"), TooMany.LoadFromJsonString(TableJson(1025), Error));
	TestEqual(TEXT("...and is left empty"), TooMany.Num(), 0);

	// Compositions.
	FAAComposition Last;
	Last.Parts.Add(FAACompositionPart{ 1023, 1.0 });
	FAAComposition Beyond;
	Beyond.Parts.Add(FAACompositionPart{ 1024, 1.0 });
	TestTrue(TEXT("Component 1,023 can be named"), Last.IsValid());
	TestFalse(TEXT("Component 1,024 cannot"), Beyond.IsValid());
	TestTrue(TEXT("With a table of 11, component 10 can be named"), FAAComposition::MakePure(10).IsValid(11));
	TestFalse(TEXT("With a table of 11, component 11 cannot"), FAAComposition::MakePure(11).IsValid(11));
	const FAACompositionPart Mixed[] = { { 2, 3.0 }, { 5000, 1.0 }, { 1024, 1.0 } };
	const FAAComposition Made = FAAComposition::Make(Mixed);
	TestTrue(TEXT("Make drops components the table cannot hold"), Made.IsValid() && Made.GetFraction(5000) == 0.0 && Made.GetFraction(1024) == 0.0 && Made.GetFraction(2) > 0.99);

	// Lots.
	FAALot Lot;
	Lot.Quantity = 2.0;
	Lot.Composition = FAAComposition::MakePure(11);
	TestTrue(TEXT("A lot naming component 11 is valid by itself"), AALots::IsValid(Lot));
	TestFalse(TEXT("...and not valid for a table of 11"), AALots::IsValid(Lot, 11));

	// Belts.
	FAABeltSystem Belts;
	Belts.Init(1.0);
	const int32 In = Belts.AddInput(4);
	const int32 Out = Belts.AddOutput(4);
	Belts.AddBelt(In, Out, 60.0, 3.0);
	TestTrue(TEXT("Before the table is known, the lot is taken"), Belts.PushInput(In, Lot));
	TestFalse(TEXT("A table smaller than a lot already held is refused"), Belts.SetComponentCount(11));
	TestEqual(TEXT("...and the count stays"), Belts.GetComponentCount(), AALimits::MaxComponents);
	TestTrue(TEXT("A table of 12 is taken"), Belts.SetComponentCount(12));
	TestFalse(TEXT("A count of 0 is refused"), Belts.SetComponentCount(0));
	TestFalse(TEXT("A count of 1,025 is refused"), Belts.SetComponentCount(1025));
	FAALot Outside = Lot;
	Outside.Composition = FAAComposition::MakePure(12);
	TestFalse(TEXT("A lot naming a component outside the table is refused by the input"), Belts.PushInput(In, Outside));
	TestTrue(TEXT("A lot inside the table is taken"), Belts.PushInput(In, Lot));
	TestEqual(TEXT("Two lots were taken in all"), Belts.GetLotsPushed(), static_cast<int64>(2));

	// The world hands the table's size to belts and fluids, and a save keeps it.
	FAAComponentTable Components;
	FAAFluidTable Fluids;
	if (!CarryLoadTables(*this, Components, Fluids))
	{
		return false;
	}
	FAASimWorld World;
	World.Fluids.Init(Fluids);
	World.Belts.Init(1.0);
	TestTrue(TEXT("The world takes the data file's table"), World.SetComponentTable(Components));
	TestEqual(TEXT("Belts know its size"), World.Belts.GetComponentCount(), Components.Num());
	TestEqual(TEXT("Fluids know its size"), World.Fluids.GetComponentCount(), Components.Num());
	const int32 WorldIn = World.Belts.AddInput(2);
	const int32 WorldOut = World.Belts.AddOutput(2);
	World.Belts.AddBelt(WorldIn, WorldOut, 60.0, 2.0);
	FAALot Known;
	Known.Quantity = 1.0;
	Known.Composition = FAAComposition::MakePure(Components.Num() - 1);
	FAALot NotKnown = Known;
	NotKnown.Composition = FAAComposition::MakePure(Components.Num());
	TestTrue(TEXT("The last component of the table is accepted"), World.Belts.PushInput(WorldIn, Known));
	TestFalse(TEXT("One past it is refused"), World.Belts.PushInput(WorldIn, NotKnown));
	TArray<uint8> Bytes;
	FAASimWorld Loaded;
	TestTrue(FString::Printf(TEXT("Saves and loads (%s)"), *Error), World.Save(Bytes) && Loaded.Load(Bytes, Error));
	TestEqual(TEXT("The loaded belts know the table's size"), Loaded.Belts.GetComponentCount(), Components.Num());
	TestFalse(TEXT("The loaded world refuses the same lot"), Loaded.Belts.PushInput(WorldIn, NotKnown));
	return true;
}

/** 3. TryMerge says whether it merged. Tolerances: 1e-12 on amounts; none on refusals. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAACarryTryMergeTest, "AASim.Lot.TryMergeReports", AASimTests::Flags)
bool FAACarryTryMergeTest::RunTest(const FString& Parameters)
{
	const FAACompositionPart OreParts[] = { { 1, 0.42 }, { 4, 0.58 } };
	const FAACompositionPart OtherParts[] = { { 1, 0.10 }, { 5, 0.90 } };
	FAALot Ore;
	Ore.Quantity = 120.0;
	Ore.Composition = FAAComposition::Make(OreParts);
	FAALot Other;
	Other.Quantity = 30.0;
	Other.Composition = FAAComposition::Make(OtherParts);

	// Merged.
	FAALot Out;
	TestTrue(TEXT("Two valid lots merge"), AALots::TryMerge(Ore, Other, Out));
	TestEqual(TEXT("Quantities add"), Out.Quantity, 150.0, 1.0e-12);
	for (const int32 Component : { 1, 4, 5 })
	{
		TestEqual(TEXT("Every component is conserved"), Out.GetAmount(Component), Ore.GetAmount(Component) + Other.GetAmount(Component), 1.0e-12 * 150.0);
	}
	TestTrue(TEXT("The merged lot is valid"), AALots::IsValid(Out));

	// Out may be one of the inputs.
	FAALot Bin = Ore;
	TestTrue(TEXT("Merging into the first lot"), AALots::TryMerge(Bin, Other, Bin));
	TestTrue(TEXT("...gives the same lot"), Bin.Quantity == Out.Quantity && Bin.Composition.Equals(Out.Composition));
	Bin = Other;
	TestTrue(TEXT("Merging into the second lot"), AALots::TryMerge(Ore, Bin, Bin));
	TestTrue(TEXT("...gives the same lot too"), Bin.Quantity == Out.Quantity && Bin.Composition.Equals(Out.Composition));

	// Nothing merges with anything.
	const FAALot Nothing;
	FAALot Same;
	TestTrue(TEXT("Merging with nothing succeeds"), AALots::TryMerge(Ore, Nothing, Same));
	TestTrue(TEXT("...and changes nothing"), Same.Quantity == 120.0 && Same.Composition.Equals(Ore.Composition));
	TestTrue(TEXT("Nothing merged with a lot succeeds"), AALots::TryMerge(Nothing, Ore, Same) && Same.Quantity == 120.0 && Same.Composition.Equals(Ore.Composition));

	// Refused: Out is left exactly as it was, whatever was in it.
	const auto ExpectRefused = [this, &Other](const FAALot& A, const FAALot& B, const TCHAR* What)
	{
		FAALot Sentinel = Other;
		Sentinel.Quantity = 7.25;
		const bool bMerged = AALots::TryMerge(A, B, Sentinel);
		TestFalse(FString::Printf(TEXT("%s: refused"), What), bMerged);
		TestTrue(FString::Printf(TEXT("%s: the result is untouched"), What), Sentinel.Quantity == 7.25 && Sentinel.Composition.Equals(Other.Composition));
		TestFalse(FString::Printf(TEXT("%s: CanMerge said so beforehand"), What), AALots::CanMerge(A, B));
	};
	FAALot NoComposition;
	NoComposition.Quantity = 5.0;
	ExpectRefused(Ore, NoComposition, TEXT("a lot with a quantity and no composition"));
	ExpectRefused(NoComposition, Ore, TEXT("the same, first"));
	FAALot Negative = Ore;
	Negative.Quantity = -1.0;
	ExpectRefused(Ore, Negative, TEXT("a negative quantity"));
	FAALot NotANumber = Ore;
	NotANumber.Quantity = std::numeric_limits<double>::quiet_NaN();
	ExpectRefused(NotANumber, Other, TEXT("a NaN quantity"));
	FAALot Largest = Ore;
	Largest.Quantity = AALimits::MaxLotQuantity;
	ExpectRefused(Largest, Other, TEXT("a total above the largest lot"));
	FAALot Broken = Ore;
	Broken.Composition.Parts[0].Fraction = 0.9;  // no longer sums to 1
	ExpectRefused(Ore, Broken, TEXT("a composition that does not add up"));

	// The case that made this call necessary: with the old Merge the refused lot simply vanished.
	{
		FAALot Target = Largest;
		const double Before = Target.Quantity + Other.Quantity;
		if (!AALots::TryMerge(Target, Other, Target))
		{
			// The caller knows, and still has Other.
			TestEqual(TEXT("After a refusal the caller still has both lots"), Target.Quantity + Other.Quantity, Before);
		}
		else
		{
			AddError(TEXT("a merge above the largest lot was not refused"));
		}
	}

	// The old call still does what it did, where it merges.
	const FAALot Old = AALots::Merge(Ore, Other);
	TestTrue(TEXT("The old Merge gives the same lot as TryMerge"), Old.Quantity == Out.Quantity && Old.Composition.Equals(Out.Composition));
	return true;
}

/**
 * 4. A step is at most 60 s and needs at most 1,024 conduction substeps; one that needs more is
 * refused and changes nothing. No tolerances: hashes equal, counts exact.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAACarryStepLimitTest, "AASim.World.StepLimits", AASimTests::Flags)
bool FAACarryStepLimitTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("The longest step is 60 s"), AALimits::MaxStepSeconds, 60.0f);
	TestEqual(TEXT("A step needs at most 1,024 conduction substeps"), AALimits::MaxConductionSubsteps, 1024);

	// Without a heat world only the 60 s count.
	{
		FAASimWorld World;
		TestTrue(TEXT("A step of exactly 60 s is taken"), World.Step(60.0f));
		const float JustOver = std::nextafter(60.0f, 100.0f);
		const uint64 Hash = World.ComputeStateHash();
		TestFalse(TEXT("A step a hair over 60 s is refused"), World.Step(JustOver));
		TestFalse(TEXT("A step of an hour is refused"), World.Step(3600.0f));
		World.Belts.Step(JustOver);
		World.Fluids.Step(JustOver);
		World.Heat.Step(JustOver);
		TestEqual(TEXT("Refused by the world and by every part: nothing changed"), World.ComputeStateHash(), Hash);
		TestEqual(TEXT("One step was counted"), World.GetTickCount(), static_cast<uint64>(1));
	}

	// With a heat world at 0.5 m cells, 1,024 substeps are reached well inside 60 s.
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	FAASimWorld World;
	if (!World.Heat.Init(Materials, TestParams(0.5f)))
	{
		AddError(TEXT("the heat world did not initialise"));
		return false;
	}
	World.Heat.SetTemperature(FAACellBox(FIntVector(0, 0, 0), FIntVector(4, 4, 4)), 400.0f);
	const int32 Copper = Materials.Find(TEXT("copper"));
	World.Heat.SetMaterial(FAACellBox(FIntVector(2, 2, 2), FIntVector(6, 6, 6)), Copper);

	const double OneSubstep = World.Heat.GetMaxStableDt();
	const double Most = OneSubstep * AALimits::MaxConductionSubsteps;
	AddInfo(FString::Printf(TEXT("0.5 m cells: one substep covers %.6f s, so 1,024 substeps cover %.3f s"), OneSubstep, Most));
	if (!(Most < AALimits::MaxStepSeconds))
	{
		AddError(TEXT("the test needs a cell size at which 1,024 substeps are less than 60 s"));
		return false;
	}
	const float Allowed = FloatAtMost(Most);
	float TooLong = Allowed;
	while (static_cast<double>(TooLong) <= Most)
	{
		TooLong = std::nextafter(TooLong, 100.0f);
	}

	TestTrue(TEXT("The longest step that fits is accepted"), World.Heat.CanStep(Allowed));
	TestTrue(TEXT("...and taken by the world"), World.Step(Allowed));
	TestEqual(TEXT("...in exactly 1,024 substeps"), World.Heat.GetStats().Substeps, 1024);

	const uint64 Hash = World.ComputeStateHash();
	const uint64 HeatHash = World.Heat.ComputeStateHash();
	TestFalse(TEXT("The next longer step would need 1,025 and cannot be taken"), World.Heat.CanStep(TooLong));
	TestFalse(TEXT("The world refuses it"), World.Step(TooLong));
	TestEqual(TEXT("...and nothing changed"), World.ComputeStateHash(), Hash);
	World.Heat.Step(TooLong);
	TestEqual(TEXT("The heat world refuses it too, and nothing changed"), World.Heat.ComputeStateHash(), HeatHash);
	TestFalse(TEXT("A 60 s step needs far more than 1,024 substeps here and is refused"), World.Step(60.0f));
	TestEqual(TEXT("...and nothing changed"), World.ComputeStateHash(), Hash);
	TestEqual(TEXT("One step was counted in all"), World.GetTickCount(), static_cast<uint64>(1));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
