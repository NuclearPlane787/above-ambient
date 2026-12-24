#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAGameSettings.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAPieceYard.h"
#include "AATimeOfDaySubsystem.h"
#include "HAL/PlatformTime.h"

namespace
{
	/** A hut of 8 x 8 m with a stove: corner (-4, -4, 0), air inside from -4 to 4. */
	const FIntVector HeatTestHutOrigin(-4, -4, 0);
	const FAAGridBox HeatTestHutInside(FIntVector(-4, -4, 0), FIntVector(4, 4, 4));

	struct FHutRun
	{
		double StartInside = 0.0;
		double EndInside = 0.0;
		double EndOutside = 0.0;
		double Ambient = 0.0;
		double StoveCelsius = 0.0;
		FString Profile;  // air temperatures along the line from the door (west) to the east wall, at head height
		bool bStoveRunning = false;
		int32 Steps = 0;
		double MeanStepMs = 0.0;
	};

	/** A new world with the hut and its stove, ten sim minutes, ambient held where the game starts. */
	bool RunHut(FAutomationTestBase& Test, bool bDoorOpen, FHutRun& Out)
	{
		AATests::FTestWorld World(false);
		UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
		UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
		UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
		if (!Test.TestNotNull(TEXT("Build subsystem"), Build) || !Test.TestNotNull(TEXT("Heat bridge"), Heat)
			|| !Test.TestNotNull(TEXT("Clock"), Clock) || !Test.TestTrue(TEXT("The heat bridge is ready"), Heat->IsReady()))
		{
			return false;
		}
		Build->SetVisualsEnabled(false);
		Test.TestEqual(TEXT("Hut pieces placed"), FAAPieceYard::PlaceStoveHut(*Build, HeatTestHutOrigin), FAAPieceYard::StoveHutPieces);

		const FAAPiece* Door = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; });
		const FAAPiece* Stove = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Stove; });
		if (!Test.TestNotNull(TEXT("Door"), Door) || !Test.TestNotNull(TEXT("Stove"), Stove))
		{
			return false;
		}
		const int32 StoveId = Stove->Id;
		Build->SetDoorOpen(Door->Id, bDoorOpen);

		Out.Ambient = Heat->GetAmbientCelsius();
		Out.StartInside = Heat->GetMeanAirCelsius(HeatTestHutInside);
		// Ten sim minutes: 6,000 steps of 0.1 s. Caps: 6,000 steps, 120 s.
		Out.Steps = Heat->AdvanceSim(600.0, /*bAdvanceClock*/ false, 6000, 120.0);
		Out.EndInside = Heat->GetMeanAirCelsius(HeatTestHutInside);
		// Open air 20 m east of the hut, at head height.
		Out.EndOutside = Heat->GetMeanAirCelsius(FAAGridBox(FIntVector(24, -3, 0), FIntVector(30, 3, 4)));
		FAAMachineView View;
		Heat->GetMachineView(StoveId, View);
		Out.StoveCelsius = View.BodyCelsius;
		Out.bStoveRunning = View.Work == EAAWork::Working && View.FireKilowatts > 0.0;
		Out.MeanStepMs = Heat->GetStats().MeanStepMs;
		for (int32 X = -6; X <= 5; ++X)
		{
			Out.Profile += FString::Printf(TEXT("%s%.1f"), X == -6 ? TEXT("") : TEXT(" "), Heat->GetCellCelsius(FIntVector(X, 1, 1)));
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatHutWarmsTest, "AboveAmbient.Heat.HutWarmsAndOpenDoorWarmsLess", AATests::Flags)
bool FAAHeatHutWarmsTest::RunTest(const FString& Parameters)
{
	FHutRun Closed;
	FHutRun Open;
	if (!RunHut(*this, false, Closed) || !RunHut(*this, true, Open))
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("Door closed: inside %.2f C -> %.2f C after 10 sim minutes (ambient %.2f C, outside air %.2f C, stove %.1f C, %d steps, %.3f ms/step)"),
		Closed.StartInside, Closed.EndInside, Closed.Ambient, Closed.EndOutside, Closed.StoveCelsius, Closed.Steps, Closed.MeanStepMs));
	AddInfo(FString::Printf(TEXT("Door open:   inside %.2f C -> %.2f C after 10 sim minutes (ambient %.2f C, outside air %.2f C, stove %.1f C, %d steps, %.3f ms/step)"),
		Open.StartInside, Open.EndInside, Open.Ambient, Open.EndOutside, Open.StoveCelsius, Open.Steps, Open.MeanStepMs));
	AddInfo(FString::Printf(TEXT("Profile, door closed, x = -6 to 5 at y = 1, z = 1 (walls at -4 and 4): %s"), *Closed.Profile));
	AddInfo(FString::Printf(TEXT("Profile, door open,   x = -6 to 5 at y = 1, z = 1 (walls at -4 and 4): %s"), *Open.Profile));
	AddInfo(FString::Printf(TEXT("The open door costs %.2f K of the %.2f K the closed hut gained"),
		Closed.EndInside - Open.EndInside, Closed.EndInside - Closed.StartInside));

	TestEqual(TEXT("Steps in ten sim minutes"), Closed.Steps, 6000);
	TestEqual(TEXT("The hut starts at ambient"), Closed.StartInside, Closed.Ambient, 0.01);
	TestTrue(TEXT("The stove runs"), Closed.bStoveRunning && Open.bStoveRunning);

	// A closed hut with a stove warms inside over ten sim minutes: by at least 5 K.
	TestTrue(TEXT("The closed hut warms by at least 5 K"), Closed.EndInside - Closed.StartInside >= 5.0);
	// Outdoors it is as cold as the clock says, whatever burns in the hut.
	TestEqual(TEXT("The outside air is at the clock's temperature"), Closed.EndOutside, Closed.Ambient, 1.0e-3);
	// The same hut with its door open warms too, but less: by at least 0.25 K less.
	TestTrue(TEXT("The open hut still warms"), Open.EndInside - Open.StartInside > 1.0);
	TestTrue(TEXT("The open hut warms at least 0.25 K less than the closed one"), Closed.EndInside - Open.EndInside >= 0.25);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatMappingTest, "AboveAmbient.Heat.PiecesMapToSimCells", AATests::Flags)
