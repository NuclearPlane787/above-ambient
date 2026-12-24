#include "AASimRoomTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, A3: the air that passes doors and vents.

using namespace AASimRoomTests;

namespace
{
	constexpr double Gravity = 9.81;

	/** One opening of the calculation by hand: area, lower and upper edge. */
	struct FHole
	{
		double Area, Low, High;
	};

	/**
	 * The spec's own words, done the slow way: every opening in strips of at most Strip m, the height where as
	 * much comes in below as goes out above, and 0.6 A sqrt(2 g h dT / T) through every strip above it. m3/s.
	 */
	double AirByHand(const TArray<FHole>& Holes, double Inside, double Outside, double Strip = 0.125)
	{
		TArray<TPair<double, double>> Strips;  // height, area
		double Low = 1.0e9;
		double High = -1.0e9;
		for (const FHole& Hole : Holes)
		{
			const int32 Count = FMath::Max(1, FMath::CeilToInt32((Hole.High - Hole.Low) / Strip - 1.0e-9));
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Strips.Emplace(Hole.Low + (Hole.High - Hole.Low) * (Index + 0.5) / Count, Hole.Area / Count);
				Low = FMath::Min(Low, Strips.Last().Key);
				High = FMath::Max(High, Strips.Last().Key);
			}
		}
		const double Middle = 0.5 * (Inside + Outside);
		const auto Flow = [&](double Neutral, bool bAbove)
		{
			double Sum = 0.0;
			for (const TPair<double, double>& One : Strips)
			{
				const double Height = bAbove ? One.Key - Neutral : Neutral - One.Key;
				Sum += Height > 0.0 ? 0.6 * One.Value * std::sqrt(2.0 * Gravity * Height * FMath::Abs(Inside - Outside) / Middle) : 0.0;
			}
			return Sum;
		};
		for (int32 Round = 0; Round < 200; ++Round)
		{
			const double At = 0.5 * (Low + High);
			(Flow(At, true) > Flow(At, false) ? Low : High) = At;
		}
		return Strips.Num() > 0 ? Flow(0.5 * (Low + High), true) : 0.0;
	}

	/** W that so much air takes along: its density at the mean of both temperatures, 1,005 J/(kg K), the difference. */
	double WattsOf(double Air, double Inside, double Outside)
	{
		return Air * 353.0 / (0.5 * (Inside + Outside)) * 1005.0 * (Outside - Inside);
	}
}

