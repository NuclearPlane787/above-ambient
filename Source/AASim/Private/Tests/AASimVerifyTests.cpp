#include "AASimBelt.h"
#include "AASimFluid.h"
#include "AASimHeat.h"
#include "AASimProcess.h"
#include "AASimTestCommon.h"
#include "AASimWorld.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 003a, stage H: the two verification methods of spec 002b that were never run.
// Method 2, differential testing: the same world run two ways must agree.
// Method 4, extremes: 0 K, very hot, a single cell, a world of many chunks in every direction.

namespace
{
	using namespace AASimTests;

	FAACellBox VBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	FAACellBox Moved(const FAACellBox& Box, const FIntVector& By)
	{
		return FAACellBox(Box.Min + By, Box.Max + By);
	}

	/** The largest difference in kelvin between the same cells of two worlds; B's box is A's moved by Offset. */
	double LargestDifference(const FAAHeatWorld& A, const FAAHeatWorld& B, const FAACellBox& Box, const FIntVector& Offset, int64& OutDifferentCells)
	{
		double Largest = 0.0;
		OutDifferentCells = 0;
		for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
		{
			for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
			{
				for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
				{
					const FIntVector Cell(X, Y, Z);
					const float InA = A.GetTemperature(Cell);
					const float InB = B.GetTemperature(Cell + Offset);
					if (InA != InB)
					{
						++OutDifferentCells;
						Largest = FMath::Max(Largest, FMath::Abs(static_cast<double>(InA) - static_cast<double>(InB)));
					}
				}
			}
		}
		return Largest;
	}

	/** Lowest and highest temperature in a box, and whether every one is a finite number. */
	bool Range(const FAAHeatWorld& World, const FAACellBox& Box, double& OutLow, double& OutHigh)
	{
		bool bFinite = true;
		OutLow = 1.0e300;
		OutHigh = -1.0e300;
		for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
		{
			for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
			{
				for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
				{
					const double Kelvin = World.GetTemperature(FIntVector(X, Y, Z));
					bFinite &= FMath::IsFinite(Kelvin);
					OutLow = FMath::Min(OutLow, Kelvin);
					OutHigh = FMath::Max(OutHigh, Kelvin);
				}
			}
		}
		return bFinite;
	}

	/** The data file's materials behind a filler that conducts nothing (material 0). */
	bool LoadBehindInsulatorV(FAutomationTestBase& Test, FAAMaterialTable& Out)
	{
		FAAMaterialTable Data;
		if (!LoadFastMaterials(Test, Data))
		{
			return false;
		}
		FAAMaterial Insulator;
		Insulator.Name = TEXT("perfect_insulator");
		Insulator.Density = 100.0f;
		Insulator.SpecificHeat = 10.0f;
		Insulator.Conductivity = 0.0f;
		Insulator.bIsSolid = true;
		Out.Add(Insulator);
		for (int32 Index = 0; Index < Data.Num(); ++Index)
		{
			if (Out.Add(Data[Index]) < 0)
			{
				Test.AddError(TEXT("a data material was refused"));
				return false;
			}
		}
		return true;
	}

	struct FVerifyData
	{
		FAAMaterialTable Materials;
		FAAWallTable Walls;
		FAAFluidTable Fluids;
		FAAComponentTable Components;
		FAAItemTable Items;
		FAABuildingTable Buildings;
		FAARecipeTable Recipes;
		FAABeltTierTable Tiers;

		bool Load(FAutomationTestBase& Test)
		{
			FString Error;
			if (!LoadFastMaterials(Materials, Error) || !LoadFastWalls(Walls, Error) || !LoadFastFluids(Fluids, Error) || !Components.LoadDefault(Error) ||
				!LoadFastItems(Items, Components, Error) || !Buildings.LoadDefault(Error) || !LoadFastRecipes(Recipes, Components, Items, Buildings, Error) ||
				!Tiers.LoadDefault(Error))
			{
				Test.AddError(FString::Printf(TEXT("data did not load: %s"), *Error));
				return false;
			}
			return true;
		}
	};
}

