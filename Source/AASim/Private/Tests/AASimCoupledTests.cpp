#include "AASimWorld.h"
#include "AASimScenarios.h"
#include "AASimTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	using namespace AASimTests;

	FAACellBox CoupledBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	bool LoadTables(FAutomationTestBase& Test, FAAMaterialTable& Materials, FAAFluidTable& Fluids)
	{
		FString Error;
		if (!LoadFastMaterials(Test, Materials))
		{
			return false;
		}
		if (!LoadFastFluids(Fluids, Error))
		{
			Test.AddError(FString::Printf(TEXT("Data/fluids.json did not load: %s"), *Error));
			return false;
		}
		return true;
	}

	/** A closed coolant loop: pump, a pipe for the heat exchanger, a pipe for the radiator, and a return pipe. */
	struct FLoop
	{
		int32 Pump = -1;
		int32 ExchangerPipe = -1;
		int32 RadiatorPipe = -1;
		int32 ReturnPipe = -1;
	};

	FLoop BuildLoop(FAAFluidSystem& Fluids, int32 Fluid, double Rate)
	{
		FLoop Loop;
		const int32 A = Fluids.AddJunction(Fluid, 0.0);
		const int32 B = Fluids.AddJunction(Fluid, 0.0);
		const int32 C = Fluids.AddJunction(Fluid, 2.0);
		const int32 D = Fluids.AddJunction(Fluid, 2.0);
		Loop.Pump = Fluids.AddPump(A, B, Rate, 10.0);
		Loop.ExchangerPipe = Fluids.AddPipe(B, C, 2.0 * Rate, 10.0);
		Loop.RadiatorPipe = Fluids.AddPipe(C, D, 2.0 * Rate, 10.0);
		Loop.ReturnPipe = Fluids.AddPipe(D, A, 2.0 * Rate, 10.0);
		return Loop;
	}
}

