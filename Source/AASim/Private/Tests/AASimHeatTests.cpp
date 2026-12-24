#include "AASimHeat.h"
#include "AASimScenarios.h"
#include "AASimTestCommon.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

// Every tolerance used below is stated next to the check that uses it, and listed in
// docs/reports/002-sim-core.md. Measured values are written to the test log as "info" lines.

namespace
{
	using namespace AASimTests;

	FAACellBox Box(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	bool AllFinite(const FAAHeatWorld& World, const FAACellBox& Region, float MinAllowed, float MaxAllowed, float& OutMin, float& OutMax)
	{
		OutMin = TNumericLimits<float>::Max();
		OutMax = -TNumericLimits<float>::Max();
		bool bOk = true;
		for (int32 Z = Region.Min.Z; Z < Region.Max.Z; ++Z)
		{
			for (int32 Y = Region.Min.Y; Y < Region.Max.Y; ++Y)
			{
				for (int32 X = Region.Min.X; X < Region.Max.X; ++X)
				{
					const float T = World.GetTemperature(FIntVector(X, Y, Z));
					bOk &= FMath::IsFinite(T) && T >= MinAllowed && T <= MaxAllowed;
					OutMin = FMath::Min(OutMin, T);
					OutMax = FMath::Max(OutMax, T);
				}
			}
		}
		return bOk;
	}

	/** Largest temperature difference between two worlds over a region. */
	float MaxDifference(const FAAHeatWorld& A, const FAAHeatWorld& B, const FAACellBox& Region)
	{
		float Worst = 0.0f;
		for (int32 Z = Region.Min.Z; Z < Region.Max.Z; ++Z)
		{
			for (int32 Y = Region.Min.Y; Y < Region.Max.Y; ++Y)
			{
				for (int32 X = Region.Min.X; X < Region.Max.X; ++X)
				{
					const FIntVector Cell(X, Y, Z);
					Worst = FMath::Max(Worst, FMath::Abs(A.GetTemperature(Cell) - B.GetTemperature(Cell)));
				}
			}
		}
		return Worst;
	}

	// ------------------------------------------------------------------------------------------
	// Shared bodies for the tests that run at both cell sizes
	// ------------------------------------------------------------------------------------------

	/**
	 * Closed insulated box, no losses: total energy is conserved.
	 * Tolerances: with no sources, |E_end - E_start| <= 1e-9 * E_start. With a machine,
	 * |E_end - E_start - E_machine| <= 1e-8 * E_machine. (Was 1e-5 with float cells. What is left is the
	 * rounding of reading a 600 kJ change off a total of 2e10 J: measured 1e-10.)
	 */
	bool RunEnergyConserved(FAutomationTestBase& Test, float CellSize)
	{
		FAAMaterialTable Table;
		if (!LoadFastMaterials(Test, Table))
		{
			return false;
		}
		FAAHeatParams Params = TestParams(CellSize);
		Params.AmbientLossCoefficient = 0.0f;  // insulated: nothing leaves

		const int32 Steel = Table.Find(TEXT("steel"));
		const int32 Copper = Table.Find(TEXT("copper"));
		const int32 Concrete = Table.Find(TEXT("concrete"));
		const int32 Insulation = Table.Find(TEXT("insulation"));

		auto Build = [&](FAAHeatWorld& World)
		{
			World.Init(Table, Params);
			World.EnsureChunks(Box(0, 0, 0, 32, 32, 32));        // 2 x 2 x 2 chunks, so heat crosses chunk borders
			World.SetMaterial(Box(0, 0, 0, 32, 32, 2), Concrete);
			World.SetMaterial(Box(10, 10, 2, 22, 12, 20), Steel);
			World.SetMaterial(Box(14, 14, 8, 18, 18, 24), Copper);
			World.SetMaterial(Box(4, 20, 2, 12, 28, 10), Insulation);
			World.SetTemperature(Box(12, 12, 12, 20, 20, 20), 450.0f);  // a hot blob across all eight chunks
			World.SetTemperature(Box(2, 2, 2, 6, 6, 6), 200.0f);        // and a cold one
		};

		// Part 1: no sources.
		{
			FAAHeatWorld World;
			Build(World);
			const double Before = World.GetTotalEnergy();
			for (int32 Step = 0; Step < 2000; ++Step)
			{
				World.Step(0.1f);
			}
			const double After = World.GetTotalEnergy();
			const double Relative = FMath::Abs(After - Before) / Before;
			Test.AddInfo(FString::Printf(TEXT("cell %.1f m, no sources: energy %.6e -> %.6e J, relative change %.3e (tolerance 1e-9)"),
				CellSize, Before, After, Relative));
			Test.TestTrue(TEXT("Energy is conserved without sources (relative change <= 1e-9)"), Relative <= 1.0e-9);
			Test.TestEqual(TEXT("Nothing was lost to ambient"), World.GetEnergyLostToAmbient(), 0.0);
		}

		// Part 2: a machine adds a known amount of heat.
		{
			FAAHeatWorld World;
			Build(World);
			const int32 Machine = World.AddMachine(Box(24, 24, 2, 28, 28, 6), 3000.0f, 5000.0f, 6000.0f, 4000.0f, Body(Table));
			Test.TestTrue(TEXT("Machine was added"), Machine >= 0);
			const double Before = World.GetTotalEnergy();
			for (int32 Step = 0; Step < 2000; ++Step)
			{
				World.Step(0.1f);
			}
			const double After = World.GetTotalEnergy();
			const double Added = World.GetEnergyFromMachines();
			const double Relative = FMath::Abs(After - Before - Added) / Added;
			Test.AddInfo(FString::Printf(TEXT("cell %.1f m, machine: added %.6e J, stored energy rose by %.6e J, relative mismatch %.3e (tolerance 1e-8)"),
				CellSize, Added, After - Before, Relative));
			Test.TestEqual(TEXT("The machine reports 3 kW for 200 s"), Added, 600000.0, 1.0);
			Test.TestTrue(TEXT("Stored energy rose by what the machine put in (mismatch <= 1e-8 of it)"), Relative <= 1.0e-8);
		}
		return true;
	}

	/**
	 * Stability: 100,000 steps at the largest allowed dt never produce NaN or blow-up.
	 * Tolerance: every temperature stays finite and inside [coldest start - 0.01 K, hottest start + 0.01 K]
	 * (with no sources above trip level the solver may never leave the range it started in).
	 */
	bool RunStability(FAutomationTestBase& Test, float CellSize)
	{
		FAAMaterialTable Table;
		if (!LoadFastMaterials(Test, Table))
		{
			return false;
		}
		FAAHeatParams Params = TestParams(CellSize);

		FAAHeatWorld World;
		World.Init(Table, Params);
		const FAACellBox Region = Box(0, 0, 0, 16, 16, 32);  // two chunks, one above the other
		World.EnsureChunks(Region);
		World.SetMaterial(Box(0, 0, 0, 16, 16, 2), Table.Find(TEXT("concrete")));
		World.SetMaterial(Box(2, 2, 2, 6, 6, 12), Table.Find(TEXT("copper")));     // the material that sets alpha_max
		World.SetMaterial(Box(9, 9, 2, 14, 14, 5), Table.Find(TEXT("insulation")));
		World.SetTemperature(Box(2, 2, 2, 6, 6, 12), 420.0f);                       // hottest start
		World.SetTemperature(Box(8, 2, 20, 12, 6, 24), 180.0f);                     // colder than ambient
		const int32 Machine = World.AddMachine(Box(8, 3, 2, 12, 7, 6), 20000.0f,
			AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body(Table));

		const float Dt = FloatAtMost(World.GetMaxStableDt());
		const float Lowest = 180.0f - 0.01f;
		const float Highest = 420.0f + 0.01f;

		bool bOk = true;
		float Min = 0.0f;
		float Max = 0.0f;
		for (int32 Step = 0; Step < 100000 && bOk; ++Step)
		{
			World.Step(Dt);
			if ((Step + 1) % 5000 == 0)
			{
				bOk = AllFinite(World, Region, Lowest, Highest, Min, Max);
			}
		}
		Test.AddInfo(FString::Printf(TEXT("cell %.1f m: dt %.6f s (limit %.6f s, alpha_max %.4f m2/s), after %llu steps min %.3f K, max %.3f K, machine tripped %d times"),
			CellSize, Dt, World.GetMaxStableDt(), World.GetMaxDiffusivity(), World.GetStepCount(), Min, Max, World.GetMachine(Machine).TripCount));
		Test.TestEqual(TEXT("The largest allowed dt needs exactly one conduction substep"), World.GetStats().Substeps, 1);
		Test.TestEqual(TEXT("All 100,000 steps ran"), World.GetStepCount(), static_cast<uint64>(100000));
		Test.TestTrue(TEXT("Temperatures stayed finite and inside the range they started in"), bOk);
		return true;
	}
}

// ---------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatMaterialsLoadTest, "AASim.Heat.MaterialsLoad", AASimTests::Flags)
bool FAAHeatMaterialsLoadTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadMaterials(*this, Table))
	{
		return false;
	}
	const int32 Air = Table.Find(TEXT("air"));
	const int32 Steel = Table.Find(TEXT("steel"));
	const int32 Concrete = Table.Find(TEXT("concrete"));
	const int32 Copper = Table.Find(TEXT("copper"));
	const int32 Insulation = Table.Find(TEXT("insulation"));
	TestEqual(TEXT("Air is material 0, the fill of new chunks"), Air, 0);
	TestTrue(TEXT("steel, concrete, copper and insulation exist"), Steel > 0 && Concrete > 0 && Copper > 0 && Insulation > 0);
	if (Air != 0 || Steel < 0 || Concrete < 0 || Copper < 0 || Insulation < 0)
	{
		return false;
	}
	TestFalse(TEXT("Air is not solid"), Table[Air].bIsSolid);
	TestTrue(TEXT("Steel is solid"), Table[Steel].bIsSolid);
	TestEqual(TEXT("The table was loaded with the time scale of Data/scale.json"), Table.TimeScale, 36.0);
	TestEqual(TEXT("Conductivities are real: steel 50 W/(m K)"), Table[Steel].Conductivity, 50.0f);
	TestEqual(TEXT("Specific heats are divided by the time scale: steel 490 / 36 J/(kg K)"), static_cast<double>(Table[Steel].SpecificHeat), 490.0 / 36.0, 1.0e-5);

	// Real ratios survive the scaling: metal >> concrete >> air (tolerance 1e-4 relative).
	TestEqual(TEXT("steel : air conductivity"), static_cast<double>(Table[Steel].Conductivity) / Table[Air].Conductivity, 50.0 / 0.026, 0.2);
	TestEqual(TEXT("copper : steel conductivity"), static_cast<double>(Table[Copper].Conductivity) / Table[Steel].Conductivity, 8.0, 1.0e-3);
	TestTrue(TEXT("metal >> concrete >> air"), Table[Steel].Conductivity > 10.0f * Table[Concrete].Conductivity && Table[Concrete].Conductivity > 10.0f * Table[Air].Conductivity);

	// Bad input is refused with a message, not a crash.
	FAAMaterialTable Bad;
	FString Error;
	TestFalse(TEXT("Broken JSON is refused"), Bad.LoadFromJsonString(TEXT("{ \"materials\": [ { \"name\": "), Error));
	TestFalse(TEXT("A material without a density is refused"), Bad.LoadFromJsonString(TEXT("{ \"materials\": [ { \"name\": \"x\", \"specificHeat\": 1, \"conductivity\": 1, \"isSolid\": true } ] }"), Error));
	TestTrue(TEXT("A refusal explains itself"), !Error.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatQueriesTest, "AASim.Heat.Queries", AASimTests::Flags)
