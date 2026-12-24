#include "AASimFluid.h"
#include "AASimScenarios.h"
#include "AASimTestCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// Rates are m3/min, volumes m3, heights m. Tolerances are stated at each check and listed in
// docs/reports/002-sim-core.md.

namespace
{
	using namespace AASimTests;

	constexpr float FluidTick = 0.1f;

	bool LoadFluids(FAutomationTestBase& Test, FAAFluidTable& Table)
	{
		FString Error;
		if (!Table.LoadDefault(Error))
		{
			Test.AddError(FString::Printf(TEXT("Data/fluids.json did not load: %s"), *Error));
			return false;
		}
		return true;
	}

	/** Largest imbalance (m3/min) at any junction: what flows in must flow out. */
	double WorstJunctionImbalance(const FAAFluidSystem& System)
	{
		TArray<double> Net;
		Net.SetNumZeroed(System.NumNodes());
		for (int32 Index = 0; Index < System.NumSegments(); ++Index)
		{
			const FAAFluidSegment& Segment = System.GetSegment(Index);
			if (Segment.bAlive)
			{
				Net[Segment.A] -= Segment.Flow;
				Net[Segment.B] += Segment.Flow;
			}
		}
		double Worst = 0.0;
		for (int32 Index = 0; Index < System.NumNodes(); ++Index)
		{
			const FAAFluidNode& Node = System.GetNode(Index);
			if (!Node.bAlive)
			{
				continue;
			}
			double Expected = 0.0;  // net inflow through pipes that the node itself accounts for
			if (Node.Kind == EAAFluidNodeKind::Source)
			{
				Expected = -Node.Flow;
			}
			else if (Node.Kind == EAAFluidNodeKind::Sink)
			{
				Expected = Node.Flow;
			}
			else if (Node.Kind == EAAFluidNodeKind::Buffer)
			{
				Expected = Node.Fill - Node.Drain;
			}
			Worst = FMath::Max(Worst, FMath::Abs(Net[Index] - Expected));
		}
		return Worst;
	}

	/** Largest amount (m3/min) by which any segment exceeds its capacity. */
	double WorstOverCapacity(const FAAFluidSystem& System)
	{
		double Worst = 0.0;
		for (int32 Index = 0; Index < System.NumSegments(); ++Index)
		{
			const FAAFluidSegment& Segment = System.GetSegment(Index);
			if (Segment.bAlive)
			{
				Worst = FMath::Max(Worst, FMath::Abs(Segment.Flow) - Segment.Capacity);
				if (Segment.bPump)
				{
					Worst = FMath::Max(Worst, -Segment.Flow);  // a pump never runs backwards
				}
			}
		}
		return Worst;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidTableTest, "AASim.Fluid.FluidsLoad", AASimTests::Flags)
bool FAAFluidTableTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	const int32 Water = Table.Find(TEXT("water"));
	const int32 Oil = Table.Find(TEXT("coolant_oil"));
	TestTrue(TEXT("water and coolant_oil exist"), Water >= 0 && Oil >= 0);
	if (Water < 0 || Oil < 0)
	{
		return false;
	}
	TestEqual(TEXT("Water density"), Table[Water].Density, 1000.0, 1e-9);
	TestEqual(TEXT("Specific heats keep their real ratio"), Table[Water].SpecificHeat / Table[Oil].SpecificHeat, 4186.0 / 1900.0, 1e-9);
	TestEqual(TEXT("The scale factor is applied"), Table[Water].SpecificHeat, 4186.0 / Table.TimeScale, 1e-9);

	FAAFluidTable Bad;
	FString Error;
	TestFalse(TEXT("A fluid without a density is refused"), Bad.LoadFromJsonString(TEXT("{ \"fluids\": [ { \"name\": \"x\", \"specificHeat\": 1 } ] }"), Error));
	return true;
}

