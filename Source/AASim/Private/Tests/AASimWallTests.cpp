#include "AASimHeat.h"
#include "AASimScenarios.h"
#include "AASimTestCommon.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 003a, stage C: walls on cell faces. A wall conducts across its face in series with the two
// half-cells and blocks buoyancy through that face.

namespace
{
	using namespace AASimTests;

	FAACellBox WBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	FAACellBox WCell(const FIntVector& Cell)
	{
		return FAACellBox(Cell, Cell + FIntVector(1, 1, 1));
	}

	bool LoadWalls(FAutomationTestBase& Test, FAAWallTable& Table)
	{
		FString Error;
		if (!Table.LoadDefault(Error))
		{
			Test.AddError(FString::Printf(TEXT("Data/walls.json did not load: %s"), *Error));
			return false;
		}
		return true;
	}

	/**
	 * The data file's materials behind a filler that conducts nothing (material 0, which fills new
	 * chunks), so that heat can only go where the test builds a path. Material i of the data file is
	 * i + 1 here.
	 */
	FAAMaterialTable BehindInsulator(const FAAMaterialTable& Data)
	{
		FAAMaterialTable Table;
		FAAMaterial Insulator;
		Insulator.Name = TEXT("perfect_insulator");
		Insulator.Density = 100.0f;
		Insulator.SpecificHeat = 10.0f;
		Insulator.Conductivity = 0.0f;
		Insulator.bIsSolid = true;
		Table.Add(Insulator);
		for (int32 Index = 0; Index < Data.Num(); ++Index)
		{
			Table.Add(Data[Index]);
		}
		return Table;
	}

	/**
	 * By hand, from the definitions: what a face of area dx^2 passes per kelvin, W/K. Half a cell of
	 * each material (length dx / 2) and the wall (its thickness), in series.
	 */
	double HandFaceConductance(double Ka, double Kb, double Dx, double WallThickness, double WallK)
	{
		const double Area = Dx * Dx;
		double Resistance = (0.5 * Dx) / (Ka * Area) + (0.5 * Dx) / (Kb * Area);
		if (WallThickness > 0.0)
		{
			Resistance += WallThickness / (WallK * Area);
		}
		return 1.0 / Resistance;
	}
}

