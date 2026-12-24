#include "AASimRoomTestCommon.h"
#include "AASimWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, part A: what a world with rooms promises as every world does. The same bits on one thread and on many,
// and after saving and loading; no damaged save and no bad input does harm.

using namespace AASimRoomTests;

namespace
{
	const float NotANumber = std::numeric_limits<float>::quiet_NaN();
	const float Infinity = std::numeric_limits<float>::infinity();
	const FAACellBox AnyRegion = Box(-7, -6, -3, 8, 7, 6);

	/** One hut of 8 x 12 x 4 m of the first evenings, with its five machines, a door and a vent. */
	void FirstHut(FWorld& World, const FIntVector& Corner, bool bDoor)
	{
		const int32 X = Corner.X;
		const int32 Y = Corner.Y;
		const int32 Z = Corner.Z;
		World.Hut(Corner, 8, 12, 4, World.Timber);
		World.Heat.AddOpening(FAAOpening::OnFaces(Box(X, Y + 6, Z, X + 1, Y + 7, Z + 2), EAAAxis::X, World.Timber, bDoor));
		World.Heat.AddOpening(FAAOpening::OnFaces(Box(X + 4, Y + 6, Z + 4, X + 5, Y + 8, Z + 5), EAAAxis::Z, World.Timber, false));
		World.Machine(Box(X, Y, Z, X + 2, Y + 2, Z + 3), 18000.0, 600.0);
		World.Machine(Box(X + 3, Y, Z, X + 5, Y + 2, Z + 3), 18000.0, 600.0);
		World.Machine(Box(X + 6, Y, Z, X + 8, Y + 3, Z + 2), 750.0, 1200.0);
		World.Machine(Box(X, Y + 9, Z, X + 2, Y + 11, Z + 3), 4800.0, 1600.0);
		World.Machine(Box(X + 5, Y + 9, Z, X + 8, Y + 12, Z + 2), 1200.0, 600.0);
	}

	/** A small place with one of everything: two rooms with a door between them, a machine, doors, a vent, a wall and a foundation in the open. */
	void SmallPlace(FWorld& World)
	{
		World.Hut(FIntVector(-1, 0, 0), 4, 3, 2, World.Timber);
		World.Heat.SetWalls(Box(2, 0, 0, 3, 3, 2), EAAAxis::X, World.Steel);
		World.Heat.AddOpening(FAAOpening::OnFaces(Box(2, 1, 0, 3, 2, 2), EAAAxis::X, World.Brick, true));
		World.Heat.AddOpening(FAAOpening::OnFaces(Box(0, 0, 0, 1, 1, 2), EAAAxis::Y, World.Timber, true));
		const int32 Gone = World.Heat.AddOpening(FAAOpening::OnFaces(Box(9, 0, 0, 10, 1, 2), EAAAxis::Y, World.Steel, true));
		World.Heat.AddOpening(FAAOpening::OnFaces(Box(1, 1, 2, 2, 2, 3), EAAAxis::Z, World.Panel, true));
		World.Heat.RemoveOpening(Gone);
		const int32 First = World.Machine(Box(0, 2, 0, 1, 3, 1), 500.0, 40.0);
		World.Machine(Box(-1, 0, 0, 0, 1, 2), 4000.0, 100.0);
		World.Machine(Box(6, 0, 0, 7, 1, 1), 100.0, 80.0);
		World.Heat.RemoveMachine(First);
		World.Heat.SetWall(FIntVector(5, 2, 0), EAAAxis::Y, World.Brick);
		World.Heat.AddFoundation(Box(6, 2, -1, 7, 3, 0));
	}
}

