#include "AASimRoomTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, A4 and A7: machines go by the air that touches them; they can be taken away; and what the game reads.

using namespace AASimRoomTests;

namespace
{
	/** The clock's outdoor temperature: see AASimRoomTableTests.cpp. */
	double OutdoorCelsius(double Hour)
	{
		const double Since5 = std::fmod(Hour - 5.0 + 48.0, 24.0);
		return Since5 <= 9.0 ? -12.0 - 8.0 * std::cos(UE_DOUBLE_PI * Since5 / 9.0) : -12.0 + 8.0 * std::cos(UE_DOUBLE_PI * (Since5 - 9.0) / 15.0);
	}

	FAAMachineThresholds Thresholds(float Cold, float Freeze, float Margin, float Warn = 70.0f, float Trip = 90.0f, float Reset = 50.0f)
	{
		const float Zero = static_cast<float>(ZeroCelsius);
		FAAMachineThresholds Result;
		Result.TWarn = Warn + Zero;
		Result.TTrip = Trip + Zero;
		Result.TReset = Reset + Zero;
		Result.TCold = Cold + Zero;
		Result.TFreeze = Freeze + Zero;
		Result.FreezeResetMargin = Margin;
		return Result;
	}
}

/**
 * What a machine feels is the mean of the air cells that touch its sides and its top, each face once: not the
 * cells under it, not what is behind a wall, an outdoor cell with the outdoor temperature. With no air at it, itself.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsFeltTest, "AASim.Rooms.MachinesFeelTheAir", AASimTests::Flags)
bool FAARoomsFeltTest::RunTest(const FString& Parameters)
{
	FWorld World;
	if (!World.Init(*this, RoomParams(-20.0)))
	{
		return false;
	}
	FAAHeatWorld& Heat = World.Heat;
	World.Hut(FIntVector(0, 0, 0), 5, 5, 4, World.Brick);
	const auto Felt = [&](int32 Machine) { return static_cast<double>(Heat.GetMachine(Machine).MeanTemperature) - ZeroCelsius; };
	// Every air cell at a temperature of its own, so that the sum tells which ones count.
	const auto Warmth = [](const FIntVector& Cell) { return 10.0 + Cell.X + 7.0 * Cell.Y + 0.5 * Cell.Z; };
	const auto SetAir = [&]
	{
		for (int32 Z = 0; Z < 4; ++Z)
		{
			for (int32 Y = 0; Y < 5; ++Y)
			{
				for (int32 X = 0; X < 5; ++X)
				{
					Heat.SetTemperature(CellBox(FIntVector(X, Y, Z)), static_cast<float>(Warmth(FIntVector(X, Y, Z)) + ZeroCelsius));
				}
			}
		}
	};
	SetAir();
	// 2 x 1 x 2 cells in the corner (0, 0): two faces on +X, four on +Y, two on top. The others are walls and floor.
	const int32 Corner = World.Machine(Box(0, 0, 0, 2, 1, 2), 0.0, 400.0);
	double Sum = 0.0;
	for (const FIntVector& Cell : { FIntVector(2, 0, 0), FIntVector(2, 0, 1), FIntVector(0, 1, 0), FIntVector(1, 1, 0), FIntVector(0, 1, 1), FIntVector(1, 1, 1), FIntVector(0, 0, 2), FIntVector(1, 0, 2) })
	{
		Sum += Warmth(Cell);
	}
	TestEqual(TEXT("A machine in a corner feels the eight cells at its open sides and top"), Felt(Corner), Sum / 8.0, 1.0e-3);
	TestEqual(TEXT("...its body is as warm as the air it replaced"), static_cast<double>(Heat.GetMachine(Corner).BodyTemperature) - ZeroCelsius, 0.25 * (Warmth(FIntVector(0, 0, 0)) + Warmth(FIntVector(1, 0, 0)) + Warmth(FIntVector(0, 0, 1)) + Warmth(FIntVector(1, 0, 1))), 1.0e-3);
	// A wall beside it takes that side away; another machine too.
	const int32 Beside = World.Machine(Box(2, 0, 0, 3, 1, 1), 0.0, 100.0);
	Heat.SetWalls(Box(0, 1, 0, 2, 2, 1), EAAAxis::Y, World.Steel);
	SetAir();
	World.Heat.SetMachineColdBand(Corner, 0.0f, 0.0f, 0.0f);  // reads the temperature without a step
	Sum = 0.0;
	for (const FIntVector& Cell : { FIntVector(2, 0, 1), FIntVector(0, 1, 1), FIntVector(1, 1, 1), FIntVector(0, 0, 2), FIntVector(1, 0, 2) })
	{
		Sum += Warmth(Cell);
	}
	Heat.Step(0.0001f);
	TestEqual(TEXT("A wall and a machine at its sides: five cells are left"), Felt(Corner), Sum / 5.0, 2.0e-2);
	// Half indoors: a machine through a wall. Its outer half has five faces to outdoors: ends, two sides and top.
	const int32 Through = World.Machine(Box(4, 4, 0, 5, 5, 1), 0.0, 100.0);
	const int32 Outside = World.Machine(Box(5, 4, 0, 6, 5, 1), 0.0, 100.0);
	Heat.ClearWall(FIntVector(5, 4, 0), EAAAxis::X);  // the wall between the two: they close the hole themselves? No: a machine is no wall.
	TestEqual(TEXT("A hole behind a machine is a hole"), Heat.GetRoomAt(FIntVector(2, 2, 2)), -1);
	Heat.SetWall(FIntVector(5, 4, 0), EAAAxis::X, World.Brick);
	TestEqual(TEXT("...closed again"), Heat.GetRoomAt(FIntVector(2, 2, 2)), 0);
	Heat.SetTemperature(Box(0, 0, 0, 5, 5, 4), 300.0f);
	Heat.Step(0.0001f);
	TestEqual(TEXT("One in the open feels the outdoor air"), Felt(Outside), -20.0, 1.0e-3);
	TestEqual(TEXT("...one indoors the room's"), static_cast<double>(Heat.GetMachine(Through).MeanTemperature), 300.0, 1.0e-2);
	// Walled in on all sides, it feels itself.
	const int32 Buried = World.Machine(Box(10, 10, 0, 12, 11, 1), 0.0, 100.0);
	Heat.SetWallsAround(Box(10, 10, 0, 12, 11, 1), World.Brick);
	Heat.SetTemperature(Box(10, 10, 0, 12, 11, 1), 350.0f);
	Heat.Step(0.0001f);
	TestEqual(TEXT("One without any air feels its own body"), static_cast<double>(Heat.GetMachine(Buried).MeanTemperature), 350.0, 1.0e-2);
	TestTrue(TEXT("(...)"), Beside >= 0);

	// Against the reference program: the huts of table 4, C at each machine at these times, printed to one decimal.
	struct FHut
	{
		int32 W, D;
		bool bDoor, bVent;
		double Felt[5][4];  // bloomery, crusher, press, assembler, second bloomery; 18:00, 22:00, 05:00, 14:00
	};
	const FHut Huts[] = {
		{ 8, 8, false, false, { { 54.8, 124.1, 141.2, 151.2 }, { 25.2, 77.7, 94.2, 104.2 }, { 19.2, 70.2, 87.4, 97.4 }, { 15.3, 60.7, 75.4, 85.6 }, { 47.7, 111.6, 128.7, 138.7 } } },
		{ 8, 12, true, false, { { 42.7, 66.4, 59.8, 75.2 }, { 16.0, 28.2, 21.4, 36.0 }, { 3.6, 10.0, 3.0, 17.0 }, { 1.6, 4.3, -3.3, 11.2 }, { 36.6, 56.5, 49.8, 64.9 } } },
		{ 8, 12, true, true, { { 32.0, 41.8, 34.2, 50.9 }, { 9.1, 10.6, 2.9, 18.6 }, { -0.4, -1.2, -8.8, 6.2 }, { -2.4, -6.2, -14.0, 1.4 }, { 26.9, 33.7, 26.0, 42.4 } } },
		{ 12, 12, false, false, { { 39.0, 82.1, 85.2, 93.8 }, { 10.5, 37.3, 39.8, 48.0 }, { 7.5, 34.4, 37.9, 46.0 }, { 4.6, 25.7, 26.7, 35.4 }, { 33.8, 70.8, 73.5, 81.8 } } },
	};
	double Worst = 0.0;
	for (const FHut& Hut : Huts)
	{
		FWorld Place;
		Place.Init(*this, RoomParams(OutdoorCelsius(17.0)));
		const int32 W = Hut.W;
		const int32 D = Hut.D;
		Place.Hut(FIntVector(0, 0, 0), W, D, 4, Place.Timber);
		Place.Heat.AddOpening(FAAOpening::OnFaces(Box(0, D / 2, 0, 1, D / 2 + 1, 2), EAAAxis::X, Place.Timber, Hut.bDoor));
		Place.Heat.AddOpening(FAAOpening::OnFaces(Box(W / 2, D / 2, 4, W / 2 + 1, D / 2 + 2, 5), EAAAxis::Z, Place.Timber, Hut.bVent));
		Place.Machine(Box(0, 0, 0, 2, 2, 3), 18000.0, 600.0);
		Place.Machine(Box(W - 2, 0, 0, W, 3, 2), 750.0, 1200.0);
		Place.Machine(Box(0, D - 3, 0, 2, D - 1, 3), 4800.0, 1600.0);
		Place.Machine(Box(W - 3, D - 3, 0, W, D, 2), 1200.0, 600.0);
		Place.Machine(Box(W / 2 - 1, 0, 0, W / 2 + 1, 2, 3), 18000.0, 600.0);
		const int32 Hours[5] = { 17, 18, 22, 29, 38 };
		for (int32 Time = 0; Time < 4; ++Time)
		{
			for (int32 Step = Hours[Time] * 1000; Step < Hours[Time + 1] * 1000; ++Step)
			{
				Place.Heat.SetAmbientTemperature(static_cast<float>(OutdoorCelsius(Step / 1000.0) + ZeroCelsius));
				Place.Heat.Step(0.1f);
			}
			for (int32 Machine = 0; Machine < 5; ++Machine)
			{
				const double Is = static_cast<double>(Place.Heat.GetMachine(Machine).MeanTemperature) - ZeroCelsius;
				Worst = FMath::Max(Worst, FMath::Abs(Is - Hut.Felt[Machine][Time]));
				TestEqual(FString::Printf(TEXT("%d x %d m, machine %d at %d:00"), W, D, Machine, Hours[Time + 1] % 24), Is, Hut.Felt[Machine][Time], 0.1);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("80 temperatures at machines, the farthest %.3f K from the reference program's (which has one decimal)"), Worst));
	return true;
}

/**
 * Machines respond to that air. In a hut that cools below 4 C they slow, at -15 C they stop, and they start again
 * 3 K above that; how cold or hot their own body is makes no difference. A fire without limits never minds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsResponseTest, "AASim.Rooms.MachinesRespondToTheAir", AASimTests::Flags)
bool FAARoomsResponseTest::RunTest(const FString& Parameters)
{
	FAAHeatParams Params = RoomParams(-20.0);
	FWorld World;
	if (!World.Init(*this, Params))
	{
		return false;
	}
	FAAHeatWorld& Heat = World.Heat;
	World.Hut(FIntVector(0, 0, 0), 4, 4, 3, World.Brick);
	const int32 Body = Heat.GetBodyMaterial(200.0, 1);
	const int32 Press = Heat.AddMachine(Box(0, 0, 0, 1, 1, 1), 100.0f, Thresholds(4.0f, -15.0f, 3.0f), Body);
	const int32 Stove = World.Machine(Box(3, 3, 0, 4, 4, 1), 100.0, 200.0);
	TestTrue(TEXT("Set down in the cold it is frozen at once"), Heat.GetMachine(Press).State == EAAMachineState::Frozen && Heat.GetMachine(Press).Speed == 0.0f);
	TestTrue(TEXT("...a stove is not"), Heat.GetMachine(Stove).State == EAAMachineState::Running && Heat.GetMachine(Stove).Speed == 1.0f);
	const auto Air = [&](double Celsius)
	{
		Heat.SetTemperature(Box(1, 0, 0, 4, 3, 1), static_cast<float>(Celsius + ZeroCelsius));
		Heat.SetTemperature(Box(0, 1, 0, 3, 4, 1), static_cast<float>(Celsius + ZeroCelsius));
		Heat.SetTemperature(Box(0, 0, 1, 4, 4, 3), static_cast<float>(Celsius + ZeroCelsius));
		Heat.Step(0.001f);
	};
	Air(-13.0);
	TestTrue(TEXT("At -13 C it is still frozen: it restarts 3 K above"), Heat.GetMachine(Press).State == EAAMachineState::Frozen);
	Air(-11.9);
	TestTrue(TEXT("At -11.9 C it runs again"), Heat.GetMachine(Press).State == EAAMachineState::Running);
	TestEqual(TEXT("...slowly: 3.1 of 19 K above -15 C"), static_cast<double>(Heat.GetMachine(Press).Speed), 3.1 / 19.0, 1.0e-3);
	Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 900.0f);
	Air(-11.9);
	TestTrue(TEXT("Its own body red hot: it goes by the air"), Heat.GetMachine(Press).State == EAAMachineState::Running && Heat.GetMachine(Press).BodyTemperature > 800.0f && Heat.GetMachine(Press).HotFactor == 1.0f);
	Air(20.0);
	TestEqual(TEXT("At 20 C it runs at full speed"), Heat.GetMachine(Press).Speed, 1.0f);
	Heat.SetTemperature(Box(0, 0, 0, 1, 1, 1), 150.0f);
	Air(20.0);
	TestEqual(TEXT("...with a body of ice as well"), Heat.GetMachine(Press).Speed, 1.0f);
	Air(80.0);
	TestEqual(TEXT("At 80 C it slows for the heat"), static_cast<double>(Heat.GetMachine(Press).Speed), 0.5, 0.02);  // the air cools a little in the step
	Air(91.0);
	TestTrue(TEXT("At 91 C it trips"), Heat.GetMachine(Press).State == EAAMachineState::Tripped && Heat.GetMachine(Press).TripCount == 1);
	Air(51.0);
	TestTrue(TEXT("At 51 C it still is"), Heat.GetMachine(Press).State == EAAMachineState::Tripped);
	Air(49.0);
	TestTrue(TEXT("At 49 C it is reset"), Heat.GetMachine(Press).State == EAAMachineState::Running);
	Heat.SetTemperature(Box(0, 0, 0, 4, 4, 3), 1300.0f);
	Heat.Step(0.001f);
	TestTrue(TEXT("The stove in 1,000 C runs"), Heat.GetMachine(Stove).State == EAAMachineState::Running && Heat.GetMachine(Stove).Speed == 1.0f);

	// A frozen machine gives no heat, one that is slow gives less: the books say what it gave.
	Air(-5.5);  // half speed: 9.5 of 19 K
	const double Before = Heat.GetEnergyFromMachines();
	const double Speed = Heat.GetMachine(Press).Speed;
	Heat.SetMachineEnabled(Stove, false);
	Heat.Step(0.1f);
	TestEqual(TEXT("Its heat goes with its speed"), Heat.GetEnergyFromMachines() - Before, 100.0 * Speed * static_cast<double>(0.1f), 1.0e-6);
	TestEqual(TEXT("...half of it at -5.5 C"), Speed, 0.5, 0.02);

	// A door left open in the night: the same machine freezes by itself, and starts when the hut is warm again.
	FWorld Hut;
	Hut.Init(*this, Params);
	Hut.Hut(FIntVector(0, 0, 0), 6, 6, 4, Hut.Timber);
	const int32 Door = Hut.Heat.AddOpening(FAAOpening::OnFaces(Box(3, 0, 0, 4, 1, 2), EAAAxis::Y, Hut.Timber, false));
	const int32 Fire = Hut.Machine(Box(2, 2, 0, 3, 3, 1), 10000.0, 100.0);
	const int32 Assembler = Hut.Heat.AddMachine(Box(5, 5, 0, 6, 6, 1), 200.0f, Thresholds(4.0f, -15.0f, 3.0f), Hut.Heat.GetBodyMaterial(200.0, 1));
	TestTrue(TEXT("Cold at first"), Hut.Heat.GetMachine(Assembler).State == EAAMachineState::Frozen);
	const int32 Froze = Hut.Heat.GetMachine(Assembler).FreezeCount;
	Hut.Run(1200.0);
	TestTrue(TEXT("The fire warms the hut: it runs at full speed"), Hut.Heat.GetMachine(Assembler).State == EAAMachineState::Running && Hut.Heat.GetMachine(Assembler).Speed == 1.0f);
	Hut.Heat.SetMachineEnabled(Fire, false);
	Hut.Heat.SetOpeningOpen(Door, true);
	Hut.Run(1200.0);
	AddInfo(FString::Printf(TEXT("1,200 s after the fire went out and the door was opened: %.2f C in the hut, %.2f C at the assembler"), Hut.RoomCelsius(FIntVector(0, 0, 0)), Hut.Heat.GetMachine(Assembler).MeanTemperature - ZeroCelsius));
	TestTrue(TEXT("Fire out and door open: it freezes"), Hut.Heat.GetMachine(Assembler).State == EAAMachineState::Frozen && Hut.Heat.GetMachine(Assembler).FreezeCount == Froze + 1);
	return true;
}

/**
 * A machine taken away: air of the room where it stood, as warm as the room, or outdoor air. Its heat is gone, and booked;
 * its index is free for the next one. In worlds with rooms and without.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsRemoveMachineTest, "AASim.Rooms.RemoveMachine", AASimTests::Flags)
bool FAARoomsRemoveMachineTest::RunTest(const FString& Parameters)
{
	FWorld World;
	if (!World.Init(*this, RoomParams(-20.0)))
	{
		return false;
	}
	FAAHeatWorld& Heat = World.Heat;
	World.Hut(FIntVector(0, 0, 0), 4, 4, 3, World.Brick);
	Heat.SetTemperature(Box(0, 0, 0, 4, 4, 3), 290.0f);
	const int32 First = World.Machine(Box(0, 0, 0, 2, 1, 1), 500.0, 300.0);
	const int32 Second = World.Machine(Box(3, 3, 0, 4, 4, 2), 500.0, 300.0);
	const int32 Third = World.Machine(Box(10, 0, 0, 11, 1, 1), 500.0, 300.0);
	TestTrue(TEXT("Three machines"), First == 0 && Second == 1 && Third == 2);
	Heat.SetTemperature(Box(0, 0, 0, 2, 1, 1), 500.0f);
	const double Room = Heat.GetRoom(0).MeanKelvin;
	const double Before = Heat.GetTotalEnergy();
	const double Booked = Heat.GetBooks().FromBuilding;
	TestTrue(TEXT("The first goes"), Heat.RemoveMachine(First));
	TestEqual(TEXT("Its cells are air as warm as the room"), static_cast<double>(Heat.GetTemperature(FIntVector(1, 0, 0))), Room, 1.0e-4);
	TestEqual(TEXT("...of the room"), Heat.GetRoomAt(FIntVector(1, 0, 0)), 0);
	TestEqual(TEXT("...which is not warmer for it"), Heat.GetRoom(0).MeanKelvin, Room, 1.0e-9);
	TestEqual(TEXT("...and larger by two cells"), Heat.GetRoom(0).NumAirCells, 46);
	const double Left = 300.0 * 490.0 / 36.0 * 500.0 - 2.0 * 33.5 * Room;
	TestEqual(TEXT("The heat of its body is gone, less that of the air"), Before - Heat.GetTotalEnergy(), Left, 1.0e-4 * Left);
	TestEqual(TEXT("...and booked"), Heat.GetBooks().FromBuilding - Booked, Heat.GetTotalEnergy() - Before, 1.0e-3);
	TestTrue(TEXT("The machine is none now"), !Heat.GetMachine(First).bAlive && Heat.NumMachines() == 3 && Heat.GetStats().NumMachines == 2);
	TestFalse(TEXT("...and cannot go twice"), Heat.RemoveMachine(First));
	TestTrue(TEXT("The one outdoors goes"), Heat.RemoveMachine(Third));
	TestEqual(TEXT("...its cell is outdoor air"), World.Celsius(FIntVector(10, 0, 0)), -20.0, 1.0e-4);
	TestEqual(TEXT("...and costs nothing"), Heat.GetEnergy(FIntVector(10, 0, 0)), 0.0);
	World.Run(10.0);
	TestEqual(TEXT("The one that is left runs on"), Heat.GetMachine(Second).Speed, 1.0f);
	const int32 Again = World.Machine(Box(2, 0, 0, 3, 1, 1), 50.0, 30.0);
	TestEqual(TEXT("The next one gets the lowest free index"), Again, 0);
	TestTrue(TEXT("...and nothing of the old one"), Heat.GetMachine(Again).WasteHeatWatts == 50.0f && Heat.GetMachine(Again).TripCount == 0 && Heat.GetMachine(Again).bEnabled);
	TestEqual(TEXT("The one after that the next"), World.Machine(Box(2, 2, 0, 3, 3, 1), 50.0, 30.0), 2);
	TestEqual(TEXT("...and then a new one"), World.Machine(Box(1, 2, 0, 2, 3, 1), 50.0, 30.0), 3);
	World.Run(10.0);
	TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-10);

	// A room full of machines, all taken away at once with the wall between it and outdoors.
	Heat.RemoveMachine(0);
	Heat.RemoveMachine(1);
	Heat.ClearWall(FIntVector(0, 2, 1), EAAAxis::X);
	Heat.RemoveMachine(2);
	TestEqual(TEXT("With a hole in the wall it is outdoor air"), World.Celsius(FIntVector(2, 0, 0)), -20.0, 1.0e-4);
	TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-10);

	// One that a wall goes through: two rooms side by side, and each gets back air of its own.
	World.Hut(FIntVector(30, 0, 0), 6, 3, 3, World.Brick);
	Heat.SetWalls(Box(33, 0, 0, 34, 3, 3), EAAAxis::X, World.Brick);
	Heat.SetTemperature(Box(30, 0, 0, 33, 3, 3), 300.0f);
	Heat.SetTemperature(Box(33, 0, 0, 36, 3, 3), 260.0f);
	const int32 Between = World.Machine(Box(32, 1, 0, 34, 2, 1), 500.0, 300.0);
	TestTrue(TEXT("It stands in two rooms"), Between >= 0 && Heat.GetRoomAt(FIntVector(32, 1, 0)) >= 0 && Heat.GetRoomAt(FIntVector(33, 1, 0)) >= 0 && Heat.GetRoomAt(FIntVector(32, 1, 0)) != Heat.GetRoomAt(FIntVector(33, 1, 0)));
	TestTrue(TEXT("...and goes"), Heat.RemoveMachine(Between));
	TestEqual(TEXT("...on the warm side it is warm"), Heat.GetTemperature(FIntVector(32, 1, 0)), 300.0f, 1.0e-3f);
	TestEqual(TEXT("...on the cold side it is cold"), Heat.GetTemperature(FIntVector(33, 1, 0)), 260.0f, 1.0e-3f);
	TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-10);

	// Without rooms.
	FAAMaterialTable Materials;
	FString Error;
	Materials.LoadDefault(Error);
	FAAHeatWorld Old;
	FAAHeatParams Params;
	Params.bParallel = false;
	Old.Init(Materials, Params);
	Old.EnsureChunks(Box(0, 0, 0, 16, 16, 16));
	const int32 Steel = Old.GetBodyMaterial(500.0, 1);
	const int32 A = Old.AddMachine(Box(2, 2, 2, 3, 3, 3), 100.0f, FAAMachineThresholds::NoLimits(), Steel);
	const int32 B = Old.AddMachine(Box(5, 5, 5, 6, 6, 6), 100.0f, FAAMachineThresholds::NoLimits(), Steel);
	for (int32 Step = 0; Step < 20; ++Step)
	{
		Old.Step(0.1f);
	}
	TestTrue(TEXT("Without rooms: it goes"), A == 0 && B == 1 && Old.RemoveMachine(A) && !Old.GetMachine(A).bAlive && !Old.RemoveMachine(A));
	TestEqual(TEXT("...its cell is air"), Old.GetMaterial(FIntVector(2, 2, 2)), 0);
	const double From = Old.GetEnergyFromMachines();
	Old.Step(0.1f);
	TestEqual(TEXT("...it gives no more heat"), Old.GetEnergyFromMachines() - From, 10.0, 1.0e-4);
	FAAHeatWorld Loaded;
	TestTrue(TEXT("...it is gone in a save as well"), Load(Loaded, Save(Old)) && Loaded.ComputeStateHash() == Old.ComputeStateHash() && !Loaded.GetMachine(0).bAlive && Loaded.NumMachines() == 2);
	TestEqual(TEXT("...and its index is the next one's"), Loaded.AddMachine(Box(8, 8, 8, 9, 9, 9), 100.0f, FAAMachineThresholds::NoLimits(), Steel), 0);
	return true;
}

/**
 * What the picture reads: a copy of a chunk, and a number that says whether the copy is still good. The number goes up
 * when a cell has moved by 0.02 K, when something is built, when the outdoor temperature has moved; it never goes back.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsChunkCopyTest, "AASim.Rooms.ChunkCopies", AASimTests::Flags)
bool FAARoomsChunkCopyTest::RunTest(const FString& Parameters)
{
	FWorld World;
	if (!World.Init(*this, RoomParams(-20.0)))
	{
		return false;
	}
	FAAHeatWorld& Heat = World.Heat;
	TestTrue(TEXT("The chunk of a cell"), FAAHeatWorld::ChunkOfCell(FIntVector(0, 15, 16)) == FIntVector(0, 0, 1) && FAAHeatWorld::ChunkOfCell(FIntVector(-1, -16, -17)) == FIntVector(-1, -1, -2));
	const FIntVector Empty(5, 5, 0);
	const uint32 EmptyAt = Heat.GetChunkRevision(Empty);
	// A hut across the border between two chunks.
	World.Hut(FIntVector(12, 2, 0), 8, 6, 4, World.Timber);
	World.Machine(Box(13, 3, 0, 14, 4, 1), 8000.0, 100.0);
	const auto Copy = [&](const FIntVector& Chunk)
	{
		TArray<float> Out;
		Out.SetNumUninitialized(FAAHeatWorld::CellsPerChunk);
		TestTrue(TEXT("A chunk can be copied"), Heat.CopyChunk(Chunk, Out));
		return Out;
	};
	World.Run(60.0);
	int32 Wrong = 0;
	for (const FIntVector& Chunk : { FIntVector(0, 0, 0), FIntVector(1, 0, 0), FIntVector(0, 0, -1), FIntVector(1, 0, -1), Empty, FIntVector(-1, 0, 0) })
	{
		const TArray<float> Is = Copy(Chunk);
		for (int32 Index = 0; Index < Is.Num(); ++Index)
		{
			const FIntVector Cell = Chunk * 16 + FIntVector(Index & 15, (Index >> 4) & 15, Index >> 8);
			Wrong += Is[Index] == Heat.GetTemperature(Cell) ? 0 : 1;
		}
	}
	TestEqual(TEXT("Every cell of a copy is what GetTemperature says"), Wrong, 0);
	TestEqual(TEXT("Nothing happened where there is nothing"), Heat.GetChunkRevision(Empty), EmptyAt);

	// Every step: if the number is the same, the copy must still be good to 0.04 K; and it must not go up all the time.
	const FIntVector Chunks[] = { FIntVector(0, 0, 0), FIntVector(1, 0, 0), FIntVector(0, 0, -1) };
	TArray<float> Held[3];
	uint32 At[3] = {};
	int32 Ups[3] = {};
	double Worst = 0.0;
	bool bBack = false;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		At[Index] = Heat.GetChunkRevision(Chunks[Index]);
		Held[Index] = Copy(Chunks[Index]);
	}
	for (int32 Step = 0; Step < 3000; ++Step)
	{
		Heat.Step(0.1f);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const uint32 Now = Heat.GetChunkRevision(Chunks[Index]);
			if (Now != At[Index])
			{
				bBack |= Now < At[Index];
				At[Index] = Now;
				Held[Index] = Copy(Chunks[Index]);
				++Ups[Index];
			}
			else if (Step % 50 == 0)
			{
				const TArray<float> Is = Copy(Chunks[Index]);
				for (int32 Cell = 0; Cell < Is.Num(); ++Cell)
				{
					Worst = FMath::Max(Worst, static_cast<double>(FMath::Abs(Is[Cell] - Held[Index][Cell])));
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("3,000 steps: the numbers went up %d, %d and %d times; a copy was never off by more than %.4f K"), Ups[0], Ups[1], Ups[2], Worst));
	TestTrue(TEXT("A copy is good while the number is the same"), Worst <= 0.0401);
	TestTrue(TEXT("It goes up less than every step, and it does go up"), Ups[0] > 10 && Ups[0] < 2500 && Ups[2] < Ups[0]);
	TestFalse(TEXT("It never goes back"), bBack);

	// What else moves it.
	const auto Moves = [&](const TCHAR* What, const FIntVector& Chunk, bool bShould, TFunctionRef<void()> Do)
	{
		const uint32 Before = Heat.GetChunkRevision(Chunk);
		Do();
		const uint32 Now = Heat.GetChunkRevision(Chunk);
		TestTrue(FString::Printf(TEXT("%s: the number %s"), What, bShould ? TEXT("goes up") : TEXT("stays")), bShould ? Now > Before : Now == Before);
	};
	Moves(TEXT("Asking twice"), Chunks[0], false, [] {});
	Moves(TEXT("A wall in this chunk"), FIntVector(-1, 0, 0), true, [&] { Heat.SetWall(FIntVector(-3, 1, 1), EAAAxis::X, World.Brick); });
	Moves(TEXT("A wall in another"), Empty, false, [&] { Heat.SetWall(FIntVector(-4, 1, 1), EAAAxis::X, World.Brick); });
	Moves(TEXT("A temperature set by hand"), Chunks[1], true, [&] { Heat.SetTemperature(Box(17, 3, 1, 18, 4, 2), 400.0f); });
	Moves(TEXT("Outdoors 0.01 K warmer"), Empty, false, [&] { Heat.SetAmbientTemperature(Heat.GetParams().AmbientTemperature + 0.01f); });
	Moves(TEXT("...and 0.01 K more"), Empty, true, [&] { Heat.SetAmbientTemperature(Heat.GetParams().AmbientTemperature + 0.0101f); });
	Moves(TEXT("A room opened up"), Chunks[1], true, [&] { Heat.ClearWall(FIntVector(20, 4, 1), EAAAxis::X); });
	TestEqual(TEXT("...its air is outdoor air in the copy"), Copy(Chunks[1])[1 + 16 * 4 + 256], Heat.GetParams().AmbientTemperature);
	const TArray<uint8> Saved = Save(Heat);
	const uint32 Highest = FMath::Max(Heat.GetChunkRevision(Chunks[0]), Heat.GetChunkRevision(Chunks[1]));
	TestTrue(TEXT("Loading"), Load(Heat, Saved));
	TestTrue(TEXT("...raises all numbers"), Heat.GetChunkRevision(Chunks[0]) > Highest && Heat.GetChunkRevision(Empty) > Highest);
	const uint32 Later = Heat.GetChunkRevision(Chunks[0]);
	const FAAMaterialTable Materials = Heat.GetMaterials();
	Heat.Init(Materials, RoomParams(-20.0));
	TestTrue(TEXT("...and so does Init"), Heat.GetChunkRevision(Chunks[0]) > Later);

	// Without rooms the number goes up with every step of a chunk that is awake.
	FAAHeatWorld Old;
	Old.Init(Materials, FAAHeatParams());
	Old.EnsureChunks(Box(0, 0, 0, 16, 16, 16));
	Old.SetTemperature(Box(3, 3, 3, 4, 4, 4), 300.0f);
	const uint32 OldAt = Old.GetChunkRevision(FIntVector(0, 0, 0));
	Old.Step(0.1f);
	TestTrue(TEXT("Without rooms: up with every step"), Old.GetChunkRevision(FIntVector(0, 0, 0)) > OldAt);
	TArray<float> OldCopy;
	OldCopy.SetNumUninitialized(FAAHeatWorld::CellsPerChunk);
	TestTrue(TEXT("...and the copy is right"), Old.CopyChunk(FIntVector(0, 0, 0), OldCopy) && OldCopy[3 + 16 * 3 + 256 * 3] == Old.GetTemperature(FIntVector(3, 3, 3)));
	return true;
}

/** The way out of what is no room, and the gap it leads through: a hole in a wall, in a roof, no floor, a yard, an open shed. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsWayOutTest, "AASim.Rooms.WayOut", AASimTests::Flags)
bool FAARoomsWayOutTest::RunTest(const FString& Parameters)
{
	FWorld World;
	if (!World.Init(*this, RoomParams(-20.0)))
	{
		return false;
	}
	FAAHeatWorld& Heat = World.Heat;
	TArray<FIntVector> Way;
	// The way must begin at the cell, go from cell to cell through open faces, and end under open sky.
	const auto Leads = [&](const TCHAR* What, const FIntVector& From, int32 Cells, const FIntVector& Gap, EAAAxis Axis)
	{
		TestTrue(FString::Printf(TEXT("%s: there is a way out"), What), Heat.FindWayOut(From, Way) && Way.Num() > 0 && Way[0] == From);
		bool bWhole = true;
		for (int32 Step = 1; Step < Way.Num(); ++Step)
		{
			const FIntVector Moved = Way[Step] - Way[Step - 1];
			const int32 On = Moved.X != 0 ? 0 : (Moved.Y != 0 ? 1 : 2);
			const FIntVector Owner = Moved[On] > 0 ? Way[Step] : Way[Step - 1];
			bWhole &= FMath::Abs(Moved.X) + FMath::Abs(Moved.Y) + FMath::Abs(Moved.Z) == 1 && Heat.GetWall(Owner, static_cast<EAAAxis>(On)) < 0 && !Heat.IsFoundation(Way[Step]);
		}
		TestTrue(FString::Printf(TEXT("%s: it goes through open faces only"), What), bWhole);
		TestEqual(FString::Printf(TEXT("%s: cells"), What), Way.Num(), Cells);
		FIntVector Is = FIntVector::ZeroValue;
		EAAAxis IsAxis = EAAAxis::X;
		const bool bGap = Heat.FindGap(Way, Is, IsAxis);
		TestTrue(FString::Printf(TEXT("%s: the gap is at %s, axis %d (is: %d, %s, axis %d)"), What, *Gap.ToString(), static_cast<int32>(Axis), bGap, *Is.ToString(), static_cast<int32>(IsAxis)), bGap && Is == Gap && IsAxis == Axis);
	};
	TestTrue(TEXT("In the open the way out is where you are"), Heat.FindWayOut(FIntVector(50, 50, 0), Way) && Way.Num() == 1 && Way[0] == FIntVector(50, 50, 0));
	FIntVector Gap = FIntVector::ZeroValue;
	EAAAxis Axis = EAAAxis::X;
	TestFalse(TEXT("...and there is no gap"), Heat.FindGap(Way, Gap, Axis));

	World.Hut(FIntVector(0, 0, 0), 6, 5, 3, World.Timber);
	TestFalse(TEXT("No way out of a room"), Heat.FindWayOut(FIntVector(2, 2, 0), Way));
	TestEqual(TEXT("...and an empty path"), Way.Num(), 0);
	TestFalse(TEXT("...nor out of a foundation"), Heat.FindWayOut(FIntVector(2, 2, -1), Way));
	// A machine is in the way, but no obstacle.
	World.Machine(Box(3, 0, 0, 4, 5, 3), 0.0, 100.0);
	Heat.ClearWall(FIntVector(6, 2, 1), EAAAxis::X);
	Leads(TEXT("A hole in a wall behind a machine"), FIntVector(1, 2, 1), 6, FIntVector(6, 2, 1), EAAAxis::X);
	Heat.SetWall(FIntVector(6, 2, 1), EAAAxis::X, World.Timber);
	Heat.ClearWalls(Box(5, 5, 0, 6, 6, 2), EAAAxis::Y);
	Leads(TEXT("A doorway without a door"), FIntVector(4, 3, 0), 4, FIntVector(5, 5, 0), EAAAxis::Y);
	Heat.SetWalls(Box(5, 5, 0, 6, 6, 2), EAAAxis::Y, World.Timber);
	Heat.ClearWall(FIntVector(1, 1, 3), EAAAxis::Z);
	Leads(TEXT("A hole in the roof"), FIntVector(1, 2, 0), 5, FIntVector(1, 1, 3), EAAAxis::Z);
	Leads(TEXT("...seen from right under it"), FIntVector(1, 1, 0), 4, FIntVector(1, 1, 3), EAAAxis::Z);
	Heat.ClearWalls(Box(1, 1, 3, 3, 3, 4), EAAAxis::Z);
	Leads(TEXT("A larger one"), FIntVector(1, 1, 2), 2, FIntVector(1, 1, 3), EAAAxis::Z);
	Heat.SetWalls(Box(1, 1, 3, 3, 3, 4), EAAAxis::Z, World.Timber);
	TestFalse(TEXT("Closed, there is none"), Heat.FindWayOut(FIntVector(1, 1, 2), Way));
	Heat.RemoveFoundation(CellBox(FIntVector(2, 2, -1)));
	Leads(TEXT("A piece of foundation missing in the middle"), FIntVector(2, 2, 0), 6, FIntVector(2, 2, 0), EAAAxis::Z);
	Heat.RemoveFoundation(Box(0, 0, -1, 6, 5, 0));
	Leads(TEXT("No foundation at all"), FIntVector(1, 2, 1), 5, FIntVector(1, 2, 0), EAAAxis::Z);

	// A shed with three walls: the gap is the side that is open. A yard: the way leads up over its walls.
	const FIntVector Shed(30, 0, 0);
	World.Hut(Shed, 4, 4, 3, World.Timber);
	Heat.ClearWalls(Box(30, 0, 0, 34, 1, 3), EAAAxis::Y);
	Leads(TEXT("A shed open on one side"), FIntVector(31, 1, 1), 3, FIntVector(31, 0, 1), EAAAxis::Y);
	Heat.ClearWalls(Box(30, 0, 3, 34, 4, 4), EAAAxis::Z);
	Heat.SetWalls(Box(30, 0, 0, 34, 1, 3), EAAAxis::Y, World.Timber);
	TestTrue(TEXT("In a yard the way leads up"), Heat.FindWayOut(FIntVector(31, 1, 0), Way) && Way.Num() == 4 && Way.Last() == FIntVector(31, 1, 3));
	return true;
}

/** Bodies of machines: what a mass spread over cells holds and conducts, found again for the same numbers, and kept in a save. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsBodyTest, "AASim.Rooms.BodyMaterials", AASimTests::Flags)
bool FAARoomsBodyTest::RunTest(const FString& Parameters)
{
	FWorld World;
	if (!World.Init(*this, RoomParams(-20.0)))
	{
		return false;
	}
	FAAHeatWorld& Heat = World.Heat;
	const int32 Before = Heat.GetMaterials().Num();
	const int32 Bloomery = Heat.GetBodyMaterial(600.0, 12);
	TestEqual(TEXT("A new body is a new material"), Bloomery, Before);
	TestEqual(TEXT("...found again"), Heat.GetBodyMaterial(600.0, 12), Bloomery);
	TestEqual(TEXT("As much in each cell is the same"), Heat.GetBodyMaterial(1200.0, 24), Bloomery);
	TestTrue(TEXT("Another mass is another"), Heat.GetBodyMaterial(601.0, 12) != Bloomery);
	TestEqual(TEXT("A cell holds 50 x 490 / 36 J/K"), Heat.GetCellHeatCapacity(Bloomery), 50.0 * 490.0 / 36.0, 1.0e-3);
	TestEqual(TEXT("It conducts 5 W/(m K)"), Heat.GetMaterials()[Bloomery].Conductivity, 5.0f);
	World.Machine(Box(0, 0, 0, 2, 2, 3), 0.0, 600.0);
	TestEqual(TEXT("The whole of it 600 x 490 / 36"), Heat.GetHeatCapacity(Box(0, 0, 0, 2, 2, 3)), 600.0 * 490.0 / 36.0, 1.0e-2);
	TestEqual(TEXT("Its cells say what they are"), Heat.GetMaterial(FIntVector(1, 1, 2)), Bloomery);
	FAAHeatWorld Loaded;
	TestTrue(TEXT("Kept in a save"), Load(Loaded, Save(Heat)) && Loaded.GetBodyMaterial(600.0, 12) == Bloomery && Loaded.GetMaterials().Num() == Heat.GetMaterials().Num());

	// Half the cell size: eight times the cells, the same machine.
	FWorld Fine;
	Fine.Init(*this, RoomParams(-20.0, -12.0, 0.5f));
	Fine.Machine(Box(0, 0, 0, 4, 4, 6), 0.0, 600.0);
	TestEqual(TEXT("The same machine at 0.5 m cells"), Fine.Heat.GetHeatCapacity(Box(0, 0, 0, 4, 4, 6)), 600.0 * 490.0 / 36.0, 1.0e-2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