/**
 * Setting, clearing, counting, hashing and saving walls. No tolerances except on the face
 * conductance, which is held to 1e-12 of a hand calculation.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWallBasicsTest, "AASim.Walls.SetClearSaveHash", AASimTests::Flags)
bool FAAWallBasicsTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAWallTable Walls;
	if (!LoadMaterials(*this, Materials) || !LoadWalls(*this, Walls))
	{
		return false;
	}
	const int32 Brick = Walls.Find(TEXT("brick"));
	const int32 Timber = Walls.Find(TEXT("timber_plank"));
	const int32 Sheet = Walls.Find(TEXT("sheet_steel"));
	const int32 Panel = Walls.Find(TEXT("insulated_panel"));
	TestTrue(TEXT("The four placeholder wall types exist"), Brick >= 0 && Timber >= 0 && Sheet >= 0 && Panel >= 0);
	if (Brick < 0 || Timber < 0 || Sheet < 0 || Panel < 0)
	{
		return false;
	}
	TestEqual(TEXT("Brick is 240 mm"), Walls[Brick].Thickness, 0.240, 1.0e-12);
	TestEqual(TEXT("A timber plank is 50 mm"), Walls[Timber].Thickness, 0.050, 1.0e-12);
	TestEqual(TEXT("Sheet steel is 2 mm"), Walls[Sheet].Thickness, 0.002, 1.0e-12);
	TestEqual(TEXT("An insulated panel is 100 mm"), Walls[Panel].Thickness, 0.100, 1.0e-12);
	TestEqual(TEXT("Walls are loaded with the same time scale as materials"), Walls.TimeScale, Materials.TimeScale, 1.0e-12);
	TestEqual(TEXT("A wall's conductivity is real"), Walls[Sheet].Conductivity, 50.0, 1.0e-9);

	// The table refuses what it should.
	{
		FAAWallTable Table;
		FAAWallType Type;
		Type.Name = TEXT("x");
		Type.Thickness = 0.0;
		TestEqual(TEXT("A wall of no thickness is refused"), Table.Add(Type), -1);
		Type.Thickness = 0.1;
		Type.Conductivity = -1.0;
		TestEqual(TEXT("A negative conductivity is refused"), Table.Add(Type), -1);
		Type.Conductivity = std::numeric_limits<double>::quiet_NaN();
		TestEqual(TEXT("A NaN conductivity is refused"), Table.Add(Type), -1);
		Type.Conductivity = 0.0;
		TestEqual(TEXT("A wall that conducts nothing is allowed"), Table.Add(Type), 0);
		for (int32 Index = 1; Index < AALimits::MaxWallTypes; ++Index)
		{
			Table.Add(Type);
		}
		TestEqual(TEXT("The table holds 64 types"), Table.Num(), AALimits::MaxWallTypes);
		TestEqual(TEXT("...and no more"), Table.Add(Type), -1);
		FString Error;
		FAAWallTable Bad;
		TestFalse(TEXT("A wall entry without a thickness is refused"), Bad.LoadFromJsonString(TEXT("{ \"walls\": [ { \"name\": \"x\", \"conductivity\": 1 } ] }"), Error));
	}

	FAAHeatWorld Heat;
	Heat.Init(Materials, TestParams(1.0f));
	Heat.EnsureChunks(WBox(0, 0, 0, 32, 16, 16));
	Heat.SetTemperature(WBox(4, 4, 4, 9, 9, 9), 330.0f);
	const uint64 Bare = Heat.ComputeStateHash();

	// No wall types yet: nothing can be set.
	TestEqual(TEXT("Without wall types no wall can be set"), Heat.SetWalls(WBox(10, 0, 0, 11, 4, 4), EAAAxis::X, 0), 0);
	TestTrue(TEXT("The world takes the wall types"), Heat.SetWallTypes(Walls));
	TestEqual(TEXT("No wall stands yet"), Heat.NumWallFaces(), static_cast<int64>(0));

	// A 4 x 4 m wall is 16 faces.
	TestEqual(TEXT("An unknown wall type is refused"), Heat.SetWalls(WBox(10, 0, 0, 11, 4, 4), EAAAxis::X, Walls.Num()), 0);
	TestEqual(TEXT("A negative wall type is refused"), Heat.SetWalls(WBox(10, 0, 0, 11, 4, 4), EAAAxis::X, -1), 0);
	TestEqual(TEXT("An empty box sets nothing"), Heat.SetWalls(WBox(10, 0, 0, 10, 4, 4), EAAAxis::X, Brick), 0);
	const uint64 WithTypes = Heat.ComputeStateHash();
	TestEqual(TEXT("A 4 x 4 m wall is 16 faces"), Heat.SetWalls(WBox(10, 0, 0, 11, 4, 4), EAAAxis::X, Brick), 16);
	TestEqual(TEXT("16 faces stand"), Heat.NumWallFaces(), static_cast<int64>(16));
	TestEqual(TEXT("The face reads back its type"), Heat.GetWall(FIntVector(10, 3, 3), EAAAxis::X), Brick);
	TestEqual(TEXT("The next face along the axis is open"), Heat.GetWall(FIntVector(11, 3, 3), EAAAxis::X), -1);
	TestEqual(TEXT("The same cell's other faces are open"), Heat.GetWall(FIntVector(10, 3, 3), EAAAxis::Y), -1);
	TestEqual(TEXT("A cell in no chunk has no walls"), Heat.GetWall(FIntVector(500, 3, 3), EAAAxis::X), -1);
	TestTrue(TEXT("A wall changes the hash"), Heat.ComputeStateHash() != WithTypes);

	// Replacing does not count twice; one face can be set and cleared.
	TestEqual(TEXT("Setting the same faces again sets 16"), Heat.SetWalls(WBox(10, 0, 0, 11, 4, 4), EAAAxis::X, Timber), 16);
	TestEqual(TEXT("...and 16 stand, of the new type"), Heat.NumWallFaces(), static_cast<int64>(16));
	TestEqual(TEXT("The type was replaced"), Heat.GetWall(FIntVector(10, 0, 0), EAAAxis::X), Timber);
	TestTrue(TEXT("One face can be set"), Heat.SetWall(FIntVector(3, 3, 8), EAAAxis::Z, Panel));
	TestEqual(TEXT("17 stand"), Heat.NumWallFaces(), static_cast<int64>(17));
	TestTrue(TEXT("One face can be cleared"), Heat.ClearWall(FIntVector(3, 3, 8), EAAAxis::Z));
	TestFalse(TEXT("Clearing an open face clears nothing"), Heat.ClearWall(FIntVector(3, 3, 8), EAAAxis::Z));
	TestEqual(TEXT("Clearing the rectangle gives back its 16"), Heat.ClearWalls(WBox(10, 0, 0, 11, 4, 4), EAAAxis::X), 16);
	TestEqual(TEXT("None stand"), Heat.NumWallFaces(), static_cast<int64>(0));
	TestEqual(TEXT("With every wall cleared the hash is as before the first wall"), Heat.ComputeStateHash(), WithTypes);
	(void)Bare;

	// Walls all round a 4 x 4 x 3 m room: 2 x 16 + 4 x 12 faces, across a chunk border.
	const FAACellBox Room = WBox(14, 6, 6, 18, 10, 9);
	TestEqual(TEXT("A 4 x 4 x 3 m room has 80 wall faces"), Heat.SetWallsAround(Room, Brick), 80);
	TestEqual(TEXT("80 stand"), Heat.NumWallFaces(), static_cast<int64>(80));
	TestEqual(TEXT("Its floor is a wall on a z face"), Heat.GetWall(FIntVector(15, 7, 6), EAAAxis::Z), Brick);
	TestEqual(TEXT("Its roof is the low z face of the cells above"), Heat.GetWall(FIntVector(15, 7, 9), EAAAxis::Z), Brick);
	TestEqual(TEXT("Its far x wall is the low x face of the cells beyond"), Heat.GetWall(FIntVector(18, 7, 7), EAAAxis::X), Brick);
	TestEqual(TEXT("Inside, faces are open"), Heat.GetWall(FIntVector(16, 8, 7), EAAAxis::X), -1);

	// The face conductance is the series of half-cell, wall, half-cell. By hand, for air against air.
	const double Kair = Materials[0].Conductivity;
	TestEqual(TEXT("An open air face passes k x dx"), Heat.GetFaceConductance(FIntVector(16, 8, 7), EAAAxis::X), HandFaceConductance(Kair, Kair, 1.0, 0.0, 1.0), 1.0e-12 * Kair);
	const double Hand = HandFaceConductance(Kair, Kair, 1.0, Walls[Brick].Thickness, Walls[Brick].Conductivity);
	TestEqual(TEXT("A brick face passes 1 / (R_half + R_wall + R_half)"), Heat.GetFaceConductance(FIntVector(18, 7, 7), EAAAxis::X), Hand, 1.0e-12 * Hand);
	TestTrue(TEXT("A wall never passes more than the open face"), Hand < Kair);
	TestEqual(TEXT("A face at the edge of the region passes nothing"), Heat.GetFaceConductance(FIntVector(0, 7, 7), EAAAxis::X), 0.0);
	const int32 Concrete = Materials.Find(TEXT("concrete"));
	Heat.SetMaterial(WCell(FIntVector(13, 7, 7)), Concrete);
	const double Mixed = HandFaceConductance(Materials[Concrete].Conductivity, Kair, 1.0, Walls[Brick].Thickness, Walls[Brick].Conductivity);
	TestEqual(TEXT("Between two materials it is the same series, from either side"), Heat.GetFaceConductance(FIntVector(14, 7, 7), EAAAxis::X), Mixed, 1.0e-12 * Mixed);

	// A table that no longer has a standing wall's type is refused.
	{
		FAAWallTable None;
		TestFalse(TEXT("A wall table without the standing walls' types is refused"), Heat.SetWallTypes(None));
		TestEqual(TEXT("...and the walls still read their type"), Heat.GetWall(FIntVector(18, 7, 7), EAAAxis::X), Brick);
	}

	// Save and load: the walls come back, and the loaded world continues bit for bit.
	Heat.AddMachine(WBox(15, 7, 7, 17, 9, 8), 10000.0f, 5000.0f, 6000.0f, 4000.0f, Body(Materials));
	TestEqual(TEXT("Eight faces of sheet steel in a row"), Heat.SetWalls(WBox(2, 2, 2, 10, 3, 3), EAAAxis::Y, Sheet), 8);
	for (int32 Step = 0; Step < 50; ++Step)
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
		TestTrue(TEXT("Loads"), Loaded.Serialize(Reader));
	}
	TestEqual(TEXT("The loaded world has the 88 walls"), Loaded.NumWallFaces(), static_cast<int64>(88));
	TestEqual(TEXT("...of the same type"), Loaded.GetWall(FIntVector(18, 7, 7), EAAAxis::X), Brick);
	TestEqual(TEXT("...and the wall types"), Loaded.GetWallTypes().Num(), Walls.Num());
	TestEqual(TEXT("The loaded world hashes the same"), Loaded.ComputeStateHash(), Heat.ComputeStateHash());
	for (int32 Step = 0; Step < 200; ++Step)
	{
		Heat.Step(0.1f);
		Loaded.Step(0.1f);
	}
	TestEqual(TEXT("After 200 more steps both are bit for bit the same"), Loaded.ComputeStateHash(), Heat.ComputeStateHash());

	// A save in which a wall is of a type the table does not have is refused. The eight faces of sheet
	// steel in a row are found by their stored value (type + 1) and one of them is damaged.
	{
		const uint8 Stored = static_cast<uint8>(Sheet + 1);
		int32 Offset = -1;
		for (int32 Index = 1; Index + 8 <= Bytes.Num() && Offset < 0; ++Index)
		{
			// Eight equal bytes with an open face before them.
			bool bRun = Bytes[Index - 1] == 0;
			for (int32 Step = 0; Step < 8 && bRun; ++Step)
			{
				bRun = Bytes[Index + Step] == Stored;
			}
			if (bRun)
			{
				Offset = Index;
			}
		}
		if (TestTrue(TEXT("A run of wall faces is found in the save"), Offset >= 0))
		{
			TArray<uint8> Damaged = Bytes;
			Damaged[Offset] = static_cast<uint8>(Walls.Num() + 1);  // one past the last type
			FMemoryReader Reader(Damaged);
			FAAHeatWorld Refusing;
			TestFalse(TEXT("A wall of an unknown type in a save is refused"), Refusing.Serialize(Reader));
			TestTrue(TEXT("...and the world is left empty"), !Refusing.IsInitialized() && Refusing.NumWallFaces() == 0);
		}
	}

	// The benchmark scene: serial against parallel, fast rows against one cell at a time, at both sizes.
	for (const float CellSize : { 1.0f, 0.5f })
	{
		uint64 Hashes[3] = {};
		for (int32 Variant = 0; Variant < 3; ++Variant)
		{
			FAAHeatParams Params;
			Params.CellSize = CellSize;
			Params.bParallel = Variant == 1;
			Params.bUseFastKernels = Variant != 2;
			FAAHeatWorld World;
			FAAScenarioInfo Info;
			if (!TestTrue(TEXT("The building scenario builds"), AAScenarios::BuildBuilding(World, Materials, Walls, Params, &Info)))
			{
				return false;
			}
			for (int32 Step = 0; Step < 60; ++Step)
			{
				World.Step(0.1f);
			}
			Hashes[Variant] = World.ComputeStateHash();
			if (Variant == 0)
			{
				AddInfo(FString::Printf(TEXT("building at %.1f m: %lld wall faces, %d machines"), CellSize, Info.NumWallFaces, Info.NumMachines));
			}
		}
		TestEqual(FString::Printf(TEXT("building at %.1f m: serial and parallel give the same bits"), CellSize), Hashes[1], Hashes[0]);
		TestEqual(FString::Printf(TEXT("building at %.1f m: fast rows and one cell at a time give the same bits"), CellSize), Hashes[2], Hashes[0]);
	}
	return true;
}

/**
 * Steady heat through each wall type matches U x A x dT.
 *
 * A bar of four cells in a chunk that conducts nothing else: [held hot][a] | wall | [b][held cold].
 * The two end cells are put back to 320 K and 260 K after every step; what the cold end took in
 * during a step is the heat that flowed. Run until that stops changing.
 *
 * U is worked out here by hand from the wall's thickness and conductivity, the two materials'
 * conductivities and the cell size: half a cell, the wall, half a cell, in series. A is the face,
 * dT the difference between the two cells either side of the wall.
 * Tolerance: 5 % (the spec's); measured values are logged and are far inside it. Also: the flow
 * equals the whole bar's hand-calculated series, and the same face without a wall passes more.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWallSteadyTest, "AASim.Walls.SteadyHeatMatchesUAdT", AASimTests::Flags)
bool FAAWallSteadyTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Data;
	FAAWallTable Walls;
	FString LoadError;
	if (!LoadFastMaterials(*this, Data) || !LoadFastWalls(Walls, LoadError))
	{
		return false;
	}
	const FAAMaterialTable Materials = BehindInsulator(Data);
	const int32 Air = Data.Find(TEXT("air")) + 1;
	const int32 Copper = Data.Find(TEXT("copper")) + 1;
	const int32 Concrete = Data.Find(TEXT("concrete")) + 1;
	const int32 Sides[3][2] = { { Air, Air }, { Copper, Copper }, { Concrete, Air } };
	const TCHAR* SideNames[3] = { TEXT("air | air"), TEXT("copper | copper"), TEXT("concrete | air") };
	const double HotKelvin = 320.0;
	const double ColdKelvin = 260.0;

	double WorstError = 0.0;
	for (const float CellSize : { 1.0f, 0.5f })
	{
		const double Dx = CellSize;
		for (int32 Wall = -1; Wall < Walls.Num(); ++Wall)  // -1: the open face, for comparison
		{
			for (int32 Side = 0; Side < 3; ++Side)
			{
				const int32 A = Sides[Side][0];
				const int32 B = Sides[Side][1];
				FAAHeatParams Params = TestParams(CellSize);
				Params.AmbientLossCoefficient = 0.0f;
				Params.BuoyancyDiffusivity = 0.0f;
				FAAHeatWorld Heat;
				Heat.Init(Materials, Params);
				Heat.SetWallTypes(Walls);
				const FIntVector Hot(5, 8, 8);
				const FIntVector NearA(6, 8, 8);
				const FIntVector NearB(7, 8, 8);
				const FIntVector Cold(8, 8, 8);
				Heat.SetMaterial(WBox(5, 8, 8, 7, 9, 9), A);
				Heat.SetMaterial(WBox(7, 8, 8, 9, 9, 9), B);
				if (Wall >= 0)
				{
					TestTrue(TEXT("The wall is set"), Heat.SetWall(NearB, EAAAxis::X, Wall));
				}
				Heat.SetTemperature(WBox(5, 8, 8, 9, 9, 9), 290.0f);

				// One substep per step, so that the two ends are put back before every substep.
				const float Dt = FMath::Min(0.1f, FloatAtMost(Heat.GetMaxStableDt()));
				double Watts = 0.0;
				double Previous = -1.0;
				int32 Steps = 0;
				for (; Steps < 200000; ++Steps)  // count cap; steady long before
				{
					Heat.SetTemperature(WCell(Hot), static_cast<float>(HotKelvin));
					Heat.SetTemperature(WCell(Cold), static_cast<float>(ColdKelvin));
					const double Before = Heat.GetEnergy(Cold);
					Heat.Step(Dt);
					Watts = (Heat.GetEnergy(Cold) - Before) / Dt;
					if ((Steps % 500) == 499)
					{
						if (FMath::Abs(Watts - Previous) <= 1.0e-9 * FMath::Abs(Watts))
						{
							break;
						}
						Previous = Watts;
					}
				}

				// By hand.
				const double Ka = Materials[A].Conductivity;
				const double Kb = Materials[B].Conductivity;
				const double Thickness = Wall >= 0 ? Walls[Wall].Thickness : 0.0;
				const double WallK = Wall >= 0 ? Walls[Wall].Conductivity : 1.0;
				const double FaceUA = HandFaceConductance(Ka, Kb, Dx, Thickness, WallK);       // U x A of the wall face, W/K
				const double AcrossWall = static_cast<double>(Heat.GetTemperature(NearA)) - Heat.GetTemperature(NearB);
				const double Expected = FaceUA * AcrossWall;                                     // U x A x dT
				const double BarResistance = 1.0 / HandFaceConductance(Ka, Ka, Dx, 0.0, 1.0) + 1.0 / FaceUA + 1.0 / HandFaceConductance(Kb, Kb, Dx, 0.0, 1.0);
				const double ExpectedBar = (HotKelvin - ColdKelvin) / BarResistance;
				const double Error = FMath::Abs(Watts - Expected) / FMath::Abs(Expected);
				const double ErrorBar = FMath::Abs(Watts - ExpectedBar) / FMath::Abs(ExpectedBar);
				WorstError = FMath::Max(WorstError, FMath::Max(Error, ErrorBar));
				const FString Name = Wall >= 0 ? Walls[Wall].Name : TEXT("(open face)");
				const double WallShare = Wall >= 0 ? (Thickness / (WallK * Dx * Dx)) * FaceUA : 0.0;
				AddInfo(FString::Printf(TEXT("%.1f m, %s, %s: U of the face %.4g W/m2K (the wall alone %.4g; the wall is %.1f %% of the face's resistance), dT %.3f K, flow %.6g W; U x A x dT %.6g W (off by %.1e); whole bar by hand %.6g W (off by %.1e); steady after %d steps"),
					CellSize, *Name, SideNames[Side], FaceUA / (Dx * Dx), Wall >= 0 ? WallK / Thickness : 0.0, 100.0 * WallShare, AcrossWall, Watts, Expected, Error, ExpectedBar, ErrorBar, Steps));
				TestTrue(FString::Printf(TEXT("%s, %s, %.1f m: heat flows from hot to cold"), *Name, SideNames[Side], CellSize), Watts > 0.0);
				TestTrue(FString::Printf(TEXT("%s, %s, %.1f m: steady flow is U x A x dT within 5 %% (%.6g against %.6g W)"), *Name, SideNames[Side], CellSize, Watts, Expected), Error <= 0.05);
				TestTrue(FString::Printf(TEXT("%s, %s, %.1f m: and is the whole bar's series within 5 %% (%.6g against %.6g W)"), *Name, SideNames[Side], CellSize, Watts, ExpectedBar), ErrorBar <= 0.05);
				if (Wall >= 0)
				{
					TestTrue(FString::Printf(TEXT("%s, %s, %.1f m: the face passes less than an open one"), *Name, SideNames[Side], CellSize),
						FaceUA < HandFaceConductance(Ka, Kb, Dx, 0.0, 1.0));
					TestEqual(FString::Printf(TEXT("%s, %s, %.1f m: the solver's own number for the face is the hand calculation"), *Name, SideNames[Side], CellSize),
						Heat.GetFaceConductance(NearB, EAAAxis::X), FaceUA, 1.0e-9 * FaceUA);
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("worst difference from the hand calculation over all cases: %.2e"), WorstError));
	return true;
}

/**
 * A closed 4 x 4 x 3 m room with a 10 kW machine at -15 C reaches the temperature a hand
 * calculation predicts; one face opened lowers it.
 *
 * The room stands in a block of outside air that stays at -15 C (a material with air's
 * conductivity and a very large heat capacity). The machine is 2 x 2 x 1 m in the middle of the
 * room and touches no wall, so every one of the 80 wall faces has room air on its inside.
 *
 * Hand calculation, from the model's coefficients: in a steady state all 10 kW leave through the
 * 80 faces, each passing U x A watts per kelvin, with U the series of half a cell of air, the wall
 * and half a cell of outside air. So the air just inside the walls, averaged over the faces, is at
 *   T = T_outside + P / (80 x U x A).
 * Tolerance: 10 % of the rise (the spec's). The measured difference is logged.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWallRoomTest, "AASim.Walls.ClosedRoomReachesPrediction", AASimTests::Flags)
bool FAAWallRoomTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Data;
	FAAWallTable Walls;
	FString LoadError;
	if (!LoadFastMaterials(*this, Data) || !LoadFastWalls(Walls, LoadError))
	{
		return false;
	}
	FAAMaterialTable Materials = Data;
	FAAMaterial Outside = Data[0];
	Outside.Name = TEXT("outside_air");
	Outside.SpecificHeat = Data[0].SpecificHeat * 1.0e6f;  // so much heat capacity that it stays at -15 C
	const int32 OutsideAir = Materials.Add(Outside);
	const int32 Air = 0;
	const int32 Brick = Walls.Find(TEXT("brick"));
	const int32 Panel = Walls.Find(TEXT("insulated_panel"));
	if (OutsideAir < 0 || Brick < 0 || Panel < 0)
	{
		AddError(TEXT("setup failed"));
		return false;
	}
	const float Ambient = 258.15f;  // -15 C
	const double Power = 10000.0;
	const FAACellBox Block = WBox(0, 0, 0, 16, 16, 16);
	const FAACellBox Room = WBox(6, 6, 6, 10, 10, 9);       // 4 x 4 x 3 m
	const FAACellBox MachineBox = WBox(7, 7, 7, 9, 9, 8);   // 2 x 2 x 1 m, touching no wall

	struct FResult
	{
		double FaceMean = 0.0;    // air just inside the walls, averaged over the wall faces (and the opening)
		double RoomMean = 0.0;    // plain mean of the room's air
		double MachineKelvin = 0.0;
		double LastChange = 0.0;  // change of FaceMean over the last minute
	};
	// Opening: -1 none; 0 a door (one face of a vertical wall); 1 a roof hatch (one face of the roof);
	// 2 every wall taken away again (the same machine in the same air with nothing round it).
	const auto Run = [&](int32 WallType, int32 Opening, FResult& Out)
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientTemperature = Ambient;
		FAAHeatWorld Heat;
		Heat.Init(Materials, Params);
		Heat.SetWallTypes(Walls);
		Heat.SetMaterial(Block, OutsideAir);
		Heat.SetMaterial(Room, Air);
		Heat.SetTemperature(Block, Ambient);
		if (Heat.SetWallsAround(Room, WallType) != 80 || (Opening == 2 && Heat.ClearWalls(WBox(0, 0, 0, 16, 16, 16), EAAAxis::X) + Heat.ClearWalls(WBox(0, 0, 0, 16, 16, 16), EAAAxis::Y) + Heat.ClearWalls(WBox(0, 0, 0, 16, 16, 16), EAAAxis::Z) != 80))
		{
			return false;
		}
		if (Opening == 0)
		{
			Heat.ClearWall(FIntVector(6, 8, 7), EAAAxis::X);  // a door in the wall at x = 6
		}
		else if (Opening == 1)
		{
			Heat.ClearWall(FIntVector(6, 6, 9), EAAAxis::Z);  // a hatch in a corner of the roof
		}
		Heat.AddMachine(MachineBox, static_cast<float>(Power), 5000.0f, 6000.0f, 4000.0f, Body(Materials));

		// The wall faces, each with the room cell on its inside.
		TArray<FIntVector> Inside;
		for (int32 Z = Room.Min.Z; Z < Room.Max.Z; ++Z)
		{
			for (int32 Y = Room.Min.Y; Y < Room.Max.Y; ++Y)
			{
				for (int32 X = Room.Min.X; X < Room.Max.X; ++X)
				{
					const FIntVector Cell(X, Y, Z);
					const int32 Faces = (X == Room.Min.X) + (X == Room.Max.X - 1) + (Y == Room.Min.Y) + (Y == Room.Max.Y - 1) + (Z == Room.Min.Z) + (Z == Room.Max.Z - 1);
					for (int32 Face = 0; Face < Faces; ++Face)
					{
						Inside.Add(Cell);
					}
				}
			}
		}
		const auto FaceMean = [&Heat, &Inside]()
		{
			double Sum = 0.0;
			for (const FIntVector& Cell : Inside)
			{
				Sum += Heat.GetTemperature(Cell);
			}
			return Sum / Inside.Num();
		};

		const int32 Steps = 36000;  // an hour of sim time (the slowest part, the machine body, settles in about 4 minutes); count cap
		double MinuteAgo = 0.0;
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			Heat.Step(0.1f);
			if (Step == Steps - 601)
			{
				MinuteAgo = FaceMean();
			}
		}
		Out.FaceMean = FaceMean();
		Out.LastChange = Out.FaceMean - MinuteAgo;
		Out.MachineKelvin = Heat.GetMachine(0).MeanTemperature;
		double Sum = 0.0;
		int32 Count = 0;
		for (int32 Z = Room.Min.Z; Z < Room.Max.Z; ++Z)
		{
			for (int32 Y = Room.Min.Y; Y < Room.Max.Y; ++Y)
			{
				for (int32 X = Room.Min.X; X < Room.Max.X; ++X)
				{
					if (Heat.GetMaterial(FIntVector(X, Y, Z)) == Air)
					{
						Sum += Heat.GetTemperature(FIntVector(X, Y, Z));
						++Count;
					}
				}
			}
		}
		Out.RoomMean = Sum / Count;
		return Inside.Num() == 80 && Heat.GetMachine(0).TripCount == 0 && Heat.GetMachine(0).Speed == 1.0f;
	};

	const double Kair = Data[0].Conductivity;
	for (const int32 WallType : { Brick, Panel })
	{
		// By hand.
		const double FaceUA = HandFaceConductance(Kair, Kair, 1.0, Walls[WallType].Thickness, Walls[WallType].Conductivity);
		const double OpenUA = HandFaceConductance(Kair, Kair, 1.0, 0.0, 1.0);
		const double Rise = Power / (80.0 * FaceUA);
		const double Predicted = Ambient + Rise;
		const double RiseWithDoor = Power / (79.0 * FaceUA + OpenUA);  // a door conducts like air: no draught in this model

		FResult Closed;
		FResult Door;
		FResult Hatch;
		FResult NoWalls;
		if (!TestTrue(TEXT("The closed room runs with the machine at full power"), Run(WallType, -1, Closed)) ||
			!TestTrue(TEXT("The room with a door runs"), Run(WallType, 0, Door)) ||
			!TestTrue(TEXT("The room with a roof hatch runs"), Run(WallType, 1, Hatch)) ||
			!TestTrue(TEXT("The same air with no walls runs"), Run(WallType, 2, NoWalls)))
		{
			return false;
		}
		const TCHAR* Name = *Walls[WallType].Name;
		AddInfo(FString::Printf(TEXT("%s: U x A of a wall face %.4f W/K (an open face %.4f). Predicted %.2f K (%.2f K above outside). Closed room: air inside the walls %.2f K (off by %.2f %% of the rise), room mean %.2f K, machine %.1f K, still changing by %.4f K per minute"),
			Name, FaceUA, OpenUA, Predicted, Rise, Closed.FaceMean, 100.0 * FMath::Abs(Closed.FaceMean - Predicted) / Rise, Closed.RoomMean, Closed.MachineKelvin, Closed.LastChange));
		AddInfo(FString::Printf(TEXT("%s: one wall face opened (a door): %.3f K, %.3f K lower (by hand %.3f K lower). One roof face opened (a hatch): %.2f K, %.2f K lower"),
			Name, Door.FaceMean, Closed.FaceMean - Door.FaceMean, Rise - RiseWithDoor, Hatch.FaceMean, Closed.FaceMean - Hatch.FaceMean));

		TestTrue(FString::Printf(TEXT("%s: the run reached a steady state (%.4f K per minute)"), Name, Closed.LastChange), FMath::Abs(Closed.LastChange) <= 0.01);
		TestTrue(FString::Printf(TEXT("%s: the closed room is at the predicted temperature within 10 %% of the rise (%.2f against %.2f K)"), Name, Closed.FaceMean, Predicted),
			FMath::Abs(Closed.FaceMean - Predicted) <= 0.10 * Rise);
		TestTrue(FString::Printf(TEXT("%s: the middle of the room is warmer than the air along the walls (%.2f against %.2f K)"), Name, Closed.RoomMean, Closed.FaceMean),
			Closed.RoomMean > Closed.FaceMean);
		AddInfo(FString::Printf(TEXT("%s: the same machine in the same air with no walls at all: %.2f K along where the walls were, %.2f K lower than in the closed room"),
			Name, NoWalls.FaceMean, Closed.FaceMean - NoWalls.FaceMean));
		TestTrue(FString::Printf(TEXT("%s: without walls the same air is colder (%.2f K lower)"), Name, Closed.FaceMean - NoWalls.FaceMean),
			NoWalls.FaceMean < Closed.FaceMean);
		TestTrue(FString::Printf(TEXT("%s: a door lowers it (%.4f K)"), Name, Closed.FaceMean - Door.FaceMean), Door.FaceMean < Closed.FaceMean);
		TestTrue(FString::Printf(TEXT("%s: by what the hand calculation says, within 10 %% of the rise"), Name),
			FMath::Abs((Door.FaceMean - Ambient) - RiseWithDoor) <= 0.10 * RiseWithDoor);
		TestTrue(FString::Printf(TEXT("%s: a roof hatch lowers it more than a door: warm air leaves through it (%.3f K)"), Name, Closed.FaceMean - Hatch.FaceMean),
			Hatch.FaceMean < Door.FaceMean);
	}
	return true;
}

/**
 * Warm air does not rise through a wall on a z face.
 *
 * A column of a fluid that conducts nothing, so buoyancy is the only way for heat to move. A warm
 * layer low down, a floor above it. Tolerances: none. The cells above the floor keep their energy
 * to the last bit, and the energy below is conserved to 1e-12.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWallBuoyancyTest, "AASim.Walls.FloorStopsRisingAir", AASimTests::Flags)
bool FAAWallBuoyancyTest::RunTest(const FString& Parameters)
{
	FAAWallTable Walls;
	if (!LoadWalls(*this, Walls))
	{
		return false;
	}
	FAAMaterialTable Materials;
	FAAMaterial StillAir;
	StillAir.Name = TEXT("air_that_conducts_nothing");
	StillAir.Density = 1.2f;
	StillAir.SpecificHeat = 10.05f;
	StillAir.Conductivity = 0.0f;
	StillAir.bIsSolid = false;
	Materials.Add(StillAir);
	const int32 Brick = Walls.Find(TEXT("brick"));

	// FloorZ 6: inside one chunk. FloorZ 16: on the border between two chunks.
	for (const int32 FloorZ : { 6, 16 })
	{
		for (const bool bFloor : { true, false })
		{
			FAAHeatParams Params = TestParams(1.0f);
			Params.AmbientLossCoefficient = 0.0f;
			Params.AmbientTemperature = 300.0f;
			FAAHeatWorld Heat;
			Heat.Init(Materials, Params);
			Heat.SetWallTypes(Walls);
			const FAACellBox Column = WBox(0, 0, 0, 16, 16, 32);
			Heat.EnsureChunks(Column);
			Heat.SetTemperature(WBox(0, 0, FloorZ - 4, 16, 16, FloorZ - 2), 400.0f);
			if (bFloor)
			{
				TestEqual(TEXT("The floor is 256 faces"), Heat.SetWalls(WBox(0, 0, FloorZ, 16, 16, FloorZ + 1), EAAAxis::Z, Brick), 256);
			}
			const double AboveBefore = Heat.GetEnergy(FIntVector(7, 7, FloorZ));
			const double Start = Heat.GetTotalEnergy();
			for (int32 Step = 0; Step < 600; ++Step)
			{
				Heat.Step(0.1f);
			}
			const float Below = Heat.GetTemperature(FIntVector(7, 7, FloorZ - 1));
			const float Above = Heat.GetTemperature(FIntVector(7, 7, FloorZ));
			AddInfo(FString::Printf(TEXT("floor at z = %d, %s: after 60 s the air just below is at %.3f K and just above at %.3f K"),
				FloorZ, bFloor ? TEXT("with the floor") : TEXT("without it"), Below, Above));
			TestTrue(TEXT("The warm air rose to the level below the floor"), Below > 310.0f);
			TestEqual(TEXT("Energy is conserved"), Heat.GetTotalEnergy(), Start, 1.0e-12 * Start);
			if (bFloor)
			{
				bool bUntouched = true;
				for (int32 Z = FloorZ; Z < 32; ++Z)
				{
					bUntouched &= Heat.GetEnergy(FIntVector(7, 7, Z)) == AboveBefore && Heat.GetEnergy(FIntVector(0, 15, Z)) == AboveBefore;
				}
				TestTrue(TEXT("With the floor, nothing above it changed by a single bit"), bUntouched);
			}
			else
			{
				TestTrue(TEXT("Without the floor, the air above warmed"), Above > 305.0f);
			}
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
