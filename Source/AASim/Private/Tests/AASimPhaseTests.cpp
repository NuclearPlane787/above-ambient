#include "AASimFluid.h"
#include "AASimHeat.h"
#include "AASimTestCommon.h"
#include "AASimWorld.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 003a, stage G: phase change, water first.

namespace
{
	using namespace AASimTests;

	FAACellBox GBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	/** The data file's materials behind a filler that conducts nothing (material 0). */
	bool LoadBehindInsulator(FAutomationTestBase& Test, FAAMaterialTable& Out, FAAMaterialTable& Data)
	{
		if (!LoadFastMaterials(Test, Data))
		{
			return false;
		}
		FAAMaterial Insulator;
		Insulator.Name = TEXT("perfect_insulator");
		Insulator.Density = 100.0f;
		Insulator.SpecificHeat = 10.0f;
		Insulator.Conductivity = 0.0f;
		Insulator.bIsSolid = true;
		Out.Add(Insulator);
		for (int32 Index = 0; Index < Data.Num(); ++Index)
		{
			if (Out.Add(Data[Index]) < 0)
			{
				Test.AddError(TEXT("a data material was refused"));
				return false;
			}
		}
		return true;
	}

	FAAHeatParams Closed(float CellSize)
	{
		FAAHeatParams Params = TestParams(CellSize);
		Params.AmbientLossCoefficient = 0.0f;
		Params.BuoyancyDiffusivity = 0.0f;
		return Params;
	}

	bool LoadPhaseFluids(FAutomationTestBase& Test, FAAFluidTable& Fluids)
	{
		FString Error;
		if (!LoadFastFluids(Fluids, Error))
		{
			Test.AddError(FString::Printf(TEXT("Data/fluids.json did not load: %s"), *Error));
			return false;
		}
		return true;
	}
}

