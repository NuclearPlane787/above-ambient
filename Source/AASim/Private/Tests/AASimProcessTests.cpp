#include "AASimProcess.h"
#include "AASimProcessTestCommon.h"
#include "AASimWorld.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 003a, stage E: items, recipes and process machines.

namespace
{
	using namespace AASimTests;
}

/**
 * The data files load, hold the Era 1 placeholder content, and the loaders refuse what they should.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProcessDataTest, "AASim.Process.DataLoads", AASimTests::Flags)
bool FAAProcessDataTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	TestEqual(TEXT("Recipe heat is scaled by the same factor as specific heat"), D.Recipes.TimeScale, D.TimeScale, 1.0e-12);
	const TCHAR* Names[] = { TEXT("charcoal"), TEXT("bricks"), TEXT("quicklime"), TEXT("crushed_ore"), TEXT("iron_bloom"), TEXT("wrought_iron"),
		TEXT("iron_plate_and_rod"), TEXT("annealed_copper"), TEXT("copper_wire"), TEXT("frame"), TEXT("coil") };
	const TCHAR* BuildingOf[] = { TEXT("kiln"), TEXT("kiln"), TEXT("kiln"), TEXT("crusher"), TEXT("shaft_furnace"), TEXT("press"),
		TEXT("press"), TEXT("kiln"), TEXT("press"), TEXT("assembler"), TEXT("assembler") };
	TestEqual(TEXT("There are eleven Era 1 recipes"), D.Recipes.Num(), 11);
	double MostHeat = 0.0;
	FString Hottest;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
	{
		const int32 Recipe = D.Recipes.Find(Names[Index]);
		if (TestTrue(FString::Printf(TEXT("Recipe '%s' exists"), Names[Index]), Recipe >= 0))
		{
			const FAARecipe& R = D.Recipes[Recipe];
			TestEqual(FString::Printf(TEXT("'%s' is made in a %s"), Names[Index], BuildingOf[Index]), D.Buildings[R.Building].Name, FString(BuildingOf[Index]));
			const double Watts = R.HeatJoules / R.BatchSeconds;
			if (Watts > MostHeat)
			{
				MostHeat = Watts;
				Hottest = R.Name;
			}
		}
	}
	TestEqual(TEXT("The bloomery is the biggest heat source"), Hottest, FString(TEXT("iron_bloom")));
	TestTrue(TEXT("Charcoal gives off heat"), D.Recipes[D.Recipes.Find(TEXT("charcoal"))].HeatJoules > 0.0);
	TestTrue(TEXT("Quicklime takes heat"), D.Recipes[D.Recipes.Find(TEXT("quicklime"))].HeatJoules < 0.0);
	const FAARecipe& Bloom = D.Recipes[D.Recipes.Find(TEXT("iron_bloom"))];
	TestTrue(TEXT("The bloomery works around 1,200 C"), Bloom.TMin < 1473.15 && Bloom.TMax > 1473.15 && Bloom.TMin > 1273.15);
	TestTrue(TEXT("The press has the cold band"), D.Buildings[D.Buildings.Find(TEXT("press"))].Thresholds.TCold > 0.0f);
	TestTrue(TEXT("The kiln has none"), D.Buildings[D.Buildings.Find(TEXT("kiln"))].Thresholds.TCold == 0.0f);

	// The fires of spec 004, A5, and what they burn.
	{
		struct FFireOf
		{
			const TCHAR* Building;
			double MostWatts;
			double FlueShare;
			double HearthHeatCapacity;  // on the game's clock
			double ShellConductance;
			double HeatMassKg;
			TArray<FString> Fuels;
		};
		const TArray<FString> Any = { TEXT("timber"), TEXT("charcoal"), TEXT("coal") };
		const FFireOf Fires[] = { { TEXT("stove"), 10000.0, 0.0, 0.0, 0.0, 100.0, Any }, { TEXT("kiln"), 50000.0, 0.3, 1000.0, 16.7, 1000.0, Any },
			{ TEXT("shaft_furnace"), 70000.0, 0.0, 4000.0, 15.6, 600.0, { TEXT("charcoal") } } };
		for (const FFireOf& Expected : Fires)
		{
			const int32 Building = D.Buildings.Find(Expected.Building);
			if (!TestTrue(FString::Printf(TEXT("There is a %s"), Expected.Building), Building >= 0))
			{
				return false;
			}
			const FAABuildingType& Type = D.Buildings[Building];
			TestTrue(FString::Printf(TEXT("The fire of the %s is the spec's"), Expected.Building), Type.Fire.Exists() && Type.Fire.MostWatts == Expected.MostWatts && Type.Fire.FlueShare == Expected.FlueShare &&
				FMath::Abs(Type.Fire.HearthHeatCapacity - Expected.HearthHeatCapacity) <= 1.0e-9 * Expected.HearthHeatCapacity && Type.Fire.ShellConductance == Expected.ShellConductance && Type.Fire.Fuels == Expected.Fuels);
			TestEqual(FString::Printf(TEXT("...and the heat mass of the %s"), Expected.Building), Type.HeatMassKg, Expected.HeatMassKg);
			TestTrue(FString::Printf(TEXT("Neither heat nor cold stops a %s"), Expected.Building), Type.Thresholds.TWarn == AALimits::MaxTemperature && Type.Thresholds.TFreeze == 0.0f && Type.Thresholds.TCold == 0.0f);
		}
		for (const TCHAR* Name : { TEXT("crusher"), TEXT("press"), TEXT("assembler") })
		{
			const FAABuildingType& Type = D.Buildings[D.Buildings.Find(Name)];
			TestTrue(FString::Printf(TEXT("A %s has no fire and the default temperatures"), Name), !Type.Fire.Exists() && Type.Thresholds.TWarn == 343.15f && Type.Thresholds.TFreeze == 253.15f);
		}
		const auto FuelHeat = [&](const TCHAR* Item) { return D.Items[D.Items.Find(Item)].FuelHeat * D.TimeScale; };
		TestEqual(TEXT("Timber gives 15 MJ/kg, before the time scale"), FuelHeat(TEXT("timber")), 15.0e6, 1.0e-3);
		TestEqual(TEXT("Charcoal 30"), FuelHeat(TEXT("charcoal")), 30.0e6, 1.0e-3);
		TestEqual(TEXT("Coal 25"), FuelHeat(TEXT("coal")), 25.0e6, 1.0e-3);
		int32 NumFuels = 0;
		for (int32 Index = 0; Index < D.Items.Num(); ++Index)
		{
			NumFuels += D.Items[Index].FuelHeat > 0.0 ? 1 : 0;
		}
		TestEqual(TEXT("...and nothing else burns"), NumFuels, 3);
		TestTrue(TEXT("Coal is the last item, and the last component"), D.Items.Find(TEXT("coal")) == D.Items.Num() - 1 && D.Components.Find(TEXT("coal")) == D.Components.Num() - 1);
	}

	// Items: bulk and part.
	const int32 Charcoal = D.Items.Find(TEXT("charcoal"));
	const int32 Crushed = D.Items.Find(TEXT("crushed_hematite"));
	const int32 Brick = D.Items.Find(TEXT("brick"));
	if (!TestTrue(TEXT("The items exist"), Charcoal >= 0 && Crushed >= 0 && Brick >= 0))
	{
		return false;
	}
	TestEqual(TEXT("100 kg of a bulk item is 100 kg"), D.Items[Charcoal].MassOf(100.0), 100.0);
	TestEqual(TEXT("...and takes mass / bulk density"), D.Items[Charcoal].VolumeOf(100.0), 100.0 / D.Items[Charcoal].BulkDensity, 1.0e-12);
	TestEqual(TEXT("10 pieces of a part weigh 10 x mass per piece"), D.Items[Brick].MassOf(10.0), 10.0 * D.Items[Brick].MassPerPiece, 1.0e-12);
	TestEqual(TEXT("...and take 10 x volume per piece"), D.Items[Brick].VolumeOf(10.0), 10.0 * D.Items[Brick].VolumePerPiece, 1.0e-15);
	TestEqual(TEXT("Mass back to pieces"), D.Items[Brick].QuantityOfMass(D.Items[Brick].MassOf(7.0)), 7.0, 1.0e-12);
	const FAALot Lot = D.Items.MakeLot(Crushed, 40.0);
	TestTrue(TEXT("A made lot carries its item, quantity and the item's composition"), Lot.Item == Crushed && Lot.Quantity == 40.0 && Lot.Composition.Equals(D.Items[Crushed].Composition));
	TestTrue(TEXT("...and is a valid lot"), AALots::IsValid(Lot, D.Components.Num()));
	TestEqual(TEXT("A lot of an unknown item is nothing"), D.Items.MakeLot(9999, 5.0).Quantity, 0.0);

	// Lots of different items are never poured together.
	{
		FAALot A = D.Items.MakeLot(Charcoal, 10.0);
		const FAALot B = D.Items.MakeLot(Crushed, 10.0);
		FAALot Out = A;
		TestFalse(TEXT("Two lots of different items do not merge"), AALots::TryMerge(A, B, Out));
		TestTrue(TEXT("...and the target is left alone"), Out.Quantity == 10.0 && Out.Item == Charcoal);
		TestTrue(TEXT("Two lots of the same item merge"), AALots::TryMerge(A, D.Items.MakeLot(Charcoal, 5.0), Out) && Out.Quantity == 15.0 && Out.Item == Charcoal);
		FAALot Empty;
		TestTrue(TEXT("Nothing merged with a lot gives the lot, item and all"), AALots::TryMerge(Empty, B, Out) && Out.Item == Crushed && Out.Quantity == 10.0);
		const FAALot Taken = AALots::Split(A, 4.0);
		TestTrue(TEXT("A split-off part is the same item"), Taken.Item == Charcoal && Taken.Quantity == 4.0 && A.Quantity == 6.0);
	}

	// What the recipe table refuses.
	{
		const int32 NC = D.Components.Num();
		const int32 NI = D.Items.Num();
		const int32 NB = D.Buildings.Num();
		FAARecipe Good;
		Good.Name = TEXT("test");
		Good.Building = 0;
		Good.Inputs.Add(FAARecipeInput{ Crushed, 10.0 });
		Good.BatchSeconds = 10.0;
		FAARecipeOutput Output;
		Output.Item = Charcoal;
		Output.Amount = 10.0;
		Output.Share.bRest = true;
		Good.Outputs.Add(Output);
		{
			FAARecipeTable Table;
			TestEqual(TEXT("A plain recipe is taken"), Table.Add(Good, NC, NI, NB), 0);
			TestEqual(TEXT("The same name twice is refused"), Table.Add(Good, NC, NI, NB), -1);
		}
		const auto Refused = [&](const TCHAR* What, TFunctionRef<void(FAARecipe&)> Change)
		{
			FAARecipe Bad = Good;
			Change(Bad);
			FAARecipeTable Table;
			TestEqual(FString::Printf(TEXT("Refused: %s"), What), Table.Add(Bad, NC, NI, NB), -1);
		};
		Refused(TEXT("no taker of the rest"), [](FAARecipe& R) { R.Outputs[0].Share.bRest = false; });
		Refused(TEXT("two takers of the rest"), [](FAARecipe& R) { R.Vent.bRest = true; });
		Refused(TEXT("an unknown item"), [NI](FAARecipe& R) { R.Inputs[0].Item = NI; });
		Refused(TEXT("an unknown building"), [NB](FAARecipe& R) { R.Building = NB; });
		Refused(TEXT("no inputs"), [](FAARecipe& R) { R.Inputs.Reset(); });
		Refused(TEXT("an amount of zero"), [](FAARecipe& R) { R.Inputs[0].Amount = 0.0; });
		Refused(TEXT("a NaN amount"), [](FAARecipe& R) { R.Inputs[0].Amount = std::numeric_limits<double>::quiet_NaN(); });
		Refused(TEXT("a batch time of zero"), [](FAARecipe& R) { R.BatchSeconds = 0.0; });
		Refused(TEXT("a window upside down"), [](FAARecipe& R) { R.TMin = 500.0; R.TMax = 400.0; });
		Refused(TEXT("infinite heat"), [](FAARecipe& R) { R.HeatJoules = std::numeric_limits<double>::infinity(); });
		Refused(TEXT("a share above 1"), [](FAARecipe& R) { R.Vent.Takes.Add(FAACompositionPart{ 1, 1.5 }); });
		Refused(TEXT("shares of one component adding to more than 1"), [Charcoal](FAARecipe& R)
		{
			FAARecipeOutput Second;
			Second.Item = Charcoal;
			Second.Amount = 1.0;
			Second.Share.Takes.Add(FAACompositionPart{ 1, 0.7 });
			R.Outputs.Add(Second);
			R.Vent.Takes.Add(FAACompositionPart{ 1, 0.4 });
		});
		Refused(TEXT("defaults adding to more than 1"), [Charcoal](FAARecipe& R)
		{
			FAARecipeOutput Second;
			Second.Item = Charcoal;
			Second.Amount = 1.0;
			Second.Share.Default = 0.6;
			R.Outputs.Add(Second);
			R.Vent.Default = 0.6;
		});
		Refused(TEXT("a component outside the table"), [NC](FAARecipe& R) { R.Vent.Takes.Add(FAACompositionPart{ NC, 0.5 }); });
		Refused(TEXT("the same input item twice"), [Crushed](FAARecipe& R) { R.Inputs.Add(FAARecipeInput{ Crushed, 1.0 }); });
		Refused(TEXT("a reaction that makes mass"), [](FAARecipe& R)
		{
			FAARecipeReaction Reaction;
			Reaction.From.Add(FAACompositionPart{ 1, 1.0 });
			Reaction.To.Add(FAACompositionPart{ 6, 1.1 });
			R.Reactions.Add(Reaction);
		});
		Refused(TEXT("a reaction with an extent above 1"), [](FAARecipe& R)
		{
			FAARecipeReaction Reaction;
			Reaction.Extent = 1.5;
			Reaction.From.Add(FAACompositionPart{ 1, 1.0 });
			Reaction.To.Add(FAACompositionPart{ 6, 1.0 });
			R.Reactions.Add(Reaction);
		});

		FString Error;
		FAAItemTable BadItems;
		TestFalse(TEXT("An item with an unknown component is refused"), BadItems.LoadFromJsonString(
			TEXT("{ \"items\": [ { \"name\": \"x\", \"kind\": \"bulk\", \"bulk_density\": 100, \"specific_heat\": 900, \"composition\": { \"unobtainium\": 1 } } ] }"), D.Components, Error));
		TestFalse(TEXT("A part without a volume is refused"), BadItems.LoadFromJsonString(
			TEXT("{ \"items\": [ { \"name\": \"x\", \"kind\": \"part\", \"mass_per_piece\": 1, \"specific_heat\": 900, \"composition\": { \"iron\": 1 } } ] }"), D.Components, Error));
		TestFalse(TEXT("A bulk item with no density is refused"), BadItems.LoadFromJsonString(
			TEXT("{ \"items\": [ { \"name\": \"x\", \"kind\": \"bulk\", \"bulk_density\": 0, \"specific_heat\": 900, \"composition\": { \"iron\": 1 } } ] }"), D.Components, Error));
		FAARecipeTable BadRecipes;
		TestFalse(TEXT("A recipe for an unknown building is refused"), BadRecipes.LoadFromJsonString(
			TEXT("{ \"recipes\": [ { \"name\": \"x\", \"building\": \"castle\", \"batch_seconds\": 1, \"inputs\": [ { \"item\": \"clay\", \"amount\": 1 } ], \"outputs\": [ { \"item\": \"brick\", \"amount\": 1, \"rest\": true } ] } ] }"),
			D.Components, D.Items, D.Buildings, Error));
	}
	return true;
}

/**
 * Mass books close for every recipe.
 *
 * Part 1, one batch worked out directly (FAARecipeTable::RunBatch), with the items' own
 * compositions and with a lopsided one: for every component,
 *     in - used up by reactions + made by reactions = into outputs + vented,
 * the reactions make exactly the mass they use, and in = out + vented in total.
 * Part 2, five batches through a process machine, with fuel to burn if it has a hearth: what was offered
 * is in the machine, taken out, vented or burnt, and the vent's books per component add up.
 * Tolerances: 1e-12 of the batch for totals; 1e-9 of the batch per component (an output that
 * would be 100 % one component keeps a 1e-12 trace, which moves that much between two components).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProcessMassTest, "AASim.Process.MassBooksClose", AASimTests::Flags)
bool FAAProcessMassTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	const int32 NC = D.Components.Num();
	double WorstTotal = 0.0;
	double WorstComponent = 0.0;

	for (int32 RecipeIndex = 0; RecipeIndex < D.Recipes.Num(); ++RecipeIndex)
	{
		const FAARecipe& R = D.Recipes[RecipeIndex];
		for (int32 Variant = 0; Variant < 2; ++Variant)
		{
			TArray<FAALot> Inputs;
			for (const FAARecipeInput& Input : R.Inputs)
			{
				FAALot Lot = D.Items.MakeLot(Input.Item, Input.Amount);
				if (Variant == 1)
				{
					// Lopsided: the item's composition with a tenth of quartz and a little trace stirred in.
					TArray<FAACompositionPart> Amounts;
					Amounts.Append(Lot.Composition.Parts.GetData(), Lot.Composition.Parts.Num());
					Amounts.Add(FAACompositionPart{ D.Components.Find(TEXT("quartz")), 0.1 });
					Amounts.Add(FAACompositionPart{ FAAComposition::TraceComponent, 0.003 });
					Lot.Composition = FAAComposition::Make(Amounts);
				}
				Inputs.Add(Lot);
			}
			FAABatchResult Result;
			if (!TestTrue(FString::Printf(TEXT("%s: a batch runs"), *R.Name), FAARecipeTable::RunBatch(R, D.Items, Inputs, Result)))
			{
				continue;
			}
			const double Scale = Result.MassIn;
			const double TotalError = FMath::Abs(Result.MassIn - Result.MassOut - Result.MassVented) / Scale;
			WorstTotal = FMath::Max(WorstTotal, TotalError);
			TestTrue(FString::Printf(TEXT("%s: mass in = mass out + vented (%.6f = %.6f + %.6f kg)"), *R.Name, Result.MassIn, Result.MassOut, Result.MassVented), TotalError <= 1.0e-12);

			double Away = 0.0;
			double Into = 0.0;
			for (const FAACompositionPart& Part : Result.ReactedAway)
			{
				Away += Part.Fraction;
			}
			for (const FAACompositionPart& Part : Result.ReactedInto)
			{
				Into += Part.Fraction;
			}
			TestTrue(FString::Printf(TEXT("%s: reactions make the mass they use (%.9f against %.9f kg)"), *R.Name, Into, Away), FMath::Abs(Away - Into) <= 1.0e-12 * Scale);

			for (int32 Component = 0; Component < NC; ++Component)
			{
				double In = 0.0;
				for (const FAALot& Lot : Inputs)
				{
					In += ComponentMass(D.Items, Lot, Component);
				}
				double Out = 0.0;
				for (const FAALot& Lot : Result.Outputs)
				{
					Out += ComponentMass(D.Items, Lot, Component);
				}
				double Vented = 0.0;
				double Used = 0.0;
				double Made = 0.0;
				for (const FAACompositionPart& Part : Result.Vented)
				{
					Vented += Part.Component == Component ? Part.Fraction : 0.0;
				}
				for (const FAACompositionPart& Part : Result.ReactedAway)
				{
					Used += Part.Component == Component ? Part.Fraction : 0.0;
				}
				for (const FAACompositionPart& Part : Result.ReactedInto)
				{
					Made += Part.Component == Component ? Part.Fraction : 0.0;
				}
				const double Error = FMath::Abs(In - Used + Made - Out - Vented) / Scale;
				WorstComponent = FMath::Max(WorstComponent, Error);
				if (Error > 1.0e-9)
				{
					AddError(FString::Printf(TEXT("%s: the books of %s do not close: in %.9f - used %.9f + made %.9f = %.9f, but out %.9f + vented %.9f"),
						*R.Name, *D.Components[Component].Name, In, Used, Made, In - Used + Made, Out, Vented));
				}
				TestTrue(FString::Printf(TEXT("%s: nothing negative of %s"), *R.Name, *D.Components[Component].Name), Out >= 0.0 && Vented >= 0.0 && Used <= In + 1.0e-12 * Scale);
			}
			for (int32 Index = 0; Index < Result.Outputs.Num(); ++Index)
			{
				const FAALot& Lot = Result.Outputs[Index];
				TestTrue(FString::Printf(TEXT("%s: output %d is a valid lot of the right item"), *R.Name, Index), AALots::IsValid(Lot, NC) && Lot.Item == R.Outputs[Index].Item);
			}
			if (Variant == 0)
			{
				FString Line = FString::Printf(TEXT("%s: %.3f kg in ->"), *R.Name, Result.MassIn);
				for (int32 Index = 0; Index < Result.Outputs.Num(); ++Index)
				{
					const FAALot& Lot = Result.Outputs[Index];
					const FAAItem& Item = D.Items[Lot.Item];
					Line += FString::Printf(TEXT(" %.4f %s of %s (%.3f kg; nominal %.4g)%s"), Lot.Quantity, Item.Kind == EAAItemKind::Bulk ? TEXT("kg") : TEXT("pieces"),
						*Item.Name, Item.MassOf(Lot.Quantity), R.Outputs[Index].Amount, Index + 1 < Result.Outputs.Num() ? TEXT(",") : TEXT(""));
					// The nominal amount is what sizes the buffer: it should be near the truth.
					TestTrue(FString::Printf(TEXT("%s: the nominal amount of output %d is within 15 %% of what a batch of fresh items gives"), *R.Name, Index),
						FMath::Abs(Lot.Quantity - R.Outputs[Index].Amount) <= 0.15 * R.Outputs[Index].Amount);
				}
				Line += FString::Printf(TEXT("; %.3f kg vented; heat %.4g J per batch (%.0f W over %.0f s)"), Result.MassVented, R.HeatJoules, R.HeatJoules / R.BatchSeconds, R.BatchSeconds);
				AddInfo(Line);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("one batch, all recipes: worst total error %.2e of the batch, worst component error %.2e"), WorstTotal, WorstComponent));

	// Part 2: five batches through a machine, for every recipe.
	double WorstMachine = 0.0;
	for (int32 RecipeIndex = 0; RecipeIndex < D.Recipes.Num(); ++RecipeIndex)
	{
		const FAARecipe& R = D.Recipes[RecipeIndex];
		FAAHeatWorld Heat;
		D.InitHeat(Heat);
		FAAProcessSystem Processes;
		if (!TestTrue(TEXT("The process system takes the tables"), Processes.Init(D.Components, D.Items, D.Buildings, D.Recipes)))
		{
			return false;
		}
		const FAACellBox Box = PBox(4, 4, 4, 10, 10, 10);
		const int32 Machine = D.AddMachine(Processes, Heat, *R.Name, Box, FProcessData::WorkingTemperature(R));
		if (!TestTrue(FString::Printf(TEXT("%s: the machine is added"), *R.Name), Machine >= 0))
		{
			continue;
		}
		// Five batches of every input, offered as the machine takes them, and fuel on top for a hearth.
		TArray<FAALot> Supply;
		double Offered = 0.0;
		for (const FAARecipeInput& Input : R.Inputs)
		{
			Supply.Add(D.Items.MakeLot(Input.Item, 5.0 * Input.Amount));
			Offered += D.Items.MassOf(Supply.Last());
		}
		const bool bHearth = D.Buildings[R.Building].Fire.HasHearth();
		if (bHearth)
		{
			Supply.Add(D.Items.MakeLot(Processes.GetFuels(R.Building)[0], 600.0));
			Offered += 600.0;
		}
		double TakenOut = 0.0;
		double EnergyOffered = 0.0;
		for (const FAALot& Lot : Supply)
		{
			EnergyOffered += Lot.Energy;
		}
		double EnergyTakenOut = 0.0;
		const auto EnergyLeftInSupply = [&Supply]()
		{
			double Sum = 0.0;
			for (const FAALot& Lot : Supply)
			{
				Sum += Lot.Energy;
			}
			return Sum;
		};
		TArray<double> TakenByComponent;
		TakenByComponent.SetNumZeroed(NC);
		const float Dt = 5.0f;
		const int32 MaxSteps = static_cast<int32>(8.0 * R.BatchSeconds / Dt) + 10;  // count cap: 5 batches take 5 x batch time
		for (int32 Step = 0; Step < MaxSteps && Processes.GetMachine(Machine).Batches < 5; ++Step)
		{
			for (FAALot& Lot : Supply)
			{
				Processes.OfferInput(Machine, Lot);
			}
			Heat.Step(Dt);
			Processes.Step(Dt, Heat);
			for (int32 Index = 0; Index < R.Outputs.Num(); ++Index)
			{
				const FAALot Out = Processes.TakeOutput(Machine, Index, 1.0e9);
				TakenOut += D.Items.MassOf(Out);
				EnergyTakenOut += Out.Energy;
				for (int32 Component = 0; Component < NC; ++Component)
				{
					TakenByComponent[Component] += ComponentMass(D.Items, Out, Component);
				}
			}
		}
		const FAAProcessMachine& M = Processes.GetMachine(Machine);
		TestEqual(FString::Printf(TEXT("%s: five batches were made"), *R.Name), M.Batches, static_cast<int64>(5));
		double LeftInSupply = 0.0;
		for (const FAALot& Lot : Supply)
		{
			LeftInSupply += D.Items.MassOf(Lot);
		}
		const double Accounted = LeftInSupply + Processes.GetMassInBuffers() + TakenOut + Processes.GetMassVented() + Processes.GetMassBurnt();
		const double Error = FMath::Abs(Offered - Accounted) / Offered;
		WorstMachine = FMath::Max(WorstMachine, Error);
		TestTrue(FString::Printf(TEXT("%s: offered = left + in the machine + taken out + vented + burnt (%.6f against %.6f kg)"), *R.Name, Offered, Accounted), Error <= 1.0e-12);
		TestTrue(FString::Printf(TEXT("%s: the machine's own books agree with the system's"), *R.Name),
			M.MassIn == Processes.GetMassIn() && M.MassOut == Processes.GetMassOut() && M.MassVented == Processes.GetMassVented());
		TestTrue(FString::Printf(TEXT("%s: mass in = mass out + vented over five batches"), *R.Name),
			FMath::Abs(M.MassIn - M.MassOut - M.MassVented) <= 1.0e-12 * M.MassIn);
		double VentedSum = 0.0;
		for (int32 Component = 0; Component < NC; ++Component)
		{
			VentedSum += Processes.GetVented(Component);
		}
		TestTrue(FString::Printf(TEXT("%s: the vent's books per component add up to what was vented"), *R.Name), FMath::Abs(VentedSum - M.MassVented) <= 1.0e-12 * M.MassIn);
		// The recipe's heat, five times, went into the machine and into the heat world's books.
		TestTrue(FString::Printf(TEXT("%s: five batches gave five times the recipe's heat (%.6g against %.6g J)"), *R.Name, M.HeatJoules, 5.0 * R.HeatJoules),
			FMath::Abs(M.HeatJoules - 5.0 * R.HeatJoules) <= 1.0e-9 * FMath::Max(FMath::Abs(5.0 * R.HeatJoules), 1.0));
		// Since stage F the heat world also books what the lots brought in or carried off (hot charging).
		// With a hearth both go into that, and the heat world gets what passes the shell.
		const double IntoCells = bHearth ? M.ShellJoules : M.HeatJoules + M.LotHeatJoules;
		TestTrue(FString::Printf(TEXT("%s: and the heat world booked it, with the heat the lots brought, as energy from machines"), *R.Name),
			FMath::Abs(Heat.GetEnergyFromMachines() - IntoCells) <= 1.0e-9 * FMath::Max(FMath::Abs(M.HeatJoules) + FMath::Abs(M.LotHeatJoules), 1.0));
		TestTrue(FString::Printf(TEXT("%s: the hearth's books close (%.2e)"), *R.Name, HearthBooksError(M)), !bHearth || HearthBooksError(M) <= 1.0e-12);
		// A batch that gives more than the shell loses needs no fuel once the hearth is hot.
		const bool bNeedsFuel = bHearth && R.HeatJoules / R.BatchSeconds < 5000.0;
		TestTrue(FString::Printf(TEXT("%s: it burns only what it needs (%.0f J)"), *R.Name, M.FuelJoules), (M.FuelJoules > 0.0) == bNeedsFuel && (M.ShellJoules > 0.0) == bHearth);
		// Heat books of the lots: what was offered = what is left, in buffers and taken out, plus what went into the cells and up the vent.
		const double EnergyAccounted = EnergyLeftInSupply() + Processes.GetEnergyInBuffers() + EnergyTakenOut + M.LotHeatJoules + Processes.GetEnergyVented();
		TestTrue(FString::Printf(TEXT("%s: the lots' heat is accounted for (%.6g of %.6g J; %.6g J into the cells, %.6g J up the vent)"), *R.Name, EnergyAccounted, EnergyOffered, M.LotHeatJoules, Processes.GetEnergyVented()),
			FMath::Abs(EnergyAccounted - EnergyOffered) <= 1.0e-9 * EnergyOffered);
	}
	AddInfo(FString::Printf(TEXT("five batches through a machine, all recipes: worst error %.2e of what was offered"), WorstMachine));
	return true;
}

/**
 * A line of crusher, bloomery and press makes wrought iron from hematite ore and charcoal.
 *
 * Three machines in one heat world. Lots are carried from one machine's output to the next one's
 * input by hand each step (belts carry lots by volume from stage F). The furnace's hearth starts at
 * 1,450 K, and has charcoal to burn besides its batches.
 * Checked: bars come out; each step is purer in iron than the one before; every kilogram is
 * accounted for (1e-12 of what was supplied); and the iron in the products is exactly the iron
 * the reacted hematite holds (4 Fe per 2 Fe2O3 by mass, 1e-9).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProcessLineTest, "AASim.Process.LineMakesWroughtIron", AASimTests::Flags)
bool FAAProcessLineTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	FAAHeatWorld Heat;
	D.InitHeat(Heat);
	FAAProcessSystem Processes;
	if (!TestTrue(TEXT("The process system takes the tables"), Processes.Init(D.Components, D.Items, D.Buildings, D.Recipes)))
	{
		return false;
	}
	const int32 Crusher = D.AddMachine(Processes, Heat, TEXT("crushed_ore"), PBox(1, 1, 1, 3, 3, 3), 293.15f);
	const int32 Furnace = D.AddMachine(Processes, Heat, TEXT("iron_bloom"), PBox(5, 5, 5, 11, 11, 11), 1450.0f);
	const int32 Press = D.AddMachine(Processes, Heat, TEXT("wrought_iron"), PBox(13, 1, 1, 15, 3, 3), 293.15f);
	if (!TestTrue(TEXT("The three machines are added"), Crusher == 0 && Furnace == 1 && Press == 2))
	{
		return false;
	}
	const int32 Ore = D.Items.Find(TEXT("hematite_ore"));
	const int32 Charcoal = D.Items.Find(TEXT("charcoal"));
	const int32 Hematite = D.Components.Find(TEXT("hematite"));
	const int32 Iron = D.Components.Find(TEXT("iron"));
	FAALot OreSupply = D.Items.MakeLot(Ore, 200.0);
	FAALot CharcoalSupply = D.Items.MakeLot(Charcoal, 160.0);  // 100 for five batches, the rest to burn
	const double Supplied = 360.0;
	const double HematiteSupplied = ComponentMass(D.Items, OreSupply, Hematite);

	FAALot Bars;      // collected from the press
	FAALot Slag;      // collected from the furnace and the press
	FAALot Carried;   // in hand between machines (what a machine did not take this step)
	TArray<FAALot> InHand;
	double BloomIron = 0.0;  // iron fraction of the blooms, as they left the furnace
	const float Dt = 1.0f;
	int32 FirstBarStep = -1;
	bool bInWindow = true;
	const int32 Steps = 1700;  // count cap: 5 furnace batches of 240 s, then pressing
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		Processes.OfferInput(Crusher, OreSupply);
		Processes.OfferInput(Furnace, CharcoalSupply);
		// Carry: crusher -> furnace, furnace -> press. What is not taken stays in hand for the next step.
		InHand.Add(Processes.TakeOutput(Crusher, 0, 1.0e9));
		InHand.Add(Processes.TakeOutput(Furnace, 0, 1.0e9));
		for (FAALot& Lot : InHand)
		{
			if (Lot.Quantity > 0.0)
			{
				if (Lot.Item == D.Items.Find(TEXT("iron_bloom")))
				{
					BloomIron = Lot.Composition.GetFraction(Iron);
				}
				Processes.OfferInput(Furnace, Lot);
				Processes.OfferInput(Press, Lot);
			}
		}
		InHand.RemoveAll([](const FAALot& Lot) { return !(Lot.Quantity > 0.0); });
		Heat.Step(Dt);
		Processes.Step(Dt, Heat);
		AALots::TryMerge(Bars, Processes.TakeOutput(Press, 0, 1.0e9), Bars);
		AALots::TryMerge(Slag, Processes.TakeOutput(Furnace, 1, 1.0e9), Slag);
		AALots::TryMerge(Slag, Processes.TakeOutput(Press, 1, 1.0e9), Slag);
		if (FirstBarStep < 0 && Bars.Quantity > 0.0)
		{
			FirstBarStep = Step;
		}
		const FAAProcessMachine& Working = Processes.GetMachine(Furnace);
		const double Hearth = Processes.GetHearthKelvin(Furnace);
		bInWindow &= Working.State != EAAProcessState::Running || (Hearth >= D.Recipes[Working.Recipe].TMin && Hearth <= D.Recipes[Working.Recipe].TMax);
	}

	const FAAProcessMachine& F = Processes.GetMachine(Furnace);
	const FAAProcessMachine& P = Processes.GetMachine(Press);
	const double BarMass = D.Items.MassOf(Bars);
	const double BarIron = Bars.Composition.GetFraction(Iron);
	AddInfo(FString::Printf(TEXT("from 200 kg of ore and 100 kg of charcoal (and %.2f kg burnt): crusher %lld batches, furnace %lld, press %lld; %.3f bars (%.2f kg) at %.2f %% iron, first after %d s; blooms were %.2f %% iron; %.2f kg of slag; %.2f kg vented; furnace at %.1f K"),
		Processes.GetMassBurnt(), Processes.GetMachine(Crusher).Batches, F.Batches, P.Batches, Bars.Quantity, BarMass, 100.0 * BarIron, FirstBarStep, 100.0 * BloomIron,
		Slag.Quantity, Processes.GetMassVented(), Processes.GetHearthKelvin(Furnace)));
	TestEqual(TEXT("The crusher crushed all the ore"), Processes.GetMachine(Crusher).Batches, static_cast<int64>(4));
	TestEqual(TEXT("The furnace made five batches"), F.Batches, static_cast<int64>(5));
	TestTrue(TEXT("The press pressed at least four blooms"), P.Batches >= 4);
	TestTrue(TEXT("Wrought iron bars came out"), Bars.Quantity > 5.0 && Bars.Item == D.Items.Find(TEXT("wrought_iron_bar")));
	TestTrue(TEXT("The ore holds no iron metal, the bloom mostly iron"), D.Items[Ore].Composition.GetFraction(Iron) == 0.0 && BloomIron > 0.8);
	TestTrue(FString::Printf(TEXT("Pressing is a purity step: bars %.4f iron against blooms %.4f"), BarIron, BloomIron), BarIron > BloomIron + 0.02);
	TestTrue(TEXT("The furnace's hearth was in its window whenever it worked"), bInWindow);

	// Every kilogram.
	double InHandMass = 0.0;
	for (const FAALot& Lot : InHand)
	{
		InHandMass += D.Items.MassOf(Lot);
	}
	const double Accounted = D.Items.MassOf(OreSupply) + D.Items.MassOf(CharcoalSupply) + InHandMass + Processes.GetMassInBuffers() +
		BarMass + D.Items.MassOf(Slag) + Processes.GetMassVented() + Processes.GetMassBurnt();
	TestTrue(FString::Printf(TEXT("Every kilogram is accounted for (%.9f of %.9f kg)"), Accounted, Supplied), FMath::Abs(Accounted - Supplied) <= 1.0e-12 * Supplied);

	// Iron: what the reacted hematite holds, and nothing else.
	double HematiteLeft = ComponentMass(D.Items, OreSupply, Hematite) + ComponentMass(D.Items, Bars, Hematite) + ComponentMass(D.Items, Slag, Hematite);
	double IronFound = ComponentMass(D.Items, Bars, Iron) + ComponentMass(D.Items, Slag, Iron);
	for (const FAALot& Lot : InHand)
	{
		HematiteLeft += ComponentMass(D.Items, Lot, Hematite);
		IronFound += ComponentMass(D.Items, Lot, Iron);
	}
	for (int32 Machine = 0; Machine < Processes.NumMachines(); ++Machine)
	{
		for (const FAALot& Lot : Processes.GetMachine(Machine).Inputs)
		{
			HematiteLeft += ComponentMass(D.Items, Lot, Hematite);
			IronFound += ComponentMass(D.Items, Lot, Iron);
		}
		for (const FAALot& Lot : Processes.GetMachine(Machine).Outputs)
		{
			HematiteLeft += ComponentMass(D.Items, Lot, Hematite);
			IronFound += ComponentMass(D.Items, Lot, Iron);
		}
	}
	const double IronExpected = (HematiteSupplied - HematiteLeft) * (4.0 * 55.845) / (2.0 * (2.0 * 55.845 + 3.0 * 15.999));
	AddInfo(FString::Printf(TEXT("hematite: %.4f kg supplied, %.4f kg left unreacted; iron found %.6f kg, expected from the reaction %.6f kg"),
		HematiteSupplied, HematiteLeft, IronFound, IronExpected));
	TestTrue(TEXT("The iron is what the reacted hematite holds"), FMath::Abs(IronFound - IronExpected) <= 1.0e-6 * IronExpected);
	return true;
}

/**
 * A cold machine runs slower; outside its window a machine stops; and the other reasons a
 * machine waits (no input, no fuel, output full, frozen, switched off).
 *
 * Tolerances: a batch is done when the seconds that passed, each counted at the speed the press had
 * in it, add up to the batch time, within one step of 1 s.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProcessStatesTest, "AASim.Process.ColdSlowsWindowStops", AASimTests::Flags)
bool FAAProcessStatesTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	const float Dt = 1.0f;

	// ---- Cold: three presses making plate and rod, warm, halfway down the cold band, and frozen. ----
	{
		FAAHeatWorld Heat;
		D.InitHeat(Heat);
		FAAProcessSystem Processes;
		Processes.Init(D.Components, D.Items, D.Buildings, D.Recipes);
		const FAAMachineThresholds& T = D.Buildings[D.Buildings.Find(TEXT("press"))].Thresholds;
		const float Halfway = 0.5f * (T.TCold + T.TFreeze);
		const int32 Warm = D.AddMachine(Processes, Heat, TEXT("iron_plate_and_rod"), PBox(1, 1, 1, 5, 5, 5), 293.15f);
		const int32 Cold = D.AddMachine(Processes, Heat, TEXT("iron_plate_and_rod"), PBox(8, 1, 1, 12, 5, 5), Halfway);
		const int32 Frozen = D.AddMachine(Processes, Heat, TEXT("iron_plate_and_rod"), PBox(1, 8, 1, 5, 12, 5), T.TFreeze - 5.0f);
		const FAARecipe& R = D.Recipes[D.Recipes.Find(TEXT("iron_plate_and_rod"))];
		const int32 Bar = D.Items.Find(TEXT("wrought_iron_bar"));
		for (const int32 Machine : { Warm, Cold, Frozen })
		{
			FAALot Bars = D.Items.MakeLot(Bar, 2.0);
			TestEqual(TEXT("The press takes two bars"), Processes.OfferInput(Machine, Bars), 2.0);
		}
		int32 DoneAt[3] = { -1, -1, -1 };
		double Worked[3] = { 0.0, 0.0, 0.0 };  // seconds x speed until the first batch was done
		float ColdSpeed = 0.0f;
		const int32 Steps = FMath::CeilToInt32(5.0 * R.BatchSeconds);  // enough for two batches at half speed
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			Heat.Step(Dt);
			Processes.Step(Dt, Heat);
			if (Step == 5)
			{
				ColdSpeed = Heat.GetMachine(Processes.GetMachine(Cold).HeatMachine).Speed;
			}
			for (const int32 Machine : { Warm, Cold, Frozen })
			{
				if (DoneAt[Machine] < 0)
				{
					Worked[Machine] += Dt * Processes.GetMachine(Machine).Speed;
					DoneAt[Machine] = Processes.GetMachine(Machine).Batches >= 1 ? Step : -1;
				}
			}
		}
		AddInfo(FString::Printf(TEXT("plate and rod (batch time %.0f s): warm press done after %d s; press at %.2f K (speed %.3f) after %d s; press at %.2f K: %s"),
			R.BatchSeconds, DoneAt[Warm], Halfway, ColdSpeed, DoneAt[Cold], T.TFreeze - 5.0f, DoneAt[Frozen] < 0 ? TEXT("never") : TEXT("done")));
		TestTrue(TEXT("The cold press runs at about half speed"), ColdSpeed > 0.45f && ColdSpeed < 0.56f);
		// The heat world steps first, so a machine reads its temperature before its first process step.
		TestTrue(FString::Printf(TEXT("The warm press takes the batch time (%d s)"), DoneAt[Warm]), FMath::Abs(DoneAt[Warm] - R.BatchSeconds) <= 2.0);
		TestTrue(FString::Printf(TEXT("The cold press takes batch time / speed (%d s, which at its speed are %.1f s of work, for a batch of %.0f s)"), DoneAt[Cold], Worked[Cold], R.BatchSeconds),
			Worked[Cold] >= R.BatchSeconds * (1.0 - 1.0e-6) && Worked[Cold] <= R.BatchSeconds + Dt);
		TestTrue(TEXT("The cold press is slower than the warm one"), DoneAt[Cold] > DoneAt[Warm] + 10);
		TestEqual(TEXT("The frozen press makes nothing"), Processes.GetMachine(Frozen).Batches, static_cast<int64>(0));
		TestEqual(TEXT("...its state says it is stopped"), Processes.GetMachine(Frozen).State, EAAProcessState::Stopped);
		TestEqual(TEXT("...and it made no progress"), Processes.GetMachine(Frozen).Progress, 0.0);
		TestEqual(TEXT("Both running presses finished their two batches"), Processes.GetMachine(Warm).Batches + Processes.GetMachine(Cold).Batches, static_cast<int64>(4));
		TestEqual(TEXT("...and now wait for input"), Processes.GetMachine(Warm).State, EAAProcessState::WaitingForInput);
		const FAALot Plates = Processes.TakeOutput(Warm, 0, 1.0e9);
		const FAALot Rods = Processes.TakeOutput(Warm, 1, 1.0e9);
		TestEqual(TEXT("Two bars made two plates"), Plates.Quantity, 2.0, 1.0e-9);
		TestEqual(TEXT("...and ten rods"), Rods.Quantity, 10.0, 1.0e-9);
		TestTrue(TEXT("The outputs are plate and rod"), Plates.Item == D.Items.Find(TEXT("iron_plate")) && Rods.Item == D.Items.Find(TEXT("iron_rod")));
	}

	// ---- Window: a kiln that burns bricks, below, inside and above their window. Its hearth decides, not its body. ----
	{
		FAAHeatWorld Heat;
		D.InitHeat(Heat);
		FAAProcessSystem Processes;
		Processes.Init(D.Components, D.Items, D.Buildings, D.Recipes);
		const FAARecipe& R = D.Recipes[D.Recipes.Find(TEXT("bricks"))];
		const FAACellBox Box = PBox(4, 4, 4, 10, 10, 10);
		const int32 Kiln = D.AddMachine(Processes, Heat, TEXT("bricks"), Box, 300.0f);
		const int32 Timber = D.Items.Find(TEXT("timber"));
		FAALot Clay = D.Items.MakeLot(D.Items.Find(TEXT("clay")), 2000.0);
		FAALot Fuel;
		const auto Run = [&](int32 Steps)
		{
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				Processes.OfferInput(Kiln, Clay);
				Processes.OfferInput(Kiln, Fuel);
				Heat.Step(Dt);
				Processes.Step(Dt, Heat);
			}
		};
		const auto K = [&]() -> const FAAProcessMachine& { return Processes.GetMachine(Kiln); };

		// Something it neither uses nor burns is not taken.
		FAALot Wrong = D.Items.MakeLot(D.Items.Find(TEXT("hematite_ore")), 10.0);
		TestEqual(TEXT("The kiln does not take ore for bricks"), Processes.OfferInput(Kiln, Wrong), 0.0);
		TestEqual(TEXT("...and the ore is still in hand"), Wrong.Quantity, 10.0);

		Run(100);
		TestEqual(TEXT("Below its window (300 K) and with nothing to burn the kiln stands still: no fuel"), K().State, EAAProcessState::NoFuel);
		TestEqual(TEXT("...it says what it would burn first"), K().WaitsFor, Timber);
		TestEqual(TEXT("...no progress"), K().Progress, 0.0);
		TestEqual(TEXT("...no heat"), K().HeatJoules, 0.0);
		TestTrue(TEXT("...no batch in hand"), K().Batch.Num() == 0);
		TestEqual(TEXT("Its input buffer is full: four batches"), K().Inputs[0].Quantity, 4.0 * R.Inputs[0].Amount);

		// A hot body does not help: it is the hearth that counts.
		Heat.SetTemperature(Box, 1300.0f);
		Run(1);
		TestTrue(TEXT("A body at 1,300 K does not make bricks in a cold hearth"), K().Progress == 0.0 && K().State == EAAProcessState::NoFuel && Processes.GetHearthKelvin(Kiln) < 400.0);
		Heat.SetTemperature(Box, 293.15f);

		Fuel = D.Items.MakeLot(Timber, 5000.0);
		Run(5);
		TestEqual(TEXT("With timber it is heating up"), K().State, EAAProcessState::HeatingUp);
		TestTrue(TEXT("...without making anything yet"), K().Progress == 0.0 && Processes.GetHearthKelvin(Kiln) < R.TMin && Processes.GetHearthKelvin(Kiln) > 330.0);
		Processes.SetHearthKelvin(Kiln, 0.5 * (R.TMin + R.TMax));
		Run(60);
		TestEqual(TEXT("Inside its window it runs"), K().State, EAAProcessState::Running);
		const double ProgressInside = K().Progress;
		TestEqual(TEXT("...at batch speed: 60 s of 300 s"), ProgressInside, 60.0 / R.BatchSeconds, 1.0e-9);
		TestEqual(TEXT("...taking the recipe's heat in step with progress"), K().HeatJoules, R.HeatJoules * ProgressInside, 1.0e-6 * FMath::Abs(R.HeatJoules));

		Processes.SetHearthKelvin(Kiln, 3000.0);
		Run(20);
		TestEqual(TEXT("Above its window it is stopped: outside window"), K().State, EAAProcessState::OutsideWindow);
		TestTrue(TEXT("...with the batch in hand kept, not lost"), K().Progress == ProgressInside && K().Batch.Num() == 1);
		TestEqual(TEXT("...and no batch finished"), K().Batches, static_cast<int64>(0));
		TestEqual(TEXT("...taking no more heat"), K().HeatJoules, R.HeatJoules * ProgressInside, 1.0e-6 * FMath::Abs(R.HeatJoules));
		TestTrue(TEXT("...and burning nothing: the hearth cools through the shell"), K().FireWatts == 0.0 && Processes.GetHearthKelvin(Kiln) < 3000.0 && Processes.GetHearthKelvin(Kiln) > R.TMax);
		Run(80);
		TestEqual(TEXT("Once it has cooled into the window it goes on"), K().State, EAAProcessState::Running);
		Run(300);
		TestEqual(TEXT("...and finishes the batch it had in hand"), K().Batches, static_cast<int64>(1));
	}

	// ---- Output full, no input, switched off: a charcoal kiln. ----
	{
		FAAHeatWorld Heat;
		D.InitHeat(Heat);
		FAAProcessSystem Processes;
		Processes.Init(D.Components, D.Items, D.Buildings, D.Recipes);
		const FAARecipe& R = D.Recipes[D.Recipes.Find(TEXT("charcoal"))];
		const int32 Kiln = D.AddMachine(Processes, Heat, TEXT("charcoal"), PBox(4, 4, 4, 10, 10, 10), 773.15f);
		const int32 Timber = D.Items.Find(TEXT("timber"));
		FAALot Supply = D.Items.MakeLot(Timber, 2000.0);
		const auto Run = [&](int32 Steps)
		{
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				Processes.OfferInput(Kiln, Supply);
				Heat.Step(Dt);
				Processes.Step(Dt, Heat);
			}
		};
		const auto K = [&]() -> const FAAProcessMachine& { return Processes.GetMachine(Kiln); };
		Run(1);
		TestEqual(TEXT("Timber goes to the fire first, then into the buffer: four batches less the one in hand"), K().Inputs[0].Quantity, 3.0 * R.Inputs[0].Amount);
		TestEqual(TEXT("...the fire takes ten minutes' worth"), Processes.GetFuel(Kiln, Timber) + Processes.GetBurntKg(Kiln, Timber), 600.0 * 50000.0 / D.Items[Timber].FuelHeat, 1.0e-6);

		// Output full: nothing is taken out. The buffer holds four nominal batches.
		Run(700);
		TestEqual(TEXT("With nothing taken out, the kiln stops when the output buffer is full"), K().State, EAAProcessState::OutputFull);
		const int64 BatchesWhenFull = K().Batches;
		TestTrue(TEXT("...after four batches"), BatchesWhenFull == 4);
		TestEqual(TEXT("...with the fifth batch finished but held"), K().Progress, 1.0);
		const double HeatWhenFull = K().HeatJoules;
		Run(100);
		TestEqual(TEXT("...and waits, making nothing"), K().Batches, BatchesWhenFull);
		TestEqual(TEXT("...and no heat"), K().HeatJoules, HeatWhenFull);
		const FAALot Charcoal = Processes.TakeOutput(Kiln, 0, 1.0e9);
		TestTrue(TEXT("The charcoal is mostly carbon"), Charcoal.Item == D.Items.Find(TEXT("charcoal")) && Charcoal.Composition.GetFraction(D.Components.Find(TEXT("carbon"))) > 0.9);
		Run(2);
		TestEqual(TEXT("With the output taken, the held batch comes out"), K().Batches, BatchesWhenFull + 1);

		// No input: the supply runs out.
		Supply = FAALot();
		for (int32 Step = 0; Step < 700; ++Step)
		{
			Heat.Step(Dt);
			Processes.Step(Dt, Heat);
			Processes.TakeOutput(Kiln, 0, 1.0e9);
		}
		TestEqual(TEXT("With no timber left the kiln waits for input"), K().State, EAAProcessState::WaitingForInput);
		TestEqual(TEXT("...for timber"), K().WaitsFor, Timber);
		TestEqual(TEXT("...its input buffer empty"), K().Inputs[0].Quantity, 0.0);
		TestTrue(TEXT("...its fire out, though there is timber in the firebox"), K().FireWatts == 0.0 && Processes.GetFuel(Kiln, Timber) > 0.0);

		// Switched off.
		FAALot More = D.Items.MakeLot(Timber, 300.0);
		Processes.OfferInput(Kiln, More);
		TestTrue(TEXT("It can be switched off"), Processes.SetMachineOn(Heat, Kiln, false) && !Processes.IsMachineOn(Heat, Kiln));
		Run(20);
		TestEqual(TEXT("A machine that is switched off is stopped"), K().State, EAAProcessState::Stopped);
		TestTrue(TEXT("...and its fire is out, whatever there is to do"), K().FireWatts == 0.0 && K().Batch.Num() == 0 && K().Inputs[0].Quantity > 0.0);
		TestTrue(TEXT("...and on again"), Processes.SetMachineOn(Heat, Kiln, true) && Processes.IsMachineOn(Heat, Kiln));
		Run(1);
		TestTrue(TEXT("...it burns"), K().FireWatts > 0.0);
	}
	return true;
}

/**
 * A world with process machines saves and loads, and the loaded world runs on bit for bit.
 * Tolerances: none.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProcessSaveTest, "AASim.Process.SaveLoad", AASimTests::Flags)
bool FAAProcessSaveTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	FAASimWorld World;
	D.InitHeat(World.Heat);
	if (!TestTrue(TEXT("The process system takes the tables"), World.Processes.Init(D.Components, D.Items, D.Buildings, D.Recipes)))
	{
		return false;
	}
	const uint64 EmptyHash = World.ComputeStateHash();
	const int32 Crusher = D.AddMachine(World.Processes, World.Heat, TEXT("crushed_ore"), PBox(1, 1, 1, 3, 3, 3), 293.15f);
	const int32 Furnace = D.AddMachine(World.Processes, World.Heat, TEXT("iron_bloom"), PBox(5, 5, 5, 11, 11, 11), 1450.0f);
	TestTrue(TEXT("Machines are added"), Crusher == 0 && Furnace == 1);
	TestTrue(TEXT("Adding machines changes the world hash"), World.ComputeStateHash() != EmptyHash);
	FAALot Ore = D.Items.MakeLot(D.Items.Find(TEXT("hematite_ore")), 150.0);
	FAALot Charcoal = D.Items.MakeLot(D.Items.Find(TEXT("charcoal")), 120.0);  // 60 for its batches, the rest to burn
	const auto Drive = [&](FAASimWorld& W, FAALot& OreLot, FAALot& CharcoalLot, int32 Steps)
	{
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			W.Processes.OfferInput(Crusher, OreLot);
			W.Processes.OfferInput(Furnace, CharcoalLot);
			FAALot Crushed = W.Processes.TakeOutput(Crusher, 0, 40.0);
			W.Processes.OfferInput(Furnace, Crushed);
			if (!W.Step(1.0f))
			{
				return false;
			}
		}
		return true;
	};
	TestTrue(TEXT("The world steps"), Drive(World, Ore, Charcoal, 300));
	TestTrue(TEXT("The furnace is in the middle of a batch"), World.Processes.GetMachine(Furnace).Progress > 0.0 && World.Processes.GetMachine(Furnace).Batches >= 1);

	TArray<uint8> Bytes;
	TestTrue(TEXT("Saves"), World.Save(Bytes));
	FAASimWorld Loaded;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("Loads (%s)"), *Error), Loaded.Load(Bytes, Error)))
	{
		return false;
	}
	TestEqual(TEXT("The loaded world hashes the same"), Loaded.ComputeStateHash(), World.ComputeStateHash());
	TestEqual(TEXT("It has the machines"), Loaded.Processes.NumMachines(), 2);
	TestEqual(TEXT("...and the tables"), Loaded.Processes.GetRecipes().Num(), D.Recipes.Num());
	TestEqual(TEXT("...and the batch in hand"), Loaded.Processes.GetMachine(Furnace).Progress, World.Processes.GetMachine(Furnace).Progress);
	FAALot OreB = Ore;
	FAALot CharcoalB = Charcoal;
	TestTrue(TEXT("Both run on"), Drive(World, Ore, Charcoal, 400) && Drive(Loaded, OreB, CharcoalB, 400));
	TestEqual(TEXT("After 400 more steps both are bit for bit the same"), Loaded.ComputeStateHash(), World.ComputeStateHash());
	TestTrue(TEXT("...and made more blooms meanwhile"), Loaded.Processes.GetMachine(Furnace).Batches >= 2);

	// A second save of the loaded world is byte for byte the first world's save at the same moment.
	TArray<uint8> BytesA;
	TArray<uint8> BytesB;
	World.Save(BytesA);
	Loaded.Save(BytesB);
	TestTrue(TEXT("Both save to the same bytes"), BytesA == BytesB);

	// The process system on its own: a save that points a machine at a heat machine that is not there is refused.
	{
		TArray<uint8> Alone;
		{
			FMemoryWriter Writer(Alone);
			TestTrue(TEXT("The process system saves alone"), World.Processes.Serialize(Writer, World.Heat.NumMachines()));
		}
		FAAProcessSystem Refusing;
		FMemoryReader Reader(Alone);
		TestFalse(TEXT("Loading it against a heat world with one machine fewer is refused"), Refusing.Serialize(Reader, World.Heat.NumMachines() - 1));
		TestTrue(TEXT("...and the system is left empty"), !Refusing.IsInitialized() && Refusing.NumMachines() == 0);
		FAAProcessSystem Taking;
		FMemoryReader Reader2(Alone);
		TestTrue(TEXT("Against the right heat world it loads"), Taking.Serialize(Reader2, World.Heat.NumMachines()));
		TestEqual(TEXT("...and hashes the same"), Taking.ComputeStateHash(), World.Processes.ComputeStateHash());
		for (const int32 Cut : { 1, 9, 100, Alone.Num() / 2 })
		{
			TArray<uint8> Short = Alone;
			Short.SetNum(Alone.Num() - Cut);
			FMemoryReader Reader3(Short);
			FAAProcessSystem Cutting;
			TestFalse(FString::Printf(TEXT("A save cut short by %d bytes is refused"), Cut), Cutting.Serialize(Reader3, World.Heat.NumMachines()));
		}
	}
	return true;
}

/**
 * What the machines without a fire give off at full speed, in real watts: crusher 5 kW, press 8 kW
 * whatever it presses, assembler 2 kW (the lead's decision of 25 December 2026, for table 4 of spec 004).
 * One batch of each, from goods as warm as the machine. Tolerance: 1e-6 relative.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProcessWorkingHeatTest, "AASim.Process.WorkingHeat", AASimTests::Flags)
bool FAAProcessWorkingHeatTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	struct FCase
	{
		const TCHAR* Recipe;
		const TCHAR* Building;
		double Watts;
		FIntVector Size;  // cells, as the machines of the game are
	};
	const FCase Cases[] = { { TEXT("crushed_ore"), TEXT("crusher"), 5000.0, FIntVector(2, 3, 2) }, { TEXT("wrought_iron"), TEXT("press"), 8000.0, FIntVector(2, 2, 3) },
		{ TEXT("iron_plate_and_rod"), TEXT("press"), 8000.0, FIntVector(2, 2, 3) }, { TEXT("copper_wire"), TEXT("press"), 8000.0, FIntVector(2, 2, 3) },
		{ TEXT("frame"), TEXT("assembler"), 2000.0, FIntVector(3, 3, 2) }, { TEXT("coil"), TEXT("assembler"), 2000.0, FIntVector(3, 3, 2) } };
	for (const FCase& Case : Cases)
	{
		const FAARecipe& R = D.Recipes[D.Recipes.Find(Case.Recipe)];
		TestEqual(FString::Printf(TEXT("%s is made in the %s"), Case.Recipe, Case.Building), D.Buildings[R.Building].Name, FString(Case.Building));
		FAASimWorld World;
		D.InitHeat(World.Heat);
		World.Processes.Init(D.Components, D.Items, D.Buildings, D.Recipes);
		const FAACellBox Box(FIntVector(0, 0, 0), Case.Size);
		const int32 Machine = D.AddMachine(World.Processes, World.Heat, Case.Recipe, Box, 290.0f);
		if (!TestTrue(FString::Printf(TEXT("%s: the machine is added"), Case.Recipe), Machine >= 0))
		{
			return false;
		}
		for (const FAARecipeInput& Input : R.Inputs)
		{
			FAALot Lot = D.Items.MakeLot(Input.Item, Input.Amount, 290.0);
			World.Processes.OfferInput(Machine, Lot);
		}
		const FAAProcessMachine& M = World.Processes.GetMachine(Machine);
		const double Start = World.Heat.GetTotalEnergy();
		int32 Seconds = 0;
		bool bFullSpeed = true;
		double Lowest = 1.0e9;
		double Highest = 0.0;
		while (M.Batches == 0 && Seconds < 1000)
		{
			World.Step(1.0f);
			++Seconds;
			bFullSpeed &= M.Speed == 1.0 && (M.State == EAAProcessState::Running || M.Batches == 1);
			if (M.Batches == 0)
			{
				Lowest = FMath::Min(Lowest, M.BodyWatts);
				Highest = FMath::Max(Highest, M.BodyWatts);
			}
		}
		TestTrue(FString::Printf(TEXT("%s: one batch at full speed takes its %.0f s"), Case.Recipe, R.BatchSeconds), bFullSpeed && Seconds == FMath::RoundToInt32(R.BatchSeconds));
		TestTrue(FString::Printf(TEXT("%s: %.0f W all the time (%.3f to %.3f)"), Case.Recipe, Case.Watts, Lowest, Highest), FMath::Abs(Lowest - Case.Watts) <= 1.0e-6 * Case.Watts && FMath::Abs(Highest - Case.Watts) <= 1.0e-6 * Case.Watts);
		const double Mean = (World.Heat.GetTotalEnergy() - Start - M.LotHeatJoules) / R.BatchSeconds;
		TestTrue(FString::Printf(TEXT("%s: and that is what its cells took over the batch (%.3f W)"), Case.Recipe, Mean), FMath::Abs(Mean - Case.Watts) <= 1.0e-6 * Case.Watts);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