bool FAAHeatMappingTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build) || !TestNotNull(TEXT("Heat bridge"), Heat) || !TestTrue(TEXT("Ready"), Heat->IsReady()))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);

	// The box: 128 x 128 x 32 cells of 1 m, two layers of ground, and the build area inside it.
	const FAAGridBox Box = UAAHeatBridgeSubsystem::GetSimBox();
	TestEqual(TEXT("Sim box, lowest corner"), Box.Min, FIntVector(-64, -64, -2));
	TestEqual(TEXT("Sim box, highest corner"), Box.Max, FIntVector(64, 64, 30));
	TestTrue(TEXT("The build area is inside the sim box"), Box.Contains(UAABuildSubsystem::GetBuildArea()));
	TestEqual(TEXT("Nothing is simulated where nothing stands"), Heat->GetStats().Chunks, 0);
	TestEqual(TEXT("Step length"), Heat->GetStepSeconds(), 0.1, 1.0e-9);

	auto Face = [Heat](int32 X, int32 Y, int32 Z, uint8 Axis) { return Heat->GetWallTypeName(FIntVector(X, Y, Z), Axis); };
	auto IsAir = [Heat](int32 X, int32 Y, int32 Z) { return Heat->IsAirCell(FIntVector(X, Y, Z)); };
	auto InRoom = [Heat](int32 X, int32 Y, int32 Z)
	{
		FAARoomView View;
		return Heat->GetRoomView(AABuild::GridToWorld(FVector(X + 0.5, Y + 0.5, Z + 0.5)), View) && View.Kind == FAARoomView::EKind::Room;
	};
	const FString None;
	const FString Timber(TEXT("timber_plank"));

	TestTrue(TEXT("Air above the ground"), IsAir(20, 20, 0));
	TestTrue(TEXT("Air at the top of the box"), IsAir(-64, 63, 29));
	TestFalse(TEXT("The ground is no air"), IsAir(20, 20, -1));
	TestEqual(TEXT("Everything starts at ambient"), Heat->GetCellCelsius(FIntVector(20, 20, 0)), Clock->GetAmbientCelsius(), 0.01);

	TestEqual(TEXT("Hut pieces"), FAAPieceYard::PlaceStoveHut(*Build, HeatTestHutOrigin), FAAPieceYard::StoveHutPieces);
	TestTrue(TEXT("Now something is simulated"), Heat->GetStats().Chunks > 0);

	// Foundation: the layer under z = 0, within the footprint. Roof: the plane z = 4.
	TestTrue(TEXT("Foundation cell"), Heat->IsFoundationCell(FIntVector(0, 0, -1)));
	TestFalse(TEXT("The ground under the foundation"), Heat->IsFoundationCell(FIntVector(0, 0, -2)));
	TestFalse(TEXT("The ground beside the foundation"), Heat->IsFoundationCell(FIntVector(4, 0, -1)));
	TestEqual(TEXT("Roof face"), Face(0, 0, 4, 2), Timber);
	TestEqual(TEXT("Roof face at the corner"), Face(-4, 3, 4, 2), Timber);
	TestEqual(TEXT("No roof beyond the footprint"), Face(4, 0, 4, 2), None);
	TestTrue(TEXT("The metre above the roof's plane is air"), IsAir(0, 0, 4));

	// Walls stand on the planes x or y = -4 and 4, from z = 0 to 4: the low faces of the cells there.
	TestEqual(TEXT("West wall (x = -4)"), Face(-4, -2, 0, 0), Timber);
	TestEqual(TEXT("West wall, top"), Face(-4, -2, 3, 0), Timber);
	TestEqual(TEXT("Above the west wall"), Face(-4, -2, 4, 0), None);
	TestEqual(TEXT("East wall (x = 4)"), Face(4, 2, 1, 0), Timber);
	TestEqual(TEXT("South wall (y = -4)"), Face(1, -4, 2, 1), Timber);
	TestEqual(TEXT("North wall (y = 4)"), Face(-2, 4, 2, 1), Timber);
	TestEqual(TEXT("Nothing in the middle"), Face(0, 0, 1, 0) + Face(0, 0, 1, 1) + Face(0, 0, 1, 2), None);
	TestTrue(TEXT("The hut is a room, to its corners"), InRoom(-4, -4, 0) && InRoom(3, 3, 3) && InRoom(0, 0, 1));
	TestFalse(TEXT("Beside it is no room"), InRoom(-5, -2, 0) || InRoom(4, 2, 1) || InRoom(0, 0, 4));
	FAARoomView Room;
	Heat->GetRoomView(AABuild::GridToWorld(FVector(0.5, 0.5, 1.5)), Room);
	TestEqual(TEXT("All of its air, but for the stove's metre"), Room.AirCubicMetres, 8.0 * 8.0 * 4.0 - 1.0, 1.0e-6);

	// The stove: one cell at (1, -2, 0), and a machine in the sim.
	TestTrue(TEXT("Stove cell"), Heat->IsMachineCell(FIntVector(1, -2, 0)));
	TestEqual(TEXT("Machines in the sim"), Heat->GetStats().Machines, 1);

	// The door: the faces x = -4 of (-4, 1, 0) and (-4, 1, 1). Open or shut, the room stays the same room.
	const FAAPiece* Door = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; });
	if (!TestNotNull(TEXT("Door"), Door))
	{
		return false;
	}
	const int32 DoorId = Door->Id;
	bool bOpen = true;
	TestEqual(TEXT("Doorway faces"), AABuild::GetOpeningFaces(*Door).Cells.Min, FIntVector(-4, 1, 0));
	TestTrue(TEXT("The door is shut"), Heat->GetOpeningState(DoorId, bOpen) && !bOpen);
	Build->SetDoorOpen(DoorId, true);
	TestTrue(TEXT("The door is open"), Heat->GetOpeningState(DoorId, bOpen) && bOpen);
	TestEqual(TEXT("Above the doorway is still wall"), Face(-4, 1, 2, 0), Timber);
	TestEqual(TEXT("Beside the doorway is still wall"), Face(-4, 2, 0, 0), Timber);
	Heat->GetRoomView(AABuild::GridToWorld(FVector(0.5, 0.5, 1.5)), Room);
	TestTrue(TEXT("With one opening, which stands open"), Room.Kind == FAARoomView::EKind::Room && Room.Openings == 1 && Room.OpeningsOpen == 1);
	Build->SetDoorOpen(DoorId, false);
	TestTrue(TEXT("Shut again"), Heat->GetOpeningState(DoorId, bOpen) && !bOpen);

	// Without the west wall beside the door the room is open to the outdoors: there is no room any more.
	const FAAPiece* WestWall = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece)
	{
		return Piece.Type == EAAPieceType::Wall && Piece.Rotation == 2 && Piece.Origin == FIntVector(-4, -4, 0);
	});
	if (TestNotNull(TEXT("West wall"), WestWall))
	{
		TestTrue(TEXT("Remove the west wall"), Build->RemovePiece(WestWall->Id));
		TestEqual(TEXT("Its faces are free again"), Face(-4, -2, 0, 0), None);
		TestEqual(TEXT("The south wall is whole, to the corner"), Face(-4, -4, 0, 1), Timber);
		TestEqual(TEXT("The door wall next to it is untouched"), Face(-4, 2, 0, 0), Timber);
		TestFalse(TEXT("The hut is no room any more"), InRoom(0, 0, 1));
	}

	// Removing the stove clears its cell and stops its heat.
	const FAAPiece* Stove = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Stove; });
	if (TestNotNull(TEXT("Stove"), Stove))
	{
		TestTrue(TEXT("Remove the stove"), Build->RemovePiece(Stove->Id));
		TestTrue(TEXT("Stove cell is air again"), IsAir(1, -2, 0));
		TestEqual(TEXT("No machine left"), Heat->GetStats().Machines, 0);
		Clock->SetGameSpeed(0.0);
		Heat->AdvanceSim(60.0, false, 600, 60.0);
		TestTrue(TEXT("With the stove gone nothing warms up"), Heat->GetMeanAirCelsius(HeatTestHutInside) < Heat->GetAmbientCelsius() + 0.05);
	}

	// A bloomery fills 2 x 2 x 3 cells and is a second kind of machine.
	const int32 Bloomery = Build->PlacePiece(FAAPiece(EAAPieceType::Bloomery, FIntVector(20, 20, 0)));
	TestTrue(TEXT("Bloomery placed"), Bloomery != 0);
	TestTrue(TEXT("Bloomery cell, low"), Heat->IsMachineCell(FIntVector(20, 20, 0)));
	TestTrue(TEXT("Bloomery cell, high"), Heat->IsMachineCell(FIntVector(21, 21, 2)));
	TestTrue(TEXT("Above the bloomery"), IsAir(21, 21, 3));
	const int32 Yard = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(24, 20, 0)));
	TestTrue(TEXT("A store with crushed ore and charcoal beside it"), Heat->PutGoods(Yard, { { TEXT("crushed_hematite"), 80.0 }, { TEXT("charcoal"), 100.0 } }));
	Heat->AdvanceSim(120.0, false, 1200, 60.0);
	FAAMachineView View;
	TestTrue(TEXT("The bloomery has a machine"), Heat->GetMachineView(Bloomery, View));
	AddInfo(FString::Printf(TEXT("Bloomery after two sim minutes in the open: %.1f C, its hearth %.0f C, its fire %.1f kW"), View.BodyCelsius, View.HearthCelsius, View.FireKilowatts));
	TestTrue(TEXT("The bloomery got hot and works"), View.Work == EAAWork::Working && View.HearthCelsius > 1000.0 && View.BodyCelsius > Heat->GetAmbientCelsius() + 20.0);

	// The ambient temperature of the clock reaches the sim with the next step.
	Clock->SetHours(5.0);
	Heat->AdvanceSim(0.1, false, 1, 10.0);
	TestEqual(TEXT("Ambient in the sim at 05:00"), Heat->GetAmbientCelsius(), -20.0, 0.01);
	Clock->SetHours(14.0);
	Heat->AdvanceSim(0.1, false, 1, 10.0);
	TestEqual(TEXT("Ambient in the sim at 14:00"), Heat->GetAmbientCelsius(), -4.0, 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatFixedStepTest, "AboveAmbient.Heat.FixedStepAndFrameBudget", AATests::Flags)
