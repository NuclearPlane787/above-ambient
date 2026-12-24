// Spec 002b, method 3: hostile inputs. Written by a session that did not write the sim.
// The rule under test: nothing may crash, assert, hang or produce NaN/infinity. Bad input is refused
// (or clamped), and after a refused input the world still steps with finite values.
// Every loop has a hard cap; all randomness is seeded.

#include "AASimWorld.h"
#include "AASimJson.h"
#include "AASimLot.h"
#include "AASimProcessTestCommon.h"
#include "AASimScenarios.h"
#include "AASimTestCommon.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS


namespace
{
	using namespace AASimTests;

	const float HostileNaNf = std::numeric_limits<float>::quiet_NaN();
	const float HostileInff = std::numeric_limits<float>::infinity();
	const float HostileMaxf = std::numeric_limits<float>::max();
	const double HostileNaN = std::numeric_limits<double>::quiet_NaN();
	const double HostileInf = std::numeric_limits<double>::infinity();

	constexpr int32 HostileHeaderBytes = 16;  // tag, version, body length
	constexpr int32 HostileTrailerBytes = 8;  // checksum

	FAACellBox HostileBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	/** Fractions finite, each in [0, 1], summing to 1 (or the composition is empty). */
	bool HostileCompositionOk(const FAAComposition& Composition)
	{
		double Sum = 0.0;
		for (const FAACompositionPart& Part : Composition.Parts)
		{
			if (!FMath::IsFinite(Part.Fraction) || Part.Fraction < 0.0 || Part.Fraction > 1.0)
			{
				return false;
			}
			Sum += Part.Fraction;
		}
		return Composition.Parts.Num() == 0 || FMath::Abs(Sum - 1.0) < 1.0e-9;
	}

	/** True if every number the public API shows is finite. OutWhy names the first one that is not. */
	bool HostileWorldOk(const FAASimWorld& World, FString& OutWhy)
	{
		bool bOk = true;
		const auto Number = [&bOk, &OutWhy](const TCHAR* What, int32 Index, double Value)
		{
			if (!FMath::IsFinite(Value))
			{
				if (bOk)
				{
					OutWhy = FString::Printf(TEXT("%s[%d] = %g"), What, Index, Value);
				}
				bOk = false;
			}
		};
		const auto Mix = [&bOk, &OutWhy](const TCHAR* What, int32 Index, const FAAComposition& Composition)
		{
			if (!HostileCompositionOk(Composition))
			{
				if (bOk)
				{
					OutWhy = FString::Printf(TEXT("%s[%d] has a bad composition"), What, Index);
				}
				bOk = false;
			}
		};

		Number(TEXT("heat total energy"), 0, World.Heat.GetTotalEnergy());
		Number(TEXT("heat energy from machines"), 0, World.Heat.GetEnergyFromMachines());
		Number(TEXT("heat energy lost"), 0, World.Heat.GetEnergyLostToAmbient());
		Number(TEXT("heat energy from bodies"), 0, World.Heat.GetEnergyFromBodies());
		if (World.Heat.IsInitialized())
		{
			// The tables a save carries: every material and wall type is one the sim could have been given.
			Number(TEXT("heat stability limit"), 0, World.Heat.GetStabilityLimit() > 0.0 ? World.Heat.GetStabilityLimit() : HostileNaN);
			const FAAMaterialTable& Table = World.Heat.GetMaterials();
			for (int32 Index = 0; Index < Table.Num(); ++Index)
			{
				const FAAMaterial& Material = Table[Index];
				Number(TEXT("material density"), Index, Material.Density > 0.0f ? Material.Density : HostileNaN);
				Number(TEXT("material specific heat"), Index, Material.SpecificHeat > 0.0f ? Material.SpecificHeat : HostileNaN);
				Number(TEXT("material conductivity"), Index, Material.Conductivity >= 0.0f ? Material.Conductivity : HostileNaN);
				Number(TEXT("material melting point"), Index, Material.MeltingPoint >= 0.0f ? Material.MeltingPoint : HostileNaN);
				Number(TEXT("material latent heat"), Index, Material.LatentHeatFusion >= 0.0f ? Material.LatentHeatFusion : HostileNaN);
				Number(TEXT("material solid specific heat"), Index, Material.SolidSpecificHeat >= 0.0f ? Material.SolidSpecificHeat : HostileNaN);
			}
			for (int32 Index = 0; Index < World.Heat.GetWallTypes().Num(); ++Index)
			{
				const FAAWallType& Wall = World.Heat.GetWallTypes()[Index];
				Number(TEXT("wall thickness"), Index, Wall.Thickness > 0.0 ? Wall.Thickness : HostileNaN);
				Number(TEXT("wall conductivity"), Index, Wall.Conductivity >= 0.0 ? Wall.Conductivity : HostileNaN);
			}
		}
		for (int32 Index = 0; Index < World.Heat.NumMachines(); ++Index)
		{
			const FAAMachine& Machine = World.Heat.GetMachine(Index);
			Number(TEXT("machine mean temperature"), Index, Machine.MeanTemperature);
			Number(TEXT("machine speed"), Index, Machine.Speed);
			Number(TEXT("machine carry"), Index, Machine.CarryJoules);
			Number(TEXT("machine cold start"), Index, Machine.TCold >= 0.0f ? Machine.TCold : HostileNaN);
			Number(TEXT("machine freezing point"), Index, Machine.TFreeze >= 0.0f ? Machine.TFreeze : HostileNaN);
			Number(TEXT("machine thaw point"), Index, Machine.TFreezeReset >= 0.0f ? Machine.TFreezeReset : HostileNaN);
			Number(TEXT("machine hot factor"), Index, (Machine.HotFactor >= 0.0f && Machine.HotFactor <= 1.0f) ? Machine.HotFactor : HostileNaN);
			Number(TEXT("machine cold factor"), Index, (Machine.ColdFactor >= 0.0f && Machine.ColdFactor <= 1.0f) ? Machine.ColdFactor : HostileNaN);
		}

		Number(TEXT("fluid total volume"), 0, World.Fluids.GetTotalVolume());
		Number(TEXT("fluid total energy"), 0, World.Fluids.GetTotalEnergy());
		Number(TEXT("fluid volume produced"), 0, World.Fluids.GetVolumeProduced());
		Number(TEXT("fluid volume consumed"), 0, World.Fluids.GetVolumeConsumed());
		Number(TEXT("fluid energy produced"), 0, World.Fluids.GetEnergyProduced());
		Number(TEXT("fluid energy consumed"), 0, World.Fluids.GetEnergyConsumed());
		Number(TEXT("fluid energy exchanged"), 0, World.Fluids.GetEnergyExchanged());
		Number(TEXT("fluid energy traced"), 0, World.Fluids.GetEnergyTraced());
		Number(TEXT("fluid volume vented"), 0, World.Fluids.GetVolumeVented());
		Number(TEXT("fluid energy vented"), 0, World.Fluids.GetEnergyVented());
		for (int32 Index = 0; Index < World.Fluids.NumNodes(); ++Index)
		{
			const FAAFluidNode& Node = World.Fluids.GetNode(Index);
			if (Node.bAlive)
			{
				Number(TEXT("fluid node volume"), Index, Node.Volume);
				Number(TEXT("fluid node temperature"), Index, Node.Temperature);
				Number(TEXT("fluid node flow"), Index, Node.Flow);
				Number(TEXT("fluid node drain"), Index, Node.Drain);
				Number(TEXT("fluid node fill"), Index, Node.Fill);
				Number(TEXT("fluid node frozen part"), Index, (Node.Frozen >= 0.0 && Node.Frozen <= 1.0) ? Node.Frozen : HostileNaN);
				Mix(TEXT("fluid node"), Index, Node.Composition);
				Number(TEXT("fluid node has a composition"), Index, Node.Composition.IsEmpty() ? HostileNaN : 1.0);
			}
		}
		for (int32 Index = 0; Index < World.Fluids.NumSegments(); ++Index)
		{
			const FAAFluidSegment& Segment = World.Fluids.GetSegment(Index);
			if (Segment.bAlive)
			{
				Number(TEXT("fluid segment volume"), Index, Segment.Volume);
				Number(TEXT("fluid segment temperature"), Index, Segment.Temperature);
				Number(TEXT("fluid segment flow"), Index, Segment.Flow);
				Number(TEXT("fluid segment frozen part"), Index, (Segment.Frozen >= 0.0 && Segment.Frozen <= 1.0) ? Segment.Frozen : HostileNaN);
				Number(TEXT("fluid segment trace watts"), Index, Segment.TraceWatts);
				Number(TEXT("fluid segment trace temperature"), Index, Segment.TraceSetpoint);
				Mix(TEXT("fluid segment"), Index, Segment.Composition);
				Number(TEXT("fluid segment has a composition"), Index, Segment.Composition.IsEmpty() ? HostileNaN : 1.0);
			}
		}

		for (int32 Index = 0; Index < World.NumExchangers(); ++Index)
		{
			Number(TEXT("exchanger watts"), Index, World.GetExchanger(Index).Watts);
			Number(TEXT("exchanger joules"), Index, World.GetExchanger(Index).TotalJoules);
		}
		Number(TEXT("energy radiated"), 0, World.GetEnergyRadiated());
		Number(TEXT("sim time"), 0, World.GetSimTimeSeconds());

		if (World.Processes.IsInitialized())
		{
			FString Why;
			if (!ProcessesOk(World.Processes, Why))
			{
				OutWhy = bOk ? Why : OutWhy;
				bOk = false;
			}
		}

		Number(TEXT("belt time"), 0, World.Belts.GetTime());
		Number(TEXT("belt quantity held"), 0, World.Belts.GetQuantityHeld());
		Number(TEXT("belt quantity pushed"), 0, World.Belts.GetQuantityPushed());
		Number(TEXT("belt quantity popped"), 0, World.Belts.GetQuantityPopped());
		for (int32 Index = 0; Index < World.Belts.NumNodes(); ++Index)
		{
			const FAABeltNode& Node = World.Belts.GetNode(Index);
			for (const FAABeltItem& Item : Node.Buffer)
			{
				Number(TEXT("belt node lot quantity"), Index, Item.Lot.Quantity);
				Number(TEXT("belt node lot energy"), Index, Item.Lot.Energy);
				Mix(TEXT("belt node lot"), Index, Item.Lot.Composition);
			}
		}
		for (int32 Index = 0; Index < World.Belts.NumBelts(); ++Index)
		{
			const FAABelt& Belt = World.Belts.GetBelt(Index);
			if (Belt.bAlive && Belt.Items.Num() == Belt.NumSlots)
			{
				Number(TEXT("belt transit time"), Index, Belt.GetTransitTime());
				// A belt by volume (spec 003a): its tier's numbers are real, and none is below nothing.
				Number(TEXT("belt cross-section"), Index, Belt.CrossSection >= 0.0 ? Belt.CrossSection : HostileNaN);
				Number(TEXT("belt speed"), Index, Belt.MetresPerMinute >= 0.0 ? Belt.MetresPerMinute : HostileNaN);
				Number(TEXT("belt highest lot temperature"), Index, Belt.MaxLotTemperature >= 0.0 ? Belt.MaxLotTemperature : HostileNaN);
				Number(TEXT("belt heat exchange"), Index, Belt.HeatUAPerMetre >= 0.0 ? Belt.HeatUAPerMetre : HostileNaN);
				Number(TEXT("belt slot volume"), Index, Belt.MaxLotVolume >= 0.0 ? Belt.MaxLotVolume : HostileNaN);
				for (int32 Slot = 0; Slot < Belt.Count && Slot < Belt.NumSlots; ++Slot)
				{
					Number(TEXT("belt lot quantity"), Index, Belt.GetItem(Slot).Lot.Quantity);
					Number(TEXT("belt lot energy"), Index, Belt.GetItem(Slot).Lot.Energy);
					Mix(TEXT("belt lot"), Index, Belt.GetItem(Slot).Lot.Composition);
				}
			}
		}
		return bOk;
	}

	struct FHostileScene
	{
		int32 Machine = -1;
		int32 Pump = -1;
		int32 HotPipe = -1;
		int32 Exchanger = -1;
		int32 Radiator = -1;
		int32 Source = -1;
		int32 Tank = -1;
		int32 Sink = -1;
		int32 FeedPipe = -1;
		int32 DrainPipe = -1;
		int32 BeltIn = -1;
		int32 BeltOutA = -1;
		int32 BeltOutB = -1;
		int32 BeltMain = -1;
		int32 BeltA = -1;
		int32 BeltB = -1;
	};

	/**
	 * A small world with every kind of thing in it. With bWithHeat it has one heat chunk, a machine and
	 * a heat exchanger; without, the heat world is left uninitialised and a save is a few kilobytes of
	 * pure structure.
	 */
	bool HostileBuildScene(FAutomationTestBase& Test, FAASimWorld& World, FHostileScene& S, bool bWithHeat)
	{
		FAAMaterialTable Materials;
		FAAFluidTable Fluids;
		FString Error;
		if (!LoadFastMaterials(Test, Materials))
		{
			return false;
		}
		if (!LoadFastFluids(Fluids, Error))
		{
			Test.AddError(Error);
			return false;
		}
		const int32 Oil = Fluids.Find(TEXT("coolant_oil"));
		const int32 Water = Fluids.Find(TEXT("water"));
		if (Oil < 0 || Water < 0)
		{
			Test.AddError(TEXT("Data/fluids.json has no coolant_oil or no water"));
			return false;
		}

		if (bWithHeat)
		{
			World.Heat.Init(Materials, FAAHeatParams());
			World.Heat.EnsureChunks(HostileBox(0, 0, 0, 16, 16, 16));
			World.Heat.SetMaterial(HostileBox(0, 0, 0, 16, 16, 1), Materials.Find(TEXT("concrete")));
			S.Machine = World.Heat.AddMachine(HostileBox(4, 4, 1, 6, 6, 3), 20000.0f, AAScenarios::MachineTWarn,
				AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body(Materials));
		}

		World.Fluids.Init(Fluids);
		const int32 A = World.Fluids.AddJunction(Oil, 0.0);
		const int32 B = World.Fluids.AddJunction(Oil, 2.0);
		S.Pump = World.Fluids.AddPump(A, B, 30.0, 10.0);
		S.HotPipe = World.Fluids.AddPipe(B, A, 60.0, 10.0);
		if (bWithHeat)
		{
			S.Exchanger = World.AddHeatExchanger(S.HotPipe, HostileBox(4, 4, 1, 6, 6, 3), 150.0, 2.0);
		}
		S.Radiator = World.AddRadiator(S.HotPipe, 200.0, 3.0);
		S.Source = World.Fluids.AddSource(Water, 0.0, 60.0, 10.0, 290.0);
		const FAACompositionPart Hard[] = { { 9, 0.98 }, { 5, 0.02 } };
		World.Fluids.SetNodeComposition(S.Source, FAAComposition::Make(Hard));
		S.Tank = World.Fluids.AddBuffer(Water, 3.0, 5.0, 1.0, 300.0);
		S.Sink = World.Fluids.AddSink(Water, 0.0, 40.0);
		S.FeedPipe = World.Fluids.AddPipe(S.Source, S.Tank, 80.0, 6.0);
		S.DrainPipe = World.Fluids.AddPipe(S.Tank, S.Sink, 80.0, 6.0);

		World.Belts.Init(1.0);
		S.BeltIn = World.Belts.AddInput(2);
		const int32 Splitter = World.Belts.AddSplitter();
		S.BeltOutA = World.Belts.AddOutput(2);
		S.BeltOutB = World.Belts.AddOutput(2);
		S.BeltMain = World.Belts.AddBelt(S.BeltIn, Splitter, LotsPerMinute(120.0), 4.0);
		S.BeltA = World.Belts.AddBelt(Splitter, S.BeltOutA, LotsPerMinute(60.0), 3.0);
		S.BeltB = World.Belts.AddBelt(Splitter, S.BeltOutB, LotsPerMinute(60.0), 5.0);
		return true;
	}

	/** One tick of the outside world, then a step. */
	void HostileDrive(FAASimWorld& World, const FHostileScene& S, int32 Tick)
	{
		FAALot Lot;
		Lot.Quantity = 1.0 + Tick % 3;
		const FAACompositionPart Parts[] = { { 1, 0.7 }, { 4, 0.3 } };
		Lot.Composition = FAAComposition::Make(Parts);
		World.Belts.PushInput(S.BeltIn, Lot);
		FAALot Taken;
		World.Belts.PopOutput(S.BeltOutA, Taken);
		if (Tick % 4 == 0)
		{
			World.Belts.PopOutput(S.BeltOutB, Taken);
		}
		World.Step(0.1f);
	}

	/** Makes a changed save look undamaged from outside: sets the body length and the checksum again. */
	void HostileReseal(TArray<uint8>& Bytes)
	{
		const uint64 Length = static_cast<uint64>(Bytes.Num() - HostileHeaderBytes - HostileTrailerBytes);
		FMemory::Memcpy(Bytes.GetData() + 8, &Length, sizeof(uint64));
		uint64 Hash = 14695981039346656037ull;
		for (uint64 Index = 0; Index < Length; ++Index)
		{
			Hash ^= Bytes[HostileHeaderBytes + Index];
			Hash *= 1099511628211ull;
		}
		FMemory::Memcpy(Bytes.GetData() + HostileHeaderBytes + Length, &Hash, sizeof(uint64));
	}

	/** After a refused Load: a reason was given, the world is empty, and it still steps. */
	bool HostileRefusedCleanly(FAASimWorld& World, const FString& Error)
	{
		const bool bEmpty = !Error.IsEmpty() && World.GetTickCount() == 0 && !World.Heat.IsInitialized() &&
			World.Heat.GetStats().NumChunks == 0 && World.Fluids.NumNodes() == 0 && World.Belts.NumBelts() == 0 &&
			World.NumExchangers() == 0 && !World.Processes.IsInitialized() && World.Processes.NumMachines() == 0;
		World.Step(0.1f);
		return bEmpty && World.GetTickCount() == 1;
	}

	/** Loads Bytes. Returns 0 if refused cleanly, 1 if refused badly, 2 if loaded and finite after two steps, 3 if loaded but not finite. */
	int32 HostileLoadOutcome(const TArray<uint8>& Bytes, FString& OutWhy)
	{
		FAASimWorld World;
		FString Error;
		if (!World.Load(Bytes, Error))
		{
			return HostileRefusedCleanly(World, Error) ? 0 : 1;
		}
		World.Step(0.1f);
		World.Step(0.1f);
		return HostileWorldOk(World, OutWhy) ? 2 : 3;
	}

	void HostileExpectEngineLoadErrors(FAutomationTestBase& Test)
	{
		// The engine itself reports some kinds of damage as errors in the log. They may or may not occur (-1).
		Test.AddExpectedError(TEXT("Invalid boolean encountered"), EAutomationExpectedErrorFlags::Contains, -1);
		Test.AddExpectedError(TEXT("String is too large"), EAutomationExpectedErrorFlags::Contains, -1);
		Test.AddExpectedError(TEXT("Archive is corrupted"), EAutomationExpectedErrorFlags::Contains, -1);
	}
}

// =================================================================================================
// Expected to be safe from reading the code
// =================================================================================================