/**
 * Mass conservation. Tolerances: every tick, in = out at every node within 1e-9 m3/min; over the
 * run, produced - consumed = change of stored volume within 1e-9 of the volume produced.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidMassTest, "AASim.Fluid.MassConserved", AASimTests::Flags)
bool FAAFluidMassTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	FAAFluidSystem System;
	System.Init(Table);
	const int32 Source = System.AddSource(0, 0.0, 300.0, 10.0, 300.0);
	const int32 J1 = System.AddJunction(0, 0.0);
	const int32 J2 = System.AddJunction(0, 5.0);
	const int32 Tank = System.AddBuffer(0, 0.0, 20.0, 5.0, 290.0);
	const int32 SinkA = System.AddSink(0, 0.0, 100.0);
	const int32 SinkB = System.AddSink(0, 0.0, 150.0);
	const int32 SinkC = System.AddSink(0, 5.0, 90.0);
	System.AddPipe(Source, J1, 300.0, 10.0);
	System.AddPipe(J1, SinkA, 120.0, 8.0);
	System.AddPipe(J1, Tank, 200.0, 6.0);
	System.AddPipe(Tank, SinkB, 150.0, 12.0);
	System.AddPipe(J1, J2, 100.0, 7.0);
	System.AddPipe(J2, SinkC, 100.0, 4.0);
	System.AddPipe(J2, Tank, 80.0, 9.0);   // a loop through the tank

	const double VolumeBefore = System.GetTotalVolume();
	double WorstImbalance = 0.0;
	double WorstOver = 0.0;
	for (int32 Step = 0; Step < 3000; ++Step)
	{
		if (Step == 1000)
		{
			System.SetNodeRate(Source, 120.0);  // now too little: the tank has to help
		}
		if (Step == 2000)
		{
			System.SetNodeEnabled(SinkB, false);
		}
		System.Step(FluidTick);
		WorstImbalance = FMath::Max(WorstImbalance, WorstJunctionImbalance(System));
		WorstOver = FMath::Max(WorstOver, WorstOverCapacity(System));
	}
	const double Produced = System.GetVolumeProduced();
	const double Consumed = System.GetVolumeConsumed();
	const double Stored = System.GetTotalVolume() - VolumeBefore;
	AddInfo(FString::Printf(TEXT("produced %.6f m3, consumed %.6f m3, stored %.6f m3, mismatch %.3e m3; worst node imbalance %.3e m3/min"),
		Produced, Consumed, Stored, Produced - Consumed - Stored, WorstImbalance));
	TestTrue(TEXT("Something flowed"), Produced > 100.0);
	TestTrue(TEXT("In = out at every node, every tick (1e-9 m3/min)"), WorstImbalance <= 1.0e-9);
	TestTrue(TEXT("Produced - consumed = stored (1e-9 relative)"), FMath::Abs(Produced - Consumed - Stored) <= 1.0e-9 * Produced);
	TestTrue(TEXT("No segment was over capacity"), WorstOver <= 1.0e-9);
	return true;
}

/** Capacity limits. Tolerance: 1e-9 m3/min. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidCapacityTest, "AASim.Fluid.CapacityLimits", AASimTests::Flags)
bool FAAFluidCapacityTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	// A wide source and a hungry sink joined through one narrow pipe.
	FAAFluidSystem System;
	System.Init(Table);
	const int32 Source = System.AddSource(0, 0.0, 600.0, 10.0, 300.0);
	const int32 J1 = System.AddJunction(0, 0.0);
	const int32 J2 = System.AddJunction(0, 0.0);
	const int32 Sink = System.AddSink(0, 0.0, 600.0);
	System.AddPipe(Source, J1, 600.0, 5.0);
	const int32 Narrow = System.AddPipe(J1, J2, 120.0, 5.0);
	System.AddPipe(J2, Sink, 500.0, 5.0);
	System.Step(FluidTick);
	TestEqual(TEXT("The narrow pipe carries exactly its capacity"), System.GetSegment(Narrow).Flow, 120.0, 1.0e-9);
	TestEqual(TEXT("The sink gets what the narrow pipe lets through"), System.GetNode(Sink).Flow, 120.0, 1.0e-9);
	TestEqual(TEXT("The source makes no more than can leave"), System.GetNode(Source).Flow, 120.0, 1.0e-9);

	// Two narrow pipes side by side carry twice as much.
	System.AddPipe(J1, J2, 120.0, 5.0);
	System.Step(FluidTick);
	TestEqual(TEXT("A second pipe in parallel doubles the throughput"), System.GetNode(Sink).Flow, 240.0, 1.0e-9);

	// A big mixed network never breaks a limit.
	FAAFluidSystem Bench;
	AAScenarios::BuildFluidBench(Bench, Table, 3);
	double WorstOver = 0.0;
	double WorstImbalance = 0.0;
	for (int32 Step = 0; Step < 200; ++Step)
	{
		Bench.Step(FluidTick);
		WorstOver = FMath::Max(WorstOver, WorstOverCapacity(Bench));
		WorstImbalance = FMath::Max(WorstImbalance, WorstJunctionImbalance(Bench));
	}
	TestTrue(TEXT("Benchmark network: no segment over capacity"), WorstOver <= 1.0e-9);
	TestTrue(TEXT("Benchmark network: in = out at every node"), WorstImbalance <= 1.0e-9);
	TestTrue(TEXT("Benchmark network: fluid is delivered"), Bench.GetVolumeConsumed() > 0.0);
	return true;
}

/**
 * A buffer fills then drains. Source 120, tank of 10 m3, sink 60: the tank gains 0.1 m3 per tick
 * and is full after 100 ticks; with the source off it empties in 100 ticks.
 * Tolerance: +-1 tick on both times, 1e-9 on volumes and rates.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidBufferTest, "AASim.Fluid.BufferFillsThenDrains", AASimTests::Flags)
bool FAAFluidBufferTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	FAAFluidSystem System;
	System.Init(Table);
	const int32 Source = System.AddSource(0, 0.0, 120.0, 10.0, 300.0);
	const int32 Tank = System.AddBuffer(0, 0.0, 10.0, 0.0, 300.0);
	const int32 Sink = System.AddSink(0, 0.0, 60.0);
	System.AddPipe(Source, Tank, 300.0, 5.0);
	System.AddPipe(Tank, Sink, 300.0, 5.0);

	int32 FullAt = -1;
	bool bOrderly = true;
	double Previous = 0.0;
	for (int32 Step = 1; Step <= 150; ++Step)
	{
		System.Step(FluidTick);
		const double Volume = System.GetNode(Tank).Volume;
		bOrderly &= Volume >= Previous - 1e-12 && Volume <= 10.0 + 1e-12;
		bOrderly &= FMath::Abs(System.GetNode(Sink).Flow - 60.0) <= 1.0e-9;  // the sink is served throughout
		Previous = Volume;
		if (FullAt < 0 && Volume >= 10.0 - 1.0e-9)
		{
			FullAt = Step;
		}
		if (FullAt < 0)
		{
			bOrderly &= FMath::Abs(System.GetNode(Source).Flow - 120.0) <= 1.0e-9;  // filling: the source runs flat out
		}
	}
	TestTrue(TEXT("While filling: volume only rises, the sink gets 60 and the source makes 120"), bOrderly);
	TestTrue(TEXT("The tank is full after 100 ticks (+-1)"), FullAt >= 99 && FullAt <= 101);
	TestEqual(TEXT("A full tank holds exactly its capacity"), System.GetNode(Tank).Volume, 10.0, 1.0e-9);
	TestEqual(TEXT("With the tank full the source is held back to what the sink takes"), System.GetNode(Source).Flow, 60.0, 1.0e-9);

	System.SetNodeEnabled(Source, false);
	int32 EmptyAfter = -1;
	bool bDrainOrderly = true;
	Previous = System.GetNode(Tank).Volume;
	for (int32 Step = 1; Step <= 150; ++Step)
	{
		System.Step(FluidTick);
		const double Volume = System.GetNode(Tank).Volume;
		bDrainOrderly &= Volume <= Previous + 1e-12 && Volume >= 0.0;
		Previous = Volume;
		if (EmptyAfter < 0)
		{
			if (Volume <= 1.0e-9)
			{
				EmptyAfter = Step;
			}
			else
			{
				bDrainOrderly &= FMath::Abs(System.GetNode(Sink).Flow - 60.0) <= 1.0e-9;  // draining: the tank feeds the sink
			}
		}
		else
		{
			bDrainOrderly &= System.GetNode(Sink).Flow == 0.0;  // empty: nothing left to give
		}
	}
	AddInfo(FString::Printf(TEXT("full after %d ticks, empty %d ticks after the source stopped"), FullAt, EmptyAfter));
	TestTrue(TEXT("While draining: volume only falls, the sink gets 60 until the tank is empty, then nothing"), bDrainOrderly);
	TestTrue(TEXT("The tank is empty after 100 ticks (+-1)"), EmptyAfter >= 99 && EmptyAfter <= 101);
	TestEqual(TEXT("Everything made was either consumed or is still in the pipes"),
		System.GetVolumeProduced() - System.GetVolumeConsumed(), 0.0, 1.0e-6);
	return true;
}

/** A pump lifting fluid up a height. Tolerance: 1e-9 m3/min. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidPumpTest, "AASim.Fluid.PumpLiftsFluid", AASimTests::Flags)
bool FAAFluidPumpTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	// Source at ground level with 5 m of head; the pipe climbs to 25 m and comes back down to a sink.
	struct FBuilt
	{
		FAAFluidSystem System;
		int32 Sink = -1;
		int32 Climb = -1;
	};
	auto Build = [&](FBuilt& Out, double PumpHead, double PumpRate, double SourceHead)
	{
		FAAFluidSystem& System = Out.System;
		System.Init(Table);
		const int32 Source = System.AddSource(0, 0.0, 100.0, SourceHead, 300.0);
		const int32 Low = System.AddJunction(0, 0.0);
		const int32 AfterPump = System.AddJunction(0, 0.0);
		const int32 Top = System.AddJunction(0, 25.0);
		Out.Sink = System.AddSink(0, 0.0, 100.0);
		System.AddPipe(Source, Low, 200.0, 5.0);
		if (PumpRate > 0.0)
		{
			System.AddPump(Low, AfterPump, PumpRate, PumpHead);
		}
		else
		{
			System.AddPipe(Low, AfterPump, 200.0, 1.0);
		}
		Out.Climb = System.AddPipe(AfterPump, Top, 200.0, 25.0);
		System.AddPipe(Top, Out.Sink, 200.0, 25.0);
		System.Step(FluidTick);
	};

	{
		FBuilt NoPump;
		Build(NoPump, 0.0, 0.0, 5.0);
		TestEqual(TEXT("5 m of head cannot climb 25 m"), NoPump.System.GetNode(NoPump.Sink).Flow, 0.0);
		TestEqual(TEXT("The climbing pipe reports its height change"), NoPump.System.GetSegmentHeightChange(NoPump.Climb), 25.0, 1.0e-12);
	}
	{
		FBuilt Weak;
		Build(Weak, 20.0, 100.0, 5.0);
		TestEqual(TEXT("A 20 m pump cannot lift fluid 25 m"), Weak.System.GetNode(Weak.Sink).Flow, 0.0);
	}
	{
		FBuilt Strong;
		Build(Strong, 30.0, 100.0, 5.0);
		TestEqual(TEXT("A 30 m pump lifts it, and the fluid comes down the far side"), Strong.System.GetNode(Strong.Sink).Flow, 100.0, 1.0e-9);
	}
	{
		FBuilt Exact;
		Build(Exact, 25.0, 100.0, 5.0);
		TestEqual(TEXT("A pump whose head equals the climb is just enough"), Exact.System.GetNode(Exact.Sink).Flow, 100.0, 1.0e-9);
	}
	{
		FBuilt Small;
		Build(Small, 30.0, 60.0, 5.0);
		TestEqual(TEXT("A pump limits the flow to its own rate"), Small.System.GetNode(Small.Sink).Flow, 60.0, 1.0e-9);
	}
	{
		FBuilt HighSource;
		Build(HighSource, 0.0, 0.0, 30.0);
		TestEqual(TEXT("A source with 30 m of head needs no pump"), HighSource.System.GetNode(HighSource.Sink).Flow, 100.0, 1.0e-9);
	}

	// Pumps stack by position: 20 m, then another 20 m pump placed at 18 m, reaches 35 m.
	for (const bool bSecondPump : { false, true })
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 Source = System.AddSource(0, 0.0, 100.0, 5.0, 300.0);
		const int32 A = System.AddJunction(0, 0.0);
		const int32 B = System.AddJunction(0, 18.0);
		const int32 C = System.AddJunction(0, 18.0);
		const int32 Sink = System.AddSink(0, 35.0, 100.0);
		System.AddPump(Source, A, 100.0, 20.0);
		System.AddPipe(A, B, 200.0, 18.0);
		if (bSecondPump)
		{
			System.AddPump(B, C, 100.0, 20.0);
		}
		else
		{
			System.AddPipe(B, C, 200.0, 1.0);
		}
		System.AddPipe(C, Sink, 200.0, 17.0);
		System.Step(FluidTick);
		TestEqual(bSecondPump ? TEXT("Two pumps, the second at 18 m, reach 35 m") : TEXT("One 20 m pump does not reach 35 m"),
			System.GetNode(Sink).Flow, bSecondPump ? 100.0 : 0.0, 1.0e-9);
	}

	// A pump with nothing to deliver still turns a closed loop.
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 A = System.AddJunction(0, 0.0);
		const int32 B = System.AddJunction(0, 0.0);
		const int32 C = System.AddJunction(0, 6.0);
		const int32 Pump = System.AddPump(A, B, 90.0, 10.0);
		const int32 Up = System.AddPipe(B, C, 120.0, 10.0);
		const int32 Down = System.AddPipe(C, A, 120.0, 10.0);
		System.Step(FluidTick);
		TestEqual(TEXT("A closed loop turns at the pump's rate"), System.GetSegment(Pump).Flow, 90.0, 1.0e-9);
		TestEqual(TEXT("The same flow goes all the way round"), System.GetSegment(Down).Flow, 90.0, 1.0e-9);
		System.RemoveSegment(Up);
		System.Step(FluidTick);
		TestEqual(TEXT("Break the loop and it stops"), System.GetSegment(Pump).Flow, 0.0);
	}
	return true;
}

/**
 * A split junction shares flow evenly and deterministically.
 * Tolerance: none for the even splits (30 and 30 exactly), 1e-9 m3/min otherwise.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidSplitTest, "AASim.Fluid.SplitSharesEvenly", AASimTests::Flags)
bool FAAFluidSplitTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}

	// One source of 60, one junction, sinks that each ask for the given amount.
	auto Shares = [&](const TArray<double>& Demands, bool bReverseOrder)
	{
		FAAFluidSystem System;
		System.Init(Table);
		TArray<int32> Sinks;
		const int32 Count = Demands.Num();
		// Build the sinks first or last, and in either order: the shares must not care.
		if (bReverseOrder)
		{
			for (int32 Index = Count - 1; Index >= 0; --Index)
			{
				Sinks.Insert(System.AddSink(0, 0.0, Demands[Index]), 0);
			}
		}
		const int32 Source = System.AddSource(0, 0.0, 60.0, 10.0, 300.0);
		const int32 Junction = System.AddJunction(0, 0.0);
		if (!bReverseOrder)
		{
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Sinks.Add(System.AddSink(0, 0.0, Demands[Index]));
			}
		}
		System.AddPipe(Source, Junction, 300.0, 5.0);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Slot = bReverseOrder ? Count - 1 - Index : Index;
			System.AddPipe(Junction, Sinks[Slot], 300.0, 5.0);
		}
		System.Step(FluidTick);
		TArray<double> Result;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Result.Add(System.GetNode(Sinks[Index]).Flow);
		}
		return Result;
	};

	for (const bool bReverse : { false, true })
	{
		const TArray<double> Two = Shares({ 60.0, 60.0 }, bReverse);
		TestTrue(TEXT("Two equal sinks get exactly 30 each"), Two[0] == 30.0 && Two[1] == 30.0);

		const TArray<double> Three = Shares({ 60.0, 60.0, 60.0 }, bReverse);
		TestTrue(TEXT("Three equal sinks get exactly 20 each"), Three[0] == 20.0 && Three[1] == 20.0 && Three[2] == 20.0);

		const TArray<double> Mixed = Shares({ 10.0, 60.0, 60.0 }, bReverse);
		TestEqual(TEXT("A sink that asks for little gets all of it"), Mixed[0], 10.0, 1.0e-9);
		TestEqual(TEXT("The others share the rest evenly"), Mixed[1], 25.0, 1.0e-9);
		TestTrue(TEXT("...and exactly alike"), Mixed[1] == Mixed[2]);

		const TArray<double> Plenty = Shares({ 10.0, 20.0, 25.0 }, bReverse);
		TestTrue(TEXT("With enough for everyone, everyone gets what they ask for"), Plenty[0] == 10.0 && Plenty[1] == 20.0 && Plenty[2] == 25.0);
	}

	// A bottleneck in front of one sink: it gets what fits, the other gets the rest.
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 Source = System.AddSource(0, 0.0, 100.0, 10.0, 300.0);
		const int32 Junction = System.AddJunction(0, 0.0);
		const int32 Open = System.AddSink(0, 0.0, 100.0);
		const int32 Behind = System.AddSink(0, 0.0, 100.0);
		System.AddPipe(Source, Junction, 300.0, 5.0);
		System.AddPipe(Junction, Open, 300.0, 5.0);
		System.AddPipe(Junction, Behind, 20.0, 5.0);
		System.Step(FluidTick);
		TestEqual(TEXT("The sink behind a 20 m3/min pipe gets 20"), System.GetNode(Behind).Flow, 20.0, 1.0e-9);
		TestEqual(TEXT("The other sink gets the remaining 80"), System.GetNode(Open).Flow, 80.0, 1.0e-9);
	}

	// Two sources at the two ends of a line of sinks: the weak end is topped up from the strong end.
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 Strong = System.AddSource(0, 0.0, 100.0, 10.0, 300.0);
		const int32 Weak = System.AddSource(0, 0.0, 10.0, 10.0, 300.0);
		const int32 A = System.AddSink(0, 0.0, 30.0);
		const int32 B = System.AddSink(0, 0.0, 30.0);
		const int32 C = System.AddSink(0, 0.0, 30.0);
		System.AddPipe(Strong, A, 300.0, 5.0);
		System.AddPipe(A, B, 300.0, 5.0);
		System.AddPipe(B, C, 300.0, 5.0);
		System.AddPipe(C, Weak, 300.0, 5.0);
		System.Step(FluidTick);
		TestTrue(TEXT("Every sink along the line is fully served"),
			FMath::Abs(System.GetNode(A).Flow - 30.0) <= 1.0e-9 && FMath::Abs(System.GetNode(B).Flow - 30.0) <= 1.0e-9 &&
			FMath::Abs(System.GetNode(C).Flow - 30.0) <= 1.0e-9);
		TestEqual(TEXT("The two sources together make exactly what is used"), System.GetNode(Strong).Flow + System.GetNode(Weak).Flow, 90.0, 1.0e-9);
	}

	// Sinks before tanks: with too little for the sinks, a tank beside them gets nothing and gives what it has.
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 Source = System.AddSource(0, 0.0, 50.0, 10.0, 300.0);
		const int32 Junction = System.AddJunction(0, 0.0);
		const int32 Tank = System.AddBuffer(0, 0.0, 100.0, 50.0, 300.0);
		const int32 Sink = System.AddSink(0, 0.0, 80.0);
		System.AddPipe(Source, Junction, 300.0, 5.0);
		System.AddPipe(Junction, Tank, 300.0, 5.0);
		System.AddPipe(Junction, Sink, 300.0, 5.0);
		System.Step(FluidTick);
		TestEqual(TEXT("The sink is served in full"), System.GetNode(Sink).Flow, 80.0, 1.0e-9);
		TestEqual(TEXT("The source is used first, flat out"), System.GetNode(Source).Flow, 50.0, 1.0e-9);
		TestEqual(TEXT("The tank makes up the difference"), System.GetNode(Tank).Drain, 30.0, 1.0e-9);
		TestEqual(TEXT("...and is not filled meanwhile"), System.GetNode(Tank).Fill, 0.0);

		System.SetNodeRate(Sink, 20.0);
		System.Step(FluidTick);
		TestEqual(TEXT("With little demand the spare 30 goes into the tank"), System.GetNode(Tank).Fill, 30.0, 1.0e-9);
		TestEqual(TEXT("...and nothing is drawn from it"), System.GetNode(Tank).Drain, 0.0);
	}
	return true;
}

/**
 * Steady state stays steady over 100,000 ticks.
 * Tolerance: none on flows (every flow is bit for bit the same on every tick, with the solve
 * cache on and off); temperatures settle within 1e-9 K and tank volumes within 1e-9 m3.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidSteadyTest, "AASim.Fluid.SteadyStateStaysSteady", AASimTests::Flags)
bool FAAFluidSteadyTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	for (const bool bCache : { true, false })
	{
		FAAFluidSystem System;
		System.Init(Table);
		System.SetSolveCacheEnabled(bCache);
		const int32 Source = System.AddSource(0, 0.0, 220.0, 10.0, 320.0);
		const int32 J1 = System.AddJunction(0, 0.0);
		const int32 J2 = System.AddJunction(0, 0.0);
		const int32 High = System.AddJunction(0, 20.0);
		const int32 Tank = System.AddBuffer(0, 0.0, 40.0, 15.0, 290.0);
		const int32 SinkA = System.AddSink(0, 0.0, 70.0);
		const int32 SinkB = System.AddSink(0, 0.0, 70.0);
		const int32 SinkC = System.AddSink(0, 20.0, 90.0);
		System.AddPipe(Source, J1, 300.0, 6.0);
		System.AddPipe(J1, Tank, 150.0, 6.0);     // in-line tank: what comes in goes out
		System.AddPipe(Tank, SinkA, 100.0, 6.0);
		System.AddPipe(Tank, SinkB, 100.0, 6.0);
		System.AddPump(J1, J2, 80.0, 25.0);
		System.AddPipe(J2, High, 100.0, 20.0);
		System.AddPipe(High, SinkC, 100.0, 4.0);

		// The sinks want 70, 70 and 90; the pump lets 80 through to the third. The source makes
		// exactly the 220 that can be used, so the half-full in-line tank neither fills nor drains.
		const int32 Ticks = bCache ? 100000 : 3000;
		const int32 SettleTicks = 10;
		TArray<double> Reference;
		double WorstFlowChange = 0.0;
		double WorstVolumeChange = 0.0;
		double ReferenceVolume = 0.0;
		for (int32 Step = 0; Step < Ticks; ++Step)
		{
			System.Step(FluidTick);
			if (Step == SettleTicks)
			{
				for (int32 Index = 0; Index < System.NumSegments(); ++Index)
				{
					Reference.Add(System.GetSegment(Index).Flow);
				}
				ReferenceVolume = System.GetNode(Tank).Volume;
			}
			else if (Step > SettleTicks)
			{
				for (int32 Index = 0; Index < System.NumSegments(); ++Index)
				{
					WorstFlowChange = FMath::Max(WorstFlowChange, FMath::Abs(System.GetSegment(Index).Flow - Reference[Index]));
				}
				WorstVolumeChange = FMath::Max(WorstVolumeChange, FMath::Abs(System.GetNode(Tank).Volume - ReferenceVolume));
			}
		}
		const double TemperatureBefore = System.GetNode(SinkA).Temperature;
		System.Step(FluidTick);
		const double TemperatureDrift = FMath::Abs(System.GetNode(SinkA).Temperature - TemperatureBefore);
		AddInfo(FString::Printf(TEXT("cache %s, %d ticks: worst flow change %.3e m3/min, worst tank volume change %.3e m3, sink temperature change per tick %.3e K; sinks get %.3f, %.3f, %.3f; %lld solves, %lld reuses"),
			bCache ? TEXT("on") : TEXT("off"), Ticks, WorstFlowChange, WorstVolumeChange, TemperatureDrift,
			System.GetNode(SinkA).Flow, System.GetNode(SinkB).Flow, System.GetNode(SinkC).Flow, System.GetSolveCount(), System.GetCacheHitCount()));
		TestEqual(TEXT("Flows do not change at all once settled"), WorstFlowChange, 0.0);
		TestTrue(TEXT("The tank's volume holds (1e-9 m3)"), WorstVolumeChange <= 1.0e-9);
		TestTrue(TEXT("Temperatures have settled (1e-9 K per tick)"), TemperatureDrift <= 1.0e-9);
		TestTrue(TEXT("Fluid is flowing"), System.GetNode(SinkA).Flow > 1.0 && System.GetNode(SinkC).Flow > 1.0);
		TestEqual(TEXT("Equal sinks on the same line get equal shares"), System.GetNode(SinkA).Flow, System.GetNode(SinkB).Flow);
		if (bCache)
		{
			TestTrue(TEXT("A steady network is not solved again"), System.GetSolveCount() < 2000 && System.GetCacheHitCount() > 90000);
		}
		else
		{
			TestEqual(TEXT("With the cache off every tick is solved, and still gives the same bits"), System.GetSolveCount(), static_cast<int64>(Ticks + 1));
		}
	}
	return true;
}

/** Networks merge and split when pipes are added or removed. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidMergeSplitTest, "AASim.Fluid.NetworksMergeAndSplit", AASimTests::Flags)
bool FAAFluidMergeSplitTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	FAAFluidSystem System;
	System.Init(Table);
	TestEqual(TEXT("An empty system has no networks"), System.NumNetworks(), 0);

	// Left: a source with no customer. Right: a sink with no supply.
	const int32 Source = System.AddSource(0, 0.0, 100.0, 10.0, 300.0);
	const int32 LeftEnd = System.AddJunction(0, 0.0);
	const int32 RightEnd = System.AddJunction(0, 0.0);
	const int32 Sink = System.AddSink(0, 0.0, 40.0);
	TestEqual(TEXT("Four loose nodes are four networks"), System.NumNetworks(), 4);
	System.AddPipe(Source, LeftEnd, 200.0, 5.0);
	System.AddPipe(RightEnd, Sink, 200.0, 5.0);
	TestEqual(TEXT("Two pipes make two networks"), System.NumNetworks(), 2);
	TestTrue(TEXT("The two sides are different networks"), System.GetNetworkOf(Source) != System.GetNetworkOf(Sink));
	System.Step(FluidTick);
	TestEqual(TEXT("Apart, nothing flows"), System.GetNode(Sink).Flow, 0.0);

	const int32 Bridge = System.AddPipe(LeftEnd, RightEnd, 200.0, 5.0);
	TestEqual(TEXT("A pipe between them merges the networks"), System.NumNetworks(), 1);
	TestEqual(TEXT("Both sides are now the same network"), System.GetNetworkOf(Source), System.GetNetworkOf(Sink));
	System.Step(FluidTick);
	TestEqual(TEXT("Merged, the sink is served"), System.GetNode(Sink).Flow, 40.0, 1.0e-9);
	TestEqual(TEXT("...through the new pipe"), System.GetSegment(Bridge).Flow, 40.0, 1.0e-9);

	System.RemoveSegment(Bridge);
	TestEqual(TEXT("Removing the pipe splits them again"), System.NumNetworks(), 2);
	System.Step(FluidTick);
	TestEqual(TEXT("Split, nothing flows"), System.GetNode(Sink).Flow, 0.0);
	TestEqual(TEXT("The source stops making what nobody takes"), System.GetNode(Source).Flow, 0.0);

	// Pipes of different fluids do not connect.
	const int32 Oil = Table.Find(TEXT("coolant_oil"));
	const int32 OilNode = System.AddJunction(Oil, 0.0);
	TestEqual(TEXT("A pipe between two fluids is refused"), System.AddPipe(LeftEnd, OilNode, 100.0, 5.0), -1);

	// Removing a node removes its pipes.
	const int32 Bridge2 = System.AddPipe(LeftEnd, RightEnd, 200.0, 5.0);
	TestEqual(TEXT("Bridged again (the loose oil node is its own network)"), System.NumNetworks(), 2);
	System.RemoveNode(RightEnd);
	TestFalse(TEXT("The bridge went with the node"), System.IsSegment(Bridge2));
	TestEqual(TEXT("Source side, the lone sink, and the oil node"), System.NumNetworks(), 3);
	System.Step(FluidTick);
	TestEqual(TEXT("Nothing flows to the cut-off sink"), System.GetNode(Sink).Flow, 0.0);
	return true;
}

/**
 * A fluid carries a temperature, so pipes move heat.
 * Tolerances: mixing two equal flows of 300 K and 400 K gives 350 K within 1e-6 K once settled;
 * heat carried in - heat carried out = change of stored heat within 1e-9 relative.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidHeatTest, "AASim.Fluid.PipesMoveHeat", AASimTests::Flags)
bool FAAFluidHeatTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	FAAFluidSystem System;
	System.Init(Table);
	// Pipes start at 293.15 K (the junctions' temperature); two sources feed in 300 K and 400 K.
	const int32 Mixer = System.AddJunction(0, 0.0);
	const int32 Mid = System.AddJunction(0, 0.0);
	const int32 Cold = System.AddSource(0, 0.0, 60.0, 10.0, 300.0);
	const int32 Hot = System.AddSource(0, 0.0, 60.0, 10.0, 400.0);
	const int32 Sink = System.AddSink(0, 0.0, 120.0);
	System.AddPipe(Mixer, Cold, 100.0, 10.0);
	System.AddPipe(Mixer, Hot, 100.0, 10.0);
	const int32 First = System.AddPipe(Mixer, Mid, 200.0, 30.0);
	const int32 Last = System.AddPipe(Mid, Sink, 200.0, 30.0);

	const double EnergyBefore = System.GetTotalEnergy();
	System.Step(FluidTick);
	TestEqual(TEXT("Both sources run flat out"), System.GetNode(Cold).Flow + System.GetNode(Hot).Flow, 120.0, 1.0e-9);
	TestTrue(TEXT("Heat has not reached the far pipe after one tick"), System.GetSegment(Last).Temperature < 294.0);

	// The warm front travels: the near pipe warms before the far one.
	bool bFrontOrdered = true;
	for (int32 Step = 0; Step < 12000; ++Step)
	{
		System.Step(FluidTick);
		bFrontOrdered &= System.GetSegment(First).Temperature >= System.GetSegment(Last).Temperature - 1.0e-9;
	}
	TestTrue(TEXT("The pipe nearer the sources warms first"), bFrontOrdered);
	AddInfo(FString::Printf(TEXT("after 1,200 s: mixer %.6f K, last pipe %.6f K, sink receives %.6f K"),
		System.GetNode(Mixer).Temperature, System.GetSegment(Last).Temperature, System.GetNode(Sink).Temperature));
	TestEqual(TEXT("Equal flows of 300 K and 400 K mix to 350 K"), System.GetNode(Mixer).Temperature, 350.0, 1.0e-6);
	TestEqual(TEXT("The sink ends up receiving 350 K"), System.GetNode(Sink).Temperature, 350.0, 1.0e-6);

	const double Carried = System.GetEnergyProduced() - System.GetEnergyConsumed();
	const double Stored = System.GetTotalEnergy() - EnergyBefore;
	AddInfo(FString::Printf(TEXT("heat in - heat out %.6e J, stored %.6e J, relative mismatch %.3e"), Carried, Stored, FMath::Abs(Carried - Stored) / System.GetEnergyProduced()));
	TestTrue(TEXT("Heat in - heat out = heat stored (1e-9 of the heat carried in)"), FMath::Abs(Carried - Stored) <= 1.0e-9 * System.GetEnergyProduced());

	// A tank is a mixed volume: it smooths a step in temperature.
	FAAFluidSystem Tanked;
	Tanked.Init(Table);
	const int32 Source = Tanked.AddSource(0, 0.0, 60.0, 10.0, 360.0);
	const int32 Tank = Tanked.AddBuffer(0, 0.0, 10.0, 10.0, 300.0);
	const int32 Out = Tanked.AddSink(0, 0.0, 60.0);
	Tanked.AddPipe(Source, Tank, 100.0, 1.0);
	Tanked.AddPipe(Tank, Out, 100.0, 1.0);
	for (int32 Step = 0; Step < 100; ++Step)  // 10 s at 1 m3/s into a 10 m3 tank: one turnover
	{
		Tanked.Step(FluidTick);
	}
	const double AfterOneTurnover = Tanked.GetNode(Tank).Temperature;
	TestTrue(TEXT("After one turnover a mixed tank is about 1 - 1/e of the way (within 2 K of 337.9 K)"), FMath::Abs(AfterOneTurnover - 337.9) <= 2.0);
	TestEqual(TEXT("A full tank being passed through keeps its volume"), Tanked.GetNode(Tank).Volume, 10.0, 1.0e-9);
	return true;
}

/** Same inputs give the same flows. Tolerance: none (state hashes equal). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidDeterminismTest, "AASim.Fluid.Deterministic", AASimTests::Flags)
bool FAAFluidDeterminismTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	auto Run = [&](bool bCache, bool bParallel = true)
	{
		FAAFluidSystem System;
		AAScenarios::BuildFluidBench(System, Table, 12);
		System.SetSolveCacheEnabled(bCache);
		System.SetParallel(bParallel);
		for (int32 Step = 0; Step < 400; ++Step)
		{
			if (Step == 150)
			{
				System.SetNodeEnabled(0, false);  // the first network's main source stops
			}
			if (Step == 300)
			{
				System.SetNodeEnabled(0, true);
			}
			System.Step(FluidTick);
		}
		return System.ComputeStateHash();
	};
	const uint64 A = Run(true);
	const uint64 B = Run(true);
	const uint64 C = Run(false);
	const uint64 D = Run(false, false);
	const uint64 E = Run(true, false);
	AddInfo(FString::Printf(TEXT("hash %016llx"), A));
	TestEqual(TEXT("Two runs are bitwise identical"), A, B);
	TestEqual(TEXT("Solving every tick gives the same bits as reusing steady solutions"), A, C);
	TestEqual(TEXT("Solving networks one after another gives the same bits as solving them side by side"), C, D);
	TestEqual(TEXT("...also when steady solutions are reused"), A, E);
	return true;
}

namespace
{
	/** Adds one random connected network to the system: 3 to 14 nodes, pipes, some pumps, some loops. */
	void AddRandomNetwork(FRandomStream& Random, FAAFluidSystem& System, int32 Fluid)
	{
		const double Heights[] = { 0.0, 0.0, 0.0, 4.0, 8.0, 16.0 };
		const double Rates[] = { 10.0, 30.0, 60.0, 90.0, 150.0 };
		const double Caps[] = { 20.0, 50.0, 80.0, 120.0, 300.0 };
		const double Heads[] = { 0.0, 5.0, 10.0, 20.0, 40.0 };
		const double TankSizes[] = { 2.0, 5.0, 20.0 };
		const auto Pick = [&Random](const double* Values, int32 Count) { return Values[Random.RandHelper(Count)]; };

		TArray<int32> Nodes;
		const int32 NumNodes = 3 + Random.RandHelper(12);
		for (int32 Index = 0; Index < NumNodes; ++Index)
		{
			const double Height = Pick(Heights, UE_ARRAY_COUNT(Heights));
			const double Temperature = 280.0 + 10.0 * Random.RandHelper(7);
			const int32 Kind = Random.RandHelper(20);
			if (Kind < 9)
			{
				Nodes.Add(System.AddJunction(Fluid, Height));
			}
			else if (Kind < 12)
			{
				Nodes.Add(System.AddSource(Fluid, Height, Pick(Rates, UE_ARRAY_COUNT(Rates)), Pick(Heads, UE_ARRAY_COUNT(Heads)), Temperature));
			}
			else if (Kind < 17)
			{
				Nodes.Add(System.AddSink(Fluid, Height, Pick(Rates, UE_ARRAY_COUNT(Rates))));
			}
			else
			{
				const double Size = Pick(TankSizes, UE_ARRAY_COUNT(TankSizes));
				Nodes.Add(System.AddBuffer(Fluid, Height, Size, Size * 0.5 * Random.RandHelper(3), Temperature, Random.RandHelper(2) * 5.0));
			}
		}
		const auto Connect = [&](int32 A, int32 B)
		{
			if (Random.RandHelper(6) == 0)
			{
				const bool bForward = Random.RandHelper(2) == 0;
				System.AddPump(bForward ? A : B, bForward ? B : A, Pick(Rates, UE_ARRAY_COUNT(Rates)), Pick(Heads, UE_ARRAY_COUNT(Heads)));
			}
			else
			{
				System.AddPipe(A, B, Pick(Caps, UE_ARRAY_COUNT(Caps)), 2.0 + Random.RandHelper(20));
			}
		};
		for (int32 Index = 1; Index < NumNodes; ++Index)
		{
			Connect(Nodes[Random.RandHelper(Index)], Nodes[Index]);  // a tree: everything is connected
		}
		const int32 Extra = Random.RandHelper(NumNodes / 2 + 1);     // and some loops and doubled pipes
		for (int32 Index = 0; Index < Extra; ++Index)
		{
			const int32 A = Random.RandHelper(NumNodes);
			const int32 B = Random.RandHelper(NumNodes);
			if (A != B)
			{
				Connect(Nodes[A], Nodes[B]);
			}
		}
	}

	/**
	 * Where each kind of fluid can get to, worked out here on its own (not with the solver's code)
	 * from the state before a step: the head that source water has at each node, and the head
	 * that tank water has. -1e300 means that kind cannot get there.
	 */
	struct FReach
	{
		TArray<double> OfSources;
		TArray<double> OfTanks;
	};

	void ComputeReach(const FAAFluidSystem& System, FReach& Reach)
	{
		const double Nowhere = -1.0e300;
		const int32 NumNodes = System.NumNodes();
		Reach.OfSources.Init(Nowhere, NumNodes);
		Reach.OfTanks.Init(Nowhere, NumNodes);
		for (int32 Index = 0; Index < NumNodes; ++Index)
		{
			const FAAFluidNode& Node = System.GetNode(Index);
			if (Node.bAlive && Node.Kind == EAAFluidNodeKind::Source && Node.bEnabled && Node.Rate > 0.0)
			{
				Reach.OfSources[Index] = Node.Elevation + Node.Head;
			}
			if (Node.bAlive && Node.Kind == EAAFluidNodeKind::Buffer && Node.Volume > 0.0)
			{
				Reach.OfTanks[Index] = Node.Elevation + Node.Head;
			}
		}
		for (TArray<double>* Head : { &Reach.OfSources, &Reach.OfTanks })
		{
			bool bChanged = true;
			for (int32 Pass = 0; Pass < NumNodes + 2 && bChanged; ++Pass)
			{
				bChanged = false;
				for (int32 Index = 0; Index < System.NumSegments(); ++Index)
				{
					const FAAFluidSegment& Segment = System.GetSegment(Index);
					if (!Segment.bAlive)
					{
						continue;
					}
					const double HeightA = System.GetNode(Segment.A).Elevation;
					const double HeightB = System.GetNode(Segment.B).Elevation;
					double FromA = (*Head)[Segment.A];
					if (Segment.bPump && FromA > Nowhere)
					{
						FromA = FMath::Max(FromA, HeightA + Segment.PumpHead);
					}
					if (FromA >= HeightB - 1.0e-9 && FromA > (*Head)[Segment.B])
					{
						(*Head)[Segment.B] = FromA;
						bChanged = true;
					}
					if (!Segment.bPump && (*Head)[Segment.B] >= HeightA - 1.0e-9 && (*Head)[Segment.B] > (*Head)[Segment.A])
					{
						(*Head)[Segment.A] = (*Head)[Segment.B];
						bChanged = true;
					}
				}
			}
		}
	}

	/** Checks the rules every solved network must keep. Returns a description of the first one broken, or nothing. */
	FString FirstBrokenRule(FAAFluidSystem& System, const FReach& Reach, double MinTemperature, double MaxTemperature)
	{
		const double Epsilon = 1.0e-9;  // m3/min
		const int32 NumNodes = System.NumNodes();
		TArray<double> Net;
		Net.SetNumZeroed(NumNodes);
		TArray<double> BestHead;  // per network: the highest anything in it can push fluid
		BestHead.Init(-1.0e300, NumNodes);

		for (int32 Index = 0; Index < NumNodes; ++Index)
		{
			const FAAFluidNode& Node = System.GetNode(Index);
			if (!Node.bAlive)
			{
				continue;
			}
			const int32 Network = System.GetNetworkOf(Index);
			const bool bPushes = (Node.Kind == EAAFluidNodeKind::Source && Node.bEnabled) || Node.Kind == EAAFluidNodeKind::Buffer;
			if (bPushes)
			{
				BestHead[Network] = FMath::Max(BestHead[Network], Node.Elevation + Node.Head);
			}
		}
		for (int32 Index = 0; Index < System.NumSegments(); ++Index)
		{
			const FAAFluidSegment& Segment = System.GetSegment(Index);
			if (!Segment.bAlive)
			{
				continue;
			}
			if (!FMath::IsFinite(Segment.Flow) || !FMath::IsFinite(Segment.Temperature))
			{
				return FString::Printf(TEXT("segment %d has a flow or temperature that is not a number"), Index);
			}
			if (FMath::Abs(Segment.Flow) > Segment.Capacity + Epsilon)
			{
				return FString::Printf(TEXT("segment %d carries %.12g, over its capacity %.12g"), Index, Segment.Flow, Segment.Capacity);
			}
			if (Segment.bPump && Segment.Flow < -Epsilon)
			{
				return FString::Printf(TEXT("pump %d runs backwards (%.12g)"), Index, Segment.Flow);
			}
			if (Segment.Temperature < MinTemperature - 1.0e-6 || Segment.Temperature > MaxTemperature + 1.0e-6)
			{
				return FString::Printf(TEXT("segment %d is at %.9f K, outside the range of everything that was put in"), Index, Segment.Temperature);
			}
			Net[Segment.A] -= Segment.Flow;
			Net[Segment.B] += Segment.Flow;
			if (Segment.bPump)
			{
				const int32 Network = System.GetNetworkOf(Segment.A);
				BestHead[Network] = FMath::Max(BestHead[Network], System.GetNode(Segment.A).Elevation + Segment.PumpHead);
			}
		}
		// Nothing flows to a place higher than anything in the network can push it.
		for (int32 Index = 0; Index < System.NumSegments(); ++Index)
		{
			const FAAFluidSegment& Segment = System.GetSegment(Index);
			if (Segment.bAlive && FMath::Abs(Segment.Flow) > Epsilon)
			{
				const int32 Down = Segment.Flow > 0.0 ? Segment.B : Segment.A;
				if (System.GetNode(Down).Elevation > BestHead[System.GetNetworkOf(Down)] + 1.0e-6)
				{
					return FString::Printf(TEXT("segment %d carries fluid up to %.3f m, higher than any head in its network (%.3f m)"),
						Index, System.GetNode(Down).Elevation, BestHead[System.GetNetworkOf(Down)]);
				}
			}
		}
		for (int32 Index = 0; Index < NumNodes; ++Index)
		{
			const FAAFluidNode& Node = System.GetNode(Index);
			if (!Node.bAlive)
			{
				continue;
			}
			if (!FMath::IsFinite(Node.Flow) || !FMath::IsFinite(Node.Volume) || !FMath::IsFinite(Node.Temperature))
			{
				return FString::Printf(TEXT("node %d has a value that is not a number"), Index);
			}
			double Expected = 0.0;  // what should arrive through pipes, net
			switch (Node.Kind)
			{
			case EAAFluidNodeKind::Source:
				if (Node.Flow < -Epsilon || Node.Flow > (Node.bEnabled ? Node.Rate : 0.0) + Epsilon)
				{
					return FString::Printf(TEXT("source %d makes %.12g, outside 0..%.12g"), Index, Node.Flow, Node.bEnabled ? Node.Rate : 0.0);
				}
				Expected = -Node.Flow;
				break;
			case EAAFluidNodeKind::Sink:
				if (Node.Flow < -Epsilon || Node.Flow > (Node.bEnabled ? Node.Rate : 0.0) + Epsilon)
				{
					return FString::Printf(TEXT("sink %d takes %.12g, outside 0..%.12g"), Index, Node.Flow, Node.bEnabled ? Node.Rate : 0.0);
				}
				Expected = Node.Flow;
				break;
			case EAAFluidNodeKind::Buffer:
				if (Node.Fill < -Epsilon || Node.Drain < -Epsilon || Node.Volume < 0.0 || Node.Volume > Node.Capacity)
				{
					return FString::Printf(TEXT("tank %d: fill %.12g, drain %.12g, volume %.12g of %.12g"), Index, Node.Fill, Node.Drain, Node.Volume, Node.Capacity);
				}
				if (Node.Temperature < MinTemperature - 1.0e-6 || Node.Temperature > MaxTemperature + 1.0e-6)
				{
					return FString::Printf(TEXT("tank %d is at %.9f K, outside the range of everything that was put in"), Index, Node.Temperature);
				}
				Expected = Node.Fill - Node.Drain;
				break;
			default:
				break;
			}
			if (FMath::Abs(Net[Index] - Expected) > Epsilon)
			{
				return FString::Printf(TEXT("node %d (kind %d): %.12g arrives through its pipes, but it should be %.12g"),
					Index, static_cast<int32>(Node.Kind), Net[Index], Expected);
			}
		}
		// Head belongs to the fluid that has it. A sink gets nothing if neither source water nor
		// tank water can reach it; a tank is filled only by source water that can reach it; and in
		// each network the sinks that only tank water reaches get no more than the tanks give, and
		// the sinks that only source water reaches no more than the sources make.
		{
			const double Nowhere = -1.0e300;
			TArray<double> TankOnly;    // per network: taken by sinks source water cannot reach
			TArray<double> SourceOnly;  // per network: taken by sinks tank water cannot reach
			TArray<double> Drained;
			TArray<double> Made;
			TankOnly.SetNumZeroed(NumNodes);
			SourceOnly.SetNumZeroed(NumNodes);
			Drained.SetNumZeroed(NumNodes);
			Made.SetNumZeroed(NumNodes);
			for (int32 Index = 0; Index < NumNodes; ++Index)
			{
				const FAAFluidNode& Node = System.GetNode(Index);
				if (!Node.bAlive || !Reach.OfSources.IsValidIndex(Index))
				{
					continue;
				}
				const int32 Network = System.GetNetworkOf(Index);
				const bool bSourceWater = Reach.OfSources[Index] > Nowhere;
				const bool bTankWater = Reach.OfTanks[Index] > Nowhere;
				if (Node.Kind == EAAFluidNodeKind::Sink)
				{
					if (Node.Flow > Epsilon && !bSourceWater && !bTankWater)
					{
						return FString::Printf(TEXT("sink %d at %.1f m takes %.12g although no source or tank can push fluid that high"), Index, Node.Elevation, Node.Flow);
					}
					TankOnly[Network] += bSourceWater ? 0.0 : Node.Flow;
					SourceOnly[Network] += bTankWater ? 0.0 : Node.Flow;
				}
				else if (Node.Kind == EAAFluidNodeKind::Buffer)
				{
					if (Node.Fill > Epsilon && !bSourceWater)
					{
						return FString::Printf(TEXT("tank %d at %.1f m is filled at %.12g although no source can push fluid that high"), Index, Node.Elevation, Node.Fill);
					}
					Drained[Network] += Node.Drain;
				}
				else if (Node.Kind == EAAFluidNodeKind::Source)
				{
					Made[Network] += Node.Flow;
				}
			}
			for (int32 Network = 0; Network < NumNodes; ++Network)
			{
				if (TankOnly[Network] > Drained[Network] + 1.0e-7)
				{
					return FString::Printf(TEXT("network %d: sinks that only tank water can reach take %.12g, but the tanks give only %.12g"), Network, TankOnly[Network], Drained[Network]);
				}
				if (SourceOnly[Network] > Made[Network] + 1.0e-7)
				{
					return FString::Printf(TEXT("network %d: sinks that only source water can reach take %.12g, but the sources make only %.12g"), Network, SourceOnly[Network], Made[Network]);
				}
			}
		}
		return FString();
	}
}

