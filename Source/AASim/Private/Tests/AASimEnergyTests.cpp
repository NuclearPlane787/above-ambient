#include "AASimHeat.h"
#include "AASimTestCommon.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 003a, stage B: the energy-based heat solver. Cells hold energy (joules above 0 K, double),
// heat crosses a face as one number of joules, and a substep is kept 0.9 under the stability limit.

namespace
{
	using namespace AASimTests;

	FAACellBox EBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	FAACellBox ECell(const FIntVector& Cell)
	{
		return FAACellBox(Cell, Cell + FIntVector(1, 1, 1));
	}

	/** A world that only conducts: no buoyancy, no loss to ambient, one thread, no sleeping. */
	FAAHeatParams ConductionOnly(float CellSize)
	{
		FAAHeatParams Params = TestParams(CellSize);
		Params.AmbientLossCoefficient = 0.0f;
		Params.BuoyancyDiffusivity = 0.0f;
		return Params;
	}

	/** One step of a double at this size: the rounding of adding to it is at most half of this. */
	double UlpOf(double Value)
	{
		return std::nextafter(Value, std::numeric_limits<double>::infinity()) - Value;
	}

	/** Lowest energy and temperature of any cell in a box. */
	void LowestIn(const FAAHeatWorld& Heat, const FAACellBox& Box, double& OutEnergy, float& OutKelvin)
	{
		OutEnergy = std::numeric_limits<double>::max();
		OutKelvin = std::numeric_limits<float>::max();
		for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
		{
			for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
			{
				for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
				{
					OutEnergy = FMath::Min(OutEnergy, Heat.GetEnergy(FIntVector(X, Y, Z)));
					OutKelvin = FMath::Min(OutKelvin, Heat.GetTemperature(FIntVector(X, Y, Z)));
				}
			}
		}
	}
}

