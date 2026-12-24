#include "AASimHeat.h"
#include "AASimTestCommon.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 003a, stage D: machines feel the cold. Below TCold a machine slows linearly, at TFreeze it
// stops, and it restarts only above TFreeze + the reset margin. Speed = hot factor x cold factor.

namespace
{
	using namespace AASimTests;

	FAACellBox CBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	/** A closed world: nothing leaves, nothing rises. */
	FAAHeatParams ClosedWorld()
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		Params.BuoyancyDiffusivity = 0.0f;
		return Params;
	}

	bool LoadThresholds(FAutomationTestBase& Test, FAAMachineThresholds& Out)
	{
		FString Error;
		if (!Out.LoadDefault(Error))
		{
			Test.AddError(FString::Printf(TEXT("Data/machines.json did not load: %s"), *Error));
			return false;
		}
		return true;
	}

	/** By hand: 1 at TCold and above, 0 at TFreeze and below, a straight line between. */
	double HandColdFactor(double Kelvin, double TCold, double TFreeze)
	{
		if (Kelvin >= TCold)
		{
			return 1.0;
		}
		if (Kelvin <= TFreeze)
		{
			return 0.0;
		}
		return (Kelvin - TFreeze) / (TCold - TFreeze);
	}

	/** By hand: 1 at TWarn and below, 0 at TTrip and above, a straight line between. */
	double HandHotFactor(double Kelvin, double TWarn, double TTrip)
	{
		if (Kelvin <= TWarn)
		{
			return 1.0;
		}
		if (Kelvin >= TTrip)
		{
			return 0.0;
		}
		return (TTrip - Kelvin) / (TTrip - TWarn);
	}
}