/**
 * Random networks keep the rules. 40 scenes of 8 random networks each (3 to 14 nodes, pipes,
 * pumps, tanks, loops, doubled pipes, different heights), 200 ticks, with nodes switched, rates
 * changed and pipes and nodes removed and added along the way. After every tick:
 * - no pipe or pump over capacity, no pump backwards (1e-9 m3/min);
 * - at every node, what arrives through pipes is what the node takes or gives (1e-9 m3/min);
 * - sources and sinks within 0..rate, tanks within 0..capacity;
 * - nothing flows to a place higher than any head in its network; a sink that neither source
 *   water nor tank water can reach gets nothing; a tank is filled only by source water that can
 *   reach it; sinks only tanks can reach get no more than the tanks give, and the other way
 *   round (worked out by the test itself, not with the solver's code);
 * - temperatures stay inside the range of what was put in (1e-6 K);
 * - volume made - volume used = change of volume held (1e-9 relative), until the first removal.
 * And each scene gives the same bits again, also when solving every tick and when solving networks
 * one after another. A scene without tanks has bit for bit the same flows on every tick.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFluidRandomTest, "AASim.Fluid.RandomNetworksKeepTheRules", AASimTests::Flags)
bool FAAFluidRandomTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	if (!LoadFluids(*this, Table))
	{
		return false;
	}
	const int32 Water = Table.Find(TEXT("water"));
	const int32 NumScenes = 40;
	const int32 NumTicks = 200;
	int32 Failures = 0;
	int64 Solves = 0;
	double WorstBooks = 0.0;
	int64 SegmentTicks = 0;
	int64 FlowingSegmentTicks = 0;
	int64 UphillSegmentTicks = 0;

	for (int32 Scene = 0; Scene < NumScenes && Failures < 5; ++Scene)
	{
		const auto Run = [&](bool bCache, bool bParallel, bool bCheck)
		{
			FRandomStream Random(7000 + Scene);
			FAAFluidSystem System;
			System.Init(Table);
			System.SetSolveCacheEnabled(bCache);
			System.SetParallel(bParallel);
			const bool bNoTanks = Scene % 4 == 3;
			for (int32 Network = 0; Network < 8; ++Network)
			{
				AddRandomNetwork(Random, System, Water);
			}
			if (bNoTanks)
			{
				for (int32 Index = 0; Index < System.NumNodes(); ++Index)
				{
					if (System.GetNode(Index).Kind == EAAFluidNodeKind::Buffer)
					{
						System.RemoveNode(Index);
					}
				}
			}
			const double StartVolume = System.GetTotalVolume();
			TArray<double> FirstFlows;

			for (int32 Step = 0; Step < NumTicks; ++Step)
			{
				// The outside world changes things. Scenes without tanks are left alone, to check steadiness.
				if (!bNoTanks)
				{
					if (Step == 60)
					{
						const int32 Node = Random.RandHelper(System.NumNodes());
						System.SetNodeEnabled(Node, !System.GetNode(Node).bEnabled);
					}
					if (Step == 100)
					{
						System.SetNodeRate(Random.RandHelper(System.NumNodes()), 5.0 * Random.RandHelper(40));
					}
					if (Step == 140)
					{
						System.RemoveSegment(Random.RandHelper(System.NumSegments()));
					}
					if (Step == 160)
					{
						System.AddPipe(Random.RandHelper(System.NumNodes()), Random.RandHelper(System.NumNodes()), 60.0, 5.0);
					}
					if (Step == 180)
					{
						System.RemoveNode(Random.RandHelper(System.NumNodes()));
					}
				}
				FReach Reach;
				if (bCheck)
				{
					System.NumNetworks();  // bring the networks up to date after any change above
					ComputeReach(System, Reach);
				}
				System.Step(FluidTick);
				if (!bCheck)
				{
					continue;
				}

				for (int32 Index = 0; Index < System.NumSegments(); ++Index)
				{
					const FAAFluidSegment& Segment = System.GetSegment(Index);
					if (Segment.bAlive)
					{
						++SegmentTicks;
						FlowingSegmentTicks += FMath::Abs(Segment.Flow) > 1.0e-9 ? 1 : 0;
						UphillSegmentTicks += Segment.Flow * System.GetSegmentHeightChange(Index) > 1.0e-9 ? 1 : 0;
					}
				}
				const FString Broken = FirstBrokenRule(System, Reach, 280.0, 340.0);
				if (!Broken.IsEmpty())
				{
					AddError(FString::Printf(TEXT("scene %d, tick %d: %s"), Scene, Step, *Broken));
					++Failures;
					break;
				}
				if (Step == 139)
				{
					const double Made = System.GetVolumeProduced();
					const double Used = System.GetVolumeConsumed();
					const double Books = FMath::Abs((Made - Used) - (System.GetTotalVolume() - StartVolume)) / FMath::Max(1.0, Made + Used);
					WorstBooks = FMath::Max(WorstBooks, Books);
					if (Books > 1.0e-9)
					{
						AddError(FString::Printf(TEXT("scene %d: volume books are off by %.3g of the volume moved"), Scene, Books));
						++Failures;
						break;
					}
				}
				if (bNoTanks)
				{
					// Nothing changes, so nothing may change: the same flows, bit for bit, on every tick.
					TArray<double> Flows;
					for (int32 Index = 0; Index < System.NumSegments(); ++Index)
					{
						Flows.Add(System.GetSegment(Index).Flow);
					}
					if (Step == 0)
					{
						FirstFlows = Flows;
					}
					else if (FMemory::Memcmp(Flows.GetData(), FirstFlows.GetData(), Flows.Num() * sizeof(double)) != 0)
					{
						AddError(FString::Printf(TEXT("scene %d, tick %d: a steady network changed its flows"), Scene, Step));
						++Failures;
						break;
					}
				}
			}
			if (bCheck)
			{
				Solves += System.GetSolveCount();
			}
			return System.ComputeStateHash();
		};

		// Solved every tick and checked every tick; then the same scene the normal way.
		const uint64 Checked = Run(false, true, true);
		const uint64 Reused = Run(true, true, false);
		const uint64 OneByOne = Run(false, false, false);
		if (Checked != Reused || Checked != OneByOne)
		{
			AddError(FString::Printf(TEXT("scene %d: runs differ (solve every tick %016llx, reuse %016llx, one after another %016llx)"), Scene, Checked, Reused, OneByOne));
			++Failures;
		}
	}
	AddInfo(FString::Printf(TEXT("%d scenes x 8 random networks x %d ticks: %lld network solves checked; fluid moved in %.0f %% of all segment-ticks and went uphill in %.0f %%; worst volume books %.1e"),
		NumScenes, NumTicks, Solves, 100.0 * FlowingSegmentTicks / FMath::Max<int64>(SegmentTicks, 1), 100.0 * UphillSegmentTicks / FMath::Max<int64>(SegmentTicks, 1), WorstBooks));
	TestTrue(TEXT("The random networks really carry fluid (at least a fifth of all segments, on average)"), FlowingSegmentTicks * 5 >= SegmentTicks);
	TestEqual(TEXT("No random network broke a rule"), Failures, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