/**
 * Melting a 1 m3 ice block takes exactly the latent plus sensible heat.
 *
 * One cell of water (1 m3, 1,000 kg) in a world that conducts nothing, from -10 C to +10 C.
 * By hand, from the material's numbers: mass x (solid specific heat x 10 K + latent heat of
 * fusion + liquid specific heat x 10 K).
 * Tolerances: 1e-12 of that heat for energies (sums of a few doubles); temperatures are floats, so
 * 1e-4 K.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPhaseIceTest, "AASim.Phase.MeltingIceTakesLatentAndSensible", AASimTests::Flags)
bool FAAPhaseIceTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAMaterialTable Data;
	if (!LoadBehindInsulator(*this, Materials, Data))
	{
		return false;
	}
	const int32 Water = Materials.Find(TEXT("water"));
	if (!TestTrue(TEXT("The data file has water as a cell material"), Water > 0))
	{
		return false;
	}
	const FAAMaterial& W = Materials[Water];
	TestEqual(TEXT("Water melts at 0 C"), W.MeltingPoint, 273.15f);
	TestTrue(TEXT("Latent heat uses the same game factor as specific heat"), FMath::Abs(W.LatentHeatFusion - 334000.0 / Data.TimeScale) < 1.0e-3);
	TestTrue(TEXT("Ice has its own specific heat"), W.SolidSpecificHeat > 0.0f && W.SolidSpecificHeat < W.SpecificHeat);

	const double Mass = static_cast<double>(W.Density) * 1.0;  // one cubic metre
	const double Cs = W.SolidSpecificHeat;
	const double Cl = W.SpecificHeat;
	const double L = W.LatentHeatFusion;
	const double Tm = W.MeltingPoint;
	const double Cold = static_cast<double>(273.15f) - 10.0;
	const double Warm = static_cast<double>(273.15f) + 10.0;
	const double Sensible = Mass * (Cs * 10.0 + Cl * 10.0);
	const double Latent = Mass * L;
	const double Hand = Sensible + Latent;

	const FIntVector Cell(8, 8, 8);
	const FAACellBox CellBox(Cell, Cell + FIntVector(1, 1, 1));
	const auto Make = [&](FAAHeatWorld& Heat)
	{
		Heat.Init(Materials, Closed(1.0f));
		Heat.EnsureChunks(GBox(0, 0, 0, 16, 16, 16));
		Heat.SetMaterial(CellBox, Water);
		Heat.SetTemperature(CellBox, static_cast<float>(Cold));
		return Heat.AddMachine(CellBox, 0.0f, 5000.0f, 6000.0f, 4000.0f);
	};

	// The energy a cell holds at a temperature, against the hand calculation.
	{
		FAAHeatWorld Heat;
		Make(Heat);
		const double AtCold = Heat.GetCellEnergyAt(Water, Cold);
		const double AtWarm = Heat.GetCellEnergyAt(Water, Warm);
		TestEqual(TEXT("Ice at -10 C holds mass x solid specific heat x temperature"), AtCold, Mass * Cs * Cold, 1.0e-12 * AtCold);
		TestTrue(FString::Printf(TEXT("From -10 C to +10 C is exactly the latent plus the sensible heat (%.3f against %.3f J)"), AtWarm - AtCold, Hand),
			FMath::Abs((AtWarm - AtCold) - Hand) <= 1.0e-12 * Hand);
		TestEqual(TEXT("The cell is set to -10 C"), static_cast<double>(Heat.GetTemperature(Cell)), Cold, 1.0e-4);
		TestEqual(TEXT("...and holds that energy"), Heat.GetEnergy(Cell), AtCold, 1.0e-9 * AtCold);
		TestEqual(TEXT("...all solid"), Heat.GetMeltedFraction(Cell), 0.0);
	}

	// In three pours: to the melting point, half the latent heat, the rest and on to +10 C.
	{
		FAAHeatWorld Heat;
		const int32 Machine = Make(Heat);
		const double Start = Heat.GetEnergy(Cell);
		TestEqual(TEXT("The cell takes the heat to its melting point"), Heat.AddMachineHeat(Machine, Mass * Cs * 10.0), Mass * Cs * 10.0, 1.0e-6);
		TestEqual(TEXT("...and is at 0 C"), Heat.GetTemperature(Cell), 273.15f, 1.0e-4f);
		TestEqual(TEXT("...still all solid"), Heat.GetMeltedFraction(Cell), 0.0, 1.0e-9);
		Heat.AddMachineHeat(Machine, 0.5 * Latent);
		TestEqual(TEXT("Half the latent heat later it is still at 0 C, to the bit"), Heat.GetTemperature(Cell), 273.15f);
		TestEqual(TEXT("...and half melted"), Heat.GetMeltedFraction(Cell), 0.5, 1.0e-9);
		Heat.AddMachineHeat(Machine, 0.25 * Latent);
		TestEqual(TEXT("Three quarters: still 0 C"), Heat.GetTemperature(Cell), 273.15f);
		TestEqual(TEXT("...three quarters melted"), Heat.GetMeltedFraction(Cell), 0.75, 1.0e-9);
		Heat.AddMachineHeat(Machine, 0.25 * Latent + Mass * Cl * 10.0);
		TestEqual(TEXT("With the rest of the latent heat and the liquid's sensible heat it is at +10 C"), static_cast<double>(Heat.GetTemperature(Cell)), Warm, 1.0e-4);
		TestEqual(TEXT("...all melted"), Heat.GetMeltedFraction(Cell), 1.0);
		TestTrue(TEXT("The cell took exactly the latent plus the sensible heat"), FMath::Abs((Heat.GetEnergy(Cell) - Start) - Hand) <= 1.0e-12 * Hand);
		TestTrue(TEXT("...and the books say so"), FMath::Abs(Heat.GetEnergyFromMachines() - Hand) <= 1.0e-12 * Hand);
		// And back: freezing gives the same heat out again.
		Heat.AddMachineHeat(Machine, -Hand);
		TestEqual(TEXT("Taking the same heat out again freezes it back to -10 C"), static_cast<double>(Heat.GetTemperature(Cell)), Cold, 1.0e-4);
		TestEqual(TEXT("...all solid"), Heat.GetMeltedFraction(Cell), 0.0, 1.0e-9);
		TestTrue(TEXT("...with the energy it started with"), FMath::Abs(Heat.GetEnergy(Cell) - Start) <= 1.0e-12 * Hand);
	}

	// Heated steadily at 10 kW through the solver's own step: how long each part takes.
	{
		FAAHeatWorld Heat;
		const int32 Machine = Make(Heat);
		Heat.SetMachineWatts(Machine, 10000.0f);
		const double Start = Heat.GetEnergy(Cell);
		const float Dt = 0.1f;
		const double PerStep = 10000.0 * static_cast<double>(Dt);
		int32 ReachedMelting = -1;
		int32 LeftMelting = -1;
		int32 ReachedWarm = -1;
		bool bHeldOnPlateau = true;
		bool bNeverFell = true;
		float Last = Heat.GetTemperature(Cell);
		const int32 MaxSteps = static_cast<int32>(Hand / PerStep) + 200;  // count cap
		for (int32 Step = 1; Step <= MaxSteps && ReachedWarm < 0; ++Step)
		{
			Heat.Step(Dt);
			const float Now = Heat.GetTemperature(Cell);
			bNeverFell &= Now >= Last;
			Last = Now;
			const double Melted = Heat.GetMeltedFraction(Cell);
			if (ReachedMelting < 0 && Now >= 273.15f)
			{
				ReachedMelting = Step;
			}
			if (ReachedMelting >= 0 && LeftMelting < 0)
			{
				if (Melted < 1.0)
				{
					bHeldOnPlateau &= Now == 273.15f;
				}
				else
				{
					LeftMelting = Step;
				}
			}
			if (Now >= static_cast<float>(Warm))
			{
				ReachedWarm = Step;
			}
		}
		const double Given = Heat.GetEnergy(Cell) - Start;
		AddInfo(FString::Printf(TEXT("1 m3 of ice at 10 kW: by hand %.0f J in all (%.0f J to reach 0 C, %.0f J to melt, %.0f J to +10 C). Reached 0 C after %.1f s (by hand %.1f), all melted after %.1f s (%.1f), +10 C after %.1f s (%.1f), having taken %.0f J"),
			Hand, Mass * Cs * 10.0, Latent, Mass * Cl * 10.0, ReachedMelting * Dt, Mass * Cs * 10.0 / 10000.0, LeftMelting * Dt, (Mass * Cs * 10.0 + Latent) / 10000.0,
			ReachedWarm * Dt, Hand / 10000.0, Given));
		TestTrue(TEXT("It reached +10 C"), ReachedWarm > 0);
		TestTrue(TEXT("The temperature never fell"), bNeverFell);
		TestTrue(TEXT("While melting the cell stayed at 0 C to the bit"), bHeldOnPlateau);
		// One step is 1,000 J, so each mark is reached within one step of the hand calculation (and
		// one more for a float temperature that reads a hair under the mark).
		TestTrue(TEXT("It reached 0 C when the solid's sensible heat was in"), FMath::Abs(ReachedMelting * PerStep - Mass * Cs * 10.0) <= 2.0 * PerStep);
		TestTrue(TEXT("It was all melted when the latent heat was in as well"), FMath::Abs(LeftMelting * PerStep - (Mass * Cs * 10.0 + Latent)) <= 2.0 * PerStep);
		TestTrue(FString::Printf(TEXT("It reached +10 C when exactly the latent plus sensible heat was in (%.0f against %.0f J)"), Given, Hand), FMath::Abs(Given - Hand) <= 2.0 * PerStep);
		TestTrue(TEXT("What the cell took is what the machine gave"), FMath::Abs(Given - Heat.GetEnergyFromMachines()) <= 1.0e-12 * Hand);
	}

	// By conduction: a block of ice against a block of hot steel, in a world that conducts nothing else.
	{
		const int32 Steel = Materials.Find(TEXT("steel"));
		const FAACellBox Ice = GBox(8, 6, 6, 10, 8, 8);     // 2 x 2 x 2 m3 of ice
		const FAACellBox Hot = GBox(4, 5, 5, 8, 9, 9);      // 4 x 4 x 4 m3 of steel, touching it
		const double SteelC = 64.0 * static_cast<double>(Materials[Steel].Density) * Materials[Steel].SpecificHeat;
		// Energy balance by hand: the steel cools from 400 K to T; the ice warms 10 K, melts, and warms to T.
		const double IceMass = 8.0 * Mass;
		const double Final = (SteelC * 400.0 - IceMass * (Cs * 10.0 + L) + IceMass * Cl * Tm) / (SteelC + IceMass * Cl);
		uint64 Hashes[3] = {};
		for (int32 Variant = 0; Variant < 3; ++Variant)
		{
			FAAHeatParams Params = Closed(1.0f);
			Params.bParallel = Variant == 1;
			Params.bUseFastKernels = Variant != 2;
			FAAHeatWorld Heat;
			Heat.Init(Materials, Params);
			Heat.EnsureChunks(GBox(0, 0, 0, 16, 16, 16));
			Heat.SetMaterial(Ice, Water);
			Heat.SetMaterial(Hot, Steel);
			Heat.SetTemperature(Ice, static_cast<float>(Cold));
			Heat.SetTemperature(Hot, 400.0f);
			const double Start = Heat.GetTotalEnergy();
			bool bIceNeverAboveSteel = true;
			int32 PlateauSteps = 0;
			const int32 Steps = Variant == 0 ? 60000 : 3000;  // 100 minutes for the one that is compared with the hand value
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				Heat.Step(0.1f);
				if (Step == 2999)
				{
					Hashes[Variant] = Heat.ComputeStateHash();  // all three are compared after 5 minutes, in the thick of the melt
				}
				if (Step % 50 == 0)
				{
					const float FarIce = Heat.GetTemperature(FIntVector(9, 7, 7));
					bIceNeverAboveSteel &= FarIce <= Heat.GetTemperature(FIntVector(5, 6, 6)) + 1.0e-3f;
					PlateauSteps += FarIce == 273.15f ? 1 : 0;
				}
			}
			if (Variant == 0)
			{
				const double IceEnd = Heat.GetTemperature(FIntVector(9, 7, 7));
				const double SteelEnd = Heat.GetTemperature(FIntVector(4, 5, 5));
				AddInfo(FString::Printf(TEXT("8 m3 of ice at -10 C against 64 m3 of steel at 400 K: by hand both end at %.3f K (water conducts slowly: they are still closing on it); after 100 minutes the far ice cell is at %.3f K and the far steel cell at %.3f K; the far ice cell sat at 0 C for about %.0f s"),
					Final, IceEnd, SteelEnd, PlateauSteps * 5.0));
				TestTrue(TEXT("Energy is conserved through the melt"), FMath::Abs(Heat.GetTotalEnergy() - Start) <= 1.0e-12 * Start);
				TestTrue(TEXT("The ice melted: all of it is liquid"), Heat.GetMeltedFraction(FIntVector(9, 7, 7)) == 1.0 && Heat.GetMeltedFraction(FIntVector(8, 6, 6)) == 1.0);
				// Water conducts slowly, so the two are not yet even. But once all the ice is liquid, the mean
				// temperature weighted by heat capacity is fixed by the energy balance, whatever the spread.
				double WeightedSum = 0.0;
				double Weight = 0.0;
				for (const FAACellBox& Box : { Ice, Hot })
				{
					for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
					{
						for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
						{
							for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
							{
								const FIntVector At(X, Y, Z);
								const FAAMaterial& M = Materials[Heat.GetMaterial(At)];
								const double Capacity = static_cast<double>(M.Density) * M.SpecificHeat;
								WeightedSum += Capacity * Heat.GetTemperature(At);
								Weight += Capacity;
							}
						}
					}
				}
				const double Mean = WeightedSum / Weight;
				TestTrue(FString::Printf(TEXT("The mean of ice and steel, weighted by heat capacity, is what the energy balance gives (%.4f against %.4f K)"), Mean, Final),
					FMath::Abs(Mean - Final) <= 2.0e-3);
				TestTrue(FString::Printf(TEXT("...and the two are closing on it from either side (%.3f and %.3f K)"), IceEnd, SteelEnd),
					IceEnd < Final && SteelEnd > Final && SteelEnd - IceEnd < 2.0);
				TestTrue(TEXT("The ice was never warmer than the steel"), bIceNeverAboveSteel);
				TestTrue(TEXT("The far ice cell spent time at 0 C on the way"), PlateauSteps > 10);
			}
		}
		TestEqual(TEXT("Serial and parallel give the same bits through a melt"), Hashes[1], Hashes[0]);
		TestEqual(TEXT("Fast rows and one cell at a time give the same bits through a melt"), Hashes[2], Hashes[0]);
	}

	// What the material table refuses.
	{
		FAAMaterialTable Table;
		FAAMaterial Bad = W;
		Bad.Name = TEXT("bad");
		Bad.MeltingPoint = 0.0f;  // latent heat without a melting point
		TestEqual(TEXT("A latent heat without a melting point is refused"), Table.Add(Bad), -1);
		Bad = W;
		Bad.LatentHeatFusion = -1.0f;
		TestEqual(TEXT("A negative latent heat is refused"), Table.Add(Bad), -1);
		Bad = W;
		Bad.MeltingPoint = std::numeric_limits<float>::quiet_NaN();
		TestEqual(TEXT("A NaN melting point is refused"), Table.Add(Bad), -1);
		Bad = W;
		Bad.SolidSpecificHeat = -5.0f;
		TestEqual(TEXT("A negative solid specific heat is refused"), Table.Add(Bad), -1);
		TestEqual(TEXT("Water itself is taken"), Table.Add(W), 0);
	}

	// Save and load in the middle of a melt.
	{
		FAAHeatWorld Heat;
		const int32 Machine = Make(Heat);
		Heat.AddMachineHeat(Machine, Mass * Cs * 10.0 + 0.3 * Latent);
		TArray<uint8> Bytes;
		{
			FMemoryWriter Writer(Bytes);
			TestTrue(TEXT("Saves mid-melt"), Heat.Serialize(Writer));
		}
		FAAHeatWorld Loaded;
		{
			FMemoryReader Reader(Bytes);
			TestTrue(TEXT("Loads"), Loaded.Serialize(Reader));
		}
		TestEqual(TEXT("The loaded cell is as melted"), Loaded.GetMeltedFraction(Cell), Heat.GetMeltedFraction(Cell));
		TestEqual(TEXT("...at 0 C"), Loaded.GetTemperature(Cell), 273.15f);
		TestEqual(TEXT("...and the world hashes the same"), Loaded.ComputeStateHash(), Heat.ComputeStateHash());
	}
	return true;
}

/**
 * A pipe at -15 C freezes and blocks; a heat-traced pipe keeps flowing.
 *
 * Source (water at 10 C) -> pipe -> junction -> exposed pipe -> sink, with a radiator to the outside
 * air at -15 C on the exposed pipe. Two worlds, the same but for heat tracing on the exposed pipe
 * of the second. Flowing, then the sink is shut for 10 minutes, then opened again.
 * Tolerances: 1e-9 of the heat involved for the fluid's books.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPhasePipeTest, "AASim.Phase.PipeFreezesAndBlocks", AASimTests::Flags)
bool FAAPhasePipeTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAFluidTable Fluids;
	if (!LoadFastMaterials(*this, Materials) || !LoadPhaseFluids(*this, Fluids))
	{
		return false;
	}
	const int32 Water = Fluids.Find(TEXT("water"));
	const FAAFluid& W = Fluids[Water];
	TestEqual(TEXT("Water freezes at 0 C"), W.MeltingPoint, 273.15, 1.0e-9);
	TestEqual(TEXT("...and boils at 100 C"), W.BoilingPoint, 373.15, 1.0e-9);
	TestEqual(TEXT("Latent heat of fusion uses the specific heat factor"), W.LatentHeatFusion, 334000.0 / Fluids.TimeScale, 1.0e-6);
	TestEqual(TEXT("Latent heat of vaporisation too"), W.LatentHeatVaporisation, 2257000.0 / Fluids.TimeScale, 1.0e-6);

	const float Outside = 258.15f;  // -15 C
	const float Dt = 1.0f;
	struct FLine
	{
		FAASimWorld World;
		int32 Source = -1, Join = -1, Sink = -1, Feed = -1, Exposed = -1;
		double StartEnergy = 0.0;
	};
	const auto Build = [&](FLine& Line, bool bTraced)
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientTemperature = Outside;
		Line.World.Heat.Init(Materials, Params);
		Line.World.Fluids.Init(Fluids);
		FAAFluidSystem& F = Line.World.Fluids;
		Line.Source = F.AddSource(Water, 0.0, 2.0, 10.0, 283.15);
		Line.Join = F.AddJunction(Water, 0.0);
		Line.Sink = F.AddSink(Water, 0.0, 0.6);
		Line.Feed = F.AddPipe(Line.Source, Line.Join, 2.0, 10.0, 0.05);
		Line.Exposed = F.AddPipe(Line.Join, Line.Sink, 2.0, 20.0, 0.1);
		const int32 Radiator = Line.World.AddRadiator(Line.Exposed, 10.0, 5.0);  // 50 W/K to the outside air
		bool bOk = Line.Source >= 0 && Line.Join >= 0 && Line.Sink >= 0 && Line.Feed >= 0 && Line.Exposed >= 0 && Radiator >= 0;
		if (bTraced)
		{
			bOk = bOk && F.SetSegmentHeatTrace(Line.Exposed, 3000.0, 278.15);
		}
		Line.StartEnergy = F.GetTotalEnergy();
		return bOk;
	};
	const auto BooksOff = [](const FLine& Line)
	{
		const FAAFluidSystem& F = Line.World.Fluids;
		const double Expected = Line.StartEnergy + F.GetEnergyProduced() - F.GetEnergyConsumed() + F.GetEnergyExchanged() + F.GetEnergyTraced() - F.GetEnergyVented();
		return FMath::Abs(F.GetTotalEnergy() - Expected) / FMath::Max(Line.StartEnergy, 1.0);
	};
	FLine Plain;
	FLine Traced;
	if (!TestTrue(TEXT("The two lines are built"), Build(Plain, false) && Build(Traced, true)))
	{
		return false;
	}
	const auto Run = [&](int32 Steps, TFunctionRef<void(int32)> Each)
	{
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			if (!Plain.World.Step(Dt) || !Traced.World.Step(Dt))
			{
				AddError(TEXT("a world did not step"));
				return false;
			}
			Each(Step);
		}
		return true;
	};
	const auto Seg = [](const FLine& Line) -> const FAAFluidSegment& { return Line.World.Fluids.GetSegment(Line.Exposed); };

	// Flowing: the water passes through before it can freeze.
	if (!Run(120, [](int32) {}))
	{
		return false;
	}
	const double FlowingKelvin = Seg(Plain).Temperature;
	TestEqual(TEXT("Flowing: the exposed pipe carries what the sink asks for"), Seg(Plain).Flow, 0.6, 1.0e-9);
	TestTrue(FString::Printf(TEXT("Flowing: the water in it is cooled a little but liquid (%.3f K)"), FlowingKelvin), FlowingKelvin < 283.15 && FlowingKelvin > W.MeltingPoint && Seg(Plain).Frozen == 0.0);

	// The sink is shut: the water stands in the pipe at -15 C.
	Plain.World.Fluids.SetNodeEnabled(Plain.Sink, false);
	Traced.World.Fluids.SetNodeEnabled(Traced.Sink, false);
	int32 ReachedZero = -1;
	int32 HalfFrozen = -1;
	int32 AllFrozen = -1;
	bool bHeldAtZeroWhileFreezing = true;
	bool bTracedStayedLiquid = true;
	double TracedColdest = 1.0e9;
	if (!Run(900, [&](int32 Step)
	{
		const FAAFluidSegment& S = Seg(Plain);
		if (ReachedZero < 0 && S.Temperature <= W.MeltingPoint)
		{
			ReachedZero = Step + 1;
		}
		if (S.Frozen > 0.0 && S.Frozen < 1.0)
		{
			bHeldAtZeroWhileFreezing &= S.Temperature == W.MeltingPoint;
		}
		if (HalfFrozen < 0 && S.Frozen > 0.5)
		{
			HalfFrozen = Step + 1;
		}
		if (AllFrozen < 0 && S.Frozen >= 1.0)
		{
			AllFrozen = Step + 1;
		}
		const FAAFluidSegment& T = Seg(Traced);
		bTracedStayedLiquid &= T.Frozen == 0.0 && T.Temperature >= W.MeltingPoint;
		TracedColdest = FMath::Min(TracedColdest, T.Temperature);
	}))
	{
		return false;
	}
	const double FrozenKelvin = Seg(Plain).Temperature;
	TestTrue(TEXT("Standing at -15 C the water reached 0 C"), ReachedZero > 0);
	TestTrue(TEXT("...held at 0 C to the bit while it froze"), bHeldAtZeroWhileFreezing);
	TestTrue(TEXT("...was more than half frozen later"), HalfFrozen > ReachedZero);
	TestTrue(TEXT("...and all frozen later still"), AllFrozen > HalfFrozen);
	TestTrue(FString::Printf(TEXT("Only then did it get colder than 0 C (%.2f K after 15 minutes)"), FrozenKelvin), FrozenKelvin < W.MeltingPoint && FrozenKelvin >= Outside);
	TestTrue(TEXT("The frozen pipe is blocked"), Seg(Plain).IsBlocked());
	TestTrue(FString::Printf(TEXT("The heat-traced pipe stayed liquid (coldest %.3f K)"), TracedColdest), bTracedStayedLiquid);
	TestTrue(TEXT("...at about its set temperature"), FMath::Abs(Seg(Traced).Temperature - 278.15) < 0.5);
	TestTrue(TEXT("...and heat tracing was used"), Traced.World.Fluids.GetEnergyTraced() > 0.0 && Plain.World.Fluids.GetEnergyTraced() == 0.0);
	TestTrue(TEXT("The feed pipe, with no radiator, is still liquid"), Plain.World.Fluids.GetSegment(Plain.Feed).Frozen == 0.0);

	// Save the frozen world; a loaded copy goes on the same.
	FAASimWorld Loaded;
	{
		TArray<uint8> Bytes;
		FString Error;
		TestTrue(TEXT("Saves with a frozen pipe"), Plain.World.Save(Bytes));
		TestTrue(FString::Printf(TEXT("Loads (%s)"), *Error), Loaded.Load(Bytes, Error));
		TestEqual(TEXT("The loaded world hashes the same"), Loaded.ComputeStateHash(), Plain.World.ComputeStateHash());
		TestEqual(TEXT("...its pipe as frozen"), Loaded.Fluids.GetSegment(Plain.Exposed).Frozen, Seg(Plain).Frozen);
	}

	// The sink is opened again.
	Plain.World.Fluids.SetNodeEnabled(Plain.Sink, true);
	Traced.World.Fluids.SetNodeEnabled(Traced.Sink, true);
	Loaded.Fluids.SetNodeEnabled(Plain.Sink, true);
	bool bPlainNeverFlowed = true;
	if (!Run(60, [&](int32)
	{
		Loaded.Step(Dt);
		bPlainNeverFlowed &= Seg(Plain).Flow == 0.0 && Plain.World.Fluids.GetNode(Plain.Sink).Flow == 0.0;
	}))
	{
		return false;
	}
	TestTrue(TEXT("With the sink open again, nothing flows through the frozen pipe"), bPlainNeverFlowed);
	TestEqual(TEXT("...and nothing through the pipe that feeds it"), Plain.World.Fluids.GetSegment(Plain.Feed).Flow, 0.0);
	TestEqual(TEXT("The heat-traced pipe flows at once"), Seg(Traced).Flow, 0.6, 1.0e-9);
	TestEqual(TEXT("...and the sink gets its water"), Traced.World.Fluids.GetNode(Traced.Sink).Flow, 0.6, 1.0e-9);
	TestEqual(TEXT("The world loaded from the save ran on bit for bit"), Loaded.ComputeStateHash(), Plain.World.ComputeStateHash());

	// Until it thaws: heat tracing is switched on on the frozen pipe.
	TestTrue(TEXT("Heat tracing is put on the frozen pipe"), Plain.World.Fluids.SetSegmentHeatTrace(Plain.Exposed, 5000.0, 278.15));
	int32 Unblocked = -1;
	int32 Flowed = -1;
	if (!Run(600, [&](int32 Step)
	{
		if (Unblocked < 0 && !Seg(Plain).IsBlocked())
		{
			Unblocked = Step + 1;
		}
		if (Flowed < 0 && Seg(Plain).Flow > 0.0)
		{
			Flowed = Step + 1;
		}
	}))
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("exposed pipe (100 kg of water, 50 W/K to air at -15 C): flowing at %.2f K; shut, it reached 0 C after %d s, was half frozen after %d s, all frozen after %d s, and was at %.2f K after 15 minutes. With heat tracing (3 kW, set to 5 C) it never fell below %.2f K. Tracing put on the frozen pipe (5 kW): unblocked after %d s, flowing after %d s"),
		FlowingKelvin, ReachedZero, HalfFrozen, AllFrozen, FrozenKelvin, TracedColdest, Unblocked, Flowed));
	TestTrue(TEXT("Heat tracing thaws the frozen pipe"), Unblocked > 0);
	TestTrue(TEXT("...and it flows again as soon as it is less than half frozen"), Flowed > 0 && Flowed <= Unblocked + 1);
	TestEqual(TEXT("...at what the sink asks for"), Seg(Plain).Flow, 0.6, 1.0e-9);
	TestTrue(TEXT("...liquid"), Seg(Plain).Frozen == 0.0 && Seg(Plain).Temperature >= W.MeltingPoint);

	TestTrue(FString::Printf(TEXT("The plain line's heat books close (off by %.2e)"), BooksOff(Plain)), BooksOff(Plain) <= 1.0e-9);
	TestTrue(FString::Printf(TEXT("The traced line's heat books close (off by %.2e)"), BooksOff(Traced)), BooksOff(Traced) <= 1.0e-9);

	// Refusals.
	FAAFluidSystem& F = Plain.World.Fluids;
	TestFalse(TEXT("Negative tracing watts are refused"), F.SetSegmentHeatTrace(Plain.Exposed, -1.0, 278.15));
	TestFalse(TEXT("NaN tracing watts are refused"), F.SetSegmentHeatTrace(Plain.Exposed, std::numeric_limits<double>::quiet_NaN(), 278.15));
	TestFalse(TEXT("A tracing temperature below 0 K is refused"), F.SetSegmentHeatTrace(Plain.Exposed, 100.0, -5.0));
	TestFalse(TEXT("Tracing a pipe that does not exist is refused"), F.SetSegmentHeatTrace(99, 100.0, 278.15));
	TestTrue(TEXT("...and the pipe keeps the tracing it had"), Seg(Plain).TraceWatts == 5000.0);
	{
		FAAFluidTable Table;
		FAAFluid Bad = W;
		Bad.LatentHeatFusion = 0.0;
		TestEqual(TEXT("A melting point without a latent heat is refused"), Table.Add(Bad), -1);
		Bad = W;
		Bad.BoilingPoint = W.MeltingPoint - 10.0;
		TestEqual(TEXT("A boiling point below the melting point is refused"), Table.Add(Bad), -1);
		Bad = W;
		Bad.MeltingPoint = 0.0;
		TestEqual(TEXT("A latent heat of fusion without a melting point is refused"), Table.Add(Bad), -1);
		Bad = W;
		Bad.LatentHeatVaporisation = std::numeric_limits<double>::infinity();
		TestEqual(TEXT("An infinite latent heat is refused"), Table.Add(Bad), -1);
		TestEqual(TEXT("Water itself is taken"), Table.Add(W), 0);
	}
	return true;
}

/**
 * A tank boils and vents with the books closed.
 *
 * A tank of 1 m3 of water at 90 C is given heat in pours of 100 kJ. By hand: 418.6 kJ (game
 * joules) bring it to 100 C; after that every joule boils 1 / (density x latent heat) m3, which
 * leaves as steam at 100 C.
 * Tolerances: 1e-12 of the tank's energy for the books; 1e-12 m3 for volume.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPhaseTankTest, "AASim.Phase.TankBoilsAndVents", AASimTests::Flags)
bool FAAPhaseTankTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Fluids;
	if (!LoadPhaseFluids(*this, Fluids))
	{
		return false;
	}
	const int32 Water = Fluids.Find(TEXT("water"));
	const FAAFluid& W = Fluids[Water];
	const double PerVolume = W.Density * W.SpecificHeat;          // J/(m3 K)
	const double LatentPerVolume = W.Density * W.LatentHeatVaporisation;  // J/m3

	{
		FAAFluidSystem F;
		F.Init(Fluids);
		const int32 Tank = F.AddBuffer(Water, 0.0, 2.0, 1.0, 363.15);
		const int32 Junction = F.AddJunction(Water, 0.0);
		if (!TestTrue(TEXT("The tank is added"), Tank >= 0))
		{
			return false;
		}
		const double StartEnergy = F.GetTotalEnergy();
		const double ToBoiling = PerVolume * 1.0 * (W.BoilingPoint - 363.15);
		const double Pour = 100000.0;
		double Given = 0.0;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Given += F.AddNodeHeat(Tank, Pour);
		}
		TestEqual(TEXT("Four pours are taken whole"), Given, 4.0 * Pour, 1.0e-6);
		TestEqual(TEXT("Below 100 C the tank only warms"), F.GetNode(Tank).Temperature, 363.15 + 4.0 * Pour / PerVolume, 1.0e-9);
		TestEqual(TEXT("...and loses nothing"), F.GetNode(Tank).Volume, 1.0);
		TestEqual(TEXT("...nothing vented"), F.GetVolumeVented(), 0.0);
		for (int32 Index = 0; Index < 6; ++Index)
		{
			Given += F.AddNodeHeat(Tank, Pour);
		}
		const double Boiled = (Given - ToBoiling) / LatentPerVolume;
		AddInfo(FString::Printf(TEXT("1 m3 of water at 90 C given %.0f J: %.0f J bring it to 100 C; the other %.0f J boil off %.6f m3 (by hand %.6f). The steam carried away %.0f J"),
			Given, ToBoiling, Given - ToBoiling, F.GetVolumeVented(), Boiled, F.GetEnergyVented()));
		TestEqual(TEXT("At 100 C the temperature holds"), F.GetNode(Tank).Temperature, W.BoilingPoint, 1.0e-12);
		TestEqual(TEXT("...and the rest of the heat boils water off: so many joules, so many cubic metres"), F.GetVolumeVented(), Boiled, 1.0e-12);
		TestEqual(TEXT("...out of the tank"), F.GetNode(Tank).Volume, 1.0 - Boiled, 1.0e-12);
		TestEqual(TEXT("The steam took its own heat at 100 C and the latent heat"), F.GetEnergyVented(), Boiled * (PerVolume * W.BoilingPoint + LatentPerVolume), 1.0e-9 * StartEnergy);
		TestTrue(TEXT("Heat books: start + given = held + vented"), FMath::Abs(StartEnergy + Given - F.GetTotalEnergy() - F.GetEnergyVented()) <= 1.0e-12 * StartEnergy);
		TestEqual(TEXT("...and the given heat is booked as exchanged"), F.GetEnergyExchanged(), Given, 1.0e-6);
		TestEqual(TEXT("Volume books: start = held + vented"), F.GetTotalVolume() + F.GetVolumeVented(), 1.0, 1.0e-12);

		// Boiled dry.
		int32 Pours = 0;
		for (; Pours < 400 && F.GetNode(Tank).Volume > 0.0; ++Pours)  // count cap
		{
			Given += F.AddNodeHeat(Tank, 1.0e6);
		}
		TestEqual(TEXT("The tank boils dry"), F.GetNode(Tank).Volume, 0.0);
		TestEqual(TEXT("...everything it held went as steam"), F.GetVolumeVented(), 1.0, 1.0e-12);
		TestTrue(TEXT("Heat books still close"), FMath::Abs(StartEnergy + Given - F.GetTotalEnergy() - F.GetEnergyVented()) <= 1.0e-12 * (StartEnergy + Given));
		TestEqual(TEXT("An empty tank takes no heat"), F.AddNodeHeat(Tank, 1.0e6), 0.0);

		// Refusals.
		TestEqual(TEXT("A junction takes no heat"), F.AddNodeHeat(Junction, 1000.0), 0.0);
		TestEqual(TEXT("A node that does not exist takes no heat"), F.AddNodeHeat(99, 1000.0), 0.0);
		TestEqual(TEXT("NaN joules are refused"), F.AddNodeHeat(Tank, std::numeric_limits<double>::quiet_NaN()), 0.0);
	}

	// Hot water arriving by pipe boils the tank too; and a tank can freeze.
	{
		FAAFluidSystem F;
		F.Init(Fluids);
		const int32 Source = F.AddSource(Water, 0.0, 1.0, 10.0, 393.15);  // 120 C, under pressure in the pipe
		const int32 Tank = F.AddBuffer(Water, 0.0, 50.0, 1.0, 353.15);
		const int32 Pipe = F.AddPipe(Source, Tank, 1.0, 10.0, 0.05);
		const double StartEnergy = F.GetTotalEnergy();
		const double StartVolume = F.GetTotalVolume();
		double Hottest = 0.0;
		for (int32 Step = 0; Step < 1200; ++Step)  // 20 minutes
		{
			F.Step(1.0f);
			Hottest = FMath::Max(Hottest, F.GetNode(Tank).Temperature);
		}
		AddInfo(FString::Printf(TEXT("a tank fed with water at 120 C for 20 minutes: hottest %.3f K, holds %.3f m3, %.3f m3 boiled off; pipe at %.2f K"),
			Hottest, F.GetNode(Tank).Volume, F.GetVolumeVented(), F.GetSegment(Pipe).Temperature));
		TestTrue(TEXT("The tank never gets hotter than 100 C"), Hottest <= W.BoilingPoint);
		TestEqual(TEXT("...and reaches it"), F.GetNode(Tank).Temperature, W.BoilingPoint, 1.0e-9);
		TestTrue(TEXT("...boiling off the surplus"), F.GetVolumeVented() > 0.0);
		TestTrue(TEXT("In the pipe the water stays hotter than 100 C"), F.GetSegment(Pipe).Temperature > W.BoilingPoint);
		TestTrue(TEXT("Volume books close"), FMath::Abs(StartVolume + F.GetVolumeProduced() - F.GetTotalVolume() - F.GetVolumeVented()) <= 1.0e-9 * F.GetVolumeProduced());
		TestTrue(TEXT("Heat books close"), FMath::Abs(StartEnergy + F.GetEnergyProduced() - F.GetTotalEnergy() - F.GetEnergyVented()) <= 1.0e-9 * F.GetEnergyProduced());
	}
	{
		FAAFluidSystem F;
		F.Init(Fluids);
		const int32 Tank = F.AddBuffer(Water, 5.0, 2.0, 1.0, 275.15, 2.0);
		const int32 Sink = F.AddSink(Water, 0.0, 0.3);
		F.AddPipe(Tank, Sink, 1.0, 10.0, 0.05);
		F.SetNodeEnabled(Sink, false);
		const double Span = W.LatentHeatFusion / W.SpecificHeat;
		// Out: 2 K of sensible heat and 60 % of the latent heat.
		const double Taken = F.AddNodeHeat(Tank, -PerVolume * (2.0 + 0.6 * Span));
		TestEqual(TEXT("A tank gives up heat down to 0 C and then freezes"), F.GetNode(Tank).Temperature, W.MeltingPoint, 1.0e-12);
		TestEqual(TEXT("...60 % frozen for 60 % of the latent heat"), F.GetNode(Tank).Frozen, 0.6, 1.0e-9);
		TestEqual(TEXT("...and gave what was asked"), Taken, -PerVolume * (2.0 + 0.6 * Span), 1.0e-6);
		F.SetNodeEnabled(Sink, true);
		for (int32 Step = 0; Step < 20; ++Step)
		{
			F.Step(1.0f);
		}
		TestEqual(TEXT("A tank more than half frozen gives nothing"), F.GetNode(Sink).Flow, 0.0);
		F.AddNodeHeat(Tank, PerVolume * 0.3 * Span);
		for (int32 Step = 0; Step < 20; ++Step)
		{
			F.Step(1.0f);
		}
		TestTrue(TEXT("Thawed to 30 % frozen it gives again"), F.GetNode(Sink).Flow > 0.0);
		// A tank filled below the melting point holds ice.
		const int32 IceTank = F.AddBuffer(Water, 0.0, 2.0, 1.0, 263.15);
		TestEqual(TEXT("A tank filled at -10 C holds ice"), F.GetNode(IceTank).Frozen, 1.0);
		const double IceEnergy = PerVolume * 1.0 * (263.15 - Span);
		F.RemoveNode(Tank);
		F.RemoveNode(Sink);
		TestEqual(TEXT("...whose heat is counted less the latent heat"), F.GetTotalEnergy(), IceEnergy, 1.0e-9 * FMath::Abs(IceEnergy));
	}
	return true;
}

/**
 * A heat exchanger on cells that melt or freeze never takes them past the fluid.
 *
 * Ice has about half the heat capacity of water. An exchanger works out how much heat brings its
 * cells and its fluid to a common temperature, so it must use the heat capacity the cells have now,
 * and a cell that melts or freezes on the way must not move further than the rest.
 * A standing pipe of oil against a block of 8 water cells, through an absurdly strong exchanger.
 * By hand: the common temperature from the two heat capacities (and the latent heat).
 * Tolerances: 1e-3 K for float cell temperatures; 1e-12 of the energy for the books.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPhaseExchangerTest, "AASim.Phase.ExchangerOnIceNeverOvershoots", AASimTests::Flags)
bool FAAPhaseExchangerTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAMaterialTable Data;
	FAAFluidTable Fluids;
	if (!LoadBehindInsulator(*this, Materials, Data) || !LoadPhaseFluids(*this, Fluids))
	{
		return false;
	}
	const int32 Water = Materials.Find(TEXT("water"));
	const int32 Oil = Fluids.Find(TEXT("coolant_oil"));
	const FAAMaterial& W = Materials[Water];
	const double SolidC = 8.0 * static_cast<double>(W.Density) * W.SolidSpecificHeat;  // J/K of the block as ice
	const double LiquidC = 8.0 * static_cast<double>(W.Density) * W.SpecificHeat;
	const double Latent = 8.0 * static_cast<double>(W.Density) * W.LatentHeatFusion;
	const double Tm = W.MeltingPoint;
	const FAACellBox Block = GBox(6, 6, 6, 8, 8, 8);
	const FIntVector Cell(6, 6, 6);

	struct FCase { const TCHAR* Name; float CellKelvin; double OilKelvin; double OilVolume; };
	const FCase Cases[] = {
		{ TEXT("ice at 200 K, oil at 260 K"), 200.0f, 260.0, 5.0 },
		{ TEXT("ice at 270 K, oil at 350 K"), 270.0f, 350.0, 5.0 },
		{ TEXT("water at 280 K, oil at 150 K"), 280.0f, 150.0, 20.0 } };
	for (const FCase& Case : Cases)
	{
		FAASimWorld World;
		World.Heat.Init(Materials, Closed(1.0f));
		World.Heat.EnsureChunks(GBox(0, 0, 0, 16, 16, 16));
		World.Heat.SetMaterial(Block, Water);
		World.Heat.SetTemperature(Block, Case.CellKelvin);
		World.Fluids.Init(Fluids);
		const int32 A = World.Fluids.AddBuffer(Oil, 0.0, 1.0, 0.0, Case.OilKelvin);  // an empty tank, only there to set the pipe's temperature
		const int32 B = World.Fluids.AddJunction(Oil, 0.0);
		const int32 Pipe = World.Fluids.AddPipe(A, B, 120.0, 10.0, Case.OilVolume);
		const int32 Exchanger = World.AddHeatExchanger(Pipe, Block, 1.0e9, 1.0e3);
		if (!TestTrue(FString::Printf(TEXT("%s: the case is built"), Case.Name), Pipe >= 0 && Exchanger >= 0 && World.Fluids.GetSegment(Pipe).Temperature == Case.OilKelvin))
		{
			return false;
		}
		const double OilC = World.Fluids.GetSegmentHeatCapacity(Pipe);
		const double Start = World.Heat.GetTotalEnergy() + World.Fluids.GetTotalEnergy();
		const bool bCellsColder = Case.CellKelvin < Case.OilKelvin;
		bool bOrdered = true;
		double AfterOneCells = 0.0, AfterOneOil = 0.0;
		for (int32 Step = 0; Step < 400; ++Step)
		{
			if (!World.Step(0.1f))
			{
				AddError(TEXT("the world did not step"));
				return false;
			}
			const double Cells = World.Heat.GetTemperature(Cell);
			const double OilNow = World.Fluids.GetSegment(Pipe).Temperature;
			bOrdered &= bCellsColder ? Cells <= OilNow + 1.0e-3 : Cells >= OilNow - 1.0e-3;
			if (Step == 0)
			{
				AfterOneCells = Cells;
				AfterOneOil = OilNow;
			}
		}
		const double CellsEnd = World.Heat.GetTemperature(Cell);
		const double OilEnd = World.Fluids.GetSegment(Pipe).Temperature;
		const double Melted = World.Heat.GetMeltedFraction(Cell);
		// By hand: where the energy balance ends.
		double HandKelvin = 0.0;
		double HandMelted = 0.0;
		if (bCellsColder)
		{
			const double ToMelting = SolidC * (Tm - Case.CellKelvin);
			const double OilHasAboveMelting = OilC * (Case.OilKelvin - Tm);
			if (OilHasAboveMelting <= ToMelting)
			{
				HandKelvin = (SolidC * Case.CellKelvin + OilC * Case.OilKelvin) / (SolidC + OilC);  // the ice only warms
			}
			else
			{
				HandKelvin = Tm;  // the oil has not enough to melt it all (true of the case here)
				HandMelted = (OilHasAboveMelting - ToMelting) / Latent;
			}
		}
		else
		{
			// The water cools to 0 C, freezes whole, and the ice cools on (true of the case here).
			// What the oil takes up = what the water gives cooling to 0 C + its latent heat + what the ice gives below 0 C.
			HandKelvin = (OilC * Case.OilKelvin + SolidC * Tm + LiquidC * (Case.CellKelvin - Tm) + Latent) / (OilC + SolidC);
		}
		AddInfo(FString::Printf(TEXT("%s (block %.0f J/K as ice, %.0f as water; oil %.0f J/K): after one step cells %.3f K, oil %.3f K; at the end cells %.3f K, oil %.3f K, %.1f %% melted; by hand %.3f K and %.1f %%"),
			Case.Name, SolidC, LiquidC, OilC, AfterOneCells, AfterOneOil, CellsEnd, OilEnd, 100.0 * Melted, HandKelvin, 100.0 * HandMelted));
		TestTrue(FString::Printf(TEXT("%s: the cells never pass the oil"), Case.Name), bOrdered);
		TestTrue(FString::Printf(TEXT("%s: cells and oil end at the temperature worked out by hand (%.3f and %.3f against %.3f K)"), Case.Name, CellsEnd, OilEnd, HandKelvin),
			FMath::Abs(CellsEnd - HandKelvin) <= 2.0e-3 && FMath::Abs(OilEnd - HandKelvin) <= 2.0e-3);
		TestTrue(FString::Printf(TEXT("%s: with the part melted worked out by hand (%.4f against %.4f)"), Case.Name, Melted, HandMelted), FMath::Abs(Melted - HandMelted) <= 1.0e-4);
		TestTrue(FString::Printf(TEXT("%s: energy is conserved between the cells and the oil"), Case.Name),
			FMath::Abs(World.Heat.GetTotalEnergy() + World.Fluids.GetTotalEnergy() - Start) <= 1.0e-12 * FMath::Abs(Start));
		if (Case.CellKelvin == 200.0f)
		{
			TestTrue(TEXT("Ice that only warms is at the common temperature after one step of a strong exchanger"),
				FMath::Abs(AfterOneCells - HandKelvin) <= 2.0e-3 && FMath::Abs(AfterOneOil - HandKelvin) <= 2.0e-3);
			TestEqual(TEXT("The heat capacity of a box of ice is the ice's"), World.Heat.GetHeatCapacity(Block), SolidC, 1.0e-9 * SolidC);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
