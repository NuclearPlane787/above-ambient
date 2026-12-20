#include "AASimWorld.h"
#include "AASimScenarios.h"
#include "AASimTestCommon.h"
#include "Math/RandomStream.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 002b, method 1: cross-system invariants.
// One small random world per seed, with heat cells, machines, fluid networks, heat exchangers,
// radiators, lots and belts all running together. After every tick the books are checked.
// A failure names the seed, the tick, the settings of that seed, the invariant and the numbers.
//
// To turn one failing seed into its own test: call AASimInvariant::RunInvariantSeed(Seed, Ticks, Failure).

namespace AASimInvariant
{
	using namespace AASimTests;

	// ---- How much is run ----
	constexpr int32 NumSeeds = 500;
	constexpr int32 NumTicks = 200;
	constexpr float TickSeconds = 0.1f;
	/** Every cell temperature is read on every this-many-th tick and on the last one (the totals are checked every tick). */
	constexpr int32 CellScanEveryTicks = 16;
	/** The test stops after this many failing seeds. */
	constexpr int32 MaxReportedFailures = 8;

	// ---- Hard caps of the loops ----
	constexpr int32 MaxBlocks = 3;
	constexpr int32 MaxMachines = 3;
	constexpr int32 MaxPopsPerOutputPerTick = 64;
	/** Component ids 0..9, as in Data/components.json. */
	constexpr int32 NumLotComponents = 10;

	// ---- Tolerances ----
	/**
	 * Energy books of the fluids and of the heat that exchangers count, relative to the energy
	 * involved (stored at the start plus everything that went in or out). All of it is kept in
	 * doubles, and the exchangers hand the fluid exactly what the cells gave up, so only the rounding
	 * of sums of doubles is left: about 1e-16 x sqrt(number of terms), far below 1e-12.
	 */
	constexpr double EnergyTolerance = 1.0e-9;
	/**
	 * Energy books of the heat world, and of the whole world (which contains it), relative to the
	 * energy involved. Not 1e-9: that was what spec 002b assumed, and seed 34 broke it.
	 *
	 * Cell temperatures are float32. Adding heat to a cell is exact (every cell keeps the rounding
	 * remainder, GetTotalEnergy counts it, and what a machine still owes is counted here). Conduction
	 * between two cells of one material is exact too. Conduction between two different materials is
	 * not: each side of the face has its own float coefficient, and the two agree only to float
	 * precision, so up to 2 x 2^-24 = 1.2e-7 of the heat that crosses such a face is made or lost.
	 * (Measured on the placeholder materials: 0.8e-9 to 5.3e-8. See the Seed34 test below.)
	 * Heat that leaves a machine crosses a few such faces on its way out (body to air, air to wall),
	 * and the scale used here counts that heat only once, so the bound is a few times 1.2e-7 of the
	 * scale. 1e-6 gives that room. What it costs: in these worlds 1e-6 is a few hundred joules, so a
	 * single lost tick of one machine's heat (100 J to 3 kJ) can hide under it. A leak that repeats
	 * every tick cannot: over the 200 ticks of a seed it adds up to far more.
	 */
	constexpr double HeatEnergyTolerance = 1.0e-6;
	/** Fluid volume books: volumes are doubles and only sums round; same form and size as AASim.Fluid tests (1e-9). */
	constexpr double VolumeTolerance = 1.0e-9;
	/**
	 * Lot books, relative to the quantity minted. Belts carry lots unchanged; Merge and Separate
	 * round a few float steps of a double each (1e-16), and the MaxPurity rule works at 1e-12.
	 * 1e-9 is three orders above both.
	 */
	constexpr double LotTolerance = 1.0e-9;
	/** Fractions of one composition sum to 1: rounding is about 1e-15, the purity trace is 1e-12; 1e-9 only trips on a real error. */
	constexpr double FractionSumTolerance = 1.0e-9;

	struct FAmounts
	{
		double PerComponent[NumLotComponents] = {};
		double Unknown = 0.0;  // components outside 0..9: there should never be any
	};

	/** What a run did, so the test can show it was not empty. */
	struct FRunStats
	{
		int64 LotsPushed = 0;
		int64 LotsPopped = 0;
		double VolumeConsumed = 0.0;
		double JoulesFromMachines = 0.0;
		double JoulesLostToAmbient = 0.0;
		double JoulesRadiated = 0.0;
		double JoulesExchangedGross = 0.0;
		int32 Trips = 0;
	};

	/**
	 * Parts of a seed's world that can be left out, to shrink a failing seed to the least that still
	 * fails. Every random number is still drawn, so what is left is the same world as before.
	 */
	struct FShrink
	{
		bool bNoMachineHeat = false;     // machines are there, but make no heat
		bool bNoMachineBodies = false;   // their boxes stay air
		bool bNoExchangers = false;      // no heat exchangers between cells and pipes
		bool bNoBlocks = false;          // no blocks of other materials at other temperatures
		bool bNoBlockMaterials = false;  // the blocks keep their temperatures but stay air
		bool bNoBuoyancy = false;
		bool bNoAmbientLoss = false;
		bool bNoAmbientChanges = false;  // the outside temperature stays as it is
	};

	/** The heat books of a run, tick by tick, for measuring an error instead of judging it. */
	struct FHeatTrace
	{
		TArray<double> Residual;  // joules the heat world's books are off by after each tick
		double Scale = 0.0;       // joules the tolerance is relative to, at the end
	};

	static FAACellBox IBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	static void AddLotAmounts(FAmounts& Amounts, const FAALot& Lot)
	{
		for (const FAACompositionPart& Part : Lot.Composition.Parts)
		{
			const double Amount = Lot.Quantity * Part.Fraction;
			if (Part.Component >= 0 && Part.Component < NumLotComponents)
			{
				Amounts.PerComponent[Part.Component] += Amount;
			}
			else
			{
				Amounts.Unknown += Amount;
			}
		}
	}

	/** A composition is either empty ("not specified") or has every fraction in [0, 1] and fractions summing to 1. */
	static bool CheckComposition(const FAAComposition& Composition, const TCHAR* What, int32 Index, FString& OutDetails)
	{
		if (Composition.IsEmpty())
		{
			return true;
		}
		double Sum = 0.0;
		for (const FAACompositionPart& Part : Composition.Parts)
		{
			if (!FMath::IsFinite(Part.Fraction) || Part.Fraction < 0.0 || Part.Fraction > 1.0)
			{
				OutDetails = FString::Printf(TEXT("%s %d: component %d has fraction %.12e, outside [0, 1]"), What, Index, Part.Component, Part.Fraction);
				return false;
			}
			Sum += Part.Fraction;
		}
		if (!(FMath::Abs(Sum - 1.0) <= FractionSumTolerance))
		{
			OutDetails = FString::Printf(TEXT("%s %d: %d fractions sum to %.15f, off by %.3e (tolerance %.0e)"), What, Index, Composition.Num(), Sum, Sum - 1.0, FractionSumTolerance);
			return false;
		}
		return true;
	}

