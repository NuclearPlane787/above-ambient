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
	/** A hut of 8 x 8 m with a stove: corner (-4, -4, 0), air inside from -3 to 3. */
	const FIntVector HeatTestHutOrigin(-4, -4, 0);
	const FAAGridBox HeatTestHutInside(FIntVector(-3, -3, 0), FIntVector(3, 3, 4));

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
		Test.TestEqual(TEXT("Hut pieces placed"), FAAPieceYard::PlaceStoveHut(*Build, HeatTestHutOrigin), 17);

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
		double Speed = 0.0;
		Heat->GetMachineState(StoveId, Out.StoveCelsius, Out.bStoveRunning, Speed);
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
	AddInfo(FString::Printf(TEXT("Profile, door closed, x = -6 to 5 at y = 1, z = 1 (wall cells at -4 and 3): %s"), *Closed.Profile));
	AddInfo(FString::Printf(TEXT("Profile, door open,   x = -6 to 5 at y = 1, z = 1 (wall cells at -4 and 3): %s"), *Open.Profile));
	AddInfo(FString::Printf(TEXT("The open door costs %.2f K of the %.2f K the closed hut gained"),
		Closed.EndInside - Open.EndInside, Closed.EndInside - Closed.StartInside));

	TestEqual(TEXT("Steps in ten sim minutes"), Closed.Steps, 6000);
	TestEqual(TEXT("The hut starts at ambient"), Closed.StartInside, Closed.Ambient, 0.01);
	TestTrue(TEXT("The stove runs"), Closed.bStoveRunning && Open.bStoveRunning);

	// A closed hut with a stove warms inside over ten sim minutes: by at least 5 K.
	TestTrue(TEXT("The closed hut warms by at least 5 K"), Closed.EndInside - Closed.StartInside >= 5.0);
	// The air well outside the hut stays within 1 K of ambient.
	TestTrue(TEXT("The outside air stays within 1 K of ambient"), FMath::Abs(Closed.EndOutside - Closed.Ambient) < 1.0);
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
	TestEqual(TEXT("Chunks: 8 x 8 x 2"), Heat->GetStats().Chunks, 128);
	TestEqual(TEXT("Step length"), Heat->GetStepSeconds(), 0.1, 1.0e-9);

	auto Material = [Heat](int32 X, int32 Y, int32 Z) { return Heat->GetCellMaterialName(FIntVector(X, Y, Z)); };
	const FString Air(TEXT("air"));
	const FString Concrete(TEXT("concrete"));
	const FString Insulation(TEXT("insulation"));
	const FString Body(TEXT("machine_body"));

	TestEqual(TEXT("Air above the ground"), Material(20, 20, 0), Air);
	TestEqual(TEXT("Air at the top of the box"), Material(-64, 63, 29), Air);
	TestEqual(TEXT("Ground just below z = 0"), Material(20, 20, -1), Concrete);
	TestEqual(TEXT("Ground at the bottom of the box"), Material(20, 20, -2), Concrete);
	TestEqual(TEXT("Everything starts at ambient"), Heat->GetCellCelsius(FIntVector(20, 20, 0)), Clock->GetAmbientCelsius(), 0.01);

	TestEqual(TEXT("Hut pieces"), FAAPieceYard::PlaceStoveHut(*Build, HeatTestHutOrigin), 17);

	// Foundation: the layer under z = 0, within the footprint. Roof: the layer at z = 4.
	TestEqual(TEXT("Foundation cell"), Material(0, 0, -1), Insulation);
	TestEqual(TEXT("Ground under the foundation"), Material(0, 0, -2), Concrete);
	TestEqual(TEXT("Ground beside the foundation"), Material(4, 0, -1), Concrete);
	TestEqual(TEXT("Roof cell"), Material(0, 0, 4), Insulation);
	TestEqual(TEXT("Roof cell at the corner"), Material(-4, 3, 4), Insulation);
	TestEqual(TEXT("Air above the roof"), Material(0, 0, 5), Air);
	TestEqual(TEXT("No roof beyond the footprint"), Material(4, 0, 4), Air);

	// Walls fill the cells along their inside face: the ring x or y = -4 and 3, from z = 0 to 3.
	TestEqual(TEXT("West wall cell (x = -4)"), Material(-4, -2, 0), Insulation);
	TestEqual(TEXT("West wall cell, top"), Material(-4, -2, 3), Insulation);
	TestEqual(TEXT("Outside the west wall (x = -5)"), Material(-5, -2, 0), Air);
	TestEqual(TEXT("East wall cell (x = 3)"), Material(3, 2, 1), Insulation);
	TestEqual(TEXT("Outside the east wall (x = 4)"), Material(4, 2, 1), Air);
	TestEqual(TEXT("South wall cell (y = -4)"), Material(1, -4, 2), Insulation);
	TestEqual(TEXT("North wall cell (y = 3)"), Material(-2, 3, 2), Insulation);
	TestEqual(TEXT("Corner cell"), Material(-4, -4, 0), Insulation);
	TestEqual(TEXT("Inside air"), Material(-3, -3, 0), Air);
	TestEqual(TEXT("Inside air under the roof"), Material(2, 2, 3), Air);

	// The stove: one cell of machine body at (1, -2, 0), and a machine in the sim.
	TestEqual(TEXT("Stove cell"), Material(1, -2, 0), Body);
	TestEqual(TEXT("Machines in the sim"), Heat->GetStats().Machines, 1);

	// The door: cells (-4, 1, 0) and (-4, 1, 1). Closed is wall, open is air.
	const FAAPiece* Door = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; });
	if (!TestNotNull(TEXT("Door"), Door))
	{
		return false;
	}
	const int32 DoorId = Door->Id;
	TestEqual(TEXT("Doorway faces"), AABuild::GetOpeningFaces(*Door).Cells.Min, FIntVector(-4, 1, 0));
	TestEqual(TEXT("Closed door, low cell"), Material(-4, 1, 0), Insulation);
	Build->SetDoorOpen(DoorId, true);
	TestEqual(TEXT("Open door, low cell"), Material(-4, 1, 0), Air);
	TestEqual(TEXT("Open door, high cell"), Material(-4, 1, 1), Air);
	TestEqual(TEXT("Above the doorway is still wall"), Material(-4, 1, 2), Insulation);
	TestEqual(TEXT("Beside the doorway is still wall"), Material(-4, 2, 0), Insulation);
	Build->SetDoorOpen(DoorId, false);
	TestEqual(TEXT("Closed again"), Material(-4, 1, 1), Insulation);

	// Removing the west wall beside the door clears its cells, but not the corner it shares with the south wall.
	const FAAPiece* WestWall = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece)
	{
		return Piece.Type == EAAPieceType::Wall && Piece.Rotation == 2 && Piece.Origin == FIntVector(-4, -4, 0);
	});
	if (TestNotNull(TEXT("West wall"), WestWall))
	{
		TestTrue(TEXT("Remove the west wall"), Build->RemovePiece(WestWall->Id));
		TestEqual(TEXT("Its cells are air again"), Material(-4, -2, 0), Air);
		TestEqual(TEXT("The shared corner cell is still wall"), Material(-4, -4, 0), Insulation);
		TestEqual(TEXT("The door wall next to it is untouched"), Material(-4, 2, 0), Insulation);
	}

	// Removing the stove clears its cell and stops its heat.
	const FAAPiece* Stove = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Stove; });
	if (TestNotNull(TEXT("Stove"), Stove))
	{
		TestTrue(TEXT("Remove the stove"), Build->RemovePiece(Stove->Id));
		TestEqual(TEXT("Stove cell is air again"), Material(1, -2, 0), Air);
		TestEqual(TEXT("No machine left"), Heat->GetStats().Machines, 0);
		Clock->SetGameSpeed(0.0);
		Heat->AdvanceSim(60.0, false, 600, 60.0);
		TestTrue(TEXT("With the stove gone nothing warms up"), Heat->GetMeanAirCelsius(HeatTestHutInside) < Heat->GetAmbientCelsius() + 0.05);
	}

	// A bloomery fills 2 x 2 x 3 cells and is a second kind of machine.
	const int32 Bloomery = Build->PlacePiece(FAAPiece(EAAPieceType::Bloomery, FIntVector(20, 20, 0)));
	TestTrue(TEXT("Bloomery placed"), Bloomery != 0);
	TestEqual(TEXT("Bloomery cell, low"), Material(20, 20, 0), Body);
	TestEqual(TEXT("Bloomery cell, high"), Material(21, 21, 2), Body);
	TestEqual(TEXT("Above the bloomery"), Material(21, 21, 3), Air);
	Heat->AdvanceSim(60.0, false, 600, 60.0);
	double BloomeryCelsius = 0.0;
	double Speed = 0.0;
	bool bRunning = false;
	TestTrue(TEXT("The bloomery has a machine"), Heat->GetMachineState(Bloomery, BloomeryCelsius, bRunning, Speed));
	AddInfo(FString::Printf(TEXT("Bloomery after one sim minute in the open: %.1f C"), BloomeryCelsius));
	TestTrue(TEXT("The bloomery heats itself"), bRunning && BloomeryCelsius > Heat->GetAmbientCelsius() + 20.0);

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHeatOutdoorAirTest, "AboveAmbient.Heat.OutdoorAirStandIn", AATests::Flags)
bool FAAHeatOutdoorAirTest::RunTest(const FString& Parameters)
{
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

	// Off unless asked for: every number in the report without "stand-in for wind" is the sim as it is.
	TestFalse(TEXT("The stand-in is off in the config"), UAAGameSettings::Get().bOutdoorAirFollowsAmbient);
	TestFalse(TEXT("The stand-in is off in the bridge"), Heat->GetOutdoorAirFollowsAmbient());

	// The sky floor: the lowest cell of a column with only air above it.
	TestEqual(TEXT("Hut pieces placed"), FAAPieceYard::PlaceStoveHut(*Build, HeatTestHutOrigin), 17);
	FAAPiece Wall;
	Wall.Type = EAAPieceType::Wall;
	Wall.Origin = FIntVector(20, 20, 0);
	const int32 WallId = Build->PlacePiece(Wall);
	FAAPiece Stove;
	Stove.Type = EAAPieceType::Stove;
	Stove.Origin = FIntVector(40, 40, 0);
	TestTrue(TEXT("A wall and a stove in the open"), WallId != 0 && Build->PlacePiece(Stove) != 0);
	TestEqual(TEXT("Open ground: the sky starts at the ground"), Heat->GetSkyFloor(30, 30), 0);
	TestEqual(TEXT("Under the hut's roof: the sky starts above the roof"), Heat->GetSkyFloor(0, 0), 5);
	TestEqual(TEXT("In the hut's corner too"), Heat->GetSkyFloor(-4, -4), 5);
	TestEqual(TEXT("Just outside the hut"), Heat->GetSkyFloor(-5, 0), 0);
	const FIntVector WallCell(19, 20, 0);  // the stand-in: the row of cells along the wall's inside
	TestEqual(TEXT("Over a wall 4 m high"), Heat->GetSkyFloor(WallCell.X, WallCell.Y), 4);
	TestEqual(TEXT("Over a stove"), Heat->GetSkyFloor(40, 40), 1);
	Build->RemovePiece(WallId);
	TestEqual(TEXT("The wall removed: open again"), Heat->GetSkyFloor(WallCell.X, WallCell.Y), 0);

	const FAAGridBox Outside(FIntVector(24, -3, 0), FIntVector(30, 3, 4));
	const FIntVector HighUp(24, 0, 20);
	const FIntVector AboveRoof(0, 0, 6);
	const FIntVector InsideHigh(-2, 2, 3);

	// The hut is warmed for a minute at the starting ambient temperature. Then the coldest hour comes at once.
	Heat->AdvanceSim(60.0, false, 600, 60.0);
	const double StartAmbient = Heat->GetAmbientCelsius();
	Clock->SetHours(5.0);
	Heat->AdvanceSim(0.1, false, 1, 10.0);
	const double Ambient = Heat->GetAmbientCelsius();
	TestEqual(TEXT("Ambient at 05:00"), Ambient, -20.0, 0.01);

	// As the sim is: two sim minutes later the open air has hardly noticed.
	Heat->ResetStats();
	Heat->AdvanceSim(120.0, false, 1200, 60.0);
	const double StepMsOff = Heat->GetStats().MeanStepMs;
	const double OutsideAsIs = Heat->GetMeanAirCelsius(Outside);
	const double HighAsIs = Heat->GetCellCelsius(HighUp);
	AddInfo(FString::Printf(TEXT("Sim as it is: ambient fell from %.2f to %.2f C; 120 sim s later the air 20 m from the hut is %.2f C near the ground and %.2f C at 20 m up"),
		StartAmbient, Ambient, OutsideAsIs, HighAsIs));
	TestTrue(TEXT("As the sim is, open air near the ground stays more than 10 K above ambient"), OutsideAsIs > Ambient + 10.0);

	// With the stand-in: within one sim second the open air is at ambient; under the roof it is not touched.
	const double InsideBefore = Heat->GetMeanAirCelsius(HeatTestHutInside);
	Heat->SetOutdoorAirFollowsAmbient(true);
	Heat->ResetStats();
	Heat->AdvanceSim(1.0, false, 10, 10.0);
	const double OutsideNow = Heat->GetMeanAirCelsius(Outside);
	const double InsideNow = Heat->GetMeanAirCelsius(HeatTestHutInside);
	TestEqual(TEXT("With the stand-in: air high up is at ambient"), Heat->GetCellCelsius(HighUp), Ambient, 0.2);
	TestEqual(TEXT("With the stand-in: air above the roof is at ambient"), Heat->GetCellCelsius(AboveRoof), Ambient, 1.0);
	// The lowest metre is warmed by the ground between passes, so the mean of the lowest 4 m is a little above ambient.
	TestTrue(FString::Printf(TEXT("With the stand-in: open air near the ground is within 2 K of ambient (%.2f C)"), OutsideNow), FMath::Abs(OutsideNow - Ambient) < 2.0);
	TestTrue(FString::Printf(TEXT("Air under the roof is left alone (%.2f C before, %.2f C after one second)"), InsideBefore, InsideNow), FMath::Abs(InsideNow - InsideBefore) < 1.0);
	TestTrue(TEXT("...and is far above ambient"), InsideNow > Ambient + 10.0);

	// Two more minutes: the cost of the stand-in per step, and the hut against a cold wind.
	Heat->ResetStats();
	Heat->AdvanceSim(120.0, false, 1200, 60.0);
	const double StepMsOn = Heat->GetStats().MeanStepMs;
	AddInfo(FString::Printf(TEXT("With the stand-in: open air near the ground %.2f C, inside the hut %.2f C; sim step %.3f ms with it, %.3f ms without"),
		Heat->GetMeanAirCelsius(Outside), Heat->GetMeanAirCelsius(HeatTestHutInside), StepMsOn, StepMsOff));
	TestTrue(FString::Printf(TEXT("The stand-in costs less than 1 ms per step (%.3f ms against %.3f ms)"), StepMsOn, StepMsOff), StepMsOn - StepMsOff < 1.0);

	// Take the roof off: the room is open to the sky and goes to ambient.
	TArray<int32> Roofs;
	for (const FAAPiece& Piece : Build->GetPieces())
	{
		if (Piece.Type == EAAPieceType::Roof)
		{
			Roofs.Add(Piece.Id);
		}
	}
	TestEqual(TEXT("Roof pieces"), Roofs.Num(), 4);
	TestTrue(TEXT("Before: the air under the roof is warm"), Heat->GetCellCelsius(InsideHigh) > Ambient + 5.0);
	for (const int32 Id : Roofs)
	{
		Build->RemovePiece(Id);
	}
	TestEqual(TEXT("Roof off: the sky starts at the floor inside the hut"), Heat->GetSkyFloor(-2, 2), 0);
	TestEqual(TEXT("Roof off: the sky starts on top of the walls"), Heat->GetSkyFloor(-4, 2), 4);
	Heat->AdvanceSim(1.0, false, 10, 10.0);
	TestEqual(TEXT("Roof off: the room's air is at ambient"), Heat->GetCellCelsius(InsideHigh), Ambient, 1.0);

	// Off again: nothing is set any more.
	Heat->SetOutdoorAirFollowsAmbient(false);
	Clock->SetHours(14.0);
	Heat->AdvanceSim(1.0, false, 10, 10.0);
	TestTrue(TEXT("Switched off: air high up no longer follows ambient"), Heat->GetCellCelsius(HighUp) < Heat->GetAmbientCelsius() - 10.0);
	return true;
}

#endif
