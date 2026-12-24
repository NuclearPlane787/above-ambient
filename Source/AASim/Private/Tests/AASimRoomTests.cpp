#include "AASimRoomTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, stage A2: worlds with rooms. What is simulated, the films, floors and grounds heat passes,
// walls that hold heat, sleeping and the energy books.

using namespace AASimRoomTests;

/**
 * Step by step against the reference program of the spec's tables (written independently, in Python):
 * the brick room of table 1 with a 10 kW heater, shut and with its door open. It is the same model, so the
 * numbers agree to the last digit it printed.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsReferenceTest, "AASim.Rooms.StepByStepAgainstTheReference", AASimTests::Flags)
bool FAARoomsReferenceTest::RunTest(const FString& Parameters)
{
	struct FRow
	{
		double Seconds, Mean, Heater, Above, Corner, SlabMiddle, SlabCorner, Walls, Floor, Flow, Opening;
	};
	const FRow Shut[] = {
		{ 0.1, -20.0000, -19.2653, -20.0000, -20.0000, -20.0000, -20.0000, 0.0, 0.0, 0.0, 0.0 },
		{ 0.2, -19.9993, -18.5330, -19.9805, -20.0000, -20.0000, -20.0000, 0.0, 0.0, 0.0, 0.0 },
		{ 1.0, -19.9708, -12.7573, -19.6921, -19.9992, -20.0000, -20.0000, 0.0, 0.0, 0.0, 0.0 },
		{ 10.0, -17.9826, 43.5007, -14.2456, -18.5599, -19.9980, -20.0000, 0.0, 0.0, 0.0, 0.0 },
		{ 100.0, -3.6591, 221.9972, 11.6031, -6.8241, -19.8982, -19.9940, 0.0, 0.0, 0.0, 0.0 },
		{ 3600.0, 17.3321, 257.6147, 33.8236, 14.4779, -15.0716, -19.3569, 0.0, 571.1, 0.0, 0.0 },
		{ 7200.0, 19.7621, 260.1004, 36.2604, 16.9286, -11.2136, -18.5626, 0.0, 589.3, 0.0, 0.0 },
	};
	const FRow Open[] = {
		{ 1.0, -19.9709, -12.7573, -19.6923, -19.9992, 0.0, 0.0, 0.0, 0.0, 0.0191, 0.8 },
		{ 10.0, -18.1647, 43.4800, -14.5029, -18.7218, 0.0, 0.0, 0.0, 51.6, 0.1511, 387.3 },
		{ 100.0, -10.5216, 215.7592, 3.3839, -12.7865, 0.0, 0.0, 0.0, 224.7, 0.3409, 4444.7 },
		{ 3600.0, -7.1891, 231.2557, 7.1468, -8.7411, 0.0, 0.0, 0.0, 265.4, 0.3950, 6916.9 },
		{ 7200.0, -7.1114, 231.3539, 7.2159, -8.6422, 0.0, 0.0, 0.0, 261.0, 0.3962, 6978.4 },
	};
	for (const bool bOpen : { false, true })
	{
		FWorld World;
		if (!World.Init(*this, RoomParams(-20.0, -20.0)))
		{
			return false;
		}
		World.Hut(FIntVector(0, 0, 0), 6, 6, 4, World.Brick);
		if (bOpen)
		{
			TestEqual(TEXT("The door is in"), World.Heat.AddOpening(FAAOpening::OnFaces(Box(3, 0, 0, 4, 1, 2), EAAAxis::Y, World.Brick, true)), 0);
		}
		TestEqual(TEXT("The heater is in"), World.Machine(Box(2, 2, 0, 3, 3, 1), 10000.0, 100.0), 0);
		TestEqual(TEXT("There is one room"), World.Heat.NumRooms(), 1);
		int32 Done = 0;
		for (const FRow& Row : bOpen ? MakeArrayView(Open) : MakeArrayView(Shut))
		{
			for (; Done < FMath::RoundToInt32(Row.Seconds * 10.0); ++Done)
			{
				World.Heat.Step(0.1f);
			}
			const FString What = FString::Printf(TEXT("%s after %.1f s: "), bOpen ? TEXT("Open") : TEXT("Shut"), Row.Seconds);
			const FAARoom& Room = World.Heat.GetRoom(0);
			AddInfo(FString::Printf(TEXT("%smean %.4f, heater %.4f, above it %.4f, corner %.4f, slab %.4f and %.4f, W: machines %.1f, walls %.1f, floor %.1f, openings %.1f, %.4f m3/s"), *What,
				Room.MeanKelvin - ZeroCelsius, World.Celsius(FIntVector(2, 2, 0)), World.Celsius(FIntVector(2, 2, 1)), World.Celsius(FIntVector(0, 0, 3)),
				World.Celsius(FIntVector(2, 2, -1)), World.Celsius(FIntVector(0, 0, -1)), Room.WattsFromMachines, Room.WattsThroughWalls, Room.WattsThroughFloor, Room.WattsThroughOpenings, Room.OutdoorAir));
			TestEqual(*(What + TEXT("mean of the air")), Room.MeanKelvin - ZeroCelsius, Row.Mean, 0.0002);
			TestEqual(*(What + TEXT("heater")), World.Celsius(FIntVector(2, 2, 0)), Row.Heater, 0.0005);
			TestEqual(*(What + TEXT("air above the heater")), World.Celsius(FIntVector(2, 2, 1)), Row.Above, 0.0002);
			TestEqual(*(What + TEXT("air in the far corner")), World.Celsius(FIntVector(0, 0, 3)), Row.Corner, 0.0002);
			if (!bOpen)
			{
				TestEqual(*(What + TEXT("slab under the heater")), World.Celsius(FIntVector(2, 2, -1)), Row.SlabMiddle, 0.0002);
				TestEqual(*(What + TEXT("slab in the corner")), World.Celsius(FIntVector(0, 0, -1)), Row.SlabCorner, 0.0002);
			}
			else
			{
				// The flow it printed is that of the state after the step; ours is the one the step was made with.
				TestEqual(*(What + TEXT("m3/s through the door")), Room.OutdoorAir, Row.Flow, Row.Seconds < 50.0 ? 0.0025 : 0.0005);
			}
			if (Row.Floor != 0.0)
			{
				TestEqual(*(What + TEXT("W into the floor")), -Room.WattsThroughFloor, Row.Floor, Row.Seconds < 50.0 ? 1.0 : 0.2);
			}
			if (Row.Opening > 100.0)
			{
				TestEqual(*(What + TEXT("W out of the door")), -Room.WattsThroughOpenings, Row.Opening, Row.Seconds < 50.0 ? 10.0 : 2.0);
			}
		}
		TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-9);
		TestEqual(TEXT("One substep was enough"), World.Heat.GetStats().Substeps, 1);
	}
	return true;
}

namespace
{
	/** Joules per second a cell gained over one step of Dt. */
	struct FGain
	{
		FWorld& World;
		TArray<FIntVector> Cells;
		TArray<double> Before;

		FGain(FWorld& InWorld, std::initializer_list<FIntVector> InCells) : World(InWorld), Cells(InCells)
		{
			for (const FIntVector& Cell : Cells)
			{
				Before.Add(World.Heat.GetEnergy(Cell));
			}
		}
		double Watts(int32 Index, double Dt = 0.1) const { return (World.Heat.GetEnergy(Cells[Index]) - Before[Index]) / static_cast<float>(Dt); }
	};

	/** A wall that conducts nothing and holds nothing, for boxes in which only one path is open. */
	int32 AddNothing(FWorld& World, const TCHAR* Name = TEXT("nothing"), double Conductivity = 0.0, double Thickness = 0.1, double HeatCapacity = 0.0, int32 Layers = 1)
	{
		FAAWallTable Types = World.Heat.GetWallTypes();
		FAAWallType Type;
		Type.Name = Name;
		Type.Conductivity = Conductivity;
		Type.Thickness = Thickness;
		Type.HeatCapacity = HeatCapacity;
		Type.Layers = Layers;
		const int32 Index = Types.Add(Type);
		return World.Heat.SetWallTypes(Types) ? Index : -1;
	}
}