/**
 * One room of 6 x 6 x 4 m with a door of 1 x 2 m in a wall and a vent of 2 m2 in the roof: the air that passes
 * is what the spec's rule gives by hand, for the door alone, both, and neither; a vent alone passes nothing; without
 * a difference there is no flow, and where it is warmer outside the same air brings heat in.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsOpeningsTest, "AASim.Rooms.OpeningsByHand", AASimTests::Flags)
bool FAARoomsOpeningsTest::RunTest(const FString& Parameters)
{
	const FHole DoorHole{ 2.0, 0.0, 2.0 };
	const FHole VentHole{ 2.0, 4.0, 4.0 };
	struct FCase
	{
		const TCHAR* Name;
		double Inside, Outside;  // C
		bool bDoor, bVent;
	};
	const FCase Cases[] = {
		{ TEXT("a door, 20 C against -20 C"), 20.0, -20.0, true, false },
		{ TEXT("a door, 1 K of difference"), -19.0, -20.0, true, false },
		{ TEXT("a door and a vent"), 20.0, -20.0, true, true },
		{ TEXT("a vent alone"), 20.0, -20.0, false, true },
		{ TEXT("both shut"), 20.0, -20.0, false, false },
		{ TEXT("a door and no difference"), -20.0, -20.0, true, false },
		{ TEXT("a door, warmer outside"), -20.0, 10.0, true, false },
		{ TEXT("a door and a vent, warmer outside"), -20.0, 10.0, true, true },
	};
	for (const FCase& Case : Cases)
	{
		FWorld World;
		if (!World.Init(*this, RoomParams(Case.Outside)))
		{
			return false;
		}
		World.Hut(FIntVector(0, 0, 0), 6, 6, 4, World.Timber);
		const int32 Door = World.Heat.AddOpening(FAAOpening::OnFaces(Box(3, 0, 0, 4, 1, 2), EAAAxis::Y, World.Timber, Case.bDoor));
		const int32 Vent = World.Heat.AddOpening(FAAOpening::OnFaces(Box(2, 2, 4, 4, 3, 5), EAAAxis::Z, World.Timber, Case.bVent));
		const FAAOpening& DoorIs = World.Heat.GetOpening(Door);
		const FAAOpening& VentIs = World.Heat.GetOpening(Vent);
		TestTrue(TEXT("The door: 2 m2, 2 m high, its middle at 1 m"), DoorIs.Area == 2.0 && DoorIs.Height == 2.0 && DoorIs.Middle == 1.0);
		TestTrue(TEXT("The vent: 2 m2, flat, at 4 m"), VentIs.Area == 2.0 && VentIs.Height == 0.0 && VentIs.Middle == 4.0);
		World.Heat.SetTemperature(Box(0, 0, 0, 6, 6, 4), static_cast<float>(Case.Inside + ZeroCelsius));
		const double Inside = World.Heat.GetRoom(0).MeanKelvin;
		const double Outside = World.Heat.GetParams().AmbientTemperature;
		World.Heat.Step(0.1f);
		TArray<FHole> Holes;
		if (Case.bDoor)
		{
			Holes.Add(DoorHole);
		}
		if (Case.bVent)
		{
			Holes.Add(VentHole);
		}
		const FAARoom& Room = World.Heat.GetRoom(0);
		const double Air = AirByHand(Holes, Inside, Outside);
		const double Exact = AirByHand(Holes, Inside, Outside, 0.001);
		const double Watts = WattsOf(Air, Inside, Outside);
		AddInfo(FString::Printf(TEXT("%s: %.4f m3/s and %.0f W (by hand %.4f and %.0f; with strips of 1 mm %.4f)"), Case.Name, Room.OutdoorAir, Room.WattsThroughOpenings, Air, Watts, Exact));
		TestEqual(FString::Printf(TEXT("%s: the air, m3/s"), Case.Name), Room.OutdoorAir, Air, 1.0e-6 * FMath::Max(Air, 1.0));
		TestEqual(FString::Printf(TEXT("%s: the heat with it, W into the room"), Case.Name), Room.WattsThroughOpenings, Watts, 1.0e-4 * FMath::Max(FMath::Abs(Watts), 1.0));
		TestEqual(FString::Printf(TEXT("%s: strips of 0.125 m are fine enough"), Case.Name), Air, Exact, 0.02 * Exact);
		TestEqual(FString::Printf(TEXT("%s: booked"), Case.Name), World.Heat.GetBooks().ThroughOpenings, -Room.WattsThroughOpenings * static_cast<double>(0.1f), 1.0e-6 * FMath::Max(FMath::Abs(Watts), 1.0));
		if (Case.bDoor && !Case.bVent && Case.Inside != Case.Outside)
		{
			// For a single opening the rule comes down to Q = 0.2 A sqrt(g H dT / T).
			const double Known = 0.2 * 2.0 * std::sqrt(Gravity * 2.0 * FMath::Abs(Inside - Outside) / (0.5 * (Inside + Outside)));
			TestEqual(FString::Printf(TEXT("%s: 0.2 A sqrt(g H dT / T)"), Case.Name), Room.OutdoorAir, Known, 0.02 * Known);
		}
		if (Holes.Num() == 0 || (Case.bVent && !Case.bDoor) || Case.Inside == Case.Outside)
		{
			TestEqual(FString::Printf(TEXT("%s: nothing passes"), Case.Name), Room.OutdoorAir, 0.0);
			TestEqual(FString::Printf(TEXT("%s: and no heat"), Case.Name), Room.WattsThroughOpenings, 0.0);
		}
		TestEqual(FString::Printf(TEXT("%s: the books"), Case.Name), World.BooksOff(), 0.0, 1.0e-12);
	}
	return true;
}

/**
 * Doors between rooms. The air that goes one way comes back the other: 0.2 A sqrt(g H dT / T), what one room loses
 * the other gets, and none of it is outdoor air. Three rooms in a row, each with a door to the next and one
 * to outdoors. And what opens on nothing passes nothing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsDoorsTest, "AASim.Rooms.DoorsBetweenRooms", AASimTests::Flags)
bool FAARoomsDoorsTest::RunTest(const FString& Parameters)
{
	FWorld World;
	if (!World.Init(*this, RoomParams(-20.0)))
	{
		return false;
	}
	FAAHeatWorld& Heat = World.Heat;
	World.Hut(FIntVector(0, 0, 0), 12, 4, 3, World.Brick);
	Heat.SetWalls(Box(4, 0, 0, 5, 4, 3), EAAAxis::X, World.Brick);
	Heat.SetWalls(Box(8, 0, 0, 9, 4, 3), EAAAxis::X, World.Brick);
	TestEqual(TEXT("Three rooms"), Heat.NumRooms(), 3);
	const int32 First = Heat.AddOpening(FAAOpening::OnFaces(Box(4, 1, 0, 5, 2, 2), EAAAxis::X, World.Timber, true));
	const int32 Second = Heat.AddOpening(FAAOpening::OnFaces(Box(8, 2, 0, 9, 4, 2), EAAAxis::X, World.Timber, true));
	const double Celsius[3] = { 30.0, 10.0, -5.0 };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		TestEqual(TEXT("Rooms are numbered by their cells"), Heat.GetRoomAt(FIntVector(4 * Index, 0, 0)), Index);
		Heat.SetTemperature(Box(4 * Index, 0, 0, 4 * Index + 4, 4, 3), static_cast<float>(Celsius[Index] + ZeroCelsius));
	}
	const auto Watts = [](double Area, double Height, double A, double B)
	{
		const double Middle = 0.5 * (A + B);
		return 0.2 * Area * std::sqrt(Gravity * Height * FMath::Abs(A - B) / Middle) * 353.0 / Middle * 1005.0 * (A - B);
	};
	double Kelvin[3];
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Kelvin[Index] = Heat.GetRoom(Index).MeanKelvin;
	}
	Heat.Step(0.1f);
	const double FromFirst = Watts(2.0, 2.0, Kelvin[0], Kelvin[1]);
	const double FromSecond = Watts(4.0, 2.0, Kelvin[1], Kelvin[2]);
	AddInfo(FString::Printf(TEXT("30 C to 10 C through 2 m2: %.0f W (by hand %.0f); 10 C to -5 C through 4 m2: %.0f W (by hand %.0f)"), -Heat.GetRoom(0).WattsThroughOpenings, FromFirst, Heat.GetRoom(2).WattsThroughOpenings, FromSecond));
	TestEqual(TEXT("The warmest gives"), Heat.GetRoom(0).WattsThroughOpenings, -FromFirst, 1.0e-5 * FromFirst);
	TestEqual(TEXT("The one between takes and gives"), Heat.GetRoom(1).WattsThroughOpenings, FromFirst - FromSecond, 1.0e-5 * FromFirst);
	TestEqual(TEXT("The coldest takes"), Heat.GetRoom(2).WattsThroughOpenings, FromSecond, 1.0e-5 * FromSecond);
	TestEqual(TEXT("None of it outdoor air"), Heat.GetRoom(0).OutdoorAir + Heat.GetRoom(1).OutdoorAir + Heat.GetRoom(2).OutdoorAir, 0.0);
	TestEqual(TEXT("...nor lost"), Heat.GetBooks().ThroughOpenings, 0.0);
	TestEqual(TEXT("The books"), World.BooksOff(), 0.0, 1.0e-12);

	// The last one gets a door to outdoors as well.
	const int32 Out = Heat.AddOpening(FAAOpening::OnFaces(Box(12, 1, 0, 13, 2, 2), EAAAxis::X, World.Timber, true));
	TestTrue(TEXT("The outer door leads outdoors"), Heat.GetOpening(Out).RoomLow == 2 && Heat.GetOpening(Out).RoomHigh == -1);
	World.Run(200.0);
	const double After[3] = { World.RoomCelsius(FIntVector(0, 0, 0)), World.RoomCelsius(FIntVector(4, 0, 0)), World.RoomCelsius(FIntVector(8, 0, 0)) };
	AddInfo(FString::Printf(TEXT("After 200 s with a door to outdoors: %.2f, %.2f, %.2f C"), After[0], After[1], After[2]));
	TestTrue(TEXT("Warmer the farther from the open door"), After[0] > After[1] && After[1] > After[2] && After[2] > -20.0);
	TestTrue(TEXT("Only the last room gets outdoor air"), Heat.GetRoom(2).OutdoorAir > 0.0 && Heat.GetRoom(0).OutdoorAir == 0.0 && Heat.GetRoom(1).OutdoorAir == 0.0);
	TestEqual(TEXT("The books after that"), World.BooksOff(), 0.0, 1.0e-10);

	// The wall between two rooms goes: the door in the next one now joins the larger room to the third.
	Heat.ClearWalls(Box(4, 0, 0, 5, 4, 3), EAAAxis::X);
	TestEqual(TEXT("A door left standing in the middle joins nothing: the same room on both sides"), Heat.GetOpening(First).RoomLow, Heat.GetOpening(First).RoomHigh);
	const double Before = Heat.GetBooks().ThroughOpenings;
	Heat.SetOpeningOpen(Second, false);
	Heat.SetOpeningOpen(Out, false);
	World.Run(1.0);
	TestEqual(TEXT("...and passes nothing"), Heat.GetRoom(0).WattsThroughOpenings, 0.0);
	TestEqual(TEXT("...nothing is booked"), Heat.GetBooks().ThroughOpenings, Before);
	// A door in a free-standing wall outdoors.
	const int32 Folly = Heat.AddOpening(FAAOpening::OnFaces(Box(30, 0, 0, 31, 1, 2), EAAAxis::X, World.Steel, true));
	World.Run(1.0);
	TestTrue(TEXT("A door outdoors has outdoors on both sides"), Heat.GetOpening(Folly).RoomLow == -1 && Heat.GetOpening(Folly).RoomHigh == -1);
	TestEqual(TEXT("...and lets nothing out"), Heat.GetBooks().ThroughOpenings, Before);

	// Air falls as well as rises: two storeys with a hatch pass nothing through it in this model (it has no height), only by conduction.
	const int32 Hatch = Heat.AddOpening(FAAOpening::OnFaces(Box(1, 1, 3, 2, 2, 4), EAAAxis::Z, World.Timber, true));
	Heat.SetWallsAround(Box(0, 0, 3, 4, 4, 6), World.Timber);
	TestTrue(TEXT("A hatch joins the room below and the one above"), Heat.GetOpening(Hatch).RoomLow == 0 && Heat.GetOpening(Hatch).RoomHigh == Heat.GetRoomAt(FIntVector(0, 0, 3)));
	World.Run(1.0);
	TestEqual(TEXT("...and passes no air: it has no height"), Heat.GetRoom(0).WattsThroughOpenings, 0.0);
	return true;
}

/**
 * The most that openings replace in one substep is a quarter of the room's air: a cupboard with a barn door comes
 * to the outdoor temperature without swinging past it, at any step.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsSmallRoomTest, "AASim.Rooms.SmallRoomLargeDoor", AASimTests::Flags)
bool FAARoomsSmallRoomTest::RunTest(const FString& Parameters)
{
	for (const float Dt : { 0.02f, 0.1f, 0.5f })
	{
		FAAHeatParams Params = RoomParams(-20.0);
		FWorld World;
		if (!World.Init(*this, Params))
		{
			return false;
		}
		// Two cells of air, and a door as large as its side: 2 m2 by the box, 20 by hand.
		World.Heat.SetWallsAround(Box(0, 0, 0, 1, 1, 2), World.Brick);
		FAAOpening Door = FAAOpening::OnFaces(Box(0, 0, 0, 1, 1, 2), EAAAxis::X, World.Steel, true);
		Door.Area = 20.0;
		TestTrue(TEXT("A door may be larger than its faces"), World.Heat.AddOpening(Door) >= 0);
		World.Heat.SetTemperature(Box(0, 0, 0, 1, 1, 2), 373.15f);
		const double Outside = World.Heat.GetParams().AmbientTemperature;
		double Last = World.Heat.GetRoom(0).MeanKelvin;
		bool bSwung = false;
		double MostShare = 0.0;
		for (int32 Step = 0; Step < 200; ++Step)
		{
			World.Heat.Step(Dt);
			const FAARoom& Room = World.Heat.GetRoom(0);
			const double Now = Room.MeanKelvin;
			bSwung |= Now < Outside - 1.0e-9 || Now > Last + 0.05;  // walls give a little back
			// m3 of air per substep, times the time scale and its density over the room's own
			MostShare = FMath::Max(MostShare, -Room.WattsThroughOpenings * Dt / World.Heat.GetStats().Substeps / (World.Heat.GetHeatCapacity(Box(0, 0, 0, 1, 1, 2)) * FMath::Max(Last - Outside, 1.0e-6)));
			Last = Now;
		}
		TestFalse(FString::Printf(TEXT("Steps of %.2f s: it goes down to the outdoor temperature and not past it"), Dt), bSwung);
		TestTrue(FString::Printf(TEXT("Steps of %.2f s: at most a quarter of the air a substep"), Dt), MostShare <= 0.25 + 1.0e-6);
		TestTrue(FString::Printf(TEXT("Steps of %.2f s: the limit was met"), Dt), Dt < 0.05f || MostShare > 0.2);
		TestEqual(FString::Printf(TEXT("Steps of %.2f s: the books"), Dt), World.BooksOff(), 0.0, 1.0e-10);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