bool FAAHeatQueriesTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	for (const float CellSize : { 1.0f, 0.5f })
	{
		FAAHeatParams Params = TestParams(CellSize);
		FAAHeatWorld World;
		TestTrue(TEXT("Init succeeds"), World.Init(Table, Params));
		TestEqual(TEXT("A new world has no chunks"), World.GetStats().NumChunks, 0);
		TestEqual(TEXT("A cell outside every chunk reads as ambient"), World.GetTemperature(FIntVector(100, -50, 7)), Params.AmbientTemperature);

		// Chunks appear on demand, also at negative coordinates.
		World.SetTemperature(Box(-1, -1, -1, 1, 1, 1), 300.0f);
		TestEqual(TEXT("A 2 x 2 x 2 box around the origin touches eight chunks"), World.GetStats().NumChunks, 8);
		TestEqual(TEXT("Written temperature reads back"), World.GetTemperature(FIntVector(-1, 0, -1)), 300.0f);
		TestEqual(TEXT("Neighbouring cell is still ambient"), World.GetTemperature(FIntVector(1, 0, 0)), Params.AmbientTemperature);

		const int32 Steel = Table.Find(TEXT("steel"));
		World.SetMaterial(Box(0, 0, 0, 1, 1, 1), Steel);
		TestEqual(TEXT("Written material reads back"), World.GetMaterial(FIntVector(0, 0, 0)), Steel);

		// Mean over a box: 8 cells at 300 K out of 64 (tolerance 1e-3 K).
		const double ExpectedMean = (8.0 * 300.0 + 56.0 * Params.AmbientTemperature) / 64.0;
		TestEqual(TEXT("Mean temperature over a box"), World.GetMeanTemperature(Box(-2, -2, -2, 2, 2, 2)), ExpectedMean, 1.0e-3);

		// Total energy is the sum of rho * c * V * T (tolerance 1e-9 relative).
		const double Volume = static_cast<double>(CellSize) * CellSize * CellSize;
		const double RhoCAir = static_cast<double>(Table[0].Density) * Table[0].SpecificHeat;
		const double RhoCSteel = static_cast<double>(Table[Steel].Density) * Table[Steel].SpecificHeat;
		const double NumCells = 8.0 * FAAHeatWorld::CellsPerChunk;
		const double Expected = Volume * (RhoCAir * ((NumCells - 8.0) * Params.AmbientTemperature + 7.0 * 300.0) + RhoCSteel * 300.0);
		TestTrue(TEXT("Total stored energy matches the sum over cells"), FMath::Abs(World.GetTotalEnergy() - Expected) <= 1.0e-9 * Expected);

		const int32 Machine = World.AddMachine(Box(4, 4, 4, 6, 6, 6), 1000.0f, 340.0f, 360.0f, 320.0f, Steel);
		TestEqual(TEXT("First machine has index 0"), Machine, 0);
		TestTrue(TEXT("A new machine runs at full speed"), World.GetMachine(0).State == EAAMachineState::Running && World.GetMachine(0).Speed == 1.0f);
		TestEqual(TEXT("An empty box is refused"), World.AddMachine(Box(0, 0, 0, 0, 5, 5), 1.0f, 1.0f, 2.0f, 0.5f), -1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatEnergyConserved1mTest, "AASim.Heat.EnergyConserved.Cell1m", AASimTests::Flags)
bool FAAHeatEnergyConserved1mTest::RunTest(const FString& Parameters)
{
	return RunEnergyConserved(*this, 1.0f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatEnergyConserved05mTest, "AASim.Heat.EnergyConserved.Cell05m", AASimTests::Flags)
bool FAAHeatEnergyConserved05mTest::RunTest(const FString& Parameters)
{
	return RunEnergyConserved(*this, 0.5f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatStability1mTest, "AASim.Heat.Stability.Cell1m", AASimTests::Flags)
bool FAAHeatStability1mTest::RunTest(const FString& Parameters)
{
	return RunStability(*this, 1.0f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatStability05mTest, "AASim.Heat.Stability.Cell05m", AASimTests::Flags)
bool FAAHeatStability05mTest::RunTest(const FString& Parameters)
{
	return RunStability(*this, 0.5f);
}

/**
 * Point source in a symmetric box: the field is symmetric.
 * Tolerance: none. Mirrored cells must be equal bit for bit (the solver sums each axis pair first to make them so).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatSymmetryTest, "AASim.Heat.PointSourceSymmetric", AASimTests::Flags)
bool FAAHeatSymmetryTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	const int32 N = 32;  // 2 x 2 x 2 chunks; the source sits on the corner where all eight meet
	for (const bool bBuoyancy : { false, true })
	{
		FAAHeatParams Params = TestParams(1.0f);
		if (!bBuoyancy)
		{
			Params.BuoyancyDiffusivity = 0.0f;
		}
		FAAHeatWorld World;
		World.Init(Table, Params);
		World.EnsureChunks(Box(0, 0, 0, N, N, N));
		World.AddMachine(Box(15, 15, 15, 17, 17, 17), 4000.0f, 5000.0f, 6000.0f, 4000.0f, Body(Table));
		for (int32 Step = 0; Step < 600; ++Step)
		{
			World.Step(0.1f);
		}

		float WorstX = 0.0f;
		float WorstY = 0.0f;
		float WorstZ = 0.0f;
		float WorstSwap = 0.0f;
		float Hottest = 0.0f;
		for (int32 Z = 0; Z < N; ++Z)
		{
			for (int32 Y = 0; Y < N; ++Y)
			{
				for (int32 X = 0; X < N; ++X)
				{
					const float T = World.GetTemperature(FIntVector(X, Y, Z));
					Hottest = FMath::Max(Hottest, T);
					WorstX = FMath::Max(WorstX, FMath::Abs(T - World.GetTemperature(FIntVector(N - 1 - X, Y, Z))));
					WorstY = FMath::Max(WorstY, FMath::Abs(T - World.GetTemperature(FIntVector(X, N - 1 - Y, Z))));
					WorstZ = FMath::Max(WorstZ, FMath::Abs(T - World.GetTemperature(FIntVector(X, Y, N - 1 - Z))));
					WorstSwap = FMath::Max(WorstSwap, FMath::Abs(T - World.GetTemperature(FIntVector(Y, X, Z))));
				}
			}
		}
		AddInfo(FString::Printf(TEXT("buoyancy %s: hottest %.3f K; worst mirror difference x %.3e, y %.3e, z %.3e, x<->y %.3e K (tolerance 0)"),
			bBuoyancy ? TEXT("on") : TEXT("off"), Hottest, WorstX, WorstY, WorstZ, WorstSwap));
		TestTrue(TEXT("The source heated the box"), Hottest > Params.AmbientTemperature + 5.0f);
		TestTrue(TEXT("Mirror symmetry in x (exact)"), WorstX == 0.0f);
		TestTrue(TEXT("Mirror symmetry in y (exact)"), WorstY == 0.0f);
		TestTrue(TEXT("Symmetry under swapping x and y (exact)"), WorstSwap == 0.0f);
		if (bBuoyancy)
		{
			TestTrue(TEXT("With buoyancy, up and down are no longer the same"), WorstZ > 0.1f);
		}
		else
		{
			TestTrue(TEXT("Without buoyancy, mirror symmetry in z too (exact)"), WorstZ == 0.0f);
		}
	}
	return true;
}

/**
 * 1D rod between two fixed temperatures: steady state matches the analytic linear profile.
 * Tolerance: 0.001 K at every cell of the rod (the ends are 100 K apart).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatRodTest, "AASim.Heat.RodSteadyStateLinear", AASimTests::Flags)
bool FAAHeatRodTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	FAAHeatParams Params = TestParams(1.0f);
	Params.AmbientLossCoefficient = 0.0f;  // the sides of the rod are insulated

	const int32 Copper = Table.Find(TEXT("copper"));
	const int32 Length = 32;  // two chunks end to end, so the profile crosses a chunk border
	const float ColdEnd = 300.0f;
	const float HotEnd = 400.0f;

	FAAHeatWorld World;
	World.Init(Table, Params);
	const FAACellBox Rod = Box(0, 0, 0, Length, 16, 16);
	World.SetMaterial(Rod, Copper);
	World.SetTemperature(Rod, 350.0f);

	// Time for the slowest mode to decay: L^2 / (pi^2 alpha). Run 25 of those.
	const double Alpha = static_cast<double>(Table[Copper].Conductivity) / (static_cast<double>(Table[Copper].Density) * Table[Copper].SpecificHeat);
	const double SlowestMode = static_cast<double>(Length * Length) / (PI * PI * Alpha);
	const float Dt = FloatAtMost(World.GetMaxStableDt());
	const int32 Steps = FMath::Min(FMath::CeilToInt32(25.0 * SlowestMode / Dt), 400000);

	for (int32 Step = 0; Step < Steps; ++Step)
	{
		World.SetTemperature(Box(0, 0, 0, 1, 16, 16), ColdEnd);
		World.SetTemperature(Box(Length - 1, 0, 0, Length, 16, 16), HotEnd);
		World.Step(Dt);
	}
	World.SetTemperature(Box(0, 0, 0, 1, 16, 16), ColdEnd);
	World.SetTemperature(Box(Length - 1, 0, 0, Length, 16, 16), HotEnd);

	float Worst = 0.0f;
	for (int32 X = 0; X < Length; ++X)
	{
		const float Expected = ColdEnd + (HotEnd - ColdEnd) * static_cast<float>(X) / static_cast<float>(Length - 1);
		for (const FIntVector& Probe : { FIntVector(X, 0, 0), FIntVector(X, 7, 9), FIntVector(X, 15, 15) })
		{
			Worst = FMath::Max(Worst, FMath::Abs(World.GetTemperature(Probe) - Expected));
		}
	}
	AddInfo(FString::Printf(TEXT("%d steps of %.5f s: worst difference from the linear profile %.3e K (tolerance 1e-3)"), Steps, Dt, Worst));
	TestTrue(TEXT("Steady state is the straight line between the two ends (<= 0.001 K)"), Worst <= 1.0e-3f);
	return true;
}

/**
 * Buoyancy: a warm blob's centre of heat moves upward.
 * Tolerance: it must rise by at least 1 m in 30 s; with buoyancy off it must stay within 0.01 m.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatBuoyancyTest, "AASim.Heat.BuoyancyMovesHeatUp", AASimTests::Flags)
bool FAAHeatBuoyancyTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	for (const float CellSize : { 1.0f, 0.5f })
	{
		const int32 Scale = FMath::RoundToInt32(1.0f / CellSize);  // cells per metre
		double RiseWith = 0.0;
		double RiseWithout = 0.0;
		for (const bool bBuoyancy : { true, false })
		{
			FAAHeatParams Params = TestParams(CellSize);
			Params.AmbientLossCoefficient = 0.0f;
			if (!bBuoyancy)
			{
				Params.BuoyancyDiffusivity = 0.0f;
			}
			FAAHeatWorld World;
			World.Init(Table, Params);
			// A 16 x 16 m column of air, 32 m tall, with a 4 m warm blob in the middle.
			const FAACellBox Region = Box(0, 0, 0, 16 * Scale, 16 * Scale, 32 * Scale);
			World.EnsureChunks(Region);
			World.SetTemperature(Box(6 * Scale, 6 * Scale, 14 * Scale, 10 * Scale, 10 * Scale, 18 * Scale), Params.AmbientTemperature + 60.0f);

			auto CentreOfHeat = [&]()
			{
				double Weighted = 0.0;
				double Total = 0.0;
				for (int32 Z = Region.Min.Z; Z < Region.Max.Z; ++Z)
				{
					const double Excess = World.GetMeanTemperature(Box(Region.Min.X, Region.Min.Y, Z, Region.Max.X, Region.Max.Y, Z + 1)) - Params.AmbientTemperature;
					Weighted += Excess * (Z + 0.5) * CellSize;
					Total += Excess;
				}
				return Weighted / Total;
			};

			const double Before = CentreOfHeat();
			for (int32 Step = 0; Step < 300; ++Step)
			{
				World.Step(0.1f);
			}
			(bBuoyancy ? RiseWith : RiseWithout) = CentreOfHeat() - Before;
		}
		AddInfo(FString::Printf(TEXT("cell %.1f m: centre of heat rose %.3f m in 30 s with buoyancy, %.5f m without"), CellSize, RiseWith, RiseWithout));
		TestTrue(TEXT("With buoyancy the centre of heat rises by at least 1 m"), RiseWith >= 1.0);
		TestTrue(TEXT("Without buoyancy it stays where it is (within 0.01 m)"), FMath::Abs(RiseWithout) <= 0.01);
	}
	return true;
}

/**
 * Ambient loss: an open warm region relaxes exponentially toward ambient.
 * A block of warm air open on all six sides, with a loss coefficient small enough that the block
 * stays nearly even inside, cools like one lump: excess(t) = excess(0) * exp(-t / tau) with
 * tau = rho c V / (coefficient * area).
 * Tolerance: within 2 % of the starting excess at every checkpoint over two time constants.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatAmbientLossTest, "AASim.Heat.AmbientLossExponential", AASimTests::Flags)
bool FAAHeatAmbientLossTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	for (const float CellSize : { 1.0f, 0.5f })
	{
		FAAHeatParams Params = TestParams(CellSize);
		const double RhoC = static_cast<double>(Table[0].Density) * Table[0].SpecificHeat;
		const double Conductivity = Table[0].Conductivity;
		const double Side = 16.0 * CellSize;         // one chunk of air, metres
		const double LumpLength = Side / 6.0;        // volume / area
		// Biot number 0.02: the inside evens out 50 times faster than heat leaves.
		Params.AmbientLossCoefficient = static_cast<float>(0.02 * Conductivity / LumpLength);
		const double Tau = RhoC * LumpLength / static_cast<double>(Params.AmbientLossCoefficient);

		FAAHeatWorld World;
		World.Init(Table, Params);
		const FAACellBox Region = Box(0, 0, 0, 16, 16, 16);
		const float StartExcess = 100.0f;
		World.SetTemperature(Region, Params.AmbientTemperature + StartExcess);

		const float Dt = 0.1f;
		const int32 Steps = FMath::CeilToInt32(2.0 * Tau / Dt);
		const int32 Checkpoint = FMath::Max(Steps / 8, 1);
		double WorstError = 0.0;
		double PreviousExcess = StartExcess;
		bool bMonotone = true;
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			World.Step(Dt);
			if (Step % Checkpoint == 0)
			{
				const double Excess = World.GetMeanTemperature(Region) - Params.AmbientTemperature;
				const double Expected = StartExcess * FMath::Exp(-(Step * static_cast<double>(Dt)) / Tau);
				WorstError = FMath::Max(WorstError, FMath::Abs(Excess - Expected));
				bMonotone &= Excess < PreviousExcess && Excess > 0.0;
				PreviousExcess = Excess;
			}
		}
		AddInfo(FString::Printf(TEXT("cell %.1f m: tau %.1f s, %d steps, worst difference from the exponential %.3f K of %.0f K (tolerance 2 %%), final excess %.3f K (exp(-2) would be %.3f K)"),
			CellSize, Tau, Steps, WorstError, StartExcess, PreviousExcess, StartExcess * FMath::Exp(-2.0)));
		TestTrue(TEXT("The excess falls steadily and never below ambient"), bMonotone);
		TestTrue(TEXT("The excess follows exp(-t / tau) within 2 % of the starting excess"), WorstError <= 0.02 * StartExcess);
		TestTrue(TEXT("Heat lost to ambient is counted"), World.GetEnergyLostToAmbient() > 0.0);
	}

	// The loss in watts must not depend on the cell size: the same warm 16 m cube loses the same
	// energy in its first second at 1.0 m and at 0.5 m cells (tolerance 0.5 %).
	double LostBySize[2] = { 0.0, 0.0 };
	int32 Slot = 0;
	for (const float CellSize : { 1.0f, 0.5f })
	{
		FAAHeatParams Params = TestParams(CellSize);
		Params.BuoyancyDiffusivity = 0.0f;
		FAAHeatWorld World;
		World.Init(Table, Params);
		const int32 Cells = FMath::RoundToInt32(16.0f / CellSize);
		World.SetTemperature(Box(0, 0, 0, Cells, Cells, Cells), Params.AmbientTemperature + 50.0f);
		for (int32 Step = 0; Step < 10; ++Step)
		{
			World.Step(0.001f);  // short steps, so the edge cells have hardly cooled yet
		}
		LostBySize[Slot++] = World.GetEnergyLostToAmbient();
	}
	AddInfo(FString::Printf(TEXT("energy lost by the same cube in 0.01 s: %.3f J at 1.0 m cells, %.3f J at 0.5 m cells"), LostBySize[0], LostBySize[1]));
	TestTrue(TEXT("Loss in watts is the same at both cell sizes (within 0.5 %)"), FMath::Abs(LostBySize[0] - LostBySize[1]) <= 0.005 * LostBySize[0]);
	return true;
}

/**
 * Trip hysteresis: a machine slows, trips, cools, restarts, and doesn't flicker.
 * A heater next to the machine pushes it over its trip temperature. The heater then runs at
 * reduced power, so the machine sits between TReset and TTrip for a long time: it must stay tripped
 * there. When the heater stops, the machine cools below TReset and restarts.
 * Tolerance: exactly one trip and one restart in the whole run (no flicker), and at least 200
 * steps spent tripped below the trip temperature.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatTripTest, "AASim.Heat.TripHysteresis", AASimTests::Flags)
bool FAAHeatTripTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	FAAHeatParams Params = TestParams(1.0f);

	FAAHeatWorld World;
	World.Init(Table, Params);
	World.EnsureChunks(Box(0, 0, 0, 16, 16, 16));
	const float TWarn = 340.0f;
	const float TTrip = 360.0f;
	const float TReset = 320.0f;
	const int32 Machine = World.AddMachine(Box(7, 7, 2, 9, 9, 4), 1000.0f, TWarn, TTrip, TReset, Body(Table));
	// The heater is a machine that never trips, wrapped around the first one on two sides.
	const int32 Heater = World.AddMachine(Box(5, 7, 2, 7, 9, 4), 30000.0f, 9000.0f, 10000.0f, 8000.0f, Body(Table));

	int32 Transitions = 0;
	int32 SlowedSteps = 0;
	int32 TrippedBelowTripSteps = 0;
	int32 TripStep = -1;
	int32 RestartStep = -1;
	float RestartTemperature = 0.0f;
	bool bSpeedFellSteadily = true;
	float LastSpeed = 1.0f;
	EAAMachineState LastState = EAAMachineState::Running;
	bool bHeaterReduced = false;
	bool bHeaterOff = false;
	int32 HeaterOffStep = -1;

	const int32 MaxSteps = 60000;
	for (int32 Step = 0; Step < MaxSteps; ++Step)
	{
		World.Step(0.1f);
		const FAAMachine& M = World.GetMachine(Machine);
		if (M.State != LastState)
		{
			++Transitions;
			if (M.State == EAAMachineState::Tripped && TripStep < 0)
			{
				TripStep = Step;
			}
			if (M.State == EAAMachineState::Running && RestartStep < 0)
			{
				RestartStep = Step;
				RestartTemperature = M.MeanTemperature;
			}
			LastState = M.State;
		}
		if (TripStep < 0)
		{
			if (M.Speed > 0.0f && M.Speed < 1.0f)
			{
				++SlowedSteps;
			}
			bSpeedFellSteadily &= M.Speed <= LastSpeed;
			LastSpeed = M.Speed;
		}
		if (M.State == EAAMachineState::Tripped)
		{
			TestEqual(TEXT("A tripped machine has speed 0"), M.Speed, 0.0f);
			if (M.MeanTemperature < TTrip && M.MeanTemperature > TReset)
			{
				++TrippedBelowTripSteps;
			}
		}
		// After the trip: hold the machine a little below its trip temperature for a while.
		if (TripStep >= 0 && !bHeaterReduced)
		{
			World.SetMachineWatts(Heater, 6000.0f);
			bHeaterReduced = true;
		}
		if (TripStep >= 0 && !bHeaterOff && Step >= TripStep + 3000)
		{
			World.SetMachineEnabled(Heater, false);
			bHeaterOff = true;
			HeaterOffStep = Step;
		}
		if (RestartStep >= 0 && Step >= RestartStep + 2000)
		{
			break;
		}
	}

	AddInfo(FString::Printf(TEXT("tripped at step %d after %d slowed steps; heater off at step %d; restarted at step %d at %.2f K; %d steps tripped between TReset and TTrip; %d state changes"),
		TripStep, SlowedSteps, HeaterOffStep, RestartStep, RestartTemperature, TrippedBelowTripSteps, Transitions));
	TestTrue(TEXT("The machine slowed down before it tripped"), SlowedSteps > 0);
	TestTrue(TEXT("Its speed only fell on the way to the trip"), bSpeedFellSteadily);
	TestTrue(TEXT("The machine tripped"), TripStep >= 0);
	TestTrue(TEXT("It stayed tripped while between TReset and TTrip (at least 200 steps)"), TrippedBelowTripSteps >= 200);
	TestTrue(TEXT("It restarted"), RestartStep > TripStep && TripStep >= 0);
	TestTrue(TEXT("It restarted only below TReset"), RestartStep >= 0 && RestartTemperature < TReset);
	TestEqual(TEXT("One trip and one restart: no flicker"), Transitions, 2);
	TestEqual(TEXT("Trip count"), World.GetMachine(Machine).TripCount, 1);
	TestTrue(TEXT("After restarting it runs at full speed"), World.GetMachine(Machine).Speed == 1.0f);
	return true;
}

/**
 * Sleeping on vs off: same result within tolerance.
 * Tolerance: no cell differs by more than 0.05 K after 4,000 steps (400 s), and the machines end
 * in the same state.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatSleepingTest, "AASim.Heat.SleepingMatchesAwake", AASimTests::Flags)
bool FAAHeatSleepingTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	const FAACellBox Region = Box(0, 0, 0, 80, 48, 16);  // 5 x 3 x 1 chunks
	auto Build = [&](FAAHeatWorld& World, bool bSleeping)
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.bEnableSleeping = bSleeping;
		World.Init(Table, Params);
		World.EnsureChunks(Region);
		World.SetMaterial(Box(0, 0, 0, 80, 48, 1), Table.Find(TEXT("concrete")));
		// Three machines near one end; one of them straddles a chunk border.
		World.AddMachine(Box(6, 20, 1, 8, 22, 3), 2500.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body(Table));
		World.AddMachine(Box(15, 26, 1, 17, 28, 3), 1500.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body(Table));
		World.AddMachine(Box(10, 10, 1, 12, 12, 3), 2000.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body(Table));
	};

	FAAHeatWorld Awake;
	FAAHeatWorld Sleepy;
	Build(Awake, false);
	Build(Sleepy, true);

	int32 MostAsleep = 0;
	int64 ChunkStepsSaved = 0;
	const int32 Steps = 4000;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		Awake.Step(0.1f);
		Sleepy.Step(0.1f);
		const int32 Asleep = Sleepy.GetStats().NumAsleep;
		MostAsleep = FMath::Max(MostAsleep, Asleep);
		ChunkStepsSaved += Asleep;
	}
	const float Worst = MaxDifference(Awake, Sleepy, Region);
	const FAAHeatStats Stats = Sleepy.GetStats();
	AddInfo(FString::Printf(TEXT("after %d steps: worst cell difference %.4f K (tolerance 0.05); at most %d of %d chunks asleep, %d asleep at the end, %.1f %% of chunk steps skipped"),
		Steps, Worst, MostAsleep, Stats.NumChunks, Stats.NumAsleep, 100.0 * ChunkStepsSaved / (static_cast<double>(Steps) * Stats.NumChunks)));
	TestEqual(TEXT("With sleeping off nothing sleeps"), Awake.GetStats().NumAsleep, 0);
	TestTrue(TEXT("With sleeping on, chunks did sleep"), MostAsleep > 0);
	TestTrue(TEXT("Sleeping changes no cell by more than 0.05 K"), Worst <= 0.05f);
	for (int32 Index = 0; Index < Awake.NumMachines(); ++Index)
	{
		TestTrue(TEXT("Machines end in the same state"), Awake.GetMachine(Index).State == Sleepy.GetMachine(Index).State);
		TestEqual(TEXT("Machine temperatures agree within 0.05 K"), Awake.GetMachine(Index).MeanTemperature, Sleepy.GetMachine(Index).MeanTemperature, 0.05f);
	}
	return true;
}

/** Sleeping chunks wake when a neighbour or a machine in them changes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatSleepWakeTest, "AASim.Heat.SleepAndWake", AASimTests::Flags)
bool FAAHeatSleepWakeTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	FAAHeatParams Params = TestParams(1.0f);
	Params.bEnableSleeping = true;
	Params.SleepAfterSteps = 8;

	FAAHeatWorld World;
	World.Init(Table, Params);
	World.EnsureChunks(Box(0, 0, 0, 80, 16, 16));  // five chunks in a row
	const int32 Machine = World.AddMachine(Box(70, 7, 7, 72, 9, 9), 2000.0f, 5000.0f, 6000.0f, 4000.0f, Body(Table));
	World.SetMachineEnabled(Machine, false);

	TestEqual(TEXT("New chunks start awake"), World.GetStats().NumAsleep, 0);
	for (int32 Step = 0; Step < 7; ++Step)
	{
		World.Step(0.1f);
	}
	TestEqual(TEXT("Nothing sleeps before SleepAfterSteps quiet steps"), World.GetStats().NumAsleep, 0);
	World.Step(0.1f);
	TestEqual(TEXT("A world at rest falls asleep after SleepAfterSteps steps"), World.GetStats().NumAsleep, 5);

	const uint64 HashAsleep = World.ComputeStateHash();
	const double EnergyAsleep = World.GetTotalEnergy();
	for (int32 Step = 0; Step < 50; ++Step)
	{
		World.Step(0.1f);
	}
	TestEqual(TEXT("A sleeping world stays asleep"), World.GetStats().NumAsleep, 5);
	TestEqual(TEXT("A sleeping world keeps its energy exactly"), World.GetTotalEnergy(), EnergyAsleep);
	TestTrue(TEXT("Only the step counter moved"), World.ComputeStateHash() != HashAsleep);

	// A change in one chunk wakes it and its neighbours, not the far end.
	World.SetTemperature(Box(8, 4, 4, 16, 12, 12), Params.AmbientTemperature + 200.0f);
	TestEqual(TEXT("Writing into chunk 0 wakes chunks 0 and 1"), World.GetStats().NumAsleep, 3);
	World.Step(0.1f);
	TestTrue(TEXT("The far chunk is still asleep one step later"), World.GetStats().NumAsleep >= 2);

	// The heat spreads, and the chunks it reaches wake up as their neighbours change.
	int32 FewestAsleep = 5;
	for (int32 Step = 0; Step < 3000; ++Step)
	{
		World.Step(0.1f);
		FewestAsleep = FMath::Min(FewestAsleep, World.GetStats().NumAsleep);
	}
	TestTrue(TEXT("Spreading heat woke chunks further along"), FewestAsleep <= 2);

	// A machine that changes wakes its chunk.
	FAAHeatWorld Second;
	Second.Init(Table, Params);
	Second.EnsureChunks(Box(0, 0, 0, 80, 16, 16));
	const int32 SecondMachine = Second.AddMachine(Box(70, 7, 7, 72, 9, 9), 2000.0f, 5000.0f, 6000.0f, 4000.0f, Body(Table));
	Second.SetMachineEnabled(SecondMachine, false);
	for (int32 Step = 0; Step < 20; ++Step)
	{
		Second.Step(0.1f);
	}
	TestEqual(TEXT("Second world is asleep"), Second.GetStats().NumAsleep, 5);
	Second.SetMachineEnabled(SecondMachine, true);
	TestEqual(TEXT("Switching a machine on wakes its chunk"), Second.GetStats().NumAsleep, 4);
	const float Before = Second.GetTemperature(FIntVector(70, 7, 7));
	Second.Step(0.1f);
	TestTrue(TEXT("The woken machine heats its cells"), Second.GetTemperature(FIntVector(70, 7, 7)) > Before);
	return true;
}

/**
 * Determinism: two runs are bitwise identical, serial vs parallel too.
 * Tolerance: none. The state hashes (every temperature, material and machine state) must be equal.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatDeterminismTest, "AASim.Heat.Deterministic", AASimTests::Flags)
bool FAAHeatDeterminismTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	for (const float CellSize : { 1.0f, 0.5f })
	{
		for (const bool bSleeping : { false, true })
		{
			auto Run = [&](bool bParallel, float& OutProbe)
			{
				FAAHeatParams Params;
				Params.CellSize = CellSize;
				Params.bParallel = bParallel;
				Params.bEnableSleeping = bSleeping;
				FAAHeatWorld World;
				FAAScenarioInfo Info;
				if (!AAScenarios::BuildHall(World, Table, Params, &Info))
				{
					AddError(TEXT("hall scenario did not build"));
					return static_cast<uint64>(0);
				}
				const int32 Steps = CellSize < 1.0f ? 60 : 250;
				for (int32 Step = 0; Step < Steps; ++Step)
				{
					World.Step(0.1f);
				}
				OutProbe = World.GetMachine(7).MeanTemperature;
				return World.ComputeStateHash();
			};
			float ProbeA = 0.0f;
			float ProbeB = 0.0f;
			float ProbeC = 0.0f;
			const uint64 ParallelA = Run(true, ProbeA);
			const uint64 ParallelB = Run(true, ProbeB);
			const uint64 Serial = Run(false, ProbeC);
			AddInfo(FString::Printf(TEXT("hall, cell %.1f m, sleeping %s: hash %016llx, machine 7 at %.4f K"),
				CellSize, bSleeping ? TEXT("on") : TEXT("off"), ParallelA, ProbeA));
			TestTrue(TEXT("The run did something"), ProbeA > 263.15f + 0.5f);
			TestEqual(TEXT("Two parallel runs are bitwise identical"), ParallelA, ParallelB);
			TestEqual(TEXT("Serial and parallel runs are bitwise identical"), Serial, ParallelA);
		}
	}
	return true;
}

/** A step larger than the stability limit is split into substeps, and gives the same bits as that many small steps. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatSubstepTest, "AASim.Heat.Substeps", AASimTests::Flags)
bool FAAHeatSubstepTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	for (const float CellSize : { 1.0f, 0.5f })
	{
		FAAHeatParams Params = TestParams(CellSize);
		Params.AmbientLossCoefficient = 0.0f;
		Params.BuoyancyDiffusivity = 0.0f;  // conduction only, so substeps and small steps do the same work

		auto Build = [&](FAAHeatWorld& World)
		{
			World.Init(Table, Params);
			World.EnsureChunks(Box(0, 0, 0, 32, 16, 16));
			World.SetMaterial(Box(4, 4, 4, 28, 8, 8), Table.Find(TEXT("copper")));
			World.SetMaterial(Box(0, 0, 0, 32, 16, 2), Table.Find(TEXT("concrete")));
			World.SetTemperature(Box(4, 4, 4, 8, 8, 8), 500.0f);
		};

		FAAHeatWorld Big;
		FAAHeatWorld Small;
		Build(Big);
		Build(Small);

		// 4 is a power of two, so Dt / 4 is exact and both worlds use the same coefficients.
		const float SmallDt = FloatAtMost(Big.GetMaxStableDt());
		const float BigDt = SmallDt * 4.0f;
		for (int32 Step = 0; Step < 50; ++Step)
		{
			Big.Step(BigDt);
			for (int32 Sub = 0; Sub < 4; ++Sub)
			{
				Small.Step(SmallDt);
			}
		}
		TestEqual(TEXT("Four times the limit takes four substeps"), Big.GetStats().Substeps, 4);
		TestEqual(TEXT("The limit itself takes one"), Small.GetStats().Substeps, 1);
		const float Worst = MaxDifference(Big, Small, Box(0, 0, 0, 32, 16, 16));
		AddInfo(FString::Printf(TEXT("cell %.1f m: dt limit %.5f s; substepped vs small steps differ by %.3e K"), CellSize, SmallDt, Worst));
		TestEqual(TEXT("Substeps give the same temperatures as small steps, bit for bit"), Worst, 0.0f);

		// At the 10 Hz game tick: one substep at 1.0 m, more at 0.5 m.
		FAAHeatWorld Tick;
		Build(Tick);
		Tick.Step(0.1f);
		AddInfo(FString::Printf(TEXT("cell %.1f m: a 0.1 s tick takes %d conduction substep(s)"), CellSize, Tick.GetStats().Substeps));
		TestTrue(TEXT("Substep length respects dt_sub <= dx^2 / (6 alpha_max)"), 0.1 / Tick.GetStats().Substeps <= Tick.GetMaxStableDt() * (1.0 + 1e-9));
	}
	return true;
}

/**
 * Sleeping must not freeze a slow drift. One machine warms a concrete slab for 1,000 s, is
 * switched off, and the slab cools for another 1,000 s; most of that time the temperatures change
 * by less than a float step per tick.
 * Tolerance: no cell differs by more than 0.05 K from the run without sleeping, at the half-way
 * point and at the end.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatSleepDriftTest, "AASim.Heat.SleepingKeepsSlowDrift", AASimTests::Flags)
bool FAAHeatSleepDriftTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	const FAACellBox Region = Box(0, 0, 0, 48, 48, 16);  // 3 x 3 x 1 chunks
	auto Build = [&](FAAHeatWorld& World, bool bSleeping)
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.bEnableSleeping = bSleeping;
		World.Init(Table, Params);
		World.EnsureChunks(Region);
		World.SetMaterial(Box(0, 0, 0, 48, 48, 1), Table.Find(TEXT("concrete")));
		World.AddMachine(Box(23, 23, 1, 25, 25, 3), 12000.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body(Table));
	};

	FAAHeatWorld Awake;
	FAAHeatWorld Sleepy;
	Build(Awake, false);
	Build(Sleepy, true);

	int64 ChunkStepsSaved = 0;
	float WorstHalfWay = 0.0f;
	const int32 Steps = 20000;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		if (Step == Steps / 2)
		{
			WorstHalfWay = MaxDifference(Awake, Sleepy, Region);
			Awake.SetMachineEnabled(0, false);
			Sleepy.SetMachineEnabled(0, false);
		}
		Awake.Step(0.1f);
		Sleepy.Step(0.1f);
		ChunkStepsSaved += Sleepy.GetStats().NumAsleep;
	}
	const float WorstEnd = MaxDifference(Awake, Sleepy, Region);
	AddInfo(FString::Printf(TEXT("worst cell difference %.4f K after 1,000 s of heating, %.4f K after 1,000 s more of cooling (tolerance 0.05); machine at %.2f K at the end; %.1f %% of chunk steps skipped"),
		WorstHalfWay, WorstEnd, Awake.GetMachine(0).MeanTemperature, 100.0 * ChunkStepsSaved / (static_cast<double>(Steps) * Sleepy.GetStats().NumChunks)));
	TestTrue(TEXT("Heating: sleeping changes no cell by more than 0.05 K"), WorstHalfWay <= 0.05f);
	TestTrue(TEXT("Cooling: sleeping changes no cell by more than 0.05 K"), WorstEnd <= 0.05f);
	TestTrue(TEXT("The energy books of the two runs agree (within 1e-6 of the stored energy)"),
		FMath::Abs(Awake.GetTotalEnergy() - Sleepy.GetTotalEnergy()) <= 1.0e-6 * Awake.GetTotalEnergy());
	return true;
}

/**
 * The fast kernels (rows of one material stepped four cells at a time) give the same bits as the
 * reference code that steps every cell on its own. Tolerance: none (state hashes equal).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatFastKernelTest, "AASim.Heat.FastKernelsMatchReference", AASimTests::Flags)
bool FAAHeatFastKernelTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Table;
	if (!LoadFastMaterials(*this, Table))
	{
		return false;
	}
	for (const float CellSize : { 1.0f, 0.5f })
	{
		// The hall: floor, walls, machines and a lot of open air, with sleeping and threads on.
		auto RunHall = [&](bool bFast)
		{
			FAAHeatParams Params;
			Params.CellSize = CellSize;
			Params.bUseFastKernels = bFast;
			FAAHeatWorld World;
			AAScenarios::BuildHall(World, Table, Params);
			const int32 Steps = CellSize < 1.0f ? 80 : 400;
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				World.Step(0.1f);
			}
			return World.ComputeStateHash();
		};
		// A cluttered box: five materials, hot and cold blobs, a machine, and solid blocks thick
		// enough to have rows that are solid all round.
		auto RunBox = [&](bool bFast)
		{
			FAAHeatParams Params = TestParams(CellSize);
			Params.bUseFastKernels = bFast;
			FAAHeatWorld World;
			World.Init(Table, Params);
			World.EnsureChunks(Box(0, 0, 0, 32, 32, 32));
			World.SetMaterial(Box(0, 0, 0, 32, 32, 5), Table.Find(TEXT("concrete")));
			World.SetMaterial(Box(8, 8, 5, 24, 14, 20), Table.Find(TEXT("steel")));
			World.SetMaterial(Box(14, 14, 8, 18, 18, 24), Table.Find(TEXT("copper")));
			World.SetMaterial(Box(4, 20, 5, 12, 28, 12), Table.Find(TEXT("insulation")));
			World.SetTemperature(Box(12, 12, 12, 20, 20, 20), 450.0f);
			World.SetTemperature(Box(2, 2, 6, 6, 6, 10), 200.0f);
			World.AddMachine(Box(24, 24, 5, 28, 28, 9), 30000.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body(Table));
			for (int32 Step = 0; Step < 300; ++Step)
			{
				World.Step(0.1f);
			}
			return World.ComputeStateHash();
		};
		const uint64 HallFast = RunHall(true);
		const uint64 HallReference = RunHall(false);
		const uint64 BoxFast = RunBox(true);
		const uint64 BoxReference = RunBox(false);
		AddInfo(FString::Printf(TEXT("cell %.1f m: hall %016llx, cluttered box %016llx"), CellSize, HallFast, BoxFast));
		TestEqual(TEXT("Hall: fast kernels give the reference bits"), HallFast, HallReference);
		TestEqual(TEXT("Cluttered box: fast kernels give the reference bits"), BoxFast, BoxReference);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
