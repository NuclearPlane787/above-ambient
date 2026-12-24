#include "AASimBelt.h"
#include "AASimScenarios.h"
#include "AASimTestCommon.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	using namespace AASimTests;

	constexpr float BeltTick = 0.1f;

	/** A lot whose quantity says which one it is, so it can be recognised when it arrives. */
	FAALot NumberedLot(int32 Number)
	{
		FAALot Lot;
		Lot.Quantity = 1.0 + Number;
		const FAACompositionPart Parts[] = { { 1, 0.6 + 0.001 * (Number % 100) }, { 4, 0.3 }, { 5, 0.1 } };
		Lot.Composition = FAAComposition::Make(Parts);
		return Lot;
	}

	/** Takes everything waiting at an output and appends the serial numbers. */
	int32 Drain(FAABeltSystem& System, int32 Output, TArray<uint64>* Serials = nullptr, TArray<FAALot>* Lots = nullptr)
	{
		int32 Count = 0;
		FAALot Lot;
		uint64 Serial = 0;
		while (System.PopOutput(Output, Lot, &Serial))
		{
			++Count;
			if (Serials)
			{
				Serials->Add(Serial);
			}
			if (Lots)
			{
				Lots->Add(Lot);
			}
		}
		return Count;
	}

	bool IsAscending(const TArray<uint64>& Values)
	{
		for (int32 Index = 1; Index < Values.Num(); ++Index)
		{
			if (Values[Index] <= Values[Index - 1])
			{
				return false;
			}
		}
		return true;
	}
}