	static bool CheckLot(const FAALot& Lot, const TCHAR* What, int32 Index, FString& OutDetails)
	{
		if (!FMath::IsFinite(Lot.Quantity) || Lot.Quantity < 0.0)
		{
			OutDetails = FString::Printf(TEXT("%s %d: quantity %.12e is not a finite number >= 0"), What, Index, Lot.Quantity);
			return false;
		}
		return CheckComposition(Lot.Composition, What, Index, OutDetails);
	}

	static FAAComposition RandomComposition(FRandomStream& Rng)
	{
		TArray<FAACompositionPart> Parts;
		const int32 Count = Rng.RandRange(1, 4);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FAACompositionPart Part;
			Part.Component = Rng.RandRange(0, NumLotComponents - 1);
			Part.Fraction = Rng.FRandRange(0.01f, 1.0f);
			Parts.Add(Part);
		}
		FAAComposition Result = FAAComposition::Make(Parts);
		if (Result.IsEmpty())
		{
			// Only the trace component was drawn, which Make turns into "not specified". A lot that
			// is not specified takes on the composition of whatever it is merged with (documented
			// in FAAComposition::Mix), so per-component mass cannot be counted for it: the first
			// version of this test failed on 8 of its first 14 seeds for that reason alone. The
			// books below are for specified lots only.
			Result = FAAComposition::MakePure(1);
		}
		return Result;
	}

	/**
	 * Builds the random world of one seed, runs it for Ticks ticks and checks every invariant after
	 * every tick. Returns false at the first broken invariant, with seed, tick, invariant and
	 * numbers in OutFailure. Everything random comes from the seed.
	 */
	static bool RunInvariantSeed(int32 Seed, int32 Ticks, FString& OutFailure, FRunStats* OutStats = nullptr,
		const FShrink& Shrink = FShrink(), FHeatTrace* OutTrace = nullptr)
	{
		OutFailure.Reset();
		int32 Tick = -1;  // -1: still building
		FString Config;
		const auto Fail = [&](const TCHAR* Invariant, const FString& Details)
		{
			OutFailure = FString::Printf(TEXT("seed %d, tick %d of %d (%s): %s: %s"), Seed, Tick, Ticks, *Config, Invariant, *Details);
			return false;
		};

		FAAMaterialTable Materials;
		FAAFluidTable FluidTable;
		FString LoadError;
		if (!Materials.LoadDefault(LoadError))
		{
			return Fail(TEXT("setup"), FString::Printf(TEXT("Data/materials.json did not load: %s"), *LoadError));
		}
		if (!FluidTable.LoadDefault(LoadError) || FluidTable.Num() <= 0)
		{
			return Fail(TEXT("setup"), FString::Printf(TEXT("Data/fluids.json did not load: %s"), *LoadError));
		}

		FRandomStream Rng(Seed);
		FAASimWorld World;

		// ---- Heat world ----
		FAAHeatParams Params = TestParams(1.0f);
		Params.bEnableSleeping = (Seed % 4) == 3;
		Params.bParallel = (Seed % 8) >= 4;
		const float LossChoices[3] = { 0.0f, 5.0f, 20.0f };
		Params.AmbientLossCoefficient = LossChoices[Rng.RandRange(0, 2)];
		Params.BuoyancyDiffusivity = Rng.RandRange(0, 1) == 1 ? 1.0f : 0.0f;
		const bool bNegativeChunk = Rng.RandRange(0, 2) == 0;
		if (Shrink.bNoBuoyancy)
		{
			Params.BuoyancyDiffusivity = 0.0f;
		}
		if (Shrink.bNoAmbientLoss)
		{
			Params.AmbientLossCoefficient = 0.0f;
		}
		const int32 MinX = bNegativeChunk ? -16 : 0;
		const int32 MaxX = 32;
		Config = FString::Printf(TEXT("sleeping %d, parallel %d, ambient loss %.0f, buoyancy %.0f, chunk at negative x %d"),
			Params.bEnableSleeping ? 1 : 0, Params.bParallel ? 1 : 0, Params.AmbientLossCoefficient, Params.BuoyancyDiffusivity, bNegativeChunk ? 1 : 0);

		if (!World.Heat.Init(Materials, Params))
		{
			return Fail(TEXT("setup"), TEXT("Heat.Init refused the materials"));
		}
		World.Heat.EnsureChunks(IBox(MinX, 0, 0, MaxX, 16, 16));

		const TCHAR* SolidNames[4] = { TEXT("steel"), TEXT("copper"), TEXT("concrete"), TEXT("insulation") };
		TArray<FAACellBox> Blocks;
		for (int32 Index = 0; Index < MaxBlocks; ++Index)
		{
			const int32 SX = Rng.RandRange(1, 4);
			const int32 SY = Rng.RandRange(1, 4);
			const int32 SZ = Rng.RandRange(1, 4);
			const int32 X0 = Rng.RandRange(MinX, MaxX - SX);
			const int32 Y0 = Rng.RandRange(0, 16 - SY);
			const int32 Z0 = Rng.RandRange(0, 16 - SZ);
			const FAACellBox Block = IBox(X0, Y0, Z0, X0 + SX, Y0 + SY, Z0 + SZ);
			const int32 Material = Materials.Find(SolidNames[Rng.RandRange(0, 3)]);
			const float BlockTemperature = Rng.FRandRange(200.0f, 500.0f);
			if (Material >= 0 && !Shrink.bNoBlocks && !Shrink.bNoBlockMaterials)
			{
				World.Heat.SetMaterial(Block, Material);
			}
			if (!Shrink.bNoBlocks)
			{
				World.Heat.SetTemperature(Block, BlockTemperature);
			}
			Blocks.Add(Block);
		}

		const int32 NumMachines = Rng.RandRange(1, MaxMachines);
		TArray<FAACellBox> MachineBoxes;
		for (int32 Index = 0; Index < NumMachines; ++Index)
		{
			const int32 X0 = Rng.RandRange(MinX, MaxX - 2);
			const int32 Y0 = Rng.RandRange(0, 14);
			const int32 Z0 = Rng.RandRange(0, 14);
			const FAACellBox MachineBox = IBox(X0, Y0, Z0, X0 + 2, Y0 + 2, Z0 + 2);
			const float MachineWatts = Rng.FRandRange(1000.0f, 30000.0f);
			const int32 Machine = World.Heat.AddMachine(MachineBox, Shrink.bNoMachineHeat ? 0.0f : MachineWatts,
				AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Shrink.bNoMachineBodies ? -1 : Body(Materials));
			if (Machine < 0)
			{
				return Fail(TEXT("setup"), TEXT("AddMachine refused a 2 x 2 x 2 box"));
			}
			MachineBoxes.Add(MachineBox);
		}

		// ---- Fluids: one closed coolant loop per machine, and one open network with a source, a sink and a tank ----
		World.Fluids.Init(FluidTable);
		World.Fluids.SetParallel(Params.bParallel);
		const int32 NumFluids = FluidTable.Num();
		for (int32 Index = 0; Index < NumMachines; ++Index)
		{
			const int32 Fluid = Rng.RandRange(0, NumFluids - 1);
			const double Rate = Rng.FRandRange(20.0f, 120.0f);
			const int32 A = World.Fluids.AddJunction(Fluid, 0.0);
			const int32 B = World.Fluids.AddJunction(Fluid, 0.0);
			const int32 C = World.Fluids.AddJunction(Fluid, 2.0);
			const int32 D = World.Fluids.AddJunction(Fluid, 2.0);
			const int32 Pump = World.Fluids.AddPump(A, B, Rate, 10.0);
			const int32 ExchangerPipe = World.Fluids.AddPipe(B, C, 2.0 * Rate, Rng.FRandRange(2.0f, 20.0f));
			const int32 RadiatorPipe = World.Fluids.AddPipe(C, D, 2.0 * Rate, Rng.FRandRange(2.0f, 20.0f));
			const int32 ReturnPipe = World.Fluids.AddPipe(D, A, 2.0 * Rate, Rng.FRandRange(2.0f, 20.0f));
			if (Pump < 0 || ExchangerPipe < 0 || RadiatorPipe < 0 || ReturnPipe < 0)
			{
				return Fail(TEXT("setup"), TEXT("a coolant loop could not be built"));
			}
			// One loop in five gets an absurdly strong exchanger: it must only equalise, never overshoot.
			const double U = Rng.RandRange(0, 4) == 0 ? 1.0e9 : static_cast<double>(Rng.FRandRange(50.0f, 1000.0f));
			const double ExchangerArea = Rng.FRandRange(1.0f, 4.0f);
			if (!Shrink.bNoExchangers && World.AddHeatExchanger(ExchangerPipe, MachineBoxes[Index], U, ExchangerArea) < 0)
			{
				return Fail(TEXT("setup"), TEXT("AddHeatExchanger refused a machine box"));
			}
			// One random number per statement, here and below: the order in which a compiler works out
			// the arguments of one call is not fixed, and a seed must give the same world in every build.
			const bool bRadiator = Rng.RandRange(0, 2) != 0;
			const double RadiatorU = Rng.FRandRange(100.0f, 800.0f);
			const double RadiatorArea = Rng.FRandRange(1.0f, 5.0f);
			if (bRadiator && World.AddRadiator(RadiatorPipe, RadiatorU, RadiatorArea) < 0)
			{
				return Fail(TEXT("setup"), TEXT("AddRadiator refused a pipe"));
			}
		}

		const int32 OpenFluid = Rng.RandRange(0, NumFluids - 1);
		const double SourceRate = Rng.FRandRange(10.0f, 120.0f);
		const double SourceTemperature = Rng.FRandRange(280.0f, 350.0f);
		const int32 OpenSource = World.Fluids.AddSource(OpenFluid, 0.0, SourceRate, 10.0, SourceTemperature);
		const int32 OpenJunction = World.Fluids.AddJunction(OpenFluid, 1.0);
		const int32 OpenSink = World.Fluids.AddSink(OpenFluid, 2.0, Rng.FRandRange(5.0f, 150.0f));
		const double TankCapacity = Rng.FRandRange(2.0f, 10.0f);
		const double TankVolume = TankCapacity * Rng.FRand();
		const double TankTemperature = Rng.FRandRange(280.0f, 350.0f);
		const int32 Tank = World.Fluids.AddBuffer(OpenFluid, 3.0, TankCapacity, TankVolume, TankTemperature, 2.0);
		if (OpenSource < 0 || OpenJunction < 0 || OpenSink < 0 || Tank < 0)
		{
			return Fail(TEXT("setup"), TEXT("the nodes of the open network could not be built"));
		}
		// Compositions are set before the pipes are added, so the pipes start with them.
		World.Fluids.SetNodeComposition(OpenSource, RandomComposition(Rng));
		World.Fluids.SetNodeComposition(Tank, RandomComposition(Rng));
		double PipeNumbers[10];  // capacity and length of the three pipes, then U and area of the exchanger and of the radiator
		for (int32 Index = 0; Index < 10; ++Index)
		{
			PipeNumbers[Index] = Rng.FRand();
		}
		const int32 SourcePipe = World.Fluids.AddPipe(OpenSource, OpenJunction, 30.0 + 120.0 * PipeNumbers[0], 2.0 + 18.0 * PipeNumbers[1]);
		const int32 SinkPipe = World.Fluids.AddPipe(OpenJunction, OpenSink, 30.0 + 120.0 * PipeNumbers[2], 2.0 + 18.0 * PipeNumbers[3]);
		const int32 TankPipe = World.Fluids.AddPipe(OpenJunction, Tank, 30.0 + 120.0 * PipeNumbers[4], 2.0 + 18.0 * PipeNumbers[5]);
		if (SourcePipe < 0 || SinkPipe < 0 || TankPipe < 0)
		{
			return Fail(TEXT("setup"), TEXT("the pipes of the open network could not be built"));
		}
		if ((!Shrink.bNoExchangers && World.AddHeatExchanger(SourcePipe, Blocks[0], 50.0 + 950.0 * PipeNumbers[6], 1.0 + 3.0 * PipeNumbers[7]) < 0) ||
			World.AddRadiator(SinkPipe, 100.0 + 700.0 * PipeNumbers[8], 1.0 + 4.0 * PipeNumbers[9]) < 0)
		{
			return Fail(TEXT("setup"), TEXT("the exchanger or radiator of the open network could not be added"));
		}

		// ---- Belts: input 0 -> splitter -> (direct | via a junction) -> merger -> output 0; splitter -> output 1; input 1 -> merger ----
		World.Belts.Init(1.0);
		const int32 Inputs[2] = { World.Belts.AddInput(Rng.RandRange(1, 4)), World.Belts.AddInput(Rng.RandRange(1, 4)) };
		const int32 Outputs[2] = { World.Belts.AddOutput(Rng.RandRange(1, 4)), World.Belts.AddOutput(Rng.RandRange(1, 4)) };
		const int32 Splitter = World.Belts.AddSplitter();
		const int32 Merger = World.Belts.AddMerger();
		const int32 Middle = World.Belts.AddJunction();
		const int32 BeltEnds[7][2] = {
			{ Inputs[0], Splitter }, { Splitter, Merger }, { Splitter, Middle }, { Middle, Merger },
			{ Merger, Outputs[0] }, { Splitter, Outputs[1] }, { Inputs[1], Merger } };
		for (int32 Index = 0; Index < 7; ++Index)
		{
			const double BeltSpeed = Rng.FRandRange(60.0f, 240.0f);
			const double BeltLength = static_cast<double>(Rng.RandRange(1, 4));
			if (World.Belts.AddBelt(BeltEnds[Index][0], BeltEnds[Index][1], BeltSpeed, BeltLength) < 0)
			{
				return Fail(TEXT("setup"), FString::Printf(TEXT("belt %d could not be added"), Index));
			}
		}

		// ---- The books at the start ----
		const double HeatEnergyStart = World.Heat.GetTotalEnergy();
		const double FluidEnergyStart = World.Fluids.GetTotalEnergy();
		const double VolumeStart = World.Fluids.GetTotalVolume();
		if (!FMath::IsFinite(HeatEnergyStart) || !FMath::IsFinite(FluidEnergyStart) || !FMath::IsFinite(VolumeStart))
		{
			return Fail(TEXT("not finite"), FString::Printf(TEXT("before the first tick: heat energy %.9e J, fluid energy %.9e J, fluid volume %.9e m3"),
				HeatEnergyStart, FluidEnergyStart, VolumeStart));
		}
		FAmounts Minted;
		double MintedQuantity = 0.0;
		FAALot ProductBin;
		FAALot TailingsBin;
		TArray<float> Slice;
		FString Details;

		for (Tick = 0; Tick < Ticks; ++Tick)
		{
			// ---- The outside world acts between ticks ----
			if (Rng.FRand() < 0.03f)
			{
				const int32 Machine = Rng.RandRange(0, NumMachines - 1);
				const bool bOn = Rng.RandRange(0, 1) == 1;
				World.Heat.SetMachineEnabled(Machine, bOn);
			}
			if (Rng.FRand() < 0.03f)
			{
				const int32 Machine = Rng.RandRange(0, NumMachines - 1);
				const float Watts = Rng.FRandRange(0.0f, 40000.0f);
				if (!Shrink.bNoMachineHeat)
				{
					World.Heat.SetMachineWatts(Machine, Watts);
				}
			}
			if (Rng.FRand() < 0.03f)
			{
				World.Fluids.SetNodeEnabled(OpenSource, Rng.RandRange(0, 1) == 1);
			}
			if (Rng.FRand() < 0.03f)
			{
				World.Fluids.SetNodeRate(OpenSink, Rng.FRandRange(0.0f, 150.0f));
			}
			if (Rng.FRand() < 0.01f)
			{
				const float NewAmbient = Rng.FRandRange(240.0f, 290.0f);
				if (!Shrink.bNoAmbientChanges)
				{
					World.Heat.SetAmbientTemperature(NewAmbient);
				}
			}

			for (int32 Index = 0; Index < 2; ++Index)
			{
				if (Rng.FRand() < 0.6f)
				{
					FAALot Lot;
					Lot.Quantity = Rng.FRandRange(0.5f, 5.0f);
					Lot.Composition = RandomComposition(Rng);
					if (World.Belts.PushInput(Inputs[Index], Lot))
					{
						AddLotAmounts(Minted, Lot);
						MintedQuantity += Lot.Quantity;
					}
				}
			}
			for (int32 Index = 0; Index < 2; ++Index)
			{
				if (Rng.FRand() < 0.05f)
				{
					World.Belts.SetOutputBlocked(Outputs[Index], !World.Belts.GetNode(Outputs[Index]).bBlocked);
				}
				for (int32 Pop = 0; Pop < MaxPopsPerOutputPerTick; ++Pop)
				{
					FAALot Lot;
					if (!World.Belts.PopOutput(Outputs[Index], Lot))
					{
						break;
					}
					if (!CheckLot(Lot, TEXT("lot popped from output"), Index, Details))
					{
						return Fail(TEXT("lot fractions"), Details);
					}
					// A separator step: per component, product + tailings = input.
					const int32 ComponentA = Rng.RandRange(0, NumLotComponents - 1);
					const int32 ComponentB = (ComponentA + 1 + Rng.RandRange(0, NumLotComponents - 2)) % NumLotComponents;
					const double RecoveryA = Rng.RandRange(0, 9) == 0 ? 1.0 : static_cast<double>(Rng.FRand());
					const double RecoveryB = Rng.RandRange(0, 9) == 0 ? 0.0 : static_cast<double>(Rng.FRand());
					const double DefaultRecovery = Rng.FRand();
					const FAACompositionPart Recovery[] = { { ComponentA, RecoveryA }, { ComponentB, RecoveryB } };
					FAALot Product;
					FAALot Tailings;
					AALots::Separate(Lot, Recovery, DefaultRecovery, Product, Tailings);
					if (!CheckLot(Product, TEXT("separator product of output"), Index, Details) ||
						!CheckLot(Tailings, TEXT("separator tailings of output"), Index, Details))
					{
						return Fail(TEXT("lot fractions"), Details);
					}
					FAmounts In;
					FAmounts Out;
					AddLotAmounts(In, Lot);
					AddLotAmounts(Out, Product);
					AddLotAmounts(Out, Tailings);
					const double SeparateTolerance = LotTolerance * FMath::Max(1.0, Lot.Quantity);
					for (int32 Component = 0; Component < NumLotComponents; ++Component)
					{
						const double Difference = Out.PerComponent[Component] - In.PerComponent[Component];
						if (!(FMath::Abs(Difference) <= SeparateTolerance))
						{
							return Fail(TEXT("lot mass per component (Separate)"), FString::Printf(
								TEXT("component %d: input %.12e, product + tailings %.12e, difference %.3e (tolerance %.3e); recovery %d: %.6f, %d: %.6f, default %.6f; lot quantity %.9f"),
								Component, In.PerComponent[Component], Out.PerComponent[Component], Difference, SeparateTolerance,
								ComponentA, RecoveryA, ComponentB, RecoveryB, DefaultRecovery, Lot.Quantity));
						}
					}
					ProductBin = AALots::Merge(ProductBin, Product);
					TailingsBin = AALots::Merge(TailingsBin, Tailings);
				}
			}
			// Some of the product goes round again.
			if (Rng.FRand() < 0.2f && ProductBin.Quantity > 1.0)
			{
				FAALot Part = AALots::Split(ProductBin, Rng.FRandRange(0.1f, 1.0f));
				if (!World.Belts.PushInput(Inputs[0], Part))
				{
					ProductBin = AALots::Merge(ProductBin, Part);
				}
			}

			World.Step(TickSeconds);

			if (World.GetTickCount() != static_cast<uint64>(Tick + 1))
			{
				return Fail(TEXT("step refused"), FString::Printf(TEXT("the world's tick count is %d after %d calls of Step(%.2f)"),
					static_cast<int32>(World.GetTickCount()), Tick + 1, TickSeconds));
			}

			// ---- Read everything ----
			const double HeatEnergy = World.Heat.GetTotalEnergy();
			const double FluidEnergy = World.Fluids.GetTotalEnergy();
			const double FromMachines = World.Heat.GetEnergyFromMachines();
			const double LostToAmbient = World.Heat.GetEnergyLostToAmbient();
			const double Radiated = World.GetEnergyRadiated();
			const double CarriedIn = World.Fluids.GetEnergyProduced();
			const double CarriedOut = World.Fluids.GetEnergyConsumed();
			const double Exchanged = World.Fluids.GetEnergyExchanged();
			const double Volume = World.Fluids.GetTotalVolume();
			const double VolumeMade = World.Fluids.GetVolumeProduced();
			const double VolumeUsed = World.Fluids.GetVolumeConsumed();
			if (!FMath::IsFinite(HeatEnergy) || !FMath::IsFinite(FluidEnergy) || !FMath::IsFinite(FromMachines) || !FMath::IsFinite(LostToAmbient) ||
				!FMath::IsFinite(Radiated) || !FMath::IsFinite(CarriedIn) || !FMath::IsFinite(CarriedOut) || !FMath::IsFinite(Exchanged) ||
				!FMath::IsFinite(Volume) || !FMath::IsFinite(VolumeMade) || !FMath::IsFinite(VolumeUsed) || !FMath::IsFinite(World.GetSimTimeSeconds()))
			{
				return Fail(TEXT("not finite"), FString::Printf(
					TEXT("heat energy %.9e, fluid energy %.9e, from machines %.9e, lost to ambient %.9e, radiated %.9e, carried in %.9e, carried out %.9e, exchanged %.9e J; volume %.9e, made %.9e, used %.9e m3"),
					HeatEnergy, FluidEnergy, FromMachines, LostToAmbient, Radiated, CarriedIn, CarriedOut, Exchanged, Volume, VolumeMade, VolumeUsed));
			}

			// Machines
			double Carry = 0.0;
			for (int32 Index = 0; Index < World.Heat.NumMachines(); ++Index)
			{
				const FAAMachine& Machine = World.Heat.GetMachine(Index);
				if (!FMath::IsFinite(Machine.MeanTemperature) || !FMath::IsFinite(Machine.Speed) || !FMath::IsFinite(Machine.CarryJoules))
				{
					return Fail(TEXT("not finite"), FString::Printf(TEXT("machine %d: mean temperature %.9e K, speed %.9e, carry %.9e J"),
						Index, Machine.MeanTemperature, Machine.Speed, Machine.CarryJoules));
				}
				if (Machine.Speed < 0.0f || Machine.Speed > 1.0f)
				{
					return Fail(TEXT("fraction outside [0, 1]"), FString::Printf(TEXT("machine %d: speed %.9e at mean temperature %.4f K"), Index, Machine.Speed, Machine.MeanTemperature));
				}
				Carry += Machine.CarryJoules;
			}

			// Exchangers and radiators
			double IntoFluidFromCells = 0.0;
			double IntoFluidFromAir = 0.0;
			double ExchangedGross = 0.0;
			for (int32 Index = 0; Index < World.NumExchangers(); ++Index)
			{
				const FAAHeatExchanger& Exchanger = World.GetExchanger(Index);
				if (!FMath::IsFinite(Exchanger.Watts) || !FMath::IsFinite(Exchanger.TotalJoules))
				{
					return Fail(TEXT("not finite"), FString::Printf(TEXT("exchanger %d (kind %d): %.9e W, %.9e J in all"),
						Index, static_cast<int32>(Exchanger.Kind), Exchanger.Watts, Exchanger.TotalJoules));
				}
				(Exchanger.Kind == EAAExchangerKind::Cells ? IntoFluidFromCells : IntoFluidFromAir) += Exchanger.TotalJoules;
				ExchangedGross += FMath::Abs(Exchanger.TotalJoules);
			}

			// Fluid nodes and segments
			for (int32 Index = 0; Index < World.Fluids.NumNodes(); ++Index)
			{
				if (!World.Fluids.IsNode(Index))
				{
					continue;
				}
				const FAAFluidNode& Node = World.Fluids.GetNode(Index);
				if (!FMath::IsFinite(Node.Volume) || !FMath::IsFinite(Node.Temperature) || !FMath::IsFinite(Node.Flow) || !FMath::IsFinite(Node.Drain) ||
					!FMath::IsFinite(Node.Fill) || !FMath::IsFinite(Node.OutTemperature) || !FMath::IsFinite(Node.Rate))
				{
					return Fail(TEXT("not finite"), FString::Printf(TEXT("fluid node %d (kind %d): volume %.9e, temperature %.9e, flow %.9e, drain %.9e, fill %.9e, out temperature %.9e"),
						Index, static_cast<int32>(Node.Kind), Node.Volume, Node.Temperature, Node.Flow, Node.Drain, Node.Fill, Node.OutTemperature));
				}
				if (Node.Kind == EAAFluidNodeKind::Buffer &&
					(Node.Volume < -VolumeTolerance || Node.Volume > Node.Capacity + VolumeTolerance * FMath::Max(1.0, Node.Capacity)))
				{
					return Fail(TEXT("tank volume outside [0, capacity]"), FString::Printf(TEXT("fluid node %d: volume %.12e m3, capacity %.12e m3"), Index, Node.Volume, Node.Capacity));
				}
				if (!CheckComposition(Node.Composition, TEXT("fluid node composition"), Index, Details) ||
					!CheckComposition(Node.OutComposition, TEXT("fluid node out-composition"), Index, Details))
				{
					return Fail(TEXT("fluid fractions"), Details);
				}
			}
			for (int32 Index = 0; Index < World.Fluids.NumSegments(); ++Index)
			{
				if (!World.Fluids.IsSegment(Index))
				{
					continue;
				}
				const FAAFluidSegment& Segment = World.Fluids.GetSegment(Index);
				if (!FMath::IsFinite(Segment.Volume) || !FMath::IsFinite(Segment.Temperature) || !FMath::IsFinite(Segment.Flow))
				{
					return Fail(TEXT("not finite"), FString::Printf(TEXT("fluid segment %d: volume %.9e, temperature %.9e, flow %.9e"),
						Index, Segment.Volume, Segment.Temperature, Segment.Flow));
				}
				if (!CheckComposition(Segment.Composition, TEXT("fluid segment composition"), Index, Details))
				{
					return Fail(TEXT("fluid fractions"), Details);
				}
			}

			// ---- Energy: stored + lost = put in ----
			const double HeatScale = FMath::Max(1.0, FMath::Abs(HeatEnergyStart) + FMath::Abs(FromMachines) + FMath::Abs(LostToAmbient) + ExchangedGross);
			const double FluidScale = FMath::Max(1.0, FMath::Abs(FluidEnergyStart) + FMath::Abs(CarriedIn) + FMath::Abs(CarriedOut) + ExchangedGross);

			// Heat world alone: what the cells gained + what machines still owe them + what left = what machines made.
			const double HeatResidual = (HeatEnergy - HeatEnergyStart) + Carry + LostToAmbient + IntoFluidFromCells - FromMachines;
			if (OutTrace != nullptr)
			{
				OutTrace->Residual.Add(HeatResidual);
				OutTrace->Scale = HeatScale;
			}
			if (OutTrace == nullptr && !(FMath::Abs(HeatResidual) <= HeatEnergyTolerance * HeatScale))
			{
				return Fail(TEXT("energy balance of the heat world"), FString::Printf(
					TEXT("stored %.12e J (start %.12e), owed by machines %.6e, lost to ambient %.9e, given to fluids %.9e, made by machines %.9e: off by %.6e J (tolerance %.3e)"),
					HeatEnergy, HeatEnergyStart, Carry, LostToAmbient, IntoFluidFromCells, FromMachines, HeatResidual, HeatEnergyTolerance * HeatScale));
			}
			// Fluids alone: what the fluid gained = carried in by sources - carried out by sinks + exchanged.
			const double FluidResidual = (FluidEnergy - FluidEnergyStart) - (CarriedIn - CarriedOut + Exchanged);
			if (!(FMath::Abs(FluidResidual) <= EnergyTolerance * FluidScale))
			{
				return Fail(TEXT("energy balance of the fluids"), FString::Printf(
					TEXT("stored %.12e J (start %.12e), carried in %.9e, carried out %.9e, exchanged %.9e: off by %.6e J (tolerance %.3e)"),
					FluidEnergy, FluidEnergyStart, CarriedIn, CarriedOut, Exchanged, FluidResidual, EnergyTolerance * FluidScale));
			}
			// The three counts of exchanged heat agree.
			const double ExchangeResidual = Exchanged - (IntoFluidFromCells + IntoFluidFromAir);
			const double RadiatorResidual = Radiated + IntoFluidFromAir;
			if (!(FMath::Abs(ExchangeResidual) <= EnergyTolerance * FluidScale) || !(FMath::Abs(RadiatorResidual) <= EnergyTolerance * FluidScale))
			{
				return Fail(TEXT("energy counted by exchangers"), FString::Printf(
					TEXT("fluids say %.12e J exchanged, exchangers %.12e (cells) + %.12e (air); world says %.12e J radiated: off by %.6e and %.6e J (tolerance %.3e)"),
					Exchanged, IntoFluidFromCells, IntoFluidFromAir, Radiated, ExchangeResidual, RadiatorResidual, EnergyTolerance * FluidScale));
			}
			// The whole world: stored + lost (edge of the region, radiators, sinks) = put in (machines, sources).
			const double Stored = (HeatEnergy - HeatEnergyStart) + (FluidEnergy - FluidEnergyStart) + Carry;
			const double Left = LostToAmbient + Radiated + CarriedOut;
			const double PutIn = FromMachines + CarriedIn;
			const double WorldResidual = Stored + Left - PutIn;
			if (OutTrace == nullptr && !(FMath::Abs(WorldResidual) <= HeatEnergyTolerance * (HeatScale + FluidScale)))
			{
				return Fail(TEXT("energy balance of the world"), FString::Printf(
					TEXT("stored %.12e J + left %.12e J (ambient %.9e, radiated %.9e, sinks %.9e) - put in %.12e J (machines %.9e, sources %.9e) = %.6e J (tolerance %.3e)"),
					Stored, Left, LostToAmbient, Radiated, CarriedOut, PutIn, FromMachines, CarriedIn, WorldResidual, HeatEnergyTolerance * (HeatScale + FluidScale)));
			}

			// ---- Fluid mass (volume: the density of a fluid is fixed) ----
			const double VolumeResidual = (Volume - VolumeStart) - (VolumeMade - VolumeUsed);
			const double VolumeAllowed = VolumeTolerance * FMath::Max(1.0, VolumeStart + VolumeMade + VolumeUsed);
			if (!(FMath::Abs(VolumeResidual) <= VolumeAllowed))
			{
				return Fail(TEXT("fluid mass balance"), FString::Printf(
					TEXT("volume %.12e m3 (start %.12e), made %.12e, consumed %.12e: off by %.6e m3 (tolerance %.3e)"),
					Volume, VolumeStart, VolumeMade, VolumeUsed, VolumeResidual, VolumeAllowed));
			}

			// ---- Lots ----
			FAmounts Held;
			double HeldQuantity = 0.0;
			int64 HeldLots = 0;
			for (int32 Index = 0; Index < World.Belts.NumBelts(); ++Index)
			{
				if (!World.Belts.IsBelt(Index))
				{
					continue;
				}
				const FAABelt& Belt = World.Belts.GetBelt(Index);
				if (Belt.NumSlots < 1 || Belt.Items.Num() != Belt.NumSlots || Belt.Count < 0 || Belt.Count > Belt.NumSlots)
				{
					return Fail(TEXT("belt holds more than its slots"), FString::Printf(TEXT("belt %d: count %d, slots %d, ring size %d"),
						Index, Belt.Count, Belt.NumSlots, Belt.Items.Num()));
				}
				for (int32 Slot = 0; Slot < Belt.Count; ++Slot)
				{
					const FAABeltItem& Item = Belt.GetItem(Slot);
					if (!FMath::IsFinite(Item.ReadyTime))
					{
						return Fail(TEXT("not finite"), FString::Printf(TEXT("belt %d, lot %d: ready time %.9e"), Index, Slot, Item.ReadyTime));
					}
					if (!CheckLot(Item.Lot, TEXT("lot on belt"), Index, Details))
					{
						return Fail(TEXT("lot fractions"), Details);
					}
					AddLotAmounts(Held, Item.Lot);
					HeldQuantity += Item.Lot.Quantity;
					++HeldLots;
				}
			}
			for (int32 Index = 0; Index < World.Belts.NumNodes(); ++Index)
			{
				if (!World.Belts.IsNode(Index))
				{
					continue;
				}
				for (const FAABeltItem& Item : World.Belts.GetNode(Index).Buffer)
				{
					if (!FMath::IsFinite(Item.ReadyTime))
					{
						return Fail(TEXT("not finite"), FString::Printf(TEXT("belt node %d: ready time %.9e"), Index, Item.ReadyTime));
					}
					if (!CheckLot(Item.Lot, TEXT("lot waiting at belt node"), Index, Details))
					{
						return Fail(TEXT("lot fractions"), Details);
					}
					AddLotAmounts(Held, Item.Lot);
					HeldQuantity += Item.Lot.Quantity;
					++HeldLots;
				}
			}
			if (!CheckLot(ProductBin, TEXT("product bin"), 0, Details) || !CheckLot(TailingsBin, TEXT("tailings bin"), 0, Details))
			{
				return Fail(TEXT("lot fractions"), Details);
			}

			// Lots are never lost or made on the belts.
			const int64 LotsPushed = World.Belts.GetLotsPushed();
			const int64 LotsPopped = World.Belts.GetLotsPopped();
			if (HeldLots != World.Belts.CountLotsHeld() || LotsPushed != HeldLots + LotsPopped + World.Belts.GetLotsRemoved())
			{
				return Fail(TEXT("lot count on belts"), FString::Printf(TEXT("pushed %lld, popped %lld, removed %lld, held %lld by my count and %lld by CountLotsHeld"),
					static_cast<long long>(LotsPushed), static_cast<long long>(LotsPopped), static_cast<long long>(World.Belts.GetLotsRemoved()),
					static_cast<long long>(HeldLots), static_cast<long long>(World.Belts.CountLotsHeld())));
			}
			const double QuantityPushed = World.Belts.GetQuantityPushed();
			const double QuantityPopped = World.Belts.GetQuantityPopped();
			const double QuantityResidual = QuantityPushed - QuantityPopped - HeldQuantity;
			if (!FMath::IsFinite(QuantityResidual) || !(FMath::Abs(QuantityResidual) <= LotTolerance * FMath::Max(1.0, QuantityPushed)) ||
				!(FMath::Abs(HeldQuantity - World.Belts.GetQuantityHeld()) <= LotTolerance * FMath::Max(1.0, QuantityPushed)))
			{
				return Fail(TEXT("lot quantity on belts"), FString::Printf(TEXT("pushed %.12e, popped %.12e, held %.12e by my count and %.12e by GetQuantityHeld: off by %.6e (tolerance %.3e)"),
					QuantityPushed, QuantityPopped, HeldQuantity, World.Belts.GetQuantityHeld(), QuantityResidual, LotTolerance * FMath::Max(1.0, QuantityPushed)));
			}
			// Per component: everything minted is on the belts, in the product bin or in the tailings bin.
			FAmounts Everywhere = Held;
			AddLotAmounts(Everywhere, ProductBin);
			AddLotAmounts(Everywhere, TailingsBin);
			const double LotAllowed = LotTolerance * FMath::Max(1.0, MintedQuantity);
			for (int32 Component = 0; Component < NumLotComponents; ++Component)
			{
				const double Difference = Everywhere.PerComponent[Component] - Minted.PerComponent[Component];
				if (!(FMath::Abs(Difference) <= LotAllowed))
				{
					return Fail(TEXT("lot mass per component"), FString::Printf(
						TEXT("component %d: minted %.12e, now on belts %.12e + product bin %.12e + tailings bin %.12e = %.12e: off by %.6e (tolerance %.3e, %.6f minted in all)"),
						Component, Minted.PerComponent[Component], Held.PerComponent[Component], ProductBin.GetAmount(Component), TailingsBin.GetAmount(Component),
						Everywhere.PerComponent[Component], Difference, LotAllowed, MintedQuantity));
				}
			}
			if (!(FMath::Abs(Everywhere.Unknown) <= LotAllowed) || !(FMath::Abs(Minted.Unknown) <= 0.0))
			{
				return Fail(TEXT("lot mass per component"), FString::Printf(TEXT("%.6e of components outside 0..%d appeared (minted %.6e)"),
					Everywhere.Unknown, NumLotComponents - 1, Minted.Unknown));
			}

			// ---- Every cell temperature, now and then (the total energy above is not finite if any cell is not) ----
			if ((Tick % CellScanEveryTicks) == 0 || Tick == Ticks - 1)
			{
				for (int32 Z = 0; Z < FAAHeatWorld::ChunkSize; ++Z)
				{
					World.Heat.CopySlice(Z, MinX, 0, MaxX, 16, Slice);
					for (int32 Index = 0; Index < Slice.Num(); ++Index)
					{
						if (!FMath::IsFinite(Slice[Index]))
						{
							const int32 Width = MaxX - MinX;
							return Fail(TEXT("not finite"), FString::Printf(TEXT("cell (%d, %d, %d) has temperature %.9e"),
								MinX + Index % Width, Index / Width, Z, Slice[Index]));
						}
					}
				}
			}
		}

		if (OutStats)
		{
			OutStats->LotsPushed += World.Belts.GetLotsPushed();
			OutStats->LotsPopped += World.Belts.GetLotsPopped();
			OutStats->VolumeConsumed += World.Fluids.GetVolumeConsumed();
			OutStats->JoulesFromMachines += World.Heat.GetEnergyFromMachines();
			OutStats->JoulesLostToAmbient += World.Heat.GetEnergyLostToAmbient();
			OutStats->JoulesRadiated += World.GetEnergyRadiated();
			for (int32 Index = 0; Index < World.NumExchangers(); ++Index)
			{
				OutStats->JoulesExchangedGross += FMath::Abs(World.GetExchanger(Index).TotalJoules);
			}
			for (int32 Index = 0; Index < World.Heat.NumMachines(); ++Index)
			{
				OutStats->Trips += World.Heat.GetMachine(Index).TripCount;
			}
		}
		return true;
	}
}

