#include "AASimRoomTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, A8. After a change, what it touched is put together again and all else is left as it was. These
// tests hold that against a world in which everything is new: the one its save makes.

using namespace AASimRoomTests;

namespace
{
	/** Whether a world goes on bit for bit as the one that is loaded from its save. */
	bool GoesOnLikeItsSave(FAutomationTestBase& Test, FAAHeatWorld& Heat, int32 Steps)
	{
		FWorld Loaded;
		if (!Loaded.Init(Test, RoomParams(0.0)) || !Load(Loaded.Heat, Save(Heat)))
		{
			return false;
		}
		bool bSame = Loaded.Heat.ComputeStateHash() == Heat.ComputeStateHash();
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			Heat.Step(0.1f);
			Loaded.Heat.Step(0.1f);
			bSame &= Loaded.Heat.ComputeStateHash() == Heat.ComputeStateHash();
		}
		return bSame;
	}
}

/**
 * Where air passes no heat, a cellar with planks for a ceiling, and a foundation on the planks at one end. The piece
 * that makes it a room, or opens it again, is far from there. The foundation and its planks have to learn of it all
 * the same: over a room a foundation no longer stands on the ground. (Once they did not, and the next change near
 * them crashed.)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsStillAirTest, "AASim.Rooms.StillAir", AASimTests::Flags)
bool FAARoomsStillAirTest::RunTest(const FString& Parameters)
{
	FAAHeatParams Params = RoomParams(-20.0);
	Params.AirConductivity = 0.0;
	FWorld World;
	if (!World.Init(*this, Params))
	{
		return false;
	}
	FAAHeatWorld& Heat = World.Heat;
	const FIntVector Inside(1, 1, 1);
	const FIntVector Hole(10, 1, 1);
	Heat.AddFoundation(Box(0, 0, 3, 3, 3, 4));
	Heat.SetWallsAround(Box(0, 0, 0, 10, 3, 3), World.Timber);
	Heat.ClearWall(Hole, EAAAxis::X);
	const auto GroundGives = [&]  // J in 2 s
	{
		const double Before = Heat.GetBooks().ToGround;
		World.Run(2.0);
		return Before - Heat.GetBooks().ToGround;
	};
	// By hand: 9 m2 of foundation as cold as outdoors, 8 K below the ground, behind half a cell of it and the ground itself.
	const FAAMaterialTable& Materials = Heat.GetMaterials();
	const double ByHand = 2.0 * 9.0 * 8.0 / (0.5 / Materials[Materials.Find(TEXT("concrete"))].Conductivity + Params.GroundResistance);
	for (int32 Round = 0; Round < 2; ++Round)
	{
		TestEqual(TEXT("With a hole it is no room"), Heat.GetRoomAt(Inside), -1);
		TestEqual(TEXT("...the foundation stands on the ground"), GroundGives(), ByHand, 0.01 * ByHand);
		TestTrue(TEXT("...and all goes on like its save"), GoesOnLikeItsSave(*this, Heat, 10));
		Heat.SetWall(Hole, EAAAxis::X, World.Timber);
		TestEqual(TEXT("Closed at the far end it is one"), Heat.GetRoomAt(Inside), 0);
		TestEqual(TEXT("...the foundation is its ceiling"), GroundGives(), 0.0);
		TestTrue(TEXT("...and all goes on like its save"), GoesOnLikeItsSave(*this, Heat, 10));
		Heat.SetWall(FIntVector(1, 1, 6 + Round), EAAAxis::Z, World.Timber);
		TestTrue(TEXT("...also after a wall that stands by itself nearby"), GoesOnLikeItsSave(*this, Heat, 10));
		Heat.ClearWall(Hole, EAAAxis::X);
	}
	TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-9);
	return true;
}

/**
 * The material of a body that is asked for and then not built, because the machine does not fit there, changes
 * nothing of how the world is stepped.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsBodyNotBuiltTest, "AASim.Rooms.BodyNotBuilt", AASimTests::Flags)
bool FAARoomsBodyNotBuiltTest::RunTest(const FString& Parameters)
{
	FWorld World;
	if (!World.Init(*this, RoomParams(-20.0)))
	{
		return false;
	}
	World.Hut(FIntVector(0, 0, 0), 4, 4, 3, World.Steel);
	const double Longest = World.Heat.GetMaxStableDt();
	TestEqual(TEXT("The machine does not fit into the wall"), World.Machine(Box(3, 1, -1, 5, 2, 1), 1000.0, 123.0), -1);
	TestEqual(TEXT("The longest stable step is what it was"), World.Heat.GetMaxStableDt(), Longest);
	return true;
}

/**
 * Building and tearing down at random in unusual settings, with walls of every sort: air that passes no heat, films or
 * floors that are no obstacle, walls that hold or pass none, small cells. After every few changes the world must go on
 * like its save.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsChangedLikeNewTest, "AASim.Rooms.ChangedLikeNew", AASimTests::Flags)
bool FAARoomsChangedLikeNewTest::RunTest(const FString& Parameters)
{
	const FAACellBox Region = Box(-7, -6, -3, 8, 7, 6);
	int32 Checks = 0;
	for (int32 Setting = 0; Setting < 7; ++Setting)
	{
		FAAHeatParams Params = RoomParams(-20.0, -12.0, Setting == 6 ? 0.5f : 1.0f);
		Params.AirConductivity = Setting == 1 || Setting == 2 ? 0.0 : Params.AirConductivity;
		Params.IndoorFilm = Setting == 2 || Setting == 3 ? 0.0 : Params.IndoorFilm;
		Params.OutdoorFilm = Setting == 2 || Setting == 3 ? 0.0 : Params.OutdoorFilm;
		Params.FloorResistance = Setting == 4 ? 0.0 : Params.FloorResistance;
		Params.GroundResistance = Setting == 4 ? 0.0 : Params.GroundResistance;
		Params.MixingSeconds = Setting == 5 ? 0.0 : Params.MixingSeconds;
		FWorld World;
		if (!World.Init(*this, Params))
		{
			return false;
		}
		FAAWallTable Walls = World.Heat.GetWallTypes();
		FAAWallType Bare;
		Bare.Name = TEXT("holds_no_heat");
		Bare.Thickness = 0.02;
		Bare.Conductivity = 0.4;
		Walls.Add(Bare);
		FAAWallType Shut;
		Shut.Name = TEXT("passes_no_heat");
		Shut.Thickness = 0.3;
		Shut.Conductivity = 0.0;
		Shut.HeatCapacity = 9000.0;
		Walls.Add(Shut);
		TestTrue(TEXT("Two more walls"), World.Heat.SetWallTypes(Walls));
		FBuilder Builder(40 + Setting, Region);
		for (int32 Change = 0; Change < 160; ++Change)
		{
			Builder.DoOne(World);
			if (Change % 2 == 1)
			{
				World.Heat.Step(0.1f);
			}
			if (Change % 8 == 7)
			{
				++Checks;
				if (!GoesOnLikeItsSave(*this, World.Heat, 4))
				{
					AddError(FString::Printf(TEXT("Setting %d, change %d: not like its save"), Setting, Change));
					return false;
				}
			}
		}
		TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-9);
	}
	AddInfo(FString::Printf(TEXT("%d worlds held against their saves"), Checks));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