/**
 * The speed curve on the cold side, and the product with the hot side.
 *
 * The whole world is set to one temperature, so nothing flows, and one step is taken; the
 * machine's speed is compared with a straight line worked out by hand. The machines make no heat
 * (0 W), so they do not warm themselves. Tolerance: 1e-5 on a factor (float arithmetic on
 * temperatures near 300 K); Speed = HotFactor x ColdFactor is held exactly.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAColdCurveTest, "AASim.Machines.ColdSpeedCurve", AASimTests::Flags)
bool FAAColdCurveTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAMachineThresholds Defaults;
	if (!LoadFastMaterials(*this, Materials) || !LoadThresholds(*this, Defaults))
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("defaults from Data/machines.json: warn %.2f, trip %.2f, reset %.2f, cold %.2f, freeze %.2f, restart above %.2f K"),
		Defaults.TWarn, Defaults.TTrip, Defaults.TReset, Defaults.TCold, Defaults.TFreeze, Defaults.TFreeze + Defaults.FreezeResetMargin));
	TestTrue(TEXT("The default thresholds are usable"), Defaults.IsUsable());
	TestTrue(TEXT("The defaults have a cold band below the hot one"), Defaults.TFreeze > 0.0f && Defaults.TFreeze < Defaults.TCold && Defaults.TCold < Defaults.TWarn);
	TestTrue(TEXT("The defaults have a reset margin"), Defaults.FreezeResetMargin > 0.0f);

	const FAACellBox Block = CBox(0, 0, 0, 16, 16, 16);
	FAAHeatWorld Heat;
	Heat.Init(Materials, ClosedWorld());
	Heat.EnsureChunks(Block);
	Heat.SetTemperature(Block, 300.0f);

	// Machine 0: the defaults. Machine 1: bands that overlap, so both factors are below 1 at once.
	// Machine 2: an old-style machine with no cold band.
	FAAMachineThresholds Overlap;
	Overlap.TWarn = 300.0f;
	Overlap.TTrip = 400.0f;
	Overlap.TReset = 290.0f;
	Overlap.TCold = 350.0f;
	Overlap.TFreeze = 250.0f;
	Overlap.FreezeResetMargin = 10.0f;
	const int32 Default = Heat.AddMachine(CBox(2, 2, 2, 4, 4, 3), 0.0f, Defaults, Body(Materials));
	const int32 Both = Heat.AddMachine(CBox(8, 2, 2, 10, 4, 3), 0.0f, Overlap, Body(Materials));
	const int32 Old = Heat.AddMachine(CBox(2, 8, 2, 4, 10, 3), 0.0f, 5000.0f, 6000.0f, 4000.0f, Body(Materials));
	if (!TestTrue(TEXT("The three machines are added"), Default == 0 && Both == 1 && Old == 2))
	{
		return false;
	}
	TestTrue(TEXT("A machine added with thresholds has the cold band"), Heat.GetMachine(Default).HasColdBand());
	TestEqual(TEXT("Its restart temperature is TFreeze + the margin"), Heat.GetMachine(Default).TFreezeReset, Defaults.TFreeze + Defaults.FreezeResetMargin);
	TestFalse(TEXT("A machine added the old way has none"), Heat.GetMachine(Old).HasColdBand());

	// Downward from below the default trip temperature, so that no machine is tripped, and none is
	// frozen before its turn. The last value is below every TFreeze.
	const double Band = static_cast<double>(Defaults.TCold) - Defaults.TFreeze;
	const double Temperatures[] = {
		340.0, 325.0, 300.0, 275.0,
		Defaults.TCold + 1.0, Defaults.TFreeze + 0.75 * Band, Defaults.TFreeze + 0.5 * Band, Defaults.TFreeze + 0.25 * Band, Defaults.TFreeze + 0.01 * Band,
		Defaults.TFreeze - 1.0, 240.0, 100.0 };
	double Worst = 0.0;
	for (const double Kelvin : Temperatures)
	{
		Heat.SetTemperature(Block, static_cast<float>(Kelvin));
		Heat.Step(0.1f);
		for (const int32 Index : { Default, Both, Old })
		{
			const FAAMachine& M = Heat.GetMachine(Index);
			const double Mean = M.MeanTemperature;
			const double Cold = M.HasColdBand() ? HandColdFactor(Mean, M.TCold, M.TFreeze) : 1.0;
			const double Hot = HandHotFactor(Mean, M.TWarn, M.TTrip);
			Worst = FMath::Max(Worst, FMath::Max(FMath::Abs(M.ColdFactor - Cold), FMath::Abs(M.HotFactor - Hot)));
			TestTrue(FString::Printf(TEXT("machine %d at %.2f K reads its temperature (%.4f K)"), Index, Kelvin, Mean), FMath::Abs(Mean - Kelvin) < 1.0e-3);
			TestTrue(FString::Printf(TEXT("machine %d at %.2f K: cold factor %.6f, by hand %.6f"), Index, Kelvin, M.ColdFactor, Cold), FMath::Abs(M.ColdFactor - Cold) <= 1.0e-5);
			TestTrue(FString::Printf(TEXT("machine %d at %.2f K: hot factor %.6f, by hand %.6f"), Index, Kelvin, M.HotFactor, Hot), FMath::Abs(M.HotFactor - Hot) <= 1.0e-5);
			TestEqual(FString::Printf(TEXT("machine %d at %.2f K: speed is hot factor x cold factor"), Index, Kelvin), M.Speed, M.HotFactor * M.ColdFactor);
			TestTrue(FString::Printf(TEXT("machine %d at %.2f K: speed is from 0 to 1"), Index, Kelvin), M.Speed >= 0.0f && M.Speed <= 1.0f);
			const bool bShouldBeFrozen = M.HasColdBand() && Mean <= M.TFreeze;
			TestEqual(FString::Printf(TEXT("machine %d at %.2f K: frozen or not"), Index, Kelvin), M.State == EAAMachineState::Frozen, bShouldBeFrozen);
		}
	}
	AddInfo(FString::Printf(TEXT("worst difference of a factor from the hand calculation: %.2e"), Worst));

	// Named points.
	Heat.SetTemperature(Block, 325.0f);
	Heat.Step(0.1f);
	TestEqual(TEXT("Overlapping bands at 325 K: 0.75 x 0.75"), Heat.GetMachine(Both).Speed, 0.5625f, 1.0e-5f);
	TestEqual(TEXT("The frozen default machine is running again at 325 K"), Heat.GetMachine(Default).State, EAAMachineState::Running);
	TestEqual(TEXT("...at full speed"), Heat.GetMachine(Default).Speed, 1.0f);
	TestEqual(TEXT("...having frozen once"), Heat.GetMachine(Default).FreezeCount, 1);
	TestEqual(TEXT("The machine with no cold band ran at full speed at 100 K and never froze"), Heat.GetMachine(Old).FreezeCount, 0);

	// The hot side still works as before, and stops the machine on its own side.
	Heat.SetTemperature(Block, 375.0f);
	Heat.Step(0.1f);
	TestEqual(TEXT("Overlapping bands at 375 K: hot factor 0.25, cold factor 1"), Heat.GetMachine(Both).Speed, 0.25f, 1.0e-5f);
	TestEqual(TEXT("The default machine trips at 375 K"), Heat.GetMachine(Default).State, EAAMachineState::Tripped);
	TestEqual(TEXT("...hot factor 0"), Heat.GetMachine(Default).HotFactor, 0.0f);
	TestEqual(TEXT("...cold factor 1"), Heat.GetMachine(Default).ColdFactor, 1.0f);
	TestEqual(TEXT("...speed 0"), Heat.GetMachine(Default).Speed, 0.0f);
	TestEqual(TEXT("...tripped once, frozen once"), Heat.GetMachine(Default).TripCount + Heat.GetMachine(Default).FreezeCount, 2);
	Heat.SetTemperature(Block, 325.0f);
	Heat.Step(0.1f);
	TestEqual(TEXT("At 325 K, above its reset temperature, it stays tripped"), Heat.GetMachine(Default).State, EAAMachineState::Tripped);
	Heat.SetTemperature(Block, 300.0f);
	Heat.Step(0.1f);
	TestEqual(TEXT("At 300 K it runs again"), Heat.GetMachine(Default).Speed, 1.0f);

	// At TFreeze exactly it stops: give a machine a band whose TFreeze is the temperature it reads.
	{
		const float Reads = Heat.GetMachine(Old).MeanTemperature;
		TestTrue(TEXT("A cold band can be given later"), Heat.SetMachineColdBand(Old, Reads + 15.0f, Reads, 5.0f));
		TestEqual(TEXT("At TFreeze exactly the machine is stopped"), Heat.GetMachine(Old).State, EAAMachineState::Frozen);
		TestEqual(TEXT("...with speed 0"), Heat.GetMachine(Old).Speed, 0.0f);
		TestTrue(TEXT("Taking the band away again"), Heat.SetMachineColdBand(Old, 0.0f, 0.0f, 0.0f));
		TestEqual(TEXT("...lets it run"), Heat.GetMachine(Old).State, EAAMachineState::Running);
		TestEqual(TEXT("...at full speed"), Heat.GetMachine(Old).Speed, 1.0f);
	}

	// What is refused. Nothing changes on a refusal.
	{
		const FAAMachine Before = Heat.GetMachine(Default);
		const float NaN = std::numeric_limits<float>::quiet_NaN();
		TestFalse(TEXT("TFreeze above TCold is refused"), Heat.SetMachineColdBand(Default, 250.0f, 260.0f, 5.0f));
		TestFalse(TEXT("A negative temperature is refused"), Heat.SetMachineColdBand(Default, 260.0f, -1.0f, 5.0f));
		TestFalse(TEXT("A negative margin is refused"), Heat.SetMachineColdBand(Default, 260.0f, 250.0f, -5.0f));
		TestFalse(TEXT("NaN is refused"), Heat.SetMachineColdBand(Default, NaN, 250.0f, 5.0f));
		TestFalse(TEXT("NaN margin is refused"), Heat.SetMachineColdBand(Default, 260.0f, 250.0f, NaN));
		TestFalse(TEXT("A restart temperature at or above the trip temperature is refused"), Heat.SetMachineColdBand(Default, 300.0f, 250.0f, Before.TTrip - 250.0f));
		TestFalse(TEXT("A band with TFreeze but no TCold is refused"), Heat.SetMachineColdBand(Default, 0.0f, 0.0f, 5.0f));
		TestFalse(TEXT("A machine that does not exist is refused"), Heat.SetMachineColdBand(99, 260.0f, 250.0f, 5.0f));
		const FAAMachine& After = Heat.GetMachine(Default);
		TestTrue(TEXT("After the refusals the machine is as it was"), After.TCold == Before.TCold && After.TFreeze == Before.TFreeze &&
			After.TFreezeReset == Before.TFreezeReset && After.Speed == Before.Speed && After.State == Before.State);
		FAAMachineThresholds Bad = Defaults;
		Bad.TFreeze = Bad.TCold + 1.0f;
		TestEqual(TEXT("AddMachine refuses unusable thresholds"), Heat.AddMachine(CBox(12, 12, 2, 13, 13, 3), 0.0f, Bad, Body(Materials)), -1);
		TestEqual(TEXT("...and adds nothing"), Heat.NumMachines(), 3);
		FString Error;
		FAAMachineThresholds FromText;
		TestFalse(TEXT("Machine data without a cold band is refused"), FromText.LoadFromJsonString(TEXT("{ \"defaults\": { \"t_warn\": 343, \"t_trip\": 363, \"t_reset\": 323 } }"), Error));
		TestFalse(TEXT("Machine data out of order is refused"), FromText.LoadFromJsonString(
			TEXT("{ \"defaults\": { \"t_warn\": 343, \"t_trip\": 363, \"t_reset\": 323, \"t_cold\": 250, \"t_freeze\": 260, \"freeze_reset_margin\": 5 } }"), Error));
	}
	return true;
}

/**
 * Hysteresis on the cold side, what a slowed and a frozen machine give off, and saving while frozen.
 *
 * A 5 kW machine in a closed world. The world is set to one temperature before each step, so the
 * machine reads that temperature plus its own warming of one step (below 0.01 K).
 * Tolerances: heat given in a step = watts x speed x dt to 1e-9 of it (the speed is the one the
 * machine had going into the step).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAColdHysteresisTest, "AASim.Machines.ColdHysteresis", AASimTests::Flags)
bool FAAColdHysteresisTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAMachineThresholds T;
	if (!LoadFastMaterials(*this, Materials) || !LoadThresholds(*this, T))
	{
		return false;
	}
	const FAACellBox Block = CBox(0, 0, 0, 16, 16, 16);
	const float Watts = 5000.0f;
	const float Dt = 0.1f;
	FAAHeatWorld Heat;
	Heat.Init(Materials, ClosedWorld());
	Heat.EnsureChunks(Block);
	Heat.SetTemperature(Block, 300.0f);
	const int32 Index = Heat.AddMachine(CBox(6, 6, 6, 8, 8, 7), Watts, T, Body(Materials));
	if (!TestEqual(TEXT("The machine is added"), Index, 0))
	{
		return false;
	}
	const float Reset = T.TFreeze + T.FreezeResetMargin;

	// One step at a given temperature; returns the joules the machine gave during it.
	const auto StepAt = [&](double Kelvin)
	{
		Heat.SetTemperature(Block, static_cast<float>(Kelvin));
		// Let the machine respond to the new temperature first (a step with the old speed), then measure.
		Heat.Step(Dt);
		Heat.SetTemperature(Block, static_cast<float>(Kelvin));
		const double Before = Heat.GetEnergyFromMachines();
		const float SpeedGoingIn = Heat.GetMachine(Index).Speed;
		Heat.Step(Dt);
		const double Given = Heat.GetEnergyFromMachines() - Before;
		const double Expected = static_cast<double>(Watts) * SpeedGoingIn * Dt;
		TestTrue(FString::Printf(TEXT("At %.2f K the machine gave watts x speed x dt (%.6f J against %.6f J)"), Kelvin, Given, Expected),
			FMath::Abs(Given - Expected) <= 1.0e-9 * FMath::Max(Expected, 1.0));
		return Given;
	};
	const auto M = [&]() -> const FAAMachine& { return Heat.GetMachine(Index); };

	const double Full = StepAt(300.0);
	TestEqual(TEXT("Warm: full speed"), M().Speed, 1.0f);
	TestEqual(TEXT("Warm: 500 J in a step of 0.1 s"), Full, 500.0, 1.0e-4);  // 0.1f is 0.1000000015

	const double Mid = 0.5 * (static_cast<double>(T.TCold) + T.TFreeze);
	const double Half = StepAt(Mid);
	TestEqual(TEXT("Halfway down the cold band: half speed"), M().Speed, 0.5f, 5.0e-3f);  // it warms itself by 0.02 K in a step
	TestEqual(TEXT("...and half the heat"), Half, 250.0, 2.5);
	TestEqual(TEXT("...still running"), M().State, EAAMachineState::Running);

	const double Stopped = StepAt(T.TFreeze - 3.0);
	TestEqual(TEXT("Below TFreeze: frozen"), M().State, EAAMachineState::Frozen);
	TestEqual(TEXT("...speed 0"), M().Speed, 0.0f);
	TestEqual(TEXT("...cold factor 0, hot factor 1"), M().ColdFactor + (1.0f - M().HotFactor), 0.0f);
	TestEqual(TEXT("...no heat at all"), Stopped, 0.0);
	TestEqual(TEXT("...frozen once"), M().FreezeCount, 1);

	// Between TFreeze and the restart temperature it stays frozen, for as long as it stays there.
	for (int32 Step = 0; Step < 300; ++Step)
	{
		Heat.SetTemperature(Block, T.TFreeze + 0.5f * T.FreezeResetMargin);
		Heat.Step(Dt);
	}
	TestEqual(TEXT("Halfway to the restart temperature, 300 steps: still frozen"), M().State, EAAMachineState::Frozen);
	StepAt(Reset - 0.05);
	TestEqual(TEXT("Just below the restart temperature: still frozen"), M().State, EAAMachineState::Frozen);
	TestEqual(TEXT("...and it gave nothing while frozen"), M().FreezeCount, 1);

	// Save while frozen: the loaded machine is frozen too and goes on the same.
	{
		TArray<uint8> Bytes;
		{
			FMemoryWriter Writer(Bytes);
			TestTrue(TEXT("Saves while frozen"), Heat.Serialize(Writer));
		}
		FAAHeatWorld Loaded;
		{
			FMemoryReader Reader(Bytes);
			TestTrue(TEXT("Loads"), Loaded.Serialize(Reader));
		}
		if (TestEqual(TEXT("The loaded world has the machine"), Loaded.NumMachines(), 1))
		{
			const FAAMachine& L = Loaded.GetMachine(0);
			TestTrue(TEXT("The loaded machine is frozen, with the same band and counts"), L.State == EAAMachineState::Frozen && L.TCold == M().TCold &&
				L.TFreeze == M().TFreeze && L.TFreezeReset == M().TFreezeReset && L.FreezeCount == 1 && L.ColdFactor == 0.0f && L.Speed == 0.0f);
			TestEqual(TEXT("The loaded world hashes the same"), Loaded.ComputeStateHash(), Heat.ComputeStateHash());
			FAAHeatWorld Copy;
			{
				FMemoryReader Reader(Bytes);
				Copy.Serialize(Reader);
			}
			// Both are warmed past the restart temperature and run on.
			for (FAAHeatWorld* World : { &Loaded, &Copy })
			{
				World->SetTemperature(Block, Reset + 2.0f);
				for (int32 Step = 0; Step < 100; ++Step)
				{
					World->Step(Dt);
				}
			}
			TestEqual(TEXT("Two loads of the same save run on bit for bit"), Loaded.ComputeStateHash(), Copy.ComputeStateHash());
			TestEqual(TEXT("...and the machine restarted in them"), Loaded.GetMachine(0).State, EAAMachineState::Running);
		}

		// A save that says a machine without a cold band is frozen is refused: the state byte of the
		// only machine is the 41st byte of its 90-byte record, which is the last thing in the save.
		FAAHeatWorld Plain;
		Plain.Init(Materials, ClosedWorld());
		Plain.EnsureChunks(Block);
		Plain.AddMachine(CBox(6, 6, 6, 8, 8, 7), Watts, 5000.0f, 6000.0f, 4000.0f, Body(Materials));
		TArray<uint8> PlainBytes;
		{
			FMemoryWriter Writer(PlainBytes);
			Plain.Serialize(Writer);
		}
		const int32 StateAt = PlainBytes.Num() - 90 + 40;
		if (TestEqual(TEXT("The state byte is where the test thinks it is (running = 0)"), static_cast<int32>(PlainBytes[StateAt]), 0))
		{
			PlainBytes[StateAt] = static_cast<uint8>(EAAMachineState::Frozen);
			FMemoryReader Reader(PlainBytes);
			FAAHeatWorld Refusing;
			TestFalse(TEXT("A frozen machine with no cold band in a save is refused"), Refusing.Serialize(Reader));
			PlainBytes[StateAt] = 3;  // no such state
			FMemoryReader Reader2(PlainBytes);
			TestFalse(TEXT("A machine state that does not exist is refused"), Refusing.Serialize(Reader2));
		}
	}

	const double Restarted = StepAt(Reset + 1.0);
	TestEqual(TEXT("Above the restart temperature: running"), M().State, EAAMachineState::Running);
	const double Expected = HandColdFactor(Reset + 1.0, T.TCold, T.TFreeze);
	TestEqual(TEXT("...at the speed of the curve there, not at full speed"), static_cast<double>(M().Speed), Expected, 5.0e-3);
	TestTrue(TEXT("...giving heat again"), Restarted > 0.0);

	// A running machine can go below the restart temperature without stopping: only TFreeze stops it.
	StepAt(T.TFreeze + 0.2 * T.FreezeResetMargin);
	TestEqual(TEXT("Running, between TFreeze and the restart temperature: still running"), M().State, EAAMachineState::Running);
	TestTrue(TEXT("...slowly"), M().Speed > 0.0f && M().Speed < 0.2f);
	TestEqual(TEXT("...frozen once so far"), M().FreezeCount, 1);
	StepAt(T.TFreeze - 3.0);
	TestEqual(TEXT("Below TFreeze again: frozen a second time"), M().FreezeCount, 2);
	StepAt(300.0);
	TestEqual(TEXT("Warm again: full speed"), M().Speed, 1.0f);
	TestEqual(TEXT("It never tripped"), M().TripCount, 0);
	return true;
}

/**
 * A machine in a room that cools overnight slows, and recovers when the room is heated.
 *
 * A closed brick room of 4 x 4 x 3 m in outside air (as in the wall tests), a machine with the
 * default thresholds, and a heater under it that is off at first. Day: +10 C outside. Then night
 * falls (the outside air is set colder) and later the heater is switched on.
 *   Mild night, -15 C, 400 W machine: it settles at a reduced speed (less heat, so colder, so
 *     slower, but the loop gain is below 1) and goes back to full speed with the heater.
 *   Hard night, -40 C, 2 kW machine: it slows, then freezes and gives no heat; a 4 kW heater brings
 *     it above the restart temperature and it runs to full speed again.
 * Tolerances: none on temperatures; the test asserts order and states. Measured values are logged.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAColdNightTest, "AASim.Machines.ColdNightInARoom", AASimTests::Flags)
bool FAAColdNightTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Data;
	FAAWallTable Walls;
	FAAMachineThresholds T;
	FString Error;
	if (!LoadFastMaterials(*this, Data) || !LoadThresholds(*this, T) || !LoadFastWalls(Walls, Error))
	{
		AddError(TEXT("data did not load"));
		return false;
	}
	FAAMaterialTable Materials = Data;
	FAAMaterial Outside = Data[0];
	Outside.Name = TEXT("outside_air");
	Outside.SpecificHeat = Data[0].SpecificHeat * 1.0e6f;  // stays at the temperature it is given
	const int32 OutsideAir = Materials.Add(Outside);
	const int32 Brick = Walls.Find(TEXT("brick"));
	const FAACellBox Block = CBox(0, 0, 0, 16, 16, 16);
	const FAACellBox Room = CBox(6, 6, 6, 10, 10, 9);
	const float Dt = 0.1f;
	const float Day = 283.15f;

	struct FNight
	{
		const TCHAR* Name;
		float Outside;       // kelvin
		float MachineWatts;
		float HeaterWatts;
		bool bFreezes;
	};
	const FNight Nights[] = {
		{ TEXT("mild night (-15 C, 400 W machine, 3 kW heater)"), 258.15f, 400.0f, 3000.0f, false },
		{ TEXT("hard night (-40 C, 2 kW machine, 4 kW heater)"), 233.15f, 2000.0f, 4000.0f, true },
	};
	for (const FNight& Night : Nights)
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientTemperature = Day;
		FAAHeatWorld Heat;
		Heat.Init(Materials, Params);
		Heat.SetWallTypes(Walls);
		Heat.SetMaterial(Block, OutsideAir);
		Heat.SetMaterial(Room, 0);
		Heat.SetTemperature(Block, Day);
		Heat.SetWallsAround(Room, Brick);
		const int32 Machine = Heat.AddMachine(CBox(7, 7, 7, 9, 9, 8), Night.MachineWatts, T, Body(Materials));
		const int32 Heater = Heat.AddMachine(CBox(7, 7, 6, 9, 9, 7), Night.HeaterWatts, 5000.0f, 6000.0f, 4000.0f, Body(Materials));
		if (!TestTrue(TEXT("Machine and heater are added"), Machine == 0 && Heater == 1))
		{
			return false;
		}
		Heat.SetMachineEnabled(Heater, false);
		const auto SetOutside = [&](float Kelvin)
		{
			for (int32 Z = 0; Z < 16; ++Z)
			{
				for (int32 Y = 0; Y < 16; ++Y)
				{
					for (int32 X = 0; X < 16; ++X)
					{
						const FIntVector Cell(X, Y, Z);
						if (Heat.GetMaterial(Cell) == OutsideAir)
						{
							Heat.SetTemperature(FAACellBox(Cell, Cell + FIntVector(1, 1, 1)), Kelvin);
						}
					}
				}
			}
		};
		const auto M = [&]() -> const FAAMachine& { return Heat.GetMachine(Machine); };

		// Day: 10 minutes.
		for (int32 Step = 0; Step < 6000; ++Step)
		{
			Heat.Step(Dt);
		}
		const float DayTemp = M().MeanTemperature;
		TestEqual(FString::Printf(TEXT("%s: by day the machine runs at full speed"), Night.Name), M().Speed, 1.0f);

		// Night: 40 minutes.
		SetOutside(Night.Outside);
		const double GivenBeforeNight = Heat.GetEnergyFromMachines();
		int32 FirstSlowStep = -1;
		int32 FrozeStep = -1;
		int32 SlowSteps = 0;
		bool bSpeedOnlyFell = true;
		float LastSpeed = M().Speed;
		const int32 NightSteps = 24000;
		for (int32 Step = 0; Step < NightSteps; ++Step)
		{
			Heat.Step(Dt);
			const FAAMachine& Now = M();
			if (Now.State == EAAMachineState::Running && Now.Speed < 1.0f)
			{
				++SlowSteps;
				FirstSlowStep = FirstSlowStep < 0 ? Step : FirstSlowStep;
			}
			if (Now.State == EAAMachineState::Frozen && FrozeStep < 0)
			{
				FrozeStep = Step;
			}
			bSpeedOnlyFell &= Now.Speed <= LastSpeed;
			LastSpeed = Now.Speed;
		}
		const float NightTemp = M().MeanTemperature;
		const float NightSpeed = M().Speed;
		const double NightJoules = Heat.GetEnergyFromMachines() - GivenBeforeNight;
		const double FullJoules = static_cast<double>(Night.MachineWatts) * NightSteps * Dt;
		TestTrue(FString::Printf(TEXT("%s: the machine slowed in the night"), Night.Name), FirstSlowStep >= 0 && SlowSteps > 0);
		TestTrue(FString::Printf(TEXT("%s: its speed only fell as the room cooled"), Night.Name), bSpeedOnlyFell);
		TestTrue(FString::Printf(TEXT("%s: it gave less heat than at full speed (%.0f of %.0f J)"), Night.Name, NightJoules, FullJoules), NightJoules < 0.999 * FullJoules);
		TestEqual(FString::Printf(TEXT("%s: the hot side had no part in it"), Night.Name), M().HotFactor, 1.0f);
		TestEqual(FString::Printf(TEXT("%s: it never tripped"), Night.Name), M().TripCount, 0);
		if (Night.bFreezes)
		{
			TestTrue(FString::Printf(TEXT("%s: it slowed before it froze"), Night.Name), FrozeStep > FirstSlowStep && FirstSlowStep >= 0);
			TestEqual(FString::Printf(TEXT("%s: at the end of the night it is frozen"), Night.Name), M().State, EAAMachineState::Frozen);
			TestEqual(FString::Printf(TEXT("%s: it froze once"), Night.Name), M().FreezeCount, 1);
			TestTrue(FString::Printf(TEXT("%s: and is colder than TFreeze"), Night.Name), NightTemp < T.TFreeze);
		}
		else
		{
			TestEqual(FString::Printf(TEXT("%s: at the end of the night it is still running"), Night.Name), M().State, EAAMachineState::Running);
			TestTrue(FString::Printf(TEXT("%s: at a reduced speed (%.3f)"), Night.Name, NightSpeed), NightSpeed > 0.05f && NightSpeed < 0.95f);
			TestEqual(FString::Printf(TEXT("%s: it never froze"), Night.Name), M().FreezeCount, 0);
		}

		// The heater is switched on: 30 minutes.
		Heat.SetMachineEnabled(Heater, true);
		int32 RestartStep = -1;
		int32 FullSpeedStep = -1;
		for (int32 Step = 0; Step < 18000; ++Step)
		{
			Heat.Step(Dt);
			if (RestartStep < 0 && M().State == EAAMachineState::Running && M().Speed > NightSpeed)
			{
				RestartStep = Step;
				if (Night.bFreezes)
				{
					TestTrue(FString::Printf(TEXT("%s: it restarted only above the restart temperature (%.2f K)"), Night.Name, M().MeanTemperature),
						M().MeanTemperature > T.TFreeze + T.FreezeResetMargin);
				}
			}
			if (FullSpeedStep < 0 && M().Speed == 1.0f)
			{
				FullSpeedStep = Step;
			}
		}
		AddInfo(FString::Printf(TEXT("%s: by day %.2f K at speed 1; first slowed %.0f s into the night; %s; end of night %.2f K at speed %.3f, having given %.0f %% of full heat; heater on: speed rose after %.0f s, full speed after %.0f s; at the end %.2f K"),
			Night.Name, DayTemp, FirstSlowStep * Dt, FrozeStep >= 0 ? *FString::Printf(TEXT("froze after %.0f s"), FrozeStep * Dt) : TEXT("did not freeze"),
			NightTemp, NightSpeed, 100.0 * NightJoules / FullJoules, RestartStep * Dt, FullSpeedStep * Dt, M().MeanTemperature));
		TestTrue(FString::Printf(TEXT("%s: heated, the machine sped up"), Night.Name), RestartStep >= 0);
		TestEqual(FString::Printf(TEXT("%s: heated, it is running"), Night.Name), M().State, EAAMachineState::Running);
		TestEqual(FString::Printf(TEXT("%s: heated, it is back at full speed"), Night.Name), M().Speed, 1.0f);
		TestTrue(FString::Printf(TEXT("%s: and warmer than TCold"), Night.Name), M().MeanTemperature > T.TCold);
		TestEqual(FString::Printf(TEXT("%s: it did not freeze again"), Night.Name), M().FreezeCount, Night.bFreezes ? 1 : 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