/** dt that is zero, negative, NaN or infinite changes nothing, in the world and in each part; a tiny dt keeps everything finite. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileBadDtTest, "AASim.Hostile.BadDt", AASimTests::Flags)
bool FAAHostileBadDtTest::RunTest(const FString& Parameters)
{
	FAASimWorld World;
	FHostileScene S;
	if (!HostileBuildScene(*this, World, S, true))
	{
		return false;
	}
	for (int32 Tick = 0; Tick < 30; ++Tick)
	{
		HostileDrive(World, S, Tick);
	}
	const uint64 HashBefore = World.ComputeStateHash();
	const uint64 TicksBefore = World.GetTickCount();
	for (const float Dt : { 0.0f, -0.0f, -1.0f, -1.0e30f, -std::numeric_limits<float>::min(), HostileNaNf, HostileInff, -HostileInff })
	{
		World.Step(Dt);
		World.Heat.Step(Dt);
		World.Fluids.Step(Dt);
		World.Belts.Step(Dt);
		TestFalse(FString::Printf(TEXT("dt %g: the heat world says it cannot step"), Dt), World.Heat.CanStep(Dt));
		TestEqual(FString::Printf(TEXT("dt %g: nothing changed"), Dt), World.ComputeStateHash(), HashBefore);
		TestEqual(FString::Printf(TEXT("dt %g: no tick counted"), Dt), World.GetTickCount(), TicksBefore);
	}

	// Positive but extreme: stepped or refused as a whole, and finite either way.
	for (const float Dt : { std::numeric_limits<float>::denorm_min(), std::numeric_limits<float>::min(), 1.0e-20f, 1.0e6f, 1.0e30f, HostileMaxf })
	{
		World.Step(Dt);
		FString Why;
		TestTrue(FString::Printf(TEXT("dt %g: the world is still finite (%s)"), Dt, *Why), HostileWorldOk(World, Why));
	}
	for (int32 Tick = 30; Tick < 60; ++Tick)
	{
		HostileDrive(World, S, Tick);
	}
	FString Why;
	TestTrue(FString::Printf(TEXT("The world goes on with finite values (%s)"), *Why), HostileWorldOk(World, Why));
	TestTrue(TEXT("...and ticks were counted again"), World.GetTickCount() >= TicksBefore + 30);
	return true;
}

/** Unusable settings, materials, temperatures, heat and machine values are refused by the heat world. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileBadHeatInputsTest, "AASim.Hostile.BadHeatInputs", AASimTests::Flags)
bool FAAHostileBadHeatInputsTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}

	// Settings.
	int32 Accepted = 0;
	for (const float Bad : { 0.0f, -1.0f, HostileNaNf, HostileInff, -HostileInff })
	{
		FAAHeatWorld Heat;
		FAAHeatParams Params = TestParams(1.0f);
		Params.CellSize = Bad;
		Accepted += Heat.Init(Materials, Params) ? 1 : 0;
		Params = TestParams(1.0f);
		Params.AmbientTemperature = Bad;
		Accepted += Heat.Init(Materials, Params) ? 1 : 0;
		Accepted += Heat.IsInitialized() ? 1 : 0;
		Heat.Step(0.1f);  // an uninitialised world ignores this
		Heat.SetTemperature(HostileBox(0, 0, 0, 2, 2, 2), 300.0f);
		Accepted += Heat.GetStats().NumChunks;
		Accepted += Heat.AddMachine(HostileBox(0, 0, 0, 2, 2, 2), 100.0f, 340.0f, 360.0f, 320.0f) >= 0 ? 1 : 0;
	}
	for (const float Bad : { -1.0f, HostileNaNf, HostileInff, -HostileInff })
	{
		FAAHeatWorld Heat;
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = Bad;
		Accepted += Heat.Init(Materials, Params) ? 1 : 0;
		Params = TestParams(1.0f);
		Params.BuoyancyDiffusivity = Bad;
		Accepted += Heat.Init(Materials, Params) ? 1 : 0;
		Params = TestParams(1.0f);
		Params.SleepThreshold = Bad;
		Accepted += Heat.Init(Materials, Params) ? 1 : 0;
	}
	TestEqual(TEXT("Unusable heat settings are all refused"), Accepted, 0);
	{
		FAAHeatWorld Heat;
		TestFalse(TEXT("An empty material table is refused"), Heat.Init(FAAMaterialTable(), TestParams(1.0f)));
	}

	// Materials.
	Accepted = 0;
	for (const float Bad : { 0.0f, -1.0f, HostileNaNf, HostileInff, -HostileInff })
	{
		FAAMaterialTable Table;
		FAAMaterial Material;
		Material.Name = TEXT("bad");
		Material.Density = Bad;
		Accepted += Table.Add(Material) >= 0 ? 1 : 0;
		Material = FAAMaterial();
		Material.SpecificHeat = Bad;
		Accepted += Table.Add(Material) >= 0 ? 1 : 0;
		if (Bad != 0.0f)
		{
			Material = FAAMaterial();
			Material.Conductivity = Bad;
			Accepted += Table.Add(Material) >= 0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("Unusable materials are all refused"), Accepted, 0);

	// A good world, then bad values thrown at it.
	FAAHeatWorld Heat;
	TestTrue(TEXT("Good settings are accepted"), Heat.Init(Materials, TestParams(1.0f)));
	const FAACellBox Room = HostileBox(0, 0, 0, 16, 16, 16);
	const FAACellBox Block = HostileBox(4, 4, 4, 6, 6, 6);
	Heat.EnsureChunks(Room);
	Heat.SetTemperature(Block, 350.0f);
	const int32 Machine = Heat.AddMachine(HostileBox(8, 8, 1, 10, 10, 3), 5000.0f, 340.0f, 360.0f, 320.0f, Body(Materials));
	TestTrue(TEXT("A good machine is accepted"), Machine >= 0);
	Heat.Step(0.1f);
	const uint64 HashBefore = Heat.ComputeStateHash();
	const int32 ChunksBefore = Heat.GetStats().NumChunks;

	double Taken = 0.0;
	for (const float Bad : { HostileNaNf, HostileInff, -HostileInff, -1.0f })
	{
		Heat.SetTemperature(Block, Bad);
		Heat.SetAmbientTemperature(Bad);
	}
	Heat.SetAmbientTemperature(0.0f);
	for (const double Bad : { HostileNaN, HostileInf, -HostileInf, 0.0 })
	{
		Taken += FMath::Abs(Heat.AddHeat(Block, Bad));
		Taken += FMath::Abs(Heat.AddHeatAsLump(Block, Bad));
	}
	Taken += FMath::Abs(Heat.AddHeat(FAACellBox(), 1000.0));                      // no cells
	Taken += FMath::Abs(Heat.AddHeat(HostileBox(5, 5, 5, 4, 4, 4), 1000.0));      // inside out
	Taken += FMath::Abs(Heat.AddHeatAsLump(HostileBox(100, 100, 100, 102, 102, 102), 1000.0));  // in no chunk
	for (const int32 Bad : { -1, Materials.Num(), 255, 256, MAX_int32, MIN_int32 })
	{
		Heat.SetMaterial(Block, Bad);
	}
	for (const float Bad : { HostileNaNf, HostileInff, -HostileInff })
	{
		Heat.SetMachineWatts(Machine, Bad);
	}
	for (const int32 Bad : { -1, 1, 1000, MAX_int32, MIN_int32 })
	{
		Heat.SetMachineWatts(Bad, 100.0f);
		Heat.SetMachineEnabled(Bad, false);
	}
	// Boxes far too large are refused, whatever is asked of them.
	const FAACellBox Absurd(FIntVector(-(1 << 30), -(1 << 30), -(1 << 30)), FIntVector(1 << 30, 1 << 30, 1 << 30));
	Heat.EnsureChunks(Absurd);
	Heat.SetTemperature(Absurd, 999.0f);
	Heat.SetMaterial(Absurd, 1);
	Heat.SetTemperature(HostileBox(0, 0, 0, 1 << 30, 16, 16), 999.0f);
	TestEqual(TEXT("Refused heat and refused boxes delivered nothing"), Taken, 0.0);
	TestEqual(TEXT("Nothing changed after all the bad heat inputs"), Heat.ComputeStateHash(), HashBefore);
	TestEqual(TEXT("...and no chunk was created"), Heat.GetStats().NumChunks, ChunksBefore);

	// Machines that cannot exist.
	Accepted = 0;
	Accepted += Heat.AddMachine(FAACellBox(), 100.0f, 340.0f, 360.0f, 320.0f) >= 0 ? 1 : 0;                     // no cells
	Accepted += Heat.AddMachine(HostileBox(3, 3, 3, 3, 9, 9), 100.0f, 340.0f, 360.0f, 320.0f) >= 0 ? 1 : 0;   // flat
	Accepted += Heat.AddMachine(HostileBox(9, 9, 9, 3, 3, 3), 100.0f, 340.0f, 360.0f, 320.0f) >= 0 ? 1 : 0;   // inside out
	Accepted += Heat.AddMachine(Absurd, 100.0f, 340.0f, 360.0f, 320.0f) >= 0 ? 1 : 0;
	for (const float Bad : { HostileNaNf, HostileInff, -HostileInff })
	{
		Accepted += Heat.AddMachine(Block, Bad, 340.0f, 360.0f, 320.0f) >= 0 ? 1 : 0;
		Accepted += Heat.AddMachine(Block, 100.0f, Bad, 360.0f, 320.0f) >= 0 ? 1 : 0;
		Accepted += Heat.AddMachine(Block, 100.0f, 340.0f, Bad, 320.0f) >= 0 ? 1 : 0;
		Accepted += Heat.AddMachine(Block, 100.0f, 340.0f, 360.0f, Bad) >= 0 ? 1 : 0;
	}
	TestEqual(TEXT("Machines with no cells or unusable numbers are all refused"), Accepted, 0);
	TestEqual(TEXT("...and the machine count did not change"), Heat.NumMachines(), 1);

	// Thresholds in the wrong order, and a machine with a body material that does not exist: accepted or
	// not, the world must go on.
	Heat.AddMachine(HostileBox(12, 12, 1, 13, 13, 2), 100.0f, 400.0f, 300.0f, 500.0f, 9999);
	Heat.AddMachine(HostileBox(12, 2, 1, 13, 3, 2), -100.0f, -5.0f, -10.0f, -20.0f);
	bool bFinite = true;
	for (int32 Tick = 0; Tick < 50; ++Tick)
	{
		Heat.Step(0.1f);
		bFinite &= FMath::IsFinite(Heat.GetTotalEnergy()) && FMath::IsFinite(Heat.GetMeanTemperature(Room));
	}
	for (int32 Index = 0; Index < Heat.NumMachines(); ++Index)
	{
		const FAAMachine& M = Heat.GetMachine(Index);
		bFinite &= FMath::IsFinite(M.MeanTemperature) && M.Speed >= 0.0f && M.Speed <= 1.0f;
	}
	TestTrue(TEXT("The heat world steps on with finite values"), bFinite);
	return true;
}

/** Unusable fluid values are refused: the Add returns -1, a Set changes nothing, and the networks go on. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileBadFluidInputsTest, "AASim.Hostile.BadFluidInputs", AASimTests::Flags)
bool FAAHostileBadFluidInputsTest::RunTest(const FString& Parameters)
{
	int32 Accepted = 0;
	for (const double Bad : { 0.0, -1.0, HostileNaN, HostileInf, -HostileInf })
	{
		FAAFluidTable Table;
		FAAFluid Fluid;
		Fluid.Name = TEXT("bad");
		Fluid.Density = Bad;
		Accepted += Table.Add(Fluid) >= 0 ? 1 : 0;
		Fluid = FAAFluid();
		Fluid.SpecificHeat = Bad;
		Accepted += Table.Add(Fluid) >= 0 ? 1 : 0;
	}
	TestEqual(TEXT("Unusable fluids are all refused"), Accepted, 0);

	FAASimWorld World;
	FHostileScene S;
	if (!HostileBuildScene(*this, World, S, true))
	{
		return false;
	}
	FAAFluidSystem& F = World.Fluids;
	const int32 Water = F.GetFluids().Find(TEXT("water"));
	const int32 Oil = F.GetFluids().Find(TEXT("coolant_oil"));
	for (int32 Tick = 0; Tick < 20; ++Tick)
	{
		HostileDrive(World, S, Tick);
	}
	const int32 NodesBefore = F.NumNodes();
	const int32 SegmentsBefore = F.NumSegments();
	const int32 OilNode = F.AddJunction(Oil, 0.0);  // counted below
	const uint64 HashBefore = World.ComputeStateHash();

	Accepted = 0;
	for (const int32 Bad : { -1, F.GetFluids().Num(), MAX_int32, MIN_int32 })
	{
		Accepted += F.AddJunction(Bad, 0.0) >= 0 ? 1 : 0;
		Accepted += F.AddSource(Bad, 0.0, 10.0, 5.0, 300.0) >= 0 ? 1 : 0;
		Accepted += F.AddSink(Bad, 0.0, 10.0) >= 0 ? 1 : 0;
		Accepted += F.AddBuffer(Bad, 0.0, 5.0, 1.0, 300.0) >= 0 ? 1 : 0;
	}
	for (const double Bad : { HostileNaN, HostileInf, -HostileInf, -1.0 })
	{
		if (Bad != -1.0)  // a negative height is fine
		{
			Accepted += F.AddJunction(Water, Bad) >= 0 ? 1 : 0;
			Accepted += F.AddSource(Water, Bad, 10.0, 5.0, 300.0) >= 0 ? 1 : 0;
		}
		Accepted += F.AddSource(Water, 0.0, Bad, 5.0, 300.0) >= 0 ? 1 : 0;
		Accepted += F.AddSource(Water, 0.0, 10.0, Bad, 300.0) >= 0 ? 1 : 0;
		Accepted += F.AddSource(Water, 0.0, 10.0, 5.0, Bad) >= 0 ? 1 : 0;
		Accepted += F.AddSink(Water, 0.0, Bad) >= 0 ? 1 : 0;
		Accepted += F.AddBuffer(Water, 0.0, Bad, 0.0, 300.0) >= 0 ? 1 : 0;
		Accepted += F.AddBuffer(Water, 0.0, 5.0, Bad, 300.0) >= 0 ? 1 : 0;
		Accepted += F.AddBuffer(Water, 0.0, 5.0, 1.0, Bad) >= 0 ? 1 : 0;
		Accepted += F.AddBuffer(Water, 0.0, 5.0, 1.0, 300.0, Bad) >= 0 ? 1 : 0;
		Accepted += F.AddPipe(S.Source, S.Sink, Bad, 5.0) >= 0 ? 1 : 0;
		Accepted += F.AddPipe(S.Source, S.Sink, 10.0, Bad) >= 0 ? 1 : 0;
		Accepted += F.AddPipe(S.Source, S.Sink, 10.0, 5.0, Bad) >= 0 ? 1 : 0;
		Accepted += F.AddPump(S.Source, S.Sink, Bad, 5.0) >= 0 ? 1 : 0;
		Accepted += F.AddPump(S.Source, S.Sink, 10.0, Bad) >= 0 ? 1 : 0;
		F.SetNodeRate(S.Source, Bad);
		F.AddSegmentHeat(S.HotPipe, Bad == -1.0 ? 0.0 : Bad);
	}
	Accepted += F.AddBuffer(Water, 0.0, 5.0, 6.0, 300.0) >= 0 ? 1 : 0;        // more in it than it can hold
	Accepted += F.AddPipe(S.Source, S.Sink, 0.0, 5.0) >= 0 ? 1 : 0;           // carries nothing
	Accepted += F.AddPipe(S.Source, S.Sink, 10.0, 0.0) >= 0 ? 1 : 0;          // no length
	Accepted += F.AddPipe(S.Source, S.Source, 10.0, 5.0) >= 0 ? 1 : 0;        // to itself
	Accepted += F.AddPipe(S.Source, OilNode, 10.0, 5.0) >= 0 ? 1 : 0;         // water to oil
	for (const int32 Bad : { -1, NodesBefore + 50, MAX_int32, MIN_int32 })
	{
		Accepted += F.AddPipe(S.Source, Bad, 10.0, 5.0) >= 0 ? 1 : 0;
		Accepted += F.AddPipe(Bad, S.Sink, 10.0, 5.0) >= 0 ? 1 : 0;
		Accepted += F.AddPump(Bad, Bad, 10.0, 5.0) >= 0 ? 1 : 0;
		Accepted += World.AddRadiator(Bad, 100.0, 1.0) >= 0 ? 1 : 0;
		Accepted += World.AddHeatExchanger(Bad, HostileBox(4, 4, 1, 6, 6, 3), 100.0, 1.0) >= 0 ? 1 : 0;
		Accepted += F.IsNode(Bad) || F.IsSegment(Bad) ? 1 : 0;
		Accepted += F.GetSegmentHeatCapacity(Bad) != 0.0 ? 1 : 0;
		F.SetNodeRate(Bad, 5.0);
		F.SetNodeEnabled(Bad, false);
		F.SetNodeComposition(Bad, FAAComposition::MakePure(3));
		F.AddSegmentHeat(Bad, 1000.0);
		F.RemoveSegment(Bad);
		F.RemoveNode(Bad);
		World.RemoveExchanger(Bad);
	}
	for (const double Bad : { HostileNaN, HostileInf, -HostileInf, -1.0 })
	{
		Accepted += World.AddRadiator(S.HotPipe, Bad, 1.0) >= 0 ? 1 : 0;
		Accepted += World.AddRadiator(S.HotPipe, 100.0, Bad) >= 0 ? 1 : 0;
		Accepted += World.AddHeatExchanger(S.HotPipe, HostileBox(4, 4, 1, 6, 6, 3), Bad, 1.0) >= 0 ? 1 : 0;
		Accepted += World.AddHeatExchanger(S.HotPipe, HostileBox(4, 4, 1, 6, 6, 3), 100.0, Bad) >= 0 ? 1 : 0;
	}
	Accepted += World.AddHeatExchanger(S.HotPipe, FAACellBox(), 100.0, 1.0) >= 0 ? 1 : 0;  // no cells
	Accepted += World.AddHeatExchanger(S.HotPipe, HostileBox(0, 0, 0, 1 << 30, 1 << 30, 1 << 30), 100.0, 1.0) >= 0 ? 1 : 0;
	TestEqual(TEXT("Every unusable fluid or exchanger input was refused"), Accepted, 0);
	TestEqual(TEXT("Only the one good junction was added"), F.NumNodes(), NodesBefore + 1);
	TestEqual(TEXT("No segment was added"), F.NumSegments(), SegmentsBefore);
	TestEqual(TEXT("Refused inputs changed no state the hash sees"), World.ComputeStateHash(), HashBefore);
	F.RemoveNode(OilNode);
	// Compared before the junction is removed: the hash also covers the slot of a removed node.
	TestEqual(TEXT("The source kept its rate"), F.GetNode(S.Source).Rate, 60.0);

	// Edge values that are allowed: nothing to make, nothing to take, a tank with no room, zero kelvin.
	const int32 Idle = F.AddSource(Water, 0.0, 0.0, 0.0, 0.0);
	const int32 NoRoom = F.AddBuffer(Water, 0.0, 0.0, 0.0, 300.0);
	const int32 NoDemand = F.AddSink(Water, 0.0, 0.0);
	F.AddPipe(Idle, NoRoom, 10.0, 5.0);
	F.AddPipe(NoRoom, NoDemand, 10.0, 5.0);
	F.AddPipe(S.Source, NoRoom, 10.0, 5.0);
	bool bFinite = true;
	FString Why;
	for (int32 Tick = 20; Tick < 80; ++Tick)
	{
		HostileDrive(World, S, Tick);
		bFinite = bFinite && HostileWorldOk(World, Why);
	}
	TestTrue(FString::Printf(TEXT("The world steps on with finite values (%s)"), *Why), bFinite);
	return true;
}

/** Unusable belt and lot values are refused, never clamped. NaN and negative quantities; infinite ones are in their own test. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileBadBeltAndLotInputsTest, "AASim.Hostile.BadBeltAndLotInputs", AASimTests::Flags)
bool FAAHostileBadBeltAndLotInputsTest::RunTest(const FString& Parameters)
{
	int32 Accepted = 0;
	for (const double BadSlot : { 0.0, -1.0, HostileNaN, HostileInf, -HostileInf })
	{
		FAABeltSystem Belts;
		TestFalse(TEXT("A slot length that is not usable is refused"), Belts.Init(BadSlot));  // and the default of 1 m stands
		// A buffer capacity below 1, or absurdly large, is refused.
		Accepted += Belts.AddInput(-5) >= 0 ? 1 : 0;
		Accepted += Belts.AddOutput(0) >= 0 ? 1 : 0;
		Accepted += Belts.AddInput(MAX_int32) >= 0 ? 1 : 0;
		Accepted += Belts.AddOutput(AALimits::MaxBufferCapacity + 1) >= 0 ? 1 : 0;
		TestEqual(TEXT("A refused node is not made"), Belts.NumNodes(), 0);
		const int32 In = Belts.AddInput(1);
		const int32 Mid = Belts.AddJunction();
		const int32 Out = Belts.AddOutput(1);
		for (const double Bad : { 0.0, -1.0, HostileNaN, HostileInf, -HostileInf })
		{
			Accepted += Belts.AddBelt(In, Mid, LotsPerMinute(Bad), 3.0) >= 0 ? 1 : 0;
			Accepted += Belts.AddBelt(In, Mid, LotsPerMinute(60.0), Bad) >= 0 ? 1 : 0;
		}
		Accepted += Belts.AddBelt(In, Mid, LotsPerMinute(60.0), 1.0e12) >= 0 ? 1 : 0;  // would need a trillion slots
		Accepted += Belts.AddBelt(In, In, LotsPerMinute(60.0), 3.0) >= 0 ? 1 : 0;
		Accepted += Belts.AddBelt(Out, Mid, LotsPerMinute(60.0), 3.0) >= 0 ? 1 : 0;    // nothing leaves an output
		Accepted += Belts.AddBelt(Mid, In, LotsPerMinute(60.0), 3.0) >= 0 ? 1 : 0;     // nothing arrives at an input
		for (const int32 Bad : { -1, 3, 1000, MAX_int32, MIN_int32 })
		{
			Accepted += Belts.AddBelt(In, Bad, LotsPerMinute(60.0), 3.0) >= 0 ? 1 : 0;
			Accepted += Belts.AddBelt(Bad, Out, LotsPerMinute(60.0), 3.0) >= 0 ? 1 : 0;
			Accepted += Belts.CanPushInput(Bad) ? 1 : 0;
			FAALot Lot;
			Lot.Quantity = 1.0;
			Accepted += Belts.PushInput(Bad, Lot) ? 1 : 0;
			Accepted += Belts.PopOutput(Bad, Lot) ? 1 : 0;
			Belts.SetOutputBlocked(Bad, true);
			Belts.RemoveBelt(Bad);
			Accepted += Belts.IsNode(Bad) || Belts.IsBelt(Bad) ? 1 : 0;
		}
		TestTrue(TEXT("A good belt is accepted"), Belts.AddBelt(In, Mid, LotsPerMinute(60.0), 3.0) >= 0);
		Accepted += Belts.AddBelt(In, Out, LotsPerMinute(60.0), 3.0) >= 0 ? 1 : 0;     // an input has one belt only
		TestTrue(TEXT("...and a second one"), Belts.AddBelt(Mid, Out, LotsPerMinute(60.0), 3.0) >= 0);
		for (const double Bad : { HostileNaN, HostileInf, -HostileInf, -1.0 })
		{
			FAALot Lot;
			Lot.Quantity = Bad;
			Lot.Composition = FAAComposition::MakePure(2);
			Accepted += Belts.PushInput(In, Lot) ? 1 : 0;
		}
		{
			// Something with no composition, and a composition nobody could have made, are refused.
			FAALot Unknown;
			Unknown.Quantity = 1.0;
			Accepted += Belts.PushInput(In, Unknown) ? 1 : 0;
			FAALot Unsorted;
			Unsorted.Quantity = 1.0;
			Unsorted.Composition.Parts.Add(FAACompositionPart{ 4, 0.5 });
			Unsorted.Composition.Parts.Add(FAACompositionPart{ 1, 0.5 });
			Accepted += Belts.PushInput(In, Unsorted) ? 1 : 0;
			FAALot TooMuch;
			TooMuch.Quantity = AALimits::MaxLotQuantity * 2.0;
			TooMuch.Composition = FAAComposition::MakePure(2);
			Accepted += Belts.PushInput(In, TooMuch) ? 1 : 0;
			TestEqual(TEXT("A refused lot changes nothing"), Belts.GetLotsPushed(), static_cast<int64>(0));
		}
		FAALot Nothing;  // quantity 0, no composition: nothing, and that may ride a belt
		Belts.PushInput(In, Nothing);
		Accepted += Belts.PopOutput(In, Nothing) ? 1 : 0;  // an input is not an output
		for (int32 Tick = 0; Tick < 100; ++Tick)
		{
			Belts.Step(0.1f);
		}
		TestTrue(TEXT("Belt totals stay finite"), FMath::IsFinite(Belts.GetQuantityHeld()) && FMath::IsFinite(Belts.GetQuantityPushed()) && FMath::IsFinite(Belts.GetTime()));
		TestEqual(TEXT("Nothing was lost"), Belts.GetLotsPushed(), Belts.GetLotsPopped() + Belts.GetLotsRemoved() + Belts.CountLotsHeld());
	}
	TestEqual(TEXT("Every unusable belt input was refused"), Accepted, 0);

	// Compositions from hostile amounts.
	bool bOk = true;
	const double Amounts[] = { HostileNaN, HostileInf, -HostileInf, -1.0, 0.0, 1.0e-320, 1.0e-300, 1.0, 1.0e300, 1.7e308 };
	FRandomStream Random(20261219);
	for (int32 Try = 0; Try < 2000; ++Try)
	{
		FAACompositionPart Parts[5];
		const int32 Count = Random.RandHelper(6);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 ComponentChoices[] = { 0, 1, 1, 2, 7, -1, MAX_int32, MIN_int32 };
			Parts[Index].Component = ComponentChoices[Random.RandHelper(UE_ARRAY_COUNT(ComponentChoices))];
			Parts[Index].Fraction = Amounts[Random.RandHelper(UE_ARRAY_COUNT(Amounts))];
		}
		const FAAComposition Made = FAAComposition::Make(MakeArrayView(Parts, Count));
		const FAAComposition Other = FAAComposition::MakePure(1 + Try % 3);
		const double Qa = Amounts[Random.RandHelper(UE_ARRAY_COUNT(Amounts))];
		const double Qb = Amounts[Random.RandHelper(UE_ARRAY_COUNT(Amounts))];
		const FAAComposition Mixed = FAAComposition::Mix(Made, Qa, Other, Qb);
		bOk &= HostileCompositionOk(Made) && HostileCompositionOk(Mixed);
		bOk &= FMath::IsFinite(Made.Sum()) && Made.GetMainComponent() >= -1 && Made.GetNines(1) >= 0 && Made.GetNines(1) <= 12;

		// Lots with NaN, negative and zero quantities (infinite ones: see InfiniteLotQuantities).
		const double Finite[] = { HostileNaN, -1.0, 0.0, 1.0e-300, 2.5, 1.0e150 };
		FAALot LotA;
		LotA.Quantity = Finite[Random.RandHelper(UE_ARRAY_COUNT(Finite))];
		LotA.Composition = Made;
		FAALot LotB;
		LotB.Quantity = Finite[Random.RandHelper(UE_ARRAY_COUNT(Finite))];
		LotB.Composition = Other;
		FAALot Merged;  // stays nothing if the merge is refused
		const bool bMerged = AALots::TryMerge(LotA, LotB, Merged);
		bOk &= bMerged == AALots::CanMerge(LotA, LotB) && (bMerged || (Merged.Quantity == 0.0 && Merged.Composition.IsEmpty()));
		FAALot Rest = Merged;
		const FAALot Part = AALots::Split(Rest, Amounts[Random.RandHelper(UE_ARRAY_COUNT(Amounts))]);
		FAALot Product;
		FAALot Tailings;
		const FAACompositionPart Recovery[] = { { 1, Amounts[Random.RandHelper(UE_ARRAY_COUNT(Amounts))] }, { 2, Amounts[Random.RandHelper(UE_ARRAY_COUNT(Amounts))] } };
		AALots::Separate(Merged, Recovery, Amounts[Random.RandHelper(UE_ARRAY_COUNT(Amounts))], Product, Tailings);
		const FAALot* const Results[] = { &Merged, &Rest, &Part, &Product, &Tailings };
		for (const FAALot* Lot : Results)
		{
			bOk &= FMath::IsFinite(Lot->Quantity) && Lot->Quantity >= 0.0 && HostileCompositionOk(Lot->Composition);
		}
		if (!bOk)
		{
			AddError(FString::Printf(TEXT("Try %d: a composition or lot came out with a bad number (lot quantities %g and %g, mix quantities %g and %g)"),
				Try, LotA.Quantity, LotB.Quantity, Qa, Qb));
			break;
		}
	}
	for (const double Bad : { HostileNaN, HostileInf, -HostileInf, -1.0, 0.0, 2.0 })
	{
		const int32 Nines = FAAComposition::NinesOf(Bad);
		bOk &= Nines >= 0 && Nines <= 12;
	}
	TestTrue(TEXT("Hostile amounts never give a bad composition or lot"), bOk);
	return true;
}

/** Empty networks, lone pieces, a machine with no cells, and dead ends all step without trouble. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileEmptyNetworksTest, "AASim.Hostile.EmptyNetworks", AASimTests::Flags)
bool FAAHostileEmptyNetworksTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	FAAFluidTable Fluids;
	FString Error;
	if (!LoadFastMaterials(*this, Materials) || !LoadFastFluids(Fluids, Error))
	{
		AddError(TEXT("data files did not load"));
		return false;
	}
	FString Why;

	// Nothing at all, then systems that are initialised but empty.
	FAASimWorld World;
	World.Step(0.1f);
	TestEqual(TEXT("An empty world has no networks"), World.Fluids.NumNetworks(), 0);
	TestTrue(TEXT("No junction without a fluid table"), World.Fluids.AddJunction(0, 0.0) < 0);
	TestTrue(TEXT("No exchanger without a heat world"), World.AddHeatExchanger(0, HostileBox(0, 0, 0, 2, 2, 2), 100.0, 1.0) < 0);
	TestTrue(TEXT("No machine without a heat world"), World.Heat.AddMachine(HostileBox(0, 0, 0, 2, 2, 2), 100.0f, 340.0f, 360.0f, 320.0f) < 0);
	World.Heat.Init(Materials, FAAHeatParams());
	World.Fluids.Init(Fluids);
	World.Belts.Init(1.0);
	World.Step(0.1f);
	TestEqual(TEXT("A world with empty systems steps"), World.GetTickCount(), static_cast<uint64>(2));
	TestEqual(TEXT("A heat world with no chunks holds no energy"), World.Heat.GetTotalEnergy(), 0.0);
	TestTrue(TEXT("A machine with no cells is refused"), World.Heat.AddMachine(FAACellBox(), 100.0f, 340.0f, 360.0f, 320.0f) < 0);
	TestEqual(TEXT("...and made no chunk"), World.Heat.GetStats().NumChunks, 0);

	// Lone fluid pieces and dead ends.
	FAAFluidSystem& F = World.Fluids;
	const int32 Water = Fluids.Find(TEXT("water"));
	F.AddJunction(Water, 0.0);
	const int32 LoneSource = F.AddSource(Water, 0.0, 50.0, 5.0, 300.0);
	F.AddSink(Water, 0.0, 50.0);
	F.AddBuffer(Water, 0.0, 5.0, 2.0, 300.0);
	const int32 DeadEnd = F.AddJunction(Water, 1.0);
	const int32 DeadPipe = F.AddPipe(LoneSource, DeadEnd, 30.0, 4.0);
	const int32 LoopA = F.AddJunction(Water, 0.0);
	const int32 LoopB = F.AddJunction(Water, 0.0);
	F.AddPump(LoopA, LoopB, 20.0, 5.0);   // a loop with a pump and nothing to pump from
	const int32 LoopPipe = F.AddPipe(LoopB, LoopA, 20.0, 5.0);
	const int32 SinkOnly = F.AddSink(Water, 0.0, 30.0);   // a consumer fed by nothing
	const int32 SinkJunction = F.AddJunction(Water, 0.0);
	F.AddPipe(SinkJunction, SinkOnly, 30.0, 4.0);
	const int32 TooHigh = F.AddSink(Water, 1000.0, 30.0);  // no head reaches it
	F.AddPipe(LoneSource, TooHigh, 30.0, 4.0);
	World.AddRadiator(DeadPipe, 500.0, 2.0);
	World.AddRadiator(LoopPipe, 0.0, 0.0);        // a radiator of no size
	World.AddHeatExchanger(LoopPipe, HostileBox(0, 0, 0, 2, 2, 2), 0.0, 5.0);

	// Lone belt pieces.
	FAABeltSystem& Belts = World.Belts;
	const int32 LoneIn = Belts.AddInput(1);
	const int32 LoneOut = Belts.AddOutput(1);
	Belts.AddJunction();
	Belts.AddSplitter();
	Belts.AddMerger();
	const int32 In = Belts.AddInput(1);
	const int32 NoWayOut = Belts.AddSplitter();   // a splitter with nothing after it
	Belts.AddBelt(In, NoWayOut, LotsPerMinute(60.0), 2.0);
	const int32 NoWayIn = Belts.AddMerger();      // a merger with nothing before it
	const int32 Out = Belts.AddOutput(1);
	Belts.AddBelt(NoWayIn, Out, LotsPerMinute(60.0), 2.0);
	FAALot Lot;
	Lot.Quantity = 1.0;
	Lot.Composition = FAAComposition::MakePure(1);
	FAALot Taken;
	bool bFinite = true;
	int32 PushedToLone = 0;
	for (int32 Tick = 0; Tick < 200; ++Tick)
	{
		PushedToLone += Belts.PushInput(LoneIn, Lot) ? 1 : 0;
		Belts.PushInput(In, Lot);
		Belts.PopOutput(LoneOut, Taken);
		Belts.PopOutput(Out, Taken);
		World.Step(0.1f);
		bFinite = bFinite && HostileWorldOk(World, Why);
	}
	TestTrue(FString::Printf(TEXT("Lone pieces and dead ends step with finite values (%s)"), *Why), bFinite);
	TestEqual(TEXT("An input with no belt takes what fits in its buffer and no more"), PushedToLone, 1);
	TestEqual(TEXT("Lots that can go nowhere are kept, not dropped"), Belts.GetLotsPushed(), Belts.GetLotsPopped() + Belts.CountLotsHeld());
	TestEqual(TEXT("A sink fed by nothing gets nothing"), F.GetNode(SinkOnly).Flow, 0.0);
	TestEqual(TEXT("A sink no head reaches gets nothing"), F.GetNode(TooHigh).Flow, 0.0);
	TestEqual(TEXT("All ticks were counted"), World.GetTickCount(), static_cast<uint64>(202));
	return true;
}

/** Pieces are removed while things flow through them; the rest carries on, nothing is lost without account. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileRemoveMidFlowTest, "AASim.Hostile.RemoveMidFlow", AASimTests::Flags)
bool FAAHostileRemoveMidFlowTest::RunTest(const FString& Parameters)
{
	FAASimWorld World;
	FHostileScene S;
	if (!HostileBuildScene(*this, World, S, true))
	{
		return false;
	}
	FString Why;
	bool bFinite = true;
	int32 Tick = 0;
	const auto Run = [&](int32 Ticks)
	{
		for (int32 Index = 0; Index < Ticks && Index < 1000; ++Index)
		{
			HostileDrive(World, S, Tick++);
			bFinite = bFinite && HostileWorldOk(World, Why);
		}
	};
	const auto LotsBalance = [&World]()
	{
		return World.Belts.GetLotsPushed() == World.Belts.GetLotsPopped() + World.Belts.GetLotsRemoved() + World.Belts.CountLotsHeld();
	};

	Run(60);
	TestTrue(TEXT("Fluid was flowing before anything was removed"), World.Fluids.GetSegment(S.FeedPipe).Flow > 0.0 && World.Fluids.GetSegment(S.HotPipe).Flow != 0.0);
	TestTrue(TEXT("Lots were on the belts before anything was removed"), World.Belts.CountLotsHeld() > 0);

	// The pipe both exchangers sit on.
	World.Fluids.RemoveSegment(S.HotPipe);
	Run(20);
	TestEqual(TEXT("An exchanger on a removed pipe moves no heat"), World.GetExchanger(S.Exchanger).Watts, 0.0);
	TestEqual(TEXT("...nor does the radiator"), World.GetExchanger(S.Radiator).Watts, 0.0);
	World.RemoveExchanger(S.Exchanger);
	World.RemoveExchanger(S.Exchanger);  // twice
	World.Fluids.RemoveSegment(S.Pump);
	Run(5);

	// The tank in the middle of the water line, while it is being filled and drained.
	World.Fluids.RemoveNode(S.Tank);
	TestTrue(TEXT("Removing a node removes its pipes"), !World.Fluids.IsSegment(S.FeedPipe) && !World.Fluids.IsSegment(S.DrainPipe));
	Run(20);
	TestEqual(TEXT("A source with no pipe left makes nothing"), World.Fluids.GetNode(S.Source).Flow, 0.0);
	TestEqual(TEXT("A sink with no pipe left gets nothing"), World.Fluids.GetNode(S.Sink).Flow, 0.0);
	World.Fluids.RemoveNode(S.Tank);  // twice
	const int32 Direct = World.Fluids.AddPipe(S.Source, S.Sink, 80.0, 6.0);  // and something new in its place
	TestTrue(TEXT("A new pipe can be added after removals"), Direct >= 0);
	TestTrue(TEXT("A removed node takes no pipe"), World.Fluids.AddPipe(S.Source, S.Tank, 80.0, 6.0) < 0);
	Run(20);
	TestTrue(TEXT("Water flows through the new pipe"), World.Fluids.GetNode(S.Sink).Flow > 0.0);
	World.Fluids.RemoveNode(S.Source);
	World.Fluids.RemoveNode(S.Sink);
	Run(5);

	// Belts with lots on them.
	TArray<FAALot> Returned;
	const int64 RemovedBefore = World.Belts.GetLotsRemoved();
	World.Belts.RemoveBelt(S.BeltB, &Returned);
	TestEqual(TEXT("A removed belt hands back the lots it counts as removed"), static_cast<int64>(Returned.Num()), World.Belts.GetLotsRemoved() - RemovedBefore);
	TestTrue(TEXT("Lots balance after removing a branch"), LotsBalance());
	Run(40);
	World.Belts.RemoveBelt(S.BeltMain);  // no list to hand the lots back to
	World.Belts.RemoveBelt(S.BeltMain);  // twice
	TestTrue(TEXT("Lots balance after removing the main belt"), LotsBalance());
	Run(40);
	World.Belts.RemoveBelt(S.BeltA, &Returned);
	Run(10);
	TestTrue(TEXT("Lots balance after removing every belt"), LotsBalance());
	const int32 Mid = World.Belts.AddJunction();
	TestTrue(TEXT("The input takes a new belt once its old one is gone"), World.Belts.AddBelt(S.BeltIn, Mid, LotsPerMinute(60.0), 2.0) >= 0);
	TestTrue(TEXT("...and the line can be rebuilt"), World.Belts.AddBelt(Mid, S.BeltOutA, LotsPerMinute(60.0), 2.0) >= 0);
	const int64 PoppedBefore = World.Belts.GetLotsPopped();
	Run(100);
	TestTrue(TEXT("Lots are delivered over the rebuilt line"), World.Belts.GetLotsPopped() > PoppedBefore);
	TestTrue(TEXT("Lots balance at the end"), LotsBalance());
	bool bReturnedOk = true;
	for (const FAALot& Lot : Returned)
	{
		bReturnedOk &= FMath::IsFinite(Lot.Quantity) && Lot.Quantity > 0.0 && HostileCompositionOk(Lot.Composition);
	}
	TestTrue(TEXT("The lots handed back are whole"), bReturnedOk);
	TestTrue(FString::Printf(TEXT("Everything stayed finite throughout (%s)"), *Why), bFinite);

	// The removals survive a save and load.
	TArray<uint8> Saved;
	TestTrue(TEXT("The world saves after the removals"), World.Save(Saved));
	FAASimWorld Loaded;
	FString Error;
	TestTrue(FString::Printf(TEXT("...and loads again (%s)"), *Error), Loaded.Load(Saved, Error));
	TestEqual(TEXT("...into the same state"), Loaded.ComputeStateHash(), World.ComputeStateHash());
	return true;
}

/** Damaged, cut and random JSON text never crashes a loader; a refused text leaves an empty table with a reason. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileJsonTest, "AASim.Hostile.JsonText", AASimTests::Flags)
bool FAAHostileJsonTest::RunTest(const FString& Parameters)
{
	int32 Tried = 0;
	int32 NoReason = 0;          // refused without saying why
	int32 NotEmptied = 0;        // refused but the table still holds entries
	int32 WronglyParsed = 0;     // text that cannot be JSON was parsed
	int32 LoadedUnparsable = 0;  // a table loaded from text the parser refused
	int32 BadValues = 0;         // a table loaded with unusable numbers, or a heat world built on it went non-finite
	int32 TablesLoaded = 0;
	FString FirstProblem;
	const auto Problem = [&FirstProblem](int32& Counter, const TCHAR* What, const FString& Text)
	{
		++Counter;
		if (FirstProblem.IsEmpty())
		{
			FirstProblem = FString::Printf(TEXT("%s: %s"), What, *Text.Left(120));
		}
	};
	const auto TryText = [&](const FString& Text, bool bCannotBeJson)
	{
		++Tried;
		FAAJsonValue Value;
		FString Error;
		const bool bParsed = FAAJsonValue::Parse(Text, Value, Error);
		if (!bParsed && Error.IsEmpty())
		{
			Problem(NoReason, TEXT("parse refused without a reason"), Text);
		}
		if (bParsed && bCannotBeJson)
		{
			Problem(WronglyParsed, TEXT("parsed text that is not JSON"), Text);
		}

		FAAMaterialTable Materials;
		Error.Reset();
		if (Materials.LoadFromJsonString(Text, Error))
		{
			++TablesLoaded;
			bool bGood = bParsed && Materials.Num() > 0 && Materials.Num() <= FAAMaterialTable::MaxMaterials;
			for (int32 Index = 0; Index < Materials.Num(); ++Index)
			{
				const FAAMaterial& M = Materials[Index];
				bGood &= FMath::IsFinite(M.Density) && M.Density > 0.0f && FMath::IsFinite(M.SpecificHeat) && M.SpecificHeat > 0.0f &&
					FMath::IsFinite(M.Conductivity) && M.Conductivity >= 0.0f;
			}
			FAAHeatWorld Heat;
			if (bGood && Heat.Init(Materials, TestParams(1.0f)))
			{
				Heat.SetTemperature(HostileBox(0, 0, 0, 2, 2, 2), 400.0f);
				Heat.SetMaterial(HostileBox(1, 1, 1, 3, 3, 3), Materials.Num() - 1);
				const float Dt = static_cast<float>(FMath::Min(0.1, Heat.GetMaxStableDt()));
				if (Heat.CanStep(Dt))
				{
					Heat.Step(Dt);
				}
				bGood &= FMath::IsFinite(Heat.GetTotalEnergy()) && FMath::IsFinite(Heat.GetMeanTemperature(HostileBox(0, 0, 0, 16, 16, 16)));
			}
			else
			{
				bGood = false;
			}
			if (!bGood)
			{
				Problem(BadValues, TEXT("materials loaded but are unusable"), Text);
			}
			LoadedUnparsable += bParsed ? 0 : 1;
		}
		else
		{
			NoReason += Error.IsEmpty() ? 1 : 0;
			NotEmptied += Materials.Num() != 0 ? 1 : 0;
		}

		FAAFluidTable Fluids;
		Error.Reset();
		if (Fluids.LoadFromJsonString(Text, Error))
		{
			++TablesLoaded;
			bool bGood = bParsed && Fluids.Num() > 0;
			for (int32 Index = 0; Index < Fluids.Num(); ++Index)
			{
				bGood &= FMath::IsFinite(Fluids[Index].Density) && Fluids[Index].Density > 0.0 &&
					FMath::IsFinite(Fluids[Index].SpecificHeat) && Fluids[Index].SpecificHeat > 0.0;
			}
			if (!bGood)
			{
				Problem(BadValues, TEXT("fluids loaded but are unusable"), Text);
			}
			LoadedUnparsable += bParsed ? 0 : 1;
		}
		else
		{
			NoReason += Error.IsEmpty() ? 1 : 0;
			NotEmptied += Fluids.Num() != 0 ? 1 : 0;
		}

		FAAComponentTable Components;
		Error.Reset();
		if (Components.LoadFromJsonString(Text, Error))
		{
			++TablesLoaded;
			bool bGood = bParsed && Components.Num() > 0;
			for (const FAAGradeBand& Band : Components.GetGradeBands())
			{
				bGood &= FMath::IsFinite(Band.MinFraction) && Band.MinFraction >= 0.0 && Band.MinFraction <= 1.0;
			}
			bGood &= Components.FindGradeBand(HostileNaN) >= -1 && Components.FindGradeBand(-HostileInf) >= -1 && Components.FindGradeBand(HostileInf) >= -1;
			if (!bGood)
			{
				Problem(BadValues, TEXT("components loaded but are unusable"), Text);
			}
			LoadedUnparsable += bParsed ? 0 : 1;
		}
		else
		{
			NoReason += Error.IsEmpty() ? 1 : 0;
			NotEmptied += Components.Num() != 0 ? 1 : 0;
		}
	};

	// Things that are not JSON.
	const TCHAR* NotJson[] = {
		TEXT(""), TEXT(" "), TEXT("\n\t\r "), TEXT("{"), TEXT("}"), TEXT("["), TEXT("]"), TEXT("{\"a\":"), TEXT("{\"a\"}"), TEXT("{\"a\":1,}"),
		TEXT("{,}"), TEXT("[1,]"), TEXT("[,]"), TEXT("[1 2]"), TEXT("\"abc"), TEXT("\"\\"), TEXT("\"\\u12"), TEXT("\"\\uZZZZ\""), TEXT("\"\\q\""),
		TEXT("nul"), TEXT("tru"), TEXT("-"), TEXT("+"), TEXT("."), TEXT("e"), TEXT("1e999"), TEXT("-1e999"), TEXT("1 2"), TEXT("{\"a\":1}x"),
		TEXT("{\"a\":1}{"), TEXT("{a:1}"), TEXT("{1:1}"), TEXT("{\"a\" 1}"), TEXT("[\"a\":1]"), TEXT(":"), TEXT(","), TEXT("\\"), TEXT("'a'") };
	for (const TCHAR* Text : NotJson)
	{
		TryText(Text, true);
	}
	// Nested far too deeply, a huge number, a long string. The reader takes 33 levels (0..32), so 34 is the first too deep.
	for (const int32 Depth : { 34, 100, 5000, 200000 })
	{
		FString Deep;
		Deep.Reserve(Depth * 6);
		for (int32 Index = 0; Index < Depth; ++Index)
		{
			Deep += (Index % 2 == 0) ? TEXT("[") : TEXT("{\"a\":");
		}
		TryText(Deep, true);
		TryText(FString::ChrN(Depth, TEXT('[')) + FString::ChrN(Depth, TEXT(']')), true);
	}
	TryText(FString::ChrN(100000, TEXT('9')), true);
	TryText(FString::ChrN(100000, TEXT('-')), true);
	TryText(TEXT("\"") + FString::ChrN(100000, TEXT('x')), true);
	TryText(TEXT("\"\\u0000\\u0001\\uFFFF\\uD800\""), false);

	// JSON of the wrong shape, and data files with unusable numbers.
	const TCHAR* WrongShape[] = {
		TEXT("null"), TEXT("true"), TEXT("0"), TEXT("-0.0e-0"), TEXT("\"materials\""), TEXT("[]"), TEXT("{}"), TEXT("[[[[]]]]"),
		TEXT("{\"materials\":null}"), TEXT("{\"materials\":{}}"), TEXT("{\"materials\":[]}"), TEXT("{\"materials\":[1,null,\"x\",[],{}]}"),
		TEXT("{\"fluids\":[1,null,\"x\",[],{}]}"), TEXT("{\"fluids\":{}}"), TEXT("{\"fluids\":[]}"),
		TEXT("{\"components\":[1]}"), TEXT("{\"components\":[{\"name\":\"\"}]}"), TEXT("{\"components\":[{\"name\":\"iron\"}]}"),
		TEXT("{\"components\":[{\"name\":\"trace\"},{\"name\":\"trace\"}]}"),
		TEXT("{\"components\":[{\"name\":\"trace\"}],\"gradeBands\":7}"),
		TEXT("{\"components\":[{\"name\":\"trace\"}],\"gradeBands\":{\"a\":{\"name\":\"x\",\"minFraction\":0.5}}}"),
		TEXT("{\"components\":[{\"name\":\"trace\"}],\"gradeBands\":[{\"name\":\"x\",\"minFraction\":2}]}"),
		TEXT("{\"components\":[{\"name\":\"trace\"}],\"gradeBands\":[{\"name\":\"x\",\"minFraction\":-1e-300}]}"),
		TEXT("{\"scale\":7,\"materials\":[{\"name\":\"a\",\"density\":1,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true}]}"),
		TEXT("{\"scale\":{\"conductivity\":0},\"materials\":[{\"name\":\"a\",\"density\":1,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true}]}"),
		TEXT("{\"scale\":{\"specificHeat\":-1},\"materials\":[{\"name\":\"a\",\"density\":1,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true}]}"),
		TEXT("{\"scale\":{\"specificHeat\":1e308,\"conductivity\":1e308},\"materials\":[{\"name\":\"a\",\"density\":1,\"specificHeat\":1e308,\"conductivity\":1e308,\"isSolid\":true}]}"),
		TEXT("{\"scale\":{\"specificHeat\":1e-308,\"conductivity\":1e-308},\"materials\":[{\"name\":\"a\",\"density\":1,\"specificHeat\":1e-308,\"conductivity\":1e-308,\"isSolid\":true}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":0,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":-5,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":1e300,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":1e-300,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":1,\"specificHeat\":1,\"conductivity\":-1,\"isSolid\":true}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":\"1\",\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":1,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":1}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":1,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true},{\"name\":\"a\",\"density\":1,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":true}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":3e38,\"specificHeat\":3e38,\"conductivity\":0,\"isSolid\":false}]}"),
		TEXT("{\"materials\":[{\"name\":\"a\",\"density\":1e-38,\"specificHeat\":1e-38,\"conductivity\":3e38,\"isSolid\":false}]}") };
	for (const TCHAR* Text : WrongShape)
	{
		TryText(Text, false);
	}
	{
		// More materials than the table holds.
		FString Many = TEXT("{\"materials\":[");
		for (int32 Index = 0; Index < FAAMaterialTable::MaxMaterials + 1; ++Index)
		{
			Many += FString::Printf(TEXT("%s{\"name\":\"m%d\",\"density\":1,\"specificHeat\":1,\"conductivity\":1,\"isSolid\":false}"), Index > 0 ? TEXT(",") : TEXT(""), Index);
		}
		Many += TEXT("]}");
		FAAMaterialTable Table;
		FString Error;
		TestFalse(TEXT("A file with more materials than the table holds is refused"), Table.LoadFromJsonString(Many, Error));
		TestEqual(TEXT("...and leaves the table empty"), Table.Num(), 0);
	}

	// The real data files: cut short at many lengths, damaged in one place, and random text.
	FRandomStream Random(20261219);
	const TCHAR Alphabet[] = TEXT("\"\\{}[],:-+.eE019 \ntfalsrun\x01\x7f");
	const int32 AlphabetLen = UE_ARRAY_COUNT(Alphabet) - 1;
	for (const TCHAR* FileName : { TEXT("materials.json"), TEXT("fluids.json"), TEXT("components.json") })
	{
		FString Original;
		if (!FFileHelper::LoadFileToString(Original, *FPaths::Combine(AASim::GetDataDir(), FileName)) || Original.Len() < 10)
		{
			AddError(FString::Printf(TEXT("cannot read Data/%s"), FileName));
			continue;
		}
		int32 LastBrace = INDEX_NONE;
		Original.FindLastChar(TEXT('}'), LastBrace);
		const int32 Stride = FMath::Max(1, Original.Len() / 300);
		for (int32 Length = 0, Count = 0; Length < Original.Len() && Count < 400; Length += Stride, ++Count)
		{
			TryText(Original.Left(Length), Length <= LastBrace);
		}
		for (int32 Index = 0; Index < 300; ++Index)
		{
			FString Damaged = Original;
			const int32 Changes = 1 + Random.RandHelper(2);
			for (int32 Change = 0; Change < Changes; ++Change)
			{
				Damaged[Random.RandHelper(Damaged.Len())] = Alphabet[Random.RandHelper(AlphabetLen)];
			}
			TryText(Damaged, false);
		}
	}
	for (int32 Index = 0; Index < 400; ++Index)
	{
		FString Noise;
		const int32 Length = Random.RandHelper(200);
		for (int32 Char = 0; Char < Length; ++Char)
		{
			Noise.AppendChar(Alphabet[Random.RandHelper(AlphabetLen)]);
		}
		TryText(Noise, false);
	}

	AddInfo(FString::Printf(TEXT("%d hostile JSON texts; %d table loads succeeded"), Tried, TablesLoaded));
	TestEqual(FString::Printf(TEXT("Text that cannot be JSON is never parsed (%s)"), *FirstProblem), WronglyParsed, 0);
	TestEqual(FString::Printf(TEXT("No table loads from text the parser refuses (%s)"), *FirstProblem), LoadedUnparsable, 0);
	TestEqual(FString::Printf(TEXT("Every refusal gives a reason (%s)"), *FirstProblem), NoReason, 0);
	TestEqual(TEXT("Every refused load leaves its table empty"), NotEmptied, 0);
	TestEqual(FString::Printf(TEXT("Every table that loads is usable (%s)"), *FirstProblem), BadValues, 0);
	TestTrue(TEXT("Some damaged files still loaded, so the checks on loaded tables ran"), TablesLoaded > 0);
	return true;
}

/** A save cut at any length is refused, both as it is and with its length and checksum made right again. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileSaveTruncationTest, "AASim.Hostile.SaveTruncatedAtEveryLength", AASimTests::Flags)
bool FAAHostileSaveTruncationTest::RunTest(const FString& Parameters)
{
	HostileExpectEngineLoadErrors(*this);
	int32 Tried = 0;
	int32 NotRefused = 0;
	int32 FirstBad = -1;
	for (const bool bWithHeat : { false, true })
	{
		FAASimWorld Source;
		FHostileScene S;
		if (!HostileBuildScene(*this, Source, S, bWithHeat))
		{
			return false;
		}
		for (int32 Tick = 0; Tick < 40; ++Tick)
		{
			HostileDrive(Source, S, Tick);
		}
		TArray<uint8> Good;
		TestTrue(TEXT("Save succeeds"), Source.Save(Good));
		if (Good.Num() < HostileHeaderBytes + HostileTrailerBytes + 64)
		{
			AddError(TEXT("the save is implausibly small"));
			return false;
		}
		FString Why;
		TestEqual(TEXT("The untouched save loads"), HostileLoadOutcome(Good, Why), 2);

		// Cut as it is: every length near both ends, and a capped sample in between.
		const int32 Stride = FMath::Max(1, Good.Num() / 1200);
		for (int32 Length = 0, Count = 0; Length < Good.Num() && Count < 3000; ++Count)
		{
			const TArray<uint8> Bytes(Good.GetData(), Length);
			++Tried;
			if (HostileLoadOutcome(Bytes, Why) != 0)
			{
				++NotRefused;
				FirstBad = FirstBad < 0 ? Length : FirstBad;
			}
			const bool bDense = Length < 96 || Length >= Good.Num() - 96;
			Length = bDense ? Length + 1 : FMath::Min(Length + Stride, Good.Num() - 96);
		}

		// Cut in the body, then given a correct length and checksum: only the checks behind the checksum are left.
		const int32 BodyBytes = Good.Num() - HostileHeaderBytes - HostileTrailerBytes;
		const int32 BodyStride = FMath::Max(1, BodyBytes / (bWithHeat ? 400 : 3000));
		for (int32 Length = 0, Count = 0; Length < BodyBytes && Count < 3500; Length += BodyStride, ++Count)
		{
			TArray<uint8> Bytes(Good.GetData(), HostileHeaderBytes + Length);
			Bytes.AddZeroed(HostileTrailerBytes);
			HostileReseal(Bytes);
			++Tried;
			if (HostileLoadOutcome(Bytes, Why) != 0)
			{
				++NotRefused;
				FirstBad = FirstBad < 0 ? -Length : FirstBad;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d cut saves tried"), Tried));
	TestEqual(FString::Printf(TEXT("Every cut save is refused cleanly (first that was not: length %d; negative = body length, resealed)"), FirstBad), NotRefused, 0);
	return true;
}

/** One flipped bit anywhere in a save is refused (the checksum sees every byte), as are hostile headers. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileSaveByteFlipTest, "AASim.Hostile.SaveByteFlips", AASimTests::Flags)
bool FAAHostileSaveByteFlipTest::RunTest(const FString& Parameters)
{
	HostileExpectEngineLoadErrors(*this);
	FAASimWorld Source;
	FHostileScene S;
	if (!HostileBuildScene(*this, Source, S, true))
	{
		return false;
	}
	for (int32 Tick = 0; Tick < 40; ++Tick)
	{
		HostileDrive(Source, S, Tick);
	}
	TArray<uint8> Good;
	TestTrue(TEXT("Save succeeds"), Source.Save(Good));
	if (Good.Num() < 200)
	{
		AddError(TEXT("the save is implausibly small"));
		return false;
	}

	FRandomStream Random(20261219);
	FString Why;
	int32 Tried = 0;
	int32 NotRefused = 0;
	int32 FirstBad = -1;
	const int32 Stride = FMath::Max(1, Good.Num() / 1500);
	for (int32 Offset = 0, Count = 0; Offset < Good.Num() && Count < 2500; ++Count)
	{
		TArray<uint8> Bytes = Good;
		Bytes[Offset] ^= static_cast<uint8>(1 << Random.RandHelper(8));
		++Tried;
		if (HostileLoadOutcome(Bytes, Why) != 0)
		{
			++NotRefused;
			FirstBad = FirstBad < 0 ? Offset : FirstBad;
		}
		const bool bDense = Offset < 64 || Offset >= Good.Num() - 64;
		Offset = bDense ? Offset + 1 : FMath::Min(Offset + 1 + Random.RandHelper(2 * Stride), Good.Num() - 64);
	}
	// A whole byte replaced, and runs of bytes zeroed or set.
	for (int32 Index = 0; Index < 500; ++Index)
	{
		TArray<uint8> Bytes = Good;
		const int32 Offset = Random.RandHelper(Bytes.Num());
		const int32 Run = FMath::Min(1 + Random.RandHelper(64), Bytes.Num() - Offset);
		const uint8 Fill = (Index % 3 == 0) ? 0x00 : (Index % 3 == 1) ? 0xFF : static_cast<uint8>(Random.RandHelper(256));
		bool bChanged = false;
		for (int32 Byte = 0; Byte < Run; ++Byte)
		{
			bChanged |= Bytes[Offset + Byte] != Fill;
			Bytes[Offset + Byte] = Fill;
		}
		if (bChanged)
		{
			++Tried;
			if (HostileLoadOutcome(Bytes, Why) != 0)
			{
				++NotRefused;
				FirstBad = FirstBad < 0 ? Offset : FirstBad;
			}
		}
	}
	// Hostile body lengths in the header, alone and with matching trailing bytes missing.
	for (const uint64 Length : { 0ull, 1ull, 8ull, static_cast<uint64>(Good.Num()), static_cast<uint64>(MAX_int32), static_cast<uint64>(MAX_int32) + 1ull,
		0xFFFFFFFFull, 1ull << 40, 0x7FFFFFFFFFFFFFFFull, 0xFFFFFFFFFFFFFFFFull, 0xFFFFFFFFFFFFFFE8ull, 0xFFFFFFFFFFFFFFE8ull + static_cast<uint64>(Good.Num()) })
	{
		for (const int32 Keep : { Good.Num(), HostileHeaderBytes, HostileHeaderBytes + 8, 24 + 1 })
		{
			TArray<uint8> Bytes(Good.GetData(), Keep);
			FMemory::Memcpy(Bytes.GetData() + 8, &Length, sizeof(uint64));
			if (Bytes != Good)
			{
				++Tried;
				if (HostileLoadOutcome(Bytes, Why) != 0)
				{
					++NotRefused;
					FirstBad = FirstBad < 0 ? 8 : FirstBad;
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d damaged saves of %d bytes tried"), Tried, Good.Num()));
	TestEqual(FString::Printf(TEXT("Every damaged save is refused cleanly (first that was not: byte %d)"), FirstBad), NotRefused, 0);
	return true;
}

/**
 * Seeded random bytes as a save: bare, behind a good tag and version, as a body behind a correct length
 * and checksum, and as the tail of a real save's body (so the reader is deep in the structure when the
 * noise starts). Each is refused cleanly, or loads into a world that steps with finite values.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileSaveRandomBytesTest, "AASim.Hostile.SaveRandomBytes", AASimTests::Flags)
bool FAAHostileSaveRandomBytesTest::RunTest(const FString& Parameters)
{
	HostileExpectEngineLoadErrors(*this);
	FAASimWorld Source;
	FHostileScene S;
	if (!HostileBuildScene(*this, Source, S, false))
	{
		return false;
	}
	for (int32 Tick = 0; Tick < 40; ++Tick)
	{
		HostileDrive(Source, S, Tick);
	}
	TArray<uint8> Good;
	TestTrue(TEXT("Save succeeds"), Source.Save(Good));
	const int32 BodyBytes = Good.Num() - HostileHeaderBytes - HostileTrailerBytes;
	if (BodyBytes < 64)
	{
		AddError(TEXT("the save is implausibly small"));
		return false;
	}

	FRandomStream Random(20261219);
	int32 Outcomes[4] = { 0, 0, 0, 0 };
	FString Why;
	FString FirstWhy;
	int32 FirstBad = -1;
	for (int32 Index = 0; Index < 4000; ++Index)
	{
		TArray<uint8> Bytes;
		const int32 Kind = Index % 4;
		if (Kind == 3)
		{
			Bytes.Append(Good.GetData(), HostileHeaderBytes + Random.RandHelper(BodyBytes));
		}
		else if (Kind != 0)
		{
			Bytes.Append(Good.GetData(), HostileHeaderBytes);
		}
		const int32 Noise = Random.RandHelper(Kind == 3 ? 300 : 700);
		for (int32 Byte = 0; Byte < Noise; ++Byte)
		{
			// Half the noise is small numbers, which get further into a reader than uniform bytes do.
			Bytes.Add(static_cast<uint8>(Random.RandHelper(2) == 0 ? Random.RandHelper(256) : Random.RandHelper(4)));
		}
		if (Kind >= 2)
		{
			Bytes.AddZeroed(HostileTrailerBytes);
			HostileReseal(Bytes);
		}
		const int32 Outcome = HostileLoadOutcome(Bytes, Why);
		++Outcomes[Outcome];
		if ((Outcome == 1 || Outcome == 3) && FirstBad < 0)
		{
			FirstBad = Index;
			FirstWhy = Why;
		}
	}
	AddInfo(FString::Printf(TEXT("random saves: %d refused, %d loaded and finite"), Outcomes[0], Outcomes[2]));
	TestEqual(FString::Printf(TEXT("Every refusal gave a reason and left an empty world (first that did not: #%d)"), FirstBad), Outcomes[1], 0);
	TestEqual(FString::Printf(TEXT("Every random save that loaded stepped with finite values (first that did not: #%d, %s)"), FirstBad, *FirstWhy), Outcomes[3], 0);
	return true;
}

/** A lot belt that runs in a circle, with and without a way in. Expected safe, but not read closely: see the report. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileBeltLoopTest, "AASim.Hostile.BeltLoop", AASimTests::Flags)
bool FAAHostileBeltLoopTest::RunTest(const FString& Parameters)
{
	FAABeltSystem Belts;
	Belts.Init(1.0);
	// A closed ring of three junctions with nothing going in or out.
	const int32 A = Belts.AddJunction();
	const int32 B = Belts.AddJunction();
	const int32 C = Belts.AddJunction();
	Belts.AddBelt(A, B, LotsPerMinute(60.0), 2.0);
	Belts.AddBelt(B, C, LotsPerMinute(60.0), 2.0);
	Belts.AddBelt(C, A, LotsPerMinute(60.0), 2.0);
	// A ring fed by an input through a merger, with a splitter leading out of it.
	const int32 In = Belts.AddInput(2);
	const int32 Merger = Belts.AddMerger();
	const int32 Splitter = Belts.AddSplitter();
	const int32 Out = Belts.AddOutput(2);
	Belts.AddBelt(In, Merger, LotsPerMinute(120.0), 2.0);
	Belts.AddBelt(Merger, Splitter, LotsPerMinute(120.0), 3.0);
	Belts.AddBelt(Splitter, Out, LotsPerMinute(60.0), 2.0);
	Belts.AddBelt(Splitter, Merger, LotsPerMinute(60.0), 3.0);  // back round
	FAALot Lot;
	Lot.Quantity = 1.0;
	Lot.Composition = FAAComposition::MakePure(1);
	FAALot Taken;
	for (int32 Tick = 0; Tick < 600; ++Tick)
	{
		Belts.PushInput(In, Lot);
		if (Tick < 300 || Tick > 450)  // the output is left full for a while, so the ring fills up
		{
			Belts.PopOutput(Out, Taken);
		}
		Belts.Step(0.1f);
	}
	TestTrue(TEXT("Lots got round and out"), Belts.GetLotsPopped() > 10);
	TestEqual(TEXT("No lot was lost or made in the ring"), Belts.GetLotsPushed(), Belts.GetLotsPopped() + Belts.CountLotsHeld());
	TestTrue(TEXT("Totals are finite"), FMath::IsFinite(Belts.GetQuantityHeld()) && FMath::IsFinite(Belts.GetQuantityPopped()));
	return true;
}

/**
 * A dt far too long, where the heat world is not there to refuse it. A step of more than
 * AALimits::MaxStepSeconds is refused by the world and by each part; the longest one allowed goes
 * straight to the fluid networks, the radiators and the belts, and everything stays finite.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileHugeDtTest, "AASim.Hostile.HugeDtWithoutHeat", AASimTests::Flags)
bool FAAHostileHugeDtTest::RunTest(const FString& Parameters)
{
	for (const float Dt : { AALimits::MaxStepSeconds, 1.0e6f, 1.0e30f, HostileMaxf })
	{
		FAASimWorld World;
		FHostileScene S;
		if (!HostileBuildScene(*this, World, S, false))
		{
			return false;
		}
		for (int32 Tick = 0; Tick < 20; ++Tick)
		{
			HostileDrive(World, S, Tick);
		}
		FString Why;
		const bool bAllowed = Dt <= AALimits::MaxStepSeconds;
		const uint64 HashBefore = World.ComputeStateHash();
		TestEqual(FString::Printf(TEXT("dt %g: the step is %s"), Dt, bAllowed ? TEXT("taken") : TEXT("refused")), World.Step(Dt), bAllowed);
		if (!bAllowed)
		{
			World.Fluids.Step(Dt);
			World.Belts.Step(Dt);
			World.Heat.Step(Dt);
			TestTrue(FString::Printf(TEXT("dt %g: refused by the world and by each part: nothing changed"), Dt), World.ComputeStateHash() == HashBefore);
		}
		TestTrue(FString::Printf(TEXT("dt %g: finite after the long step (%s)"), Dt, *Why), HostileWorldOk(World, Why));
		World.Step(Dt);
		for (int32 Tick = 20; Tick < 40; ++Tick)
		{
			HostileDrive(World, S, Tick);
		}
		Why.Reset();
		TestTrue(FString::Printf(TEXT("dt %g: finite after going on (%s)"), Dt, *Why), HostileWorldOk(World, Why));
		const FAAFluidNode& Tank = World.Fluids.GetNode(S.Tank);
		TestTrue(FString::Printf(TEXT("dt %g: the tank holds between nothing and its capacity (%g of %g)"), Dt, Tank.Volume, Tank.Capacity),
			Tank.Volume >= 0.0 && Tank.Volume <= Tank.Capacity * (1.0 + 1.0e-9));
		TArray<uint8> Saved;
		FAASimWorld Loaded;
		FString Error;
		TestTrue(FString::Printf(TEXT("dt %g: the world still saves and loads (%s)"), Dt, *Error), World.Save(Saved) && Loaded.Load(Saved, Error));
	}
	return true;
}

// =================================================================================================
// Expected to fail an expectation, from reading the code (see the report for file:line). None of
// these is expected to crash.
// =================================================================================================

/**
 * Every 4-byte position of a save is overwritten with an extreme integer (which is also NaN or a huge
 * number when it lands in a float or double), and the save resealed. Each is refused cleanly or loads
 * into a world that steps with finite values. Run on a small all-structure save (every byte), and on
 * a save with a heat chunk, a machine and a heat exchanger (every byte of the settings, materials,
 * machines and everything after the cells; every 97th byte of the cells themselves).
 * Caps: one pass over the bytes (about 11,000 and 28,000 changed saves), and 8 and 30 seconds.
 */