/**
 * Energy is conserved across the two systems.
 * A hot steel block in a closed, insulated room gives heat to a coolant loop through a heat
 * exchanger. Tolerance: heat-world energy + fluid energy (+ what a radiator gave to the outside
 * air, in the second part) changes by at most 1e-9 of the total over 3,000 steps.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAACoupledEnergyTest, "AASim.Coupled.EnergyConserved", AASimTests::Flags)
bool FAACoupledEnergyTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAFluidTable FluidTable;
	if (!LoadTables(*this, Materials, FluidTable))
	{
		return false;
	}
	const int32 Oil = FluidTable.Find(TEXT("coolant_oil"));
	const FAACellBox Block = CoupledBox(6, 6, 6, 10, 10, 10);

	for (const bool bRadiator : { false, true })
	{
		FAASimWorld World;
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;  // insulated room
		World.Heat.Init(Materials, Params);
		World.Heat.EnsureChunks(CoupledBox(0, 0, 0, 32, 16, 16));
		World.Heat.SetMaterial(Block, Materials.Find(TEXT("steel")));
		World.Heat.SetTemperature(Block, 500.0f);

		World.Fluids.Init(FluidTable);
		const FLoop Loop = BuildLoop(World.Fluids, Oil, 60.0);
		const int32 Exchanger = World.AddHeatExchanger(Loop.ExchangerPipe, Block, 400.0, 2.0);
		TestTrue(TEXT("Exchanger was added"), Exchanger >= 0);
		if (bRadiator)
		{
			TestTrue(TEXT("Radiator was added"), World.AddRadiator(Loop.RadiatorPipe, 500.0, 4.0) >= 0);
		}

		const double BlockBefore = World.Heat.GetMeanTemperature(Block);
		const double FluidBefore = World.Fluids.GetTotalEnergy();
		const double Before = World.Heat.GetTotalEnergy() + FluidBefore;
		bool bFlowedTheRightWay = true;
		bool bNeverCrossed = true;
		for (int32 Step = 0; Step < 3000; ++Step)
		{
			World.Step(0.1f);
			bFlowedTheRightWay &= World.GetExchanger(Exchanger).Watts >= 0.0;  // hot block to cooler fluid
			bNeverCrossed &= World.Heat.GetMeanTemperature(Block) >= World.Fluids.GetSegment(Loop.ExchangerPipe).Temperature - 1.0e-3;
		}
		const double After = World.Heat.GetTotalEnergy() + World.Fluids.GetTotalEnergy() + World.GetEnergyRadiated();
		const double Relative = FMath::Abs(After - Before) / Before;
		AddInfo(FString::Printf(TEXT("%s: block %.2f K -> %.2f K, coolant now %.2f K, %.3e J moved into the fluid, %.3e J radiated; total energy changed by %.3e of itself (tolerance 1e-9)"),
			bRadiator ? TEXT("with radiator") : TEXT("no radiator"), BlockBefore, World.Heat.GetMeanTemperature(Block),
			World.Fluids.GetSegment(Loop.ExchangerPipe).Temperature, World.GetExchanger(Exchanger).TotalJoules, World.GetEnergyRadiated(), Relative));
		TestTrue(TEXT("Energy is conserved across heat world, fluid and outside air (1e-9)"), Relative <= 1.0e-9);
		TestTrue(TEXT("The block cooled"), World.Heat.GetMeanTemperature(Block) < BlockBefore - 10.0);
		TestTrue(TEXT("Heat only ever flowed from the hot block into the fluid"), bFlowedTheRightWay);
		TestTrue(TEXT("The block never ended up colder than the fluid it heats"), bNeverCrossed);
		TestEqual(TEXT("The fluid system counted the same heat as the exchanger"), World.Fluids.GetEnergyExchanged(),
			World.GetExchanger(Exchanger).TotalJoules - World.GetEnergyRadiated(), 1.0e-6 * FMath::Abs(World.GetExchanger(Exchanger).TotalJoules));
		if (bRadiator)
		{
			TestTrue(TEXT("The radiator gave heat to the outside air"), World.GetEnergyRadiated() > 0.0);
		}
		else
		{
			TestTrue(TEXT("Without a radiator the fluid keeps the heat"), World.Fluids.GetTotalEnergy() > FluidBefore);
		}
	}
	return true;
}

/**
 * A very strong exchanger only brings both sides to a common temperature: no overshoot.
 * Tolerance: after one step the still fluid is within 1e-4 K of the common temperature that the
 * two heat capacities give; a radiator never takes the fluid below ambient (1e-9 K).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAACoupledStableTest, "AASim.Coupled.NoOvershoot", AASimTests::Flags)
bool FAACoupledStableTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAFluidTable FluidTable;
	if (!LoadTables(*this, Materials, FluidTable))
	{
		return false;
	}
	const int32 Water = FluidTable.Find(TEXT("water"));
	const FAACellBox Block = CoupledBox(4, 4, 4, 8, 8, 8);

	FAASimWorld World;
	FAAHeatParams Params = TestParams(1.0f);
	Params.AmbientLossCoefficient = 0.0f;
	World.Heat.Init(Materials, Params);
	World.Heat.EnsureChunks(CoupledBox(0, 0, 0, 16, 16, 16));
	World.Heat.SetMaterial(Block, Materials.Find(TEXT("steel")));
	World.Heat.SetTemperature(Block, 400.0f);
	World.Fluids.Init(FluidTable);
	// Two junctions and one pipe, no pump: the fluid stands still.
	const int32 A = World.Fluids.AddJunction(Water, 0.0);
	const int32 B = World.Fluids.AddJunction(Water, 0.0);
	const int32 Pipe = World.Fluids.AddPipe(A, B, 120.0, 10.0);
	World.AddHeatExchanger(Pipe, Block, 1.0e9, 1.0e3);  // absurdly strong

	const double CellCapacity = World.Heat.GetHeatCapacity(Block);
	const double FluidCapacity = World.Fluids.GetSegmentHeatCapacity(Pipe);
	const double FluidStart = World.Fluids.GetSegment(Pipe).Temperature;
	const double Common = (CellCapacity * 400.0 + FluidCapacity * FluidStart) / (CellCapacity + FluidCapacity);

	World.Step(0.1f);
	const double FluidAfter = World.Fluids.GetSegment(Pipe).Temperature;
	AddInfo(FString::Printf(TEXT("block 400 K (%.3e J/K), fluid %.2f K (%.3e J/K): common temperature %.6f K, fluid after one step %.6f K"),
		CellCapacity, FluidStart, FluidCapacity, Common, FluidAfter));
	TestEqual(TEXT("One step brings the fluid to the common temperature, not past it"), FluidAfter, Common, 1.0e-4);

	bool bOrdered = true;
	for (int32 Step = 0; Step < 200; ++Step)
	{
		World.Step(0.1f);
		const double Fluid = World.Fluids.GetSegment(Pipe).Temperature;
		bOrdered &= FMath::IsFinite(Fluid) && Fluid > FluidStart && Fluid < 400.0;
	}
	TestTrue(TEXT("The fluid stays between its start and the block's start for 200 more steps"), bOrdered);

	// A strong radiator takes hot fluid down to ambient and no further. Oil, since spec 003a stage G:
	// the ambient here is below freezing, and water now stops at 0 C and freezes (checked below).
	const int32 Oil = FluidTable.Find(TEXT("coolant_oil"));
	FAASimWorld Second;
	Second.Heat.Init(Materials, TestParams(1.0f));
	Second.Fluids.Init(FluidTable);
	const int32 C = Second.Fluids.AddJunction(Oil, 0.0);
	const int32 D = Second.Fluids.AddJunction(Oil, 0.0);
	const int32 HotPipe = Second.Fluids.AddPipe(C, D, 120.0, 10.0);
	Second.AddRadiator(HotPipe, 1.0e9, 1.0e3);
	const double Ambient = Second.Heat.GetParams().AmbientTemperature;
	Second.Step(0.1f);
	TestEqual(TEXT("A strong radiator brings the fluid to ambient in one step"), Second.Fluids.GetSegment(HotPipe).Temperature, Ambient, 1.0e-9);
	Second.Step(0.1f);
	TestEqual(TEXT("...and it stays there"), Second.Fluids.GetSegment(HotPipe).Temperature, Ambient, 1.0e-9);
	TestTrue(TEXT("The heat it gave off is counted"), Second.GetEnergyRadiated() > 0.0);

	// The same with water: one step takes it to the melting point and freezes the part of it that the
	// rest of the heat is worth; it is never colder than ambient, and ends there, all ice.
	FAASimWorld Third;
	Third.Heat.Init(Materials, TestParams(1.0f));
	Third.Fluids.Init(FluidTable);
	const int32 E = Third.Fluids.AddJunction(Water, 0.0);
	const int32 F = Third.Fluids.AddJunction(Water, 0.0);
	const int32 WaterPipe = Third.Fluids.AddPipe(E, F, 120.0, 10.0);
	Third.AddRadiator(WaterPipe, 1.0e9, 1.0e3);
	const FAAFluid& WaterFluid = FluidTable[Water];
	const double StartKelvin = Third.Fluids.GetSegment(WaterPipe).Temperature;
	Third.Step(0.1f);
	TestEqual(TEXT("Water under a strong radiator below freezing stops at its melting point in one step"), Third.Fluids.GetSegment(WaterPipe).Temperature, WaterFluid.MeltingPoint, 1.0e-9);
	TestEqual(TEXT("...with the rest of the heat taken out of it as ice"), Third.Fluids.GetSegment(WaterPipe).Frozen,
		(WaterFluid.MeltingPoint - Ambient) * WaterFluid.SpecificHeat / WaterFluid.LatentHeatFusion, 1.0e-9);
	TestTrue(TEXT("...having started warmer"), StartKelvin > WaterFluid.MeltingPoint);
	bool bNeverBelowAmbient = true;
	for (int32 Step = 0; Step < 40; ++Step)
	{
		Third.Step(0.1f);
		bNeverBelowAmbient &= Third.Fluids.GetSegment(WaterPipe).Temperature >= Ambient - 1.0e-9;
	}
	TestTrue(TEXT("It is never colder than ambient"), bNeverBelowAmbient);
	TestEqual(TEXT("It ends at ambient"), Third.Fluids.GetSegment(WaterPipe).Temperature, Ambient, 1.0e-6);
	TestEqual(TEXT("...all ice"), Third.Fluids.GetSegment(WaterPipe).Frozen, 1.0);
	return true;
}

/**
 * A coolant loop with a radiator keeps a machine below TTrip when the same machine without it trips.
 * The machine makes 20 kW and has no slow-down band (TWarn = TTrip), so on its own it heats until
 * it trips. Tolerance: without the loop it trips at least once in 20 minutes; with the loop it
 * never trips and never comes within 10 K of TTrip. The energy books of the cooled run close
 * within 1e-6 of the heat the machine made.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAACoupledCoolantTest, "AASim.Coupled.CoolantLoopPreventsTrip", AASimTests::Flags)
bool FAACoupledCoolantTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAFluidTable FluidTable;
	if (!LoadTables(*this, Materials, FluidTable))
	{
		return false;
	}
	const int32 Oil = FluidTable.Find(TEXT("coolant_oil"));
	const FAACellBox MachineBox = CoupledBox(7, 7, 7, 9, 9, 9);
	const float TTrip = AAScenarios::MachineTTrip;

	struct FOutcome
	{
		int32 Trips = 0;
		float Hottest = 0.0f;
		float Final = 0.0f;
		double BooksMismatch = 0.0;
		double Radiated = 0.0;
		double CoolantTemperature = 0.0;
		uint64 Hash = 0;
	};
	auto Run = [&](bool bCoolant)
	{
		FAASimWorld World;
		World.Heat.Init(Materials, TestParams(1.0f));
		World.Heat.EnsureChunks(CoupledBox(0, 0, 0, 16, 16, 16));
		const int32 Machine = World.Heat.AddMachine(MachineBox, 20000.0f, TTrip, TTrip, AAScenarios::MachineTReset, Body(Materials));
		World.Fluids.Init(FluidTable);
		FLoop Loop;
		if (bCoolant)
		{
			Loop = BuildLoop(World.Fluids, Oil, 60.0);
			World.AddHeatExchanger(Loop.ExchangerPipe, MachineBox, 250.0, 2.0);  // 500 W/K
			World.AddRadiator(Loop.RadiatorPipe, 500.0, 4.0);                     // 2,000 W/K
		}
		const double Before = World.Heat.GetTotalEnergy() + World.Fluids.GetTotalEnergy();

		FOutcome Outcome;
		for (int32 Step = 0; Step < 12000; ++Step)
		{
			World.Step(0.1f);
			Outcome.Hottest = FMath::Max(Outcome.Hottest, World.Heat.GetMachine(Machine).MeanTemperature);
		}
		Outcome.Trips = World.Heat.GetMachine(Machine).TripCount;
		Outcome.Final = World.Heat.GetMachine(Machine).MeanTemperature;
		Outcome.Radiated = World.GetEnergyRadiated();
		Outcome.CoolantTemperature = bCoolant ? World.Fluids.GetSegment(Loop.ExchangerPipe).Temperature : 0.0;
		// Heat made by the machine = heat now stored + heat that left (edge of the region, radiator).
		const double Stored = World.Heat.GetTotalEnergy() + World.Fluids.GetTotalEnergy() - Before;
		const double Left = World.Heat.GetEnergyLostToAmbient() + World.GetEnergyRadiated();
		Outcome.BooksMismatch = FMath::Abs(World.Heat.GetEnergyFromMachines() - Stored - Left) / World.Heat.GetEnergyFromMachines();
		Outcome.Hash = World.ComputeStateHash();
		return Outcome;
	};

	const FOutcome Bare = Run(false);
	const FOutcome Cooled = Run(true);
	const FOutcome CooledAgain = Run(true);
	AddInfo(FString::Printf(TEXT("no coolant: %d trips, hottest %.2f K. With coolant loop and radiator: %d trips, hottest %.2f K, settles at %.2f K, coolant at %.2f K, %.3e J radiated; books mismatch %.3e and %.3e (tolerance 1e-6)"),
		Bare.Trips, Bare.Hottest, Cooled.Trips, Cooled.Hottest, Cooled.Final, Cooled.CoolantTemperature, Cooled.Radiated, Bare.BooksMismatch, Cooled.BooksMismatch));
	TestTrue(TEXT("Without the coolant loop the machine trips"), Bare.Trips >= 1);
	TestTrue(TEXT("...at its trip temperature"), Bare.Hottest >= TTrip);
	TestEqual(TEXT("With the coolant loop it never trips"), Cooled.Trips, 0);
	TestTrue(TEXT("...and stays at least 10 K below TTrip"), Cooled.Hottest < TTrip - 10.0f);
	TestTrue(TEXT("The radiator carried heat away"), Cooled.Radiated > 0.0);
	TestTrue(TEXT("The coolant is warmer than the outside air"), Cooled.CoolantTemperature > 263.15 + 1.0);
	TestTrue(TEXT("Energy books close without the loop (1e-6)"), Bare.BooksMismatch <= 1.0e-6);
	TestTrue(TEXT("Energy books close with the loop (1e-6)"), Cooled.BooksMismatch <= 1.0e-6);
	TestEqual(TEXT("Two cooled runs are bitwise identical"), Cooled.Hash, CooledAgain.Hash);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
