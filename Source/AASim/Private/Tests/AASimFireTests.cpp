#include "AASimProcess.h"
#include "AASimProcessTestCommon.h"
#include "AASimWorld.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, A5: fires. Stoves, hearths, flues and fuel.

namespace
{
	using namespace AASimTests;

	constexpr double FireRoomKelvin = 283.15;  // the room of the spec's table: 10 C
}

/**
 * The table of A5: a bloomery and a kiln started cold in a room at 10 C, with all the goods they want.
 *
 * "Hot" is when the hearth reaches the lowest temperature of the recipe's window and work begins. What the
 * room gets and what is burnt are means over at least ten minutes of whole batches, when all has settled.
 * Tolerances: 10 % of the spec's rounded numbers, and 2 % of what an independent reference program for this
 * spec gives with goods that leave at the body's temperature. Where both say "nothing", 0.03 kg a minute: the heat that
 * cold goods take is booked in one lump at the end of a batch, and the bloomery's fire makes that good
 * with 90 g, where the reference spreads it over the batch and the flue has it to spare.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireTableTest, "AASim.Fire.TableOfTheSpec", AASimTests::Flags)
bool FAAFireTableTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	struct FRow
	{
		const TCHAR* Name;
		const TCHAR* Building;
		const TCHAR* Recipe;
		const TCHAR* Fuel;
		double Spec[4];       // hot after s, kg until then, kW into the room, kg a minute
		double Reference[4];
	};
	const FRow Rows[] = {
		{ TEXT("Bloomery"), TEXT("shaft_furnace"), TEXT("iron_bloom"), TEXT("charcoal"), { 72.0, 6.0, 19.0, 0.0 }, { 71.1, 5.97, 18.91, 0.0 } },
		{ TEXT("Kiln, bricks"), TEXT("kiln"), TEXT("bricks"), TEXT("timber"), { 34.0, 4.0, 17.0, 4.0 }, { 33.0, 3.96, 16.56, 4.00 } },
		{ TEXT("Kiln, quicklime"), TEXT("kiln"), TEXT("quicklime"), TEXT("timber"), { 34.0, 4.0, 17.0, 6.1 }, { 33.0, 3.96, 16.56, 6.14 } },
		{ TEXT("Kiln, charcoal"), TEXT("kiln"), TEXT("charcoal"), TEXT("timber"), { 9.0, 1.0, 8.0, 0.0 }, { 9.0, 1.08, 7.80, 0.0 } } };
	const TCHAR* Columns[] = { TEXT("hot after, s"), TEXT("fuel until then, kg"), TEXT("room gets, kW"), TEXT("burns, kg a minute") };
	const FSteadyRoom Room(D);
	const float Dt = 0.1f;
	for (const FRow& Row : Rows)
	{
		FAASimWorld World;
		if (!TestTrue(TEXT("The room is made"), Room.Init(World, FireRoomKelvin)))
		{
			return false;
		}
		FAAProcessSystem& P = World.Processes;
		const FAARecipe& R = D.Recipes[D.Recipes.Find(Row.Recipe)];
		const int32 Fuel = D.Items.Find(Row.Fuel);
		const int32 Store = P.AddStore();
		for (const FAARecipeInput& Input : R.Inputs)
		{
			FAALot Lot = D.Items.MakeLot(Input.Item, 40.0 * Input.Amount, FireRoomKelvin);
			P.Put(Store, Lot);
		}
		FAALot Wood = D.Items.MakeLot(Fuel, 2000.0, FireRoomKelvin);
		P.Put(Store, Wood);
		const int32 Machine = Room.AddMachine(World, Row.Building, 6, 6, Store);
		const int32 Recipe = D.Recipes.Find(Row.Recipe);
		if (!TestTrue(FString::Printf(TEXT("%s: the machine is there"), Row.Name), Machine >= 0 && P.SetRecipes(Machine, MakeArrayView(&Recipe, 1))))
		{
			return false;
		}
		const FAAProcessMachine& M = P.GetMachine(Machine);
		const FAACellBox Box = World.Heat.GetMachine(M.HeatMachine).Box;
		const double BodyCapacity = World.Heat.GetHeatCapacity(Box);

		double Measured[4] = { -1.0, -1.0, 0.0, 0.0 };
		double Worst = 0.0;
		double Time = 0.0;
		const auto Step = [&]()
		{
			World.Step(Dt);
			Time += Dt;
			Worst = FMath::Max(Worst, HearthBooksError(M));
		};
		bool bHeating = true;
		while (Measured[0] < 0.0 && Time < 300.0)
		{
			Step();
			if (P.GetHearthKelvin(Machine) >= R.TMin)
			{
				Measured[0] = Time;
				Measured[1] = P.GetBurntKg(Machine, Fuel);
			}
			else
			{
				bHeating &= M.State == EAAProcessState::HeatingUp && M.Progress == 0.0 && M.Batch.Num() == 0;
			}
		}
		TestTrue(FString::Printf(TEXT("%s: heating up until then, with no batch in hand"), Row.Name), bHeating);
		// Let it settle, then measure from the end of one batch to the end of another.
		while (Time < 1500.0)
		{
			Step();
		}
		const auto ToEndOfBatch = [&]()
		{
			const int64 Batches = M.Batches;
			for (int32 Count = 0; M.Batches == Batches && Count < 10000; ++Count)
			{
				Step();
			}
		};
		ToEndOfBatch();
		const double From = Time;
		const double ShellFrom = M.ShellJoules;
		const double FlueFrom = M.FlueJoules;
		const double BurntFrom = P.GetBurntKg(Machine, Fuel);
		const double BodyFrom = World.Heat.GetMeanTemperature(Box);
		double HearthSum = 0.0;
		double Lowest = 1.0e9;
		double Highest = 0.0;
		const int64 LastBatch = M.Batches + FMath::CeilToInt32(600.0 / R.BatchSeconds);
		while (M.Batches < LastBatch && Time < 6000.0)
		{
			Step();
			const double Kelvin = P.GetHearthKelvin(Machine);
			HearthSum += Kelvin * Dt;
			Lowest = FMath::Min(Lowest, Kelvin);
			Highest = FMath::Max(Highest, Kelvin);
		}
		const double Seconds = Time - From;
		const double BodyKelvin = World.Heat.GetMeanTemperature(Box);
		Measured[2] = (M.ShellJoules - ShellFrom - (BodyKelvin - BodyFrom) * BodyCapacity) / Seconds / 1000.0;
		Measured[3] = (P.GetBurntKg(Machine, Fuel) - BurntFrom) / Seconds * 60.0;

		AddInfo(FString::Printf(TEXT("A5 | %s | hot after %.1f s (spec %.0f, reference %.1f) | %.2f kg until then (%.0f, %.2f) | room gets %.2f kW (%.0f, %.2f) | burns %.2f kg a minute (%.1f, %.2f) | hearth %.0f C, body %.0f C, up the flue %.1f kW, books %.1e"),
			Row.Name, Measured[0], Row.Spec[0], Row.Reference[0], Measured[1], Row.Spec[1], Row.Reference[1], Measured[2], Row.Spec[2], Row.Reference[2], Measured[3], Row.Spec[3], Row.Reference[3],
			HearthSum / Seconds - 273.15, BodyKelvin - 273.15, (M.FlueJoules - FlueFrom) / Seconds / 1000.0, Worst));
		for (int32 Column = 0; Column < 4; ++Column)
		{
			TestTrue(FString::Printf(TEXT("%s, %s: %.2f is within 10 %% of the spec's %.1f"), Row.Name, Columns[Column], Measured[Column], Row.Spec[Column]),
				FMath::Abs(Measured[Column] - Row.Spec[Column]) <= FMath::Max(0.1 * Row.Spec[Column], 0.03));
			TestTrue(FString::Printf(TEXT("%s, %s: %.3f is within 2 %% of the reference's %.2f"), Row.Name, Columns[Column], Measured[Column], Row.Reference[Column]),
				FMath::Abs(Measured[Column] - Row.Reference[Column]) <= FMath::Max(0.02 * Row.Reference[Column], 0.03));
		}
		const double Aim = 0.5 * (R.TMin + R.TMax);
		TestTrue(FString::Printf(TEXT("%s: the hearth holds the middle of the window (%.1f K of %.1f)"), Row.Name, HearthSum / Seconds, Aim), FMath::Abs(HearthSum / Seconds - Aim) <= 2.0);
		TestTrue(FString::Printf(TEXT("%s: ...and is never far from it (%.0f to %.0f K)"), Row.Name, Lowest, Highest), Lowest >= Aim - 40.0 && Highest <= Aim + 40.0);
		TestTrue(FString::Printf(TEXT("%s: fuel heat in = body + flue + hearth + recipe, at every step (%.1e)"), Row.Name, Worst), Worst <= 1.0e-9);
	}
	return true;
}

/**
 * Timber goes first where there is some, then charcoal, then coal: a stove at a store.
 *
 * It burns 10 kW: a kilogram of timber (416,667 J on the game's clock) lasts 41.7 s, half a kilogram of
 * charcoal the same, a kilogram of coal 69.4 s.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireFuelsTest, "AASim.Fire.TimberFirst", AASimTests::Flags)
bool FAAFireFuelsTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	FAASimWorld World;
	D.InitHeat(World.Heat);
	FAAProcessSystem& P = World.Processes;
	P.Init(D.Components, D.Items, D.Buildings, D.Recipes);
	const int32 Timber = D.Items.Find(TEXT("timber"));
	const int32 Charcoal = D.Items.Find(TEXT("charcoal"));
	const int32 Coal = D.Items.Find(TEXT("coal"));
	const int32 Store = P.AddStore();
	const int32 Stove = P.AddMachine(World.Heat, D.Buildings.Find(TEXT("stove")), PBox(4, 4, 4, 5, 5, 5), D.BodyMaterial);
	if (!TestTrue(TEXT("The stove stands"), Stove >= 0 && P.LinkStore(Stove, Store)))
	{
		return false;
	}
	const FAAProcessMachine& S = P.GetMachine(Stove);
	const auto Put = [&](int32 Item, double Kilograms)
	{
		FAALot Lot = D.Items.MakeLot(Item, Kilograms);
		P.Put(Store, Lot);
	};
	const auto Burnt = [&](int32 Item) { return P.GetBurntKg(Stove, Item); };
	World.Step(0.1f);
	TestTrue(TEXT("With an empty store it has no fuel, and would like timber"), S.State == EAAProcessState::NoFuel && S.WaitsFor == Timber && S.FireWatts == 0.0);

	Put(Coal, 1.0);
	Put(Charcoal, 0.5);
	Put(Timber, 1.0);
	bool bInOrder = true;
	double Seconds = 0.0;
	double LastTimber = 0.0;
	double LastCharcoal = 0.0;
	while (Seconds < 200.0 && (Seconds == 0.0 || S.State == EAAProcessState::Running))
	{
		World.Step(0.1f);
		Seconds += 0.1;
		bInOrder &= Burnt(Charcoal) == 0.0 || FMath::Abs(Burnt(Timber) - 1.0) <= 1.0e-9;
		bInOrder &= Burnt(Coal) == 0.0 || FMath::Abs(Burnt(Charcoal) - 0.5) <= 1.0e-9;
		LastTimber = Burnt(Charcoal) == 0.0 ? Seconds : LastTimber;
		LastCharcoal = Burnt(Coal) == 0.0 ? Seconds : LastCharcoal;
	}
	const double Heat = 1.0 * D.Items[Timber].FuelHeat + 0.5 * D.Items[Charcoal].FuelHeat + 1.0 * D.Items[Coal].FuelHeat;
	TestTrue(TEXT("Timber, then charcoal, then coal: none before the one before it is used up"), bInOrder);
	TestTrue(FString::Printf(TEXT("The timber lasts %.1f s, the charcoal to %.1f, all of it %.1f"), LastTimber, LastCharcoal, Seconds),
		FMath::Abs(LastTimber - 41.67) <= 0.2 && FMath::Abs(LastCharcoal - 83.33) <= 0.2 && FMath::Abs(Seconds - Heat / 10000.0) <= 0.2);
	TestEqual(TEXT("Every joule of it went into the stove's own cells"), S.ShellJoules, Heat, 1.0e-9 * Heat);
	TestEqual(TEXT("...and is in the heat world's books"), World.Heat.GetEnergyFromMachines(), Heat, 1.0e-9 * Heat);
	TestTrue(TEXT("Then it is out of fuel"), S.State == EAAProcessState::NoFuel && S.WaitsFor == Timber);
	TestTrue(TEXT("The kilograms are in the books as smoke"), FMath::Abs(P.GetMassBurnt() - 2.5) <= 1.0e-9 && P.GetMassInStores() == 0.0 && P.GetMassInBuffers() == 0.0);
	TestEqual(TEXT("...by what they were made of"), P.GetSmoke(D.Components.Find(TEXT("coal"))), 0.9, 1.0e-9);

	// Timber that comes later goes before the coal that is already in the firebox.
	Put(Coal, 5.0);
	RunFor(World, 10.0);
	TestTrue(TEXT("Coal burns while there is nothing better"), S.State == EAAProcessState::Running && P.GetFuel(Stove, Coal) > 0.0);
	const double CoalBurnt = Burnt(Coal);
	Put(Timber, 1.0);
	RunFor(World, 30.0);
	TestTrue(TEXT("Timber that comes in between goes first"), Burnt(Coal) == CoalBurnt && Burnt(Timber) > 1.6);
	RunFor(World, 20.0);
	TestTrue(TEXT("...and then the coal goes on"), Burnt(Coal) > CoalBurnt && FMath::Abs(Burnt(Timber) - 2.0) <= 1.0e-9);

	// A bloomery burns charcoal only.
	const int32 Bloomery = P.AddMachine(World.Heat, D.Buildings.Find(TEXT("shaft_furnace")), PBox(8, 8, 8, 10, 10, 11), D.BodyMaterial);
	FAALot Wood = D.Items.MakeLot(Timber, 10.0);
	FAALot Lumps = D.Items.MakeLot(Coal, 10.0);
	FAALot Good = D.Items.MakeLot(Charcoal, 10.0);
	TestTrue(TEXT("A bloomery takes no timber and no coal, only charcoal"), P.OfferInput(Bloomery, Wood) == 0.0 && P.OfferInput(Bloomery, Lumps) == 0.0 && P.OfferInput(Bloomery, Good) == 10.0);
	return true;
}

/** A stove burns while it is on and has fuel, and only then: as much as it can, its flue's share up the flue, the rest into its own cells. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireStoveTest, "AASim.Fire.Stove", AASimTests::Flags)
bool FAAFireStoveTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	const int32 Heater = T.Add(World, T.Heater, {});  // 5 kW, a tenth up the flue
	const FAAProcessMachine& H = P.GetMachine(Heater);
	TestTrue(TEXT("It takes no recipe"), !P.SetRecipes(Heater, MakeArrayView(&T.Bake, 1)) && P.GetHearthKelvin(Heater) == 0.0 && !P.SetHearthKelvin(Heater, 500.0));
	T.Offer(World, Heater, T.Log, 4.0);
	const FProcessBooks Before(World);
	const double Start = World.Heat.GetTotalEnergy();
	RunFor(World, 10.0);
	TestTrue(TEXT("On, with logs: it burns"), H.State == EAAProcessState::Running && H.WaitsFor == -1);
	TestTrue(FString::Printf(TEXT("5 kW of fire, 0.5 up the flue, 4.5 into its cells (%.3f, %.3f, %.3f W)"), H.FireWatts, H.FlueWatts, H.BodyWatts),
		FMath::Abs(H.FireWatts - 5000.0) <= 1.0e-6 && FMath::Abs(H.FlueWatts - 500.0) <= 1.0e-6 && FMath::Abs(H.BodyWatts - 4500.0) <= 1.0e-6);
	TestEqual(TEXT("...half a kilogram in ten seconds"), P.GetBurntKg(Heater, T.Log), 0.5, 1.0e-6);
	TestEqual(TEXT("...and the cells have it"), World.Heat.GetTotalEnergy() - Start, 45000.0, 1.0);

	TestTrue(TEXT("Switched off"), P.SetMachineOn(World.Heat, Heater, false));
	const double Burnt = P.GetBurntKg(Heater, T.Log);
	RunFor(World, 10.0);
	TestTrue(TEXT("...it burns nothing and gives nothing"), H.State == EAAProcessState::Stopped && P.GetBurntKg(Heater, T.Log) == Burnt && H.FireWatts == 0.0 && H.BodyWatts == 0.0 && H.Speed == 0.0);
	TestTrue(TEXT("...and keeps its logs"), FMath::Abs(P.GetFuel(Heater, T.Log) - (4.0 - Burnt)) <= 1.0e-12);
	P.SetMachineOn(World.Heat, Heater, true);
	RunFor(World, 80.0);
	TestTrue(TEXT("On again it burns to the last gram, then says what it lacks"), H.State == EAAProcessState::NoFuel && H.WaitsFor == T.Log && FMath::Abs(P.GetBurntKg(Heater, T.Log) - 4.0) <= 1.0e-9 && P.GetFuel(Heater, T.Log) == 0.0);
	TestEqual(TEXT("Fuel = cells + flue, in its books"), H.ShellJoules + H.FlueJoules, H.FuelJoules, 1.0e-9 * H.FuelJoules);
	const FProcessBooks After(World);
	TestEqual(TEXT("Every gram is somewhere"), After.Mass, Before.Mass, 1.0e-12 * Before.Mass);
	TestEqual(TEXT("...and every joule"), After.Energy, Before.Energy, 1.0e-9 * FMath::Abs(Before.Energy));

	// The step in which the fuel runs out gives what there was, no more.
	T.Offer(World, Heater, T.Log, 0.01);  // 1,000 J: a fifth of a second
	World.Step(1.0f);
	TestTrue(FString::Printf(TEXT("A last splinter gives its 1,000 J and no more (%.3f W)"), H.FireWatts), FMath::Abs(H.FireWatts - 1000.0) <= 1.0e-6 && H.State == EAAProcessState::Running);
	World.Step(1.0f);
	TestEqual(TEXT("...and then it is out"), H.State, EAAProcessState::NoFuel);
	return true;
}

/**
 * A hearth warms and cools as worked out by hand, whatever the length of a step.
 *
 * The oven of the toy workshop: 16 kW into 500 J/K that lose 10 W/K, so T = 300 + 1600 (1 - exp(-t / 50 s)):
 * 800 K after 18.7 s. From there on the batch takes 2 kW: the 1,000 K it aims at 12.6 s later. Out, it cools with the
 * same 50 s.
 * Tolerances: heating 0.3 s at steps of 0.1 s and 1 s at longer ones (a hearth is worked out in parts of at most 1 s);
 * cooling 1e-6 of the difference.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireHearthTest, "AASim.Fire.HearthWarmsAndCools", AASimTests::Flags)
bool FAAFireHearthTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	if (!T.Load(*this))
	{
		return false;
	}
	for (const float Dt : { 0.1f, 0.5f, 1.0f, 5.0f })
	{
		FAASimWorld World;
		T.Init(*this, World);
		FAAProcessSystem& P = World.Processes;
		const int32 Store = P.AddStore();
		T.Put(World, Store, T.Log, 100.0);
		const int32 Oven = T.Add(World, T.Oven, { T.Bake }, Store);
		const FAAProcessMachine& M = P.GetMachine(Oven);
		TestEqual(TEXT("A new hearth is as warm as the cells it stands in"), P.GetHearthKelvin(Oven), 300.0, 1.0e-3);
		RunFor(World, 20.0, Dt);
		TestTrue(TEXT("Without goods its fire is out, however much fuel there is"), M.State == EAAProcessState::WaitingForInput && M.WaitsFor == T.Clump && M.FireWatts == 0.0 && P.GetHearthKelvin(Oven) < 300.1 && P.Count(Store, T.Log) == 100.0);

		T.Put(World, Store, T.Clump, 50.0);
		double Time = 0.0;
		double Hot = -1.0;
		double Aimed = -1.0;
		bool bFull = true;
		while (Time < 60.0 && Aimed < 0.0)
		{
			World.Step(Dt);
			Time += Dt;
			const double Kelvin = P.GetHearthKelvin(Oven);
			Hot = Hot < 0.0 && Kelvin >= 800.0 ? Time : Hot;
			Aimed = Kelvin >= 1000.0 - 1.0e-6 ? Time : Aimed;
			bFull &= Hot >= 0.0 || (M.State == EAAProcessState::HeatingUp && FMath::Abs(M.FireWatts - 20000.0) <= 1.0e-6 && FMath::Abs(M.FlueWatts - 4000.0) <= 1.0e-6);
		}
		const double Allowed = Dt <= 0.1f ? 0.3 : 1.0 + Dt;
		const double HotByHand = 50.0 * std::log(1600.0 / 1100.0);
		const double AimedByHand = HotByHand + 50.0 * std::log(900.0 / 700.0);
		TestTrue(FString::Printf(TEXT("Steps of %.1f s: 800 K after %.1f s (%.1f by hand), 1,000 K after %.1f s (%.1f)"), Dt, Hot, HotByHand, Aimed, AimedByHand),
			FMath::Abs(Hot - HotByHand) <= Allowed && FMath::Abs(Aimed - AimedByHand) <= Allowed);
		TestTrue(FString::Printf(TEXT("Steps of %.1f s: until it is hot it burns all it can, a fifth of it up the flue"), Dt), bFull);
		TestTrue(FString::Printf(TEXT("Steps of %.1f s: the batch is taken when the hearth is hot, not before"), Dt), M.Batch.Num() == 1 && P.Count(Store, T.Clump) == 40.0);

		// It holds the middle of the window: 7 kW through the shell and 2 kW for the batch, over 0.8.
		RunFor(World, 5.0, Dt);
		TestTrue(FString::Printf(TEXT("Steps of %.1f s: at work it holds 1,000 K (%.2f) with what is missing: 9 kW / 0.8 (%.0f W)"), Dt, P.GetHearthKelvin(Oven), M.FireWatts),
			FMath::Abs(P.GetHearthKelvin(Oven) - 1000.0) <= 0.01 && FMath::Abs(M.FireWatts - 11250.0) <= 150.0 && FMath::Abs(M.RecipeWatts + 2000.0) <= 1.0e-6);

		// The last batch is done: the fire goes out and the hearth cools.
		for (int32 Step = 0; Step < 2000 && M.Batches < 5; ++Step)
		{
			World.Step(Dt);
		}
		World.Step(Dt);
		TestTrue(FString::Printf(TEXT("Steps of %.1f s: with the last batch done the fire goes out"), Dt), M.Batches == 5 && M.State == EAAProcessState::WaitingForInput && M.FireWatts == 0.0);
		TestEqual(FString::Printf(TEXT("Steps of %.1f s: five batches took five times 40 kJ"), Dt), M.HeatJoules, -200000.0, 1.0e-6);
		const double Body = World.Heat.GetMeanTemperature(PBox(0, 0, 0, 2, 2, 2));
		const double From = P.GetHearthKelvin(Oven);
		RunFor(World, 50.0, Dt);
		const double BodyNow = World.Heat.GetMeanTemperature(PBox(0, 0, 0, 2, 2, 2));
		const double Expected = Body + (From - Body) * std::exp(-1.0);
		TestTrue(FString::Printf(TEXT("Steps of %.1f s: 50 s later the hearth is at %.3f K (%.3f by hand)"), Dt, P.GetHearthKelvin(Oven), Expected), FMath::Abs(P.GetHearthKelvin(Oven) - Expected) <= 1.0e-4 * (From - Body) + (BodyNow - Body));
		TestTrue(FString::Printf(TEXT("Steps of %.1f s: its books close (%.1e)"), Dt, HearthBooksError(M)), HearthBooksError(M) <= 1.0e-12);
	}
	return true;
}

/**
 * Recipe heat comes first: a batch that gives more than the shell loses needs no fuel, and what is too much
 * goes up the flue. What goods bring in or lack is the hearth's; they leave as warm as the machine's body.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireRecipeHeatTest, "AASim.Fire.RecipeHeatComesFirst", AASimTests::Flags)
bool FAAFireRecipeHeatTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	const int32 Oven = T.Add(World, T.Oven, { T.Roast });  // gives 20 kW at 1,000 K
	const FAAProcessMachine& M = P.GetMachine(Oven);
	P.SetHearthKelvin(Oven, 1000.0);
	T.Offer(World, Oven, T.Cake, 40.0);
	T.Offer(World, Oven, T.Log, 10.0);
	bool bSteady = true;
	for (int32 Step = 0; Step < 390; ++Step)
	{
		const double Goods = M.LotHeatJoules;
		World.Step(0.1f);
		// The shell is worked out as if the hearth cooled during the step: a thousandth less than 7 kW at 0.1 s.
		bSteady &= M.FireWatts == 0.0 && FMath::Abs(P.GetHearthKelvin(Oven) - 1000.0) <= 1.0e-6 && FMath::Abs(M.BodyWatts - 7000.0) <= 0.0015 * 7000.0;
		bSteady &= FMath::Abs(M.FlueWatts - (20000.0 - M.BodyWatts + (M.LotHeatJoules - Goods) / 0.1)) <= 1.0e-3;
	}
	TestTrue(FString::Printf(TEXT("20 kW of recipe heat: 7 through the shell, all the rest up the flue, no fuel, and the hearth at 1,000 K (%.1f W, %.1f W)"), M.BodyWatts, M.FlueWatts), bSteady);
	TestTrue(TEXT("...all of it booked"), P.GetBurntKg(Oven, T.Log) == 0.0 && HearthBooksError(M) <= 1.0e-12);

	// Goods that come hot. A batch of 10 kg holds 100 J/K: at 800 K it brings 50 kJ more than it takes along.
	const int32 Baker = T.Add(World, T.Oven, { T.Bake }, -1, 1);
	const FAAProcessMachine& B = P.GetMachine(Baker);
	P.SetHearthKelvin(Baker, 1000.0);
	T.Offer(World, Baker, T.Log, 100.0);
	T.Offer(World, Baker, T.Clump, 10.0, 800.0);
	RunFor(World, 25.0);
	const double BodyKelvin = World.Heat.GetMeanTemperature(PBox(3, 0, 0, 5, 2, 2));
	TestTrue(TEXT("One batch"), B.Batches == 1 && B.Outputs[0].Quantity == 10.0);
	TestEqual(TEXT("The goods leave as warm as the machine's body"), T.Items.TemperatureOf(B.Outputs[0]), BodyKelvin, 0.1);
	TestEqual(TEXT("...and what they had more is the hearth's"), B.LotHeatJoules, 100.0 * (800.0 - BodyKelvin), 20.0);
	TestTrue(FString::Printf(TEXT("...in its books (%.1e)"), HearthBooksError(B)), HearthBooksError(B) <= 1.0e-12);

	// A batch may ask for more than the hearth holds: it stops at 0 K, and the books know what was really taken.
	const int32 Cold = T.Add(World, T.Oven, { T.Dry }, -1, 2);
	P.SetHearthKelvin(Cold, 500.0);
	T.Offer(World, Cold, T.Mud, 10.0, 0.0);
	RunFor(World, 60.0);
	TestTrue(TEXT("A hearth never goes below 0 K"), P.GetHearthKelvin(Cold) >= 0.0 && HearthBooksError(P.GetMachine(Cold)) <= 1.0e-12);
	return true;
}

/**
 * The fire goes out when the fuel does: the hearth sinks below the window, the batch waits with what it
 * has, and goes on when there is fuel again. A hearth that is too hot for the next recipe has to cool first.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireOutOfFuelTest, "AASim.Fire.OutOfFuelAndTooHot", AASimTests::Flags)
bool FAAFireOutOfFuelTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	const int32 Oven = T.Add(World, T.Oven, { T.Bake });
	const FAAProcessMachine& M = P.GetMachine(Oven);
	T.Offer(World, Oven, T.Clump, 10.0);
	World.Step(0.1f);
	TestTrue(TEXT("Goods and no fuel: no fuel, and it would like logs"), M.State == EAAProcessState::NoFuel && M.WaitsFor == T.Log && M.Recipe == T.Bake);
	T.Offer(World, Oven, T.Log, 4.4);  // 3.75 kg to get to 800 K, the rest for about seven seconds of work
	World.Step(0.1f);
	TestTrue(TEXT("With logs it is heating up"), M.State == EAAProcessState::HeatingUp && M.WaitsFor == -1);
	RunFor(World, 40.0);
	TestTrue(TEXT("The logs are gone in mid-batch"), P.GetBurntKg(Oven, T.Log) > 4.4 - 1.0e-9 && M.Batch.Num() == 1 && M.Progress > 0.2);
	RunFor(World, 60.0);
	const double Held = M.Progress;
	TestTrue(FString::Printf(TEXT("The hearth has sunk below the window (%.0f K): no fuel, with the batch still in hand"), P.GetHearthKelvin(Oven)), P.GetHearthKelvin(Oven) < 800.0 && M.State == EAAProcessState::NoFuel && M.Batch.Num() == 1 && Held < 1.0);
	RunFor(World, 20.0);
	TestTrue(TEXT("...and nothing goes on or is lost while it waits"), M.Progress == Held && M.Batch.Num() == 1 && M.Batch[0].Quantity == 10.0);
	T.Offer(World, Oven, T.Coke, 20.0);
	World.Step(0.1f);
	TestTrue(TEXT("Coke does as well: heating up again"), M.State == EAAProcessState::HeatingUp && M.Progress == Held);
	RunFor(World, 60.0);
	TestTrue(TEXT("...and the batch is finished"), M.Batches == 1 && FMath::Abs(M.HeatJoules + 40000.0) <= 1.0e-6);
	TestTrue(TEXT("...with its books closed"), HearthBooksError(M) <= 1.0e-12);

	// From 1,000 K to a recipe that wants 400 to 600: it waits, without fire, until it has cooled (50 ln(700 / 300) = 42 s).
	P.SetHearthKelvin(Oven, 1000.0);
	P.SetRecipes(Oven, MakeArrayView(&T.Dry, 1));
	T.Offer(World, Oven, T.Mud, 10.0);
	World.Step(0.1f);
	TestTrue(TEXT("A hearth too hot for its next recipe: outside the window, and the fire is out"), M.State == EAAProcessState::OutsideWindow && M.FireWatts == 0.0 && M.Batch.Num() == 0 && P.GetFuel(Oven, T.Coke) > 0.0);
	double Seconds = 0.1;
	while (M.State == EAAProcessState::OutsideWindow && Seconds < 100.0)
	{
		World.Step(0.1f);
		Seconds += 0.1;
	}
	TestTrue(FString::Printf(TEXT("...until it has cooled to 600 K, after %.1f s (42.4 by hand)"), Seconds), M.State == EAAProcessState::Running && FMath::Abs(Seconds - 50.0 * std::log(700.0 / 300.0)) <= 0.3);
	RunFor(World, 12.0);
	TestTrue(TEXT("...and then makes it"), M.Batches == 2 && P.GetMachineBatches(Oven, T.Dry) == 1);
	// The second in the list, when the first one's goods are not there: the fire aims for that one.
	const int32 List[] = { T.Bake, T.Dry };
	P.SetRecipes(Oven, List);
	T.Offer(World, Oven, T.Mud, 20.0);
	RunFor(World, 6.0);
	TestTrue(TEXT("The fire aims at the recipe that is made, not at the first of the list"), M.Recipe == T.Dry && P.GetHearthKelvin(Oven) < 501.0);
	T.Offer(World, Oven, T.Clump, 10.0);
	RunFor(World, 30.0);
	TestTrue(TEXT("...and at the first one as soon as its goods are there and the batch in hand is done"), M.Recipe == T.Bake && P.GetHearthKelvin(Oven) > 800.0 && P.GetMachineBatches(Oven, T.Dry) == 2);
	return true;
}

/** How much fuel lies in a firebox: from a store only a few seconds' worth at a time, by hand ten minutes'. And hot or cold never stops a fire. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireFireboxTest, "AASim.Fire.FireboxAndNoLimits", AASimTests::Flags)
bool FAAFireFireboxTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	const int32 Store = P.AddStore();
	T.Put(World, Store, T.Clump, 100.0);
	T.Put(World, Store, T.Log, 50.0);
	const int32 Oven = T.Add(World, T.Oven, { T.Bake }, Store);
	const FAAProcessMachine& M = P.GetMachine(Oven);
	const double TenSeconds = 10.0 * 20000.0 / 1.0e5;  // kg of logs
	double Most = 0.0;
	bool bNeverShort = true;
	for (int32 Step = 0; Step < 600; ++Step)
	{
		World.Step(0.1f);
		Most = FMath::Max(Most, P.GetFuel(Oven, T.Log));
		bNeverShort &= M.State != EAAProcessState::NoFuel;
	}
	TestTrue(FString::Printf(TEXT("From a store the firebox holds at most ten seconds' worth (%.3f kg of %.1f)"), Most, TenSeconds), Most > 0.5 * TenSeconds && Most <= TenSeconds * (1.0 + 1.0e-9));
	TestTrue(TEXT("...and never runs short of it"), bNeverShort && M.Batches >= 1);
	const double Logs = P.Count(Store, T.Log) + P.GetFuel(Oven, T.Log) + P.GetBurntKg(Oven, T.Log);
	TestEqual(TEXT("Every log is in the store, in the firebox or burnt"), Logs, 50.0, 1.0e-9);
	TArray<FAALot> Back;
	P.SetMachineOn(World.Heat, Oven, false);
	const double InBox = P.GetFuel(Oven, T.Log);
	RunFor(World, 5.0);
	TestTrue(TEXT("Switched off it takes no more"), P.GetFuel(Oven, T.Log) == InBox);
	// Long steps: what one step burns must be there at once, or the fire would be smaller the longer the step.
	const int32 LongStore = P.AddStore();
	T.Put(World, LongStore, T.Log, 100.0);
	const int32 Heater = T.Add(World, T.Heater, {}, LongStore, 1);
	World.Step(30.0f);
	TestTrue(FString::Printf(TEXT("A step of 30 s burns 30 s' worth (%.3f kg)"), P.GetBurntKg(Heater, T.Log)), FMath::Abs(P.GetBurntKg(Heater, T.Log) - 1.5) <= 1.0e-9);

	const int32 ByHand = T.Add(World, T.Oven, { T.Bake }, -1, 2);
	TestEqual(TEXT("By hand it takes ten minutes' worth"), P.GetInputRoom(ByHand, T.Log), 120.0, 1.0e-9);
	TestEqual(TEXT("...of logs"), T.Offer(World, ByHand, T.Log, 1000.0), 120.0, 1.0e-9);
	TestEqual(TEXT("...and no coke on top: ten minutes of all it burns together"), T.Offer(World, ByHand, T.Coke, 1000.0), 0.0);

	// Neither heat nor cold slows one down or stops it.
	for (const float Kelvin : { 5.0f, 230.0f, 1500.0f, 5000.0f })
	{
		const int32 Place = 3 + static_cast<int32>(P.NumMachines());
		const int32 Stove = T.Add(World, T.Heater, {}, LongStore, Place);
		World.Heat.SetTemperature(PBox(3 * Place, 0, 0, 3 * Place + 2, 2, 2), Kelvin);
		RunFor(World, 1.0);
		TestTrue(FString::Printf(TEXT("A stove at %.0f K burns as at any other"), Kelvin), P.GetMachine(Stove).Speed == 1.0 && FMath::Abs(P.GetMachine(Stove).FireWatts - 5000.0) <= 1.0e-6);
	}
	return true;
}

/**
 * A bloomery burns the charcoal it also needs for its blooms, out of the same store. With just enough
 * for the bloom a cold one takes a few seconds' worth for its fire, and then waits for charcoal; with the six
 * or seven kilograms more that it needs to get hot, it makes the bloom.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireSharedFuelTest, "AASim.Fire.FuelThatIsAlsoGoods", AASimTests::Flags)
bool FAAFireSharedFuelTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	FAASimWorld World;
	if (!D.Load(*this))
	{
		return false;
	}
	const FSteadyRoom Room(D);
	Room.Init(World, FireRoomKelvin);
	FAAProcessSystem& P = World.Processes;
	const int32 Charcoal = D.Items.Find(TEXT("charcoal"));
	const int32 Recipe = D.Recipes.Find(TEXT("iron_bloom"));
	const int32 Store = P.AddStore();
	const auto Put = [&](const TCHAR* Item, double Kilograms)
	{
		FAALot Lot = D.Items.MakeLot(D.Items.Find(Item), Kilograms, FireRoomKelvin);
		P.Put(Store, Lot);
	};
	Put(TEXT("crushed_hematite"), 40.0);
	Put(TEXT("charcoal"), 20.0);
	const int32 Bloomery = Room.AddMachine(World, TEXT("shaft_furnace"), 6, 6, Store);
	P.SetRecipes(Bloomery, MakeArrayView(&Recipe, 1));
	const FAAProcessMachine& M = P.GetMachine(Bloomery);
	RunFor(World, 60.0);
	const double Taken = 20.0 - P.Count(Store, Charcoal);
	TestTrue(FString::Printf(TEXT("With 20 kg it takes %.2f for its fire and waits for charcoal"), Taken), M.State == EAAProcessState::WaitingForInput && M.WaitsFor == Charcoal && Taken > 0.0 && Taken <= 10.0 * 70000.0 / D.Items[Charcoal].FuelHeat + 1.0e-9);
	TestTrue(TEXT("...with its fire out"), M.FireWatts == 0.0 && M.Batch.Num() == 0 && P.GetBurntKg(Bloomery, Charcoal) < 0.1);
	Put(TEXT("charcoal"), 5.0);
	RunFor(World, 300.0);
	TestTrue(TEXT("With 25 kg it gets warmer, but still not hot"), M.State == EAAProcessState::WaitingForInput && M.WaitsFor == Charcoal && M.Batches == 0 && M.Batch.Num() == 0);
	Put(TEXT("charcoal"), 7.0);
	RunFor(World, 400.0);
	TestTrue(FString::Printf(TEXT("With seven more it makes its bloom (%.2f kg burnt)"), P.GetBurntKg(Bloomery, Charcoal)), M.Batches == 1 && P.Count(Store, D.Items.Find(TEXT("iron_bloom"))) == 1.0);
	TestEqual(TEXT("Every kilogram of charcoal is burnt, in the bloom, in the firebox or in the store"), P.GetBurntKg(Bloomery, Charcoal) + 20.0 + P.GetFuel(Bloomery, Charcoal) + P.Count(Store, Charcoal), 32.0, 1.0e-9);
	return true;
}

/**
 * The books of every fire at every step, over a busy half hour with batches that give and take heat, goods
 * that come hot and cold, fuel that runs out, and steps of many lengths.
 * Tolerance: 1e-9 of the largest number in the books (the spec's), for each machine and for all together.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireBooksTest, "AASim.Fire.BooksClose", AASimTests::Flags)
bool FAAFireBooksTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	if (!T.Load(*this))
	{
		return false;
	}
	double Worst = 0.0;
	double WorstAll = 0.0;
	for (const float Dt : { 0.1f, 0.37f, 1.0f, 7.0f, 30.0f })
	{
		FAASimWorld World;
		T.Init(*this, World);
		FAAProcessSystem& P = World.Processes;
		const int32 Store = P.AddStore();
		const int32 Ovens[] = { T.Add(World, T.Oven, { T.Bake, T.Roast }, Store, 0), T.Add(World, T.Oven, { T.Dry }, Store, 1), T.Add(World, T.Heater, {}, Store, 2) };
		const FProcessBooks Start(World);
		double In = 0.0;
		double HeatIn = 0.0;
		FRandomStream Random(77);
		double Time = 0.0;
		double Next = 0.0;
		while (Time < 1800.0)
		{
			if (Time >= Next)
			{
				Next += 60.0;
				const int32 Items[] = { T.Clump, T.Mud, T.Cake, T.Log, T.Coke };
				const double Kelvin = 250.0 + 50.0 * Random.RandRange(0, 15);
				const double Quantity = 1.0 + Random.RandRange(0, 30);
				const int32 Item = Items[Random.RandRange(0, 4)];
				T.Put(World, Store, Item, Quantity, Kelvin);
				In += Quantity;
				HeatIn += T.Items.MakeLot(Item, Quantity, Kelvin).Energy;
			}
			World.Step(Dt);
			Time += Dt;
			for (const int32 Oven : Ovens)
			{
				Worst = FMath::Max(Worst, HearthBooksError(P.GetMachine(Oven)));
			}
			const double Out = P.GetShellJoules() + P.GetFlueJoules() + P.GetHearthJoules();
			const double Into = P.GetFuelJoules() + P.GetHearthBatchJoules() + P.GetHearthJoulesAdded();
			WorstAll = FMath::Max(WorstAll, FMath::Abs(Into - Out) / FMath::Max(Out, 1.0));
		}
		const FProcessBooks End(World);
		TestEqual(FString::Printf(TEXT("Steps of %.2f s: every gram"), Dt), End.Mass, Start.Mass + In, 1.0e-12 * End.Mass);
		TestEqual(FString::Printf(TEXT("Steps of %.2f s: every joule in cells, goods, hearths, flue and smoke"), Dt), End.Energy, Start.Energy + HeatIn, 1.0e-9 * FMath::Abs(End.Energy));
		TestTrue(FString::Printf(TEXT("Steps of %.2f s: it was a busy half hour (%lld and %lld batches, %.0f kg burnt)"), Dt, P.GetMachine(Ovens[0]).Batches, P.GetMachine(Ovens[1]).Batches, P.GetMassBurnt()),
			P.GetMachine(Ovens[0]).Batches >= 3 && P.GetMachine(Ovens[1]).Batches >= 2 && P.GetMassBurnt() > 20.0);
	}
	TestTrue(FString::Printf(TEXT("Each fire: fuel + recipe + goods = cells + flue + hearth, at every step (%.1e)"), Worst), Worst <= 1.0e-9);
	TestTrue(FString::Printf(TEXT("...and all together (%.1e)"), WorstAll), WorstAll <= 1.0e-9);
	return true;
}

/** Tables with a fire that makes no sense are refused, each for its own reason. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFireTablesTest, "AASim.Fire.RefusedTables", AASimTests::Flags)
bool FAAFireTablesTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	if (!T.Load(*this))
	{
		return false;
	}
	// Loads tables with one building "oven" that has this fire, and a recipe in it with this window.
	const auto Takes = [&](const TCHAR* Fire, const TCHAR* Window)
	{
		const FString BuildingText = FString::Printf(TEXT("{ \"defaults\": { \"t_warn\": 343.15, \"t_trip\": 363.15, \"t_reset\": 323.15, \"t_cold\": 268.15, \"t_freeze\": 253.15, \"freeze_reset_margin\": 5 }, \"types\": [ { \"name\": \"oven\", \"fire\": %s } ] }"), Fire);
		const FString RecipeText = FString::Printf(TEXT("{ \"vent_specific_heat\": 10, \"recipes\": [ { \"name\": \"bake\", \"building\": \"oven\", \"batch_seconds\": 20, \"heat\": -40000%s, \"inputs\": [ { \"item\": \"clump\", \"amount\": 10 } ], \"outputs\": [ { \"item\": \"cake\", \"amount\": 10, \"rest\": true } ] } ] }"), Window);
		FAABuildingTable Buildings;
		FAARecipeTable Recipes;
		FAAProcessSystem P;
		FString Error;
		return Buildings.LoadFromJsonString(BuildingText, Error) && Recipes.LoadFromJsonString(RecipeText, T.Components, T.Items, Buildings, Error) && P.Init(T.Components, T.Items, Buildings, Recipes);
	};
	const TCHAR* Window = TEXT(", \"window\": { \"min\": 800, \"max\": 1200 }");
	TestTrue(TEXT("A sound fire is taken"), Takes(TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 20000, \"flue_share\": 0.2, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window));
	TestTrue(TEXT("...a hearth that loses nothing as well"), Takes(TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 20000, \"hearth_heat_capacity\": 500, \"shell_conductance\": 0 }"), Window));
	struct FBad { const TCHAR* What; const TCHAR* Fire; const TCHAR* Window; };
	const FBad Bad[] = {
		{ TEXT("a fire without fuel"), TEXT("{ \"fuels\": [], \"most_watts\": 20000, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("a fire that does not say what it burns"), TEXT("{ \"most_watts\": 20000, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("a fuel that does not exist"), TEXT("{ \"fuels\": [\"phlogiston\"], \"most_watts\": 20000, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("a fuel that does not burn"), TEXT("{ \"fuels\": [\"clump\"], \"most_watts\": 20000, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("the same fuel twice"), TEXT("{ \"fuels\": [\"log\", \"log\"], \"most_watts\": 20000, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("a fire of no watts"), TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 0, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("a fire that cools"), TEXT("{ \"fuels\": [\"log\"], \"most_watts\": -5, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("a fire of a terawatt"), TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 1e12, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("everything up the flue"), TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 20000, \"flue_share\": 1.0, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("less than nothing up the flue"), TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 20000, \"flue_share\": -0.1, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("a hearth below nothing"), TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 20000, \"hearth_heat_capacity\": -500, \"shell_conductance\": 10 }"), Window },
		{ TEXT("a shell that lets heat in only"), TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 20000, \"hearth_heat_capacity\": 500, \"shell_conductance\": -10 }"), Window },
		{ TEXT("a recipe without a window for a hearth"), TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 20000, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 }"), TEXT("") },
		{ TEXT("a recipe for a stove"), TEXT("{ \"fuels\": [\"log\"], \"most_watts\": 20000 }"), Window } };
	for (const FBad& Case : Bad)
	{
		TestFalse(FString::Printf(TEXT("Refused: %s"), Case.What), Takes(Case.Fire, Case.Window));
	}
	// Items: a heat of burning that is none.
	for (const TCHAR* Heat : { TEXT("-5"), TEXT("0.001"), TEXT("1e300") })
	{
		FAAItemTable Items;
		FString Error;
		TestFalse(FString::Printf(TEXT("Refused: an item with a fuel heat of %s J/kg"), Heat), Items.LoadFromJsonString(FString::Printf(
			TEXT("{ \"items\": [ { \"name\": \"x\", \"kind\": \"bulk\", \"bulk_density\": 100, \"specific_heat\": 10, \"fuel_heat\": %s, \"composition\": { \"wood\": 1 } } ] }"), Heat), T.Components, Error));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
