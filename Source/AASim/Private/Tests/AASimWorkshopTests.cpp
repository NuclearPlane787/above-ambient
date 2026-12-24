#include "AASimProcess.h"
#include "AASimProcessTestCommon.h"
#include "AASimRoomTestCommon.h"
#include "AASimWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, part A as a whole: machines, fires and stores in a hut on a cold evening.

namespace
{
	using namespace AASimTests;

	/** The game's own materials, walls, items, machines and recipes, and a hut to work in. */
	struct FHutWorkshop
	{
		FProcessData Data;
		FAAMaterialTable Materials;
		FAAWallTable Walls;
		int32 Store = -1;
		int32 Crusher = -1;
		int32 Bloomery = -1;
		int32 Press = -1;
		int32 Assembler = -1;
		int32 Door = -1;

		bool Load(FAutomationTestBase& Test)
		{
			FString Error;
			if (!Data.Load(Test) || !Materials.LoadDefault(Error) || !Walls.LoadDefault(Error))
			{
				Test.AddError(FString::Printf(TEXT("the workshop's data did not load: %s"), *Error));
				return false;
			}
			return true;
		}

		int32 Item(const TCHAR* Name) const { return Data.Items.Find(Name); }

		/** One machine on the floor, its body as its type says, linked to the store, with a list of recipes. */
		int32 AddMachine(FAASimWorld& World, const TCHAR* Building, int32 X, int32 Y, std::initializer_list<const TCHAR*> List) const
		{
			FAAProcessSystem& P = World.Processes;
			const FIntVector Corner(X, Y, 1);
			const int32 Machine = P.AddMachine(World.Heat, Data.Buildings.Find(Building), FAACellBox(Corner, Corner + FSteadyRoom::SizeOf(Building)));
			TArray<int32> Recipes;
			for (const TCHAR* Name : List)
			{
				Recipes.Add(Data.Recipes.Find(Name));
			}
			return P.LinkStore(Machine, Store) && P.SetRecipes(Machine, Recipes) ? Machine : -1;
		}

		void Put(FAASimWorld& World, const TCHAR* Name, double Quantity, double Kelvin) const
		{
			FAALot Lot = Data.Items.MakeLot(Item(Name), Quantity, Kelvin);
			World.Processes.Put(Store, Lot);
		}

		/** 8 by 8 m of timber hut, 4 m high, with a door that is shut, at -17 C; in it a store and the four machines that make frames of ore. */
		bool Build(FAutomationTestBase& Test, FAASimWorld& World, bool bParallel)
		{
			FAAHeatParams Params = AASimRoomTests::RoomParams(-17.0);
			Params.bParallel = bParallel;
			Params.bEnableSleeping = true;
			const int32 Timber = Walls.Find(TEXT("timber_plank"));
			FAAHeatWorld& Heat = World.Heat;
			bool bOk = Heat.Init(Materials, Params) && Heat.SetWallTypes(Walls) && World.Processes.Init(Data.Components, Data.Items, Data.Buildings, Data.Recipes);
			bOk = bOk && Heat.AddFoundation(PBox(0, 0, 0, 8, 8, 1)) == 64 && Heat.SetWallsAround(PBox(0, 0, 1, 8, 8, 5), Timber) > 0;
			Door = Heat.AddOpening(FAAOpening::OnFaces(PBox(3, 0, 1, 4, 1, 3), EAAAxis::Y, Timber));
			Store = World.Processes.AddStore();
			Bloomery = AddMachine(World, TEXT("shaft_furnace"), 0, 1, { TEXT("iron_bloom") });
			Press = AddMachine(World, TEXT("press"), 5, 1, { TEXT("iron_plate_and_rod"), TEXT("wrought_iron"), TEXT("copper_wire") });
			Crusher = AddMachine(World, TEXT("crusher"), 0, 5, { TEXT("crushed_ore") });
			Assembler = AddMachine(World, TEXT("assembler"), 5, 5, { TEXT("frame"), TEXT("coil") });
			return Test.TestTrue(TEXT("The hut and its machines are built"), bOk && Door >= 0 && Store >= 0 && Bloomery >= 0 && Press >= 0 && Crusher >= 0 && Assembler >= 0 && Heat.GetRoomAt(FIntVector(3, 3, 2)) >= 0);
		}
	};
}

