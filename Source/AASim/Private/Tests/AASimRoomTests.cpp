#include "AASimRoomTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, stage A2: worlds with rooms. What is simulated, the films, floors and grounds heat passes,
// walls that hold heat, sleeping and the energy books.

using namespace AASimRoomTests;

/**
 * Step by step against the reference program of the spec's tables (written independently, in Python):
 * the brick room of table 1 with a 10 kW heater, shut and with its door open. It is the same model, so the
 * numbers agree to the last digit it printed.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARoomsReferenceTest, "AASim.Rooms.StepByStepAgainstTheReference", AASimTests::Flags)
bool FAARoomsReferenceTest::RunTest(const FString& Parameters)
{
	struct FRow
	{
		double Seconds, Mean, Heater, Above, Corner, SlabMiddle, SlabCorner, Walls, Floor, Flow, Opening;
	};
	const FRow Shut[] = {
		{ 0.1, -20.0000, -19.2653, -20.0000, -20.0000, -20.0000, -20.0000, 0.0, 0.0, 0.0, 0.0 },
		{ 0.2, -19.9993, -18.5330, -19.9805, -20.0000, -20.0000, -20.0000, 0.0, 0.0, 0.0, 0.0 },
		{ 1.0, -19.9708, -12.7573, -19.6921, -19.9992, -20.0000, -20.0000, 0.0, 0.0, 0.0, 0.0 },
		{ 10.0, -17.9826, 43.5007, -14.2456, -18.5599, -19.9980, -20.0000, 0.0, 0.0, 0.0, 0.0 },
		{ 100.0, -3.6591, 221.9972, 11.6031, -6.8241, -19.8982, -19.9940, 0.0, 0.0, 0.0, 0.0 },
		{ 3600.0, 17.3321, 257.6147, 33.8236, 14.4779, -15.0716, -19.3569, 0.0, 571.1, 0.0, 0.0 },
		{ 7200.0, 19.7621, 260.1004, 36.2604, 16.9286, -11.2136, -18.5626, 0.0, 589.3, 0.0, 0.0 },
	};
	const FRow Open[] = {
		{ 1.0, -19.9709, -12.7573, -19.6923, -19.9992, 0.0, 0.0, 0.0, 0.0, 0.0191, 0.8 },
		{ 10.0, -18.1647, 43.4800, -14.5029, -18.7218, 0.0, 0.0, 0.0, 51.6, 0.1511, 387.3 },
		{ 100.0, -10.5216, 215.7592, 3.3839, -12.7865, 0.0, 0.0, 0.0, 224.7, 0.3409, 4444.7 },
		{ 3600.0, -7.1891, 231.2557, 7.1468, -8.7411, 0.0, 0.0, 0.0, 265.4, 0.3950, 6916.9 },
		{ 7200.0, -7.1114, 231.3539, 7.2159, -8.6422, 0.0, 0.0, 0.0, 261.0, 0.3962, 6978.4 },
	};
	for (const bool bOpen : { false, true })
	{
		FWorld World;
		if (!World.Init(*this, RoomParams(-20.0, -20.0)))
		{
			return false;
		}
		World.Hut(FIntVector(0, 0, 0), 6, 6, 4, World.Brick);
		if (bOpen)
		{
			TestEqual(TEXT("The door is in"), World.Heat.AddOpening(FAAOpening::OnFaces(Box(3, 0, 0, 4, 1, 2), EAAAxis::Y, World.Brick, true)), 0);
		}
		TestEqual(TEXT("The heater is in"), World.Machine(Box(2, 2, 0, 3, 3, 1), 10000.0, 100.0), 0);
		TestEqual(TEXT("There is one room"), World.Heat.NumRooms(), 1);
		int32 Done = 0;
		for (const FRow& Row : bOpen ? MakeArrayView(Open) : MakeArrayView(Shut))
		{
			for (; Done < FMath::RoundToInt32(Row.Seconds * 10.0); ++Done)
			{
				World.Heat.Step(0.1f);
			}
			const FString What = FString::Printf(TEXT("%s after %.1f s: "), bOpen ? TEXT("Open") : TEXT("Shut"), Row.Seconds);
			const FAARoom& Room = World.Heat.GetRoom(0);
			AddInfo(FString::Printf(TEXT("%smean %.4f, heater %.4f, above it %.4f, corner %.4f, slab %.4f and %.4f, W: machines %.1f, walls %.1f, floor %.1f, openings %.1f, %.4f m3/s"), *What,
				Room.MeanKelvin - ZeroCelsius, World.Celsius(FIntVector(2, 2, 0)), World.Celsius(FIntVector(2, 2, 1)), World.Celsius(FIntVector(0, 0, 3)),
				World.Celsius(FIntVector(2, 2, -1)), World.Celsius(FIntVector(0, 0, -1)), Room.WattsFromMachines, Room.WattsThroughWalls, Room.WattsThroughFloor, Room.WattsThroughOpenings, Room.OutdoorAir));
			TestEqual(*(What + TEXT("mean of the air")), Room.MeanKelvin - ZeroCelsius, Row.Mean, 0.0002);
			TestEqual(*(What + TEXT("heater")), World.Celsius(FIntVector(2, 2, 0)), Row.Heater, 0.0005);
			TestEqual(*(What + TEXT("air above the heater")), World.Celsius(FIntVector(2, 2, 1)), Row.Above, 0.0002);
			TestEqual(*(What + TEXT("air in the far corner")), World.Celsius(FIntVector(0, 0, 3)), Row.Corner, 0.0002);
			if (!bOpen)
			{
				TestEqual(*(What + TEXT("slab under the heater")), World.Celsius(FIntVector(2, 2, -1)), Row.SlabMiddle, 0.0002);
				TestEqual(*(What + TEXT("slab in the corner")), World.Celsius(FIntVector(0, 0, -1)), Row.SlabCorner, 0.0002);
			}
			else
			{
				// The flow it printed is that of the state after the step; ours is the one the step was made with.
				TestEqual(*(What + TEXT("m3/s through the door")), Room.OutdoorAir, Row.Flow, Row.Seconds < 50.0 ? 0.0025 : 0.0005);
			}
			if (Row.Floor != 0.0)
			{
				TestEqual(*(What + TEXT("W into the floor")), -Room.WattsThroughFloor, Row.Floor, Row.Seconds < 50.0 ? 1.0 : 0.2);
			}
			if (Row.Opening > 100.0)
			{
				TestEqual(*(What + TEXT("W out of the door")), -Room.WattsThroughOpenings, Row.Opening, Row.Seconds < 50.0 ? 10.0 : 2.0);
			}
		}
		TestEqual(TEXT("The books close"), World.BooksOff(), 0.0, 1.0e-9);
		TestEqual(TEXT("One substep was enough"), World.Heat.GetStats().Substeps, 1);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
