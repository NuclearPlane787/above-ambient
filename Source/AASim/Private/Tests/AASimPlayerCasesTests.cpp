#include "AASimProcess.h"
#include "AASimProcessTestCommon.h"
#include "AASimRoomTestCommon.h"
#include "AASimWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

// Things a player will do on his first evenings that none of the spec's tables holds (spec 004, part A), each
// against a program of its own: rooms, fires, recipes, goods and speeds by the words of the spec, written in
// Python for the review of part A without looking at this code (heatref.py's rooms, with fires added).
// The clock runs from 17:00 as in the spec's tables: everything built starts at the outdoor temperature.

namespace AASimPlayerCases
{
	using namespace AASimTests;

	constexpr double Kelvin0 = 273.15;

	/** The outdoor temperature by the game's clock: -20 C at 05:00, -4 C at 14:00, a cosine up and one down. */
	double OutdoorCelsius(double Hour)
	{
		const double Since = FMath::Fmod(Hour + 24.0 - 5.0, 24.0);
		return Since <= 9.0 ? -20.0 + 8.0 * (1.0 - FMath::Cos(UE_DOUBLE_PI * Since / 9.0)) : -4.0 - 8.0 * (1.0 - FMath::Cos(UE_DOUBLE_PI * (Since - 9.0) / 15.0));
	}

	/** A hut at 17:00 with what stands in it. Cells are counted from the hut's corner. */
	struct FPlace
	{
		FAutomationTestBase& Test;
		FProcessData Data;
		FAAMaterialTable Materials;
		FAAWallTable Walls;
		FAASimWorld World;
		FIntVector Corner = FIntVector(3, -5, 2);
		FIntVector Size = FIntVector::ZeroValue;
		int32 Store = -1;
		int32 Steps = 0;  // of 0.1 s, a thousandth of an hour, since 17:00

		explicit FPlace(FAutomationTestBase& InTest) : Test(InTest) {}

		bool Init(int32 Width, int32 Depth, const TCHAR* WallType, const TCHAR* RoofType)
		{
			FString Error;
			if (!Data.Load(Test) || !Materials.LoadDefault(Error) || !Walls.LoadDefault(Error))
			{
				return false;
			}
			FAAHeatParams Params = AASimRoomTests::RoomParams(OutdoorCelsius(17.0));
			Params.bEnableSleeping = true;
			Size = FIntVector(Width, Depth, 4);
			FAAHeatWorld& Heat = World.Heat;
			const FIntVector Far = Corner + Size;
			const int32 Wall = Walls.Find(WallType);
			bool bOk = Heat.Init(Materials, Params) && Heat.SetWallTypes(Walls) && World.Processes.Init(Data.Components, Data.Items, Data.Buildings, Data.Recipes);
			bOk = bOk && Heat.AddFoundation(FAACellBox(Corner - FIntVector(0, 0, 1), FIntVector(Far.X, Far.Y, Corner.Z))) > 0;
			for (const int32 X : { Corner.X, Far.X })
			{
				bOk = bOk && Heat.SetWalls(FAACellBox(FIntVector(X, Corner.Y, Corner.Z), FIntVector(X + 1, Far.Y, Far.Z)), EAAAxis::X, Wall) > 0;
			}
			for (const int32 Y : { Corner.Y, Far.Y })
			{
				bOk = bOk && Heat.SetWalls(FAACellBox(FIntVector(Corner.X, Y, Corner.Z), FIntVector(Far.X, Y + 1, Far.Z)), EAAAxis::Y, Wall) > 0;
			}
			bOk = bOk && Heat.SetWalls(FAACellBox(FIntVector(Corner.X, Corner.Y, Far.Z), FIntVector(Far.X, Far.Y, Far.Z + 1)), EAAAxis::Z, Walls.Find(RoofType)) > 0;
			Store = World.Processes.AddStore();
			return Test.TestTrue(TEXT("The hut stands"), bOk && Heat.GetRoomAt(Corner) >= 0 && Store >= 0);
		}