bool FAAHeatFixedStepTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (!TestNotNull(TEXT("Heat bridge"), Heat) || !TestNotNull(TEXT("Clock"), Clock) || !TestTrue(TEXT("Ready"), Heat->IsReady()))
	{
		return false;
	}

	// 10 Hz whatever the frame rate: three seconds at 60, at 30 and at 144 frames a second.
	const int32 FrameRates[] = { 60, 30, 144 };
	for (const int32 Rate : FrameRates)
	{
		const uint64 Before = Heat->GetStepCount();
		World.Tick(Rate * 3, 1.0f / Rate);
		const int64 Steps = static_cast<int64>(Heat->GetStepCount() - Before);
		TestTrue(FString::Printf(TEXT("Three seconds at %d fps give 30 steps, give or take one (got %lld)"), Rate, Steps), FMath::Abs(Steps - 30) <= 1);
	}
	TestEqual(TEXT("Never behind at normal speed"), Heat->GetStats().FramesBehind, static_cast<uint64>(0));

	// Game speed 10: ten times the steps.
	Clock->SetGameSpeed(10.0);
	uint64 Before = Heat->GetStepCount();
	World.Tick(180);
	const int64 FastSteps = static_cast<int64>(Heat->GetStepCount() - Before);
	TestTrue(FString::Printf(TEXT("Three seconds at speed 10 give 300 steps, give or take two (got %lld)"), FastSteps), FMath::Abs(FastSteps - 300) <= 2);

	// Paused: no steps.
	Heat->SetPaused(true);
	Before = Heat->GetStepCount();
	World.Tick(60);
	TestEqual(TEXT("No steps while paused"), Heat->GetStepCount(), Before);
	Heat->SetPaused(false);

	// Asked for far more than fits in a frame (1,000 x speed with 0.1 s frames: 1,000 steps a frame),
	// the sim takes what its budget allows, counts the frame as behind, and the frame stays short.
	Clock->SetGameSpeed(1000.0);
	Heat->ResetStats();
	Before = Heat->GetStepCount();
	double WorstFrameMs = 0.0;
	for (int32 Frame = 0; Frame < 20; ++Frame)
	{
		const double Start = FPlatformTime::Seconds();
		World.Tick(1, 0.1f);
		WorstFrameMs = FMath::Max(WorstFrameMs, (FPlatformTime::Seconds() - Start) * 1000.0);
	}
	const FAAHeatBridgeStats Stats = Heat->GetStats();
	const int64 OverloadSteps = static_cast<int64>(Heat->GetStepCount() - Before);
	AddInfo(FString::Printf(TEXT("Overload: %lld steps in 20 frames (20,000 asked), behind in %llu frames, %.0f sim seconds dropped, worst frame %.1f ms, mean step %.3f ms, budget %.1f ms"),
		OverloadSteps, Stats.FramesBehind, Stats.SimSecondsDropped, WorstFrameMs, Stats.MeanStepMs, UAAGameSettings::Get().SimBudgetMsPerFrame));
	TestEqual(TEXT("Behind in every overloaded frame"), Stats.FramesBehind, static_cast<uint64>(20));
	TestTrue(TEXT("At least one step per frame all the same"), OverloadSteps >= 20);
	TestTrue(TEXT("At most 64 steps per frame"), OverloadSteps <= 20 * 64);
	TestTrue(TEXT("The sim time not simulated is counted"), Stats.SimSecondsDropped > 1000.0);
	// Budget 4 ms plus one step that starts just inside it, plus the rest of the world tick.
	TestTrue(FString::Printf(TEXT("No frame is held up: worst %.1f ms, limit 30 ms"), WorstFrameMs), WorstFrameMs < 30.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatOutdoorsTest, "AboveAmbient.Heat.OutdoorsFollowsTheClock", AATests::Flags)