namespace
{
	void HostileFieldSweep(FAutomationTestBase& Test, bool bWithHeat)
	{
		const TCHAR* Name = bWithHeat ? TEXT("with heat") : TEXT("structure only");
		HostileExpectEngineLoadErrors(Test);
		FAASimWorld Source;
		FHostileScene S;
		if (!HostileBuildScene(Test, Source, S, bWithHeat))
		{
			return;
		}
		for (int32 Tick = 0; Tick < 40; ++Tick)
		{
			HostileDrive(Source, S, Tick);
		}
		TArray<uint8> Good;
		Test.TestTrue(TEXT("Save succeeds"), Source.Save(Good));
		const int32 BodyBytes = Good.Num() - HostileHeaderBytes - HostileTrailerBytes;
		if (BodyBytes < 64)
		{
			Test.AddError(TEXT("the save is implausibly small"));
			return;
		}
	
		const int32 Values[] = { -1, MAX_int32, MIN_int32, 1 << 24, 1 << 20 };  // -1 is a NaN as a float and in the top half of a double
		// With heat the cells are most of the save: they are sampled, everything around them is swept whole.
		const int32 HeadBytes = 1024;
		const int32 TailBytes = 4096;
		const int32 CellStride = 97;
		const double TimeCap = bWithHeat ? 30.0 : 8.0;
		const double StartSeconds = FPlatformTime::Seconds();
		int32 Outcomes[4] = { 0, 0, 0, 0 };
		int32 Reported = 0;
		bool bInTime = true;
		int32 Tried = 0;
		for (int32 Offset = 0; Offset + 4 <= BodyBytes && bInTime; ++Offset)
		{
			if (bWithHeat && Offset >= HeadBytes && Offset < BodyBytes - TailBytes && Offset % CellStride != 0)
			{
				continue;
			}
			for (const int32 Value : Values)
			{
				TArray<uint8> Bytes = Good;
				FMemory::Memcpy(Bytes.GetData() + HostileHeaderBytes + Offset, &Value, sizeof(int32));
				if (Bytes == Good)
				{
					continue;
				}
				HostileReseal(Bytes);
				FString Why;
				const int32 Outcome = HostileLoadOutcome(Bytes, Why);
				++Outcomes[Outcome];
				++Tried;
				if ((Outcome == 1 || Outcome == 3) && Reported < 12)
				{
					++Reported;
					Test.AddInfo(FString::Printf(TEXT("%s: body offset %d set to %d: %s"), Name, Offset, Value, Outcome == 1 ? TEXT("refused, but not cleanly") : *Why));
				}
			}
			bInTime = FPlatformTime::Seconds() - StartSeconds < TimeCap;
		}
		Test.AddInfo(FString::Printf(TEXT("%s: save of %d bytes, %d changed saves: %d refused, %d loaded and finite, %d loaded and not finite"),
			Name, Good.Num(), Tried, Outcomes[0], Outcomes[2], Outcomes[3]));
		Test.TestTrue(FString::Printf(TEXT("%s: the sweep finished within its time cap"), Name), bInTime);
		Test.TestTrue(FString::Printf(TEXT("%s: the sweep tried many saves (%d)"), Name, Tried), Tried > 5000);
		Test.TestEqual(FString::Printf(TEXT("%s: every refusal gave a reason and left an empty world"), Name), Outcomes[1], 0);
		Test.TestEqual(FString::Printf(TEXT("%s: no damaged save loads into a world with NaN, infinity or a bad composition"), Name), Outcomes[3], 0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileSaveFieldSweepTest, "AASim.Hostile.SaveFieldSweep", AASimTests::Flags)
bool FAAHostileSaveFieldSweepTest::RunTest(const FString& Parameters)
{
	HostileFieldSweep(*this, false);
	HostileFieldSweep(*this, true);
	return true;
}


namespace
{
	/**
	 * A small world with what specs 003a and 004 added in it: walls, a machine with a cold band, a block
	 * of ice part melted, a process machine with lots in its buffers and the item, building and recipe
	 * tables, a store with a bloomery that works from it and a stove, the free places of a machine and a store that
	 * were removed, a belt of a tier with a path and hot lots on it, a water pipe frozen by a radiator, a
	 * heat-traced pipe, a tank that has boiled and one part frozen. All of it in one heat chunk.
	 */
	struct FHostileFirstHour
	{
		FAAMaterialTable Materials;
		FAAWallTable Walls;
		FAAFluidTable Fluids;
		FAAComponentTable Components;
		FAAItemTable Items;
		FAABuildingTable Buildings;
		FAARecipeTable Recipes;
		FAABeltTierTable Tiers;
		FAAMachineThresholds Thresholds;

		FAACellBox Ice;
		int32 ColdMachine = -1;
		int32 Crusher = -1;
		int32 Bloomery = -1;
		int32 Stove = -1;
		int32 Store = -1;
		int32 WaterSink = -1;
		int32 Exposed = -1;
		int32 Traced = -1;
		int32 Boiler = -1;
		int32 Slush = -1;
		int32 OilPipe = -1;
		int32 BeltIn = -1;
		int32 BeltOut = -1;
		int32 Belt = -1;
		int32 HotTier = -1;
		int32 Bloom = -1;
		FAALot Ore;

		bool Load(FAutomationTestBase& Test)
		{
			FString Error;
			if (!LoadFastMaterials(Materials, Error) || !LoadFastWalls(Walls, Error) || !LoadFastFluids(Fluids, Error) || !Components.LoadDefault(Error) ||
				!LoadFastItems(Items, Components, Error) || !LoadFastBuildings(Buildings, Error) || !LoadFastRecipes(Recipes, Components, Items, Buildings, Error) ||
				!Tiers.LoadDefault(Error) || !Thresholds.LoadDefault(Error))
			{
				Test.AddError(FString::Printf(TEXT("data did not load: %s"), *Error));
				return false;
			}
			return true;
		}

		/** A bloomery and a stove that work from a store, and the places of a press and of another store that are gone. */
		bool BuildWorkshop(FAASimWorld& World)
		{
			FAAProcessSystem& P = World.Processes;
			TArray<FAALot> Back;
			const int32 Gone = P.AddStore();
			Store = P.AddStore();
			const int32 Press = P.AddMachine(World.Heat, Buildings.Find(TEXT("press")), HostileBox(8, 4, 1, 10, 6, 4), Body(Materials));
			Bloomery = P.AddMachine(World.Heat, Buildings.Find(TEXT("shaft_furnace")), HostileBox(4, 8, 1, 6, 10, 4), Body(Materials));
			Stove = P.AddMachine(World.Heat, Buildings.Find(TEXT("stove")), HostileBox(8, 6, 1, 9, 7, 2), Body(Materials));
			const int32 Smelting = Recipes.Find(TEXT("iron_bloom"));
			bool bOk = Press >= 0 && P.RemoveMachine(World.Heat, Press, Back) && P.RemoveStore(Gone, Back) && Back.Num() == 0 && Smelting >= 0;
			bOk = bOk && P.LinkStore(Bloomery, Store) && P.LinkStore(Stove, Store) && P.SetRecipes(Bloomery, MakeArrayView(&Smelting, 1)) && P.SetHearthKelvin(Bloomery, 1573.15);
			for (int32 Input = 0; bOk && Input < Recipes[Smelting].Inputs.Num(); ++Input)
			{
				FAALot Goods = Items.MakeLot(Recipes[Smelting].Inputs[Input].Item, 10.0 * Recipes[Smelting].Inputs[Input].Amount);
				bOk = P.Put(Store, Goods) > 0.0;
			}
			for (const TCHAR* Fuel : { TEXT("timber"), TEXT("charcoal"), TEXT("coal") })
			{
				FAALot Goods = Items.MakeLot(Items.Find(Fuel), 100.0);
				bOk = bOk && P.Put(Store, Goods) > 0.0;
			}
			return bOk;
		}

		bool Build(FAutomationTestBase& Test, FAASimWorld& World)
		{
			FAAHeatWorld& Heat = World.Heat;
			Heat.Init(Materials, FAAHeatParams());
			Heat.EnsureChunks(HostileBox(0, 0, 0, 16, 16, 16));
			Heat.SetMaterial(HostileBox(0, 0, 0, 16, 16, 1), Materials.Find(TEXT("concrete")));
			const bool bWalls = Heat.SetWallTypes(Walls) && Heat.SetWallsAround(HostileBox(2, 2, 1, 11, 11, 5), Walls.Find(TEXT("brick"))) > 0;
			Ice = HostileBox(12, 12, 1, 14, 14, 3);
			Heat.SetMaterial(Ice, Materials.Find(TEXT("water")));
			Heat.SetTemperature(Ice, 272.0f);
			Heat.AddHeat(Ice, 1.2e7);  // to the melting point and part of the way through
			ColdMachine = Heat.AddMachine(HostileBox(8, 8, 1, 10, 10, 3), 3000.0f, Thresholds, Body(Materials));

			const bool bTables = World.Processes.Init(Components, Items, Buildings, Recipes);
			const FAACellBox CrusherBox = HostileBox(4, 4, 1, 6, 6, 3);
			const int32 Crushing = Recipes.Find(TEXT("crushed_ore"));
			Crusher = Crushing >= 0 ? World.Processes.AddMachine(Heat, Recipes[Crushing].Building, CrusherBox, Body(Materials)) : -1;
			World.Processes.SetRecipes(Crusher, MakeArrayView(&Crushing, 1));
			Heat.SetTemperature(CrusherBox, 293.15f);
			const bool bWorkshop = BuildWorkshop(World);

			FAAFluidSystem& F = World.Fluids;
			F.Init(Fluids);
			const int32 Water = Fluids.Find(TEXT("water"));
			const int32 Oil = Fluids.Find(TEXT("coolant_oil"));
			const int32 WaterSource = F.AddSource(Water, 0.0, 2.0, 10.0, 283.15);
			const int32 Join = F.AddJunction(Water, 0.0);
			WaterSink = F.AddSink(Water, 0.0, 0.6);
			F.AddPipe(WaterSource, Join, 2.0, 10.0, 0.05);
			Exposed = F.AddPipe(Join, WaterSink, 2.0, 20.0, 0.1);
			World.AddRadiator(Exposed, 400.0, 5.0);
			const int32 TracedSource = F.AddSource(Water, 0.0, 2.0, 10.0, 283.15);
			const int32 TracedSink = F.AddSink(Water, 0.0, 0.6);
			Traced = F.AddPipe(TracedSource, TracedSink, 2.0, 20.0, 0.1);
			World.AddRadiator(Traced, 20.0, 5.0);
			F.SetNodeEnabled(TracedSink, false);  // standing water: only the tracing keeps it from freezing
			const bool bTrace = F.SetSegmentHeatTrace(Traced, 3000.0, 278.15);
			Boiler = F.AddBuffer(Water, 0.0, 2.0, 1.0, 363.15);
			F.AddNodeHeat(Boiler, 1.0e6);
			Slush = F.AddBuffer(Water, 0.0, 2.0, 1.0, 275.15);
			F.AddNodeHeat(Slush, -1.0e6);
			const int32 OilA = F.AddJunction(Oil, 0.0);
			const int32 OilB = F.AddJunction(Oil, 2.0);
			F.AddPump(OilA, OilB, 30.0, 10.0);
			OilPipe = F.AddPipe(OilB, OilA, 60.0, 10.0);
			World.AddHeatExchanger(OilPipe, Ice, 150.0, 2.0);

			FAABeltSystem& Belts = World.Belts;
			Belts.Init(1.0);
			Belts.SetItemTable(Items);
			const bool bComponents = World.SetComponentTable(Components);
			BeltIn = Belts.AddInput(2);
			BeltOut = Belts.AddOutput(2);
			HotTier = Tiers.Find(TEXT("hot_belt"));
			Belt = HotTier >= 0 ? Belts.AddBelt(BeltIn, BeltOut, Tiers[HotTier], 8.0) : -1;
			const bool bPath = Belts.SetBeltPath(Belt, FIntVector(3, 13, 2), FIntVector(10, 13, 2));
			Bloom = Items.Find(TEXT("iron_bloom"));
			Ore = Items.MakeLot(Items.Find(TEXT("hematite_ore")), 400.0);
			return Test.TestTrue(TEXT("The first-hour world is built"), bWalls && bTables && bWorkshop && bComponents && bTrace && bPath && ColdMachine >= 0 && Crusher >= 0 &&
				Exposed >= 0 && Traced >= 0 && Boiler >= 0 && Slush >= 0 && OilPipe >= 0 && Belt >= 0 && Bloom >= 0);
		}

		/** One second of the outside world, then a step. */
		bool Drive(FAASimWorld& World, int32 Tick, float Dt = 1.0f)
		{
			if (Tick % 4 == 0)
			{
				World.Belts.PushInput(BeltIn, Items.MakeLot(Bloom, 1.0, 900.0));
			}
			World.Processes.OfferInput(Crusher, Ore);
			if (Tick == 5)
			{
				World.Fluids.SetNodeEnabled(WaterSink, false);  // the water stands in the exposed pipe and freezes
			}
			if (Tick % 3 == 0)
			{
				FAALot Taken;
				World.Belts.PopOutput(BeltOut, Taken);
			}
			return World.Step(Dt);
		}
	};
}

/**
 * The same sweep on a world with what spec 003a added in it (see FHostileFirstHour).
 * Every byte outside the heat cells and wall faces is overwritten (those are sampled, every 97th).
 * Caps: one pass over the bytes, three values each, and 150 seconds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileSaveFieldSweepFirstHourTest, "AASim.Hostile.SaveFieldSweepFirstHour", AASimTests::Flags)
bool FAAHostileSaveFieldSweepFirstHourTest::RunTest(const FString& Parameters)
{
	HostileExpectEngineLoadErrors(*this);
	FHostileFirstHour S;
	FAASimWorld Source;
	if (!S.Load(*this) || !S.Build(*this, Source))
	{
		return false;
	}
	FAAHeatWorld& Heat = Source.Heat;
	FAAFluidSystem& F = Source.Fluids;
	FAABeltSystem& Belts = Source.Belts;
	for (int32 Tick = 0; Tick < 40; ++Tick)
	{
		if (!S.Drive(Source, Tick))
		{
			AddError(TEXT("the first-hour world did not step"));
			return false;
		}
	}
	// The world has in it what the sweep is meant to cover.
	const FAAProcessMachine& Made = Source.Processes.GetMachine(S.Crusher);
	const FAAProcessMachine& Bloomery = Source.Processes.GetMachine(S.Bloomery);
	const FAAProcessMachine& Stove = Source.Processes.GetMachine(S.Stove);
	AddInfo(FString::Printf(TEXT("first-hour world after 40 s: %lld wall faces; ice %.0f %% melted; cold machine state %d speed %.2f; crusher %lld batches, progress %.2f; bloomery state %d at %.0f K, progress %.2f; stove %.1f kW; exposed pipe %.0f %% frozen at %.2f K; traced pipe %.2f K; %.4f m3 boiled off; slush tank %.0f %% frozen; belt holds %.1f, lots on it carry heat"),
		Heat.NumWallFaces(), 100.0 * Heat.GetMeltedFraction(FIntVector(12, 12, 1)), static_cast<int32>(Heat.GetMachine(S.ColdMachine).State), Heat.GetMachine(S.ColdMachine).Speed,
		Made.Batches, Made.Progress, static_cast<int32>(Bloomery.State), Source.Processes.GetHearthKelvin(S.Bloomery), Bloomery.Progress, Stove.FireWatts / 1000.0, 100.0 * F.GetSegment(S.Exposed).Frozen, F.GetSegment(S.Exposed).Temperature, F.GetSegment(S.Traced).Temperature,
		F.GetVolumeVented(), 100.0 * F.GetNode(S.Slush).Frozen, Belts.GetQuantityHeld()));
	TestTrue(TEXT("It has walls, ice part melted and a pipe part frozen"), Heat.NumWallFaces() > 0 && Heat.GetMeltedFraction(FIntVector(12, 12, 1)) > 0.0 &&
		Heat.GetMeltedFraction(FIntVector(12, 12, 1)) < 1.0 && F.GetSegment(S.Exposed).Frozen > 0.0);
	TestTrue(TEXT("It has a process machine at work with lots in its buffers"), (Made.Batches > 0 || Made.Progress > 0.0) && Source.Processes.GetMassInBuffers() > 0.0);
	TestTrue(TEXT("It has a bloomery with a batch in hand, a stove that burns, a store with goods, and free places"), Bloomery.Batch.Num() == 2 && Bloomery.Progress > 0.0 && Bloomery.State == EAAProcessState::Running &&
		Stove.FireWatts > 0.0 && Stove.Firebox.Num() > 0 && Source.Processes.GetMassInStores() > 100.0 && !Source.Processes.IsMachine(1) && Source.Processes.IsMachine(3) && !Source.Processes.IsStore(0));
	TestTrue(TEXT("It has steam vented, heat traced, a tank part frozen and lots on a belt"), F.GetVolumeVented() > 0.0 && F.GetEnergyTraced() > 0.0 &&
		F.GetNode(S.Slush).Frozen > 0.0 && F.GetNode(S.Slush).Frozen < 1.0 && Belts.GetQuantityHeld() > 0.0);

	TArray<uint8> Good;
	TestTrue(TEXT("Save succeeds"), Source.Save(Good));
	FString WhyGood;
	if (!TestEqual(FString::Printf(TEXT("The save as it is loads into a finite world (%s)"), *WhyGood), HostileLoadOutcome(Good, WhyGood), 2))
	{
		return false;
	}
	const int32 BodyBytes = Good.Num() - HostileHeaderBytes - HostileTrailerBytes;
	// The heat world follows three numbers of the world (24 bytes). Its cells and wall faces are
	// sampled; its settings, materials and wall types (the first 2 KB) and its machines (the last
	// 1 KB) are swept whole, as is everything after it.
	TArray<uint8> HeatAlone;
	{
		FMemoryWriter Writer(HeatAlone);
		Source.Heat.Serialize(Writer);
	}
	const int32 SampledFrom = 24 + 2048;
	const int32 SampledTo = 24 + HeatAlone.Num() - 1024;
	if (!TestTrue(TEXT("The heat world is where the sweep expects it"), HeatAlone.Num() > 8192 && SampledTo < BodyBytes &&
		FMemory::Memcmp(Good.GetData() + HostileHeaderBytes + 24, HeatAlone.GetData(), 64) == 0))
	{
		return false;
	}

	const int32 Values[] = { -1, MAX_int32, 1 << 24 };
	const int32 CellStride = 97;
	const double TimeCap = 150.0;
	const double StartSeconds = FPlatformTime::Seconds();
	int32 Outcomes[4] = { 0, 0, 0, 0 };
	int32 Reported = 0;
	bool bInTime = true;
	int32 Tried = 0;
	for (int32 Offset = 0; Offset + 4 <= BodyBytes && bInTime; ++Offset)
	{
		if (Offset >= SampledFrom && Offset < SampledTo && Offset % CellStride != 0)
		{
			continue;
		}
		for (const int32 Value : Values)
		{
			TArray<uint8> Bytes = Good;
			FMemory::Memcpy(Bytes.GetData() + HostileHeaderBytes + Offset, &Value, sizeof(int32));
			if (Bytes == Good)
			{
				continue;
			}
			HostileReseal(Bytes);
			FString Why;
			const int32 Outcome = HostileLoadOutcome(Bytes, Why);
			++Outcomes[Outcome];
			++Tried;
			if ((Outcome == 1 || Outcome == 3) && Reported < 20)
			{
				++Reported;
				AddInfo(FString::Printf(TEXT("first hour: body offset %d of %d set to %d: %s"), Offset, BodyBytes, Value, Outcome == 1 ? TEXT("refused, but not cleanly") : *Why));
			}
		}
		bInTime = FPlatformTime::Seconds() - StartSeconds < TimeCap;
	}
	AddInfo(FString::Printf(TEXT("first hour: save of %d bytes (heat world %d), %d changed saves in %.1f s: %d refused, %d loaded and finite, %d loaded and not finite"),
		Good.Num(), HeatAlone.Num(), Tried, FPlatformTime::Seconds() - StartSeconds, Outcomes[0], Outcomes[2], Outcomes[3]));
	TestTrue(TEXT("first hour: the sweep finished within its time cap"), bInTime);
	TestTrue(FString::Printf(TEXT("first hour: the sweep tried many saves (%d)"), Tried), Tried > 5000);
	TestEqual(TEXT("first hour: every refusal gave a reason and left an empty world"), Outcomes[1], 0);
	TestEqual(TEXT("first hour: no damaged save loads into a world with NaN, infinity or a bad composition"), Outcomes[3], 0);
	return true;
}

/**
 * Bad inputs to the calls specs 003a and 004 added, at random, on the first-hour world while it runs.
 *
 * Each seed builds the world and runs it for 60 ticks. Before every step, four calls picked at
 * random are made with arguments picked at random from a list of the worst there are: NaN,
 * infinities, negatives, zero, a denormal, 1e300, the largest double, indices that do not exist,
 * boxes that are empty or inside out, cells at the ends of the int32 range, lots with a bad
 * quantity, a bad energy or a hand-built composition. Whatever each call answers, afterwards every
 * number the world shows is finite and every composition is one that could have been made; and at
 * the end the world saves, loads, and the loaded copy hashes the same.
 * Caps: 300 seeds, 60 ticks and 4 calls each, and 60 seconds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileFirstHourBadInputsTest, "AASim.Hostile.FirstHourBadInputs", AASimTests::Flags)
bool FAAHostileFirstHourBadInputsTest::RunTest(const FString& Parameters)
{
	HostileExpectEngineLoadErrors(*this);
	FHostileFirstHour S;
	if (!S.Load(*this))
	{
		return false;
	}
	const double BadDoubles[] = { HostileNaN, HostileInf, -HostileInf, -1.0, 0.0, -0.0, 4.9e-324, 1.0e-310, 1.0e300, -1.0e300,
		std::numeric_limits<double>::max(), 1.0e15, 1.0e6, 1.0e7, 293.15, 1.0, 900.0, 0.5 };
	const int32 BadInts[] = { -1, 0, 1, 2, 3, 7, 99, 4096, MAX_int32, MIN_int32 };
	const FAACellBox BadBoxes[] = { FAACellBox(), HostileBox(3, 3, 3, 3, 9, 9), HostileBox(9, 9, 9, 3, 3, 3), HostileBox(1, 1, 1, 3, 3, 3), HostileBox(12, 12, 1, 14, 14, 3),
		HostileBox(-2, -2, -2, 2, 2, 2), HostileBox(14, 14, 14, 18, 18, 18), FAACellBox(FIntVector(MAX_int32 - 2, 0, 0), FIntVector(MAX_int32, 2, 2)),
		FAACellBox(FIntVector(MIN_int32, MIN_int32, MIN_int32), FIntVector(MAX_int32, MAX_int32, MAX_int32)) };
	const FIntVector BadCells[] = { FIntVector(5, 5, 5), FIntVector(12, 12, 1), FIntVector(0, 0, 0), FIntVector(-1, 5, 5), FIntVector(16, 5, 5), FIntVector(1000, 1000, 1000),
		FIntVector(MAX_int32, MAX_int32, MAX_int32), FIntVector(MIN_int32, 0, MAX_int32) };

	const int32 NumSeeds = 300;
	const double TimeCap = 60.0;
	const double StartSeconds = FPlatformTime::Seconds();
	int64 Calls = 0;
	int64 Refused = 0;
	int32 SeedsDone = 0;
	int32 Reported = 0;
	bool bAllOk = true;
	for (int32 Seed = 0; Seed < NumSeeds && FPlatformTime::Seconds() - StartSeconds < TimeCap; ++Seed)
	{
		FRandomStream Random(7001 + Seed);
		const auto D = [&]() { return BadDoubles[Random.RandRange(0, UE_ARRAY_COUNT(BadDoubles) - 1)]; };
		const auto I = [&]() { return BadInts[Random.RandRange(0, UE_ARRAY_COUNT(BadInts) - 1)]; };
		const auto B = [&]() { return BadBoxes[Random.RandRange(0, UE_ARRAY_COUNT(BadBoxes) - 1)]; };
		const auto C = [&]() { return BadCells[Random.RandRange(0, UE_ARRAY_COUNT(BadCells) - 1)]; };
		const auto Fl = [&]() { return static_cast<float>(D()); };
		const auto Lot = [&]()
		{
			// Half of them start as a lot the item table made, then one thing is spoiled (or nothing).
			FAALot Made = Random.RandRange(0, 1) == 0 ? S.Items.MakeLot(Random.RandRange(0, S.Items.Num() - 1), 1.0 + Random.RandRange(0, 40), 250.0 + 50.0 * Random.RandRange(0, 20)) : FAALot();
			switch (Random.RandRange(0, 5))
			{
			case 0: Made.Quantity = D(); break;
			case 1: Made.Energy = D(); break;
			case 2: Made.Item = I(); break;
			case 3: Made.Composition.Parts.Reset(); break;
			case 4:
			{
				FAACompositionPart Part;
				Part.Component = I();
				Part.Fraction = D();
				Made.Composition.Parts.Add(Part);
				break;
			}
			default: break;
			}
			return Made;
		};

		FAASimWorld World;
		if (!S.Build(*this, World))
		{
			return false;
		}
		FString Why;
		bool bSeedOk = true;
		int32 LastCall = -1;
		for (int32 Tick = 0; Tick < 60 && bSeedOk; ++Tick)
		{
			for (int32 Call = 0; Call < 4 && bSeedOk; ++Call)
			{
				LastCall = Random.RandRange(0, 28);
				FAAProcessSystem& P = World.Processes;
				const auto Machine = [&]() { return Random.RandRange(0, 2) == 0 ? I() : Random.RandRange(0, P.NumMachines() - 1); };
				const auto Store = [&]() { return Random.RandRange(0, 2) == 0 ? I() : Random.RandRange(0, P.NumStores() - 1); };
				TArray<FAALot> Back;
				double Answer = 0.0;   // what the call returned, where it returns a number: must be finite
				bool bTook = false;    // the call said it did something
				switch (LastCall)
				{
				case 0:
				{
					// Now and then the right item for the crusher, good or spoiled, so that some are taken.
					FAALot L = Lot();
					if (Random.RandRange(0, 2) == 0)
					{
						L = S.Items.MakeLot(S.Ore.Item, 5.0, 250.0 + 100.0 * Random.RandRange(0, 9));
						if (Random.RandRange(0, 2) == 0)
						{
							L.Energy = D();
						}
					}
					Answer = World.Processes.OfferInput(Random.RandRange(0, 1) == 0 ? S.Crusher : I(), L);
					bTook = Answer > 0.0;
					break;
				}
				case 1:
				{
					const FAALot L = World.Processes.TakeOutput(Random.RandRange(0, 1) == 0 ? S.Crusher : I(), Random.RandRange(0, 1) == 0 ? 0 : I(), D());
					Answer = L.Quantity + L.Energy;
					bTook = L.Quantity > 0.0;
					if (!AALots::IsValid(L, S.Components.Num()))
					{
						Answer = HostileNaN;  // what a machine hands out is a valid lot, or nothing
					}
					break;
				}
				case 2: bTook = World.Processes.AddMachine(World.Heat, I(), B(), I()) >= 0; break;
				case 3: Answer = World.Processes.GetInputRoom(I(), I()); break;
				case 4: bTook = World.Belts.PushInput(Random.RandRange(0, 1) == 0 ? S.BeltIn : I(), Lot()); break;
				case 5: { FAALot L = Lot(); Answer = World.Belts.PushInputUpTo(Random.RandRange(0, 1) == 0 ? S.BeltIn : I(), L); bTook = Answer > 0.0; break; }
				case 6:
				{
					FAABeltTier Tier = S.Tiers[S.HotTier];
					switch (Random.RandRange(0, 3))
					{
					case 0: Tier.CrossSection = D(); break;
					case 1: Tier.Speed = D(); break;
					case 2: Tier.MaxLotTemperature = D(); break;
					default: Tier.HeatUAPerMetre = D(); break;
					}
					const double Lengths[] = { 3.0, HostileNaN, HostileInf, -1.0, 0.0, 1.0e300 };
					bTook = World.Belts.AddBelt(I(), I(), Tier, Lengths[Random.RandRange(0, UE_ARRAY_COUNT(Lengths) - 1)]) >= 0;
					break;
				}
				case 7: bTook = World.Belts.SetBeltPath(Random.RandRange(0, 1) == 0 ? S.Belt : I(), C(), C()); break;
				case 8: bTook = World.Belts.BeltTakes(Random.RandRange(0, 1) == 0 ? S.Belt : I(), Lot()); break;
				case 9: bTook = World.Heat.SetWalls(B(), static_cast<EAAAxis>(Random.RandRange(-1, 4)), I()) > 0; break;
				case 10: bTook = World.Heat.ClearWalls(B(), static_cast<EAAAxis>(Random.RandRange(-1, 4))) > 0; break;
				case 11: bTook = World.Heat.SetWallsAround(B(), I()) > 0; break;
				case 12:
				{
					FAAMachineThresholds T = S.Thresholds;
					switch (Random.RandRange(0, 5))
					{
					case 0: T.TWarn = Fl(); break;
					case 1: T.TTrip = Fl(); break;
					case 2: T.TReset = Fl(); break;
					case 3: T.TCold = Fl(); break;
					case 4: T.TFreeze = Fl(); break;
					default: T.FreezeResetMargin = Fl(); break;
					}
					bTook = World.Heat.AddMachine(B(), Fl(), T, I()) >= 0;
					break;
				}
				case 13: bTook = World.Heat.SetMachineColdBand(I(), Fl(), Fl(), Fl()); break;
				case 14: Answer = World.Heat.AddMachineHeat(I(), D()); bTook = Answer != 0.0; break;
				case 15:
				{
					double BodyEnergy = D();
					const bool bEnergyWasUsable = FMath::IsFinite(BodyEnergy) && BodyEnergy >= 0.0;
					Answer = World.Heat.ExchangeWithCell(C(), D(), BodyEnergy, D(), D());
					bTook = Answer != 0.0;
					if (bEnergyWasUsable && !(FMath::IsFinite(BodyEnergy) && BodyEnergy >= 0.0))
					{
						Answer = HostileNaN;  // a body that held a real amount of heat must still hold one
					}
					break;
				}
				case 16: Answer = World.Fluids.AddNodeHeat(Random.RandRange(0, 2) == 0 ? I() : Random.RandRange(0, World.Fluids.NumNodes() - 1), D()); bTook = Answer != 0.0; break;
				case 17: bTook = World.Fluids.SetSegmentHeatTrace(Random.RandRange(0, 2) == 0 ? I() : Random.RandRange(0, World.Fluids.NumSegments() - 1), D(), D()); break;
				case 18:
				{
					const FAALot L = S.Items.MakeLot(I(), D(), D());
					Answer = L.Quantity + L.Energy + S.Items.TemperatureOf(L) + S.Items.HeatCapacityOf(L) + S.Items.VolumeOf(L) + S.Items.MassOf(L);
					if (!AALots::IsValid(L, S.Components.Num()))
					{
						Answer = HostileNaN;  // the item table only ever makes a valid lot (an empty one if it refuses)
					}
					break;
				}
				case 19: Answer = World.Heat.GetMeltedFraction(C()) + World.Heat.GetFaceConductance(C(), static_cast<EAAAxis>(Random.RandRange(0, 2))); break;
				case 20:
				{
					FAALot L = Lot();
					const bool bWasValid = AALots::IsValid(L, S.Components.Num());
					S.Items.SetTemperature(L, D());
					Answer = (bWasValid && !AALots::IsValid(L, S.Components.Num())) ? HostileNaN : 0.0;  // a valid lot stays one
					break;
				}
				case 21: { FAALot L = Lot(); Answer = P.Put(Store(), L); bTook = Answer > 0.0; break; }
				case 22: Back.Add(P.Take(Store(), Random.RandRange(0, 1) == 0 ? I() : Random.RandRange(0, S.Items.Num() - 1), D())); bTook = Back.Last().Quantity > 0.0; break;
				case 23: bTook = P.LinkStore(Machine(), Store()); break;
				case 24:
				{
					TArray<int32> List;
					for (int32 Num = Random.RandRange(0, 3); Num > 0; --Num)
					{
						List.Add(Random.RandRange(0, 2) == 0 ? I() : Random.RandRange(0, S.Recipes.Num() - 1));
					}
					bTook = P.SetRecipes(Machine(), List, Random.RandRange(0, 1) == 0 ? &Back : nullptr);
					break;
				}
				case 25: bTook = P.SetMachineOn(World.Heat, Machine(), Random.RandRange(0, 1) == 0); break;
				case 26: bTook = P.SetHearthKelvin(Machine(), D()); break;
				case 27: bTook = Random.RandRange(0, 3) == 0 && (Random.RandRange(0, 1) == 0 ? P.RemoveMachine(World.Heat, Machine(), Back) : P.RemoveStore(Store(), Back)); break;
				default: { FAALot Taken; World.Belts.PopOutput(Random.RandRange(0, 1) == 0 ? S.BeltOut : I(), Taken); break; }
				}
				for (const FAALot& L : Back)
				{
					Answer = AALots::IsValid(L, S.Components.Num()) ? Answer : HostileNaN;  // whatever comes back is a valid lot
				}
				if (bTook)
				{
					// A call that did something: the world must still be one that saves and loads.
					TArray<uint8> Bytes;
					FAASimWorld Loaded;
					FString Error;
					if (!World.Save(Bytes) || !Loaded.Load(Bytes, Error))
					{
						bSeedOk = false;
						Why = FString::Printf(TEXT("after this call the world no longer saves and loads (%s)"), *Error);
					}
				}
				++Calls;
				Refused += bTook ? 0 : 1;
				if (!FMath::IsFinite(Answer))
				{
					bSeedOk = false;
					Why = TEXT("the call answered with a number that is not finite, or broke a lot");
				}
			}
			const float Dt = Tick % 7 == 3 ? 0.1f : 1.0f;
			if (bSeedOk && !S.Drive(World, Tick, Dt))
			{
				bSeedOk = false;
				Why = TEXT("the world did not step");
			}
			if (bSeedOk && !HostileWorldOk(World, Why))
			{
				bSeedOk = false;
			}
		}
		if (bSeedOk)
		{
			TArray<uint8> Bytes;
			FAASimWorld Loaded;
			FString Error;
			if (!World.Save(Bytes) || !Loaded.Load(Bytes, Error))
			{
				bSeedOk = false;
				Why = FString::Printf(TEXT("the world did not save and load (%s)"), *Error);
			}
			else if (Loaded.ComputeStateHash() != World.ComputeStateHash())
			{
				bSeedOk = false;
				Why = TEXT("the loaded world hashes differently");
			}
		}
		if (!bSeedOk && Reported < 12)
		{
			++Reported;
			AddError(FString::Printf(TEXT("seed %d, after call kind %d: %s"), Seed, LastCall, *Why));
		}
		bAllOk &= bSeedOk;
		++SeedsDone;
	}
	// What the seeds found (spec 003a, stage H): a belt with an item table took a lot of an item the
	// table does not have, and a save holding that lot did not load. Such a lot is refused.
	{
		FAASimWorld World;
		if (!S.Build(*this, World))
		{
			return false;
		}
		FAALot Unknown = S.Items.MakeLot(S.Bloom, 1.0, 300.0);
		Unknown.Item = S.Items.Num();  // the first item the table does not have
		FAALot NoItem = Unknown;
		NoItem.Item = -1;
		NoItem.Energy = 0.0;
		TestFalse(TEXT("A belt with an item table refuses a lot of an item the table does not have"), World.Belts.PushInput(S.BeltIn, Unknown));
		FAALot Copy = Unknown;
		TestEqual(TEXT("...by part as well"), World.Belts.PushInputUpTo(S.BeltIn, Copy), 0.0);
		TestEqual(TEXT("...and the lot offered is left as it was"), Copy.Quantity, Unknown.Quantity);
		TestTrue(TEXT("A lot of no item at all is still taken"), World.Belts.PushInput(S.BeltIn, NoItem));
		TArray<uint8> Bytes;
		FAASimWorld Loaded;
		FString Error;
		TestTrue(FString::Printf(TEXT("...and the world saves and loads (%s)"), *Error), World.Save(Bytes) && Loaded.Load(Bytes, Error));
	}
	AddInfo(FString::Printf(TEXT("first-hour bad inputs: %d seeds, %lld calls, %lld of them refused or without effect, in %.1f s"),
		SeedsDone, Calls, Refused, FPlatformTime::Seconds() - StartSeconds));
	TestTrue(TEXT("Every seed left a world of finite numbers that saves and loads to the same hash"), bAllOk);
	TestTrue(FString::Printf(TEXT("Enough seeds ran within the time cap (%d)"), SeedsDone), SeedsDone >= 50);
	return true;
}

/** A save in which a cell's energy is NaN, infinite or below nothing (under 0 K), behind a correct checksum. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileSaveBadCellsTest, "AASim.Hostile.SaveNonFiniteCells", AASimTests::Flags)
bool FAAHostileSaveBadCellsTest::RunTest(const FString& Parameters)
{
	HostileExpectEngineLoadErrors(*this);
	FAASimWorld Source;
	FHostileScene S;
	if (!HostileBuildScene(*this, Source, S, true))
	{
		return false;
	}
	for (int32 Tick = 0; Tick < 20; ++Tick)
	{
		HostileDrive(Source, S, Tick);
	}
	const float Marker = 311.625f;  // the cell's energy at this temperature is found again in the save's bytes
	const FIntVector MarkedCell(11, 3, 9);
	Source.Heat.SetTemperature(FAACellBox(MarkedCell, MarkedCell + FIntVector(1, 1, 1)), Marker);
	TArray<uint8> Good;
	TestTrue(TEXT("Save succeeds"), Source.Save(Good));
	const double MarkerEnergy = Source.Heat.GetEnergy(MarkedCell);  // cells are saved as energy (joules, double)
	TestTrue(TEXT("The marked cell holds energy and reads back its temperature"), MarkerEnergy > 0.0 && Source.Heat.GetTemperature(MarkedCell) == Marker);

	int32 MarkerOffset = -1;
	for (int32 Offset = HostileHeaderBytes; Offset + 8 <= Good.Num() - HostileTrailerBytes && MarkerOffset < 0; ++Offset)
	{
		if (FMemory::Memcmp(Good.GetData() + Offset, &MarkerEnergy, sizeof(double)) == 0)
		{
			MarkerOffset = Offset;
		}
	}
	if (!TestTrue(TEXT("The marked cell's energy is found in the save"), MarkerOffset >= 0))
	{
		return false;
	}

	// A cell holding less than nothing cannot exist (removing heat stops at 0 K), nor one hotter than the
	// highest temperature, so a save with one is refused.
	for (const double Bad : { HostileNaN, HostileInf, -HostileInf, -1.0e30, -1.0, 1.0e300 })
	{
		TArray<uint8> Bytes = Good;
		FMemory::Memcpy(Bytes.GetData() + MarkerOffset, &Bad, sizeof(double));
		HostileReseal(Bytes);
		FAASimWorld World;
		FString Error;
		if (World.Load(Bytes, Error))
		{
			const float Read = World.Heat.GetTemperature(MarkedCell);
			TestTrue(FString::Printf(TEXT("cell set to %g J: the loaded cell is a real temperature (it reads %g)"), Bad, Read), FMath::IsFinite(Read) && Read >= 0.0f && Read <= AALimits::MaxLoadedTemperature);
			World.Step(0.1f);
			World.Step(0.1f);
			FString Why;
			TestTrue(FString::Printf(TEXT("cell set to %g: the loaded world is finite after two steps (%s)"), Bad, *Why), HostileWorldOk(World, Why));
			TestTrue(FString::Printf(TEXT("cell set to %g: the mean temperature of the chunk is finite"), Bad),
				FMath::IsFinite(World.Heat.GetMeanTemperature(HostileBox(0, 0, 0, 16, 16, 16))));
		}
		else
		{
			TestTrue(FString::Printf(TEXT("cell set to %g: refused cleanly"), Bad), HostileRefusedCleanly(World, Error));
		}
	}
	return true;
}

/** Finite but enormous heat, temperatures and machine power are refused, and never turn into infinity or NaN. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileHugeHeatTest, "AASim.Hostile.HugeHeatValues", AASimTests::Flags)
bool FAAHostileHugeHeatTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	const FAACellBox Room = HostileBox(0, 0, 0, 16, 16, 16);
	const FAACellBox Block = HostileBox(4, 4, 4, 6, 6, 6);
	const auto Check = [this, &Room](FAAHeatWorld& Heat, const TCHAR* What)
	{
		bool bFinite = true;
		bool bAboveZero = true;
		for (int32 Tick = 0; Tick < 20; ++Tick)
		{
			Heat.Step(0.1f);
			bFinite &= FMath::IsFinite(Heat.GetTotalEnergy()) && FMath::IsFinite(Heat.GetMeanTemperature(Room)) &&
				FMath::IsFinite(Heat.GetEnergyFromMachines()) && FMath::IsFinite(Heat.GetEnergyLostToAmbient());
		}
		for (int32 Z = 3; Z < 7; ++Z)
		{
			for (int32 Y = 3; Y < 7; ++Y)
			{
				for (int32 X = 3; X < 7; ++X)
				{
					const float T = Heat.GetTemperature(FIntVector(X, Y, Z));
					bFinite &= FMath::IsFinite(T);
					bAboveZero &= !(T < 0.0f);
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%s: everything stays finite"), What), bFinite);
		TestTrue(FString::Printf(TEXT("%s: no cell goes below zero kelvin"), What), bAboveZero);
	};

	const double HugeJoules[] = { 1.0e300, -1.0e300, 1.7e308, 1.0e60, -1.0e60, -1.0e12 };
	for (const double Joules : HugeJoules)
	{
		FAAHeatWorld Heat;
		Heat.Init(Materials, TestParams(1.0f));
		Heat.EnsureChunks(Room);
		const uint64 HashBefore = Heat.ComputeStateHash();
		const double Taken = Heat.AddHeat(Block, Joules);
		if (FMath::Abs(Joules) > AALimits::MaxHeatPerCall)
		{
			TestTrue(FString::Printf(TEXT("AddHeat(%g) is refused: nothing taken, nothing changed"), Joules), Taken == 0.0 && Heat.ComputeStateHash() == HashBefore);
		}
		TestTrue(FString::Printf(TEXT("AddHeat(%g) reports a finite amount taken (%g)"), Joules, Taken), FMath::IsFinite(Taken));
		Check(Heat, *FString::Printf(TEXT("AddHeat(%g)"), Joules));

		FAAHeatWorld Lump;
		Lump.Init(Materials, TestParams(1.0f));
		Lump.EnsureChunks(Room);
		const uint64 LumpHashBefore = Lump.ComputeStateHash();
		const double TakenAsLump = Lump.AddHeatAsLump(Block, Joules);
		if (FMath::Abs(Joules) > AALimits::MaxHeatPerCall)
		{
			TestTrue(FString::Printf(TEXT("AddHeatAsLump(%g) is refused: nothing taken, nothing changed"), Joules), TakenAsLump == 0.0 && Lump.ComputeStateHash() == LumpHashBefore);
		}
		TestTrue(FString::Printf(TEXT("AddHeatAsLump(%g) reports a finite amount taken (%g)"), Joules, TakenAsLump), FMath::IsFinite(TakenAsLump));
		Check(Lump, *FString::Printf(TEXT("AddHeatAsLump(%g)"), Joules));
	}
	for (const float Kelvin : { 1.0e30f, HostileMaxf })
	{
		FAAHeatWorld Heat;
		Heat.Init(Materials, TestParams(1.0f));
		Heat.EnsureChunks(Room);
		const uint64 HashBefore = Heat.ComputeStateHash();
		Heat.SetTemperature(Block, Kelvin);
		TestTrue(FString::Printf(TEXT("SetTemperature(%g) is refused"), Kelvin), Heat.ComputeStateHash() == HashBefore);
		Check(Heat, *FString::Printf(TEXT("SetTemperature(%g) on a block"), Kelvin));
		Heat.SetTemperature(Room, Kelvin);
		Check(Heat, *FString::Printf(TEXT("SetTemperature(%g) on the whole chunk"), Kelvin));
	}
	for (const float Watts : { HostileMaxf, -HostileMaxf, 1.0e30f, -1.0e9f })
	{
		FAAHeatWorld Heat;
		Heat.Init(Materials, TestParams(1.0f));
		Heat.EnsureChunks(Room);
		// Thresholds beyond the highest temperature there is are refused...
		TestEqual(TEXT("A machine with thresholds above the limit is refused"), Heat.AddMachine(Block, 100.0f, HostileMaxf, HostileMaxf, HostileMaxf), -1);
		TestEqual(TEXT("...and so is one with too many watts"), Heat.AddMachine(Block, Watts == -1.0e9f ? 2.0e9f : Watts, 400.0f, 500.0f, 300.0f), -1);
		// ...so the highest ones allowed: it never trips and keeps running at full power.
		const int32 Machine = Heat.AddMachine(Block, 100.0f, AALimits::MaxTemperature, AALimits::MaxTemperature, AALimits::MaxTemperature);
		if (!TestTrue(TEXT("A machine with the highest thresholds allowed is accepted"), Machine >= 0))
		{
			return false;
		}
		Heat.SetMachineWatts(Machine, Watts);
		const bool bInRange = FMath::Abs(Watts) <= AALimits::MaxMachineWatts;
		TestEqual(FString::Printf(TEXT("SetMachineWatts(%g) is %s"), Watts, bInRange ? TEXT("taken") : TEXT("refused")),
			Heat.GetMachine(Machine).WasteHeatWatts, bInRange ? Watts : 100.0f);
		Check(Heat, *FString::Printf(TEXT("A machine of %g W that never trips"), Watts));
	}
	return true;
}

/**
 * Lead's answer 5 of spec 002c: no cell below 0 K. Removing heat takes at most what a cell holds
 * above 0 K, and the call reports the energy really removed. The same at the top, at
 * AALimits::MaxTemperature. A machine that cools keeps no debt it could not collect.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileZeroKelvinTest, "AASim.Hostile.HeatStopsAtZeroKelvin", AASimTests::Flags)
bool FAAHostileZeroKelvinTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	const FAACellBox Room = HostileBox(0, 0, 0, 16, 16, 16);
	const FAACellBox Block = HostileBox(4, 4, 4, 6, 6, 6);
	for (int32 Way = 0; Way < 2; ++Way)
	{
		const TCHAR* Name = Way == 0 ? TEXT("AddHeat") : TEXT("AddHeatAsLump");
		FAAHeatWorld Heat;
		Heat.Init(Materials, TestParams(1.0f));
		Heat.EnsureChunks(Room);
		Heat.SetMaterial(HostileBox(4, 4, 4, 5, 6, 6), Materials.Find(TEXT("steel")));  // half steel, half air
		const double Held = Heat.GetHeatCapacity(Block) * Heat.GetLumpTemperature(Block);  // joules above 0 K
		const double Before = Heat.GetTotalEnergy();

		// Half of what is there can be taken; steel and air cool by different amounts under AddHeat.
		const double Half = Way == 0 ? Heat.AddHeat(Block, -0.25 * Held) : Heat.AddHeatAsLump(Block, -0.5 * Held);
		TestTrue(FString::Printf(TEXT("%s: heat was removed (%g J)"), Name, Half), Half < 0.0);
		TestEqual(FString::Printf(TEXT("%s: the books agree with what the call reported"), Name), Heat.GetTotalEnergy() - Before, Half, 1.0e-9 * Before);

		// Ten times what is there cannot: every cell ends at 0 K and the call says how much it got.
		const double Rest = Way == 0 ? Heat.AddHeat(Block, -10.0 * Held) : Heat.AddHeatAsLump(Block, -10.0 * Held);
		TestEqual(FString::Printf(TEXT("%s: only what the cells held was removed"), Name), Half + Rest, -Held, 1.0e-6 * Held);
		TestEqual(FString::Printf(TEXT("%s: the books agree again"), Name), Heat.GetTotalEnergy() - Before, Half + Rest, 1.0e-9 * Before);
		bool bAllZero = true;
		for (int32 Z = 4; Z < 6; ++Z)
		{
			for (int32 Y = 4; Y < 6; ++Y)
			{
				for (int32 X = 4; X < 6; ++X)
				{
					bAllZero &= Heat.GetTemperature(FIntVector(X, Y, Z)) == 0.0f;
				}
			}
		}
		TestTrue(FString::Printf(TEXT("%s: every cell of the block is at exactly 0 K"), Name), bAllZero);
		TestEqual(FString::Printf(TEXT("%s: nothing more can be removed"), Name), Way == 0 ? Heat.AddHeat(Block, -1000.0) : Heat.AddHeatAsLump(Block, -1000.0), 0.0);

		// The top: a cell stops at the highest temperature, and the call reports what went in.
		const double BeforeHot = Heat.GetTotalEnergy();
		double Added = 0.0;
		for (int32 Call = 0; Call < 50; ++Call)
		{
			Added += Way == 0 ? Heat.AddHeat(Block, AALimits::MaxHeatPerCall) : Heat.AddHeatAsLump(Block, AALimits::MaxHeatPerCall);
		}
		TestEqual(FString::Printf(TEXT("%s: the hottest cell is at the highest temperature"), Name), Heat.GetTemperature(FIntVector(5, 5, 5)), AALimits::MaxTemperature);
		TestTrue(FString::Printf(TEXT("%s: less went in than was offered (%g of %g J)"), Name, Added, 50.0 * AALimits::MaxHeatPerCall), Added > 0.0 && Added < 50.0 * AALimits::MaxHeatPerCall);
		TestEqual(FString::Printf(TEXT("%s: the books agree at the top"), Name), Heat.GetTotalEnergy() - BeforeHot, Added, 1.0e-9 * Heat.GetTotalEnergy());
	}

	// A cooler that asks for more than there is: its books close every tick and it keeps no debt.
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		FAAHeatWorld Heat;
		Heat.Init(Materials, Params);
		Heat.EnsureChunks(Room);
		const int32 Cooler = Heat.AddMachine(Block, -AALimits::MaxMachineWatts, AALimits::MaxTemperature, AALimits::MaxTemperature, AALimits::MaxTemperature);
		const double Start = Heat.GetTotalEnergy();
		bool bBooksClose = true;
		bool bNoDebt = true;
		bool bAboveZero = true;
		for (int32 Tick = 0; Tick < 50 && Cooler >= 0; ++Tick)
		{
			Heat.Step(0.1f);
			const double Residual = (Heat.GetTotalEnergy() - Start) + Heat.GetMachine(Cooler).CarryJoules - Heat.GetEnergyFromMachines();
			bBooksClose &= FMath::Abs(Residual) <= 1.0e-6 * Start;
			bNoDebt &= FMath::Abs(Heat.GetMachine(Cooler).CarryJoules) <= 1.0;
			bAboveZero &= Heat.GetTemperature(FIntVector(4, 4, 4)) >= 0.0f && Heat.GetTemperature(FIntVector(5, 5, 5)) >= 0.0f;
		}
		TestTrue(TEXT("Cooler: accepted at the largest power allowed"), Cooler >= 0);
		TestTrue(TEXT("Cooler: stored energy = start + what the machine really removed, every tick"), bBooksClose);
		TestTrue(TEXT("Cooler: it owes the cells nothing it could not take"), bNoDebt);
		TestTrue(TEXT("Cooler: its cells never go below 0 K"), bAboveZero);
		TestTrue(TEXT("Cooler: it removed heat"), Heat.GetEnergyFromMachines() < 0.0 && Heat.GetEnergyFromMachines() > -Start);
	}
	return true;
}

/** Finite but enormous fluid values are refused, and the largest values allowed never turn into infinity or NaN. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileHugeFluidTest, "AASim.Hostile.HugeFluidValues", AASimTests::Flags)
bool FAAHostileHugeFluidTest::RunTest(const FString& Parameters)
{
	FAAFluidTable Fluids;
	FString Error;
	if (!LoadFastFluids(Fluids, Error))
	{
		AddError(Error);
		return false;
	}
	const int32 Water = Fluids.Find(TEXT("water"));
	const double HugeValues[] = { 1.0e150, 1.0e300, 1.7e308 };
	for (const double Huge : HugeValues)
	{
		FAASimWorld World;
		World.Fluids.Init(Fluids);
		FAAFluidSystem& F = World.Fluids;
		const int32 Source = F.AddSource(Water, 0.0, Huge, Huge, 300.0);
		const int32 Tank = F.AddBuffer(Water, 0.0, Huge, Huge / 2.0, 300.0);
		const int32 Sink = F.AddSink(Water, 0.0, Huge);
		const int32 Junction = F.AddJunction(Water, -Huge);
		TestTrue(FString::Printf(TEXT("%g: nodes with such numbers are refused"), Huge), Source < 0 && Tank < 0 && Sink < 0 && Junction < 0);
		// The same numbers on good nodes: every pipe and pump is refused, and so are the settings.
		const int32 GoodA = F.AddSource(Water, 0.0, 60.0, 10.0, 300.0);
		const int32 GoodB = F.AddSink(Water, 0.0, 40.0);
		const int32 GoodPipe = F.AddPipe(GoodA, GoodB, 80.0, 5.0);
		const uint64 HashBefore = F.ComputeStateHash();
		const int32 NodesBefore = F.NumNodes();
		const int32 SegmentsBefore = F.NumSegments();
		int32 Accepted = 0;
		Accepted += F.AddPipe(GoodA, GoodB, Huge, Huge) >= 0 ? 1 : 0;
		Accepted += F.AddPipe(GoodA, GoodB, Huge, 5.0, 1.0) >= 0 ? 1 : 0;
		Accepted += F.AddPipe(GoodA, GoodB, 80.0, Huge) >= 0 ? 1 : 0;
		Accepted += F.AddPipe(GoodA, GoodB, 80.0, 5.0, Huge) >= 0 ? 1 : 0;
		Accepted += F.AddPump(GoodA, GoodB, Huge, 10.0) >= 0 ? 1 : 0;
		Accepted += F.AddPump(GoodA, GoodB, 30.0, Huge) >= 0 ? 1 : 0;
		Accepted += F.AddBuffer(Water, 0.0, Huge, 1.0, 300.0) >= 0 ? 1 : 0;
		Accepted += F.AddBuffer(Water, 0.0, 5.0, 1.0, Huge) >= 0 ? 1 : 0;
		Accepted += F.AddBuffer(Water, 0.0, 5.0, 1.0, 300.0, Huge) >= 0 ? 1 : 0;
		Accepted += World.AddRadiator(GoodPipe, Huge, 2.0) >= 0 ? 1 : 0;
		Accepted += World.AddRadiator(GoodPipe, 100.0, Huge) >= 0 ? 1 : 0;
		F.SetNodeRate(GoodB, Huge);
		Accepted += F.AddSegmentHeat(GoodPipe, Huge) != 0.0 ? 1 : 0;
		Accepted += F.AddSegmentHeat(GoodPipe, -Huge) != 0.0 ? 1 : 0;
		TestEqual(FString::Printf(TEXT("%g: everything built or set with it is refused"), Huge), Accepted, 0);
		TestTrue(FString::Printf(TEXT("%g: ...and nothing changed"), Huge),
			F.ComputeStateHash() == HashBefore && F.NumNodes() == NodesBefore && F.NumSegments() == SegmentsBefore && World.NumExchangers() == 0);
		// A pipe whose worked-out volume (capacity / 120 x length) does not fit in a double.
		const int32 Wide = F.AddPipe(Source, Junction, Huge, Huge);
		if (Wide >= 0)
		{
			TestTrue(FString::Printf(TEXT("%g: a pipe that was accepted holds a finite volume (%g)"), Huge, F.GetSegment(Wide).Volume), FMath::IsFinite(F.GetSegment(Wide).Volume));
			TestTrue(FString::Printf(TEXT("%g: ...and has a finite heat capacity"), Huge), FMath::IsFinite(F.GetSegmentHeatCapacity(Wide)));
		}
		const int32 Feed = F.AddPipe(Source, Tank, Huge, 5.0, 1.0);
		F.AddPipe(Tank, Sink, Huge, 5.0, Huge);
		F.AddPump(Junction, Sink, Huge, Huge);
		F.SetNodeRate(Sink, Huge);
		World.AddRadiator(Feed, Huge, Huge);
		F.AddSegmentHeat(Feed, Huge);
		F.AddSegmentHeat(Feed, -Huge);
		F.AddSegmentHeat(Feed, -1.0e30);
		bool bFinite = true;
		FString Why;
		for (int32 Tick = 0; Tick < 30; ++Tick)
		{
			World.Step(0.1f);
			bFinite = bFinite && HostileWorldOk(World, Why);
		}
		TestTrue(FString::Printf(TEXT("%g: the networks step with finite values (%s)"), Huge, *Why), bFinite);
		bool bAboveZero = true;
		for (int32 Index = 0; Index < F.NumSegments(); ++Index)
		{
			bAboveZero &= !F.GetSegment(Index).bAlive || !(F.GetSegment(Index).Temperature < 0.0);
		}
		TestTrue(FString::Printf(TEXT("%g: no fluid goes below zero kelvin"), Huge), bAboveZero);
	}

	// The largest values that are allowed, all at once: everything stays finite and within 0 K and the top.
	{
		FAASimWorld World;
		World.Fluids.Init(Fluids);
		FAAFluidSystem& F = World.Fluids;
		const int32 Source = F.AddSource(Water, -AALimits::MaxElevation, AALimits::MaxFlowRate, AALimits::MaxHead, AALimits::MaxTemperature);
		const int32 Tank = F.AddBuffer(Water, 0.0, AALimits::MaxFluidVolume, AALimits::MaxFluidVolume / 2.0, 300.0, AALimits::MaxHead);
		const int32 Sink = F.AddSink(Water, AALimits::MaxElevation, AALimits::MaxFlowRate);
		const int32 Junction = F.AddJunction(Water, 0.0);
		const int32 Wide = F.AddPipe(Source, Junction, AALimits::MaxFlowRate, AALimits::MaxPipeLength, AALimits::MaxFluidVolume);
		const int32 Thin = F.AddPipe(Junction, Tank, AALimits::MaxFlowRate, AALimits::MinPipeLength, AALimits::MinPipeVolume);
		const int32 Feed = F.AddPipe(Tank, Sink, AALimits::MaxFlowRate, 5.0, 1.0);
		const int32 Pump = F.AddPump(Junction, Sink, AALimits::MaxFlowRate, AALimits::MaxHead);
		const int32 Radiator = World.AddRadiator(Feed, AALimits::MaxHeatTransferCoefficient, AALimits::MaxExchangerArea);
		TestTrue(TEXT("At the limits: everything is accepted"),
			Source >= 0 && Tank >= 0 && Sink >= 0 && Junction >= 0 && Wide >= 0 && Thin >= 0 && Feed >= 0 && Pump >= 0 && Radiator >= 0);
		TestEqual(TEXT("At the limits: a pipe whose worked-out volume is too large is refused"), F.AddPipe(Source, Junction, AALimits::MaxFlowRate, AALimits::MaxPipeLength), -1);
		TestEqual(TEXT("At the limits: ...and one whose worked-out volume is too small"), F.AddPipe(Source, Junction, AALimits::MinPipeCapacity, AALimits::MinPipeLength), -1);
		bool bFinite = true;
		bool bInRange = true;
		FString Why;
		for (int32 Tick = 0; Tick < 30 && Thin >= 0 && Feed >= 0; ++Tick)
		{
			// The most heat one call may carry, into the smallest pipe there can be and out again.
			const double In = F.AddSegmentHeat(Thin, AALimits::MaxHeatPerCall);
			const double Out = F.AddSegmentHeat(Feed, -AALimits::MaxHeatPerCall);
			bFinite = bFinite && FMath::IsFinite(In) && FMath::IsFinite(Out) && In >= 0.0 && Out <= 0.0;
			World.Step(0.1f);
			bFinite = bFinite && HostileWorldOk(World, Why);
			for (int32 Index = 0; Index < F.NumSegments(); ++Index)
			{
				bInRange &= F.GetSegment(Index).Temperature >= 0.0 && F.GetSegment(Index).Temperature <= AALimits::MaxTemperature;
			}
			bInRange &= F.GetNode(Tank).Temperature >= 0.0 && F.GetNode(Tank).Temperature <= AALimits::MaxTemperature;
		}
		TestTrue(FString::Printf(TEXT("At the limits: the networks step with finite values (%s)"), *Why), bFinite);
		TestTrue(TEXT("At the limits: no fluid is below 0 K or above the highest temperature"), bInRange);
	}
	return true;
}

/** Finite but extreme belt speeds and lot quantities, and infinite lot quantities, are refused; the extremes that are allowed stay finite. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileHugeBeltAndLotTest, "AASim.Hostile.HugeBeltAndLotValues", AASimTests::Flags)
bool FAAHostileHugeBeltAndLotTest::RunTest(const FString& Parameters)
{
	// Belt speeds at the ends of what a double holds are refused; the slowest and the fastest allowed work.
	for (const double Speed : { 4.9e-324, 1.0e-310, 1.0e-300, 1.0e300, 1.7e308, AALimits::MinBeltSpeed, AALimits::MaxBeltSpeed })
	{
		// So many lots a minute need short slots: a belt itself moves at most 100 km a minute.
		const double SlotLength = Speed > 1.0 ? AALimits::MaxBeltMetresPerMinute / AALimits::MaxBeltSpeed : 1.0;
		FAABeltSystem Belts;
		Belts.Init(SlotLength);
		const int32 In = Belts.AddInput(2);
		const int32 Out = Belts.AddOutput(2);
		const int32 Belt = Belts.AddBelt(In, Out, LotsPerMinute(Speed, SlotLength), 3.0);
		const bool bAllowed = Speed >= AALimits::MinBeltSpeed && Speed <= AALimits::MaxBeltSpeed;
		TestEqual(FString::Printf(TEXT("speed %g: %s"), Speed, bAllowed ? TEXT("accepted") : TEXT("refused")), Belt >= 0, bAllowed);
		if (Belt >= 0)
		{
			TestTrue(FString::Printf(TEXT("speed %g: an accepted belt has a finite transit time (%g s)"), Speed, Belts.GetBelt(Belt).GetTransitTime()),
				FMath::IsFinite(Belts.GetBelt(Belt).GetTransitTime()));
		}
		FAALot Lot;
		Lot.Quantity = 1.0;
		Lot.Composition = FAAComposition::MakePure(1);
		FAALot Taken;
		bool bFinite = true;
		for (int32 Tick = 0; Tick < 100; ++Tick)
		{
			Belts.PushInput(In, Lot);
			Belts.PopOutput(Out, Taken);
			Belts.Step(0.1f);
			for (int32 Slot = 0; Belt >= 0 && Slot < Belts.GetBelt(Belt).Count && Slot < 8; ++Slot)
			{
				bFinite &= FMath::IsFinite(Belts.GetBelt(Belt).GetItem(Slot).ReadyTime);
			}
		}
		TestTrue(FString::Printf(TEXT("speed %g: lots on the belt have finite arrival times"), Speed), bFinite);
		TestEqual(FString::Printf(TEXT("speed %g: no lot is lost"), Speed), Belts.GetLotsPushed(), Belts.GetLotsPopped() + Belts.CountLotsHeld());
		if (Speed == AALimits::MaxBeltSpeed)
		{
			TestTrue(TEXT("The fastest belt allowed delivers lots"), Belts.GetLotsPopped() > 0);
		}
	}

	// Quantities that are finite one by one but not when added up are refused; the largest allowed add up fine.
	{
		FAABeltSystem Belts;
		Belts.Init(1.0);
		const int32 In = Belts.AddInput(4);
		const int32 Out = Belts.AddOutput(4);
		Belts.AddBelt(In, Out, LotsPerMinute(600.0), 2.0);
		FAALot Lot;
		Lot.Quantity = 1.7e308;
		Lot.Composition = FAAComposition::MakePure(1);
		TestFalse(TEXT("Huge lots: a lot of 1.7e308 is refused"), Belts.PushInput(In, Lot));
		FAALot Invalid = Lot;
		FAALot Untouched;
		TestTrue(TEXT("Huge lots: merging two that are not valid is refused and gives nothing"), !AALots::TryMerge(Invalid, Lot, Untouched) && Untouched.Quantity == 0.0 && Untouched.Composition.IsEmpty());
		Lot.Quantity = AALimits::MaxLotQuantity;
		for (int32 Tick = 0; Tick < 20; ++Tick)
		{
			Belts.PushInput(In, Lot);
			Belts.Step(0.1f);
		}
		TestTrue(TEXT("Huge lots: the quantity held is finite"), FMath::IsFinite(Belts.GetQuantityHeld()));
		TestTrue(TEXT("Huge lots: the quantity pushed is finite"), FMath::IsFinite(Belts.GetQuantityPushed()));
		TestTrue(TEXT("Huge lots: the largest lots allowed were carried"), Belts.GetLotsPushed() > 0 && Belts.GetQuantityPushed() == Belts.GetLotsPushed() * AALimits::MaxLotQuantity);
		FAALot A = Lot;
		FAALot Merged = A;
		const bool bMergedTwoLargest = AALots::TryMerge(A, Lot, Merged);
		TestTrue(TEXT("Huge lots: two of the largest lots are too much for one, so the second is refused"),
			!AALots::CanMerge(A, Lot) && !bMergedTwoLargest && Merged.Quantity == AALimits::MaxLotQuantity && Merged.Composition.Equals(A.Composition));
		TestTrue(TEXT("Huge lots: ...and keeps a good composition"), HostileCompositionOk(Merged.Composition) && !Merged.Composition.IsEmpty());
	}

	// Infinite quantities handed straight to the lot functions.
	{
		FAALot Endless;
		Endless.Quantity = HostileInf;
		const FAACompositionPart Parts[] = { { 1, 0.6 }, { 2, 0.4 } };
		Endless.Composition = FAAComposition::Make(Parts);
		FAALot Plain;
		Plain.Quantity = 2.0;
		Plain.Composition = FAAComposition::MakePure(3);

		FAALot Merged = Plain;
		TestFalse(TEXT("Infinite lot: TryMerge refuses it"), AALots::TryMerge(Endless, Plain, Merged));
		TestTrue(FString::Printf(TEXT("Infinite lot: the refused merge left the result alone (%g)"), Merged.Quantity), Merged.Quantity == 2.0);
		TestTrue(TEXT("Infinite lot: Merge gives a good composition"), HostileCompositionOk(Merged.Composition));

		FAALot Rest = Endless;
		const FAALot Part = AALots::Split(Rest, 5.0);
		TestTrue(FString::Printf(TEXT("Infinite lot: Split refuses it and takes nothing (%g taken)"), Part.Quantity),
			Part.Quantity == 0.0 && Part.Composition.IsEmpty() && !AALots::IsValid(Rest));
		FAALot Whole = Plain;
		const FAALot All = AALots::Split(Whole, HostileInf);
		TestTrue(TEXT("Asking a finite lot for an infinite amount is refused: nothing is taken"), All.Quantity == 0.0 && Whole.Quantity == 2.0);

		FAALot Product;
		FAALot Tailings;
		const FAACompositionPart Recovery[] = { { 1, 1.0 }, { 2, 0.0 } };
		TestFalse(TEXT("Infinite lot: Separate refuses it"), AALots::Separate(Endless, Recovery, 0.5, Product, Tailings));
		TestTrue(FString::Printf(TEXT("Infinite lot: Separate gives finite quantities (%g and %g)"), Product.Quantity, Tailings.Quantity),
			FMath::IsFinite(Product.Quantity) && FMath::IsFinite(Tailings.Quantity));
		TestTrue(TEXT("Infinite lot: Separate gives good compositions"), HostileCompositionOk(Product.Composition) && HostileCompositionOk(Tailings.Composition));
	}
	return true;
}

/**
 * FAAComposition::Parts is public, so a caller can hand over a composition that Make would never
 * build (NaN, negative or infinite fractions, fractions that do not sum to 1). The belts and the fluid
 * nodes must refuse it, not carry it along.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileHandBuiltCompositionTest, "AASim.Hostile.HandBuiltCompositions", AASimTests::Flags)
bool FAAHostileHandBuiltCompositionTest::RunTest(const FString& Parameters)
{
	const double BadFractions[] = { HostileNaN, HostileInf, -0.5, 7.0 };
	for (const double Bad : BadFractions)
	{
		FAAComposition Broken;
		Broken.Parts.Add(FAACompositionPart{ 1, 0.5 });
		Broken.Parts.Add(FAACompositionPart{ 2, Bad });

		FAASimWorld World;
		FHostileScene S;
		if (!HostileBuildScene(*this, World, S, false))
		{
			return false;
		}
		const FAAComposition SourceBefore = World.Fluids.GetNode(S.Source).Composition;
		TestFalse(FString::Printf(TEXT("fraction %g: SetNodeComposition refuses it"), Bad), World.Fluids.SetNodeComposition(S.Source, Broken));
		TestTrue(FString::Printf(TEXT("fraction %g: ...and the node keeps what it had"), Bad), World.Fluids.GetNode(S.Source).Composition.Equals(SourceBefore));
		const int32 Extra = World.Fluids.AddSink(World.Fluids.GetNode(S.Source).Fluid, 0.0, 20.0);
		World.Fluids.AddPipe(S.Source, Extra, 40.0, 3.0);  // a new pipe is filled with what its first end holds
		FAALot Lot;
		Lot.Quantity = 1.0;
		Lot.Composition = Broken;
		bool bFinite = true;
		FString Why;
		for (int32 Tick = 0; Tick < 60; ++Tick)
		{
			bFinite = bFinite && !World.Belts.PushInput(S.BeltIn, Lot);  // refused every time
			FAALot Taken;
			if (World.Belts.PopOutput(S.BeltOutA, Taken))
			{
				bFinite = bFinite && HostileCompositionOk(Taken.Composition);
			}
			World.Step(0.1f);
			bFinite = bFinite && HostileWorldOk(World, Why);
		}
		TestTrue(FString::Printf(TEXT("fraction %g: no bad composition is carried by a belt, a pipe or a tank (%s)"), Bad, *Why), bFinite);

		const FAAComposition Mixed = FAAComposition::Mix(Broken, 1.0, FAAComposition::MakePure(3), 1.0);
		TestTrue(FString::Printf(TEXT("fraction %g: Mix gives a good composition"), Bad), HostileCompositionOk(Mixed));
		TestTrue(FString::Printf(TEXT("fraction %g: Sum and GetFraction are finite"), Bad), FMath::IsFinite(Mixed.Sum()) && FMath::IsFinite(Mixed.GetFraction(2)));
		FAALot Product;
		FAALot Tailings;
		TestFalse(FString::Printf(TEXT("fraction %g: Separate refuses the lot"), Bad), AALots::Separate(Lot, TConstArrayView<FAACompositionPart>(), 0.5, Product, Tailings));
		TestTrue(FString::Printf(TEXT("fraction %g: Separate gives finite lots with good compositions"), Bad),
			FMath::IsFinite(Product.Quantity) && FMath::IsFinite(Tailings.Quantity) && HostileCompositionOk(Product.Composition) && HostileCompositionOk(Tailings.Composition));
	}
	return true;
}

// =================================================================================================
// Found by reading in spec 002b, fixed in spec 002c
// =================================================================================================

/**
 * FAAHeatWorld::CopySlice had no cap on the rectangle: 100,000 x 100,000 cells asked for 40 GB, and
 * 65,536 x 65,536 overflowed the int32 product. A rectangle above AALimits::MaxSliceCells is refused.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileCopySliceTest, "AASim.Hostile.CopySliceHugeRectangle", AASimTests::Flags)
bool FAAHostileCopySliceTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	FAAHeatWorld Heat;
	Heat.Init(Materials, TestParams(1.0f));
	Heat.EnsureChunks(HostileBox(0, 0, 0, 16, 16, 16));
	TArray<float> Out;
	Heat.CopySlice(0, 0, 0, 16, 16, Out);
	TestEqual(TEXT("An ordinary rectangle is copied"), Out.Num(), 256);
	Heat.CopySlice(0, 0, 0, 100000, 100000, Out);
	TestEqual(TEXT("An absurd rectangle is refused"), Out.Num(), 0);
	Heat.CopySlice(0, 0, 0, 65536, 65536, Out);
	TestEqual(TEXT("...and one whose cell count overflows 32 bits"), Out.Num(), 0);
	Heat.CopySlice(0, MIN_int32, MIN_int32, MAX_int32, MAX_int32, Out);
	TestEqual(TEXT("...and the largest one there is"), Out.Num(), 0);
	Heat.CopySlice(0, 0, 0, MAX_int32, 1, Out);
	TestEqual(TEXT("...and one that is only long"), Out.Num(), 0);
	Heat.CopySlice(0, 16, 16, 0, 0, Out);
	TestEqual(TEXT("An inside-out rectangle gives nothing"), Out.Num(), 0);
	return true;
}

/**
 * FAACellBox::NumCells overflowed for boxes that reach the ends of the int32 range, and so did the
 * cell ranges worked out per chunk: such a box then missed chunks it covers.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileHugeBoxTest, "AASim.Hostile.HugeBoxes", AASimTests::Flags)
bool FAAHostileHugeBoxTest::RunTest(const FString& Parameters)
{
	const FAACellBox Everything = HostileBox(MIN_int32, MIN_int32, MIN_int32, MAX_int32, MAX_int32, MAX_int32);
	TestEqual(TEXT("The largest box has more cells than can be counted"), Everything.NumCells(), static_cast<int64>(MAX_int64));
	TestEqual(TEXT("A box of 65,536 cells a side is counted exactly"), HostileBox(0, 0, 0, 65536, 65536, 65536).NumCells(), static_cast<int64>(1) << 48);
	TestEqual(TEXT("A box across the whole range on one axis"), HostileBox(MIN_int32, 0, 0, MAX_int32, 1, 1).NumCells(), static_cast<int64>(MAX_uint32));
	TestEqual(TEXT("An inside-out box is empty"), HostileBox(MAX_int32, 0, 0, MIN_int32, 1, 1).NumCells(), static_cast<int64>(0));

	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	FAAHeatWorld Heat;
	Heat.Init(Materials, TestParams(1.0f));
	// Two chunks away from the origin, on either side: the overflow hit chunks at positive coordinates.
	const FAACellBox ChunkA = HostileBox(16, 32, 48, 32, 48, 64);
	const FAACellBox ChunkB = HostileBox(-32, -16, -64, -16, 0, -48);
	Heat.EnsureChunks(ChunkA);
	Heat.EnsureChunks(ChunkB);
	Heat.SetMaterial(ChunkA, Materials.Find(TEXT("steel")));
	Heat.SetTemperature(ChunkA, 400.0f);
	const double Capacity = Heat.GetHeatCapacity(ChunkA) + Heat.GetHeatCapacity(ChunkB);
	TestTrue(TEXT("The two chunks hold heat"), Capacity > 0.0);
	TestEqual(TEXT("The largest box covers every chunk there is"), Heat.GetHeatCapacity(Everything), Capacity, 1.0e-9 * Capacity);
	const double Lump = (Heat.GetHeatCapacity(ChunkA) * 400.0 + Heat.GetHeatCapacity(ChunkB) * static_cast<double>(Heat.GetParams().AmbientTemperature)) / Capacity;
	TestEqual(TEXT("...and reads their temperature"), Heat.GetLumpTemperature(Everything), Lump, 1.0e-6);
	TestTrue(TEXT("The mean over the largest box is finite"), FMath::IsFinite(Heat.GetMeanTemperature(Everything)));
	const uint64 HashBefore = Heat.ComputeStateHash();
	Heat.EnsureChunks(Everything);
	Heat.SetTemperature(Everything, 300.0f);
	Heat.SetMaterial(Everything, 1);
	TestEqual(TEXT("AddHeat on the largest box takes nothing"), Heat.AddHeat(Everything, 1000.0), 0.0);
	TestEqual(TEXT("A machine on the largest box is refused"), Heat.AddMachine(Everything, 100.0f, 400.0f, 500.0f, 300.0f), -1);
	TestTrue(TEXT("Calls that would create chunks for the largest box change nothing"), Heat.ComputeStateHash() == HashBefore && Heat.GetStats().NumChunks == 2);
	return true;
}

/**
 * Removing a pipe, a tank or a belt took what was in it out of the world without a word, so no
 * books could close after a removal. Now what goes is counted: GetVolumeRemoved and GetEnergyRemoved
 * for fluids, GetQuantityRemoved for belts. The books are checked before, right after, and 40 ticks on.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileRemovalBooksTest, "AASim.Hostile.BooksCloseAcrossRemoval", AASimTests::Flags)
bool FAAHostileRemovalBooksTest::RunTest(const FString& Parameters)
{
	FAASimWorld World;
	FHostileScene S;
	if (!HostileBuildScene(*this, World, S, true))
	{
		return false;
	}
	const FAAFluidSystem& F = World.Fluids;
	const FAABeltSystem& B = World.Belts;
	const double VolumeStart = F.GetTotalVolume();
	const double EnergyStart = F.GetTotalEnergy();
	const auto Books = [&](const TCHAR* When)
	{
		const double VolumeOff = (F.GetTotalVolume() - VolumeStart) - (F.GetVolumeProduced() - F.GetVolumeConsumed() - F.GetVolumeRemoved());
		const double VolumeScale = FMath::Max(1.0, VolumeStart + F.GetVolumeProduced() + F.GetVolumeConsumed());
		TestTrue(FString::Printf(TEXT("%s: fluid volume: held = start + made - used - removed (off by %.3e m3)"), When, VolumeOff), FMath::Abs(VolumeOff) <= 1.0e-9 * VolumeScale);
		const double EnergyOff = (F.GetTotalEnergy() - EnergyStart) - (F.GetEnergyProduced() - F.GetEnergyConsumed() + F.GetEnergyExchanged() - F.GetEnergyRemoved());
		const double EnergyScale = FMath::Max(1.0, EnergyStart + F.GetEnergyProduced() + F.GetEnergyConsumed());
		TestTrue(FString::Printf(TEXT("%s: fluid heat: held = start + carried in - carried out + exchanged - removed (off by %.3e J)"), When, EnergyOff), FMath::Abs(EnergyOff) <= 1.0e-9 * EnergyScale);
		const double QuantityOff = B.GetQuantityPushed() - (B.GetQuantityPopped() + B.GetQuantityRemoved() + B.GetQuantityHeld());
		TestTrue(FString::Printf(TEXT("%s: lots: pushed = popped + removed + held (off by %.3e)"), When, QuantityOff), FMath::Abs(QuantityOff) <= 1.0e-9 * FMath::Max(1.0, B.GetQuantityPushed()));
		TestEqual(FString::Printf(TEXT("%s: lot count: pushed = popped + removed + held"), When), B.GetLotsPushed(), B.GetLotsPopped() + B.GetLotsRemoved() + B.CountLotsHeld());
	};

	for (int32 Tick = 0; Tick < 40; ++Tick)
	{
		HostileDrive(World, S, Tick);
	}
	Books(TEXT("Before any removal"));
	TestEqual(TEXT("Nothing is counted as removed yet"), F.GetVolumeRemoved() + F.GetEnergyRemoved() + B.GetQuantityRemoved(), 0.0);

	// A pipe with hot fluid in it, a tank with what it holds (and its two pipes), and a belt with lots on it.
	const double PipeVolume = F.GetSegment(S.HotPipe).Volume;
	const double TankVolume = F.GetNode(S.Tank).Volume;
	const double TankPipes = F.GetSegment(S.FeedPipe).Volume + F.GetSegment(S.DrainPipe).Volume;
	World.Fluids.RemoveSegment(S.HotPipe);
	World.Fluids.RemoveSegment(S.HotPipe);  // twice: counted once
	World.Fluids.RemoveNode(S.Tank);
	TestTrue(TEXT("The tank held something"), TankVolume > 0.0);
	TestEqual(TEXT("The removed volume is the pipe, the tank and the tank's two pipes"), F.GetVolumeRemoved(), PipeVolume + TankVolume + TankPipes, 1.0e-12);
	TestTrue(TEXT("The removed fluid took its heat with it"), F.GetEnergyRemoved() > 0.0);
	TArray<FAALot> Returned;
	World.Belts.RemoveBelt(S.BeltMain, &Returned);
	double ReturnedQuantity = 0.0;
	for (const FAALot& Lot : Returned)
	{
		ReturnedQuantity += Lot.Quantity;
	}
	TestTrue(TEXT("The belt had lots on it"), Returned.Num() > 0);
	TestEqual(TEXT("The removed quantity is what the belt handed back"), B.GetQuantityRemoved(), ReturnedQuantity, 1.0e-12);
	Books(TEXT("Right after the removals"));

	// The counts survive a save, and the world goes on with its books closed.
	TArray<uint8> Saved;
	FAASimWorld Loaded;
	FString Error;
	TestTrue(FString::Printf(TEXT("The world saves and loads after the removals (%s)"), *Error), World.Save(Saved) && Loaded.Load(Saved, Error));
	TestTrue(TEXT("The loaded world has the same state, removed counts included"), Loaded.ComputeStateHash() == World.ComputeStateHash() &&
		Loaded.Fluids.GetVolumeRemoved() == F.GetVolumeRemoved() && Loaded.Fluids.GetEnergyRemoved() == F.GetEnergyRemoved() &&
		Loaded.Belts.GetQuantityRemoved() == B.GetQuantityRemoved());
	for (int32 Tick = 40; Tick < 80; ++Tick)
	{
		HostileDrive(World, S, Tick);
	}
	Books(TEXT("40 ticks after the removals"));
	return true;
}

/**
 * A belt record in a save is 48 bytes, and loading used to make room for as many lots as the record
 * said it holds (up to 65,536, about 6.5 MB) whatever its length. Now a live belt must have the
 * slots its length gives it, and all belts together stay within AALimits::MaxTotalBeltSlots, when
 * they are added and when they are loaded.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileBeltSlotsTest, "AASim.Hostile.BeltSlotsAreBounded", AASimTests::Flags)
bool FAAHostileBeltSlotsTest::RunTest(const FString& Parameters)
{
	HostileExpectEngineLoadErrors(*this);
	// A belt of 1234 m at one lot per metre: its slot count, 1234, is easy to find in the save.
	FAASimWorld World;
	World.Belts.Init(1.0);
	const int32 In = World.Belts.AddInput(1);
	const int32 Out = World.Belts.AddOutput(1);
	const int32 Belt = World.Belts.AddBelt(In, Out, LotsPerMinute(60.0), 1234.0);
	TestTrue(TEXT("The belt is accepted and holds 1234 lots"), Belt >= 0 && World.Belts.GetBelt(Belt).NumSlots == 1234);
	TArray<uint8> Good;
	TestTrue(TEXT("Save succeeds"), World.Save(Good));
	const int32 Slots = 1234;
	int32 Found = 0;
	int32 Refused = 0;
	for (int32 Offset = HostileHeaderBytes; Offset + 4 <= Good.Num() - HostileTrailerBytes; ++Offset)
	{
		if (FMemory::Memcmp(Good.GetData() + Offset, &Slots, sizeof(int32)) != 0)
		{
			continue;
		}
		++Found;
		for (const int32 Claimed : { 65536, 1233, 1235, 1 })
		{
			TArray<uint8> Bytes = Good;
			FMemory::Memcpy(Bytes.GetData() + Offset, &Claimed, sizeof(int32));
			HostileReseal(Bytes);
			FAASimWorld Loaded;
			FString Error;
			Refused += !Loaded.Load(Bytes, Error) && HostileRefusedCleanly(Loaded, Error) ? 1 : 0;
		}
	}
	TestEqual(TEXT("The slot count is in the save once"), Found, 1);
	TestEqual(TEXT("A save that claims another slot count for the belt is refused"), Refused, 4 * Found);

	// All belts together: 64 of the longest belts are the limit, the 65th is refused. (About 450 MB for a moment.)
	FAABeltSystem Belts;
	Belts.Init(1.0);
	const int32 Hub = Belts.AddMerger();
	const int32 End = Belts.AddOutput(1);
	const int32 PerBelt = AALimits::MaxSlotsPerBelt;
	const int32 Most = static_cast<int32>(AALimits::MaxTotalBeltSlots / PerBelt);
	int32 Accepted = 0;
	for (int32 Index = 0; Index < Most + 4; ++Index)
	{
		Accepted += Belts.AddBelt(Belts.AddJunction(), Hub, LotsPerMinute(60.0), static_cast<double>(PerBelt)) >= 0 ? 1 : 0;
	}
	TestEqual(TEXT("Belts are accepted up to the limit on all slots together"), Accepted, Most);
	TestEqual(TEXT("...and then even a short one is refused"), Belts.AddBelt(Hub, End, LotsPerMinute(60.0), 1.0), -1);
	Belts.RemoveBelt(0);
	TestTrue(TEXT("Removing a belt makes room again"), Belts.AddBelt(Hub, End, LotsPerMinute(60.0), 1.0) >= 0);
	return true;
}

/**
 * No cell below 0 K, by conduction too. At the longest step that needs no substeps the six conduction
 * coefficients of a cell add up to 1, and rounded to float they can add up to a hair more: a warm
 * cell among cells at 0 K would then end a hair below 0 K, and the save of such a world would be
 * refused. Isolated warm cells of many sizes in a block at 0 K, stepped at exactly that limit.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileConductionFloorTest, "AASim.Hostile.ConductionAtTheLimitStaysAboveZero", AASimTests::Flags)
bool FAAHostileConductionFloorTest::RunTest(const FString& Parameters)
{
	FAAMaterialTable Materials;
	if (!LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	const FAACellBox Room = HostileBox(0, 0, 0, 16, 16, 16);
	const TCHAR* Names[] = { TEXT("copper"), TEXT("steel"), TEXT("air"), TEXT("insulation") };
	for (const TCHAR* Name : Names)
	{
		// One material only, so that it is the one the stability limit is worked out from.
		FAAMaterialTable One;
		One.Add(Materials[Materials.Find(Name)]);
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		Params.BuoyancyDiffusivity = 0.0f;
		for (int32 Shorter = 0; Shorter < 4; ++Shorter)
		{
			FAASimWorld World;
			World.Heat.Init(One, Params);
			World.Heat.EnsureChunks(Room);
			World.Heat.SetTemperature(Room, 0.0f);
			const float Warm[] = { 1.0e-30f, 1.0e-12f, 1.0e-3f, 1.0f, 263.15f, 5000.0f, AALimits::MaxTemperature };
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Warm); ++Index)
			{
				const FIntVector Cell(2 + 2 * Index, 3 + (Index * 5) % 11, 2 + (Index * 7) % 13);
				World.Heat.SetTemperature(FAACellBox(Cell, Cell + FIntVector(1, 1, 1)), Warm[Index]);
			}
			// The longest step that needs no substeps, and the next few floats below it.
			float Dt = FloatAtMost(World.Heat.GetMaxStableDt());
			for (int32 Step = 0; Step < Shorter; ++Step)
			{
				Dt = std::nextafter(Dt, 0.0f);
			}
			if (Dt > AALimits::MaxStepSeconds)
			{
				continue;  // a material this slow has its limit beyond the longest step there is
			}
			float Lowest = 0.0f;
			bool bFinite = true;
			for (int32 Tick = 0; Tick < 100; ++Tick)
			{
				World.Step(Dt);
				for (int32 Z = 0; Z < 16; ++Z)
				{
					for (int32 Y = 0; Y < 16; ++Y)
					{
						for (int32 X = 0; X < 16; ++X)
						{
							const float T = World.Heat.GetTemperature(FIntVector(X, Y, Z));
							bFinite &= FMath::IsFinite(T);
							Lowest = FMath::Min(Lowest, T);
						}
					}
				}
			}
			TestEqual(TEXT("The steps were taken, one conduction substep each"), World.Heat.GetStats().Substeps, 1);
			TestTrue(FString::Printf(TEXT("%s, dt %.9g s: every cell stays finite"), Name, Dt), bFinite);
			TestTrue(FString::Printf(TEXT("%s, dt %.9g s: no cell goes below 0 K (lowest %g K)"), Name, Dt, Lowest), Lowest >= 0.0f);
			TArray<uint8> Saved;
			FAASimWorld Loaded;
			FString Error;
			TestTrue(FString::Printf(TEXT("%s, dt %.9g s: the world saves and loads (%s)"), Name, Dt, *Error), World.Save(Saved) && Loaded.Load(Saved, Error));
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