/**
 * Every way heat can go, alone, against a calculation by hand from the spec's numbers: half cells of air
 * at 40 W/(m K), of a machine at 5 and of concrete at 1.4; films of 0.13 indoors and 0.04 outdoors; the floor's
 * 2.4 and the ground's 1.5 m2 K/W. One step of 0.1 s, then what each cell gained.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsPathsTest, "AASim.Rooms.EachPathByHand", AASimTests::Flags)
bool FAARoomsPathsTest::RunTest(const FString& Parameters)
{
	constexpr double AirHalf = 0.5 / 40.0;
	constexpr double BodyHalf = 0.5 / 5.0;
	const double SlabHalf = 0.5 / static_cast<double>(1.4f);
	constexpr double AirC = 1.2 * 1005.0 / 36.0;
	const auto Close = [this](const TCHAR* What, double Is, double Should) { TestEqual(What, Is, Should, 1.0e-6 * FMath::Max(FMath::Abs(Should), 1.0)); };

	// Air beside air, and what a room's mixing adds.
	{
		FAAHeatParams Params = RoomParams(0.0);
		Params.MixingSeconds = 0.0;
		FWorld World;
		if (!World.Init(*this, Params))
		{
			return false;
		}
		const int32 Nothing = AddNothing(World);
		World.Heat.SetWallsAround(Box(0, 0, 0, 2, 1, 1), Nothing);
		TestEqual(TEXT("A box of walls on all six sides is a room"), World.Heat.GetRoomAt(FIntVector(0, 0, 0)), 0);
		Close(TEXT("An air cell holds 33.5 J/K"), World.Heat.GetHeatCapacity(Box(0, 0, 0, 1, 1, 1)), AirC);
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 283.15f);
		FGain Gain(World, { FIntVector(0, 0, 0), FIntVector(1, 0, 0) });
		World.Heat.Step(0.1f);
		Close(TEXT("Air to air sideways: 40 W/K, given"), Gain.Watts(0), -10.0 / (2.0 * AirHalf));
		Close(TEXT("Air to air sideways: 40 W/K, taken"), Gain.Watts(1), 10.0 / (2.0 * AirHalf));
		TestEqual(TEXT("Nothing gets lost in a closed box"), World.Heat.GetEnergyLostToAmbient(), 0.0);
	}
	{
		FAAHeatParams Params = RoomParams(0.0);
		Params.AirConductivity = 0.0;  // so that only the mixing is left
		FWorld World;
		World.Init(*this, Params);
		World.Heat.SetWallsAround(Box(0, 0, 0, 4, 1, 1), AddNothing(World));
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 313.15f);  // 40 K above the other three: the mean is 10 K above
		FGain Gain(World, { FIntVector(0, 0, 0), FIntVector(1, 0, 0), FIntVector(3, 0, 0) });
		World.Heat.Step(0.1f);
		Close(TEXT("Mixing: C (mean - T) / 30 s, the warm cell"), Gain.Watts(0), AirC * -30.0 / 30.0);
		Close(TEXT("Mixing: C (mean - T) / 30 s, a cold one"), Gain.Watts(1), AirC * 10.0 / 30.0);
		Close(TEXT("...however far away it is"), Gain.Watts(2), AirC * 10.0 / 30.0);
	}

	// Warm air rises; cold air under warm air stays.
	{
		FAAHeatParams Params = RoomParams(0.0);
		Params.MixingSeconds = 0.0;
		FWorld World;
		World.Init(*this, Params);
		World.Heat.SetWallsAround(Box(0, 0, 0, 1, 1, 2), AddNothing(World));
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 278.15f);
		FGain Up(World, { FIntVector(0, 0, 0), FIntVector(0, 0, 1) });
		World.Heat.Step(0.1f);
		Close(TEXT("Warm air below: 40 W/K and 33.5 W/K of rising air"), Up.Watts(1), 5.0 * (40.0 + AirC));
		Close(TEXT("...out of the lower cell"), Up.Watts(0), -5.0 * (40.0 + AirC));
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 273.15f);
		World.Heat.SetTemperature(Box(0, 0, 1, 1, 1, 2), 278.15f);
		FGain Down(World, { FIntVector(0, 0, 0), FIntVector(0, 0, 1) });
		World.Heat.Step(0.1f);
		Close(TEXT("Warm air above: 40 W/K, no more"), Down.Watts(0), 5.0 * 40.0);
	}

	// Machines: to air, to each other, and in the open.
	{
		FAAHeatParams Params = RoomParams(0.0);
		Params.MixingSeconds = 0.0;
		FWorld World;
		World.Init(*this, Params);
		World.Heat.SetWallsAround(Box(0, 0, 0, 3, 1, 1), AddNothing(World));
		World.Machine(Box(0, 0, 0, 1, 1, 1), 0.0, 100.0);
		World.Machine(Box(1, 0, 0, 2, 1, 1), 0.0, 100.0);
		Close(TEXT("100 kg in one cell hold 100 x 490 / 36 J/K"), World.Heat.GetHeatCapacity(Box(0, 0, 0, 1, 1, 1)), 100.0 * 490.0 / 36.0);
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 293.15f);
		FGain Between(World, { FIntVector(0, 0, 0), FIntVector(1, 0, 0) });
		World.Heat.Step(0.1f);
		Close(TEXT("Machine to machine: 5 W/K"), Between.Watts(1), 20.0 / (2.0 * BodyHalf));
		World.Heat.SetTemperature(Box(0, 0, 0, 3, 1, 1), 273.15f);
		World.Heat.SetTemperature(Box(2, 0, 0, 3, 1, 1), 293.15f);
		FGain ToAir(World, { FIntVector(1, 0, 0), FIntVector(2, 0, 0) });
		World.Heat.Step(0.1f);
		Close(TEXT("Air to a machine: 8.889 W/K, no film"), ToAir.Watts(0), 20.0 / (AirHalf + BodyHalf));
		Close(TEXT("...and the air gave it"), ToAir.Watts(1), -20.0 / (AirHalf + BodyHalf));
	}
	{
		FWorld World;
		World.Init(*this, RoomParams(0.0));
		World.Machine(Box(0, 0, 0, 1, 1, 1), 0.0, 100.0);
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 283.15f);
		FGain Gain(World, { FIntVector(0, 0, 0) });
		World.Heat.Step(0.1f);
		Close(TEXT("A machine in the open: 8.889 W/K through each of its six sides"), Gain.Watts(0), -10.0 * 6.0 / (AirHalf + BodyHalf));
		Close(TEXT("...booked as gone to outdoor air"), World.Heat.GetBooks().ToOutdoorAir, 10.0 * 6.0 / (AirHalf + BodyHalf) * static_cast<double>(0.1f));
	}

	// A foundation: up to the air, to a machine and to outdoors, down to the ground, sideways.
	{
		FAAHeatParams Params = RoomParams(0.0, 0.0);
		Params.MixingSeconds = 0.0;
		FWorld World;
		World.Init(*this, Params);
		const int32 Nothing = AddNothing(World);
		World.Hut(FIntVector(0, 0, 1), 2, 1, 1, Nothing);
		TestEqual(TEXT("A foundation closes a room at the bottom"), World.Heat.GetRoomAt(FIntVector(1, 0, 1)), 0);
		Close(TEXT("A cell of concrete holds 58,667 J/K"), World.Heat.GetHeatCapacity(Box(0, 0, 0, 1, 1, 1)), 2400.0 * 880.0 / 36.0);
		World.Heat.SetTemperature(Box(0, 0, 1, 2, 1, 2), 293.15f);
		FGain Floor(World, { FIntVector(0, 0, 0), FIntVector(0, 0, 1) });
		World.Heat.Step(0.1f);
		const double AirToSlab = 1.0 / (AirHalf + 0.13 + 2.4 + SlabHalf);
		Close(TEXT("Air to the foundation under it: 0.345 W/K"), Floor.Watts(0), 20.0 * AirToSlab);
		Close(TEXT("...out of the air"), Floor.Watts(1), -20.0 * AirToSlab);
		Close(TEXT("...and in the room's watts, for both of its cells"), World.Heat.GetRoom(0).WattsThroughFloor, -2.0 * 20.0 * AirToSlab);

		World.Machine(Box(0, 0, 1, 1, 1, 2), 0.0, 100.0);
		World.Heat.SetTemperature(Box(0, 0, 0, 2, 1, 2), 273.15f);
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 253.15f);  // one cell of the slab 20 K colder than all the rest
		FGain Slab(World, { FIntVector(0, 0, 0), FIntVector(0, 0, 1), FIntVector(1, 0, 0) });
		World.Heat.Step(0.1f);
		const double MachineToSlab = 1.0 / (BodyHalf + 2.4 + SlabHalf);
		Close(TEXT("A machine to the foundation it stands on: 0.350 W/K, no film"), Slab.Watts(1), -20.0 * MachineToSlab);
		Close(TEXT("Along the foundation: 1.4 W/K"), Slab.Watts(2), -20.0 / (2.0 * SlabHalf));
		Close(TEXT("From the ground: 0.538 W/K"), Slab.Watts(0), 20.0 * (MachineToSlab + 1.0 / (2.0 * SlabHalf) + 1.0 / (SlabHalf + 1.5)));
	}
	{
		FWorld World;
		World.Init(*this, RoomParams(0.0, 0.0));
		World.Heat.AddFoundation(Box(0, 0, 0, 1, 1, 1));
		TestEqual(TEXT("Above a bare foundation there is no room"), World.Heat.NumRooms(), 0);
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 283.15f);
		FGain Gain(World, { FIntVector(0, 0, 0) });
		World.Heat.Step(0.1f);
		const double Up = 10.0 / (SlabHalf + 2.4 + 0.04);
		const double Down = 10.0 / (SlabHalf + 1.5);
		Close(TEXT("A bare foundation: through its floor to outdoors and down to the ground, nothing sideways"), Gain.Watts(0), -(Up + Down));
		const FAAHeatBooks Books = World.Heat.GetBooks();
		Close(TEXT("...one part booked to outdoor air"), Books.ToOutdoorAir / 0.1, Up);
		Close(TEXT("...the other to the ground"), Books.ToGround / 0.1, Down);
	}
	// A room under a foundation: its ceiling.
	{
		FAAHeatParams Params = RoomParams(0.0, 0.0);
		FWorld World;
		World.Init(*this, Params);
		const int32 Nothing = AddNothing(World);
		World.Heat.SetWallsAround(Box(0, 0, 0, 1, 1, 1), Nothing);
		World.Heat.ClearWall(FIntVector(0, 0, 1), EAAAxis::Z);
		World.Heat.AddFoundation(Box(0, 0, 1, 1, 1, 2));
		TestEqual(TEXT("A foundation closes a room at the top"), World.Heat.GetRoomAt(FIntVector(0, 0, 0)), 0);
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 293.15f);
		FGain Gain(World, { FIntVector(0, 0, 0), FIntVector(0, 0, 1) });
		World.Heat.Step(0.1f);
		Close(TEXT("Air to the foundation above it: half cells and one film"), Gain.Watts(1), 20.0 / (AirHalf + 0.13 + SlabHalf));
		TestEqual(TEXT("...and there is no ground under that one"), World.Heat.GetBooks().ToGround, 0.0);
	}

	// Walls. What the air loses in the first step is what goes into the first layer.
	for (const TCHAR* Name : { TEXT("brick"), TEXT("timber_plank"), TEXT("sheet_steel"), TEXT("insulated_panel") })
	{
		FAAHeatParams Params = RoomParams(0.0, 0.0);
		Params.MixingSeconds = 0.0;
		FWorld World;
		World.Init(*this, Params);
		const FAAWallTable& Types = World.Heat.GetWallTypes();
		const FAAWallType Type = Types[Types.Find(Name)];
		const double Layer = Type.Thickness / Type.Conductivity / Type.Layers;
		const int32 Nothing = AddNothing(World);
		World.Heat.SetWallsAround(Box(0, 0, 0, 2, 1, 1), Nothing);
		World.Heat.SetWall(FIntVector(0, 0, 0), EAAAxis::X, World.Heat.GetWallTypes().Find(Name));
		World.Machine(Box(1, 0, 0, 2, 1, 1), 0.0, 100.0);
		World.Heat.SetWall(FIntVector(2, 0, 0), EAAAxis::X, World.Heat.GetWallTypes().Find(Name));
		World.Heat.SetTemperature(Box(0, 0, 0, 2, 1, 1), 293.15f);
		const double Total = World.Heat.GetTotalEnergy();
		FGain Gain(World, { FIntVector(0, 0, 0), FIntVector(1, 0, 0) });
		World.Heat.Step(0.1f);
		const FString What = Name;
		Close(*(What + TEXT(": air to its first layer")), Gain.Watts(0), -20.0 / (AirHalf + 0.13 + 0.5 * Layer));
		Close(*(What + TEXT(": a machine right against it, through its own half cell and the same film")), Gain.Watts(1), -20.0 / (BodyHalf + 0.13 + 0.5 * Layer));
		TestEqual(*(What + TEXT(": it is all still in the wall")), World.Heat.GetTotalEnergy(), Total, 1.0e-3);
		Close(*(What + TEXT(": the room's watts have both")), World.Heat.GetRoom(0).WattsThroughWalls, Gain.Watts(0) + Gain.Watts(1));
		// A layer 20 K above outdoors, seen from outside.
		World.Heat.SetWallTemperature(Box(0, 0, 0, 1, 1, 1), EAAAxis::X, 293.15f);
		World.Heat.SetWallTemperature(Box(2, 0, 0, 3, 1, 1), EAAAxis::X, 273.15f);
		const double Lost = World.Heat.GetEnergyLostToAmbient();
		World.Heat.Step(0.1f);
		TestEqual(*(What + TEXT(": its last layer to outdoors")), (World.Heat.GetEnergyLostToAmbient() - Lost) / static_cast<double>(0.1f), 20.0 / (0.04 + 0.5 * Layer), 2.0e-3 * 20.0 / (0.04 + 0.5 * Layer));
	}
	// A wall that holds no heat is a resistance between two films.
	{
		FAAHeatParams Params = RoomParams(0.0, 0.0);
		FWorld World;
		World.Init(*this, Params);
		const int32 Nothing = AddNothing(World);
		const int32 Glass = AddNothing(World, TEXT("glass"), 1.0, 0.004);
		World.Heat.SetWallsAround(Box(0, 0, 0, 1, 1, 1), Nothing);
		World.Heat.SetWall(FIntVector(0, 0, 0), EAAAxis::X, Glass);
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 293.15f);
		FGain Gain(World, { FIntVector(0, 0, 0) });
		World.Heat.Step(0.1f);
		Close(TEXT("A wall that holds no heat passes it straight on"), Gain.Watts(0), -20.0 / (AirHalf + 0.13 + 0.004 + 0.04));
		Close(TEXT("...and GetFaceConductance says the same"), World.Heat.GetFaceConductance(FIntVector(0, 0, 0), EAAAxis::X), 1.0 / (AirHalf + 0.13 + 0.004 + 0.04));
	}
	return true;
}

/**
 * Walls hold heat. A single sheet of steel in the open cools as one lump does; a wall that has settled passes
 * what its whole resistance lets through, shows the surface temperatures that go with it on its two sides,
 * and holds what its layers hold at theirs; and brick takes its time: 363 kJ/(m2 K) / 36 behind its resistance.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsWallsTest, "AASim.Rooms.WallsHoldHeat", AASimTests::Flags)
bool FAARoomsWallsTest::RunTest(const FString& Parameters)
{
	{
		FWorld World;
		if (!World.Init(*this, RoomParams(-20.0)))
		{
			return false;
		}
		World.Heat.SetWall(FIntVector(5, 5, 5), EAAAxis::X, World.Steel);
		World.Heat.SetWallTemperature(Box(5, 5, 5, 6, 6, 6), EAAAxis::X, 353.15f);
		const double Ambient = World.Heat.GetParams().AmbientTemperature;
		const double Capacity = 7700.0 / 36.0;
		TestEqual(TEXT("1 m2 of sheet steel holds 7.7 kJ/K / 36"), World.Heat.GetTotalEnergy(), Capacity * static_cast<double>(353.15f), 1.0e-6);
		const double Conductance = 2.0 / (0.04 + 0.5 * 0.002 / 50.0);
		const double Keeps = 1.0 - Conductance * static_cast<double>(0.1f) / Capacity;
		float Shown = 0.0f;
		for (int32 Step = 1; Step <= 100; ++Step)
		{
			World.Heat.Step(0.1f);
			if (Step % 25 == 0)
			{
				const double Kelvin = World.Heat.GetTotalEnergy() / Capacity;
				TestEqual(TEXT("A sheet in the open cools by the same share every step"), Kelvin - Ambient, (static_cast<double>(353.15f) - Ambient) * std::pow(Keeps, Step), 1.0e-6);
				TestEqual(TEXT("...which is e to the minus t G / C, to 2 % of the start"), Kelvin - Ambient, 100.0 * std::exp(-Conductance * 0.1 * Step / Capacity), 2.0);
			}
		}
		TestTrue(TEXT("The sheet has a surface"), World.Heat.GetWallFaceTemperature(FIntVector(5, 5, 5), EAAAxis::X, false, Shown));
		TestEqual(TEXT("...as warm as the sheet itself, that thin is it"), static_cast<double>(Shown), World.Heat.GetTotalEnergy() / Capacity, 0.02);
		TestEqual(TEXT("What it lost went to outdoor air"), World.Heat.GetBooks().ToOutdoorAir, Capacity * static_cast<double>(353.15f) - World.Heat.GetTotalEnergy(), 1.0e-6);
	}
	// One brick wall between a room that a machine keeps warm and outdoors.
	for (const TCHAR* Name : { TEXT("brick"), TEXT("timber_plank"), TEXT("insulated_panel") })
	{
		FAAHeatParams Params = RoomParams(-20.0);
		FWorld World;
		World.Init(*this, Params);
		const int32 Kind = World.Heat.GetWallTypes().Find(Name);
		const FAAWallType Type = World.Heat.GetWallTypes()[Kind];
		const int32 Nothing = AddNothing(World);
		World.Heat.SetWallsAround(Box(0, 0, 0, 2, 1, 1), Nothing);
		World.Heat.SetWall(FIntVector(2, 0, 0), EAAAxis::X, Kind);
		const double Watts = 20.0;
		World.Machine(Box(0, 0, 0, 1, 1, 1), Watts, 10.0);
		const double Resistance = Type.Thickness / Type.Conductivity;
		const double Capacity = Type.HeatCapacity;
		// At most this long is its time constant: all that is held behind the whole of its resistance.
		const double Tau = (Capacity + 10.0 * 490.0 / 36.0 + 2.0 * 33.5) * (Resistance + 0.2);
		World.Run(FMath::CeilToDouble(Tau * 12.0));
		const FString What = Name;
		AddInfo(FString::Printf(TEXT("%s: holds %.0f J/(m2 K), settled within %.0f s"), Name, Capacity, Tau * 12.0));
		const double Outdoors = World.Heat.GetParams().AmbientTemperature;
		TestEqual(*(What + TEXT(": settled, it passes what the machine gives")), World.Heat.GetRoom(0).WattsThroughWalls, -Watts, 0.01);
		const double Air = World.Heat.GetTemperature(FIntVector(1, 0, 0));
		TestEqual(*(What + TEXT(": and the air stands where its whole resistance puts it")), Air - Outdoors, Watts * (0.5 / 40.0 + 0.13 + Resistance + 0.04), 0.02);
		float Inside = 0.0f, Outside = 0.0f;
		TestTrue(*(What + TEXT(": it has a surface inside")), World.Heat.GetWallFaceTemperature(FIntVector(1, 0, 0), EAAAxis::X, true, Inside));
		TestTrue(*(What + TEXT(": and one outside")), World.Heat.GetWallFaceTemperature(FIntVector(2, 0, 0), EAAAxis::X, false, Outside));
		TestEqual(*(What + TEXT(": the surface inside, one film below the air")), static_cast<double>(Inside), Air - Watts * (0.5 / 40.0 + 0.13), 0.02);
		TestEqual(*(What + TEXT(": the surface outside, one film above outdoors")), static_cast<double>(Outside), Outdoors + Watts * 0.04, 0.02);
		// What the wall holds: its layers lie evenly between the two surfaces.
		const double Cells = World.Heat.GetEnergy(FIntVector(0, 0, 0)) + World.Heat.GetEnergy(FIntVector(1, 0, 0));
		TestEqual(*(What + TEXT(": it holds the mean of its two surfaces")), World.Heat.GetTotalEnergy() - Cells, Capacity * 0.5 * (static_cast<double>(Inside) + Outside), Capacity * 0.02);
		TestFalse(*(What + TEXT(": where there is no wall there is no surface")), World.Heat.GetWallFaceTemperature(FIntVector(7, 7, 7), EAAAxis::X, false, Inside));
		TestEqual(*(What + TEXT(": the books close")), World.BooksOff(), 0.0, 1.0e-9);
	}
	return true;
}

/** At 10 steps a second and 1 m cells one step is one substep, for every wall and every machine of the data; at 0.5 m it takes four and the hut is about as warm. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsSubstepTest, "AASim.Rooms.OneSubstepAtTenHertz", AASimTests::Flags)
bool FAARoomsSubstepTest::RunTest(const FString& Parameters)
{
	FAAJsonValue Root;
	FString Error;
	if (!AASim::LoadJsonFile(FPaths::Combine(AASim::GetDataDir(), TEXT("machines.json")), Root, Error))
	{
		AddError(Error);
		return false;
	}
	FWorld World;
	if (!World.Init(*this, RoomParams(-17.0)))
	{
		return false;
	}
	TestTrue(TEXT("An empty world takes any step there is"), World.Heat.CanStep(AALimits::MaxStepSeconds));
	const FAAWallTable& Types = World.Heat.GetWallTypes();
	for (int32 Type = 0; Type < Types.Num(); ++Type)
	{
		World.Hut(FIntVector(20 * Type, 0, 1), 6, 6, 4, Type);
	}
	int32 Machines = 0;
	if (const FAAJsonValue* List = Root.Find(TEXT("types")))
	{
		for (const FAAJsonValue& Entry : List->Items)
		{
			double HeatMass = 0.0;
			if (!Entry.GetNumber(TEXT("heat_mass_kg"), HeatMass))
			{
				continue;  // a stand-in without a body of its own
			}
			// Over as many cells as the largest machine has, so its cells hold as little as they ever do.
			TestTrue(TEXT("A machine of the data stands"), World.Machine(Box(20 * (Machines % Types.Num()), 10 + 5 * Machines, 1, 20 * (Machines % Types.Num()) + 3, 13 + 5 * Machines, 3), 1000.0, HeatMass) >= 0);
			++Machines;
		}
	}
	TestTrue(TEXT("The data gives machines a heat mass"), Machines >= 5);
	World.Heat.Step(0.1f);
	AddInfo(FString::Printf(TEXT("The longest step without substeps is %.4f s"), World.Heat.GetMaxStableDt()));
	TestEqual(TEXT("One substep"), World.Heat.GetStats().Substeps, 1);
	TestTrue(TEXT("...with a tenth to spare at least"), World.Heat.GetMaxStableDt() >= 0.11);

	// The hut of table 1 (timber, 10 kW) at half the cell size, with everything in the same place.
	double Celsius[2] = {};
	int32 Substeps[2] = {};
	for (int32 Fine = 0; Fine < 2; ++Fine)
	{
		const int32 N = Fine + 1;  // cells to a metre
		FWorld Hut;
		Hut.Init(*this, RoomParams(-20.0, -20.0, 1.0f / N));
		Hut.Hut(FIntVector(0, 0, 0), 6 * N, 6 * N, 4 * N, Hut.Timber);
		if (N > 1)
		{
			Hut.Heat.AddFoundation(Box(0, 0, -N, 6 * N, 6 * N, 0));  // a metre thick here too
		}
		Hut.Machine(Box(2 * N, 2 * N, 0, 3 * N, 3 * N, N), 10000.0, 100.0);
		Hut.Run(1200.0);
		Celsius[Fine] = Hut.RoomCelsius(FIntVector(0, 0, 0));
		Substeps[Fine] = Hut.Heat.GetStats().Substeps;
		TestEqual(TEXT("The books close at any cell size"), Hut.BooksOff(), 0.0, 1.0e-9);
	}
	AddInfo(FString::Printf(TEXT("After 1,200 s: %.2f C with 1 m cells (%d substep), %.2f C with 0.5 m cells (%d)"), Celsius[0], Substeps[0], Celsius[1], Substeps[1]));
	TestEqual(TEXT("Four substeps at 0.5 m"), Substeps[1], 4);
	TestEqual(TEXT("Half the cell size, about the same hut"), Celsius[1], Celsius[0], 3.0);
	return true;
}

/**
 * What is at rest sleeps and costs nothing. The clock's slow change of the outdoor temperature wakes it only
 * once it adds up to 0.05 K; a machine that starts, a door that opens, heat that is put in and anything that
 * is built wake it at once. A world that may sleep ends up where one that may not does.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsSleepTest, "AASim.Rooms.Sleeping", AASimTests::Flags)
bool FAARoomsSleepTest::RunTest(const FString& Parameters)
{
	FAAHeatParams Params = RoomParams(-10.0, -10.0);
	Params.bEnableSleeping = true;
	FWorld World;
	if (!World.Init(*this, Params))
	{
		return false;
	}
	const auto Asleep = [&World] { const FAAHeatStats Stats = World.Heat.GetStats(); return Stats.NumAwake == 0 && Stats.NumAsleep > 0; };
	const auto Settle = [&World, &Asleep](int32 MaxSteps = 20000)
	{
		int32 Steps = 0;
		for (; Steps < MaxSteps && !Asleep(); ++Steps)
		{
			World.Heat.Step(0.1f);
		}
		return Steps;
	};
	World.Hut(FIntVector(0, 0, 0), 4, 4, 3, World.Steel);
	const int32 Door = World.Heat.AddOpening(FAAOpening::OnFaces(Box(1, 0, 0, 2, 1, 2), EAAAxis::Y, World.Steel));
	const int32 Machine = World.Machine(Box(2, 2, 0, 3, 3, 1), 0.0, 100.0);
	TestFalse(TEXT("Something new is awake"), Asleep());
	TestEqual(TEXT("A hut as cold as outdoors falls asleep after 64 quiet steps"), Settle(), 64);
	const uint64 Hash = World.Heat.ComputeStateHash();
	const double Energy = World.Heat.GetTotalEnergy();
	World.Run(100.0);
	TestEqual(TEXT("Asleep, nothing changes"), World.Heat.GetTotalEnergy(), Energy);
	TestTrue(TEXT("...but the number of steps"), World.Heat.ComputeStateHash() != Hash);

	// The clock: 0.01 K at a time.
	const float Start = World.Heat.GetParams().AmbientTemperature;
	for (int32 Change = 1; Change <= 4; ++Change)
	{
		World.Heat.SetAmbientTemperature(Start + 0.01f * Change);
		World.Heat.Step(0.1f);
		TestTrue(TEXT("A change of the outdoor temperature by less than 0.05 K wakes nothing"), Asleep());
	}
	World.Heat.SetAmbientTemperature(Start + 0.051f);
	World.Heat.Step(0.1f);
	TestFalse(TEXT("0.05 K since it fell asleep do"), Asleep());
	World.Heat.SetAmbientTemperature(Start);
	Settle();
	World.Heat.SetAmbientTemperature(Start - 0.2f);
	World.Heat.Step(0.1f);
	TestFalse(TEXT("So does a larger step, downwards as well"), Asleep());
	World.Heat.SetAmbientTemperature(Start);

	// What wakes it at once.
	const auto Wakes = [&](const TCHAR* What, TFunctionRef<void()> Do)
	{
		TestTrue(*FString::Printf(TEXT("Asleep again before: %s"), What), Settle() < 20000);
		Do();
		World.Heat.Step(0.1f);
		TestFalse(*FString::Printf(TEXT("Awake after: %s"), What), Asleep());
	};
	Wakes(TEXT("heat put into the air"), [&] { World.Heat.AddHeat(Box(0, 0, 0, 1, 1, 1), 1000.0); });
	Wakes(TEXT("a temperature set by hand"), [&] { World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 280.0f); });
	Wakes(TEXT("a warm wall"), [&] { World.Heat.SetWallTemperature(Box(0, 0, 0, 1, 1, 1), EAAAxis::X, 280.0f); });
	Wakes(TEXT("a machine that starts"), [&] { World.Heat.SetMachineWatts(Machine, 50.0f); });
	World.Heat.SetMachineWatts(Machine, 0.0f);
	Wakes(TEXT("a recipe's heat"), [&] { World.Heat.AddMachineHeat(Machine, 1000.0); });
	Wakes(TEXT("a door that opens"), [&] { World.Heat.SetOpeningOpen(Door, true); });
	Wakes(TEXT("a wall that is built on it"), [&] { World.Heat.SetWall(FIntVector(4, 0, 0), EAAAxis::Y, World.Brick); World.Heat.SetWall(FIntVector(0, 0, 0), EAAAxis::X, World.Brick); });
	Wakes(TEXT("a warmer ground"), [&] { World.Heat.SetDeepGroundTemperature(265.0f); });
	TestEqual(TEXT("The books close through all of it"), World.BooksOff(1000.0), 0.0, 1.0e-9);

	// A hut that lives through cold and warm hours, with and without sleep.
	double Celsius[2] = {};
	int64 Slept = 0;
	for (int32 Sleep = 0; Sleep < 2; ++Sleep)
	{
		Params.bEnableSleeping = Sleep != 0;
		FWorld Hut;
		Hut.Init(*this, Params);
		Hut.Heat.SetWallsAround(Box(0, 0, 0, 4, 4, 3), Hut.Steel);
		const int32 Heater = Hut.Machine(Box(2, 2, 0, 3, 3, 1), 500.0, 100.0);
		for (int32 Step = 0; Step < 30000; ++Step)
		{
			// Outdoors changes in the first and in the third thousand seconds; the heater goes off at half time.
			const int32 Hour = Step / 10000;
			if (Hour != 1 && Step % 10 == 0)
			{
				Hut.Heat.SetAmbientTemperature(263.15f + 3.0f * FMath::Sin(0.001f * Step));
			}
			Hut.Heat.SetMachineEnabled(Heater, Step < 15000);
			Hut.Heat.Step(0.1f);
			Slept += Hut.Heat.GetStats().NumAsleep;
		}
		Celsius[Sleep] = Hut.RoomCelsius(FIntVector(0, 0, 0));
	}
	AddInfo(FString::Printf(TEXT("After 3,000 s: %.4f C awake throughout, %.4f C with sleep, asleep for %lld of 30,000 steps"), Celsius[0], Celsius[1], Slept));
	TestTrue(TEXT("It did sleep"), Slept > 1000);
	TestEqual(TEXT("Sleep changes nothing that anyone could feel"), Celsius[1], Celsius[0], 0.02);
	return true;
}

/**
 * The energy books: over a long run with everything in it, and through building, removing, opening and
 * absurd machines, what is there is what came in less what went out, to a billionth.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsBooksTest, "AASim.Rooms.BooksClose", AASimTests::Flags)
bool FAARoomsBooksTest::RunTest(const FString& Parameters)
{
	FWorld World;
	if (!World.Init(*this, RoomParams(-15.0)))
	{
		return false;
	}
	double Given = 0.0;
	double Worst = 0.0;
	const auto Check = [&](const TCHAR* What)
	{
		const double Off = World.BooksOff(Given);
		Worst = FMath::Max(Worst, FMath::Abs(Off));
		TestEqual(What, Off, 0.0, 1.0e-9);
	};
	TestEqual(TEXT("An empty world holds nothing"), World.Heat.GetTotalEnergy(), 0.0);
	World.Hut(FIntVector(0, 0, 1), 8, 6, 4, World.Timber);
	const int32 Door = World.Heat.AddOpening(FAAOpening::OnFaces(Box(3, 0, 1, 4, 1, 3), EAAAxis::Y, World.Timber));
	const int32 Vent = World.Heat.AddOpening(FAAOpening::OnFaces(Box(3, 3, 5, 4, 5, 6), EAAAxis::Z, World.Timber));
	Check(TEXT("A new hut: walls, foundation and air that came with it"));
	TestTrue(TEXT("...all of it booked as building"), World.Heat.GetBooks().FromBuilding > 0.0 && World.Heat.GetBooks().Lost() == 0.0);
	const int32 Stove = World.Machine(Box(5, 3, 1, 6, 4, 2), 10000.0, 100.0);
	World.Machine(Box(0, 0, 1, 2, 2, 4), 18000.0, 600.0);
	World.Run(300.0);
	Check(TEXT("300 s of two fires"));
	World.Heat.SetOpeningOpen(Door, true);
	World.Heat.SetOpeningOpen(Vent, true);
	World.Run(300.0);
	Check(TEXT("300 s with a draught"));
	const FAAHeatBooks Books = World.Heat.GetBooks();
	TestTrue(TEXT("Heat went every way there is"), Books.FromMachines > 0.0 && Books.ToOutdoorAir > 0.0 && Books.ThroughOpenings > 0.0 && Books.ToGround != 0.0);
	TestEqual(TEXT("The machines' heat is their watts times the time"), Books.FromMachines, 28000.0 * 600.0, 10.0);
	Given += World.Heat.AddHeat(Box(0, 0, 1, 8, 6, 5), 1.0e6);
	Given += World.Heat.AddHeatAsLump(Box(0, 0, 0, 8, 6, 5), -2.0e6);
	Given += World.Heat.AddHeat(Box(-3, -3, 1, 2, 2, 3), 5.0e5);  // partly outdoors: that part is gone at once
	Check(TEXT("Heat put in and taken out by hand"));
	World.Heat.SetTemperature(Box(4, 0, 1, 8, 6, 3), 300.0f);
	World.Heat.SetWallTemperature(Box(0, 0, 1, 1, 6, 5), EAAAxis::X, 280.0f);
	World.Heat.SetWalls(Box(8, 0, 1, 9, 6, 5), EAAAxis::X, World.Brick);  // timber out, brick in
	Check(TEXT("Temperatures set, a wall replaced"));
	World.Run(50.0);
	World.Heat.ClearWalls(Box(8, 0, 1, 9, 6, 5), EAAAxis::X);
	TestEqual(TEXT("The room is gone"), World.Heat.NumRooms(), 0);
	Check(TEXT("A side torn down: the warm air is gone, and booked"));
	World.Run(50.0);
	World.Hut(FIntVector(0, 0, 1), 8, 6, 4, World.Panel);
	World.Heat.RemoveMachine(Stove);
	World.Run(50.0);
	Check(TEXT("Closed again, one machine fewer"));
	World.Heat.RemoveFoundation(Box(0, 0, 0, 4, 6, 1));
	World.Run(50.0);
	Check(TEXT("Half the foundation gone, and with it the room"));
	World.Heat.AddFoundation(Box(0, 0, 0, 4, 6, 1));
	World.Run(50.0);
	double Lot = 5.0e4 * 1000.0;  // a glowing lot of 1,000 J/K at 50,000 K
	const double LotBefore = Lot;
	const double ToCell = World.Heat.ExchangeWithCell(FIntVector(4, 3, 2), 1000.0, Lot, 100.0, 0.1);
	const double ToOutdoors = World.Heat.ExchangeWithCell(FIntVector(50, 3, 2), 1000.0, Lot, 100.0, 0.1);
	TestTrue(TEXT("A lot gives heat to a room's air, and to outdoor air"), ToCell > 0.0 && ToOutdoors > 0.0);
	TestEqual(TEXT("...and what they took is what it lost"), LotBefore - Lot, ToCell + ToOutdoors, 1.0e-6);
	Check(TEXT("A hot lot"));

	// Machines beyond reason: a cell stops at 0 K and at the highest temperature there is.
	const int32 Cooler = World.Machine(Box(6, 1, 1, 7, 2, 2), -static_cast<double>(AALimits::MaxMachineWatts), 100.0);
	World.Run(5.0);
	Check(TEXT("A machine that takes a gigawatt out"));
	TestTrue(TEXT("Nothing is below 0 K"), World.Heat.GetTemperature(FIntVector(6, 1, 1)) >= 0.0f && World.Heat.GetTemperature(FIntVector(6, 2, 1)) >= 0.0f);
	World.Heat.SetMachineWatts(Cooler, AALimits::MaxMachineWatts);
	World.Run(5.0);
	TestTrue(TEXT("Nothing is above the highest temperature"), World.Heat.GetTemperature(FIntVector(6, 1, 1)) <= AALimits::MaxTemperature && World.Heat.GetTemperature(FIntVector(6, 1, 1)) > 1.0e5f);
	const double Off = World.BooksOff(Given);
	Worst = FMath::Max(Worst, FMath::Abs(Off));
	TestEqual(TEXT("A machine that gives a gigawatt"), Off, 0.0, 1.0e-9);
	AddInfo(FString::Printf(TEXT("The books were never off by more than %.2e of what the world holds"), Worst));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