/**
 * Throughput equals the slowest segment.
 * Tolerance: over 10 minutes of sim time after warm-up, the count delivered is the slowest
 * segment's rate x 10 minutes, give or take one lot. Also at rates that do not fit the tick
 * (90 and 70 per minute with a 0.1 s tick), and at a coarser tick.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABeltThroughputTest, "AASim.Belt.ThroughputEqualsSlowest", AASimTests::Flags)
bool FAABeltThroughputTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		double Speeds[3];
		double Expected;  // lots per minute
		float Tick;
	};
	const FCase Cases[] = {
		{ { 120.0, 60.0, 240.0 }, 60.0, 0.1f },
		{ { 240.0, 240.0, 90.0 }, 90.0, 0.1f },
		{ { 70.0, 300.0, 300.0 }, 70.0, 0.1f },
		{ { 150.0, 150.0, 150.0 }, 150.0, 0.1f },
		{ { 240.0, 90.0, 240.0 }, 90.0, 0.25f },   // a coarser tick must not change the rate
		{ { 600.0, 900.0, 700.0 }, 600.0, 0.1f },  // more than one lot per tick
	};
	for (const FCase& Case : Cases)
	{
		FAABeltSystem System;
		System.Init(1.0);
		const int32 Input = System.AddInput(1);
		const int32 A = System.AddJunction();
		const int32 B = System.AddJunction();
		const int32 Output = System.AddOutput(8);
		System.AddBelt(Input, A, LotsPerMinute(Case.Speeds[0]), 10.0);
		System.AddBelt(A, B, LotsPerMinute(Case.Speeds[1]), 10.0);
		System.AddBelt(B, Output, LotsPerMinute(Case.Speeds[2]), 10.0);

		int32 Number = 0;
		int32 Delivered = 0;
		const int32 WarmupTicks = FMath::RoundToInt32(120.0f / Case.Tick);
		const int32 MeasureTicks = FMath::RoundToInt32(600.0f / Case.Tick);
		TArray<uint64> Serials;
		for (int32 Step = 0; Step < WarmupTicks + MeasureTicks; ++Step)
		{
			while (System.PushInput(Input, NumberedLot(Number)))
			{
				++Number;
			}
			System.Step(Case.Tick);
			const int32 Count = Drain(System, Output, &Serials);
			if (Step >= WarmupTicks)
			{
				Delivered += Count;
			}
		}
		const double Expected = Case.Expected * 10.0;
		AddInfo(FString::Printf(TEXT("belts of %.0f, %.0f, %.0f per minute, tick %.2f s: %d delivered in 10 minutes (expected %.0f +-1)"),
			Case.Speeds[0], Case.Speeds[1], Case.Speeds[2], Case.Tick, Delivered, Expected));
		TestTrue(TEXT("Throughput equals the slowest segment's rate (+-1 lot in 10 minutes)"), FMath::Abs(Delivered - Expected) <= 1.0);
		TestTrue(TEXT("Lots arrive in the order they entered"), IsAscending(Serials));
	}

	// A lone lot on empty belts takes exactly the sum of the transit times: 10 slots at 120/min = 5 s,
	// at 60/min = 10 s, at 240/min = 2.5 s: 17.5 s in all, stamped exactly although ticks are 0.1 s apart.
	FAABeltSystem System;
	System.Init(1.0);
	const int32 Input = System.AddInput(1);
	const int32 A = System.AddJunction();
	const int32 B = System.AddJunction();
	const int32 Output = System.AddOutput(8);
	System.AddBelt(Input, A, LotsPerMinute(120.0), 10.0);
	System.AddBelt(A, B, LotsPerMinute(60.0), 10.0);
	System.AddBelt(B, Output, LotsPerMinute(240.0), 10.0);
	System.PushInput(Input, NumberedLot(0));
	int32 ArrivedAtTick = -1;
	for (int32 Step = 1; Step <= 400 && ArrivedAtTick < 0; ++Step)
	{
		System.Step(BeltTick);
		if (System.GetNode(Output).Buffer.Num() > 0)
		{
			ArrivedAtTick = Step;
			TestEqual(TEXT("Arrival is stamped with the exact travel time: pushed at 0 s, 17.5 s on the belts"),
				System.GetNode(Output).Buffer[0].ReadyTime, 17.5, 1.0e-9);
		}
	}
	TestTrue(TEXT("A lone lot is handed over on the first tick at or after 17.5 s"), ArrivedAtTick >= 175 && ArrivedAtTick <= 176);
	return true;
}

/**
 * Splitters alternate fairly and deterministically; mergers take turns.
 * Tolerance: none. With two outputs, lot n goes to output n mod 2; with three, n mod 3.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABeltSplitterTest, "AASim.Belt.SplittersAlternate", AASimTests::Flags)
bool FAABeltSplitterTest::RunTest(const FString& Parameters)
{
	for (const int32 Ways : { 2, 3 })
	{
		TArray<TArray<uint64>> FirstRun;
		for (int32 Run = 0; Run < 2; ++Run)
		{
			FAABeltSystem System;
			System.Init(1.0);
			const int32 Input = System.AddInput(1);
			const int32 Splitter = System.AddSplitter();
			System.AddBelt(Input, Splitter, LotsPerMinute(120.0), 6.0);
			TArray<int32> Outputs;
			for (int32 Way = 0; Way < Ways; ++Way)
			{
				Outputs.Add(System.AddOutput(4));
				System.AddBelt(Splitter, Outputs.Last(), LotsPerMinute(120.0), 3.0 + 2.0 * Way);  // branches of different lengths
			}
			TArray<TArray<uint64>> Received;
			Received.SetNum(Ways);
			int32 Number = 0;
			for (int32 Step = 0; Step < 3000; ++Step)
			{
				if (System.PushInput(Input, NumberedLot(Number)))
				{
					++Number;
				}
				System.Step(BeltTick);
				for (int32 Way = 0; Way < Ways; ++Way)
				{
					Drain(System, Outputs[Way], &Received[Way]);
				}
			}
			bool bAlternates = true;
			int32 Fewest = MAX_int32;
			int32 Most = 0;
			for (int32 Way = 0; Way < Ways; ++Way)
			{
				Fewest = FMath::Min(Fewest, Received[Way].Num());
				Most = FMath::Max(Most, Received[Way].Num());
				for (int32 Index = 0; Index < Received[Way].Num(); ++Index)
				{
					bAlternates &= Received[Way][Index] == static_cast<uint64>(Index * Ways + Way);
				}
			}
			TestTrue(TEXT("Lots were delivered"), Fewest > 100);
			TestTrue(TEXT("Lot n goes to output n mod (number of outputs)"), bAlternates);
			// The branches differ in length, so the longer one has a lot or two more still on its way.
			TestTrue(TEXT("Outputs received the same number of lots, give or take what is still in transit"), Most - Fewest <= Ways + 1);
			if (Run == 0)
			{
				FirstRun = Received;
			}
			else
			{
				TestTrue(TEXT("A second run delivers exactly the same lots to the same outputs"), FirstRun == Received);
			}
		}
	}

	// One branch blocked: everything goes down the other, nothing is lost, and when the branch
	// opens again the splitter goes back to taking turns.
	{
		FAABeltSystem System;
		System.Init(1.0);
		const int32 Input = System.AddInput(1);
		const int32 Splitter = System.AddSplitter();
		const int32 Left = System.AddOutput(2);
		const int32 Right = System.AddOutput(2);
		System.AddBelt(Input, Splitter, LotsPerMinute(60.0), 4.0);
		System.AddBelt(Splitter, Left, LotsPerMinute(60.0), 4.0);
		System.AddBelt(Splitter, Right, LotsPerMinute(60.0), 4.0);
		System.SetOutputBlocked(Right, true);
		TArray<uint64> ToLeft;
		TArray<uint64> ToRight;
		int32 Number = 0;
		for (int32 Step = 0; Step < 2000; ++Step)
		{
			if (System.PushInput(Input, NumberedLot(Number)))
			{
				++Number;
			}
			System.Step(BeltTick);
			Drain(System, Left, &ToLeft);
		}
		const int32 LeftWhileBlocked = ToLeft.Num();
		TestTrue(TEXT("With one branch blocked, the other carries the full rate (about 60 per minute)"), LeftWhileBlocked >= 185 && LeftWhileBlocked <= 200);
		TestEqual(TEXT("Nothing came out of the blocked branch"), System.GetNode(Right).Buffer.Num(), 0);

		System.SetOutputBlocked(Right, false);
		for (int32 Step = 0; Step < 2000; ++Step)
		{
			if (System.PushInput(Input, NumberedLot(Number)))
			{
				++Number;
			}
			System.Step(BeltTick);
			Drain(System, Left, &ToLeft);
			Drain(System, Right, &ToRight);
		}
		const int32 LeftAfter = ToLeft.Num() - LeftWhileBlocked;
		TestTrue(TEXT("Once it is open again both branches share evenly (within 6 lots: the blocked branch first empties its backlog)"), FMath::Abs(LeftAfter - ToRight.Num()) <= 6);
		TestTrue(TEXT("Each branch keeps its lots in order"), IsAscending(ToLeft) && IsAscending(ToRight));
		TestEqual(TEXT("Every lot is somewhere: delivered or still on a belt"),
			static_cast<int64>(ToLeft.Num() + ToRight.Num()) + System.CountLotsHeld(), System.GetLotsPushed());
	}

	// A merger takes from its inputs in turn.
	{
		FAABeltSystem System;
		System.Init(1.0);
		const int32 InA = System.AddInput(1);
		const int32 InB = System.AddInput(1);
		const int32 Merger = System.AddMerger();
		const int32 Output = System.AddOutput(4);
		System.AddBelt(InA, Merger, LotsPerMinute(120.0), 5.0);
		System.AddBelt(InB, Merger, LotsPerMinute(120.0), 5.0);
		System.AddBelt(Merger, Output, LotsPerMinute(120.0), 5.0);
		// Serial numbers: A gets the even ones and B the odd ones while both are accepted together.
		TArray<uint64> Received;
		TArray<bool> FromA;
		for (int32 Step = 0; Step < 3000; ++Step)
		{
			if (System.PushInput(InA, NumberedLot(0)))
			{
				FromA.Add(true);
			}
			if (System.PushInput(InB, NumberedLot(1)))
			{
				FromA.Add(false);
			}
			System.Step(BeltTick);
			Drain(System, Output, &Received);
		}
		int32 CountA = 0;
		int32 CountB = 0;
		int32 LongestRun = 0;
		int32 CurrentRun = 0;
		bool bLastWasA = false;
		for (int32 Index = 0; Index < Received.Num(); ++Index)
		{
			const bool bIsA = FromA[static_cast<int32>(Received[Index])];
			CountA += bIsA ? 1 : 0;
			CountB += bIsA ? 0 : 1;
			CurrentRun = (Index > 0 && bIsA == bLastWasA) ? CurrentRun + 1 : 1;
			LongestRun = FMath::Max(LongestRun, CurrentRun);
			bLastWasA = bIsA;
		}
		AddInfo(FString::Printf(TEXT("merger: %d lots out in 5 minutes, %d from A and %d from B, longest run from one side %d"), Received.Num(), CountA, CountB, LongestRun));
		TestTrue(TEXT("The merged belt runs at its own full rate (about 120 per minute)"), Received.Num() >= 590 && Received.Num() <= 600);
		TestTrue(TEXT("Both inputs get the same share (+-1)"), FMath::Abs(CountA - CountB) <= 1);
		TestTrue(TEXT("Lots from the two inputs alternate strictly"), LongestRun == 1);
	}
	return true;
}

/**
 * Backpressure stops upstream, and lots arrive in the order they entered.
 * Tolerance: none. A blocked line holds exactly its number of slots plus the two buffers, the
 * input refuses more, nothing moves and nothing is lost; unblocked, every lot arrives, in order
 * and unchanged.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABeltBackpressureTest, "AASim.Belt.BackpressureAndOrder", AASimTests::Flags)
bool FAABeltBackpressureTest::RunTest(const FString& Parameters)
{
	FAABeltSystem System;
	System.Init(1.0);
	const int32 Input = System.AddInput(2);
	const int32 A = System.AddJunction();
	const int32 B = System.AddJunction();
	const int32 Output = System.AddOutput(3);
	const int32 First = System.AddBelt(Input, A, LotsPerMinute(120.0), 8.0);   // 8 slots
	const int32 Second = System.AddBelt(A, B, LotsPerMinute(90.0), 5.0);       // 5 slots
	const int32 Third = System.AddBelt(B, Output, LotsPerMinute(200.0), 12.0); // 12 slots
	TestEqual(TEXT("A belt holds one lot per metre"), System.GetBelt(First).NumSlots, 8);

	System.SetOutputBlocked(Output, true);
	TArray<FAALot> Sent;
	int32 RefusedTicks = 0;
	for (int32 Step = 0; Step < 2000; ++Step)
	{
		const FAALot Lot = NumberedLot(Sent.Num());
		if (System.PushInput(Input, Lot))
		{
			Sent.Add(Lot);
			RefusedTicks = 0;
		}
		else
		{
			++RefusedTicks;
		}
		System.Step(BeltTick);
	}
	// Blocked: 8 + 5 + 12 lots on the belts and 2 waiting at the input. The output took nothing.
	TestEqual(TEXT("The blocked line holds exactly its slots plus the input buffer"), System.CountLotsHeld(), static_cast<int64>(8 + 5 + 12 + 2));
	TestEqual(TEXT("That is everything that was accepted: nothing lost"), static_cast<int64>(Sent.Num()), System.CountLotsHeld());
	TestEqual(TEXT("Every belt is full"), System.GetBelt(First).Count + System.GetBelt(Second).Count + System.GetBelt(Third).Count, 25);
	TestEqual(TEXT("The blocked output took nothing"), System.GetNode(Output).Buffer.Num(), 0);
	TestTrue(TEXT("The input has been refusing lots for a long time: backpressure reached it"), RefusedTicks > 1000);
	TestFalse(TEXT("CanPushInput says so too"), System.CanPushInput(Input));

	// Nothing moves while blocked.
	const int64 HeldBefore = System.CountLotsHeld();
	const uint64 HeadSerial = System.GetBelt(Third).GetItem(0).Serial;
	for (int32 Step = 0; Step < 500; ++Step)
	{
		System.Step(BeltTick);
	}
	TestEqual(TEXT("Nothing moves while blocked"), System.CountLotsHeld(), HeldBefore);
	TestEqual(TEXT("The lot at the front is still the first one sent"), HeadSerial, static_cast<uint64>(0));
	TestEqual(TEXT("...and still at the front"), System.GetBelt(Third).GetItem(0).Serial, static_cast<uint64>(0));

	// Unblock and stop feeding: everything arrives, in order, unchanged.
	System.SetOutputBlocked(Output, false);
	TArray<uint64> Serials;
	TArray<FAALot> Received;
	for (int32 Step = 0; Step < 2000; ++Step)
	{
		System.Step(BeltTick);
		Drain(System, Output, &Serials, &Received);
	}
	TestEqual(TEXT("After unblocking every lot arrives"), Received.Num(), Sent.Num());
	TestEqual(TEXT("The line is empty"), System.CountLotsHeld(), static_cast<int64>(0));
	bool bInOrder = Serials.Num() == Sent.Num();
	bool bUnchanged = Received.Num() == Sent.Num();
	for (int32 Index = 0; Index < Received.Num() && Index < Sent.Num(); ++Index)
	{
		bInOrder &= Serials[Index] == static_cast<uint64>(Index);
		bUnchanged &= Received[Index].Quantity == Sent[Index].Quantity && Received[Index].Composition.Equals(Sent[Index].Composition);
	}
	TestTrue(TEXT("Lots arrive in the order they entered"), bInOrder);
	TestTrue(TEXT("Lots arrive with the quantity and composition they were sent with"), bUnchanged);
	TestEqual(TEXT("Quantity in = quantity out"), System.GetQuantityPopped(), System.GetQuantityPushed());

	// An output that is simply not emptied blocks the line the same way, and lets it go when emptied.
	FAABeltSystem Lazy;
	Lazy.Init(1.0);
	const int32 LazyIn = Lazy.AddInput(1);
	const int32 LazyOut = Lazy.AddOutput(2);
	Lazy.AddBelt(LazyIn, LazyOut, LotsPerMinute(120.0), 4.0);
	int32 Number = 0;
	for (int32 Step = 0; Step < 500; ++Step)
	{
		if (Lazy.PushInput(LazyIn, NumberedLot(Number)))
		{
			++Number;
		}
		Lazy.Step(BeltTick);
	}
	TestEqual(TEXT("A full output buffer blocks the belt behind it: 2 waiting, 4 on the belt, 1 at the input"), Lazy.CountLotsHeld(), static_cast<int64>(7));
	FAALot Taken;
	TestTrue(TEXT("Taking one lot from the output"), Lazy.PopOutput(LazyOut, Taken));
	TestEqual(TEXT("...gives the first one sent"), Taken.Quantity, 1.0);
	Lazy.Step(BeltTick);
	TestEqual(TEXT("...and the line moves up by one"), Lazy.GetNode(LazyOut).Buffer.Num(), 2);

	// Removing a belt hands its lots back.
	TArray<FAALot> Returned;
	const int64 OnBelt = Lazy.GetBelt(0).Count;
	Lazy.RemoveBelt(0, &Returned);
	TestEqual(TEXT("RemoveBelt returns the lots that were on it"), static_cast<int64>(Returned.Num()), OnBelt);
	TestFalse(TEXT("The belt is gone"), Lazy.IsBelt(0));
	Lazy.Step(BeltTick);
	TestEqual(TEXT("Lots are accounted for: pushed = popped + held + removed"), Lazy.GetLotsPushed(), Lazy.GetLotsPopped() + Lazy.CountLotsHeld() + Lazy.GetLotsRemoved());
	return true;
}

/** Bad layouts are refused, and the benchmark layout is deterministic. Tolerance: none. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABeltDeterminismTest, "AASim.Belt.Deterministic", AASimTests::Flags)
bool FAABeltDeterminismTest::RunTest(const FString& Parameters)
{
	FAABeltSystem System;
	System.Init(1.0);
	const int32 Input = System.AddInput();
	const int32 Output = System.AddOutput();
	const int32 Junction = System.AddJunction();
	TestEqual(TEXT("A belt cannot leave an output"), System.AddBelt(Output, Junction, LotsPerMinute(60.0), 4.0), -1);
	TestEqual(TEXT("A belt cannot arrive at an input"), System.AddBelt(Junction, Input, LotsPerMinute(60.0), 4.0), -1);
	TestEqual(TEXT("A belt needs a positive speed"), System.AddBelt(Input, Junction, LotsPerMinute(0.0), 4.0), -1);
	TestEqual(TEXT("A belt cannot loop onto its own node"), System.AddBelt(Junction, Junction, LotsPerMinute(60.0), 4.0), -1);
	TestTrue(TEXT("A proper belt is accepted"), System.AddBelt(Input, Junction, LotsPerMinute(60.0), 4.0) >= 0);
	TestEqual(TEXT("An input has only one belt"), System.AddBelt(Input, Output, LotsPerMinute(60.0), 4.0), -1);

	const FAALot Lot = NumberedLot(7);
	auto Run = [&]()
	{
		FAABeltSystem Bench;
		if (!AAScenarios::BuildBeltBench(Bench, 20))
		{
			AddError(TEXT("the belt benchmark layout did not build"));
			return static_cast<uint64>(0);
		}
		for (int32 Step = 0; Step < 3000; ++Step)
		{
			AAScenarios::DriveBeltBench(Bench, Lot);
			Bench.Step(BeltTick);
		}
		TestTrue(TEXT("The benchmark layout delivers lots"), Bench.GetLotsPopped() > 1000);
		TestEqual(TEXT("Lots are accounted for"), Bench.GetLotsPushed(), Bench.GetLotsPopped() + Bench.CountLotsHeld());
		return Bench.ComputeStateHash();
	};
	const uint64 A = Run();
	const uint64 B = Run();
	AddInfo(FString::Printf(TEXT("hash %016llx"), A));
	TestEqual(TEXT("Two runs are bitwise identical"), A, B);
	return true;
}

namespace
{
	struct FRandomBeltScene
	{
		TArray<int32> Inputs;
		TArray<int32> Outputs;
		TArray<int32> Middles;
	};

	/**
	 * A random layout: 1 to 3 inputs, 1 to 3 outputs, 2 to 10 junctions, splitters and mergers.
	 * Every middle node has a belt on towards an output, so nothing is a dead end; extra belts go
	 * anywhere between middle nodes, also backwards, which makes loops.
	 */
	void BuildRandomBelts(FRandomStream& Random, FAABeltSystem& System, FRandomBeltScene& Scene)
	{
		const double Speeds[] = { 30.0, 60.0, 97.0, 240.0, 600.0 };
		const double Lengths[] = { 1.0, 2.0, 5.0, 9.0 };
		const auto Belt = [&](int32 From, int32 To)
		{
			System.AddBelt(From, To, LotsPerMinute(Speeds[Random.RandHelper(UE_ARRAY_COUNT(Speeds))]), Lengths[Random.RandHelper(UE_ARRAY_COUNT(Lengths))]);
		};
		System.Init(1.0);
		const int32 NumInputs = 1 + Random.RandHelper(3);
		const int32 NumOutputs = 1 + Random.RandHelper(3);
		const int32 NumMiddles = 2 + Random.RandHelper(9);
		for (int32 Index = 0; Index < NumInputs; ++Index)
		{
			Scene.Inputs.Add(System.AddInput(1 + Random.RandHelper(3)));
		}
		for (int32 Index = 0; Index < NumOutputs; ++Index)
		{
			Scene.Outputs.Add(System.AddOutput(1 + Random.RandHelper(3)));
		}
		for (int32 Index = 0; Index < NumMiddles; ++Index)
		{
			const int32 Kind = Random.RandHelper(3);
			Scene.Middles.Add(Kind == 0 ? System.AddJunction() : (Kind == 1 ? System.AddSplitter() : System.AddMerger()));
		}
		for (const int32 Input : Scene.Inputs)
		{
			Belt(Input, Scene.Middles[Random.RandHelper(NumMiddles)]);
		}
		for (int32 Index = 0; Index < NumMiddles; ++Index)
		{
			// The way on: to a later middle node, or to an output. The last one always goes to an output.
			const int32 Later = NumMiddles - 1 - Index;
			if (Later > 0 && Random.RandHelper(3) != 0)
			{
				Belt(Scene.Middles[Index], Scene.Middles[Index + 1 + Random.RandHelper(Later)]);
			}
			else
			{
				Belt(Scene.Middles[Index], Scene.Outputs[Random.RandHelper(NumOutputs)]);
			}
		}
		for (const int32 Output : Scene.Outputs)
		{
			Belt(Scene.Middles[Random.RandHelper(NumMiddles)], Output);
		}
		const int32 Extra = Random.RandHelper(NumMiddles + 1);
		for (int32 Index = 0; Index < Extra; ++Index)
		{
			const int32 A = Random.RandHelper(NumMiddles);
			const int32 B = Random.RandHelper(NumMiddles);
			if (A != B)
			{
				Belt(Scene.Middles[A], Scene.Middles[B]);  // any direction: may close a loop
			}
		}
	}
}

