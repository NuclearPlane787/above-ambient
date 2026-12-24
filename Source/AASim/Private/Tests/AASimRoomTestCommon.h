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

	/**
	 * Rooms worked out the simplest way there is, from what the world says stands: outdoor air is let in from
	 * all round and goes through every face that has no wall and into every cell that is no foundation. What
	 * it does not reach is rooms. It knows nothing of what was there before.
	 */
	struct FPlainRooms
	{
		FIntVector Min = FIntVector::ZeroValue;
		FIntVector Size = FIntVector::ZeroValue;
		TArray<int32> Room;  // -2: foundation, -1: outdoors or a place without air, else a number
		struct FFound
		{
			FIntVector Cell = FIntVector::ZeroValue;
			FAACellBox Bounds;
			int32 NumAir = 0;
		};
		TArray<FFound> Found;

		int32 Place(const FIntVector& Cell) const { return (Cell.X - Min.X) + Size.X * ((Cell.Y - Min.Y) + Size.Y * (Cell.Z - Min.Z)); }
		FIntVector CellAt(int32 Index) const { return Min + FIntVector(Index % Size.X, (Index / Size.X) % Size.Y, Index / (Size.X * Size.Y)); }
		bool Has(const FIntVector& Cell) const
		{
			return Cell.X >= Min.X && Cell.Y >= Min.Y && Cell.Z >= Min.Z && Cell.X < Min.X + Size.X && Cell.Y < Min.Y + Size.Y && Cell.Z < Min.Z + Size.Z;
		}

		/** Everything built must lie inside Region. */
		void Work(const FAAHeatWorld& Heat, const FAACellBox& Region)
		{
			Min = Region.Min - FIntVector(1, 1, 1);
			Size = Region.Max - Region.Min + FIntVector(2, 2, 2);
			const int32 Num = Size.X * Size.Y * Size.Z;
			TArray<uint8> Machine, Walls;
			Room.Init(-3, Num);
			Machine.Init(0, Num);
			Walls.Init(0, Num);
			Found.Reset();
			for (int32 Index = 0; Index < Heat.NumMachines(); ++Index)
			{
				const FAAMachine& One = Heat.GetMachine(Index);
				for (int32 Z = One.Box.Min.Z; One.bAlive && Z < One.Box.Max.Z; ++Z)
				{
					for (int32 Y = One.Box.Min.Y; Y < One.Box.Max.Y; ++Y)
					{
						for (int32 X = One.Box.Min.X; X < One.Box.Max.X; ++X)
						{
							Machine[Place(FIntVector(X, Y, Z))] = 1;
						}
					}
				}
			}
			for (int32 Index = 0; Index < Num; ++Index)
			{
				const FIntVector Cell = CellAt(Index);
				if (Heat.IsFoundation(Cell))
				{
					Room[Index] = -2;
				}
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					Walls[Index] |= Heat.GetWall(Cell, static_cast<EAAAxis>(Axis)) >= 0 ? 1 << Axis : 0;
				}
			}
			TArray<int32> Stack;
			const auto Fill = [&](int32 From, int32 Label)
			{
				Room[From] = Label;
				Stack.Add(From);
				while (Stack.Num() > 0)
				{
					const FIntVector Cell = CellAt(Stack.Pop());
					for (int32 Face = 0; Face < 6; ++Face)
					{
						const int32 Axis = Face / 2;
						FIntVector To = Cell;
						To[Axis] += (Face & 1) ? 1 : -1;
						const FIntVector& Owner = (Face & 1) ? To : Cell;
						if (!Has(To) || Room[Place(To)] != -3 || ((Walls[Place(Owner)] >> Axis) & 1))
						{
							continue;
						}
						Room[Place(To)] = Label;
						Stack.Add(Place(To));
					}
				}
			};
			Fill(0, -1);
			for (int32 Index = 0; Index < Num; ++Index)
			{
				if (Room[Index] != -3)
				{
					continue;
				}
				const int32 Label = Found.Num();
				Fill(Index, Label);
				FFound New;
				New.Bounds = FAACellBox(FIntVector(MAX_int32, MAX_int32, MAX_int32), FIntVector(MIN_int32, MIN_int32, MIN_int32));
				for (int32 At = Num - 1; At >= Index; --At)
				{
					if (Room[At] != Label)
					{
						continue;
					}
					const FIntVector Cell = CellAt(At);
					for (int32 Axis = 0; Axis < 3; ++Axis)
					{
						New.Bounds.Min[Axis] = FMath::Min(New.Bounds.Min[Axis], Cell[Axis]);
						New.Bounds.Max[Axis] = FMath::Max(New.Bounds.Max[Axis], Cell[Axis] + 1);
					}
					if (!Machine[At])
					{
						++New.NumAir;
						New.Cell = Cell;  // the last one is the lowest
					}
				}
				if (New.NumAir == 0)
				{
					for (int32& Of : Room)
					{
						Of = Of == Label ? -1 : Of;  // nothing but machines
					}
				}
				Found.Add(New);
			}
		}
	};

	/** Whether the world's rooms and the sides of its openings are the ones FPlainRooms finds. Says where they first differ. */
	inline bool SameRooms(const FAAHeatWorld& Heat, const FAACellBox& Region, FString& OutWhat)
	{
		FPlainRooms Plain;
		Plain.Work(Heat, Region);
		TArray<int32> Is;
		Is.Init(-1, Plain.Found.Num());
		for (int32 Index = 0; Index < Plain.Room.Num(); ++Index)
		{
			const FIntVector Cell = Plain.CellAt(Index);
			const int32 Says = Heat.GetRoomAt(Cell);
			const int32 Should = Plain.Room[Index];
			if ((Should >= 0) != (Says >= 0) || (Should >= 0 && Is[Should] >= 0 && Is[Should] != Says))
			{
				OutWhat = FString::Printf(TEXT("cell %s: room %d, should be %d"), *Cell.ToString(), Says, Should);
				return false;
			}
			if (Should >= 0)
			{
				Is[Should] = Says;
			}
		}
		int32 Living = 0;
		for (int32 Index = 0; Index < Heat.NumRooms(); ++Index)
		{
			Living += Heat.GetRoom(Index).bAlive ? 1 : 0;
		}
		TArray<TArray<int32>> Openings;
		Openings.SetNum(Heat.NumRooms());
		for (int32 Index = 0; Index < Heat.NumOpenings(); ++Index)
		{
			const FAAOpening& Opening = Heat.GetOpening(Index);
			if (!Opening.bAlive)
			{
				continue;
			}
			const int32 Axis = static_cast<int32>(Opening.Axis);
			int32 Sides[2] = { -2, -2 };
			for (int32 Z = Opening.Cells.Min.Z; Z < Opening.Cells.Max.Z; ++Z)
			{
				for (int32 Y = Opening.Cells.Min.Y; Y < Opening.Cells.Max.Y; ++Y)
				{
					for (int32 X = Opening.Cells.Min.X; X < Opening.Cells.Max.X; ++X)
					{
						FIntVector Cells[2] = { FIntVector(X, Y, Z), FIntVector(X, Y, Z) };
						Cells[0][Axis] -= 1;
						for (int32 Side = 0; Side < 2; ++Side)
						{
							const int32 Of = Plain.Room[Plain.Place(Cells[Side])];
							if (Sides[Side] == -2 && Of != -2)
							{
								Sides[Side] = Of >= 0 ? Is[Of] : -1;
							}
						}
					}
				}
			}
			for (int32& Side : Sides)
			{
				Side = FMath::Max(Side, -1);
			}
			if (Opening.RoomLow != Sides[0] || Opening.RoomHigh != Sides[1])
			{
				OutWhat = FString::Printf(TEXT("opening %d: rooms %d and %d, should be %d and %d"), Index, Opening.RoomLow, Opening.RoomHigh, Sides[0], Sides[1]);
				return false;
			}
			if (Sides[0] >= 0)
			{
				Openings[Sides[0]].Add(Index);
			}
			if (Sides[1] >= 0 && Sides[1] != Sides[0])
			{
				Openings[Sides[1]].Add(Index);
			}
		}
		int32 Wanted = 0;
		for (int32 Label = 0; Label < Plain.Found.Num(); ++Label)
		{
			const FPlainRooms::FFound& Should = Plain.Found[Label];
			if (Should.NumAir == 0)
			{
				continue;
			}
			++Wanted;
			const FAARoom& Room = Heat.GetRoom(Is[Label]);
			if (!Room.bAlive || Room.NumAirCells != Should.NumAir || Room.Cell != Should.Cell || Room.Bounds.Min != Should.Bounds.Min || Room.Bounds.Max != Should.Bounds.Max || Room.Openings != Openings[Is[Label]])
			{
				OutWhat = FString::Printf(TEXT("room %d: %d cells from %s, %d openings; should be %d from %s, %d"), Is[Label], Room.NumAirCells, *Room.Cell.ToString(), Room.Openings.Num(),
					Should.NumAir, *Should.Cell.ToString(), Openings[Is[Label]].Num());
				return false;
			}
		}
		if (Wanted != Living)
		{
			OutWhat = FString::Printf(TEXT("%d rooms, should be %d"), Living, Wanted);
			return false;
		}
		return true;
	}

	/** Builds and tears down at random, the same things for the same numbers. */
	struct FBuilder
	{
		FRandomStream Random;
		FAACellBox Region;
		TMap<int32, double> Mass;  // kg of every machine that stands

		FBuilder(int32 Seed, const FAACellBox& InRegion) : Random(Seed), Region(InRegion) {}

		FAACellBox AnyBox(int32 Largest)
		{
			FAACellBox Result;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				const int32 Edge = Random.RandRange(1, FMath::Min(Largest, Region.Max[Axis] - Region.Min[Axis]));
				Result.Min[Axis] = Random.RandRange(Region.Min[Axis], Region.Max[Axis] - Edge);
				Result.Max[Axis] = Result.Min[Axis] + Edge;
			}
			return Result;
		}
		FAACellBox AnyFaces(int32 Largest, EAAAxis& OutAxis)
		{
			FAACellBox Result = AnyBox(Largest);
			const int32 Axis = Random.RandRange(0, 2);
			Result.Max[Axis] = Result.Min[Axis] + 1;
			OutAxis = static_cast<EAAAxis>(Axis);
			return Result;
		}

		void DoOne(FWorld& World)
		{
			FAAHeatWorld& Heat = World.Heat;
			const int32 Wall = Random.RandRange(0, Heat.GetWallTypes().Num() - 1);
			const int32 What = Random.RandRange(0, 99);
			EAAAxis Axis = EAAAxis::X;
			if (What < 14)
			{
				// A hut: walls all round, on a foundation or not.
				FAACellBox Room = AnyBox(6);
				Room.Max.X = FMath::Min(Room.Max.X, Region.Max.X - 1);  // SetWallsAround also builds on the cells beyond
				Room.Max.Y = FMath::Min(Room.Max.Y, Region.Max.Y - 1);
				Room.Max.Z = FMath::Min(Room.Max.Z, Region.Max.Z - 1);
				if (!Room.IsEmpty())
				{
					Heat.SetWallsAround(Room, Wall);
					if (Random.RandRange(0, 1) == 0 && Room.Min.Z > Region.Min.Z)
					{
						Heat.ClearWalls(FAACellBox(Room.Min, FIntVector(Room.Max.X, Room.Max.Y, Room.Min.Z + 1)), EAAAxis::Z);
						Heat.AddFoundation(FAACellBox(FIntVector(Room.Min.X, Room.Min.Y, Room.Min.Z - 1), FIntVector(Room.Max.X, Room.Max.Y, Room.Min.Z)));
					}
				}
			}
			else if (What < 34)
			{
				const FAACellBox Faces = AnyFaces(5, Axis);
				Heat.SetWalls(Faces, Axis, Wall);
			}
			else if (What < 50)
			{
				const FAACellBox Faces = AnyFaces(Random.RandRange(1, 3), Axis);
				Heat.ClearWalls(Faces, Axis);
			}
			else if (What < 54)
			{
				Heat.ClearWalls(AnyBox(4), static_cast<EAAAxis>(Random.RandRange(0, 2)));
			}
			else if (What < 60)
			{
				FAACellBox Cells = AnyBox(6);
				Cells.Max.Z = Cells.Min.Z + 1;
				Heat.AddFoundation(Cells);
			}
			else if (What < 65)
			{
				Heat.RemoveFoundation(AnyBox(4));
			}
			else if (What < 75)
			{
				const FAACellBox Cells = AnyBox(3);
				const double Watts = Random.FRandRange(-2000.0f, 20000.0f);
				const double Kilograms = Random.FRandRange(50.0f, 2000.0f);
				const int32 Machine = World.Machine(Cells, Watts, Kilograms);
				if (Machine >= 0)
				{
					Mass.Add(Machine, Kilograms);
				}
			}
			else if (What < 80)
			{
				Heat.RemoveMachine(Random.RandRange(0, FMath::Max(Heat.NumMachines(), 1)));
			}
			else if (What < 89)
			{
				const FAACellBox Faces = AnyFaces(2, Axis);
				Heat.AddOpening(FAAOpening::OnFaces(Faces, Axis, Wall, Random.RandRange(0, 1) == 0));
			}
			else if (What < 95)
			{
				Heat.SetOpeningOpen(Random.RandRange(0, FMath::Max(Heat.NumOpenings(), 1)), Random.RandRange(0, 1) == 0);
			}
			else
			{
				Heat.RemoveOpening(Random.RandRange(0, FMath::Max(Heat.NumOpenings(), 1)));
			}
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