/**
 * Energy is the state. Tolerances: a temperature that is set reads back exactly; energy is
 * capacity x temperature within 1e-15 relative; heat added arrives to within the rounding of a
 * double; a flow far too small for a float temperature adds up to within half a step of the
 * cell's double per drop, which here is within 1e-6 of the flow.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEnergyStateTest, "AASim.Heat.EnergyIsTheState", AASimTests::Flags)
bool FAAEnergyStateTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	const int32 Concrete = Materials.Find(TEXT("concrete"));
	const int32 Steel = Materials.Find(TEXT("steel"));
	if (Concrete < 0 || Steel < 0)
	{
		AddError(TEXT("Data/materials.json has no concrete or no steel"));
		return false;
	}
	AddInfo(FString::Printf(TEXT("The solver keeps %d bytes per cell (%d KB per chunk of 4,096 cells)"),
		FAAHeatWorld::GetBytesPerCell(), FAAHeatWorld::GetBytesPerCell() * FAAHeatWorld::CellsPerChunk / 1024));

	for (const float CellSize : { 1.0f, 0.5f })
	{
		FAAHeatWorld Heat;
		Heat.Init(Materials, ConductionOnly(CellSize));
		const FIntVector Cell(5, 6, 7);
		Heat.SetMaterial(ECell(Cell), Concrete);
		const double Capacity = Heat.GetCellHeatCapacity(Concrete);
		const double Volume = static_cast<double>(CellSize) * CellSize * CellSize;
		TestEqual(TEXT("Capacity of a cell is density x specific heat x volume"), Capacity,
			static_cast<double>(Materials[Concrete].Density) * Materials[Concrete].SpecificHeat * Volume, 1.0e-12 * Capacity);

		// Temperature in, energy out, and back.
		for (const float Kelvin : { 0.0f, 1.0e-3f, 263.15f, 293.15f, 1473.15f, 1.0e6f })
		{
			Heat.SetTemperature(ECell(Cell), Kelvin);
			TestEqual(FString::Printf(TEXT("%g K reads back exactly"), Kelvin), Heat.GetTemperature(Cell), Kelvin);
			TestEqual(FString::Printf(TEXT("%g K: the cell holds capacity x temperature joules"), Kelvin), Heat.GetEnergy(Cell),
				Capacity * static_cast<double>(Kelvin), 1.0e-15 * Capacity * static_cast<double>(Kelvin));
		}
		TestEqual(TEXT("A cell in no chunk holds nothing"), Heat.GetEnergy(FIntVector(1000, 1000, 1000)), 0.0);

		// Changing the material keeps the temperature, so the energy becomes the new material's.
		Heat.SetTemperature(ECell(Cell), 350.0f);
		Heat.SetMaterial(ECell(Cell), Steel);
		TestEqual(TEXT("A cell that becomes another material keeps its temperature"), Heat.GetTemperature(Cell), 350.0f);
		TestEqual(TEXT("...and holds what the new material holds at it"), Heat.GetEnergy(Cell), Heat.GetCellHeatCapacity(Steel) * 350.0, 1.0e-12 * Heat.GetEnergy(Cell));
		Heat.SetMaterial(ECell(Cell), Concrete);

		// The total is the sum of the cells.
		Heat.SetTemperature(EBox(0, 0, 0, 16, 16, 16), 280.0f);
		Heat.SetTemperature(ECell(Cell), 400.0f);
		double Sum = 0.0;
		for (int32 Z = 0; Z < 16; ++Z)
		{
			for (int32 Y = 0; Y < 16; ++Y)
			{
				for (int32 X = 0; X < 16; ++X)
				{
					Sum += Heat.GetEnergy(FIntVector(X, Y, Z));
				}
			}
		}
		TestEqual(TEXT("Total energy is the sum of every cell's energy"), Heat.GetTotalEnergy(), Sum, 1.0e-12 * Sum);

		// Heat added: the cell takes the joules, to the rounding of a double.
		const double Before = Heat.GetEnergy(Cell);
		const double Taken = Heat.AddHeat(ECell(Cell), 1234.5);
		TestEqual(TEXT("AddHeat says the cell took all of it"), Taken, 1234.5);
		TestEqual(TEXT("The cell's energy rose by the joules added"), Heat.GetEnergy(Cell) - Before, 1234.5, UlpOf(Before));
		TestEqual(TEXT("Its temperature rose by joules / capacity"), static_cast<double>(Heat.GetTemperature(Cell)), 400.0 + 1234.5 / Capacity, 1.0e-4);

		// A flow far too small for a float temperature. One millijoule into 1 m3 of concrete moves it
		// by 5e-8 K: a float near 400 K has steps of 3e-5 K, so a float cell would never move.
		Heat.SetTemperature(ECell(Cell), 400.0f);
		const double Start = Heat.GetEnergy(Cell);
		const int32 Drops = 100000;
		for (int32 Index = 0; Index < Drops; ++Index)
		{
			Heat.AddHeat(ECell(Cell), 1.0e-3);
		}
		const double Gained = Heat.GetEnergy(Cell) - Start;
		AddInfo(FString::Printf(TEXT("cell %.1f m: 100,000 x 1 mJ into one concrete cell of %.3e J: gained %.9f J (each drop is %.1e K)"),
			CellSize, Start, Gained, 1.0e-3 / Capacity));
		// Each drop is rounded to the steps of the double it is added to (2e-9 J here), so what arrives is
		// 100 J to within 100,000 half-steps: about 1e-7 of the flow. A float cell would have gained nothing.
		TestEqual(TEXT("100,000 drops of 1 mJ add up to 100 J, to the rounding of a double per drop"), Gained, 100.0, Drops * 0.5 * UlpOf(Heat.GetEnergy(Cell)));
		TestTrue(TEXT("...which is within a millionth of the flow"), FMath::Abs(Gained - 100.0) <= 1.0e-6 * 100.0);
	}
	return true;
}

/**
 * What crosses a face is taken from one cell and given to the other: the same number.
 *
 * Two cells of different materials in a chunk of a material that conducts nothing, so that their
 * one shared face is the only way for heat to go. Tolerances: after every step the two changes
 * cancel to within the rounding of adding to the two energies (one step of a double each); over
 * 3,000 steps the pair's energy stays within 1e-13 of where it started.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEnergyFaceTest, "AASim.Heat.FaceFluxIsTakenAndGiven", AASimTests::Flags)
bool FAAEnergyFaceTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Data;
	if (!LoadFastMaterials(*this, Data))
	{
		return false;
	}
	// Material 0 fills the chunk: a perfect insulator. Then every pair of the data file's materials.
	FAAMaterialTable Materials;
	FAAMaterial Insulator;
	Insulator.Name = TEXT("perfect_insulator");
	Insulator.Density = 100.0f;
	Insulator.SpecificHeat = 10.0f;
	Insulator.Conductivity = 0.0f;
	Insulator.bIsSolid = true;
	Materials.Add(Insulator);
	for (int32 Index = 0; Index < Data.Num(); ++Index)
	{
		Materials.Add(Data[Index]);
	}

	double WorstStep = 0.0;   // in units of the allowed rounding
	double WorstDrift = 0.0;  // relative
	int32 Pairs = 0;
	for (int32 A = 1; A < Materials.Num(); ++A)
	{
		for (int32 B = A; B < Materials.Num(); ++B)
		{
			for (const int32 Axis : { 0, 1, 2 })
			{
				FAAHeatWorld Heat;
				Heat.Init(Materials, ConductionOnly(1.0f));
				// Across a chunk border on the x axis, inside one chunk on the others.
				const FIntVector CellA = Axis == 0 ? FIntVector(15, 8, 8) : FIntVector(8, 8, 8);
				FIntVector CellB = CellA;
				CellB[Axis] += 1;
				Heat.EnsureChunks(EBox(0, 0, 0, 32, 16, 16));
				Heat.SetMaterial(ECell(CellA), A);
				Heat.SetMaterial(ECell(CellB), B);
				Heat.SetTemperature(ECell(CellA), 420.869751f);
				Heat.SetTemperature(ECell(CellB), 338.917694f);
				const double Start = Heat.GetEnergy(CellA) + Heat.GetEnergy(CellB);
				const float Dt = FloatAtMost(Heat.GetMaxStableDt());
				for (int32 Step = 0; Step < 3000; ++Step)
				{
					const double BeforeA = Heat.GetEnergy(CellA);
					const double BeforeB = Heat.GetEnergy(CellB);
					Heat.Step(FMath::Min(Dt, 0.1f));
					const double ChangeA = Heat.GetEnergy(CellA) - BeforeA;
					const double ChangeB = Heat.GetEnergy(CellB) - BeforeB;
					const double Allowed = UlpOf(BeforeA) + UlpOf(BeforeB);
					WorstStep = FMath::Max(WorstStep, FMath::Abs(ChangeA + ChangeB) / Allowed);
				}
				WorstDrift = FMath::Max(WorstDrift, FMath::Abs(Heat.GetEnergy(CellA) + Heat.GetEnergy(CellB) - Start) / Start);
				if (A != B)
				{
					TestTrue(TEXT("Heat did cross the face"), FMath::Abs(Heat.GetTemperature(CellA) - 420.869751f) > 0.0f || Materials[A].Conductivity == 0.0f || Materials[B].Conductivity == 0.0f);
				}
			}
			++Pairs;
		}
	}
	AddInfo(FString::Printf(TEXT("%d pairs of materials x 3 axes x 3,000 steps: the two changes cancel to %.2f of the allowed rounding at worst; the pair's energy drifted by at most %.2e of itself"),
		Pairs, WorstStep, WorstDrift));
	TestTrue(FString::Printf(TEXT("What one cell loses the other gains, to the rounding of a double (%.2f of the allowed rounding)"), WorstStep), WorstStep <= 1.0);
	TestTrue(FString::Printf(TEXT("Over 3,000 steps a pair keeps its energy to 1e-13 (%.2e)"), WorstDrift), WorstDrift <= 1.0e-13);
	return true;
}

/**
 * A substep is kept 0.9 under the stability limit, so conduction alone can never take a cell below
 * 0 K. Tested at the margin, in the worst case there is: one hot cell of the most diffusive
 * material with all six neighbours of the same material at 0 K.
 * Tolerances: the cell keeps a tenth of its energy within 1e-9 of it; nothing below 0 K, ever
 * (no tolerance); no temperature leaves the range the scene started in.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEnergyMarginTest, "AASim.Heat.ConductionAtTheMargin", AASimTests::Flags)
bool FAAEnergyMarginTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	TestEqual(TEXT("The margin is 0.9"), FAAHeatWorld::StabilityMargin, 0.9);

	for (const float CellSize : { 1.0f, 0.5f })
	{
		FAAHeatWorld Probe;
		Probe.Init(Materials, ConductionOnly(CellSize));
		const double Limit = Probe.GetStabilityLimit();
		const double Margin = Probe.GetMaxStableDt();
		TestEqual(TEXT("The longest single substep is 0.9 of the stability limit"), Margin, 0.9 * Limit, 1.0e-12 * Limit);
		TestEqual(TEXT("The limit is dx^2 / (6 alpha_max)"), Limit, static_cast<double>(CellSize) * CellSize / (6.0 * Probe.GetMaxDiffusivity()), 1.0e-12 * Limit);

		// Which material is the most diffusive against itself? (Copper, in the placeholder data.)
		int32 Fastest = 0;
		double FastestDiffusivity = 0.0;
		for (int32 Index = 0; Index < Materials.Num(); ++Index)
		{
			const double Diffusivity = Materials[Index].Conductivity / (static_cast<double>(Materials[Index].Density) * Materials[Index].SpecificHeat);
			if (Diffusivity > FastestDiffusivity)
			{
				FastestDiffusivity = Diffusivity;
				Fastest = Index;
			}
		}
		TestEqual(TEXT("The most diffusive material sets the limit"), FastestDiffusivity, Probe.GetMaxDiffusivity(), 1.0e-9 * FastestDiffusivity);

		const FAACellBox Block = EBox(0, 0, 0, 16, 16, 16);
		const FIntVector Hot(8, 8, 8);
		const auto Build = [&](FAAHeatWorld& Heat)
		{
			Heat.Init(Materials, ConductionOnly(CellSize));
			Heat.SetMaterial(Block, Fastest);
			Heat.SetTemperature(Block, 0.0f);
			Heat.SetTemperature(ECell(Hot), 1000.0f);
		};

		// One substep at exactly the margin: the cell gives away nine tenths and keeps one.
		{
			FAAHeatWorld Heat;
			Build(Heat);
			const float Dt = FloatAtMost(Margin);
			const double Before = Heat.GetEnergy(Hot);
			Heat.Step(Dt);
			TestEqual(TEXT("At the margin a step is one substep"), Heat.GetStats().Substeps, 1);
			const double Kept = Heat.GetEnergy(Hot) / Before;
			const double Expected = 1.0 - 0.9 * static_cast<double>(Dt) / Margin;
			AddInfo(FString::Printf(TEXT("cell %.1f m, %s: limit %.6f s, margin %.6f s; after one step at the margin the hot cell keeps %.9f of its energy"),
				CellSize, *Materials[Fastest].Name, Limit, Margin, Kept));
			TestEqual(TEXT("The worst-placed cell keeps a tenth of its energy"), Kept, Expected, 1.0e-9);
			TestEqual(TEXT("Each neighbour got a sixth of what left"), Heat.GetEnergy(Hot + FIntVector(1, 0, 0)), (Before - Heat.GetEnergy(Hot)) / 6.0, 1.0e-9 * Before);
			TestEqual(TEXT("Nothing was made or lost"), Heat.GetTotalEnergy(), Before, 1.0e-12 * Before);
		}

		// A hair over the margin: two substeps, each well inside it.
		{
			FAAHeatWorld Heat;
			Build(Heat);
			float Dt = FloatAtMost(Margin);
			while (static_cast<double>(Dt) <= Margin)
			{
				Dt = std::nextafter(Dt, 1.0f);
			}
			Heat.Step(Dt);
			TestEqual(TEXT("A hair over the margin a step is two substeps"), Heat.GetStats().Substeps, 2);
			double LowestEnergy = 0.0;
			float LowestKelvin = 0.0f;
			LowestIn(Heat, Block, LowestEnergy, LowestKelvin);
			TestTrue(TEXT("...and no cell is below 0 K"), LowestEnergy >= 0.0 && LowestKelvin >= 0.0f);
		}

		// Many steps at the margin on a checkerboard of 0 K and 1,000 K, the pattern that an unstable
		// step would blow up: nothing below 0 K, nothing above where it started, energy kept.
		{
			FAAHeatWorld Heat;
			Heat.Init(Materials, ConductionOnly(CellSize));
			Heat.SetMaterial(Block, Fastest);
			for (int32 Z = 0; Z < 16; ++Z)
			{
				for (int32 Y = 0; Y < 16; ++Y)
				{
					for (int32 X = 0; X < 16; ++X)
					{
						Heat.SetTemperature(ECell(FIntVector(X, Y, Z)), ((X + Y + Z) & 1) ? 1000.0f : 0.0f);
					}
				}
			}
			const double Start = Heat.GetTotalEnergy();
			const float Dt = FloatAtMost(Margin);
			double LowestEnergy = std::numeric_limits<double>::max();
			float LowestKelvin = std::numeric_limits<float>::max();
			float HighestKelvin = 0.0f;
			for (int32 Step = 0; Step < 2000; ++Step)
			{
				Heat.Step(Dt);
				double E = 0.0;
				float K = 0.0f;
				LowestIn(Heat, Block, E, K);
				LowestEnergy = FMath::Min(LowestEnergy, E);
				LowestKelvin = FMath::Min(LowestKelvin, K);
				for (int32 X = 0; X < 16; ++X)
				{
					HighestKelvin = FMath::Max(HighestKelvin, Heat.GetTemperature(FIntVector(X, 7, 7)));
				}
			}
			AddInfo(FString::Printf(TEXT("cell %.1f m: checkerboard of 0 K and 1,000 K, 2,000 steps at the margin: lowest %.6f K, highest %.6f K, energy changed by %.2e of itself"),
				CellSize, LowestKelvin, HighestKelvin, FMath::Abs(Heat.GetTotalEnergy() - Start) / Start));
			TestTrue(TEXT("Checkerboard at the margin: no cell below 0 K"), LowestEnergy >= 0.0 && LowestKelvin >= 0.0f);
			TestTrue(TEXT("Checkerboard at the margin: no cell above where it started"), HighestKelvin <= 1000.0f);
			TestEqual(TEXT("Checkerboard at the margin: it settles at the mean"), Heat.GetTemperature(FIntVector(3, 4, 5)), 500.0f, 0.01f);
			TestEqual(TEXT("Checkerboard at the margin: energy kept"), Heat.GetTotalEnergy(), Start, 1.0e-12 * Start);
		}
	}

	// Conduction, buoyancy and ambient loss together, with settings far beyond anything sensible:
	// the three share out at most 95 % of a cell's energy, so still nothing goes below 0 K.
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 1.0e12f;
		Params.BuoyancyDiffusivity = 1.0e9f;
		Params.AmbientTemperature = 1.0e-3f;
		FAAHeatWorld Heat;
		TestTrue(TEXT("Extreme settings are accepted"), Heat.Init(Materials, Params));
		const FAACellBox Room = EBox(0, 0, 0, 16, 16, 16);
		Heat.EnsureChunks(Room);
		const int32 Copper = Materials.Find(TEXT("copper"));
		Heat.SetMaterial(EBox(4, 4, 0, 12, 12, 2), Copper);
		Heat.SetTemperature(Room, 0.0f);
		Heat.SetTemperature(EBox(6, 6, 2, 10, 10, 6), 2000.0f);
		Heat.SetTemperature(EBox(4, 4, 0, 8, 8, 2), 900.0f);
		const float Dt = FloatAtMost(Heat.GetMaxStableDt());
		double LowestEnergy = std::numeric_limits<double>::max();
		float LowestKelvin = std::numeric_limits<float>::max();
		float Highest = 0.0f;
		for (int32 Step = 0; Step < 500; ++Step)
		{
			Heat.Step(Dt);
			double E = 0.0;
			float K = 0.0f;
			LowestIn(Heat, Room, E, K);
			LowestEnergy = FMath::Min(LowestEnergy, E);
			LowestKelvin = FMath::Min(LowestKelvin, K);
			Highest = FMath::Max(Highest, static_cast<float>(Heat.GetMeanTemperature(Room)));
		}
		AddInfo(FString::Printf(TEXT("extreme loss and buoyancy at the margin: lowest cell %.3e K, lowest energy %.3e J"), LowestKelvin, LowestEnergy));
		TestTrue(TEXT("Extreme settings at the margin: no cell below 0 K"), LowestEnergy >= 0.0 && LowestKelvin >= 0.0f);
		TestTrue(TEXT("Extreme settings at the margin: everything stays finite and in range"), FMath::IsFinite(Heat.GetTotalEnergy()) && Highest <= 2000.0f);
	}
	return true;
}

/**
 * A heat world saved on its own, with one machine as the last thing in the save, loads again.
 *
 * Found in stage C: stage B took the unused carry (8 bytes) out of a machine's record, which made
 * it 61 bytes, but the check that a save is long enough for the machines it claims still asked
 * for 64 bytes each. A world save has the fluid and belt systems after the heat world, so only a
 * heat world saved alone, ending in its machines, was refused. No tolerances.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatSaveAloneTest, "AASim.Heat.SaveAloneEndsWithMachines", AASimTests::Flags)
bool FAAHeatSaveAloneTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	for (const int32 Count : { 1, 2, 17 })
	{
		FAAHeatWorld Heat;
		Heat.Init(Materials, TestParams(1.0f));
		Heat.EnsureChunks(EBox(0, 0, 0, 16, 16, 16));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Heat.AddMachine(ECell(FIntVector(Index % 16, Index / 16, 3)), 1000.0f, 5000.0f, 6000.0f, 4000.0f, Body(Materials));
		}
		for (int32 Step = 0; Step < 10; ++Step)
		{
			Heat.Step(0.1f);
		}
		TArray<uint8> Bytes;
		{
			FMemoryWriter Writer(Bytes);
			TestTrue(TEXT("Saves"), Heat.Serialize(Writer));
		}
		FAAHeatWorld Loaded;
		{
			FMemoryReader Reader(Bytes);
			TestTrue(FString::Printf(TEXT("A heat world with %d machine(s) at the end of its save loads"), Count), Loaded.Serialize(Reader));
		}
		TestEqual(TEXT("The machines came back"), Loaded.NumMachines(), Count);
		TestEqual(TEXT("The loaded world hashes the same"), Loaded.ComputeStateHash(), Heat.ComputeStateHash());

		// One byte short is still refused.
		TArray<uint8> Short = Bytes;
		Short.SetNum(Bytes.Num() - 1);
		FMemoryReader Reader(Short);
		FAAHeatWorld Refusing;
		TestFalse(TEXT("The same save one byte short is refused"), Refusing.Serialize(Reader));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
