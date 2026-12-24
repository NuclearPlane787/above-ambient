#pragma once

#include "AASimHeat.h"
#include "AASimTestCommon.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

// What the tests of worlds with rooms share (spec 004, part A): a world with the game's own materials
// and walls, and huts to put in it.

namespace AASimRoomTests
{
	constexpr double ZeroCelsius = 273.15;

	inline FAACellBox Box(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}
	inline FAACellBox CellBox(const FIntVector& Cell)
	{
		return FAACellBox(Cell, Cell + FIntVector(1, 1, 1));
	}

	/** Settings of a world with rooms, as the game has them; one thread and no sleeping unless a test turns them on. */
	inline FAAHeatParams RoomParams(double OutdoorsCelsius, double GroundCelsius = -12.0, float CellSize = 1.0f)
	{
		FAAHeatParams Params;
		Params.bRooms = true;
		Params.CellSize = CellSize;
		Params.AmbientTemperature = static_cast<float>(OutdoorsCelsius + ZeroCelsius);
		Params.DeepGroundTemperature = static_cast<float>(GroundCelsius + ZeroCelsius);
		Params.bParallel = false;
		Params.bEnableSleeping = false;
		return Params;
	}

	/** A world with the materials and walls of Data/, and names for the walls. */
	struct FWorld
	{
		FAAHeatWorld Heat;
		int32 Brick = -1;
		int32 Timber = -1;
		int32 Steel = -1;
		int32 Panel = -1;

		bool Init(FAutomationTestBase& Test, const FAAHeatParams& Params)
		{
			FAAMaterialTable Materials;
			FAAWallTable Walls;
			FString Error;
			if (!Materials.LoadDefault(Error) || !Walls.LoadDefault(Error))
			{
				Test.AddError(Error);
				return false;
			}
			Brick = Walls.Find(TEXT("brick"));
			Timber = Walls.Find(TEXT("timber_plank"));
			Steel = Walls.Find(TEXT("sheet_steel"));
			Panel = Walls.Find(TEXT("insulated_panel"));
			if (!Heat.Init(Materials, Params) || !Heat.HasRooms() || !Heat.SetWallTypes(Walls))
			{
				Test.AddError(TEXT("A world with rooms could not be set up"));
				return false;
			}
			return true;
		}

		/** Walls and roof round W x D x H cells of air that start at Corner, and a foundation under them. */
		void Hut(const FIntVector& Corner, int32 Width, int32 Depth, int32 Height, int32 WallType, bool bFoundation = true)
		{
			const FIntVector A = Corner;
			const FIntVector B = Corner + FIntVector(Width, Depth, Height);
			if (bFoundation)
			{
				Heat.AddFoundation(FAACellBox(FIntVector(A.X, A.Y, A.Z - 1), FIntVector(B.X, B.Y, A.Z)));
			}
			Heat.SetWalls(FAACellBox(A, FIntVector(A.X + 1, B.Y, B.Z)), EAAAxis::X, WallType);
			Heat.SetWalls(FAACellBox(FIntVector(B.X, A.Y, A.Z), FIntVector(B.X + 1, B.Y, B.Z)), EAAAxis::X, WallType);
			Heat.SetWalls(FAACellBox(A, FIntVector(B.X, A.Y + 1, B.Z)), EAAAxis::Y, WallType);
			Heat.SetWalls(FAACellBox(FIntVector(A.X, B.Y, A.Z), FIntVector(B.X, B.Y + 1, B.Z)), EAAAxis::Y, WallType);
			Heat.SetWalls(FAACellBox(FIntVector(A.X, A.Y, B.Z), FIntVector(B.X, B.Y, B.Z + 1)), EAAAxis::Z, WallType);
		}

		/** A machine with a body of so many kilograms, that neither heat nor cold stops. */
		int32 Machine(const FAACellBox& Cells, double Watts, double HeatMassKg)
		{
			return Heat.AddMachine(Cells, static_cast<float>(Watts), FAAMachineThresholds::NoLimits(), Heat.GetBodyMaterial(HeatMassKg, Cells.NumCells()));
		}

		double Celsius(const FIntVector& Cell) const { return static_cast<double>(Heat.GetTemperature(Cell)) - ZeroCelsius; }
		/** Mean of the air of the room this cell is in. */
		double RoomCelsius(const FIntVector& Cell) const { return Heat.GetRoom(Heat.GetRoomAt(Cell)).MeanKelvin - ZeroCelsius; }

		void Run(double Seconds, float Dt = 0.1f)
		{
			const int32 Steps = FMath::RoundToInt32(Seconds / Dt);
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				Heat.Step(Dt);
			}
		}

		/** What the books say the world holds, less what it holds, over what it holds: 0 if they are right. Given is what AddHeat returned. */
		double BooksOff(double Given = 0.0) const
		{
			const FAAHeatBooks Books = Heat.GetBooks();
			const double Holds = Heat.GetTotalEnergy();
			const double Says = Books.FromMachines + Books.FromBodies + Books.FromBuilding + Given - Books.Lost();
			return (Says - Holds) / FMath::Max(FMath::Abs(Holds), 1.0);
		}
	};

	inline TArray<uint8> Save(FAAHeatWorld& World)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		World.Serialize(Writer);
		return Bytes;
	}
	inline bool Load(FAAHeatWorld& World, const TArray<uint8>& Bytes)
	{
		FMemoryReader Reader(Bytes);
		return World.Serialize(Reader);
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