		/** A door 1 m wide and 2 m high in the wall x = 0, or in the one across from it. */
		int32 Door(bool bFarSide, int32 Y, bool bOpen)
		{
			const FIntVector Foot = Corner + FIntVector(bFarSide ? Size.X : 0, Y, 0);
			return World.Heat.AddOpening(FAAOpening::OnFaces(FAACellBox(Foot, Foot + FIntVector(1, 1, 2)), EAAAxis::X, Walls.Find(TEXT("timber_plank")), bOpen));
		}
		/** Constant heat in a body of so many kilograms. */
		void Heater(const FIntVector& At, const FIntVector& Cells, double Watts, double HeatMassKg)
		{
			const FAACellBox Box(Corner + At, Corner + At + Cells);
			World.Heat.AddMachine(Box, static_cast<float>(Watts), FAAMachineThresholds::NoLimits(), World.Heat.GetBodyMaterial(HeatMassKg, Box.NumCells()));
		}
		int32 Machine(const TCHAR* Building, const FIntVector& At, std::initializer_list<const TCHAR*> List)
		{
			FAAProcessSystem& P = World.Processes;
			const int32 Index = P.AddMachine(World.Heat, Data.Buildings.Find(Building), FAACellBox(Corner + At, Corner + At + FSteadyRoom::SizeOf(Building)));
			TArray<int32> Recipes;
			for (const TCHAR* Name : List)
			{
				Recipes.Add(Data.Recipes.Find(Name));
			}
			Test.TestTrue(TEXT("A machine stands and has its work"), Index >= 0 && P.LinkStore(Index, Store) && (Recipes.Num() == 0 || P.SetRecipes(Index, Recipes)));
			return Index;
		}
		/** Goods as cold as it is outdoors. */
		void Put(const TCHAR* Name, double Quantity)
		{
			FAALot Lot = Data.Items.MakeLot(Data.Items.Find(Name), Quantity, OutdoorCelsius(Hour()) + Kelvin0);
			World.Processes.Put(Store, Lot);
		}

		double Hour() const { return 17.0 + Steps * 0.001; }
		bool Step()
		{
			World.Heat.SetAmbientTemperature(static_cast<float>(OutdoorCelsius(Hour()) + Kelvin0));
			++Steps;
			return World.Step(0.1f);
		}
		/** Runs until this hour, counted on from the first day: 29 is five in the morning. */
		void To(double UntilHour)
		{
			const int32 Last = FMath::RoundToInt32((UntilHour - 17.0) * 1000.0);
			while (Steps < Last && Step()) {}
		}
		double Air() const { return World.Heat.GetRoom(World.Heat.GetRoomAt(Corner + FIntVector(0, 0, 3))).MeanKelvin - Kelvin0; }
		double Body(int32 Index) const { return World.Heat.GetMeanTemperature(World.Heat.GetMachine(World.Processes.GetMachine(Index).HeatMachine).Box) - Kelvin0; }
		const FAAMachine& Limits(int32 Index) const { return World.Heat.GetMachine(World.Processes.GetMachine(Index).HeatMachine); }
		double Felt(int32 Index) const { return Limits(Index).MeanTemperature - Kelvin0; }
		double Hearth(int32 Index) const { return World.Processes.GetHearthKelvin(Index) - Kelvin0; }
		int64 Batches(const TCHAR* Recipe) const { return World.Processes.GetTotalBatches(Data.Recipes.Find(Recipe)); }

		void Near(const TCHAR* What, double Is, double Should, double Within)
		{
			const FString Full = FString::Printf(TEXT("%s at %05.2f"), What, FMath::Fmod(Hour(), 24.0));
			Test.AddInfo(FString::Printf(TEXT("%s: %.2f, the other program %.2f"), *Full, Is, Should));
			Test.TestTrue(FString::Printf(TEXT("%s: %.3f, the other program %.3f"), *Full, Is, Should), FMath::Abs(Is - Should) <= Within);
		}
	};
}