/**
 * Random layouts keep the rules. 60 random layouts with splitters, mergers, loops, blocked
 * outputs and a belt removed half-way, 600 ticks each at a random tick length. Tolerances: none
 * on counts and contents; 1e-9 s on times.
 * - Every lot pushed in is, at every moment, on a belt, in a buffer, taken out or handed back:
 *   none lost, none doubled. Every lot taken out is one that was put in, unchanged.
 * - No belt holds more lots than it has room for.
 * - Lots get onto a belt, and arrive at an output fed by one belt, no closer together than the
 *   belt's headway (60 s / lots per minute), and never with a time stamp in the future.
 * - Layouts where no belt is removed empty completely once the inputs stop and the outputs are
 *   emptied: nothing is left stuck, loops included.
 * - A layout run twice gives the same bits, and so does one saved and loaded half-way.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABeltRandomTest, "AASim.Belt.RandomLayoutsKeepTheRules", AASimTests::Flags)
bool FAABeltRandomTest::RunTest(const FString& Parameters)
{
	const int32 NumScenes = 60;
	const int32 NumTicks = 600;
	const int32 MaxDrainTicks = 60000;
	const float TickLengths[] = { 0.05f, 0.1f, 0.25f };
	int32 Failures = 0;
	int64 TotalDelivered = 0;
	int64 TotalPushed = 0;
	int32 LongestDrain = 0;

	for (int32 SceneIndex = 0; SceneIndex < NumScenes && Failures < 5; ++SceneIndex)
	{
		const bool bRemoveABelt = SceneIndex % 2 == 0;
		const auto Fail = [&](const FString& What)
		{
			AddError(FString::Printf(TEXT("layout %d: %s"), SceneIndex, *What));
			++Failures;
		};

		const auto Run = [&](bool bCheck, bool bSaveAndLoad)
		{
			FRandomStream Layout(9000 + SceneIndex);
			FRandomStream Drive(5000 + SceneIndex);
			FAABeltSystem System;
			FRandomBeltScene Scene;
			BuildRandomBelts(Layout, System, Scene);
			const float Dt = TickLengths[Layout.RandHelper(UE_ARRAY_COUNT(TickLengths))];

			TArray<FAALot> Sent;       // by serial number
			TArray<bool> Received;
			TArray<double> LastEntry;  // per belt: the last entry time seen
			TArray<double> LastArrival;  // per output: stamp of the last arrival seen
			TArray<uint64> LastArrivalSerial;
			LastEntry.Init(-1.0e300, System.NumBelts());
			LastArrival.Init(-1.0e300, System.NumNodes());
			LastArrivalSerial.Init(MAX_uint64, System.NumNodes());
			int64 RemovedCount = 0;
			double RemovedQuantity = 0.0;
			bool bOk = true;

			const auto TakeFrom = [&](int32 Output)
			{
				FAALot Lot;
				uint64 Serial = 0;
				if (!System.PopOutput(Output, Lot, &Serial))
				{
					return false;
				}
				if (bCheck && bOk)
				{
					if (!Sent.IsValidIndex(static_cast<int32>(Serial)) || Received[static_cast<int32>(Serial)])
					{
						Fail(FString::Printf(TEXT("lot %llu came out although it was never put in, or came out twice"), Serial));
						bOk = false;
					}
					else if (Lot.Quantity != Sent[static_cast<int32>(Serial)].Quantity || !Lot.Composition.Equals(Sent[static_cast<int32>(Serial)].Composition))
					{
						Fail(FString::Printf(TEXT("lot %llu came out changed"), Serial));
						bOk = false;
					}
					else
					{
						Received[static_cast<int32>(Serial)] = true;
					}
				}
				return true;
			};

			const auto CheckRules = [&]()
			{
				const double Now = System.GetTime();
				// Arrivals at outputs, read before anything is taken out.
				for (const int32 Output : Scene.Outputs)
				{
					const FAABeltNode& Node = System.GetNode(Output);
					// The buffer is first in, first out: lots seen on an earlier tick are at the front,
					// up to and including the last one seen. Everything behind it is new.
					int32 FirstNew = 0;
					for (int32 Slot = 0; Slot < Node.Buffer.Num(); ++Slot)
					{
						if (LastArrivalSerial[Output] != MAX_uint64 && Node.Buffer[Slot].Serial == LastArrivalSerial[Output])
						{
							FirstNew = Slot + 1;
						}
					}
					for (int32 Slot = FirstNew; Slot < Node.Buffer.Num(); ++Slot)
					{
						const FAABeltItem& Item = Node.Buffer[Slot];
						if (Item.ReadyTime > Now + 1.0e-9)
						{
							Fail(FString::Printf(TEXT("a lot arrived at output %d with a time stamp in the future"), Output));
							return false;
						}
						if (Node.In.Num() == 1 && LastArrivalSerial[Output] != MAX_uint64)
						{
							const double Headway = System.GetBelt(Node.In[0]).GetHeadway();
							if (Item.ReadyTime < LastArrival[Output] + Headway - 1.0e-9)
							{
								Fail(FString::Printf(TEXT("two lots arrived at output %d only %.6f s apart; the belt's headway is %.6f s"),
									Output, Item.ReadyTime - LastArrival[Output], Headway));
								return false;
							}
						}
						LastArrival[Output] = Item.ReadyTime;
						LastArrivalSerial[Output] = Item.Serial;
					}
				}
				for (int32 Index = 0; Index < System.NumBelts(); ++Index)
				{
					const FAABelt& Belt = System.GetBelt(Index);
					if (!Belt.bAlive)
					{
						continue;
					}
					if (Belt.Count < 0 || Belt.Count > Belt.NumSlots)
					{
						Fail(FString::Printf(TEXT("belt %d holds %d lots but has room for %d"), Index, Belt.Count, Belt.NumSlots));
						return false;
					}
					if (Belt.LastEntryTime > Now + 1.0e-9)
					{
						Fail(FString::Printf(TEXT("belt %d took a lot at a time in the future"), Index));
						return false;
					}
					if (Belt.LastEntryTime != LastEntry[Index])
					{
						if (Belt.LastEntryTime < LastEntry[Index] + Belt.GetHeadway() - 1.0e-9)
						{
							Fail(FString::Printf(TEXT("belt %d took two lots %.6f s apart; its headway is %.6f s"),
								Index, Belt.LastEntryTime - LastEntry[Index], Belt.GetHeadway()));
							return false;
						}
						LastEntry[Index] = Belt.LastEntryTime;
					}
				}
				if (System.GetLotsPushed() != System.GetLotsPopped() + System.CountLotsHeld() + RemovedCount || System.GetLotsRemoved() != RemovedCount)
				{
					Fail(FString::Printf(TEXT("lots do not add up: %lld pushed, %lld taken out, %lld held, %lld handed back"),
						System.GetLotsPushed(), System.GetLotsPopped(), System.CountLotsHeld(), RemovedCount));
					return false;
				}
				const double In = System.GetQuantityPushed();
				const double Out = System.GetQuantityPopped() + System.GetQuantityHeld() + RemovedQuantity;
				if (FMath::Abs(In - Out) > 1.0e-9 * FMath::Max(1.0, In))
				{
					Fail(FString::Printf(TEXT("quantity does not add up: %.12g in, %.12g accounted for"), In, Out));
					return false;
				}
				return true;
			};

			for (int32 Step = 0; Step < NumTicks && bOk; ++Step)
			{
				for (const int32 Input : Scene.Inputs)
				{
					const int32 Number = Sent.Num();
					FAALot Lot;
					Lot.Quantity = 1.0 + Number % 5;
					const FAACompositionPart Parts[] = { { 1, 0.5 + 0.001 * (Number % 100) }, { 4, 0.5 - 0.001 * (Number % 100) } };
					Lot.Composition = FAAComposition::Make(Parts);
					if (System.PushInput(Input, Lot))
					{
						Sent.Add(Lot);
						Received.Add(false);
					}
				}
				if (Drive.RandHelper(40) == 0)
				{
					System.SetOutputBlocked(Scene.Outputs[Drive.RandHelper(Scene.Outputs.Num())], Drive.RandHelper(2) == 0);
				}
				if (bRemoveABelt && Step == 250)
				{
					TArray<FAALot> Returned;
					System.RemoveBelt(Drive.RandHelper(System.NumBelts()), &Returned);
					RemovedCount += Returned.Num();
					for (const FAALot& Lot : Returned)
					{
						RemovedQuantity += Lot.Quantity;
					}
				}
				if (bSaveAndLoad && Step == 300)
				{
					TArray<uint8> Bytes;
					FMemoryWriter Writer(Bytes);
					System.Serialize(Writer);
					FMemoryReader Reader(Bytes);
					FAABeltSystem Loaded;
					if (!Loaded.Serialize(Reader))
					{
						Fail(TEXT("the belts did not load from their own save"));
						bOk = false;
						break;
					}
					System = MoveTemp(Loaded);
				}
				System.Step(Dt);
				if (bCheck && !CheckRules())
				{
					bOk = false;
					break;
				}
				for (const int32 Output : Scene.Outputs)
				{
					const int32 Mood = Drive.RandHelper(4);  // leave it, take one, or take all
					while (Mood > 0 && TakeFrom(Output) && Mood > 1)
					{
					}
				}
			}

			// The inputs stop, every output is open and emptied each tick: the layout runs empty.
			if (bOk && !bRemoveABelt)
			{
				for (const int32 Output : Scene.Outputs)
				{
					System.SetOutputBlocked(Output, false);
				}
				int32 DrainTicks = 0;
				for (; DrainTicks < MaxDrainTicks && System.CountLotsHeld() > 0; ++DrainTicks)
				{
					System.Step(Dt);
					if (bCheck && !CheckRules())
					{
						bOk = false;
						break;
					}
					for (const int32 Output : Scene.Outputs)
					{
						while (TakeFrom(Output))
						{
						}
					}
				}
				if (bCheck && bOk)
				{
					LongestDrain = FMath::Max(LongestDrain, DrainTicks);
					if (System.CountLotsHeld() != 0)
					{
						Fail(FString::Printf(TEXT("%lld lots were still stuck %d ticks after the inputs stopped"), System.CountLotsHeld(), MaxDrainTicks));
						bOk = false;
					}
					else if (Received.Contains(false))
					{
						Fail(TEXT("the layout is empty but a lot that was put in never came out"));
						bOk = false;
					}
				}
			}
			if (bCheck)
			{
				TotalPushed += System.GetLotsPushed();
				TotalDelivered += System.GetLotsPopped();
			}
			return System.ComputeStateHash();
		};

		const uint64 Checked = Run(true, false);
		const uint64 Again = Run(false, false);
		const uint64 SavedAndLoaded = Run(false, true);
		if (Checked != Again || Checked != SavedAndLoaded)
		{
			Fail(FString::Printf(TEXT("runs differ (%016llx, again %016llx, saved and loaded %016llx)"), Checked, Again, SavedAndLoaded));
		}
	}
	AddInfo(FString::Printf(TEXT("%d random layouts: %lld lots put in, %lld taken out; the slowest layout to run empty took %d ticks"),
		NumScenes, TotalPushed, TotalDelivered, LongestDrain));
	TestEqual(TEXT("No random layout broke a rule"), Failures, 0);
	TestTrue(TEXT("The layouts really carried lots"), TotalDelivered > 20 * NumScenes);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