/**
 * Ore to frames through one store: crusher, bloomery, press and assembler in a timber hut on a cold
 * evening, for seventeen hours of game time (1,700 s of sim time).
 *
 * 200 kg of ore are four batches for the crusher, the five blooms they give are ten bars, those ten plates and
 * fifty rods, and those five frames with thirty rods left over.
 * Checked at every step: each part in the store is a whole piece, a machine keeps less than one piece of
 * what it makes, and nobody has taken more than one batch from the store. Checked every second: every
 * kilogram (1e-12) and every joule (1e-9) of store, machines, hearths, cells, walls, flue, smoke and outdoors.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWorkshopOreToFrameTest, "AASim.Workshop.OreToFrame", AASimTests::Flags)
bool FAAWorkshopOreToFrameTest::RunTest(const FString& Parameters)
{
	FHutWorkshop S;
	FAASimWorld World;
	if (!S.Load(*this) || !S.Build(*this, World, false))
	{
		return false;
	}
	const FAAItemTable& Items = S.Data.Items;
	FAAProcessSystem& P = World.Processes;
	FAAHeatWorld& Heat = World.Heat;
	S.Put(World, TEXT("hematite_ore"), 200.0, 256.15);
	S.Put(World, TEXT("charcoal"), 120.0, 256.15);  // 100 for the blooms, the rest to burn

	const FProcessBooks Start(World);
	double WorstMass = 0.0;
	double WorstHeat = 0.0;
	double WorstHearth = 0.0;
	bool bWhole = true;
	bool bNoHoard = true;
	bool bNoGap = true;
	// What the machines gave their cells in the last step by their own account, joules, against what the
	// room says a step later. Goods leave the crusher, the press and the assembler as warm as the machine:
	// at the end of a batch that heat comes in one lump, which BodyWatts does not show and the room does.
	double Given = 0.0;
	double WorstGiven = 0.0;
	double LotHeat[4] = {};
	double Times[5] = { -1.0, -1.0, -1.0, -1.0, -1.0 };  // the first crushed ore, bloom, bars, plate and frame
	const int32 Firsts[5] = { S.Data.Recipes.Find(TEXT("crushed_ore")), S.Data.Recipes.Find(TEXT("iron_bloom")), S.Data.Recipes.Find(TEXT("wrought_iron")), S.Data.Recipes.Find(TEXT("iron_plate_and_rod")), S.Data.Recipes.Find(TEXT("frame")) };
	double Warmest = 0.0;
	double Time = 0.0;
	const float Dt = 0.1f;
	const int32 Steps = 17000;
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		if (!World.Step(Dt))
		{
			AddError(TEXT("the world did not step"));
			return false;
		}
		Time += Dt;
		WorstGiven = FMath::Max(WorstGiven, FMath::Abs(Heat.GetRoom(Heat.GetRoomAt(FIntVector(3, 3, 2))).WattsFromMachines * Dt - Given));
		Given = 0.0;
		for (const FAALot& Lot : P.GetStore(S.Store).Lots)
		{
			bWhole &= Items[Lot.Item].Kind != EAAItemKind::Part || IsWhole(Lot.Quantity);
		}
		for (int32 Index = 0; Index < P.NumMachines(); ++Index)
		{
			const FAAProcessMachine& M = P.GetMachine(Index);
			Given += M.BodyWatts * Dt + (Index != S.Bloomery ? M.LotHeatJoules - LotHeat[Index] : 0.0);
			LotHeat[Index] = M.LotHeatJoules;
			for (const FAALot& Lot : M.Outputs)
			{
				bWhole &= Lot.Quantity < (Items[Lot.Item].Kind == EAAItemKind::Part ? 1.0 : FAAProcessSystem::QuantityTolerance);
			}
			for (const FAALot& Lot : M.Inputs)
			{
				bNoHoard &= Lot.Quantity == 0.0;
			}
			for (const FAALot& Lot : M.Batch)
			{
				double Wanted = 0.0;
				for (const FAARecipeInput& Input : S.Data.Recipes[M.Recipe].Inputs)
				{
					Wanted += Input.Item == Lot.Item ? Input.Amount : 0.0;
				}
				bNoHoard &= FMath::Abs(Lot.Quantity - Wanted) <= FAAProcessSystem::QuantityTolerance;
			}
		}
		for (int32 First = 0; First < 5; ++First)
		{
			Times[First] = Times[First] < 0.0 && P.GetTotalBatches(Firsts[First]) > 0 ? Time : Times[First];
		}
		const FAAProcessMachine& Smelter = P.GetMachine(S.Bloomery);
		bNoGap &= Smelter.State == EAAProcessState::Running || (Smelter.Batches == 0 && Smelter.Progress == 0.0) || Smelter.Batches == 5;
		if (Step % 10 == 0)
		{
			const FProcessBooks Now(World);
			WorstMass = FMath::Max(WorstMass, FMath::Abs(Now.Mass - Start.Mass) / Start.Mass);
			WorstHeat = FMath::Max(WorstHeat, FMath::Abs(Now.Energy - Start.Energy) / FMath::Abs(Start.Energy));
			WorstHearth = FMath::Max(WorstHearth, HearthBooksError(P.GetMachine(S.Bloomery)));
			Warmest = FMath::Max(Warmest, Heat.GetRoom(Heat.GetRoomAt(FIntVector(3, 3, 2))).MeanKelvin);
		}
	}
	const auto Count = [&](const TCHAR* Name) { return P.Count(S.Store, S.Item(Name)); };
	const auto Made = [&](const TCHAR* Recipe) { return P.GetTotalBatches(S.Data.Recipes.Find(Recipe)); };
	AddInfo(FString::Printf(TEXT("ore to frames in %.0f s: crushed ore after %.1f s, a bloom after %.1f, bars after %.1f, a plate after %.1f, a frame after %.1f; batches: crusher %lld, bloomery %lld, bars %lld, plates %lld, frames %lld"),
		Time, Times[0], Times[1], Times[2], Times[3], Times[4], Made(TEXT("crushed_ore")), Made(TEXT("iron_bloom")), Made(TEXT("wrought_iron")), Made(TEXT("iron_plate_and_rod")), Made(TEXT("frame"))));
	AddInfo(FString::Printf(TEXT("the hut from -17 C to %.1f C at most; %.2f kg of charcoal burnt, %.1f kg of slag; press %.2f and assembler %.2f at the end; books: mass %.1e, heat %.1e, hearth %.1e"),
		Warmest - 273.15, P.GetBurntKg(S.Bloomery, S.Item(TEXT("charcoal"))), Count(TEXT("slag")), P.GetMachine(S.Press).Speed, P.GetMachine(S.Assembler).Speed, WorstMass, WorstHeat, WorstHearth));

	TestTrue(TEXT("Four batches of ore, five blooms, five times bars, ten times plates and five frames"), Made(TEXT("crushed_ore")) == 4 && Made(TEXT("iron_bloom")) == 5 && Made(TEXT("wrought_iron")) == 5 &&
		Made(TEXT("iron_plate_and_rod")) == 10 && Made(TEXT("frame")) == 5);
	TestTrue(FString::Printf(TEXT("Five frames (%.7f) and thirty rods (%.7f) in the store, and nothing on the way"), Count(TEXT("frame")), Count(TEXT("iron_rod"))),
		FMath::Abs(Count(TEXT("frame")) - 5.0) <= 1.0e-5 && FMath::Abs(Count(TEXT("iron_rod")) - 30.0) <= 1.0e-4 &&
		Count(TEXT("iron_bloom")) + Count(TEXT("wrought_iron_bar")) + Count(TEXT("iron_plate")) + Count(TEXT("crushed_hematite")) + Count(TEXT("hematite_ore")) <= 1.0e-5);
	TestTrue(TEXT("Whole pieces only, at every step"), bWhole);
	TestTrue(TEXT("Nobody ever held more than the inputs of one batch"), bNoHoard);
	TestTrue(FString::Printf(TEXT("Every kilogram, at every second (%.1e)"), WorstMass), WorstMass <= 1.0e-12);
	TestTrue(FString::Printf(TEXT("Every joule, at every second (%.1e)"), WorstHeat), WorstHeat <= 1.0e-9);
	TestTrue(FString::Printf(TEXT("The bloomery's own books (%.1e)"), WorstHearth), WorstHearth <= 1.0e-9);
	TestTrue(FString::Printf(TEXT("The room gets from its machines what they say they give (%.1e J a step off at most)"), WorstGiven), WorstGiven <= 1.0e-3);
	// The order of things: the crusher's 20 s (longer in the cold), 72 s to get hot, 240 for a bloom, 90 for bars, twice 60 for plates, 90 for a frame.
	TestTrue(FString::Printf(TEXT("The first frame comes when it can: after %.0f s"), Times[4]), Times[4] >= 20.0 + 71.0 + 240.0 + 90.0 + 120.0 + 90.0 && Times[4] <= 760.0);
	TestTrue(TEXT("Between two blooms the bloomery does not stand still for a single step"), bNoGap);
	TestTrue(TEXT("The hut got warm by the work done in it"), Warmest - 273.15 > 25.0 && Warmest - 273.15 < 60.0);
	TestTrue(FString::Printf(TEXT("The fire took what it needs to get hot and no more (%.2f kg)"), P.GetBurntKg(S.Bloomery, S.Item(TEXT("charcoal")))),
		P.GetBurntKg(S.Bloomery, S.Item(TEXT("charcoal"))) > 5.5 && P.GetBurntKg(S.Bloomery, S.Item(TEXT("charcoal"))) < 9.0);
	return true;
}

/**
 * The same hut, saved and loaded in the middle of everything, and stepped by one thread and by many:
 * all three stay the same to the bit. No tolerances.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWorkshopSameTest, "AASim.Workshop.SavedAndParallelTheSame", AASimTests::Flags)
bool FAAWorkshopSameTest::RunTest(const FString& Parameters)
{
	FHutWorkshop S;
	FAASimWorld World;
	FAASimWorld Parallel;
	if (!S.Load(*this) || !S.Build(*this, World, false) || !S.Build(*this, Parallel, true))
	{
		return false;
	}
	for (FAASimWorld* W : { &World, &Parallel })
	{
		S.Put(*W, TEXT("hematite_ore"), 150.0, 256.15);
		S.Put(*W, TEXT("charcoal"), 50.0, 256.15);
	}
	const auto Drive = [&](FAASimWorld& W, int32 Step)
	{
		// The door opens and shuts, a stove is added on the way, and the press gets a new list.
		if (Step % 900 == 0)
		{
			W.Heat.SetOpeningOpen(S.Door, (Step / 900) % 2 == 1);
		}
		if (Step == 1200)
		{
			S.AddMachine(W, TEXT("stove"), 3, 6, {});
			S.Put(W, TEXT("timber"), 20.0, 270.0);
		}
		if (Step == 3500)
		{
			const int32 List[] = { S.Data.Recipes.Find(TEXT("wrought_iron")) };
			W.Processes.SetRecipes(S.Press, List);
		}
		return W.Step(0.1f);
	};
	bool bParallelSame = true;
	bool bLoadedSame = true;
	bool bBusy = false;
	FAASimWorld Loaded;
	for (int32 Step = 0; Step < 6000; ++Step)
	{
		if (Step == 2000 || Step == 4300)
		{
			TArray<uint8> Bytes;
			FString Error;
			if (!TestTrue(FString::Printf(TEXT("It saves and loads at step %d (%s)"), Step, *Error), World.Save(Bytes) && Loaded.Load(Bytes, Error)))
			{
				return false;
			}
			bBusy |= World.Processes.GetMachine(S.Bloomery).Batch.Num() > 0 && World.Processes.GetMachine(S.Bloomery).Progress > 0.0;
		}
		Drive(World, Step);
		Drive(Parallel, Step);
		if (Step >= 2000)
		{
			Drive(Loaded, Step);
		}
		if (Step % 50 == 49)
		{
			const uint64 Hash = World.ComputeStateHash();
			bParallelSame &= Parallel.ComputeStateHash() == Hash;
			bLoadedSame &= Step < 2000 || Loaded.ComputeStateHash() == Hash;
		}
	}
	TestTrue(TEXT("It was saved with a batch in hand"), bBusy);
	TestTrue(TEXT("By one thread and by many: the same"), bParallelSame);
	TestTrue(TEXT("Saved, loaded and gone on: the same"), bLoadedSame);
	AddInfo(FString::Printf(TEXT("after 600 s: %.2f kg burnt, %lld blooms, press on list %d with %lld batches"), World.Processes.GetMassBurnt(), World.Processes.GetMachine(S.Bloomery).Batches,
		World.Processes.GetMachine(S.Press).Recipes.Num(), World.Processes.GetMachine(S.Press).Batches));
	return true;
}

/**
 * Process machines in a world with rooms: the body comes from the table's kilograms, a cold machine
 * goes by the air around it and not by its own cells, and a machine that is taken away leaves air.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWorkshopMachinesTest, "AASim.Workshop.BodiesAndFeltAir", AASimTests::Flags)
bool FAAWorkshopMachinesTest::RunTest(const FString& Parameters)
{
	FHutWorkshop S;
	FAASimWorld World;
	if (!S.Load(*this) || !S.Build(*this, World, false))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	FAAHeatWorld& Heat = World.Heat;
	for (const int32 Machine : { S.Bloomery, S.Press, S.Crusher, S.Assembler })
	{
		const FAAProcessMachine& M = P.GetMachine(Machine);
		const FAABuildingType& Type = S.Data.Buildings[M.Building];
		const double Holds = Heat.GetHeatCapacity(Heat.GetMachine(M.HeatMachine).Box);
		TestEqual(FString::Printf(TEXT("A %s holds the heat of %.0f kg of steel"), *Type.Name, Type.HeatMassKg), Holds, Type.HeatMassKg * 490.0 / S.Data.TimeScale, 1.0e-5 * Holds);
	}
	TestEqual(TEXT("A new hearth is as cold as the machine"), P.GetHearthKelvin(S.Bloomery), 256.15, 1.0e-3);

	// The press at -17 C runs at a fifth of its speed ((-17 + 20) of (-5 + 20) degrees), whatever its own cells do.
	S.Put(World, TEXT("iron_bloom"), 4.0, 256.15);
	World.Step(0.1f);
	World.Step(0.1f);
	const FAAProcessMachine& Press = P.GetMachine(S.Press);
	const FAACellBox PressBox = Heat.GetMachine(Press.HeatMachine).Box;
	TestEqual(TEXT("At -17 C the press runs at a fifth of its speed"), Press.Speed, 0.2, 0.01);
	Heat.SetTemperature(PressBox, 320.0f);
	World.Step(0.1f);
	TestTrue(FString::Printf(TEXT("Warm cells do not help while the air is cold (%.3f)"), Press.Speed), Press.Speed < 0.35);
	Heat.SetTemperature(PressBox, 256.15f);
	Heat.SetTemperature(PBox(0, 0, 1, 8, 8, 5), 293.15f);
	World.Step(0.1f);
	World.Step(0.1f);
	TestEqual(TEXT("In air at 20 C it runs at full speed"), Press.Speed, 1.0);

	// Taken away: everything comes back, and there is air where it stood.
	RunFor(World, 20.0);
	TestTrue(TEXT("It has a bloom in hand"), Press.Batch.Num() == 1 && Press.Progress > 0.0);
	const FProcessBooks Before(World);
	TArray<FAALot> Back;
	TestTrue(TEXT("The press is taken away"), P.RemoveMachine(Heat, S.Press, Back));
	TestTrue(TEXT("...with the bloom it had in hand"), Back.Num() == 1 && Back[0].Item == S.Item(TEXT("iron_bloom")) && Back[0].Quantity == 1.0);
	const FProcessBooks After(World);
	TestEqual(TEXT("...and its warmth is in the heat world's books"), After.Energy + (Back.Num() == 1 ? Back[0].Energy : 0.0), Before.Energy, 1.0e-9 * FMath::Abs(Before.Energy));
	const FIntVector Where = PressBox.Min;
	World.Step(0.1f);
	TestTrue(TEXT("There is air of the room where it stood"), Heat.GetRoomAt(Where) == Heat.GetRoomAt(FIntVector(3, 3, 2)) && Heat.GetRoomAt(Where) >= 0);
	TestTrue(TEXT("...and room for another"), S.AddMachine(World, TEXT("press"), Where.X, Where.Y, { TEXT("wrought_iron") }) == S.Press);
	TestTrue(TEXT("Two machines do not stand in one place"), P.AddMachine(Heat, S.Data.Buildings.Find(TEXT("stove")), FAACellBox(Where, Where + FIntVector(1, 1, 1))) == -1);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
