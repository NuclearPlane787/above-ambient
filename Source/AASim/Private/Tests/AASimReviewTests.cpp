#include "AASimBelt.h"
#include "AASimFluid.h"
#include "AASimLot.h"
#include "AASimWorld.h"
#include "AASimTestCommon.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// Tests written for the findings of an independent review of the sim code (see
// docs/reports/002-sim-core.md, "Review after the stages"). Each one failed before its fix.

namespace
{
	using namespace AASimTests;

	FAACellBox RBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}
}

/**
 * A heat exchanger on a box of mixed materials (a steel cell beside an air cell) and warm, still
 * fluid. Nothing may leave the range between the coldest and the warmest thing at the start, and
 * energy is conserved. Tolerances: 1e-3 K on the range, 1e-9 relative on energy.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAReviewMixedBoxTest, "AASim.Coupled.MixedBoxNoOvershoot", AASimTests::Flags)
bool FAAReviewMixedBoxTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAFluidTable Fluids;
	FString Error;
	if (!LoadFastMaterials(*this, Materials) || !LoadFastFluids(Fluids, Error))
	{
		return false;
	}
	struct FCase
	{
		double U;
		double Area;
	};
	for (const FCase& Case : { FCase{ 1.0e9, 1.0e3 }, FCase{ 400.0, 2.0 } })
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		FAASimWorld World;
		World.Heat.Init(Materials, Params);
		World.Heat.EnsureChunks(RBox(0, 0, 0, 16, 16, 16));
		World.Heat.SetMaterial(RBox(4, 4, 4, 5, 5, 5), Materials.Find(TEXT("steel")));  // (5,4,4) stays air
		World.Fluids.Init(Fluids);
		const int32 Water = Fluids.Find(TEXT("water"));
		const int32 A = World.Fluids.AddJunction(Water, 0.0);
		const int32 B = World.Fluids.AddJunction(Water, 0.0);
		const int32 Pipe = World.Fluids.AddPipe(A, B, 120.0, 10.0);
		const double FluidStart = World.Fluids.GetSegment(Pipe).Temperature;
		const double CellStart = Params.AmbientTemperature;
		TestTrue(TEXT("The exchanger is accepted"), World.AddHeatExchanger(Pipe, RBox(4, 4, 4, 6, 5, 5), Case.U, Case.Area) >= 0);

		const double EnergyStart = World.Heat.GetTotalEnergy() + World.Fluids.GetTotalEnergy();
		const double Low = FMath::Min(FluidStart, CellStart) - 1.0e-3;
		const double High = FMath::Max(FluidStart, CellStart) + 1.0e-3;
		double Hottest = -1.0e300;
		double Coldest = 1.0e300;
		bool bFinite = true;
		for (int32 Step = 0; Step < 200; ++Step)
		{
			World.Step(0.1f);
			for (const FIntVector Cell : { FIntVector(4, 4, 4), FIntVector(5, 4, 4) })
			{
				const double T = World.Heat.GetTemperature(Cell);
				bFinite &= FMath::IsFinite(T);
				Hottest = FMath::Max(Hottest, T);
				Coldest = FMath::Min(Coldest, T);
			}
			const double Fluid = World.Fluids.GetSegment(Pipe).Temperature;
			bFinite &= FMath::IsFinite(Fluid);
			Hottest = FMath::Max(Hottest, Fluid);
			Coldest = FMath::Min(Coldest, Fluid);
		}
		const double EnergyEnd = World.Heat.GetTotalEnergy() + World.Fluids.GetTotalEnergy();
		AddInfo(FString::Printf(TEXT("U x A = %.3g W/K: cells and fluid stayed between %.3f K and %.3f K (started at %.2f K and %.2f K); energy changed by %.3e of itself"),
			Case.U * Case.Area, Coldest, Hottest, CellStart, FluidStart, FMath::Abs(EnergyEnd - EnergyStart) / EnergyStart));
		TestTrue(TEXT("Every temperature stays a number"), bFinite);
		TestTrue(TEXT("Nothing gets hotter than the warmest thing at the start"), Hottest <= High);
		TestTrue(TEXT("Nothing gets colder than the coldest thing at the start"), Coldest >= Low);
		TestTrue(TEXT("Energy is conserved"), FMath::Abs(EnergyEnd - EnergyStart) <= 1.0e-9 * EnergyStart);
	}
	return true;
}

/**
 * A little heat added to one chunk on every tick, from outside, for 2,000 s. The chunk beside it
 * was asleep. Sleeping on vs off. Tolerance: no cell differs by more than 0.05 K (the tolerance
 * of the other sleeping tests), and the heat that was added is in the world, within 5 %.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAReviewSlowHeatTest, "AASim.Heat.SlowOutsideHeatWakesNeighbours", AASimTests::Flags)
bool FAAReviewSlowHeatTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	struct FResult
	{
		TArray<float> Cells;
		double Added = 0.0;
		double Stored = 0.0;
		int32 Asleep = 0;
	};
	const auto Run = [&](bool bSleep)
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.bEnableSleeping = bSleep;
		Params.AmbientLossCoefficient = 0.0f;
		Params.BuoyancyDiffusivity = 0.0f;
		FAAHeatWorld World;
		World.Init(Materials, Params);
		World.EnsureChunks(RBox(0, 0, 0, 32, 16, 16));
		for (int32 Step = 0; Step < 70; ++Step)
		{
			World.Step(0.1f);
		}
		FResult Result;
		const double EnergyStart = World.GetTotalEnergy();
		for (int32 Step = 0; Step < 20000; ++Step)
		{
			Result.Added += World.AddHeat(RBox(0, 0, 0, 16, 16, 16), 0.988);  // about 0.00002 K per cell
			World.Step(0.1f);
		}
		Result.Stored = World.GetTotalEnergy() - EnergyStart;
		Result.Asleep = World.GetStats().NumAsleep;
		for (int32 X = 0; X < 32; ++X)
		{
			Result.Cells.Add(World.GetTemperature(FIntVector(X, 8, 8)));
		}
		return Result;
	};
	const FResult Awake = Run(false);
	const FResult Sleeping = Run(true);
	float Worst = 0.0f;
	for (int32 Index = 0; Index < Awake.Cells.Num(); ++Index)
	{
		Worst = FMath::Max(Worst, FMath::Abs(Awake.Cells[Index] - Sleeping.Cells[Index]));
	}
	AddInfo(FString::Printf(TEXT("worst cell difference %.4f K (tolerance 0.05); far end of the second chunk: %.4f K with sleeping, %.4f K without; of %.0f J added, %.1f %% is in the world with sleeping and %.1f %% without"),
		Worst, Sleeping.Cells.Last(), Awake.Cells.Last(), Sleeping.Added, 100.0 * Sleeping.Stored / Sleeping.Added, 100.0 * Awake.Stored / Awake.Added));
	TestTrue(TEXT("Sleeping on and off agree within 0.05 K"), Worst <= 0.05f);
	TestTrue(TEXT("Without sleeping the added heat is all there"), FMath::Abs(Awake.Stored - Awake.Added) <= 1.0e-6 * Awake.Added);
	TestTrue(TEXT("With sleeping at least 95 % of the added heat is there"), FMath::Abs(Sleeping.Stored - Sleeping.Added) <= 0.05 * Sleeping.Added);
	return true;
}

/**
 * Reusing a steady solution gives the same flows as solving again, also when a source that makes
 * nothing is switched off. Tolerance: none (hashes and flows equal).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAReviewFluidCacheTest, "AASim.Fluid.ReuseMatchesFreshSolve", AASimTests::Flags)
bool FAAReviewFluidCacheTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	FString Error;
	if (!Table.LoadDefault(Error))
	{
		AddError(Error);
		return false;
	}
	const int32 Water = Table.Find(TEXT("water"));
	struct FResult
	{
		double SinkFlow[3] = { 0.0, 0.0, 0.0 };
		uint64 Hash = 0;
	};
	const auto Run = [&](bool bCache)
	{
		FAAFluidSystem System;
		System.Init(Table);
		System.SetSolveCacheEnabled(bCache);
		const int32 Source = System.AddSource(Water, 0.0, 60.0, 30.0, 300.0);
		const int32 Tank = System.AddBuffer(Water, 0.0, 100.0, 50.0, 300.0);
		const int32 Junction = System.AddJunction(Water, 0.0);
		const int32 Sink = System.AddSink(Water, 20.0, 30.0);
		System.AddPipe(Source, Junction, 100.0, 5.0);
		System.AddPipe(Tank, Junction, 100.0, 5.0);
		System.AddPipe(Junction, Sink, 100.0, 5.0);
		FResult Result;
		System.Step(0.1f);
		Result.SinkFlow[0] = System.GetNode(Sink).Flow;
		System.SetNodeRate(Source, 0.0);
		System.Step(0.1f);
		Result.SinkFlow[1] = System.GetNode(Sink).Flow;
		System.SetNodeEnabled(Source, false);
		System.Step(0.1f);
		Result.SinkFlow[2] = System.GetNode(Sink).Flow;
		Result.Hash = System.ComputeStateHash();
		return Result;
	};
	const FResult Reused = Run(true);
	const FResult Fresh = Run(false);
	AddInfo(FString::Printf(TEXT("sink gets %.3f, %.3f, %.3f with reuse and %.3f, %.3f, %.3f when solving every tick"),
		Reused.SinkFlow[0], Reused.SinkFlow[1], Reused.SinkFlow[2], Fresh.SinkFlow[0], Fresh.SinkFlow[1], Fresh.SinkFlow[2]));
	for (int32 Index = 0; Index < 3; ++Index)
	{
		TestEqual(FString::Printf(TEXT("Step %d: the same flow with and without reuse"), Index + 1), Reused.SinkFlow[Index], Fresh.SinkFlow[Index]);
	}
	TestEqual(TEXT("The same state with and without reuse"), Reused.Hash, Fresh.Hash);
	return true;
}

/**
 * Belts so short and fast that a lot crosses them in less than a tick still carry their full
 * rate. Tolerance: rate x 1 minute, +-1 lot.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAReviewShortBeltTest, "AASim.Belt.ShortBeltsKeepTheirRate", AASimTests::Flags)
bool FAAReviewShortBeltTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		double Rate;
		double Length;
		int32 Belts;
		float Tick;
	};
	for (const FCase& Case : { FCase{ 1200.0, 1.0, 1, 0.1f }, FCase{ 600.0, 1.0, 1, 0.25f }, FCase{ 1200.0, 1.0, 3, 0.1f }, FCase{ 900.0, 2.0, 4, 0.5f } })
	{
		FAABeltSystem System;
		System.Init(1.0);
		const int32 Input = System.AddInput(16);
		int32 Previous = Input;
		for (int32 Index = 0; Index < Case.Belts; ++Index)
		{
			const int32 Next = Index == Case.Belts - 1 ? System.AddOutput(16) : System.AddJunction();
			System.AddBelt(Previous, Next, LotsPerMinute(Case.Rate), Case.Length);
			Previous = Next;
		}
		const int32 Output = Previous;
		FAALot Lot;
		Lot.Quantity = 1.0;
		Lot.Composition = FAAComposition::MakePure(1);  // something with no composition would be refused
		const int32 WarmupTicks = FMath::RoundToInt32(10.0f / Case.Tick);
		const int32 MeasureTicks = FMath::RoundToInt32(60.0f / Case.Tick);
		int32 Delivered = 0;
		for (int32 Step = 0; Step < WarmupTicks + MeasureTicks; ++Step)
		{
			while (System.PushInput(Input, Lot))
			{
			}
			System.Step(Case.Tick);
			FAALot Taken;
			while (System.PopOutput(Output, Taken))
			{
				Delivered += Step >= WarmupTicks ? 1 : 0;
			}
		}
		AddInfo(FString::Printf(TEXT("%d belt(s) of %.0f m at %.0f per minute, tick %.2f s: %d delivered in a minute"), Case.Belts, Case.Length, Case.Rate, Case.Tick, Delivered));
		TestTrue(FString::Printf(TEXT("%d belt(s) at %.0f per minute, tick %.2f s: full rate, +-1 lot"), Case.Belts, Case.Rate, Case.Tick),
			FMath::Abs(Delivered - Case.Rate) <= 1.0);
	}
	return true;
}

/** Separating a lot that is already at the purity limit never gives a purer one. Tolerance: limit + 1e-15. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAReviewPureLotTest, "AASim.Lot.SeparateAtThePurityLimit", AASimTests::Flags)
bool FAAReviewPureLotTest::RunTest(const FString& Parameters)
{
	double Purest = 0.0;
	for (const double Rate : { 0.0, 0.1, 0.25, 0.5, 0.75, 0.9, 0.999, 1.0 })
	{
		FAALot Lot;
		Lot.Quantity = 100.0;
		Lot.Composition = FAAComposition::MakePure(6);
		FAALot Product;
		FAALot Tailings;
		AALots::Separate(Lot, TConstArrayView<FAACompositionPart>(), Rate, Product, Tailings);
		for (const FAALot* Pile : { &Product, &Tailings })
		{
			if (Pile->Quantity > 0.0)
			{
				const double Fraction = Pile->Composition.GetFraction(6);
				Purest = FMath::Max(Purest, Fraction);
				TestTrue(FString::Printf(TEXT("Recovery %.3f: a pile is %.17g pure, which must stay below 1"), Rate, Fraction), Fraction < 1.0);
				TestTrue(FString::Printf(TEXT("Recovery %.3f: a pile is %.17g pure, over the limit"), Rate, Fraction), Fraction <= FAAComposition::MaxPurity + 1.0e-15);
			}
		}
		TestEqual(FString::Printf(TEXT("Recovery %.3f: the main component is conserved"), Rate), Product.GetAmount(6) + Tailings.GetAmount(6), Lot.GetAmount(6), 1.0e-10);
		TestEqual(FString::Printf(TEXT("Recovery %.3f: the trace is conserved"), Rate), Product.GetAmount(0) + Tailings.GetAmount(0), Lot.GetAmount(0), 1.0e-22);
		TestEqual(FString::Printf(TEXT("Recovery %.3f: quantity is conserved"), Rate), Product.Quantity + Tailings.Quantity, Lot.Quantity, 1.0e-10);
	}
	AddInfo(FString::Printf(TEXT("purest pile: %.15f (limit %.15f)"), Purest, FAAComposition::MaxPurity));
	return true;
}

/** A tick too long for the heat solver is refused by the whole world, not only by the heat part. Tolerance: none. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAReviewLongStepTest, "AASim.World.TooLongStepIsRefused", AASimTests::Flags)
bool FAAReviewLongStepTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAFluidTable Fluids;
	FString Error;
	if (!LoadFastMaterials(*this, Materials) || !LoadFastFluids(Fluids, Error))
	{
		return false;
	}
	FAASimWorld World;
	World.Heat.Init(Materials, TestParams(1.0f));
	World.Heat.EnsureChunks(RBox(0, 0, 0, 16, 16, 16));
	World.Heat.AddMachine(RBox(4, 4, 4, 6, 6, 6), 5000.0f, 343.15f, 363.15f, 323.15f, Body(Materials));
	World.Fluids.Init(Fluids);
	const int32 Water = Fluids.Find(TEXT("water"));
	const int32 Source = World.Fluids.AddSource(Water, 0.0, 60.0, 5.0, 350.0);
	const int32 Sink = World.Fluids.AddSink(Water, 0.0, 60.0);
	const int32 Pipe = World.Fluids.AddPipe(Source, Sink, 100.0, 10.0);
	World.AddHeatExchanger(Pipe, RBox(4, 4, 4, 6, 6, 6), 200.0, 2.0);
	World.Belts.Init(1.0);
	const int32 In = World.Belts.AddInput(1);
	const int32 Out = World.Belts.AddOutput(1);
	World.Belts.AddBelt(In, Out, LotsPerMinute(60.0), 5.0);
	FAALot Lot;
	Lot.Quantity = 1.0;
	Lot.Composition = FAAComposition::MakePure(1);  // something with no composition would be refused
	World.Belts.PushInput(In, Lot);
	for (int32 Step = 0; Step < 5; ++Step)
	{
		World.Step(0.1f);
	}
	const uint64 Before = World.ComputeStateHash();
	const uint64 TicksBefore = World.GetTickCount();
	const float TooLong = World.Heat.GetMaxStableDt() * 5000.0f;  // more substeps than the solver will do
	TestFalse(TEXT("Step says that it refused"), World.Step(TooLong));
	TestFalse(TEXT("...and for a step of no length, a negative one and one that is not a number"), World.Step(0.0f) || World.Step(-1.0f) || World.Step(std::numeric_limits<float>::quiet_NaN()));
	TestEqual(TEXT("The tick count did not move"), World.GetTickCount(), TicksBefore);
	TestEqual(TEXT("Nothing in the world changed"), World.ComputeStateHash(), Before);
	TestTrue(TEXT("A normal step afterwards works, and says so"), World.Step(0.1f));
	TestEqual(TEXT("The tick count moved by one"), World.GetTickCount(), TicksBefore + 1);

	// Since spec 003a no step may be longer than 60 s, which refuses the step above before the heat
	// solver is asked. So also: a step under that limit which still needs more substeps than the heat
	// solver does (finer cells). The heat part refuses it, so the whole world must, fluids included.
	{
		FAASimWorld Fine;
		Fine.Heat.Init(Materials, TestParams(0.5f));
		Fine.Heat.EnsureChunks(RBox(0, 0, 0, 16, 16, 16));
		Fine.Fluids.Init(Fluids);
		const int32 FineSource = Fine.Fluids.AddSource(Water, 0.0, 60.0, 5.0, 350.0);
		const int32 FineSink = Fine.Fluids.AddSink(Water, 0.0, 60.0);
		Fine.Fluids.AddPipe(FineSource, FineSink, 100.0, 10.0);
		TestTrue(TEXT("The fine world steps"), Fine.Step(0.1f));
		const float MostForHeat = static_cast<float>(Fine.Heat.GetMaxStableDt()) * static_cast<float>(AALimits::MaxConductionSubsteps);
		const float Between = 0.5f * (MostForHeat + AALimits::MaxStepSeconds);
		const uint64 FineBefore = Fine.ComputeStateHash();
		const uint64 FineTicks = Fine.GetTickCount();
		TestTrue(FString::Printf(TEXT("There is a step the world's own limit allows and the heat solver does not (%.1f s)"), Between),
			Between < AALimits::MaxStepSeconds && !Fine.Heat.CanStep(Between));
		TestFalse(TEXT("The world refuses it"), Fine.Step(Between));
		TestEqual(TEXT("...its tick count did not move"), Fine.GetTickCount(), FineTicks);
		TestEqual(TEXT("...and nothing changed, the fluids included"), Fine.ComputeStateHash(), FineBefore);
	}

	// The hash covers what an exchanger is set up as, not only what it did last step: two worlds that
	// differ only in an exchanger must not hash the same.
	const auto HashWith = [&Materials, &Fluids, Water](double U, double Area, const FAACellBox& Box, bool bSecondPipe)
	{
		FAASimWorld Other;
		Other.Heat.Init(Materials, TestParams(1.0f));
		Other.Heat.EnsureChunks(RBox(0, 0, 0, 16, 16, 16));
		Other.Fluids.Init(Fluids);
		const int32 A = Other.Fluids.AddSource(Water, 0.0, 60.0, 5.0, 350.0);
		const int32 B = Other.Fluids.AddSink(Water, 0.0, 60.0);
		const int32 First = Other.Fluids.AddPipe(A, B, 100.0, 10.0);
		const int32 Second = Other.Fluids.AddPipe(A, B, 100.0, 10.0);
		Other.AddHeatExchanger(bSecondPipe ? Second : First, Box, U, Area);
		return Other.ComputeStateHash();
	};
	const uint64 Plain = HashWith(200.0, 2.0, RBox(4, 4, 4, 6, 6, 6), false);
	TestEqual(TEXT("The same world twice hashes the same"), HashWith(200.0, 2.0, RBox(4, 4, 4, 6, 6, 6), false), Plain);
	TestNotEqual(TEXT("Another U gives another hash"), HashWith(300.0, 2.0, RBox(4, 4, 4, 6, 6, 6), false), Plain);
	TestNotEqual(TEXT("Another area gives another hash"), HashWith(200.0, 3.0, RBox(4, 4, 4, 6, 6, 6), false), Plain);
	TestNotEqual(TEXT("Another box gives another hash"), HashWith(200.0, 2.0, RBox(4, 4, 4, 6, 6, 7), false), Plain);
	TestNotEqual(TEXT("Another pipe gives another hash"), HashWith(200.0, 2.0, RBox(4, 4, 4, 6, 6, 6), true), Plain);
	return true;
}

/**
 * Head belongs to the fluid that has it. A tank up a hill does not let a source without head
 * fill it or feed a sink beside it, and a source's head does not carry tank water up.
 * Tolerance: 1e-9 m3/min on flows, 1e-6 m3 on volumes.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAReviewHeadTest, "AASim.Fluid.HeadBelongsToTheFluid", AASimTests::Flags)
bool FAAReviewHeadTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Table;
	FString Error;
	if (!Table.LoadDefault(Error))
	{
		AddError(Error);
		return false;
	}
	const int32 Water = Table.Find(TEXT("water"));
	const double Eps = 1.0e-9;

	// A: a source with no head, a pipe, a tank 100 m up. Empty or half full, the tank gets nothing.
	for (const double StartVolume : { 0.0, 5.0 })
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 Source = System.AddSource(Water, 0.0, 60.0, 0.0, 300.0);
		const int32 Tank = System.AddBuffer(Water, 100.0, 10.0, StartVolume, 300.0);
		System.AddPipe(Source, Tank, 100.0, 5.0);
		double MostFill = 0.0;
		for (int32 Step = 0; Step < 20; ++Step)
		{
			System.Step(0.1f);
			MostFill = FMath::Max(MostFill, System.GetNode(Tank).Fill);
		}
		AddInfo(FString::Printf(TEXT("A: tank 100 m above a source without head, starting at %.0f m3: fill %.3f m3/min, volume now %.3f m3"), StartVolume, MostFill, System.GetNode(Tank).Volume));
		TestEqual(TEXT("A: a source without head does not fill a tank 100 m up"), MostFill, 0.0, Eps);
		TestEqual(TEXT("A: the tank keeps its volume"), System.GetNode(Tank).Volume, StartVolume, 1.0e-6);
		TestEqual(TEXT("A: the source makes nothing"), System.GetVolumeProduced(), 0.0, 1.0e-6);
	}

	// B: source without head, a junction, a sink 10 m up, and a tank 10 m up on the same junction.
	// The sink gets tank water while there is some, and nothing after; the source never helps.
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 Source = System.AddSource(Water, 0.0, 60.0, 0.0, 300.0);
		const int32 Junction = System.AddJunction(Water, 0.0);
		const int32 Sink = System.AddSink(Water, 10.0, 30.0);
		const int32 Tank = System.AddBuffer(Water, 10.0, 10.0, 3.0, 300.0);
		System.AddPipe(Source, Junction, 100.0, 5.0);
		System.AddPipe(Junction, Sink, 100.0, 5.0);
		System.AddPipe(Tank, Junction, 100.0, 5.0);
		System.Step(0.1f);
		TestEqual(TEXT("B: while the tank has water the sink gets its 30"), System.GetNode(Sink).Flow, 30.0, Eps);
		TestEqual(TEXT("B: ...from the tank"), System.GetNode(Tank).Drain, 30.0, Eps);
		for (int32 Step = 0; Step < 200; ++Step)
		{
			System.Step(0.1f);
		}
		AddInfo(FString::Printf(TEXT("B: sink 10 m up beside a tank that held 3 m3: %.4f m3 delivered in all, %.4f m3 made by the source, sink now gets %.3f"),
			System.GetVolumeConsumed(), System.GetVolumeProduced(), System.GetNode(Sink).Flow));
		TestEqual(TEXT("B: the sink got exactly what the tank held"), System.GetVolumeConsumed(), 3.0, 1.0e-6);
		TestEqual(TEXT("B: the source, which cannot reach 10 m, made nothing"), System.GetVolumeProduced(), 0.0, 1.0e-6);
		TestEqual(TEXT("B: with the tank empty the sink gets nothing"), System.GetNode(Sink).Flow, 0.0, Eps);
		TestEqual(TEXT("B: the tank is empty"), System.GetNode(Tank).Volume, 0.0, 1.0e-6);
	}

	// C: a water tower. Source, pump with 35 m of head, tank and sink 30 m up. The pump serves the
	// sink and fills the tank; with the source off the tank serves the sink until it is empty.
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 Source = System.AddSource(Water, 0.0, 60.0, 0.0, 300.0);
		const int32 Low = System.AddJunction(Water, 0.0);
		const int32 High = System.AddJunction(Water, 30.0);
		const int32 Tank = System.AddBuffer(Water, 30.0, 20.0, 0.0, 300.0);
		const int32 Sink = System.AddSink(Water, 30.0, 30.0);
		System.AddPipe(Source, Low, 100.0, 5.0);
		System.AddPump(Low, High, 100.0, 35.0);
		System.AddPipe(High, Tank, 100.0, 5.0);
		System.AddPipe(High, Sink, 100.0, 5.0);
		System.Step(0.1f);
		TestEqual(TEXT("C: through the pump the sink gets its 30"), System.GetNode(Sink).Flow, 30.0, Eps);
		TestEqual(TEXT("C: ...and the other 30 fills the tank"), System.GetNode(Tank).Fill, 30.0, Eps);
		for (int32 Step = 0; Step < 100; ++Step)
		{
			System.Step(0.1f);
		}
		const double Stored = System.GetNode(Tank).Volume;
		TestTrue(TEXT("C: the tank has filled"), Stored > 4.9);
		System.SetNodeEnabled(Source, false);
		System.Step(0.1f);
		TestEqual(TEXT("C: with the source off the tank serves the sink"), System.GetNode(Sink).Flow, 30.0, Eps);
		TestEqual(TEXT("C: ...by draining"), System.GetNode(Tank).Drain, 30.0, Eps);
	}

	// D: a source with 30 m of head making 10, a tank on the ground, a sink 20 m up asking for 30.
	// The sink gets the source's 10. Tank water has no head to follow it up.
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 Source = System.AddSource(Water, 0.0, 10.0, 30.0, 300.0);
		const int32 Tank = System.AddBuffer(Water, 0.0, 100.0, 50.0, 300.0);
		const int32 Junction = System.AddJunction(Water, 0.0);
		const int32 Sink = System.AddSink(Water, 20.0, 30.0);
		System.AddPipe(Source, Junction, 100.0, 5.0);
		System.AddPipe(Tank, Junction, 100.0, 5.0);
		System.AddPipe(Junction, Sink, 100.0, 5.0);
		System.Step(0.1f);
		AddInfo(FString::Printf(TEXT("D: sink 20 m up gets %.3f (source makes 10 with 30 m of head; tank on the ground drains %.3f)"), System.GetNode(Sink).Flow, System.GetNode(Tank).Drain));
		TestEqual(TEXT("D: the sink gets what the source makes"), System.GetNode(Sink).Flow, 10.0, Eps);
		TestEqual(TEXT("D: the tank on the ground gives nothing to a sink 20 m up"), System.GetNode(Tank).Drain, 0.0, Eps);
	}

	// E: the same with a second sink on the ground. The ground sink is topped up by the tank; the
	// high sink only ever gets source water.
	{
		FAAFluidSystem System;
		System.Init(Table);
		const int32 Source = System.AddSource(Water, 0.0, 20.0, 30.0, 300.0);
		const int32 Tank = System.AddBuffer(Water, 0.0, 100.0, 50.0, 300.0);
		const int32 Junction = System.AddJunction(Water, 0.0);
		const int32 HighSink = System.AddSink(Water, 20.0, 30.0);
		const int32 GroundSink = System.AddSink(Water, 0.0, 30.0);
		System.AddPipe(Source, Junction, 100.0, 5.0);
		System.AddPipe(Tank, Junction, 100.0, 5.0);
		System.AddPipe(Junction, HighSink, 100.0, 5.0);
		System.AddPipe(Junction, GroundSink, 100.0, 5.0);
		System.Step(0.1f);
		const double High = System.GetNode(HighSink).Flow;
		const double Ground = System.GetNode(GroundSink).Flow;
		AddInfo(FString::Printf(TEXT("E: high sink %.3f, ground sink %.3f, source %.3f, tank drains %.3f"), High, Ground, System.GetNode(Source).Flow, System.GetNode(Tank).Drain));
		TestEqual(TEXT("E: the ground sink gets all it asks for"), Ground, 30.0, Eps);
		TestEqual(TEXT("E: the high sink gets all the source makes, since only source water can reach it"), High, 20.0, Eps);
		TestEqual(TEXT("E: the source runs flat out"), System.GetNode(Source).Flow, 20.0, Eps);
		TestEqual(TEXT("E: the tank gives the rest"), System.GetNode(Tank).Drain, High + Ground - 20.0, Eps);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