bool FAAHeatOutdoorsTest::RunTest(const FString& Parameters)
{
	// Outdoors there is as much air as one likes, and wind: it is as cold as the clock says, everywhere and
	// at once. Only what is closed in keeps its warmth.
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build) || !TestNotNull(TEXT("Heat bridge"), Heat)
		|| !TestNotNull(TEXT("Clock"), Clock) || !TestTrue(TEXT("The heat bridge is ready"), Heat->IsReady()))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);
	TestEqual(TEXT("Hut pieces placed"), FAAPieceYard::PlaceStoveHut(*Build, HeatTestHutOrigin), FAAPieceYard::StoveHutPieces);
	Heat->AdvanceSim(60.0, false, 600, 60.0);
	const double Before = Heat->GetMeanAirCelsius(HeatTestHutInside);

	// The coldest hour comes at once.
	Clock->SetHours(5.0);
	Heat->AdvanceSim(0.1, false, 1, 10.0);
	const double Ambient = Heat->GetAmbientCelsius();
	TestEqual(TEXT("Ambient at 05:00"), Ambient, -20.0, 0.01);
	TestEqual(TEXT("Beside the hut"), Heat->GetMeanAirCelsius(FAAGridBox(FIntVector(5, -3, 0), FIntVector(9, 3, 4))), Ambient, 1.0e-3);
	TestEqual(TEXT("20 m up"), Heat->GetCellCelsius(FIntVector(24, 0, 20)), Ambient, 1.0e-3);
	TestEqual(TEXT("On the roof"), Heat->GetCellCelsius(FIntVector(0, 0, 4)), Ambient, 1.0e-3);
	TestEqual(TEXT("Far outside the sim's box"), Heat->GetCellCelsius(FIntVector(900, 0, 0)), Ambient, 1.0e-3);
	const double After = Heat->GetMeanAirCelsius(HeatTestHutInside);
	TestTrue(FString::Printf(TEXT("The room keeps its warmth for now (%.2f C before, %.2f C after)"), Before, After), FMath::Abs(After - Before) < 1.0 && After > Ambient + 10.0);

	// One roof panel gone: the sky looks in, and the room's air is the outdoors'.
	const FAAPiece* Roof = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Roof; });
	if (!TestNotNull(TEXT("A roof"), Roof))
	{
		return false;
	}
	const FAAPiece Taken = *Roof;
	Build->RemovePiece(Taken.Id);
	Heat->AdvanceSim(0.1, false, 1, 10.0);
	TestEqual(TEXT("Under the open roof"), Heat->GetCellCelsius(FIntVector(-2, 2, 3)), Ambient, 1.0e-3);
	FAARoomView View;
	const FVector Inside = AABuild::GridToWorld(FVector(2.5, 2.5, 1.5));
	TestTrue(TEXT("Under what is left of it one is not outdoors, but in no room either"), Heat->GetRoomView(Inside, View, /*bWithWayOut*/ true) && View.Kind == FAARoomView::EKind::UnderRoof);
	TestTrue(TEXT("and there is a way out"), View.WayOut.Num() > 1);

	// Closed again it is a room again, and warms.
	TestTrue(TEXT("The roof back in its place"), Build->PlacePiece(FAAPiece(Taken.Type, Taken.Origin, Taken.Rotation)) != 0);
	Heat->AdvanceSim(60.0, false, 600, 60.0);
	TestTrue(TEXT("A room again"), Heat->GetRoomView(Inside, View) && View.Kind == FAARoomView::EKind::Room);
	TestTrue(TEXT("which warms"), View.Celsius > Ambient + 3.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatDayLengthTest, "AboveAmbient.Heat.ADayThatDoesNotFitTheScaleIsAnError", AATests::Flags)
bool FAAHeatDayLengthTest::RunTest(const FString& Parameters)
{
	// Heat runs 36 times faster than in the real world (Data/scale.json), so a day of 24 h has to take 40 minutes. With
	// that length no other test's world logs an error, or it would fail; with another one the log says so, once a game.
	AddExpectedMessagePlain(TEXT("a day takes 20 minutes and heat runs 36 times faster"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1);
	const TGuardValue<float> Shorter(GetMutableDefault<UAAGameSettings>()->DayLengthMinutes, 20.0f);
	AATests::FTestWorld World(false);
	const UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	TestTrue(TEXT("The game runs all the same"), Heat && Heat->IsReady());
	return true;
}

#endif