/**
 * Method 2, part 1: serial against parallel, and the fast rows against one cell at a time, bit for bit.
 *
 * Every benchmark scenario that fits a test (hall and building, at 1 m and 0.5 m), each with a
 * block of ice and a block of hot steel put in so that melting, walls, machines, buoyancy, loss to
 * ambient and sleeping are all in play. Then a whole FAASimWorld: the building with a coolant loop,
 * a radiator, a pipe that freezes, and hot lots on a belt.
 * Tolerance: none. The state hashes must be equal at every checkpoint.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAVerifySerialParallelTest, "AASim.Verify.SerialParallelBitwise", AASimTests::Flags)
bool FAAVerifySerialParallelTest::RunTest(const FString& Parameters)
{
	FVerifyData D;
	if (!D.Load(*this))
	{
		return false;
	}
	const int32 Water = D.Materials.Find(TEXT("water"));
	const int32 Steel = D.Materials.Find(TEXT("steel"));

	struct FCase { const TCHAR* Name; float CellSize; int32 Steps; };
	const FCase Cases[] = { { TEXT("hall"), 1.0f, 400 }, { TEXT("hall"), 0.5f, 150 }, { TEXT("building"), 1.0f, 400 }, { TEXT("building"), 0.5f, 200 } };
	for (const FCase& Case : Cases)
	{
		// 0: one thread, fast rows. 1: many threads, fast rows. 2: one thread, one cell at a time. 3: many threads, one cell at a time.
		TArray<uint64> Hashes[4];
		int32 Asleep = 0;
		int64 Cells = 0;
		for (int32 Variant = 0; Variant < 4; ++Variant)
		{
			FAAHeatParams Params;  // as the benchmarks run: sleeping on
			Params.CellSize = Case.CellSize;
			Params.bParallel = (Variant & 1) != 0;
			Params.bUseFastKernels = Variant < 2;
			FAAHeatWorld World;
			FAAScenarioInfo Info;
			if (!TestTrue(FString::Printf(TEXT("%s builds"), Case.Name), AAScenarios::Build(Case.Name, World, D.Materials, D.Walls, Params, &Info)))
			{
				return false;
			}
			// Ice and hot steel in a corner of the floor, the same in every variant.
			const int32 Z = Info.SliceZ;
			World.SetMaterial(VBox(1, 1, Z, 3, 3, Z + 2), Water);
			World.SetTemperature(VBox(1, 1, Z, 3, 3, Z + 2), 268.15f);
			World.SetMaterial(VBox(3, 1, Z, 5, 3, Z + 2), Steel);
			World.SetTemperature(VBox(3, 1, Z, 5, 3, Z + 2), 900.0f);
			for (int32 Step = 1; Step <= Case.Steps; ++Step)
			{
				World.Step(0.1f);
				if (Step % 50 == 0)
				{
					Hashes[Variant].Add(World.ComputeStateHash());
				}
			}
			Asleep = World.GetStats().NumAsleep;
			Cells = World.GetStats().NumCells;
		}
		AddInfo(FString::Printf(TEXT("%s at %.1f m: %lld cells, %d steps, %d checkpoints, %d chunks asleep at the end; hash %016llx"),
			Case.Name, Case.CellSize, Cells, Case.Steps, Hashes[0].Num(), Asleep, Hashes[0].Last()));
		TestTrue(FString::Printf(TEXT("%s at %.1f m: serial and parallel agree bit for bit at every checkpoint"), Case.Name, Case.CellSize), Hashes[0] == Hashes[1]);
		TestTrue(FString::Printf(TEXT("%s at %.1f m: fast rows and one cell at a time agree bit for bit"), Case.Name, Case.CellSize), Hashes[0] == Hashes[2]);
		TestTrue(FString::Printf(TEXT("%s at %.1f m: so do the two together"), Case.Name, Case.CellSize), Hashes[0] == Hashes[3]);
	}

	// The whole world: heat, fluids, heat exchangers, belts with hot lots.
	const int32 Coolant = D.Fluids.Find(TEXT("coolant_oil"));
	const int32 FluidWater = D.Fluids.Find(TEXT("water"));
	const int32 Bloom = D.Items.Find(TEXT("iron_bloom"));
	const int32 HotTier = D.Tiers.Find(TEXT("hot_belt"));
	if (!TestTrue(TEXT("The data has what the whole-world case needs"), Coolant >= 0 && FluidWater >= 0 && Bloom >= 0 && HotTier >= 0))
	{
		return false;
	}
	TArray<uint64> WorldHashes[2];
	for (int32 Variant = 0; Variant < 2; ++Variant)
	{
		FAASimWorld World;
		FAAHeatParams Params;
		Params.bParallel = Variant == 1;
		FAAScenarioInfo Info;
		if (!AAScenarios::Build(TEXT("building"), World.Heat, D.Materials, D.Walls, Params, &Info))
		{
			AddError(TEXT("building did not build"));
			return false;
		}
		const int32 Z = Info.SliceZ;
		World.Fluids.Init(D.Fluids);
		// A coolant loop: tank -> pump -> exchanger on some cells -> radiator -> tank.
		const int32 Tank = World.Fluids.AddBuffer(Coolant, 0.0, 4.0, 2.0, 300.0, 1.0);
		const int32 J1 = World.Fluids.AddJunction(Coolant, 0.0);
		const int32 J2 = World.Fluids.AddJunction(Coolant, 0.0);
		World.Fluids.AddPump(Tank, J1, 1.0, 10.0);
		const int32 InRoom = World.Fluids.AddPipe(J1, J2, 1.0, 10.0, 0.05);
		const int32 Outside = World.Fluids.AddPipe(J2, Tank, 1.0, 10.0, 0.05);
		World.AddHeatExchanger(InRoom, VBox(3, 3, Z, 5, 5, Z + 1), 500.0, 2.0);
		World.AddRadiator(Outside, 50.0, 2.0);
		// A water pipe out in the cold that freezes.
		const int32 Source = World.Fluids.AddSource(FluidWater, 0.0, 1.0, 10.0, 278.15);
		const int32 Sink = World.Fluids.AddSink(FluidWater, 0.0, 0.2);
		const int32 Exposed = World.Fluids.AddPipe(Source, Sink, 1.0, 10.0, 0.01);
		World.AddRadiator(Exposed, 100.0, 5.0);
		// Hot blooms on a belt through the building.
		World.Belts.Init(1.0);
		World.Belts.SetComponentCount(D.Components.Num());
		World.Belts.SetItemTable(D.Items);
		const int32 In = World.Belts.AddInput(1);
		const int32 Out = World.Belts.AddOutput(8);
		const int32 Belt = World.Belts.AddBelt(In, Out, D.Tiers[HotTier], 8.0);
		const bool bPath = World.Belts.SetBeltPath(Belt, FIntVector(2, 2, Z), FIntVector(2 + FMath::Min(7, Info.SizeCells.X - 4), 2, Z));
		if (!TestTrue(TEXT("The whole world is built"), Tank >= 0 && InRoom >= 0 && Outside >= 0 && Exposed >= 0 && Belt >= 0 && bPath))
		{
			return false;
		}
		const FAALot Hot = D.Items.MakeLot(Bloom, 1.0, 900.0);
		for (int32 Step = 1; Step <= 400; ++Step)
		{
			if (Step % 10 == 0)
			{
				World.Belts.PushInput(In, Hot);
			}
			if (Step == 200)
			{
				World.Fluids.SetNodeEnabled(Sink, false);  // the water stands and starts to freeze
			}
			FAALot Arrived;
			while (World.Belts.PopOutput(Out, Arrived))
			{
			}
			if (!World.Step(0.5f))
			{
				AddError(TEXT("the whole world did not step"));
				return false;
			}
			if (Step % 50 == 0)
			{
				WorldHashes[Variant].Add(World.ComputeStateHash());
			}
		}
		if (Variant == 0)
		{
			AddInfo(FString::Printf(TEXT("whole world, 400 steps of 0.5 s: exposed water pipe %.2f K and %.0f %% frozen, coolant tank %.2f K, %lld lots delivered; hash %016llx"),
				World.Fluids.GetSegment(Exposed).Temperature, 100.0 * World.Fluids.GetSegment(Exposed).Frozen, World.Fluids.GetNode(Tank).Temperature,
				World.Belts.GetLotsPopped(), WorldHashes[0].Last()));
			TestTrue(TEXT("The case does what it is meant to: the standing water froze at least in part"), World.Fluids.GetSegment(Exposed).Frozen > 0.0);
		}
	}
	TestTrue(TEXT("Whole world: serial and parallel agree bit for bit at every checkpoint"), WorldHashes[0] == WorldHashes[1] && WorldHashes[0].Num() == 8);
	return true;
}

/**
 * Method 2, part 2: sleeping against not sleeping, within a tolerance.
 *
 * The building at 0.5 m and the hall at 1 m, each for 2,000 steps (200 s), with a warm steel block
 * that cools. And a quiet case made to sleep: the hall with its machines off and one warm block.
 * Tolerance: no cell differs by more than 0.05 K (the figure of Heat.SleepingMatchesAwake, 500
 * times the sleep threshold of 1e-4 K), the machines end in the same states, and the total energy
 * differs by less than 1e-6 of itself.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAVerifySleepTest, "AASim.Verify.SleepingMatchesAwake", AASimTests::Flags)
bool FAAVerifySleepTest::RunTest(const FString& Parameters)
{
	FVerifyData D;
	if (!D.Load(*this))
	{
		return false;
	}
	const int32 Steel = D.Materials.Find(TEXT("steel"));
	struct FCase { const TCHAR* Name; float CellSize; bool bMachinesOff; int32 Steps; };
	const FCase Cases[] = { { TEXT("building"), 0.5f, false, 2000 }, { TEXT("hall"), 1.0f, false, 2000 }, { TEXT("hall"), 1.0f, true, 6000 } };
	for (const FCase& Case : Cases)
	{
		FAAHeatWorld Worlds[2];
		FAAScenarioInfo Info;
		int32 MostAsleep = 0;
		for (int32 Variant = 0; Variant < 2; ++Variant)
		{
			FAAHeatParams Params;
			Params.CellSize = Case.CellSize;
			Params.bParallel = false;
			Params.bEnableSleeping = Variant == 1;
			if (!AAScenarios::Build(Case.Name, Worlds[Variant], D.Materials, D.Walls, Params, &Info))
			{
				AddError(TEXT("a scenario did not build"));
				return false;
			}
			FAAHeatWorld& World = Worlds[Variant];
			if (Case.bMachinesOff)
			{
				for (int32 Machine = 0; Machine < Info.NumMachines; ++Machine)
				{
					World.SetMachineWatts(Machine, 0.0f);
				}
			}
			const int32 Z = Info.SliceZ;
			World.SetMaterial(VBox(2, 2, Z, 4, 4, Z + 1), Steel);
			World.SetTemperature(VBox(2, 2, Z, 4, 4, Z + 1), 320.0f);
			for (int32 Step = 0; Step < Case.Steps; ++Step)
			{
				World.Step(0.1f);
				if (Variant == 1 && Step % 100 == 99)
				{
					MostAsleep = FMath::Max(MostAsleep, World.GetStats().NumAsleep);
				}
			}
		}
		int64 Different = 0;
		const FAACellBox All(FIntVector::ZeroValue, Info.SizeCells);
		const double Largest = LargestDifference(Worlds[0], Worlds[1], All, FIntVector::ZeroValue, Different);
		bool bSameStates = true;
		for (int32 Machine = 0; Machine < Info.NumMachines; ++Machine)
		{
			bSameStates &= Worlds[0].GetMachine(Machine).State == Worlds[1].GetMachine(Machine).State;
		}
		const double EnergyAwake = Worlds[0].GetTotalEnergy();
		const double EnergyOff = FMath::Abs(Worlds[1].GetTotalEnergy() - EnergyAwake) / EnergyAwake;
		const FString What = FString::Printf(TEXT("%s at %.1f m%s"), Case.Name, Case.CellSize, Case.bMachinesOff ? TEXT(", machines off") : TEXT(""));
		AddInfo(FString::Printf(TEXT("%s, %d steps: %d of %d chunks asleep at most; largest difference %.6f K in %lld differing cells of %lld; energy differs by %.2e of itself"),
			*What, Case.Steps, MostAsleep, Worlds[1].GetStats().NumChunks, Largest, Different, Worlds[0].GetStats().NumCells, EnergyOff));
		TestTrue(FString::Printf(TEXT("%s: no cell differs by more than 0.05 K (largest %.6f K)"), *What, Largest), Largest <= 0.05);
		TestTrue(FString::Printf(TEXT("%s: the machines end in the same states"), *What), bSameStates);
		TestTrue(FString::Printf(TEXT("%s: total energy agrees to 1e-6 (off by %.2e)"), *What, EnergyOff), EnergyOff <= 1.0e-6);
		if (Case.bMachinesOff)
		{
			TestTrue(FString::Printf(TEXT("%s: the case really slept (%d chunks at most)"), *What, MostAsleep), MostAsleep > 0);
		}
	}
	return true;
}

/**
 * Method 2, part 3: 1 m cells against 0.5 m cells on a smooth case.
 *
 * A steel slab 8 m long (4 m x 4 m across) in a world that conducts nothing else, starting with
 * half a cosine wave of temperature along it: T = 300 + 50 cos(pi x / 8). That shape keeps its form
 * and only fades, by exp(-alpha (pi/8)^2 t) (textbook heat conduction with insulated ends), so both
 * grids can be compared with each other and with the formula. Run for 40 s (game steel conducts
 * 100 times faster than real steel holds heat, see materials.json), which is about 0.8 of the
 * fading time.
 * By hand, the grid's own fading rate is alpha (2 - 2 cos(pi h / 8)) / h^2: 1.3 % slow at 1 m and
 * 0.32 % slow at 0.5 m, which after 40 s is 0.24 K and 0.06 K at the ends of the slab.
 * Stated tolerance: the two grids agree within 0.5 % of the starting amplitude (0.25 K); each is
 * within 0.6 % (1 m) and 0.15 % (0.5 m) of the formula; and halving the cell divides the error by
 * 4 (3 to 5 accepted), which is what a second-order method does.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAVerifyGridTest, "AASim.Verify.CoarseMatchesFineOnSmoothCase", AASimTests::Flags)
bool FAAVerifyGridTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadBehindInsulatorV(*this, Materials))
	{
		return false;
	}
	const int32 Steel = Materials.Find(TEXT("steel"));
	const FAAMaterial& S = Materials[Steel];
	const double Alpha = static_cast<double>(S.Conductivity) / (static_cast<double>(S.Density) * S.SpecificHeat);
	const double Length = 8.0;
	const double Amplitude = 50.0;
	const double Mean = 300.0;
	const double Seconds = 4000.0 * static_cast<double>(0.01f);  // 4,000 steps of 0.01 s
	const double Wave = UE_DOUBLE_PI / Length;
	const double Fade = FMath::Exp(-Alpha * Wave * Wave * Seconds);

	// The mean of the cosine over a cell [X0, X1], for the starting temperatures and for the formula.
	const auto CellMean = [&](double X0, double X1) { return (FMath::Sin(Wave * X1) - FMath::Sin(Wave * X0)) / (Wave * (X1 - X0)); };

	// Coarse[i]: the temperature of the metre of slab from i to i+1, on each grid (the mean of its cells).
	double Metres[2][8] = {};
	double EnergyOff[2] = {};
	for (int32 Grid = 0; Grid < 2; ++Grid)
	{
		const float CellSize = Grid == 0 ? 1.0f : 0.5f;
		const int32 PerMetre = Grid == 0 ? 1 : 2;
		FAAHeatParams Params = TestParams(CellSize);
		Params.AmbientLossCoefficient = 0.0f;
		Params.BuoyancyDiffusivity = 0.0f;
		FAAHeatWorld World;
		World.Init(Materials, Params);
		World.EnsureChunks(VBox(0, 0, 0, 16, 16, 16));
		const FAACellBox Slab = VBox(0, 0, 0, 8 * PerMetre, 4 * PerMetre, 4 * PerMetre);
		World.SetMaterial(Slab, Steel);
		for (int32 X = 0; X < 8 * PerMetre; ++X)
		{
			const double Start = Mean + Amplitude * CellMean(X * static_cast<double>(CellSize), (X + 1) * static_cast<double>(CellSize));
			World.SetTemperature(VBox(X, 0, 0, X + 1, 4 * PerMetre, 4 * PerMetre), static_cast<float>(Start));
		}
		const double StartEnergy = World.GetTotalEnergy();
		for (int32 Step = 0; Step < 4000; ++Step)  // 0.01 s each
		{
			World.Step(0.01f);
		}
		EnergyOff[Grid] = FMath::Abs(World.GetTotalEnergy() - StartEnergy) / StartEnergy;
		for (int32 Metre = 0; Metre < 8; ++Metre)
		{
			Metres[Grid][Metre] = World.GetMeanTemperature(VBox(Metre * PerMetre, 0, 0, (Metre + 1) * PerMetre, 4 * PerMetre, 4 * PerMetre));
		}
	}
	double Between = 0.0;
	double ErrorCoarse = 0.0;
	double ErrorFine = 0.0;
	for (int32 Metre = 0; Metre < 8; ++Metre)
	{
		const double Exact = Mean + Amplitude * Fade * CellMean(Metre, Metre + 1.0);
		Between = FMath::Max(Between, FMath::Abs(Metres[0][Metre] - Metres[1][Metre]));
		ErrorCoarse = FMath::Max(ErrorCoarse, FMath::Abs(Metres[0][Metre] - Exact));
		ErrorFine = FMath::Max(ErrorFine, FMath::Abs(Metres[1][Metre] - Exact));
	}
	const double Ratio = ErrorFine > 0.0 ? ErrorCoarse / ErrorFine : 0.0;
	AddInfo(FString::Printf(TEXT("steel slab, alpha %.3e m2/s, after 40 s the wave has faded to %.4f of its start. End metre: 1 m grid %.4f K, 0.5 m grid %.4f K, formula %.4f K. Largest difference between the grids %.4f K (%.3f %% of the starting 50 K); against the formula: 1 m %.4f K, 0.5 m %.4f K, ratio %.2f"),
		Alpha, Fade, Metres[0][0], Metres[1][0], Mean + Amplitude * Fade * CellMean(0.0, 1.0), Between, 100.0 * Between / Amplitude, ErrorCoarse, ErrorFine, Ratio));
	TestTrue(FString::Printf(TEXT("1 m and 0.5 m grids agree within 0.5 %% of the starting amplitude (%.4f K against 0.25 K)"), Between), Between <= 0.005 * Amplitude);
	TestTrue(FString::Printf(TEXT("The 1 m grid is within 0.6 %% of the formula (%.4f K)"), ErrorCoarse), ErrorCoarse <= 0.006 * Amplitude);
	TestTrue(FString::Printf(TEXT("The 0.5 m grid is within 0.15 %% of the formula (%.4f K)"), ErrorFine), ErrorFine <= 0.0015 * Amplitude);
	TestTrue(FString::Printf(TEXT("Halving the cell divides the error by about 4 (%.2f)"), Ratio), Ratio >= 3.0 && Ratio <= 5.0);
	TestTrue(TEXT("Both grids keep their energy to 1e-12"), EnergyOff[0] <= 1.0e-12 && EnergyOff[1] <= 1.0e-12);
	return true;
}

/**
 * Method 4: absolute zero.
 * Tolerances: energy books to 1e-12 of the energy in play; "exactly 0" means the bits of 0.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAVerifyZeroKelvinTest, "AASim.Verify.Extremes.ZeroKelvin", AASimTests::Flags)
bool FAAVerifyZeroKelvinTest::RunTest(const FString& Parameters)
{
	FVerifyData D;
	if (!D.Load(*this))
	{
		return false;
	}
	const int32 Steel = D.Materials.Find(TEXT("steel"));
	const int32 Water = D.Materials.Find(TEXT("water"));
	const FAACellBox All = VBox(0, 0, 0, 16, 16, 16);

	// A world at 0 K with nothing in it stays at exactly 0 K, with buoyancy on.
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		FAAHeatWorld World;
		World.Init(D.Materials, Params);
		World.EnsureChunks(All);
		World.SetMaterial(VBox(4, 4, 4, 8, 8, 8), Steel);
		World.SetMaterial(VBox(8, 4, 4, 10, 6, 6), Water);
		World.SetTemperature(All, 0.0f);
		TestEqual(TEXT("A world set to 0 K holds no energy"), World.GetTotalEnergy(), 0.0);
		for (int32 Step = 0; Step < 200; ++Step)
		{
			World.Step(0.1f);
		}
		double Low = 0.0, High = 0.0;
		const bool bFinite = Range(World, All, Low, High);
		TestTrue(TEXT("After 200 steps every cell is still exactly 0 K"), bFinite && Low == 0.0 && High == 0.0);
		TestEqual(TEXT("...and the world still holds no energy"), World.GetTotalEnergy(), 0.0);
		TestEqual(TEXT("Ice at 0 K is all solid"), World.GetMeltedFraction(FIntVector(8, 4, 4)), 0.0);

		// One hot cell in the 0 K world: heat spreads, nothing goes below 0 K, the books close.
		World.SetTemperature(VBox(5, 5, 5, 6, 6, 6), 2000.0f);
		const double Start = World.GetTotalEnergy();
		bool bAllFinite = true;
		double Lowest = 0.0;
		for (int32 Step = 0; Step < 2000; ++Step)
		{
			World.Step(0.1f);
			if (Step % 100 == 99)
			{
				bAllFinite &= Range(World, All, Low, High);
				Lowest = FMath::Min(Lowest, Low);
			}
		}
		AddInfo(FString::Printf(TEXT("one steel cell at 2,000 K in a world at 0 K, 200 s: coldest cell %.3g K, hottest %.3f K, energy off by %.2e of itself; the far corner is at %.3g K"),
			Low, High, FMath::Abs(World.GetTotalEnergy() - Start) / Start, World.GetTemperature(FIntVector(15, 15, 15))));
		TestTrue(TEXT("With one hot cell in it, everything stays finite"), bAllFinite);
		TestTrue(TEXT("...and nothing goes below 0 K"), Lowest >= 0.0);
		TestTrue(TEXT("...and the hot cell has cooled"), High < 2000.0);
		TestTrue(TEXT("...and energy is conserved to 1e-12"), FMath::Abs(World.GetTotalEnergy() - Start) <= 1.0e-12 * Start);

		// Loss to an ambient that is as cold as the solver allows.
		FAAHeatParams Cold = TestParams(1.0f);
		Cold.AmbientTemperature = 1.0e-3f;
		FAAHeatWorld Losing;
		Losing.Init(D.Materials, Cold);
		Losing.EnsureChunks(All);
		Losing.SetTemperature(All, 5.0f);
		const double LosingStart = Losing.GetTotalEnergy();
		for (int32 Step = 0; Step < 3000; ++Step)
		{
			Losing.Step(1.0f);
		}
		bAllFinite = Range(Losing, All, Low, High);
		AddInfo(FString::Printf(TEXT("air at 5 K losing heat to an ambient of 0.001 K for 3,000 s: coldest %.5f K, hottest %.5f K"), Low, High));
		TestTrue(TEXT("Air cooling toward an ambient of 0.001 K stays finite and at or above it"), bAllFinite && Low >= 1.0e-3 - 1.0e-6 && High <= 5.0);
		TestTrue(TEXT("...and its books close: start = held + lost"),
			FMath::Abs(LosingStart - Losing.GetTotalEnergy() - Losing.GetEnergyLostToAmbient()) <= 1.0e-12 * LosingStart);
	}

	// A machine at 0 K: frozen, not broken.
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		FAAHeatWorld World;
		World.Init(D.Materials, Params);
		World.EnsureChunks(All);
		World.SetTemperature(All, 0.0f);
		FAAMachineThresholds Thresholds;
		FString Error;
		TestTrue(TEXT("Machine defaults load"), Thresholds.LoadDefault(Error));
		const int32 Machine = World.AddMachine(VBox(6, 6, 6, 8, 8, 8), 5000.0f, Thresholds, Body(D.Materials));
		for (int32 Step = 0; Step < 100; ++Step)
		{
			World.Step(0.1f);
		}
		const FAAMachine& M = World.GetMachine(Machine);
		TestTrue(TEXT("A machine at 0 K is frozen and makes no heat"), M.State == EAAMachineState::Frozen && M.Speed == 0.0f && World.GetEnergyFromMachines() == 0.0);
		TestTrue(TEXT("...with a finite reading"), FMath::IsFinite(M.MeanTemperature) && M.MeanTemperature == 0.0f);
	}

	// Fluids at 0 K.
	{
		const int32 Oil = D.Fluids.Find(TEXT("coolant_oil"));
		const int32 FluidWater = D.Fluids.Find(TEXT("water"));
		FAAFluidSystem F;
		F.Init(D.Fluids);
		const int32 OilTank = F.AddBuffer(Oil, 5.0, 4.0, 2.0, 0.0, 2.0);
		const int32 OilSink = F.AddSink(Oil, 0.0, 0.5);
		const int32 OilPipe = F.AddPipe(OilTank, OilSink, 1.0, 10.0, 0.05);
		const int32 IceTank = F.AddBuffer(FluidWater, 5.0, 4.0, 2.0, 0.0, 2.0);
		const int32 WaterSink = F.AddSink(FluidWater, 0.0, 0.5);
		const int32 WaterPipe = F.AddPipe(IceTank, WaterSink, 1.0, 10.0, 0.05);
		if (!TestTrue(TEXT("Tanks at 0 K are accepted"), OilTank >= 0 && IceTank >= 0 && OilPipe >= 0 && WaterPipe >= 0))
		{
			return false;
		}
		const double Start = F.GetTotalEnergy();
		const FAAFluid& W = D.Fluids[FluidWater];
		TestEqual(TEXT("Oil at 0 K holds nothing; ice at 0 K holds less than nothing by its latent heat"), Start,
			-W.Density * (2.0 + 0.05) * W.LatentHeatFusion, 1.0e-9 * W.Density * 2.05 * W.LatentHeatFusion);
		bool bFinite = true;
		for (int32 Step = 0; Step < 120; ++Step)
		{
			F.Step(1.0f);
			bFinite &= FMath::IsFinite(F.GetTotalEnergy()) && FMath::IsFinite(F.GetSegment(OilPipe).Temperature);
		}
		TestTrue(TEXT("Everything stays finite"), bFinite);
		TestTrue(TEXT("Oil at 0 K flows (it has no melting point)"), F.GetNode(OilSink).Flow > 0.0);
		TestEqual(TEXT("...at 0 K"), F.GetSegment(OilPipe).Temperature, 0.0);
		TestEqual(TEXT("Ice at 0 K does not flow"), F.GetNode(WaterSink).Flow, 0.0);
		TestTrue(TEXT("...and is still all ice at 0 K"), F.GetNode(IceTank).Frozen == 1.0 && F.GetNode(IceTank).Temperature == 0.0 && F.GetNode(IceTank).Volume == 2.0);
		TestTrue(TEXT("The heat books close"), FMath::Abs(Start + F.GetEnergyProduced() - F.GetEnergyConsumed() - F.GetTotalEnergy()) <= 1.0e-9 * FMath::Abs(Start));
		// Taking heat from fluid at 0 K gives nothing.
		TestEqual(TEXT("Ice at 0 K has no heat to give"), F.AddNodeHeat(IceTank, -1.0e9), 0.0);
	}

	// A lot at 0 K.
	{
		const int32 Bloom = D.Items.Find(TEXT("iron_bloom"));
		const FAALot Cold = D.Items.MakeLot(Bloom, 1.0, 0.0);
		TestTrue(TEXT("A lot at 0 K is a valid lot with no energy"), AALots::IsValid(Cold, D.Components.Num()) && Cold.Energy == 0.0);
		TestEqual(TEXT("...and reads 0 K"), D.Items.TemperatureOf(Cold), 0.0);
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		FAAHeatWorld World;
		World.Init(D.Materials, Params);
		World.EnsureChunks(All);
		World.SetTemperature(All, 0.0f);
		double BodyEnergy = 0.0;
		TestEqual(TEXT("A body at 0 K and a cell at 0 K exchange nothing"), World.ExchangeWithCell(FIntVector(3, 3, 3), D.Items.HeatCapacityOf(Cold), BodyEnergy, 50.0, 1.0), 0.0);
		TestEqual(TEXT("...and the body still holds nothing"), BodyEnergy, 0.0);
	}
	return true;
}

/**
 * Method 4: very hot sources.
 * Tolerances: energy books to 1e-12 of the energy in play where nothing is cut off.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAVerifyVeryHotTest, "AASim.Verify.Extremes.VeryHot", AASimTests::Flags)
bool FAAVerifyVeryHotTest::RunTest(const FString& Parameters)
{
	FVerifyData D;
	if (!D.Load(*this))
	{
		return false;
	}
	const int32 Steel = D.Materials.Find(TEXT("steel"));
	const FAACellBox All = VBox(0, 0, 0, 32, 16, 16);
	const double Hottest = AALimits::MaxTemperature;

	// The largest machine the sim takes, in air, with buoyancy and loss to ambient on. It trips; the
	// world stays finite and inside 0 K .. the highest temperature; serial and parallel agree.
	uint64 Hashes[2] = {};
	for (int32 Variant = 0; Variant < 2; ++Variant)
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.bParallel = Variant == 1;
		FAAHeatWorld World;
		World.Init(D.Materials, Params);
		World.EnsureChunks(All);
		const int32 Machine = World.AddMachine(VBox(14, 7, 7, 16, 9, 9), AALimits::MaxMachineWatts, 9.0e5f, 9.5e5f, 8.0e5f, Steel);
		if (!TestTrue(TEXT("A machine of the largest allowed power is accepted"), Machine >= 0))
		{
			return false;
		}
		const double Start = World.GetTotalEnergy();
		bool bFinite = true;
		double Low = 0.0, High = 0.0, Peak = 0.0;
		int32 TrippedAt = -1;
		bool bEverSlowed = false;
		double HottestReading = 0.0;
		for (int32 Step = 1; Step <= 3000; ++Step)
		{
			World.Step(0.1f);
			bEverSlowed |= World.GetMachine(Machine).Speed < 1.0f;
			HottestReading = FMath::Max(HottestReading, static_cast<double>(World.GetMachine(Machine).MeanTemperature));
			if (TrippedAt < 0 && World.GetMachine(Machine).State == EAAMachineState::Tripped)
			{
				TrippedAt = Step;
			}
			if (Step % 50 == 0 || Step == TrippedAt)
			{
				bFinite &= Range(World, All, Low, High);
				Peak = FMath::Max(Peak, High);
				bFinite &= Low >= 0.0 && High <= Hottest;
			}
		}
		Hashes[Variant] = World.ComputeStateHash();
		if (Variant == 0)
		{
			const double BooksOff = FMath::Abs(Start + World.GetEnergyFromMachines() - World.GetEnergyLostToAmbient() - World.GetTotalEnergy()) / World.GetEnergyFromMachines();
			AddInfo(FString::Printf(TEXT("a 1 GW machine (8 steel cells, slows from 900,000 K, trips at 950,000 K) in air: %s; its hottest reading %.0f K, speed at the end %.3f; hottest cell seen %.0f K; after 300 s the hottest is %.0f K and the coldest %.2f K; %.3e J in from the machine, %.3e J lost to ambient; books off by %.2e"),
				TrippedAt > 0 ? *FString::Printf(TEXT("tripped after %.1f s"), TrippedAt * 0.1) : TEXT("never tripped, it slowed itself down instead"), HottestReading, World.GetMachine(Machine).Speed,
				Peak, High, Low, World.GetEnergyFromMachines(), World.GetEnergyLostToAmbient(), BooksOff));
			TestTrue(TEXT("Everything stays finite and between 0 K and the highest temperature"), bFinite);
			TestTrue(TEXT("The machine slows down or trips before its trip temperature is passed"), (bEverSlowed || TrippedAt > 0) && HottestReading <= 9.5e5 * 1.01);
			TestTrue(TEXT("The heat books close to 1e-12: start + machines = held + lost"), BooksOff <= 1.0e-12);
		}
	}
	TestEqual(TEXT("Serial and parallel agree bit for bit at these temperatures"), Hashes[0], Hashes[1]);

	// Heat poured in past the highest temperature: the cell stops there and says what it took.
	{
		FAAMaterialTable Materials;
		if (!LoadBehindInsulatorV(*this, Materials))
		{
			return false;
		}
		const int32 InsulatedSteel = Materials.Find(TEXT("steel"));
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		FAAHeatWorld World;
		World.Init(Materials, Params);
		World.EnsureChunks(VBox(0, 0, 0, 16, 16, 16));
		const FIntVector Cell(8, 8, 8);
		const FAACellBox One(Cell, Cell + FIntVector(1, 1, 1));
		World.SetMaterial(One, InsulatedSteel);
		World.SetTemperature(One, 300.0f);
		const double Capacity = World.GetCellHeatCapacity(InsulatedSteel);
		const double Start = World.GetEnergy(Cell);
		double Taken = 0.0;
		for (int32 Pour = 0; Pour < 10; ++Pour)  // 10 x 1e15 J: far more than brings one cell to a million kelvin
		{
			Taken += World.AddHeat(One, AALimits::MaxHeatPerCall);
		}
		TestEqual(TEXT("A cell given far too much heat stops at the highest temperature"), static_cast<double>(World.GetTemperature(Cell)), Hottest, 1.0);
		TestTrue(TEXT("...having taken exactly what brings it there"), FMath::Abs(Taken - Capacity * (Hottest - 300.0)) <= 1.0e-6 * Capacity * Hottest);
		TestTrue(TEXT("...which is what it now holds more than before"), FMath::Abs(World.GetEnergy(Cell) - Start - Taken) <= 1.0e-12 * World.GetEnergy(Cell));
		TestEqual(TEXT("...and takes no more"), World.AddHeat(One, 1.0e6), 0.0);
		for (int32 Step = 0; Step < 100; ++Step)
		{
			World.Step(0.1f);
		}
		TestEqual(TEXT("It stays there when the world steps"), static_cast<double>(World.GetTemperature(Cell)), Hottest, 1.0);

		// A cell at the highest temperature beside one at 0 K, both steel: they meet in the middle.
		const FIntVector Next(9, 8, 8);
		World.SetMaterial(FAACellBox(Next, Next + FIntVector(1, 1, 1)), InsulatedSteel);
		World.SetTemperature(FAACellBox(Next, Next + FIntVector(1, 1, 1)), 0.0f);
		const double PairStart = World.GetTotalEnergy();
		bool bOrdered = true;
		for (int32 Step = 0; Step < 20000; ++Step)
		{
			World.Step(1.0f);
			const float A = World.GetTemperature(Cell);
			const float B = World.GetTemperature(Next);
			bOrdered &= A >= B && A <= static_cast<float>(Hottest) && B >= 0.0f;
		}
		AddInfo(FString::Printf(TEXT("a steel cell at 1e6 K beside one at 0 K, alone, after 20,000 s: %.1f K and %.1f K"), World.GetTemperature(Cell), World.GetTemperature(Next)));
		TestTrue(TEXT("The hot one is never colder than the cold one, and neither leaves 0 K .. 1e6 K"), bOrdered);
		TestTrue(TEXT("They end within 1 K of each other, at half the highest temperature"),
			FMath::Abs(World.GetTemperature(Cell) - World.GetTemperature(Next)) < 1.0f && FMath::Abs(World.GetTemperature(Cell) - 0.5f * static_cast<float>(Hottest)) < 1.0f);
		TestTrue(TEXT("Energy is conserved to 1e-12"), FMath::Abs(World.GetTotalEnergy() - PairStart) <= 1.0e-12 * PairStart);
	}

	// Fluids: a tank filled at the highest temperature boils dry in one step, with the books closed.
	{
		const int32 FluidWater = D.Fluids.Find(TEXT("water"));
		const int32 Oil = D.Fluids.Find(TEXT("coolant_oil"));
		FAAFluidSystem F;
		F.Init(D.Fluids);
		const int32 Tank = F.AddBuffer(FluidWater, 0.0, 4.0, 2.0, Hottest);
		const int32 OilTank = F.AddBuffer(Oil, 5.0, 4.0, 2.0, Hottest, 2.0);
		const int32 OilSink = F.AddSink(Oil, 0.0, 0.5);
		const int32 OilPipe = F.AddPipe(OilTank, OilSink, 1.0, 10.0, 0.05);
		if (!TestTrue(TEXT("Tanks at the highest temperature are accepted"), Tank >= 0 && OilTank >= 0 && OilPipe >= 0))
		{
			return false;
		}
		const double Start = F.GetTotalEnergy();
		for (int32 Step = 0; Step < 60; ++Step)
		{
			F.Step(1.0f);
		}
		TestEqual(TEXT("Water at a million kelvin in a tank is gone as steam"), F.GetNode(Tank).Volume, 0.0);
		TestEqual(TEXT("...all of it vented"), F.GetVolumeVented(), 2.0, 1.0e-12);
		TestTrue(TEXT("Oil at a million kelvin flows (it has no boiling point)"), F.GetNode(OilSink).Flow > 0.0);
		TestEqual(TEXT("...at that temperature"), F.GetSegment(OilPipe).Temperature, Hottest, 1.0e-6);
		TestTrue(TEXT("The heat books close: start = held + consumed + vented"),
			FMath::Abs(Start - F.GetTotalEnergy() - F.GetEnergyConsumed() - F.GetEnergyVented()) <= 1.0e-12 * Start);
		TestEqual(TEXT("Heat into a tank at the highest temperature is not taken"), F.AddNodeHeat(OilTank, 1.0e9), 0.0);
	}

	// A lot at the highest temperature.
	{
		const int32 Bloom = D.Items.Find(TEXT("iron_bloom"));
		const FAALot Hot = D.Items.MakeLot(Bloom, 1.0, Hottest);
		TestTrue(TEXT("A lot at a million kelvin is a valid lot"), AALots::IsValid(Hot, D.Components.Num()) && FMath::IsFinite(Hot.Energy));
		TestEqual(TEXT("...that reads a million kelvin"), D.Items.TemperatureOf(Hot), Hottest, 1.0e-6);
		FAABeltSystem Belts;
		Belts.Init(1.0);
		Belts.SetComponentCount(D.Components.Num());
		Belts.SetItemTable(D.Items);
		const int32 In = Belts.AddInput(1);
		const int32 Out = Belts.AddOutput(8);
		const int32 Belt = Belts.AddBelt(In, Out, D.Tiers[D.Tiers.Find(TEXT("hot_belt"))], 8.0);
		TestTrue(TEXT("No belt takes it"), Belt >= 0 && !Belts.PushInput(In, Hot));
	}
	return true;
}

/**
 * Method 4: a single cell.
 * Tolerances: 1e-12 of the energy for books; float temperatures to 1e-3 K.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAVerifySingleCellTest, "AASim.Verify.Extremes.SingleCell", AASimTests::Flags)
bool FAAVerifySingleCellTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadBehindInsulatorV(*this, Materials))
	{
		return false;
	}
	const int32 Steel = Materials.Find(TEXT("steel"));
	const int32 Air = Materials.Find(TEXT("air"));
	const FIntVector Cell(8, 8, 8);
	const FAACellBox One(Cell, Cell + FIntVector(1, 1, 1));
	const FAACellBox All = VBox(0, 0, 0, 16, 16, 16);

	for (int32 Grid = 0; Grid < 2; ++Grid)
	{
		const float CellSize = Grid == 0 ? 1.0f : 0.5f;
		for (int32 Material : { Steel, Air })
		{
			// One cell of something, alone in a world that conducts nothing, with a 100 W heater on it,
			// for every way of running the solver.
			uint64 Hashes[4] = {};
			for (int32 Variant = 0; Variant < 4; ++Variant)
			{
				FAAHeatParams Params;
				Params.CellSize = CellSize;
				Params.AmbientLossCoefficient = 0.0f;
				Params.bParallel = (Variant & 1) != 0;
				Params.bUseFastKernels = Variant < 2;
				Params.bEnableSleeping = false;
				FAAHeatWorld World;
				World.Init(Materials, Params);
				World.EnsureChunks(All);
				World.SetMaterial(One, Material);
				World.SetTemperature(All, 290.0f);
				const int32 Machine = World.AddMachine(One, 100.0f, 5000.0f, 6000.0f, 4000.0f);
				const double Capacity = World.GetCellHeatCapacity(Material);
				const double Start = World.GetEnergy(Cell);
				const double WorldStart = World.GetTotalEnergy();
				for (int32 Step = 0; Step < 300; ++Step)
				{
					World.Step(0.1f);
				}
				Hashes[Variant] = World.ComputeStateHash();
				if (Variant == 0)
				{
					const double Given = World.GetEnergyFromMachines();
					const double ByHand = 290.0 + 100.0 * 30.0 / Capacity;
					const FString What = FString::Printf(TEXT("one %s cell of %.1f m"), Material == Steel ? TEXT("steel") : TEXT("air"), CellSize);
					AddInfo(FString::Printf(TEXT("%s (%.4g J/K) heated at 100 W for 30 s: %.4f K, by hand %.4f K"), *What, Capacity, World.GetTemperature(Cell), ByHand));
					TestTrue(FString::Printf(TEXT("%s: the machine gave 100 W x 30 s"), *What), FMath::Abs(Given - 3000.0) <= 1.0e-6 * 3000.0 && Machine >= 0);
					TestTrue(FString::Printf(TEXT("%s: the cell took all of it"), *What), FMath::Abs(World.GetEnergy(Cell) - Start - Given) <= 1.0e-12 * World.GetEnergy(Cell));
					TestTrue(FString::Printf(TEXT("%s: and is at the temperature worked out by hand"), *What), FMath::Abs(World.GetTemperature(Cell) - ByHand) <= 1.0e-4 * ByHand);
					TestTrue(FString::Printf(TEXT("%s: nothing else in the world got any"), *What), FMath::Abs(World.GetTotalEnergy() - WorldStart - Given) <= 1.0e-12 * World.GetTotalEnergy());
					bool bNeighboursUntouched = true;
					for (const FIntVector& Step : { FIntVector(1, 0, 0), FIntVector(-1, 0, 0), FIntVector(0, 1, 0), FIntVector(0, -1, 0), FIntVector(0, 0, 1), FIntVector(0, 0, -1) })
					{
						bNeighboursUntouched &= World.GetTemperature(Cell + Step) == 290.0f;
					}
					TestTrue(FString::Printf(TEXT("%s: its six neighbours are at 290 K to the bit"), *What), bNeighboursUntouched);
					TestEqual(FString::Printf(TEXT("%s: the mean of a box of one cell is that cell"), *What), World.GetMeanTemperature(One), static_cast<double>(World.GetTemperature(Cell)));
					TestEqual(FString::Printf(TEXT("%s: the heat capacity of a box of one cell is that cell's"), *What), World.GetHeatCapacity(One), Capacity);
				}
			}
			TestTrue(FString::Printf(TEXT("A single cell at %.1f m gives the same bits serial, parallel, fast and one at a time"), CellSize),
				Hashes[0] == Hashes[1] && Hashes[0] == Hashes[2] && Hashes[0] == Hashes[3]);
		}
	}

	// One hot cell in the corner of a chunk, in a world of one chunk of steel: the corner cell has
	// three neighbours inside and three outside the world.
	{
		FAAMaterialTable Data;
		if (!LoadFastMaterials(*this, Data))
		{
			return false;
		}
		const int32 DataSteel = Data.Find(TEXT("steel"));
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		FAAHeatWorld World;
		World.Init(Data, Params);
		World.EnsureChunks(All);
		World.SetMaterial(All, DataSteel);
		World.SetTemperature(All, 300.0f);
		World.SetTemperature(VBox(0, 0, 0, 1, 1, 1), 1300.0f);
		const double Start = World.GetTotalEnergy();
		bool bFalling = true;
		float Last = 1300.0f;
		for (int32 Step = 0; Step < 5000; ++Step)
		{
			World.Step(1.0f);
			const float Now = World.GetTemperature(FIntVector(0, 0, 0));
			bFalling &= Now <= Last && Now >= 300.0f;
			Last = Now;
		}
		const float AlongX = World.GetTemperature(FIntVector(1, 0, 0));
		const float AlongY = World.GetTemperature(FIntVector(0, 1, 0));
		const float AlongZ = World.GetTemperature(FIntVector(0, 0, 1));
		AddInfo(FString::Printf(TEXT("a corner cell at 1,300 K in a chunk of steel at 300 K, after 5,000 s: corner %.4f K, its three neighbours %.4f, %.4f and %.4f K"), Last, AlongX, AlongY, AlongZ));
		TestTrue(TEXT("The corner cell only ever cools, and never below the rest"), bFalling);
		TestTrue(TEXT("Its three neighbours are equal to 1e-3 K"), FMath::Abs(AlongX - AlongY) <= 1.0e-3f && FMath::Abs(AlongX - AlongZ) <= 1.0e-3f);
		TestTrue(TEXT("Energy is conserved to 1e-12 (nothing leaves through the world's edge)"), FMath::Abs(World.GetTotalEnergy() - Start) <= 1.0e-12 * Start);
	}
	return true;
}

/**
 * Method 4: a world spanning many chunks in every direction.
 *
 * (1) The same small scene (air, a steel block across a chunk corner, a machine, a hot spot, ice)
 * built around five different places, from the origin to the last chunks the sim allows in every
 * direction: every cell must come out the same to the bit, wherever the scene stands.
 * (2) A steel cross with arms 6 chunks long in all six directions from the origin, heated in the
 * middle: the six arms must warm alike.
 * (3) 27 islands a million cells apart: each must run the same as the first.
 * Tolerances: none for (1) and (3) (bits); 1e-3 K between the arms in (2); energy to 1e-12.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAVerifyManyChunksTest, "AASim.Verify.Extremes.ManyChunks", AASimTests::Flags)
bool FAAVerifyManyChunksTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	const int32 Steel = Materials.Find(TEXT("steel"));
	const int32 Water = Materials.Find(TEXT("water"));

	// (1) The scene: 4 x 4 x 4 chunks of air around Origin (a chunk corner).
	const FAACellBox Scene = VBox(-32, -32, -32, 32, 32, 32);
	const auto BuildScene = [&](FAAHeatWorld& World, const FIntVector& Origin, bool bParallel)
	{
		FAAHeatParams Params;  // sleeping, buoyancy and loss to ambient all on
		Params.bParallel = bParallel;
		World.Init(Materials, Params);
		World.EnsureChunks(Moved(Scene, Origin));
		World.SetMaterial(Moved(VBox(-3, -3, -3, 3, 3, 3), Origin), Steel);          // across the corner of eight chunks
		World.SetTemperature(Moved(VBox(-1, -1, -1, 1, 1, 1), Origin), 800.0f);
		World.SetMaterial(Moved(VBox(-18, -2, -2, -15, 2, 2), Origin), Water);       // across a chunk face
		World.SetTemperature(Moved(VBox(-18, -2, -2, -15, 2, 2), Origin), 265.0f);
		return World.AddMachine(Moved(VBox(14, 14, -2, 18, 18, 2), Origin), 20000.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body(Materials));
	};
	const int32 Far = ((1 << 27) - 8) * 16;  // a chunk corner 8 chunks short of the last chunk: the scene reaches to 6 short of it
	const FIntVector Origins[] = { FIntVector(0, 0, 0), FIntVector(-80, 112, -48), FIntVector(Far, Far, Far), FIntVector(-Far, -Far, -Far), FIntVector(Far, -Far, 16) };
	FAAHeatWorld Reference;
	BuildScene(Reference, Origins[0], false);
	for (int32 Step = 0; Step < 300; ++Step)
	{
		Reference.Step(0.1f);
	}
	double Low = 0.0, High = 0.0;
	TestTrue(TEXT("The scene at the origin stays finite"), Range(Reference, Scene, Low, High));
	TestEqual(TEXT("...in 64 chunks"), Reference.GetStats().NumChunks, 64);
	for (int32 Index = 1; Index < UE_ARRAY_COUNT(Origins); ++Index)
	{
		FAAHeatWorld World;
		const int32 Machine = BuildScene(World, Origins[Index], Index % 2 == 0);  // some of them on many threads
		for (int32 Step = 0; Step < 300; ++Step)
		{
			World.Step(0.1f);
		}
		int64 Different = 0;
		const double Largest = LargestDifference(Reference, World, Scene, Origins[Index], Different);
		const FString Where = FString::Printf(TEXT("(%d, %d, %d)"), Origins[Index].X, Origins[Index].Y, Origins[Index].Z);
		TestTrue(FString::Printf(TEXT("The scene around %s has 64 chunks"), *Where), World.GetStats().NumChunks == 64 && Machine == 0);
		TestTrue(FString::Printf(TEXT("The scene around %s comes out the same to the bit (%lld cells differ, by up to %.3g K)"), *Where, Different, Largest), Different == 0);
		TestTrue(FString::Printf(TEXT("...with the same energy and the same machine reading")),
			World.GetTotalEnergy() == Reference.GetTotalEnergy() && World.GetMachine(0).MeanTemperature == Reference.GetMachine(0).MeanTemperature);
		// Save and load so far from the origin.
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		FAAHeatWorld Loaded;
		const bool bSaved = World.Serialize(Writer);
		FMemoryReader Reader(Bytes);
		TestTrue(FString::Printf(TEXT("The scene around %s saves and loads to the same hash"), *Where), bSaved && Loaded.Serialize(Reader) && Loaded.ComputeStateHash() == World.ComputeStateHash());
	}
	AddInfo(FString::Printf(TEXT("scene of 64 chunks run around 5 origins out to chunk %d in every direction: coldest %.2f K, hottest %.2f K at the origin, the same bits everywhere"), (1 << 27) - 8, Low, High));

	// (2) The cross.
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		Params.BuoyancyDiffusivity = 0.0f;  // or up would not be like the other five directions
		Params.bParallel = true;
		FAAHeatWorld World;
		World.Init(Materials, Params);
		const int32 Reach = 6 * 16;
		const FAACellBox Arms[3] = { VBox(-Reach, -8, -8, Reach, 8, 8), VBox(-8, -Reach, -8, 8, Reach, 8), VBox(-8, -8, -Reach, 8, 8, Reach) };
		for (const FAACellBox& Arm : Arms)
		{
			World.EnsureChunks(Arm);
		}
		const FAACellBox Rods[3] = { VBox(-Reach, -1, -1, Reach, 1, 1), VBox(-1, -Reach, -1, 1, Reach, 1), VBox(-1, -1, -Reach, 1, 1, Reach) };
		for (const FAACellBox& Rod : Rods)
		{
			World.SetMaterial(Rod, Steel);
		}
		World.SetTemperature(VBox(-2, -2, -2, 2, 2, 2), 1500.0f);
		const double Start = World.GetTotalEnergy();
		for (int32 Step = 0; Step < 1500; ++Step)
		{
			World.Step(1.0f);
		}
		// Along each of the six arms, 5 and 20 cells out (the second is in the next chunk).
		float Near[6], Out[6];
		const FIntVector Directions[6] = { FIntVector(1, 0, 0), FIntVector(-1, 0, 0), FIntVector(0, 1, 0), FIntVector(0, -1, 0), FIntVector(0, 0, 1), FIntVector(0, 0, -1) };
		float NearLow = 1.0e9f, NearHigh = 0.0f, OutLow = 1.0e9f, OutHigh = 0.0f;
		for (int32 Index = 0; Index < 6; ++Index)
		{
			// The cell on the positive side of the axis is at +k, its mirror image at -k-1.
			const FIntVector D = Directions[Index];
			const bool bPositive = D.X + D.Y + D.Z > 0;
			Near[Index] = World.GetTemperature(bPositive ? D * 5 : D * 6);
			Out[Index] = World.GetTemperature(bPositive ? D * 20 : D * 21);
			NearLow = FMath::Min(NearLow, Near[Index]);
			NearHigh = FMath::Max(NearHigh, Near[Index]);
			OutLow = FMath::Min(OutLow, Out[Index]);
			OutHigh = FMath::Max(OutHigh, Out[Index]);
		}
		AddInfo(FString::Printf(TEXT("steel cross of %d chunks, arms 96 m in six directions, hot in the middle, after 1,500 s: 5 cells out the six arms read %.4f to %.4f K, 20 cells out %.4f to %.4f K; energy off by %.2e"),
			World.GetStats().NumChunks, NearLow, NearHigh, OutLow, OutHigh, FMath::Abs(World.GetTotalEnergy() - Start) / Start));
		TestEqual(TEXT("The cross has 3 arms of 12 x 2 x 2 chunks that share the 8 in the middle"), World.GetStats().NumChunks, 128);
		TestTrue(TEXT("Heat has reached 5 cells out along every arm"), NearLow > 300.0f);
		TestTrue(TEXT("The six arms read the same 5 cells out, to 1e-3 K"), NearHigh - NearLow <= 1.0e-3f);
		TestTrue(TEXT("...and 20 cells out, in the next chunk"), OutHigh - OutLow <= 1.0e-3f);
		TestTrue(TEXT("Energy is conserved to 1e-12 across all the chunk faces"), FMath::Abs(World.GetTotalEnergy() - Start) <= 1.0e-12 * Start);
	}

	// (3) Islands.
	{
		uint64 Hashes[2] = {};
		for (int32 Variant = 0; Variant < 2; ++Variant)
		{
			FAAHeatParams Params;
			Params.bParallel = Variant == 1;
			FAAHeatWorld World;
			World.Init(Materials, Params);
			const int32 Apart = 1000000 - (1000000 % 16);  // a whole number of chunks
			const FAACellBox Island = VBox(0, 0, 0, 16, 16, 16);
			TArray<FIntVector> Places;
			for (int32 Z = -1; Z <= 1; ++Z)
			{
				for (int32 Y = -1; Y <= 1; ++Y)
				{
					for (int32 X = -1; X <= 1; ++X)
					{
						const FIntVector Place(X * Apart, Y * Apart, Z * Apart);
						Places.Add(Place);
						World.EnsureChunks(Moved(Island, Place));
						World.AddMachine(Moved(VBox(6, 6, 6, 9, 9, 9), Place), 3000.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body(Materials));
					}
				}
			}
			for (int32 Step = 0; Step < 600; ++Step)
			{
				World.Step(0.1f);
			}
			Hashes[Variant] = World.ComputeStateHash();
			if (Variant == 0)
			{
				int64 MostDifferent = 0;
				for (const FIntVector& Place : Places)
				{
					int64 Different = 0;
					LargestDifference(World, World, Island, Place, Different);
					MostDifferent = FMath::Max(MostDifferent, Different);
				}
				TestEqual(TEXT("27 islands a million cells apart: 27 chunks"), World.GetStats().NumChunks, 27);
				TestEqual(TEXT("Every island runs the same as the one at the origin, to the bit"), MostDifferent, static_cast<int64>(0));
				TestTrue(TEXT("...and the machines warmed"), World.GetMachine(0).MeanTemperature > Params.AmbientTemperature + 1.0f);
			}
		}
		TestEqual(TEXT("Islands: serial and parallel agree bit for bit"), Hashes[0], Hashes[1]);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