/**
 * Method 1 of spec 002b: random worlds with every system running together keep their books.
 * After every tick of every seed: energy balance (heat world, fluids, and the whole world),
 * fluid volume balance, lot count, quantity and per-component mass balance, no NaN or infinity,
 * every fraction in [0, 1] and fractions summing to 1. Tolerances are the named constants at the
 * top of this file, each with its reason.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAInvariantRandomWorldTest, "AASim.Invariants.RandomWorldKeepsTheBooks", AASimTests::Flags)
bool FAAInvariantRandomWorldTest::RunTest(const FString& Parameters)
{
	AASimInvariant::FRunStats Stats;
	int32 Failures = 0;
	int32 SeedsRun = 0;
	for (int32 Seed = 1; Seed <= AASimInvariant::NumSeeds; ++Seed)
	{
		FString Failure;
		++SeedsRun;
		if (!AASimInvariant::RunInvariantSeed(Seed, AASimInvariant::NumTicks, Failure, &Stats))
		{
			AddError(Failure);
			if (++Failures >= AASimInvariant::MaxReportedFailures)
			{
				AddInfo(FString::Printf(TEXT("stopped after %d failing seeds"), Failures));
				break;
			}
		}
	}
	AddInfo(FString::Printf(
		TEXT("%d seeds x %d ticks, %d failed. In the seeds that passed: %lld lots pushed, %lld popped; %.3f m3 consumed by sinks; machines made %.3e J, %.3e J lost to ambient, %.3e J radiated, %.3e J through exchangers (gross); %d machine trips"),
		SeedsRun, AASimInvariant::NumTicks, Failures, static_cast<long long>(Stats.LotsPushed), static_cast<long long>(Stats.LotsPopped),
		Stats.VolumeConsumed, Stats.JoulesFromMachines, Stats.JoulesLostToAmbient, Stats.JoulesRadiated, Stats.JoulesExchangedGross, Stats.Trips));
	if (Failures == 0)
	{
		// The run must not pass by doing nothing.
		TestTrue(TEXT("Lots were delivered"), Stats.LotsPopped > 0);
		TestTrue(TEXT("Fluid was delivered"), Stats.VolumeConsumed > 0.0);
		TestTrue(TEXT("Machines made heat"), Stats.JoulesFromMachines > 0.0);
		TestTrue(TEXT("Heat went through exchangers"), Stats.JoulesExchangedGross > 0.0);
	}
	return Failures == 0;
}

/**
 * Seed 34 of the test above, shrunk (spec 002c). In spec 002b it broke the heat books at tick 28:
 * 0.565 J off against 0.559 J allowed by the tolerance of that time, 1e-9 of the 5.6e8 J stored.
 *
 * Leaving parts of the seed out one at a time showed that machines, fluids, exchangers, buoyancy and
 * ambient loss have nothing to do with it. What is left is two of its three blocks, which overlap:
 * steel at 420.87 K set into copper at 338.92 K, in air. Conduction alone, between two materials.
 *
 * The cause is float32 rounding, not a leak. For a face between materials i and j the solver holds
 * two float coefficients, one per side: K_ij = dt k / (rho_i c_i dx2) and K_ji = dt k / (rho_j c_j dx2).
 * The heat that leaves one cell is C_j K_ji dT and the heat that enters the other is C_i K_ij dT.
 * In exact arithmetic C_i K_ij = C_j K_ji; rounded to float, each K is off by up to 2^-24 (6e-8) of
 * itself, so the two sides disagree by up to 1.2e-7 of the heat that crossed. Cells of one material
 * share one coefficient and agree exactly, which is why the tests that came before never saw it.
 *
 * Part 3 shows it by number: for two slabs, the error in the books is the heat that crossed times
 * the mismatch of the two coefficients, worked out here from the material table alone.
 * So the books of the heat world are held to 1e-6 of the energy involved, not 1e-9: see
 * AASimInvariant::HeatEnergyTolerance.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAInvariantSeed34Test, "AASim.Invariants.Seed34ConductionRounding", AASimTests::Flags)
bool FAAInvariantSeed34Test::RunTest(const FString& Parameters)
{
	using namespace AASimInvariant;
	FAAMaterialTable Materials;
	if (!LoadMaterials(*this, Materials))
	{
		return false;
	}
	const int32 Steel = Materials.Find(TEXT("steel"));
	const int32 Copper = Materials.Find(TEXT("copper"));
	if (Steel < 0 || Copper < 0)
	{
		AddError(TEXT("Data/materials.json has no steel or no copper"));
		return false;
	}
	FAAHeatParams Params = TestParams(1.0f);
	Params.AmbientLossCoefficient = 0.0f;  // conduction only: nothing enters or leaves,
	Params.BuoyancyDiffusivity = 0.0f;     // so the stored energy should not change at all
	const float SteelKelvin = 420.869751f;   // the temperatures seed 34 drew
	const float CopperKelvin = 338.917694f;
	const int32 Ticks = 200;

	// What a run did to the books: the error after tick 28 (where seed 34 was caught), the largest, and the last.
	const auto Run = [this, Ticks](FAAHeatWorld& Heat, const TCHAR* Name, double& OutEnd)
	{
		const double Start = Heat.GetTotalEnergy();
		double At28 = 0.0;
		double Largest = 0.0;
		int32 FirstOverOld = -1;
		for (int32 Tick = 0; Tick < Ticks; ++Tick)
		{
			Heat.Step(TickSeconds);
			const double Error = Heat.GetTotalEnergy() - Start;
			At28 = Tick == 28 ? Error : At28;
			Largest = FMath::Max(Largest, FMath::Abs(Error));
			if (FirstOverOld < 0 && FMath::Abs(Error) > 1.0e-9 * Start)
			{
				FirstOverOld = Tick;
			}
			OutEnd = Error;
		}
		AddInfo(FString::Printf(TEXT("%s: %.4e J stored; books off by %.4e J after tick 28, %.4e J after tick %d, at most %.4e J (%.2e of what is stored); first above 1e-9 at tick %d"),
			Name, Start, At28, OutEnd, Ticks - 1, Largest, Largest / Start, FirstOverOld));
		TestTrue(FString::Printf(TEXT("%s: the heat books hold to %.0e of the stored energy (off by %.3e J of %.3e J)"), Name, HeatEnergyTolerance, Largest, Start),
			Largest <= HeatEnergyTolerance * Start);
		return Start;
	};

	// 1. The two blocks of seed 34 that overlap, where the seed had them, in the one chunk they are in.
	{
		FAAHeatWorld Heat;
		Heat.Init(Materials, Params);
		Heat.EnsureChunks(IBox(16, 0, 0, 32, 16, 16));
		const FAACellBox CopperBlock = IBox(23, 4, 7, 27, 8, 9);
		const FAACellBox SteelBlock = IBox(25, 3, 7, 27, 7, 8);
		Heat.SetMaterial(CopperBlock, Copper);
		Heat.SetTemperature(CopperBlock, CopperKelvin);
		Heat.SetMaterial(SteelBlock, Steel);
		Heat.SetTemperature(SteelBlock, SteelKelvin);
		double End = 0.0;
		Run(Heat, TEXT("Seed 34's two blocks"), End);
	}

	// 2. The least there can be: one cell of steel against one cell of copper.
	{
		FAAHeatWorld Heat;
		Heat.Init(Materials, Params);
		Heat.EnsureChunks(IBox(0, 0, 0, 16, 16, 16));
		Heat.SetMaterial(IBox(7, 8, 8, 8, 9, 9), Copper);
		Heat.SetTemperature(IBox(7, 8, 8, 8, 9, 9), CopperKelvin);
		Heat.SetMaterial(IBox(8, 8, 8, 9, 9, 9), Steel);
		Heat.SetTemperature(IBox(8, 8, 8, 9, 9, 9), SteelKelvin);
		double End = 0.0;
		Run(Heat, TEXT("One steel cell against one copper cell"), End);
	}

	// 3. The cause, by number: half a chunk of steel against half a chunk of copper and nothing else.
	{
		FAAHeatWorld Heat;
		Heat.Init(Materials, Params);
		const FAACellBox SteelHalf = IBox(0, 0, 0, 8, 16, 16);
		const FAACellBox CopperHalf = IBox(8, 0, 0, 16, 16, 16);
		Heat.SetMaterial(SteelHalf, Steel);
		Heat.SetTemperature(SteelHalf, 500.0f);
		Heat.SetMaterial(CopperHalf, Copper);
		Heat.SetTemperature(CopperHalf, 200.0f);
		const double SteelCapacity = Heat.GetHeatCapacity(SteelHalf);
		const double SteelBefore = Heat.GetLumpTemperature(SteelHalf);
		double Error = 0.0;
		Run(Heat, TEXT("Steel slab against copper slab"), Error);
		const double IntoSteel = SteelCapacity * (Heat.GetLumpTemperature(SteelHalf) - SteelBefore);  // negative: the steel is the hot side

		// The two coefficients of a steel-copper face, formed as the solver forms them (cell size 1 m).
		const FAAMaterial& S = Materials[Steel];
		const FAAMaterial& C = Materials[Copper];
		const double Ks = S.Conductivity;
		const double Kc = C.Conductivity;
		const double Harmonic = 2.0 * Ks * Kc / (Ks + Kc);
		const double RhoCSteel = static_cast<double>(S.Density) * S.SpecificHeat;
		const double RhoCCopper = static_cast<double>(C.Density) * C.SpecificHeat;
		const double DtSub = static_cast<double>(TickSeconds) / Heat.GetStats().Substeps;
		const float SteelSide = static_cast<float>(DtSub * Harmonic / RhoCSteel);
		const float CopperSide = static_cast<float>(DtSub * Harmonic / RhoCCopper);
		// Heat into the steel is C_s K_sc dT, heat into the copper is -C_c K_cs dT: the sum is this share of the first.
		const double Mismatch = (RhoCSteel * SteelSide - RhoCCopper * CopperSide) / (RhoCSteel * SteelSide);
		const double Predicted = Mismatch * IntoSteel;
		AddInfo(FString::Printf(TEXT("Steel slab against copper slab: %.4e J crossed; the two float coefficients disagree by %.3e of that, which predicts %.4e J; measured %.4e J"),
			IntoSteel, Mismatch, Predicted, Error));
		TestTrue(TEXT("Heat did cross"), FMath::Abs(IntoSteel) > 1.0e8);
		TestTrue(FString::Printf(TEXT("Two float coefficients disagree by no more than two float steps (%.3e)"), Mismatch), FMath::Abs(Mismatch) <= 1.2e-7);
		TestTrue(FString::Printf(TEXT("The error in the books is what the float coefficients predict (%.4e J against %.4e J)"), Error, Predicted),
			FMath::Abs(Error - Predicted) <= 0.25 * FMath::Abs(Predicted));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
