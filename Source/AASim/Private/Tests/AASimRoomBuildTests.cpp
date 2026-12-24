#include "AASimRoomTestCommon.h"
#include "AASimWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, A3 and A7: rooms that come and go with what is built, openings, and what a world with rooms saves.

using namespace AASimRoomTests;

/**
 * A hut that goes up and comes down piece by piece. It is a room from the last piece on and until the first
 * one goes; a door closes it whether it is open or shut; a machine takes up room in it and does not divide it.
 * What is done between two steps is one change: the warm air stays when a wall is swapped for one with a door.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsFoundTest, "AASim.Rooms.FoundAndLost", AASimTests::Flags)
bool FAARoomsFoundTest::RunTest(const FString& Parameters)
{
	FWorld World;
	if (!World.Init(*this, RoomParams(-20.0)))
	{
		return false;
	}
	FAAHeatWorld& Heat = World.Heat;
	const FIntVector Inside(1, 1, 0);
	// Every piece of a hut of 4 x 3 x 3 m: 12 cells of foundation, 2 x (12 + 9) faces of wall, 12 of roof.
	struct FPiece
	{
		FIntVector Cell;
		int32 Axis;  // 3: foundation
	};
	TArray<FPiece> Pieces;
	for (int32 Y = 0; Y < 3; ++Y)
	{
		for (int32 X = 0; X < 4; ++X)
		{
			Pieces.Add({ FIntVector(X, Y, -1), 3 });
			Pieces.Add({ FIntVector(X, Y, 3), 2 });
		}
	}
	for (int32 Z = 0; Z < 3; ++Z)
	{
		for (int32 X = 0; X < 4; ++X)
		{
			Pieces.Add({ FIntVector(X, 0, Z), 1 });
			Pieces.Add({ FIntVector(X, 3, Z), 1 });
		}
		for (int32 Y = 0; Y < 3; ++Y)
		{
			Pieces.Add({ FIntVector(0, Y, Z), 0 });
			Pieces.Add({ FIntVector(4, Y, Z), 0 });
		}
	}
	TestEqual(TEXT("Pieces"), Pieces.Num(), 66);
	FRandomStream Random(4);
	for (int32 Index = Pieces.Num() - 1; Index > 0; --Index)
	{
		Pieces.Swap(Index, Random.RandRange(0, Index));
	}
	const auto Put = [&](const FPiece& Piece)
	{
		if (Piece.Axis == 3)
		{
			Heat.AddFoundation(CellBox(Piece.Cell));
		}
		else
		{
			Heat.SetWall(Piece.Cell, static_cast<EAAAxis>(Piece.Axis), World.Brick);
		}
	};
	const auto Take = [&](const FPiece& Piece)
	{
		if (Piece.Axis == 3)
		{
			Heat.RemoveFoundation(CellBox(Piece.Cell));
		}
		else
		{
			Heat.ClearWall(Piece.Cell, static_cast<EAAAxis>(Piece.Axis));
		}
	};
	bool bEarly = false;
	for (const FPiece& Piece : Pieces)
	{
		bEarly |= Heat.GetRoomAt(Inside) >= 0;
		Put(Piece);
	}
	TestFalse(TEXT("No room before the last piece"), bEarly);
	TestEqual(TEXT("A room with it"), Heat.GetRoomAt(Inside), 0);
	const FAARoom Room = Heat.GetRoom(0);
	TestTrue(TEXT("...of 36 cells, from (0, 0, 0)"), Room.bAlive && Room.NumAirCells == 36 && Room.Cell == FIntVector(0, 0, 0) && Room.Bounds.Min == FIntVector(0, 0, 0) && Room.Bounds.Max == FIntVector(4, 3, 3));
	TestEqual(TEXT("...and 36 m3"), Room.Volume, 36.0);
	TestEqual(TEXT("...as cold as outdoors"), Room.MeanKelvin, static_cast<double>(Heat.GetParams().AmbientTemperature), 1.0e-9);
	int32 Wrong = 0;
	TArray<FIntVector> Way;
	for (const FPiece& Piece : Pieces)
	{
		Take(Piece);
		Wrong += Heat.GetRoomAt(Inside) != -1 || Heat.NumRooms() != 0 || Heat.GetRoom(0).bAlive ? 1 : 0;
		Way.Reset();
		// The way out leads through the hole.
		const bool bOut = Heat.FindWayOut(Inside, Way);
		const FIntVector Hole = Piece.Cell;
		FIntVector Gap = FIntVector::ZeroValue;
		EAAAxis GapAxis = EAAAxis::X;
		const bool bGap = Heat.FindGap(Way, Gap, GapAxis);
		// Where a piece of foundation is missing the gap is the floor: the face above it.
		const FIntVector Should = Piece.Axis == 3 ? Hole + FIntVector(0, 0, 1) : Hole;
		const EAAAxis ShouldAxis = Piece.Axis == 3 ? EAAAxis::Z : static_cast<EAAAxis>(Piece.Axis);
		Wrong += !bOut || !bGap || Way[0] != Inside || Gap != Should || GapAxis != ShouldAxis ? 1 : 0;
		Put(Piece);
		Wrong += Heat.GetRoomAt(Inside) != 0 || Heat.GetRoom(0).NumAirCells != 36 ? 1 : 0;
	}
	TestEqual(TEXT("Any piece away: no room, a way out, and the gap is that piece's face; back again: a room"), Wrong, 0);
	Way.Reset();
	TestFalse(TEXT("There is no way out of a room"), Heat.FindWayOut(Inside, Way));
	TestEqual(TEXT("...and no path"), Way.Num(), 0);

	// A door, open and shut, in a warm room, in place of a wall.
	Heat.SetTemperature(Box(0, 0, 0, 4, 3, 3), 293.15f);
	Heat.ClearWalls(Box(1, 0, 0, 2, 1, 2), EAAAxis::Y);
	const int32 Door = Heat.AddOpening(FAAOpening::OnFaces(Box(1, 0, 0, 2, 1, 2), EAAAxis::Y, World.Timber));
	TestEqual(TEXT("A wall swapped for a door between two steps: the warm air is still there"), World.RoomCelsius(Inside), 20.0, 1.0e-4);
	TestEqual(TEXT("The door stands between outdoors"), Heat.GetOpening(Door).RoomLow, -1);
	TestEqual(TEXT("...and the room"), Heat.GetOpening(Door).RoomHigh, 0);
	TestTrue(TEXT("...and the room knows it"), Heat.GetRoom(0).Openings == TArray<int32>{ Door });
	TestEqual(TEXT("Its faces have a wall of its own kind"), Heat.GetWall(FIntVector(1, 0, 1), EAAAxis::Y), World.Timber);
	Heat.SetOpeningOpen(Door, true);
	TestEqual(TEXT("With the door open it is a room"), Heat.GetRoomAt(Inside), 0);
	TestEqual(TEXT("...and still warm"), World.RoomCelsius(Inside), 20.0, 1.0e-4);
	Heat.SetOpeningOpen(Door, false);
	Heat.RemoveOpening(Door);
	TestEqual(TEXT("Without the door it is none"), Heat.GetRoomAt(Inside), -1);
	TestEqual(TEXT("...and its air is outdoor air"), World.Celsius(Inside), -20.0, 1.0e-4);
	Heat.SetWalls(Box(1, 0, 0, 2, 1, 2), EAAAxis::Y, World.Brick);
	TestEqual(TEXT("Closed again it starts from the cold"), World.RoomCelsius(Inside), -20.0, 1.0e-4);

	// A machine right across the room.
	const int32 Machine = World.Machine(Box(2, 0, 0, 3, 3, 3), 0.0, 500.0);
	TestEqual(TEXT("A machine takes up room"), Heat.GetRoom(0).NumAirCells, 27);
	TestTrue(TEXT("...and does not divide it, though no air passes"), Heat.GetRoomAt(FIntVector(0, 0, 0)) == 0 && Heat.GetRoomAt(FIntVector(3, 0, 0)) == 0);
	TestEqual(TEXT("Its cells are in the room"), Heat.GetRoomAt(FIntVector(2, 1, 1)), 0);
	Heat.RemoveMachine(Machine);
	TestEqual(TEXT("Taken away, it leaves its room to the air"), Heat.GetRoom(0).NumAirCells, 36);

	// A wall across it: two rooms. The warm half keeps its heat, and so does the cold one.
	Heat.SetTemperature(Box(0, 0, 0, 2, 3, 3), 303.15f);
	Heat.SetWalls(Box(2, 0, 0, 3, 3, 3), EAAAxis::X, World.Brick);
	TestEqual(TEXT("Two rooms"), Heat.NumRooms(), 2);
	TestEqual(TEXT("The one with the lower cells keeps the index"), Heat.GetRoomAt(FIntVector(0, 0, 0)), 0);
	TestEqual(TEXT("...the other gets a new one"), Heat.GetRoomAt(FIntVector(3, 0, 0)), 1);
	TestEqual(TEXT("The warm half is warm"), World.RoomCelsius(FIntVector(0, 0, 0)), 30.0, 1.0e-4);
	TestEqual(TEXT("...the cold half cold"), World.RoomCelsius(FIntVector(3, 0, 0)), -20.0, 1.0e-4);
	const int32 Between = Heat.AddOpening(FAAOpening::OnFaces(Box(2, 1, 0, 3, 2, 2), EAAAxis::X, World.Timber, true));
	TestTrue(TEXT("A door between two rooms knows both"), Heat.GetOpening(Between).RoomLow == 0 && Heat.GetOpening(Between).RoomHigh == 1);
	TestTrue(TEXT("...and both know it"), Heat.GetRoom(0).Openings.Contains(Between) && Heat.GetRoom(1).Openings.Contains(Between));
	Heat.RemoveOpening(Between);
	TestEqual(TEXT("A hole in the wall between them: one room"), Heat.NumRooms(), 1);
	TestTrue(TEXT("...with the lower index"), Heat.GetRoomAt(FIntVector(0, 0, 0)) == 0 && Heat.GetRoomAt(FIntVector(3, 0, 0)) == 0);
	TestEqual(TEXT("...as warm as both together"), World.RoomCelsius(FIntVector(0, 0, 0)), 5.0, 1.0e-4);
	Heat.ClearWalls(Box(2, 0, 0, 3, 3, 3), EAAAxis::X);

	// A hut on bare ground, and one with a floor of planks.
	Heat.RemoveFoundation(Box(0, 0, -1, 4, 3, 0));
	TestEqual(TEXT("A hut without a floor is no room"), Heat.GetRoomAt(Inside), -1);
	Way.Reset();
	TestTrue(TEXT("Its way out"), Heat.FindWayOut(Inside, Way));
	TestTrue(TEXT("...is short, and leads down through the ground"), Way.Num() == 4 && Way[1] == FIntVector(1, 1, -1));
	Heat.SetWalls(Box(0, 0, 0, 4, 3, 1), EAAAxis::Z, World.Timber);
	TestEqual(TEXT("A floor of planks closes it"), Heat.GetRoomAt(Inside), 0);
	TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-9);
	return true;
}

/**
 * Building and tearing down at random, across the borders of the places cells are kept in. Rooms are worked
 * out again only near what changed; here, after every change, they must be the ones that a plain filling of
 * the whole place finds. And a world built afresh, in another order, to the same end must go on bit for bit
 * the same from the same temperatures.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsRandomTest, "AASim.Rooms.RandomBuilding", AASimTests::Flags)
bool FAARoomsRandomTest::RunTest(const FString& Parameters)
{
	const FAACellBox Region = Box(-7, -6, -3, 8, 7, 6);
	int32 MostRooms = 0;
	int64 RoomsSeen = 0;
	int32 Checks = 0;
	double Worst = 0.0;
	for (int32 Seed = 1; Seed <= 12; ++Seed)
	{
		FAAHeatParams Params = RoomParams(-20.0);
		Params.bEnableSleeping = (Seed & 1) == 0;
		FWorld World;
		if (!World.Init(*this, Params))
		{
			return false;
		}
		FBuilder Builder(Seed, Region);
		for (int32 Change = 0; Change < 250; ++Change)
		{
			for (int32 Many = Builder.Random.RandRange(1, 3); Many > 0; --Many)
			{
				Builder.DoOne(World);
			}
			if (Builder.Random.RandRange(0, 3) == 0)
			{
				World.Heat.Step(0.1f);
			}
			FString What;
			++Checks;
			if (!SameRooms(World.Heat, Region, What))
			{
				AddError(FString::Printf(TEXT("Seed %d, change %d: %s"), Seed, Change, *What));
				return false;
			}
			int32 Living = 0;
			for (int32 Room = 0; Room < World.Heat.NumRooms(); ++Room)
			{
				Living += World.Heat.GetRoom(Room).bAlive ? 1 : 0;
			}
			MostRooms = FMath::Max(MostRooms, Living);
			RoomsSeen += Living;
			Worst = FMath::Max(Worst, FMath::Abs(World.BooksOff()));
		}

		// The same place, built from what stands: walls first here, foundations last, all in another order.
		Params.bEnableSleeping = false;
		World.Heat.SetSleepingEnabled(false);
		FWorld Fresh;
		Fresh.Init(*this, Params);
		FAAHeatWorld& A = World.Heat;
		FAAHeatWorld& B = Fresh.Heat;
		for (int32 Index = A.NumOpenings() - 1; Index >= 0; --Index)
		{
			if (A.GetOpening(Index).bAlive)
			{
				B.AddOpening(A.GetOpening(Index));
			}
		}
		for (int32 Axis = 2; Axis >= 0; --Axis)
		{
			for (int32 X = Region.Max.X - 1; X >= Region.Min.X; --X)
			{
				for (int32 Z = Region.Min.Z; Z < Region.Max.Z; ++Z)
				{
					for (int32 Y = Region.Max.Y - 1; Y >= Region.Min.Y; --Y)
					{
						const int32 Wall = A.GetWall(FIntVector(X, Y, Z), static_cast<EAAAxis>(Axis));
						if (Wall >= 0)
						{
							B.SetWall(FIntVector(X, Y, Z), static_cast<EAAAxis>(Axis), Wall);
						}
					}
				}
			}
		}
		for (int32 Index = A.NumMachines() - 1; Index >= 0; --Index)
		{
			const FAAMachine& Machine = A.GetMachine(Index);
			if (Machine.bAlive)
			{
				Fresh.Machine(Machine.Box, Machine.WasteHeatWatts, Builder.Mass[Index]);
			}
		}
		for (int32 X = Region.Max.X - 1; X >= Region.Min.X; --X)
		{
			for (int32 Y = Region.Min.Y; Y < Region.Max.Y; ++Y)
			{
				for (int32 Z = Region.Max.Z - 1; Z >= Region.Min.Z; --Z)
				{
					if (A.IsFoundation(FIntVector(X, Y, Z)))
					{
						B.AddFoundation(CellBox(FIntVector(X, Y, Z)));
					}
				}
			}
		}
		FString What;
		if (!SameRooms(B, Region, What))
		{
			AddError(FString::Printf(TEXT("Seed %d, built afresh: %s"), Seed, *What));
			return false;
		}
		TestEqual(TEXT("As many walls"), B.NumWallFaces(), A.NumWallFaces());
		// The same temperatures in both, no two alike.
		FRandomStream Warmth(100 + Seed);
		for (FAAHeatWorld* Heat : { &A, &B })
		{
			Warmth.Reset();
			for (int32 Z = Region.Min.Z; Z < Region.Max.Z; ++Z)
			{
				for (int32 Y = Region.Min.Y; Y < Region.Max.Y; ++Y)
				{
					for (int32 X = Region.Min.X; X < Region.Max.X; ++X)
					{
						const FIntVector Cell(X, Y, Z);
						Heat->SetTemperature(CellBox(Cell), Warmth.FRandRange(250.0f, 330.0f));
						for (int32 Axis = 0; Axis < 3; ++Axis)
						{
							Heat->SetWallTemperature(CellBox(Cell), static_cast<EAAAxis>(Axis), Warmth.FRandRange(250.0f, 330.0f));
						}
					}
				}
			}
		}
		for (int32 Step = 0; Step < 40; ++Step)
		{
			A.Step(0.1f);
			B.Step(0.1f);
		}
		int32 Differ = 0;
		int32 Simulated = 0;
		for (int32 Z = Region.Min.Z; Z < Region.Max.Z; ++Z)
		{
			for (int32 Y = Region.Min.Y; Y < Region.Max.Y; ++Y)
			{
				for (int32 X = Region.Min.X; X < Region.Max.X; ++X)
				{
					const FIntVector Cell(X, Y, Z);
					const double Energy = A.GetEnergy(Cell);
					Simulated += Energy > 0.0 ? 1 : 0;
					Differ += FMemory::Memcmp(&Energy, [&] { static double Other; Other = B.GetEnergy(Cell); return &Other; }(), sizeof(double)) != 0 ? 1 : 0;
				}
			}
		}
		if (Differ > 0)
		{
			AddError(FString::Printf(TEXT("Seed %d: %d of %d cells differ from a world built afresh in another order"), Seed, Differ, Simulated));
		}
	}
	AddInfo(FString::Printf(TEXT("%d checks, %d rooms at once at most, %.1f on average; the books were never off by more than %.1e"), Checks, MostRooms, static_cast<double>(RoomsSeen) / Checks, Worst));
	TestTrue(TEXT("There were rooms to find"), MostRooms >= 5);
	TestTrue(TEXT("The books close through all of it"), Worst < 1.0e-9);
	return true;
}

/**
 * Another table of walls while walls stand. More kinds or fewer change nothing, as long as none is missing that
 * stands, an open door's among them. When a kind holds more from now on, its walls keep their temperature,
 * and the books say what that takes.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsWallTablesTest, "AASim.Rooms.WallTables", AASimTests::Flags)
bool FAARoomsWallTablesTest::RunTest(const FString& Parameters)
{
	FWorld World;
	FWorld Twin;  // keeps its table
	for (FWorld* One : { &World, &Twin })
	{
		if (!One->Init(*this, RoomParams(-20.0)))
		{
			return false;
		}
		One->Hut(FIntVector(0, 0, 1), 4, 5, 3, One->Timber);
		One->Machine(Box(1, 1, 1, 2, 2, 2), 5000.0, 200.0);
		One->Heat.AddOpening(FAAOpening::OnFaces(Box(0, 2, 1, 1, 3, 3), EAAAxis::X, One->Timber, true));
		One->Run(100.0);
	}
	FAAHeatWorld& Heat = World.Heat;
	const FAAWallTable Data = Heat.GetWallTypes();
	const int32 Timber = World.Timber;
	TestTrue(TEXT("The data has kinds after timber"), Timber > 0 && World.Panel == Data.Num() - 1 && World.Panel > Timber + 1);

	// The first kinds of the data, or all of them and some more. Timber may hold more, in another number of layers.
	const auto Table = [&Data, Timber](int32 Num, double Times, int32 Layers)
	{
		FAAWallTable New;
		New.TimeScale = Data.TimeScale;
		for (int32 Index = 0; Index < Num; ++Index)
		{
			FAAWallType Type = Data[Index < Data.Num() ? Index : 0];
			if (Index >= Data.Num())
			{
				Type.Name = FString::Printf(TEXT("more_%d"), Index);
			}
			if (Index == Timber)
			{
				Type.HeatCapacity *= Times;
				Type.Layers = Layers;
			}
			New.Add(Type);
		}
		return New;
	};
	const auto First = [&](int32 Num) { return Table(Num, 1.0, Data[Timber].Layers); };
	const auto InCells = [](const FAAHeatWorld& Of)
	{
		TArray<double> Joules;
		for (int32 Z = -1; Z < 5; ++Z)
		{
			for (int32 Y = -1; Y < 6; ++Y)
			{
				for (int32 X = -1; X < 6; ++X)
				{
					Joules.Add(Of.GetEnergy(FIntVector(X, Y, Z)));
				}
			}
		}
		return Joules;
	};
	const auto Same = [&](const TCHAR* When)
	{
		TestTrue(FString::Printf(TEXT("%s: every cell as in a world that kept its table"), When), InCells(Heat) == InCells(Twin.Heat));
		TestEqual(FString::Printf(TEXT("%s: the walls as well"), When), Heat.GetTotalEnergy(), Twin.Heat.GetTotalEnergy());
		TestEqual(FString::Printf(TEXT("%s: the books"), When), World.BooksOff(), 0.0, 1.0e-9);
	};

	const int32 Many = Data.Num() + 4;
	const FIntVector Far(20, 0, 1);
	TestTrue(TEXT("A table with more kinds"), Heat.SetWallTypes(First(Many)));
	Same(TEXT("More kinds"));
	TestTrue(TEXT("A wall of the last of them"), Heat.SetWall(Far, EAAAxis::X, Many - 1));
	TestFalse(TEXT("...and there is no table without it"), Heat.SetWallTypes(First(Many - 1)));
	TestEqual(TEXT("...so the old one stays"), Heat.GetWallTypes().Num(), Many);
	TestTrue(TEXT("Once it is gone"), Heat.ClearWall(Far, EAAAxis::X));
	TestTrue(TEXT("...a table that ends with timber will do"), Heat.SetWallTypes(First(Timber + 1)));
	Same(TEXT("Fewer kinds"));
	TestFalse(TEXT("No wall of a kind that is gone"), Heat.SetWall(Far, EAAAxis::X, Timber + 1));
	TestFalse(TEXT("No table without timber"), Heat.SetWallTypes(First(Timber)));
	World.Run(50.0);
	Twin.Run(50.0);
	Same(TEXT("A while later"));

	// A door that is open could be shut again.
	TestTrue(TEXT("The data's table again"), Heat.SetWallTypes(Data));
	const int32 Door = Heat.AddOpening(FAAOpening::OnFaces(Box(20, 0, 1, 21, 1, 3), EAAAxis::X, World.Panel, true));
	TestTrue(TEXT("An open door of another kind"), Door >= 0);
	TestFalse(TEXT("...and there is no table without that"), Heat.SetWallTypes(First(World.Panel)));
	Heat.RemoveOpening(Door);
	TestTrue(TEXT("...until it is gone"), Heat.SetWallTypes(First(World.Panel)));
	Same(TEXT("After the door"));

	// Timber that holds twice as much, in two layers.
	double Cells = 0.0;
	for (const double Joules : InCells(Heat))
	{
		Cells += Joules;
	}
	const double Walls = Heat.GetTotalEnergy() - Cells;
	const double Built = Heat.GetBooks().FromBuilding;
	TestTrue(TEXT("Timber that holds twice as much"), Heat.SetWallTypes(Table(Timber + 1, 2.0, 2)));
	TestEqual(TEXT("...is as warm as it was"), Heat.GetTotalEnergy(), Cells + 2.0 * Walls, 1.0e-9 * Walls);
	TestEqual(TEXT("...and what that took is booked"), Heat.GetBooks().FromBuilding - Built, Walls, 1.0e-9 * Walls);
	World.Run(20.0);
	TestEqual(TEXT("...and the books close"), World.BooksOff(), 0.0, 1.0e-9);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