/** 48 huts, enough for several threads: one thread and many give the same bits, with doors that open and fires that go out. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsParallelTest, "AASim.Rooms.ParallelIsSerial", AASimTests::Flags)
bool FAARoomsParallelTest::RunTest(const FString& Parameters)
{
	FAAHeatParams Params = RoomParams(-15.0);
	Params.bEnableSleeping = true;
	FWorld One, Many;
	Params.bParallel = false;
	if (!One.Init(*this, Params))
	{
		return false;
	}
	Params.bParallel = true;
	Many.Init(*this, Params);
	for (FWorld* World : { &One, &Many })
	{
		for (int32 Hut = 0; Hut < 48; ++Hut)
		{
			FirstHut(*World, FIntVector(12 * (Hut % 8), 16 * (Hut / 8), 1), Hut % 3 == 0);
		}
	}
	const FAAHeatStats Stats = Many.Heat.GetStats();
	AddInfo(FString::Printf(TEXT("%d rooms, %lld cells and %lld layers of wall in %d parts"), Stats.NumRooms, Stats.NumCells, Stats.NumWallLayers, Stats.NumAwake));
	TestTrue(TEXT("Enough work for several threads"), Stats.NumCells + Stats.NumWallLayers >= 30000 && Stats.NumAwake == 48);
	TestEqual(TEXT("Rooms"), Stats.NumRooms, 48);
	int32 Differ = 0;
	for (int32 Step = 0; Step < 300; ++Step)
	{
		for (FWorld* World : { &One, &Many })
		{
			if (Step % 10 == 0)
			{
				World->Heat.SetOpeningOpen((Step * 7) % 96, Step % 20 == 0);
				World->Heat.SetMachineEnabled((Step * 11) % 240, Step % 30 != 0);
			}
			World->Heat.SetAmbientTemperature(258.15f - 0.01f * Step);
			World->Heat.Step(0.1f);
		}
		Differ += Step % 20 == 19 && One.Heat.ComputeStateHash() != Many.Heat.ComputeStateHash() ? 1 : 0;
	}
	TestEqual(TEXT("The same bits on one thread and on many"), Differ, 0);
	TestEqual(TEXT("The books of both"), One.BooksOff() + Many.BooksOff(), 0.0, 1.0e-9);
	return true;
}

/**
 * Saved and loaded at any moment, in the middle of building too, a world goes on bit for bit as the one that was not:
 * the same rooms with the same numbers, the same openings, heat that is still to be counted, sleep and all.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsSaveTest, "AASim.Rooms.SaveAndGoOn", AASimTests::Flags)
bool FAARoomsSaveTest::RunTest(const FString& Parameters)
{
	int32 Saves = 0;
	int64 Bytes = 0;
	for (int32 Seed = 21; Seed <= 26; ++Seed)
	{
		FAAHeatParams Params = RoomParams(-20.0);
		Params.bEnableSleeping = true;
		Params.SleepAfterSteps = 8;
		FWorld A;
		if (!A.Init(*this, Params))
		{
			return false;
		}
		FBuilder BuilderA(Seed, AnyRegion);
		for (int32 Round = 0; Round < 8; ++Round)
		{
			for (int32 Change = 0; Change < 25; ++Change)
			{
				BuilderA.DoOne(A);
				if (Change % 5 == 4)
				{
					A.Heat.Step(0.1f);
				}
			}
			for (int32 Machine = 0; Machine < A.Heat.NumMachines(); ++Machine)
			{
				A.Heat.AddMachineHeat(Machine, 500.0);
			}
			if (Round % 2 == 1)
			{
				A.Heat.SetWall(FIntVector(0, 0, 0), EAAAxis::X, A.Brick);  // saved with a change not yet worked out
			}
			FWorld B;
			B.Init(*this, RoomParams(5.0));  // other settings: the save brings its own
			const TArray<uint8> Saved = Save(A.Heat);
			Bytes += Saved.Num();
			++Saves;
			if (!Load(B.Heat, Saved))
			{
				AddError(FString::Printf(TEXT("Seed %d, round %d: a good save was refused"), Seed, Round));
				return false;
			}
			TestTrue(TEXT("The same state"), A.Heat.ComputeStateHash() == B.Heat.ComputeStateHash());
			FString What;
			TestTrue(TEXT("The rooms of what stands"), SameRooms(B.Heat, AnyRegion, What));
			TestEqual(TEXT("As many openings"), B.Heat.NumOpenings(), A.Heat.NumOpenings());
			TestTrue(TEXT("The same save again"), Save(B.Heat) == Saved);
			// Both go on, with the same things built in both.
			FBuilder BuilderB = BuilderA;
			for (int32 Change = 0; Change < 20; ++Change)
			{
				BuilderA.DoOne(A);
				BuilderB.DoOne(B);
				if (Change % 2 == 1)
				{
					A.Heat.Step(0.1f);
					B.Heat.Step(0.1f);
				}
				if (A.Heat.ComputeStateHash() != B.Heat.ComputeStateHash())
				{
					AddError(FString::Printf(TEXT("Seed %d, round %d: the loaded world went another way after %d changes"), Seed, Round, Change + 1));
					return false;
				}
			}
			for (int32 Step = 0; Step < 40; ++Step)
			{
				A.Heat.Step(0.1f);
				B.Heat.Step(0.1f);
			}
			TestTrue(TEXT("...and 40 steps on"), A.Heat.ComputeStateHash() == B.Heat.ComputeStateHash());
			for (int32 Room = 0; Room < A.Heat.NumRooms(); ++Room)
			{
				const FAARoom RoomA = A.Heat.GetRoom(Room);
				const FAARoom RoomB = B.Heat.GetRoom(Room);
				TestTrue(TEXT("The rooms say the same"), RoomA.bAlive == RoomB.bAlive && RoomA.MeanKelvin == RoomB.MeanKelvin && RoomA.WattsFromMachines == RoomB.WattsFromMachines &&
					RoomA.WattsThroughWalls == RoomB.WattsThroughWalls && RoomA.WattsThroughOpenings == RoomB.WattsThroughOpenings && RoomA.OutdoorAir == RoomB.OutdoorAir && RoomA.Openings == RoomB.Openings);
			}
		}
		TestEqual(TEXT("The books"), A.BooksOff(500.0 * 0.0), 0.0, 1.0e-9);
	}
	AddInfo(FString::Printf(TEXT("%d saves of %lld bytes on average"), Saves, Bytes / Saves));

	// Through the save of a whole world, with its settings.
	FAAMaterialTable Materials;
	FAAWallTable Walls;
	FString Error;
	Materials.LoadDefault(Error);
	Walls.LoadDefault(Error);
	FAASimWorld World;
	FAAHeatParams Params = RoomParams(-10.0);
	Params.MixingSeconds = 20.0;
	Params.FloorResistance = 2.0;
	Params.OpeningStrip = 0.25;
	Params.AmbientWakeThreshold = 0.07f;
	TestTrue(TEXT("A world with rooms"), World.Heat.Init(Materials, Params));
	World.Heat.SetWallTypes(Walls);
	World.Heat.AddFoundation(Box(0, 0, -1, 3, 3, 0));
	World.Heat.SetWallsAround(Box(0, 0, 0, 3, 3, 3), Walls.Find(TEXT("brick")));
	World.Heat.AddMachine(Box(1, 1, 0, 2, 2, 1), 1000.0f, FAAMachineThresholds::NoLimits(), World.Heat.GetBodyMaterial(100.0, 1));
	for (int32 Step = 0; Step < 50; ++Step)
	{
		World.Step(0.1f);
	}
	TArray<uint8> Saved;
	TestTrue(TEXT("It saves"), World.Save(Saved));
	FAASimWorld Again;
	TestTrue(TEXT("...and loads"), Again.Load(Saved, Error));
	TestTrue(TEXT("...into the same state"), Again.ComputeStateHash() == World.ComputeStateHash());
	const FAAHeatParams& Is = Again.Heat.GetParams();
	TestTrue(TEXT("...with its settings"), Is.bRooms && Is.TimeScale == 36.0 && Is.MixingSeconds == 20.0 && Is.FloorResistance == 2.0 && Is.OpeningStrip == 0.25 && Is.AmbientWakeThreshold == 0.07f);
	TestTrue(TEXT("...and what its walls hold"), Again.Heat.GetWallTypes()[Walls.Find(TEXT("brick"))].HeatCapacity == Walls[Walls.Find(TEXT("brick"))].HeatCapacity);
	for (int32 Step = 0; Step < 50; ++Step)
	{
		World.Step(0.1f);
		Again.Step(0.1f);
	}
	TestTrue(TEXT("...and they stay together"), Again.ComputeStateHash() == World.ComputeStateHash());
	return true;
}

/**
 * Damaged saves without the checksum in front: cut short at every length, and every byte changed in several ways. Each
 * is refused and leaves an empty world, or loads into one that can go on. Nothing crashes, hangs or becomes no number.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsDamagedSaveTest, "AASim.Rooms.DamagedSaves", AASimTests::Flags)
bool FAARoomsDamagedSaveTest::RunTest(const FString& Parameters)
{
	AddExpectedError(TEXT("Invalid boolean encountered"), EAutomationExpectedErrorFlags::Contains, -1);
	AddExpectedError(TEXT("String is too large"), EAutomationExpectedErrorFlags::Contains, -1);
	AddExpectedError(TEXT("Archive is corrupted"), EAutomationExpectedErrorFlags::Contains, -1);
	FAAHeatParams Params = RoomParams(-20.0);
	Params.bEnableSleeping = true;
	Params.SleepAfterSteps = 4;
	FWorld World;
	if (!World.Init(*this, Params))
	{
		return false;
	}
	SmallPlace(World);
	World.Run(20.0);
	World.Heat.AddMachineHeat(1, 1000.0);
	const TArray<uint8> Good = Save(World.Heat);
	const FAAHeatStats Stats = World.Heat.GetStats();
	AddInfo(FString::Printf(TEXT("%d bytes; %d rooms, %d openings, %lld cells, %lld layers, %d parts awake and %d asleep"), Good.Num(), Stats.NumRooms, Stats.NumOpenings, Stats.NumCells, Stats.NumWallLayers, Stats.NumAwake, Stats.NumAsleep));
	TestTrue(TEXT("Something of it sleeps"), Stats.NumAsleep > 0 && Stats.NumAwake > 0);
	int32 Refused = 0;
	int32 Loaded = 0;
	int32 Bad = 0;
	const auto Try = [&](const TArray<uint8>& Bytes)
	{
		FAAHeatWorld Heat;
		if (!Load(Heat, Bytes))
		{
			++Refused;
			Bad += Heat.IsInitialized() || Heat.GetStats().NumCells != 0 || Heat.NumMachines() != 0 || Heat.NumOpenings() != 0 || Heat.NumRooms() != 0 ? 1 : 0;
			Heat.Step(0.1f);
			return;
		}
		++Loaded;
		if (Heat.CanStep(0.1f))
		{
			Heat.Step(0.1f);
			Heat.Step(0.1f);
		}
		const double Holds = Heat.GetTotalEnergy();
		double Kelvin = 0.0;
		for (int32 Room = 0; Room < Heat.NumRooms(); ++Room)
		{
			Kelvin += Heat.GetRoom(Room).MeanKelvin;
		}
		Bad += FMath::IsFinite(Holds) && Holds >= 0.0 && FMath::IsFinite(Kelvin) && Kelvin >= 0.0 ? 0 : 1;
	};
	Try(Good);
	TestTrue(TEXT("The good one loads"), Loaded == 1 && Refused == 0);
	for (int32 Length = 0; Length < Good.Num(); ++Length)
	{
		Try(TArray<uint8>(Good.GetData(), Length));
	}
	TestEqual(TEXT("Cut short anywhere, it is refused"), Loaded, 1);
	TestEqual(TEXT("...and leaves an empty world"), Bad, 0);
	FRandomStream Random(77);
	const double Start = FPlatformTime::Seconds();
	int32 Done = 0;
	// The settings and the tables come first, as in every world: AASim.Hostile tries those, and a damaged length of a name is slow to refuse.
	FWorld Empty;
	Empty.Init(*this, Params);
	const int32 Tables = Save(Empty.Heat).Num() - 200;
	for (int32 At = 0; At < Good.Num(); ++At)
	{
		for (int32 Way = At < Tables ? 1 : 0; Way < 2; ++Way)
		{
			TArray<uint8> Bytes = Good;
			Bytes[At] = Way == 0 ? Bytes[At] ^ (1 << (At & 7)) : static_cast<uint8>(Random.RandRange(0, 255));
			Try(Bytes);
		}
		Done = At + 1;
		if (FPlatformTime::Seconds() - Start > 60.0)
		{
			break;  // a time cap, for a slow machine
		}
	}
	AddInfo(FString::Printf(TEXT("%d of %d bytes changed, those after the first %d in two ways: %d refused, %d loaded, in %.1f s"), Done, Good.Num(), Tables, Refused, Loaded, FPlatformTime::Seconds() - Start));
	TestEqual(TEXT("No change does harm"), Bad, 0);
	TestTrue(TEXT("Both happen"), Refused > 0 && Loaded > 1);
	return true;
}

/** Numbers that are none, boxes across the whole range, indices that are none, and calls a world of the other kind does not know: refused, and nothing changes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsBadInputTest, "AASim.Rooms.BadInput", AASimTests::Flags)
bool FAARoomsBadInputTest::RunTest(const FString& Parameters)
{
	// Settings.
	FAAMaterialTable Materials;
	FString Error;
	if (!Materials.LoadDefault(Error))
	{
		AddError(Error);
		return false;
	}
	int32 Taken = 0;
	const auto Setting = [&](TFunctionRef<void(FAAHeatParams&, double)> Set, std::initializer_list<double> Values)
	{
		for (const double Value : Values)
		{
			FAAHeatParams Params = RoomParams(-20.0);
			Set(Params, Value);
			FAAHeatWorld Heat;
			Taken += Heat.Init(Materials, Params) ? 1 : 0;
		}
	};
	const double NoNumber = std::numeric_limits<double>::quiet_NaN();
	const double Endless = std::numeric_limits<double>::infinity();
	Setting([](FAAHeatParams& P, double V) { P.TimeScale = V; }, { NoNumber, Endless, -1.0, 1.0e-9, 1.0e9 });
	Setting([](FAAHeatParams& P, double V) { P.AirConductivity = V; }, { NoNumber, Endless, -1.0, 1.0e12 });
	Setting([](FAAHeatParams& P, double V) { P.MixingSeconds = V; }, { NoNumber, Endless, -1.0 });
	Setting([](FAAHeatParams& P, double V) { P.IndoorFilm = V; }, { NoNumber, Endless, -0.1, 1.0e9 });
	Setting([](FAAHeatParams& P, double V) { P.OutdoorFilm = V; }, { NoNumber, Endless, -0.1, 1.0e9 });
	Setting([](FAAHeatParams& P, double V) { P.FloorResistance = V; }, { NoNumber, Endless, -0.1, 1.0e9 });
	Setting([](FAAHeatParams& P, double V) { P.GroundResistance = V; }, { NoNumber, Endless, -0.1, 1.0e9 });
	Setting([](FAAHeatParams& P, double V) { P.DeepGroundTemperature = static_cast<float>(V); }, { NoNumber, Endless, -1.0, 0.0, 1.0e9 });
	Setting([](FAAHeatParams& P, double V) { P.AmbientWakeThreshold = static_cast<float>(V); }, { NoNumber, Endless, -1.0 });
	Setting([](FAAHeatParams& P, double V) { P.RevisionThreshold = static_cast<float>(V); }, { NoNumber, Endless, -1.0 });
	Setting([](FAAHeatParams& P, double V) { P.OpeningDischarge = V; }, { NoNumber, Endless, -1.0, 1.0e9 });
	Setting([](FAAHeatParams& P, double V) { P.OpeningStrip = V; }, { NoNumber, Endless, -1.0, 0.0, 1.0e-6 });
	Setting([](FAAHeatParams& P, double V) { P.RoomExchange = V; }, { NoNumber, Endless, -1.0, 1.0e9 });
	TestEqual(TEXT("Settings out of range are refused"), Taken, 0);

	FWorld World;
	if (!World.Init(*this, RoomParams(-20.0)))
	{
		return false;
	}
	SmallPlace(World);
	World.Run(5.0);
	FAAHeatWorld& Heat = World.Heat;
	const int32 Body = Heat.GetBodyMaterial(100.0, 2);
	const uint64 Hash = Heat.ComputeStateHash();
	const auto Same = [&](const TCHAR* After) { TestTrue(FString::Printf(TEXT("Nothing changed: %s"), After), Heat.ComputeStateHash() == Hash); };
	const FAACellBox Everything(FIntVector(MIN_int32, MIN_int32, MIN_int32), FIntVector(MAX_int32, MAX_int32, MAX_int32));
	const FAACellBox Boxes[] = {
		FAACellBox(), Box(3, 0, 0, 1, 1, 1), Everything, Box(0, 0, 0, 1025, 1024, 1), Box(MAX_int32 - 1, 0, 0, MAX_int32, 1, 1), Box(MIN_int32, 0, 0, MIN_int32 + 1, 1, 1),
		Box(0, 0, 600000, 1, 1, 600001), Box(-600000, 0, 0, -599999, 1, 1), Box(0, 0, 0, MAX_int32, 1, 1),
	};
	double Sum = 0.0;
	for (const FAACellBox& Absurd : Boxes)
	{
		for (const EAAAxis Axis : { EAAAxis::X, EAAAxis::Y, EAAAxis::Z })
		{
			Sum += Heat.SetWalls(Absurd, Axis, World.Brick);
			FAAOpening Opening = FAAOpening::OnFaces(Absurd, Axis, World.Brick, true);
			Opening.Area = 1.0;
			Opening.Height = 1.0;
			Opening.Middle = 1.0;
			Sum += Heat.AddOpening(Opening) + 1;
		}
		Sum += Heat.AddFoundation(Absurd);
		Sum += Heat.SetWallsAround(Absurd, World.Brick);
		Sum += Heat.AddMachine(Absurd, 100.0f, FAAMachineThresholds::NoLimits(), Body) + 1;
	}
	TestEqual(TEXT("Absurd boxes build nothing"), Sum, 0.0);
	Same(TEXT("absurd boxes"));
	// Boxes that are only asked about may be of any size, and are answered at once.
	TestTrue(TEXT("Questions about the whole range"), FMath::IsFinite(Heat.GetMeanTemperature(Everything)) && Heat.GetHeatCapacity(Everything) > 0.0 && Heat.GetLumpTemperature(Everything) > 200.0);
	TArray<float> Slice;
	Heat.CopySlice(0, MIN_int32, MIN_int32, MAX_int32, MAX_int32, Slice);
	TestEqual(TEXT("A slice across the whole range is empty"), Slice.Num(), 0);
	TArray<FIntVector> Way;
	float Kelvin = 7.0f;
	const float Outdoors = Heat.GetParams().AmbientTemperature;
	for (const FIntVector& Cell : { FIntVector(MAX_int32, MAX_int32, MAX_int32), FIntVector(MIN_int32, MIN_int32, MIN_int32), FIntVector(MAX_int32, 0, MIN_int32), FIntVector(0, 0, MIN_int32), FIntVector(524288, 0, 0) })
	{
		TestTrue(TEXT("Far away it is outdoors"), Heat.GetRoomAt(Cell) == -1 && Heat.GetTemperature(Cell) == Outdoors && Heat.GetEnergy(Cell) == 0.0 && Heat.GetMaterial(Cell) == 0 && !Heat.IsFoundation(Cell) && !Heat.HasChunkAt(Cell));
		TestTrue(TEXT("...without walls"), Heat.GetWall(Cell, EAAAxis::X) == -1 && Heat.GetWall(Cell, EAAAxis::Z) == -1 && !Heat.GetWallFaceTemperature(Cell, EAAAxis::Z, true, Kelvin) && !Heat.GetWallFaceTemperature(Cell, EAAAxis::X, false, Kelvin));
		TestEqual(TEXT("...and conducts nothing"), Heat.GetFaceConductance(Cell, EAAAxis::Y), 0.0);
		TestFalse(TEXT("...and there is no way from it"), Heat.FindWayOut(Cell, Way));
		Heat.GetChunkRevision(Cell);
		TArray<float> Copy;
		Copy.SetNumZeroed(FAAHeatWorld::CellsPerChunk);
		TestTrue(TEXT("...but it can be copied"), Heat.CopyChunk(Cell, Copy) && Copy[0] == Outdoors && Copy.Last() == Outdoors);
		double Lot = 1000.0;
		TestEqual(TEXT("...and no lot lies there"), Heat.ExchangeWithCell(Cell, NotANumber, Lot, 1.0, 1.0), 0.0);
	}
	TestEqual(TEXT("A temperature that is none is not written"), Kelvin, 7.0f);
	Same(TEXT("questions"));

	const FAACellBox Air = Box(0, 0, 0, 3, 3, 2);
	const EAAAxis NoAxis = static_cast<EAAAxis>(7);
	Sum = 0.0;
	for (const int32 Type : { -1, 4, 99, MAX_int32, MIN_int32 })
	{
		Sum += Heat.SetWalls(Air, EAAAxis::X, Type) + Heat.SetWallsAround(Air, Type);
		Sum += Heat.AddOpening(FAAOpening::OnFaces(Box(12, 0, 0, 13, 1, 1), EAAAxis::X, Type)) + 1;
	}
	Sum += Heat.SetWalls(Air, NoAxis, World.Brick) + Heat.ClearWalls(Air, NoAxis);
	Sum += Heat.GetWall(FIntVector(0, 0, 0), NoAxis) + 1;
	Sum += Heat.GetFaceConductance(FIntVector(0, 0, 0), NoAxis) + (Heat.GetWallFaceTemperature(FIntVector(0, 0, 0), NoAxis, false, Kelvin) ? 1 : 0);
	TestEqual(TEXT("Kinds of wall and axes that are none"), Sum, 0.0);
	Heat.SetWallTemperature(Air, NoAxis, 300.0f);
	for (const float Bad : { NotANumber, Infinity, -Infinity, -1.0f, 1.0e9f })
	{
		Heat.SetWallTemperature(Air, EAAAxis::X, Bad);
		Heat.SetTemperature(Air, Bad);
		Heat.SetDeepGroundTemperature(Bad);
		Heat.SetAmbientTemperature(Bad);
		Heat.SetMachineWatts(1, Bad);
		Heat.Step(Bad == 1.0e9f ? 1.0e9f : Bad);
		const double Joules = static_cast<double>(Bad) * 1.0e30;
		TestEqual(TEXT("No heat from numbers that are none"), Heat.AddHeat(Air, Joules) + Heat.AddHeatAsLump(Air, Joules) + Heat.AddMachineHeat(1, Joules) + Heat.AddHeat(FAACellBox(), 1.0), 0.0);
		FAAOpening Opening = FAAOpening::OnFaces(Box(12, 0, 0, 13, 1, 1), EAAAxis::X, World.Brick);
		Opening.Area = Bad;
		TestEqual(TEXT("An opening with an absurd area"), Heat.AddOpening(Opening), -1);
		Opening.Area = 1.0;
		Opening.Height = Bad;
		TestEqual(TEXT("...height"), Heat.AddOpening(Opening), -1);
		Opening.Height = 1.0;
		Opening.Middle = Bad == -1.0f ? -1.0e9 : static_cast<double>(Bad);
		TestEqual(TEXT("...middle"), Heat.AddOpening(Opening), -1);
	}
	Same(TEXT("numbers that are none"));

	// Openings.
	FAAOpening Thick = FAAOpening::OnFaces(Box(12, 0, 0, 14, 1, 1), EAAAxis::X, World.Brick);
	TestEqual(TEXT("An opening two cells thick"), Heat.AddOpening(Thick), -1);
	TestEqual(TEXT("One on the faces of another"), Heat.AddOpening(FAAOpening::OnFaces(Box(-1, 0, 1, 2, 1, 2), EAAAxis::Y, World.Brick)), -1);
	TestEqual(TEXT("One on an axis that is none"), Heat.AddOpening(FAAOpening::OnFaces(Box(12, 0, 0, 13, 1, 1), NoAxis, World.Brick)), -1);
	for (const int32 Index : { -1, 2, 17, 1000000, MAX_int32, MIN_int32 })  // 2: removed
	{
		Heat.SetOpeningOpen(Index, false);
		Heat.RemoveOpening(Index);
		TestFalse(TEXT("An opening that is none"), Heat.GetOpening(Index).bAlive);
	}
	for (const int32 Index : { -1, 2, 1000000, MAX_int32, MIN_int32 })
	{
		TestFalse(TEXT("A room that is none"), Heat.GetRoom(Index).bAlive);
	}
	Same(TEXT("openings and rooms that are none"));

	// Machines and their bodies.
	Sum = 0.0;
	for (const double Mass : { NoNumber, Endless, -Endless, 0.0, -5.0, 1.0e300, 1.0e-300 })
	{
		Sum += Heat.GetBodyMaterial(Mass, 1) + 1;
	}
	Sum += Heat.GetBodyMaterial(100.0, 0) + 1 + Heat.GetBodyMaterial(100.0, -1) + 1 + Heat.GetBodyMaterial(100.0, MAX_int64) + 1;
	const FAAMachineThresholds Never = FAAMachineThresholds::NoLimits();
	Sum += Heat.AddMachine(Box(20, 0, 0, 21, 1, 1), 1.0f, Never) + 1;            // no body
	Sum += Heat.AddMachine(Box(20, 0, 0, 21, 1, 1), 1.0f, Never, 0) + 1;         // one of air
	Sum += Heat.AddMachine(Box(20, 0, 0, 21, 1, 1), 1.0f, Never, 9999) + 1;
	Sum += Heat.AddMachine(Box(0, 0, -1, 1, 1, 0), 1.0f, Never, Body) + 1;       // in a foundation
	Sum += Heat.AddMachine(Box(-1, 0, 1, 0, 1, 2), 1.0f, Never, Body) + 1;       // in another machine
	Sum += Heat.AddMachine(Box(20, 0, 0, 21, 1, 1), NotANumber, Never, Body) + 1;
	Sum += Heat.AddMachine(Box(20, 0, 0, 21, 1, 1), 1.0f, NotANumber, 1.0f, 1.0f, Body) + 1;
	TestEqual(TEXT("Machines that cannot be"), Sum, 0.0);
	TestEqual(TEXT("No foundation inside a machine"), Heat.AddFoundation(Box(-1, 0, 0, 1, 1, 1)), 0);
	for (const int32 Index : { -1, 0, 50, MAX_int32, MIN_int32 })  // 0: removed
	{
		TestFalse(TEXT("A machine that is none"), Heat.RemoveMachine(Index));
		Heat.SetMachineWatts(Index, 5.0f);
		Heat.SetMachineEnabled(Index, false);
		TestFalse(TEXT("...has no cold band"), Heat.SetMachineColdBand(Index, 1.0f, 0.5f, 0.1f));
		TestEqual(TEXT("...and takes no heat"), Heat.AddMachineHeat(Index, 5.0), 0.0);
	}
	Same(TEXT("machines that are none"));

	// Ways that are none.
	FIntVector Gap(5, 5, 5);
	EAAAxis GapAxis = EAAAxis::Y;
	const TArray<FIntVector> Ways[] = {
		{}, { FIntVector(0, 0, 0) }, { FIntVector(0, 0, 0), FIntVector(5, 0, 0) }, { FIntVector(MAX_int32, 0, 0), FIntVector(MIN_int32, 0, 0) },
		{ FIntVector(0, 0, 0), FIntVector(0, 0, 0) }, { FIntVector(0, 0, 0), FIntVector(0, 0, -1) },
	};
	for (const TArray<FIntVector>& One : Ways)
	{
		TestFalse(TEXT("No gap in what is no way"), Heat.FindGap(One, Gap, GapAxis));
	}
	TestTrue(TEXT("...and nothing is written"), Gap == FIntVector(5, 5, 5) && GapAxis == EAAAxis::Y);
	TArray<float> Short;
	Short.SetNumZeroed(100);
	TestFalse(TEXT("A copy into too little room"), Heat.CopyChunk(FIntVector(0, 0, 0), Short));
	TestEqual(TEXT("...writes nothing"), Short[0], 0.0f);
	// More kinds of wall than there may be, or fewer than stand.
	FAAWallTable None;
	TestFalse(TEXT("A table without the walls that stand"), Heat.SetWallTypes(None));
	Same(TEXT("ways, copies and tables"));

	// The table of materials can fill up.
	int32 Last = 0;
	for (int32 Index = 0; Index < 100; ++Index)
	{
		Last = Heat.GetBodyMaterial(200.0 + Index, 2);
	}
	TestEqual(TEXT("No more bodies than there is room for in the table"), Last, -1);
	TestTrue(TEXT("...and those it has are found again"), Heat.GetBodyMaterial(200.0, 2) > 0 && Heat.GetBodyMaterial(100.0, 2) == Body);
	World.Run(2.0);
	TestEqual(TEXT("The world is well"), World.BooksOff(), 0.0, 1.0e-9);

	// A world without rooms knows none of it.
	FAAHeatWorld Old;
	FAAHeatParams Plain;
	FAAWallTable Walls;
	Walls.LoadDefault(Error);
	TestTrue(TEXT("A world without rooms"), Old.Init(Materials, Plain) && Old.SetWallTypes(Walls));
	Old.EnsureChunks(Box(0, 0, 0, 16, 16, 16));
	Old.SetWallsAround(Box(2, 2, 2, 6, 6, 6), 0);
	const uint64 OldHash = Old.ComputeStateHash();
	TestTrue(TEXT("...has no foundations, openings and rooms"), Old.AddFoundation(Box(0, 0, 0, 1, 1, 1)) == 0 && Old.RemoveFoundation(Box(0, 0, 0, 1, 1, 1)) == 0 && !Old.IsFoundation(FIntVector(0, 0, 0)) &&
		Old.AddOpening(FAAOpening::OnFaces(Box(2, 3, 3, 3, 4, 4), EAAAxis::X, 0, true)) == -1 && Old.NumOpenings() == 0 && !Old.GetOpening(0).bAlive && Old.NumRooms() == 0 && Old.GetRoomAt(FIntVector(3, 3, 3)) == -1 && !Old.GetRoom(0).bAlive);
	Old.SetOpeningOpen(0, true);
	Old.RemoveOpening(0);
	Old.SetWallTemperature(Box(2, 2, 2, 3, 6, 6), EAAAxis::X, 300.0f);
	TestTrue(TEXT("...no ways out and no wall surfaces"), !Old.FindWayOut(FIntVector(3, 3, 3), Way) && !Old.FindGap(Way, Gap, GapAxis) && !Old.GetWallFaceTemperature(FIntVector(2, 3, 3), EAAAxis::X, false, Kelvin));
	TestTrue(TEXT("...and is as it was"), Old.ComputeStateHash() == OldHash);

	// And one that was never set up.
	FAAHeatWorld Nothing;
	Nothing.Step(0.1f);
	Nothing.SetDeepGroundTemperature(200.0f);
	TestTrue(TEXT("A world that was never set up answers all of it"), Nothing.AddFoundation(Box(0, 0, 0, 1, 1, 1)) == 0 && Nothing.GetRoomAt(FIntVector(0, 0, 0)) == -1 && Nothing.GetBodyMaterial(100.0, 1) == -1 && Nothing.NumRooms() == 0 && !Nothing.HasRooms());
	return true;
}

/**
 * How long it takes, as far as a test among others can tell: the best of several. The spec: 12 huts of 8 x 12 x 4 m with five
 * machines each in at most 1 ms a step, and what one piece changes worked out in at most 2 ms. The limits here
 * are wide, for a busy machine; the numbers are in the report.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsSpeedTest, "AASim.Rooms.Speed", AASimTests::Flags)
bool FAARoomsSpeedTest::RunTest(const FString& Parameters)
{
#if defined(__SANITIZE_ADDRESS__) || USING_ADDRESS_SANITISER
	constexpr double Slower = 10.0;  // a build that checks every access (build.ps1 -Asan)
#else
	constexpr double Slower = 1.0;
#endif
	FAAHeatParams Params = RoomParams(-15.0);
	Params.bParallel = true;
	Params.bEnableSleeping = true;
	FWorld World;
	if (!World.Init(*this, Params))
	{
		return false;
	}
	for (int32 Hut = 0; Hut < 12; ++Hut)
	{
		FirstHut(World, FIntVector(12 * (Hut % 4), 16 * (Hut / 4), 1), Hut % 2 == 0);
	}
	World.Heat.Step(0.1f);
	const FAAHeatStats Stats = World.Heat.GetStats();
	const auto Best = [](int32 Times, TFunctionRef<void()> Do)
	{
		double Least = 1.0e9;
		for (int32 Time = 0; Time < Times; ++Time)
		{
			const double Start = FPlatformTime::Seconds();
			Do();
			Least = FMath::Min(Least, FPlatformTime::Seconds() - Start);
		}
		return Least * 1000.0;
	};
	double Clock = 0.0;
	const double Step = Best(20, [&]
	{
		for (int32 Index = 0; Index < 50; ++Index)
		{
			World.Heat.SetAmbientTemperature(static_cast<float>(258.15 + 3.0 * std::sin(Clock += 0.0002)));
			World.Heat.Step(0.1f);
		}
	}) / 50.0;
	const FAAHeatStats After = World.Heat.GetStats();
	AddInfo(FString::Printf(TEXT("12 huts, %d machines, %lld cells, %lld layers of wall, %d awake: %.3f ms a step (%lld bytes)"), After.NumMachines, After.NumCells, After.NumWallLayers, After.NumAwake, Step, After.AllocatedBytes));
	TestEqual(TEXT("None of it sleeps while the outdoor temperature moves"), After.NumAwake, 12);
	World.Heat.SetParallel(false);
	const double Alone = Best(20, [&]
	{
		for (int32 Index = 0; Index < 50; ++Index)
		{
			World.Heat.Step(0.1f);
		}
	}) / 50.0;
	AddInfo(FString::Printf(TEXT("...on one thread: %.3f ms"), Alone));

	// One piece at a time, and the rooms, the openings and all that is stepped brought up to date.
	const FIntVector Inside(5, 5, 2);
	const auto Change = [&](const TCHAR* What, TFunctionRef<void()> Do, TFunctionRef<void()> Undo)
	{
		double Forth = 1.0e9;
		double Back = 1.0e9;
		for (int32 Time = 0; Time < 20; ++Time)
		{
			Forth = FMath::Min(Forth, Best(1, [&] { Do(); World.Heat.GetRoomAt(Inside); }));
			Back = FMath::Min(Back, Best(1, [&] { Undo(); World.Heat.GetRoomAt(Inside); }));
		}
		AddInfo(FString::Printf(TEXT("%s: %.3f ms, and back: %.3f ms"), What, Forth, Back));
		TestTrue(FString::Printf(TEXT("%s: in good time (%.3f and %.3f ms)"), What, Forth, Back), Forth < 10.0 * Slower && Back < 10.0 * Slower);
	};
	Change(TEXT("A piece of roof taken out"), [&] { World.Heat.ClearWall(FIntVector(2, 5, 5), EAAAxis::Z); }, [&] { World.Heat.SetWall(FIntVector(2, 5, 5), EAAAxis::Z, World.Timber); });
	Change(TEXT("A piece of foundation taken out"), [&] { World.Heat.RemoveFoundation(CellBox(FIntVector(2, 5, 0))); }, [&] { World.Heat.AddFoundation(CellBox(FIntVector(2, 5, 0))); });
	Change(TEXT("A wall changed for one of brick"), [&] { World.Heat.SetWall(FIntVector(0, 3, 2), EAAAxis::X, World.Brick); }, [&] { World.Heat.SetWall(FIntVector(0, 3, 2), EAAAxis::X, World.Timber); });
	int32 Machine = -1;
	Change(TEXT("A machine set down"), [&] { Machine = World.Machine(Box(3, 6, 1, 5, 8, 3), 100.0, 300.0); }, [&] { World.Heat.RemoveMachine(Machine); });
	Change(TEXT("A door opened"), [&] { World.Heat.SetOpeningOpen(2, true); }, [&] { World.Heat.SetOpeningOpen(2, false); });
	Change(TEXT("A wall in the open"), [&] { World.Heat.SetWall(FIntVector(10, 3, 2), EAAAxis::X, World.Brick); }, [&] { World.Heat.ClearWall(FIntVector(10, 3, 2), EAAAxis::X); });
	World.Heat.ClearWall(FIntVector(7, 11, 5), EAAAxis::Z);
	TArray<FIntVector> Way;
	World.Heat.FindWayOut(Inside, Way);
	const double Out = Best(20, [&] { World.Heat.FindWayOut(Inside, Way); });
	AddInfo(FString::Printf(TEXT("The way out of a hut with a hole in the far corner of its roof, %d cells: %.3f ms"), Way.Num(), Out));
	TestTrue(TEXT("A step takes less than 3 ms, on one thread or more"), Step < 3.0 * Slower && Alone < 3.0 * Slower);

	// The same huts on one platform: all of it passes heat to all of it, so it is one part and put together as one.
	World.Heat.SetWall(FIntVector(7, 11, 5), EAAAxis::Z, World.Timber);
	World.Heat.AddFoundation(Box(-4, -4, 0, 60, 60, 1));
	TestEqual(TEXT("On one platform all of it is one part"), World.Heat.GetStats().NumAwake + World.Heat.GetStats().NumAsleep, 1);
	const double Platform = Best(20, [&]
	{
		for (int32 Index = 0; Index < 50; ++Index)
		{
			World.Heat.Step(0.1f);
		}
	}) / 50.0;
	AddInfo(FString::Printf(TEXT("On one platform of 64 x 64 m: %.3f ms a step"), Platform));
	Change(TEXT("...a piece of roof taken out"), [&] { World.Heat.ClearWall(FIntVector(2, 5, 5), EAAAxis::Z); }, [&] { World.Heat.SetWall(FIntVector(2, 5, 5), EAAAxis::Z, World.Timber); });
	Change(TEXT("...a machine set down"), [&] { Machine = World.Machine(Box(3, 6, 1, 5, 8, 3), 100.0, 300.0); }, [&] { World.Heat.RemoveMachine(Machine); });
	Change(TEXT("...a wall in the open"), [&] { World.Heat.SetWall(FIntVector(10, 3, 2), EAAAxis::X, World.Brick); }, [&] { World.Heat.ClearWall(FIntVector(10, 3, 2), EAAAxis::X); });
	Change(TEXT("...a wall on the platform"), [&] { World.Heat.SetWall(FIntVector(10, 3, 1), EAAAxis::X, World.Brick); }, [&] { World.Heat.ClearWall(FIntVector(10, 3, 1), EAAAxis::X); });
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