/** Walls of brick, alone and under a roof of planks as the game builds them, round the machines of the spec's table 4; and with a real bloomery at work. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerBrickHutTest, "AASim.PlayerCases.HutOfBrick", AASimTests::Flags)
bool FAAPlayerBrickHutTest::RunTest(const FString& Parameters)
{
	using namespace AASimPlayerCases;
	const double Hours[4] = { 18.0, 22.0, 29.0, 38.0 };
	const double Should[2][4] = { { 8.58, 23.58, 31.69, 36.30 }, { 9.80, 27.79, 34.92, 41.43 } };
	for (int32 Case = 0; Case < 2; ++Case)
	{
		FPlace Place(*this);
		if (!Place.Init(8, 8, TEXT("brick"), Case == 0 ? TEXT("brick") : TEXT("timber_plank")))
		{
			return false;
		}
		Place.Heater(FIntVector(0, 0, 0), FIntVector(2, 2, 3), 18000.0, 600.0);
		Place.Heater(FIntVector(6, 0, 0), FIntVector(2, 3, 2), 750.0, 1200.0);
		Place.Heater(FIntVector(0, 5, 0), FIntVector(2, 2, 3), 4800.0, 1600.0);
		Place.Heater(FIntVector(5, 5, 0), FIntVector(3, 3, 2), 1200.0, 600.0);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Place.To(Hours[Index]);
			Place.Near(Case == 0 ? TEXT("all of brick, air") : TEXT("brick under planks, air"), Place.Air(), Should[Case][Index], 0.3);
		}
	}
	FPlace Place(*this);
	if (!Place.Init(8, 8, TEXT("brick"), TEXT("timber_plank")))
	{
		return false;
	}
	const int32 Bloomery = Place.Machine(TEXT("shaft_furnace"), FIntVector(0, 0, 0), { TEXT("iron_bloom") });
	Place.Put(TEXT("charcoal"), 2000.0);
	Place.Put(TEXT("crushed_hematite"), 3000.0);
	const double Air[4] = { 3.12, 16.33, 18.94, 23.00 };
	const double Body[4] = { 77.54, 142.51, 154.17, 161.94 };
	const double Burnt[4] = { 6.70, 6.85, 7.33, 8.02 };
	const int64 Blooms[4] = { 0, 1, 4, 8 };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Place.To(Hours[Index]);
		Place.Near(TEXT("a real bloomery, air"), Place.Air(), Air[Index], 0.3);
		Place.Near(TEXT("a real bloomery, its body"), Place.Body(Bloomery), Body[Index], 0.5);
		Place.Near(TEXT("a real bloomery, charcoal burnt"), Place.World.Processes.GetBurntKg(Bloomery, Place.Data.Items.Find(TEXT("charcoal"))), Burnt[Index], 0.1);
		TestEqual(TEXT("blooms"), Place.Batches(TEXT("iron_bloom")), Blooms[Index]);
	}
	return true;
}

/** The field station's 4 x 4 m with a stove put into it, its door shut and open. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerStationStoveTest, "AASim.PlayerCases.StoveInTheStation", AASimTests::Flags)
bool FAAPlayerStationStoveTest::RunTest(const FString& Parameters)
{
	using namespace AASimPlayerCases;
	const double Hours[4] = { 18.0, 22.0, 29.0, 38.0 };
	const double Air[2][4] = { { 20.67, 46.58, 43.38, 53.55 }, { 4.05, 1.00, -6.88, 9.14 } };
	const double Body[2][4] = { { 304.00, 396.59, 396.30, 405.24 }, { 294.57, 355.07, 348.05, 363.03 } };
	for (int32 Case = 0; Case < 2; ++Case)
	{
		FPlace Place(*this);
		if (!Place.Init(4, 4, TEXT("timber_plank"), TEXT("timber_plank")))
		{
			return false;
		}
		Place.Door(false, 2, Case == 1);
		const int32 Stove = Place.Machine(TEXT("stove"), FIntVector(0, 0, 0), {});
		Place.Put(TEXT("timber"), 3000.0);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Place.To(Hours[Index]);
			Place.Near(Case == 0 ? TEXT("door shut, air") : TEXT("door open, air"), Place.Air(), Air[Case][Index], 0.3);
			Place.Near(Case == 0 ? TEXT("door shut, stove") : TEXT("door open, stove"), Place.Body(Stove), Body[Case][Index], 1.0);
		}
		Place.Near(TEXT("timber burnt"), Place.World.Processes.GetBurntKg(Stove, Place.Data.Items.Find(TEXT("timber"))), 50.40, 0.05);
	}
	return true;
}

/** The 8 x 12 m hut of table 4 with a door in each of its long walls: none, one and both open. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerTwoDoorsTest, "AASim.PlayerCases.TwoDoorsOpen", AASimTests::Flags)
bool FAAPlayerTwoDoorsTest::RunTest(const FString& Parameters)
{
	using namespace AASimPlayerCases;
	const double Hours[4] = { 18.0, 22.0, 29.0, 38.0 };
	const double Should[3][4] = { { 7.68, 27.93, 28.23, 36.43 }, { 3.79, 7.05, -0.40, 13.79 }, { 1.84, 1.48, -6.23, 8.79 } };
	for (int32 Open = 0; Open < 3; ++Open)
	{
		FPlace Place(*this);
		if (!Place.Init(8, 12, TEXT("timber_plank"), TEXT("timber_plank")))
		{
			return false;
		}
		Place.Door(false, 6, Open >= 1);
		Place.Door(true, 6, Open >= 2);
		Place.Heater(FIntVector(0, 0, 0), FIntVector(2, 2, 3), 18000.0, 600.0);
		Place.Heater(FIntVector(6, 0, 0), FIntVector(2, 3, 2), 750.0, 1200.0);
		Place.Heater(FIntVector(0, 9, 0), FIntVector(2, 2, 3), 4800.0, 1600.0);
		Place.Heater(FIntVector(5, 9, 0), FIntVector(3, 3, 2), 1200.0, 600.0);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Place.To(Hours[Index]);
			Place.Near(*FString::Printf(TEXT("%d open, air"), Open), Place.Air(), Should[Open][Index], 0.3);
		}
	}
	return true;
}

/** A crusher left out in the open freezes in the coldest minute and runs again as soon as it is above -15 C; one in a cold shed with its door open only slows down. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerFrozenNightTest, "AASim.PlayerCases.FrozenOvernight", AASimTests::Flags)
bool FAAPlayerFrozenNightTest::RunTest(const FString& Parameters)
{
	using namespace AASimPlayerCases;
	{
		FPlace Place(*this);
		if (!Place.Init(4, 4, TEXT("timber_plank"), TEXT("timber_plank")))
		{
			return false;
		}
		const int32 Crusher = Place.Machine(TEXT("crusher"), FIntVector(12, 0, 0), { TEXT("crushed_ore") });
		Place.Put(TEXT("hematite_ore"), 9000.0);
		double Froze = 0.0;
		double Thawed = 0.0;
		int64 AtNight = 0;
		while (Place.Hour() < 34.0 && Place.Step())
		{
			const bool bFrozen = Place.Limits(Crusher).State == EAAMachineState::Frozen;
			if (bFrozen && Froze == 0.0)
			{
				Froze = Place.Hour();
				AtNight = Place.Batches(TEXT("crushed_ore"));
			}
			if (Froze > 0.0 && !bFrozen && Thawed == 0.0)
			{
				Thawed = Place.Hour();
				TestEqual(TEXT("A frozen crusher crushes nothing"), Place.Batches(TEXT("crushed_ore")), AtNight);
			}
		}
		AddInfo(FString::Printf(TEXT("in the open: freezes at %.3f h with %lld batches done, runs again at %.3f h, %d times"), Froze, AtNight, Thawed, Place.Limits(Crusher).FreezeCount));
		TestTrue(TEXT("It freezes at five in the morning"), FMath::Abs(Froze - 29.0) < 0.01);
		TestTrue(TEXT("It runs again when the air is above -15 C, at 08:24"), FMath::Abs(Thawed - 32.4) < 0.02);
		TestEqual(TEXT("It freezes once"), Place.Limits(Crusher).FreezeCount, 1);
		TestTrue(TEXT("It works again after that"), Place.Batches(TEXT("crushed_ore")) > AtNight);
	}
	FPlace Place(*this);
	if (!Place.Init(8, 8, TEXT("timber_plank"), TEXT("timber_plank")))
	{
		return false;
	}
	Place.Door(false, 4, true);
	const int32 Crusher = Place.Machine(TEXT("crusher"), FIntVector(6, 0, 0), { TEXT("crushed_ore") });
	Place.Put(TEXT("hematite_ore"), 5000.0);
	const double Hours[5] = { 18.0, 22.0, 29.0, 32.0, 38.0 };
	const double Air[5] = { -3.76, -6.54, -15.19, -14.06, -1.27 };
	const double Felt[5] = { -0.97, -1.69, -11.19, -10.70, 3.21 };
	const int64 Batches[5] = { 4, 24, 54, 63, 90 };
	for (int32 Index = 0; Index < 5; ++Index)
	{
		Place.To(Hours[Index]);
		Place.Near(TEXT("a shed with its door open, air"), Place.Air(), Air[Index], 0.3);
		Place.Near(TEXT("what the crusher in it feels"), Place.Felt(Crusher), Felt[Index], 0.3);
		TestTrue(FString::Printf(TEXT("batches: %lld, the other program %lld"), Place.Batches(TEXT("crushed_ore")), Batches[Index]), FMath::Abs(Place.Batches(TEXT("crushed_ore")) - Batches[Index]) <= 1);
	}
	return true;
}

/** Between two heaters in a shut hut a crusher trips. An hour later the door is opened: it cools and starts again. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerTrippedCrusherTest, "AASim.PlayerCases.TripsAndStartsAgain", AASimTests::Flags)
bool FAAPlayerTrippedCrusherTest::RunTest(const FString& Parameters)
{
	using namespace AASimPlayerCases;
	FPlace Place(*this);
	if (!Place.Init(8, 8, TEXT("timber_plank"), TEXT("timber_plank")))
	{
		return false;
	}
	const int32 Door = Place.Door(false, 4, false);
	Place.Heater(FIntVector(0, 0, 0), FIntVector(2, 2, 3), 24000.0, 600.0);
	Place.Heater(FIntVector(3, 0, 0), FIntVector(2, 2, 3), 24000.0, 600.0);
	const int32 Crusher = Place.Machine(TEXT("crusher"), FIntVector(6, 0, 0), { TEXT("crushed_ore") });
	Place.Put(TEXT("hematite_ore"), 20000.0);
	while (Place.Hour() < 24.0 && Place.Limits(Crusher).State != EAAMachineState::Tripped && Place.Step()) {}
	Place.Near(TEXT("minutes after 17:00 until it trips"), (Place.Hour() - 17.0) * 60.0, 230.17, 1.0);
	Place.Near(TEXT("air when it trips"), Place.Air(), 86.14, 0.3);
	TestEqual(TEXT("Batches until then"), Place.Batches(TEXT("crushed_ore")), static_cast<int64>(14));
	Place.To(Place.Hour() + 1.0);
	Place.Near(TEXT("felt an hour later"), Place.Felt(Crusher), 96.91, 0.3);
	TestTrue(TEXT("It stands still that long"), Place.Limits(Crusher).State == EAAMachineState::Tripped && Place.Batches(TEXT("crushed_ore")) == 14);
	Place.World.Heat.SetOpeningOpen(Door, true);
	const int32 Opened = Place.Steps;
	while (Place.Steps - Opened < 3000 && Place.Limits(Crusher).State == EAAMachineState::Tripped && Place.Step()) {}
	Place.Near(TEXT("seconds with the door open until it runs"), (Place.Steps - Opened) * 0.1, 38.8, 1.0);
	Place.To(Place.Hour() + 1.0);
	Place.Near(TEXT("air an hour after that"), Place.Air(), 28.48, 0.3);
	Place.Near(TEXT("felt an hour after that"), Place.Felt(Crusher), 39.43, 0.3);
	TestTrue(TEXT("It works again"), Place.Batches(TEXT("crushed_ore")) >= 18);
	return true;
}

/** A kiln that burns bricks is told to make charcoal: the clay comes back, the hearth cools below 700 C by its shell alone, and the timber then heats itself. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerKilnChangesTest, "AASim.PlayerCases.KilnFromBricksToCharcoal", AASimTests::Flags)
bool FAAPlayerKilnChangesTest::RunTest(const FString& Parameters)
{
	using namespace AASimPlayerCases;
	FPlace Place(*this);
	if (!Place.Init(8, 8, TEXT("timber_plank"), TEXT("timber_plank")))
	{
		return false;
	}
	FAAProcessSystem& P = Place.World.Processes;
	const int32 Kiln = Place.Machine(TEXT("kiln"), FIntVector(0, 0, 0), { TEXT("bricks") });
	const int32 Timber = Place.Data.Items.Find(TEXT("timber"));
	Place.Put(TEXT("timber"), 2000.0);
	Place.Put(TEXT("clay"), 100.0);
	Place.To(19.0);
	Place.Near(TEXT("bricks: air"), Place.Air(), 14.01, 0.3);
	Place.Near(TEXT("bricks: hearth"), Place.Hearth(Kiln), 1050.0, 1.0);
	Place.Near(TEXT("bricks: timber burnt"), P.GetBurntKg(Kiln, Timber), 15.56, 0.05);
	Place.Near(TEXT("bricks: per cent of the batch"), P.GetMachine(Kiln).Progress * 100.0, 55.40, 0.2);
	TestTrue(TEXT("It is told to make charcoal"), P.SetRecipes(Kiln, { Place.Data.Recipes.Find(TEXT("charcoal")) }));
	TestEqual(TEXT("The clay is back"), P.Count(Place.Store, Place.Data.Items.Find(TEXT("clay"))), 100.0, 1.0e-6);
	const double Flue = P.GetFlueJoules();
	const int32 Changed = Place.Steps;
	while (Place.Steps - Changed < 3000 && P.GetMachine(Kiln).State != EAAProcessState::Running && Place.Step()) {}
	Place.Near(TEXT("seconds until charcoal begins"), (Place.Steps - Changed) * 0.1, 27.0, 0.5);
	Place.To(20.5);
	Place.Near(TEXT("charcoal: air"), Place.Air(), 12.02, 0.3);
	Place.Near(TEXT("charcoal: body"), Place.Body(Kiln), 59.13, 0.5);
	Place.To(22.0);
	Place.Near(TEXT("charcoal: air"), Place.Air(), 9.69, 0.3);
	Place.Near(TEXT("charcoal: hearth"), Place.Hearth(Kiln), 500.0, 1.0);
	Place.Near(TEXT("charcoal: up the flue, kJ"), (P.GetFlueJoules() - Flue) * 1.0e-3, 2017.8, 20.0);
	Place.Near(TEXT("no more timber burnt"), P.GetBurntKg(Kiln, Timber), 15.56, 0.05);
	TestEqual(TEXT("Batches of charcoal"), Place.Batches(TEXT("charcoal")), static_cast<int64>(2));
	return true;
}

/** Fires that run out of timber in the night and get new timber at five: a stove, and a kiln with a batch in hand. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerOutOfFuelTest, "AASim.PlayerCases.OutOfFuelAtNight", AASimTests::Flags)
bool FAAPlayerOutOfFuelTest::RunTest(const FString& Parameters)
{
	using namespace AASimPlayerCases;
	{
		FPlace Place(*this);
		if (!Place.Init(8, 8, TEXT("timber_plank"), TEXT("timber_plank")))
		{
			return false;
		}
		const int32 Stove = Place.Machine(TEXT("stove"), FIntVector(3, 3, 0), {});
		Place.Put(TEXT("timber"), 24.0);  // ten hours of it
		Place.To(22.0);
		Place.Near(TEXT("stove: air"), Place.Air(), 18.81, 0.3);
		Place.To(27.0);
		Place.Near(TEXT("stove: air when the timber ends"), Place.Air(), 14.10, 0.3);
		Place.To(27.01);
		TestTrue(TEXT("It has no fuel"), Place.World.Processes.GetMachine(Stove).State == EAAProcessState::NoFuel);
		Place.To(29.0);
		Place.Near(TEXT("stove: air two hours later"), Place.Air(), -8.88, 0.3);
		Place.Put(TEXT("timber"), 24.0);
		Place.To(30.0);
		Place.Near(TEXT("stove: air an hour after new timber"), Place.Air(), 2.86, 0.3);
		Place.To(34.0);
		Place.Near(TEXT("stove: air in the morning"), Place.Air(), 12.94, 0.3);
	}
	FPlace Place(*this);
	if (!Place.Init(8, 8, TEXT("timber_plank"), TEXT("timber_plank")))
	{
		return false;
	}
	FAAProcessSystem& P = Place.World.Processes;
	const int32 Kiln = Place.Machine(TEXT("kiln"), FIntVector(0, 0, 0), { TEXT("bricks") });
	Place.Put(TEXT("timber"), 44.0);
	Place.Put(TEXT("clay"), 3000.0);
	while (Place.Hour() < 28.0 && P.GetMachine(Kiln).State != EAAProcessState::NoFuel && Place.Step()) {}
	Place.Near(TEXT("kiln: minutes after 17:00 until it is too cold for bricks"), (Place.Hour() - 17.0) * 60.0, 388.0, 2.0);
	const double Progress = P.GetMachine(Kiln).Progress;
	Place.Near(TEXT("kiln: per cent of the batch in hand"), Progress * 100.0, 4.07, 0.3);
	Place.To(29.0);
	Place.Near(TEXT("kiln: air at five"), Place.Air(), -11.68, 0.3);
	Place.Near(TEXT("kiln: hearth at five"), Place.Hearth(Kiln), -2.2, 1.0);
	TestEqual(TEXT("The batch waits"), P.GetMachine(Kiln).Progress, Progress);
	Place.Put(TEXT("timber"), 100.0);
	const int32 Brought = Place.Steps;
	while (Place.Steps - Brought < 3000 && P.GetMachine(Kiln).State != EAAProcessState::Running && Place.Step()) {}
	Place.Near(TEXT("kiln: seconds until it goes on"), (Place.Steps - Brought) * 0.1, 33.8, 0.5);
	Place.To(31.0);
	Place.Near(TEXT("kiln: air at seven"), Place.Air(), 4.56, 0.3);
	Place.Near(TEXT("kiln: body at seven"), Place.Body(Kiln), 75.29, 0.5);
	Place.Near(TEXT("kiln: per cent of the batch"), P.GetMachine(Kiln).Progress * 100.0, 59.50, 0.3);
	return true;
}

/**
 * Whole evenings with everything at work, 17:00 to 07:30: bloomeries, crusher, press and assembler at one store, with
 * lists, fires, speeds and goods. A timber hut of 8 x 12 m with one bloomery; one of 8 x 8 m with two, where the
 * crusher and the press get so hot that they slow down, and whose door is opened at five in the morning.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPlayerWholeEveningsTest, "AASim.PlayerCases.WholeEvenings", AASimTests::Flags)
bool FAAPlayerWholeEveningsTest::RunTest(const FString& Parameters)
{
	using namespace AASimPlayerCases;
	struct FMoment
	{
		double Hour, Air, Bloomery, Crusher, Press, Assembler;
	};
	struct FEvening
	{
		int32 Depth;
		bool bTwo;
		double Ore, Crushed, Charcoal;
		TArray<FMoment> Moments;
		int64 Batches[5];
	};
	static const TCHAR* const Made[5] = { TEXT("crushed_ore"), TEXT("iron_bloom"), TEXT("wrought_iron"), TEXT("iron_plate_and_rod"), TEXT("frame") };
	const FEvening Evenings[2] = {
		{ 12, false, 260.0, 80.0, 150.0,
			{ { 18.0, 3.17, 19.6, 5.7, -2.5, -2.2 }, { 22.0, 23.77, 53.6, 21.1, 22.2, 13.6 }, { 26.0, 29.55, 58.2, 25.2, 31.5, 20.3 }, { 29.0, 29.04, 57.5, 24.5, 32.1, 19.4 }, { 31.5, 28.93, 57.4, 24.4, 32.2, 19.2 } },
			{ 5, 5, 5, 9, 4 } },
		{ 8, true, 1500.0, 300.0, 700.0,
			{ { 18.0, 15.49, 37.0, 19.0, 7.3, 6.9 }, { 22.0, 74.31, 117.0, 75.1, 66.4, 55.2 }, { 26.0, 87.10, 130.5, 85.6, 80.0, 68.8 }, { 29.0, 85.77, 130.0, 84.4, 79.1, 66.2 }, { 30.0, 26.18, 63.3, 28.1, 26.1, 11.5 }, { 31.5, 20.40, 56.9, 20.5, 20.4, 5.3 } },
			{ 30, 10, 4, 8, 3 } } };
	for (const FEvening& Evening : Evenings)
	{
		FPlace Place(*this);
		if (!Place.Init(8, Evening.Depth, TEXT("timber_plank"), TEXT("timber_plank")))
		{
			return false;
		}
		const int32 Door = Place.Door(false, Evening.Depth / 2, false);
		const int32 Bloomery = Place.Machine(TEXT("shaft_furnace"), FIntVector(0, 0, 0), { TEXT("iron_bloom") });
		const int32 Crusher = Place.Machine(TEXT("crusher"), FIntVector(6, 0, 0), { TEXT("crushed_ore") });
		const int32 Press = Place.Machine(TEXT("press"), FIntVector(0, Evening.Depth - 3, 0), { TEXT("iron_plate_and_rod"), TEXT("wrought_iron"), TEXT("copper_wire") });
		const int32 Assembler = Place.Machine(TEXT("assembler"), FIntVector(5, Evening.Depth - 3, 0), { TEXT("frame"), TEXT("coil") });
		if (Evening.bTwo)
		{
			Place.Machine(TEXT("shaft_furnace"), FIntVector(3, 0, 0), { TEXT("iron_bloom") });
		}
		Place.Put(TEXT("timber"), 500.0);
		Place.Put(TEXT("hematite_ore"), Evening.Ore);
		Place.Put(TEXT("crushed_hematite"), Evening.Crushed);
		Place.Put(TEXT("charcoal"), Evening.Charcoal);
		Place.Put(TEXT("iron_rod"), 24.0);
		const TCHAR* const Name = Evening.bTwo ? TEXT("two bloomeries") : TEXT("one bloomery");
		for (const FMoment& Moment : Evening.Moments)
		{
			Place.To(Moment.Hour);
			Place.Near(*FString::Printf(TEXT("%s: air"), Name), Place.Air(), Moment.Air, 0.5);
			Place.Near(*FString::Printf(TEXT("%s: felt by the bloomery"), Name), Place.Felt(Bloomery), Moment.Bloomery, 0.5);
			Place.Near(*FString::Printf(TEXT("%s: felt by the crusher"), Name), Place.Felt(Crusher), Moment.Crusher, 0.5);
			Place.Near(*FString::Printf(TEXT("%s: felt by the press"), Name), Place.Felt(Press), Moment.Press, 0.5);
			Place.Near(*FString::Printf(TEXT("%s: felt by the assembler"), Name), Place.Felt(Assembler), Moment.Assembler, 0.5);
			if (Evening.bTwo && Moment.Hour == 29.0)
			{
				Place.World.Heat.SetOpeningOpen(Door, true);
			}
		}
		for (int32 Index = 0; Index < 5; ++Index)
		{
			AddInfo(FString::Printf(TEXT("%s: %s %lld, the other program %lld"), Name, Made[Index], Place.Batches(Made[Index]), Evening.Batches[Index]));
			TestTrue(FString::Printf(TEXT("%s: batches of %s: %lld, the other program %lld"), Name, Made[Index], Place.Batches(Made[Index]), Evening.Batches[Index]), Place.Batches(Made[Index]) == Evening.Batches[Index]);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
