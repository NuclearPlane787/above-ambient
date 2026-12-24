#include "AASimRoomTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, A3: the four target tables. "Target" is the number printed in the spec, held to the spec's
// tolerance. "Reference" is what an independent program of the same rules gives, to two decimals; it is
// held to 0.3 K, so a mistake that the spec's tolerance would hide shows as well. Nothing here is tuned.

using namespace AASimRoomTests;

namespace
{
	/** The clock's outdoor temperature (spec 003b): -20 C at 05:00, -4 C at 14:00, half cosines between. */
	double ClockCelsius(double Hour)
	{
		const double Since5 = std::fmod(Hour - 5.0 + 48.0, 24.0);
		return Since5 <= 9.0 ? -12.0 - 8.0 * std::cos(UE_DOUBLE_PI * Since5 / 9.0) : -12.0 + 8.0 * std::cos(UE_DOUBLE_PI * (Since5 - 9.0) / 15.0);
	}

	/** Seconds of sim time in an hour of the clock: 3,600 / 36. */
	constexpr double ClockHour = 100.0;

	/** Runs from one hour of the clock to another, with the clock's temperature outdoors. Hours after midnight count on: 05:00 is 29. */
	void RunClock(FWorld& World, double FromHour, double ToHour)
	{
		const int32 From = FMath::RoundToInt32(FromHour * ClockHour * 10.0);
		const int32 To = FMath::RoundToInt32(ToHour * ClockHour * 10.0);
		for (int32 Step = From; Step < To; ++Step)
		{
			World.Heat.SetAmbientTemperature(static_cast<float>(ClockCelsius(Step / (ClockHour * 10.0)) + ZeroCelsius));
			World.Heat.Step(0.1f);
		}
	}

	struct FCell
	{
		double Target;
		double Reference;
	};

	/** One number of a table: printed beside its target, and held to the spec's tolerance and to the reference. */
	void Check(FAutomationTestBase& Test, const FString& What, const FCell& Wanted, double Tolerance, double Measured)
	{
		Test.AddInfo(FString::Printf(TEXT("%s | target %.1f | measured %.2f | off %+.2f (allowed %.2f) | reference %.2f, off %+.2f"), *What, Wanted.Target, Measured, Measured - Wanted.Target, Tolerance, Wanted.Reference, Measured - Wanted.Reference));
		Test.TestEqual(*(What + TEXT(": the spec's target")), Measured, Wanted.Target, Tolerance);
		Test.TestEqual(*(What + TEXT(": the reference program")), Measured, Wanted.Reference, 0.3);
	}
}

/** Table 1: 6 x 6 x 4 m, one heater of 10 kW in a body of 100 kg, -20 C outdoors and in the ground, two hours from the cold: shut, and with a door of 2 m2 open. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsTable1Test, "AASim.Rooms.Table1SteadyRooms", AASimTests::Flags)
bool FAARoomsTable1Test::RunTest(const FString& Parameters)
{
	struct FRow
	{
		const TCHAR* Wall;
		FCell Shut, Open;
	};
	const FRow Rows[] = {
		{ TEXT("brick"), { 20.2, 19.76 }, { -7.1, -7.11 } },
		{ TEXT("timber_plank"), { 22.9, 22.95 }, { -6.9, -6.92 } },
		{ TEXT("sheet_steel"), { -4.0, -3.94 }, { -10.5, -10.52 } },
		{ TEXT("insulated_panel"), { 143.5, 143.75 }, { -4.6, -4.61 } },
	};
	for (const FRow& Row : Rows)
	{
		for (const bool bOpen : { false, true })
		{
			FWorld World;
			if (!World.Init(*this, RoomParams(-20.0, -20.0)))
			{
				return false;
			}
			const int32 Wall = World.Heat.GetWallTypes().Find(Row.Wall);
			World.Hut(FIntVector(0, 0, 0), 6, 6, 4, Wall);
			World.Heat.AddOpening(FAAOpening::OnFaces(Box(3, 0, 0, 4, 1, 2), EAAAxis::Y, Wall, bOpen));
			World.Machine(Box(2, 2, 0, 3, 3, 1), 10000.0, 100.0);
			World.Run(7200.0);
			Check(*this, FString::Printf(TEXT("T1 | %s, %s"), Row.Wall, bOpen ? TEXT("door open") : TEXT("shut")), bOpen ? Row.Open : Row.Shut, 1.5, World.RoomCelsius(FIntVector(0, 0, 0)));
		}
	}
	return true;
}

/** Table 2: the same room and heater, from 17:00 on with the clock's temperature outdoors, all of it as cold as outdoors at first. The ground is at -12 C. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsTable2Test, "AASim.Rooms.Table2FirstEvening", AASimTests::Flags)
bool FAARoomsTable2Test::RunTest(const FString& Parameters)
{
	struct FRow
	{
		const TCHAR* Wall;
		FCell Cells[3];
	};
	const FRow Rows[] = {
		{ TEXT("brick"), { { 10.8, 10.81 }, { 17.7, 17.71 }, { 21.1, 21.14 } } },
		{ TEXT("timber_plank"), { { 16.5, 16.54 }, { 30.8, 30.83 }, { 25.2, 25.21 } } },
		{ TEXT("sheet_steel"), { { 8.4, 8.36 }, { 3.6, 3.63 }, { -3.7, -3.68 } } },
	};
	TestEqual(TEXT("17:00 is -5.53 C"), ClockCelsius(17.0), -5.528, 0.001);
	for (const FRow& Row : Rows)
	{
		FWorld World;
		if (!World.Init(*this, RoomParams(ClockCelsius(17.0))))
		{
			return false;
		}
		World.Hut(FIntVector(0, 0, 0), 6, 6, 4, World.Heat.GetWallTypes().Find(Row.Wall));
		World.Machine(Box(2, 2, 0, 3, 3, 1), 10000.0, 100.0);
		const double Hours[4] = { 17.0, 18.0, 22.0, 29.0 };
		const TCHAR* Names[3] = { TEXT("18:00"), TEXT("22:00"), TEXT("05:00") };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			RunClock(World, Hours[Index], Hours[Index + 1]);
			Check(*this, FString::Printf(TEXT("T2 | %s at %s"), Row.Wall, Names[Index]), Row.Cells[Index], 1.5, World.RoomCelsius(FIntVector(0, 0, 0)));
		}
		TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-9);
	}
	return true;
}

/** Table 3: 12 x 12 x 6 m of brick, one or two heaters of 60 kW, shut or with a door of 2 m2 and a roof vent of 2 m2 open. Within 5 % of the rise above outdoors. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsTable3Test, "AASim.Rooms.Table3LargeHeat", AASimTests::Flags)
bool FAARoomsTable3Test::RunTest(const FString& Parameters)
{
	const FCell Cells[2][2] = { { { 53.0, 52.21 }, { -3.6, -3.58 } }, { { 129.0, 127.46 }, { 7.8, 7.76 } } };
	for (int32 Second = 0; Second < 2; ++Second)
	{
		for (int32 Open = 0; Open < 2; ++Open)
		{
			FWorld World;
			if (!World.Init(*this, RoomParams(-20.0, -20.0)))
			{
				return false;
			}
			World.Hut(FIntVector(0, 0, 0), 12, 12, 6, World.Brick);
			World.Heat.AddOpening(FAAOpening::OnFaces(Box(5, 0, 0, 6, 1, 2), EAAAxis::Y, World.Brick, Open != 0));
			World.Heat.AddOpening(FAAOpening::OnFaces(Box(5, 5, 6, 7, 6, 7), EAAAxis::Z, World.Brick, Open != 0));
			World.Machine(Box(2, 2, 0, 4, 4, 3), 60000.0, 600.0);
			if (Second != 0)
			{
				World.Machine(Box(7, 7, 0, 9, 9, 3), 60000.0, 600.0);
			}
			World.Run(7200.0);
			const FCell& Cell = Cells[Second][Open];
			Check(*this, FString::Printf(TEXT("T3 | %s, %s"), Second ? TEXT("two") : TEXT("one"), Open ? TEXT("door and vent open") : TEXT("shut")), Cell, 0.05 * (Cell.Target + 20.0), World.RoomCelsius(FIntVector(0, 0, 0)));
		}
	}
	return true;
}

/** Table 4: the timber hut of the first evenings, 4 m high, from 17:00 to 14:00 the next day. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsTable4Test, "AASim.Rooms.Table4FirstHut", AASimTests::Flags)
bool FAARoomsTable4Test::RunTest(const FString& Parameters)
{
	struct FRow
	{
		int32 Width, Depth, Bloomeries;
		bool bDoor, bVent;
		FCell Cells[4];
	};
	const FRow Rows[] = {
		{ 8, 8, 1, false, false, { { 12, 12.06 }, { 41, 40.56 }, { 46, 45.50 }, { 54, 53.94 } } },
		{ 8, 8, 2, false, false, { { 26, 26.21 }, { 79, 79.05 }, { 95, 95.08 }, { 105, 105.18 } } },
		{ 8, 8, 2, true, false, { { 14, 13.70 }, { 21, 20.87 }, { 13, 13.36 }, { 29, 28.99 } } },
		{ 8, 12, 1, false, false, { { 8, 7.68 }, { 28, 27.93 }, { 28, 28.23 }, { 36, 36.43 } } },
		{ 8, 12, 1, true, false, { { 4, 3.79 }, { 7, 7.05 }, { 0, -0.40 }, { 14, 13.79 } } },
		{ 8, 12, 2, false, false, { { 18, 18.11 }, { 56, 56.23 }, { 64, 63.62 }, { 73, 72.57 } } },
		{ 8, 12, 2, true, false, { { 10, 10.45 }, { 18, 17.72 }, { 10, 10.43 }, { 25, 25.39 } } },
		{ 8, 12, 2, true, true, { { 4, 3.95 }, { 3, 2.57 }, { -5, -5.15 }, { 11, 10.71 } } },
		{ 12, 12, 1, false, false, { { 4, 4.29 }, { 19, 18.74 }, { 16, 16.38 }, { 25, 24.59 } } },
		{ 12, 12, 2, false, false, { { 14, 13.91 }, { 42, 42.09 }, { 44, 44.24 }, { 53, 52.71 } } },
	};
	for (const FRow& Row : Rows)
	{
		FWorld World;
		if (!World.Init(*this, RoomParams(ClockCelsius(17.0))))
		{
			return false;
		}
		const int32 W = Row.Width;
		const int32 D = Row.Depth;
		World.Hut(FIntVector(0, 0, 0), W, D, 4, World.Timber);
		World.Heat.AddOpening(FAAOpening::OnFaces(Box(0, D / 2, 0, 1, D / 2 + 1, 2), EAAAxis::X, World.Timber, Row.bDoor));
		World.Heat.AddOpening(FAAOpening::OnFaces(Box(W / 2, D / 2, 4, W / 2 + 1, D / 2 + 2, 5), EAAAxis::Z, World.Timber, Row.bVent));
		// Bloomeries, crusher, press, assembler: their heat masses, and the share of their full heat they give over the day.
		World.Machine(Box(0, 0, 0, 2, 2, 3), 18000.0, 600.0);
		if (Row.Bloomeries > 1)
		{
			World.Machine(Box(W / 2 - 1, 0, 0, W / 2 + 1, 2, 3), 18000.0, 600.0);
		}
		World.Machine(Box(W - 2, 0, 0, W, 3, 2), 750.0, 1200.0);
		World.Machine(Box(0, D - 3, 0, 2, D - 1, 3), 4800.0, 1600.0);
		World.Machine(Box(W - 3, D - 3, 0, W, D, 2), 1200.0, 600.0);
		TestEqual(TEXT("All machines stand"), World.Heat.NumMachines(), 3 + Row.Bloomeries);
		const double Hours[5] = { 17.0, 18.0, 22.0, 29.0, 38.0 };
		const TCHAR* Names[4] = { TEXT("18:00"), TEXT("22:00"), TEXT("05:00"), TEXT("14:00") };
		const FIntVector Free(3, D / 2, 1);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			RunClock(World, Hours[Index], Hours[Index + 1]);
			Check(*this, FString::Printf(TEXT("T4 | %d x %d m, %s, %s at %s"), W, D, Row.Bloomeries > 1 ? TEXT("two bloomeries") : TEXT("one bloomery"),
				Row.bVent ? TEXT("door and vent open") : (Row.bDoor ? TEXT("door open") : TEXT("shut")), Names[Index]), Row.Cells[Index], 2.5, World.RoomCelsius(Free));
		}
		TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-9);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
