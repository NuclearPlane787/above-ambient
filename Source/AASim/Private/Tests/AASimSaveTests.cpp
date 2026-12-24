#include "AASimWorld.h"
#include "AASimScenarios.h"
#include "AASimTestCommon.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	using namespace AASimTests;

	FAACellBox SBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	/** Handles of the things the test pokes while the world runs. */
	struct FScene
	{
		int32 BeltInput = -1;
		int32 BeltOutputA = -1;
		int32 BeltOutputB = -1;
		int32 WaterSource = -1;
		int32 WaterSink = -1;
	};

	/** A world that uses every part of the sim at once: heat, machines, fluids, exchangers, compositions, belts. */
	bool BuildScene(FAutomationTestBase& Test, FAASimWorld& World, FScene& Scene)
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

		// Heat: 6 x 2 chunks with a floor, a copper block and three machines at one end, so the far end
	// sleeps. Sleeping and threads on.
		FAAHeatParams Params;
		World.Heat.Init(Materials, Params);
		World.Heat.EnsureChunks(SBox(0, 0, 0, 96, 32, 16));
		World.Heat.SetMaterial(SBox(0, 0, 0, 96, 32, 1), Materials.Find(TEXT("concrete")));
		World.Heat.SetMaterial(SBox(20, 4, 1, 22, 12, 3), Materials.Find(TEXT("copper")));
		World.Heat.SetTemperature(SBox(20, 4, 1, 22, 12, 3), 330.0f);
		const int32 Body = AAScenarios::FindMachineBody(Materials);
		World.Heat.AddMachine(SBox(6, 6, 1, 8, 8, 3), 30000.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body);
		World.Heat.AddMachine(SBox(15, 20, 1, 17, 22, 3), 42000.0f, 300.0f, 300.0f, 285.0f, Body);  // spans two chunks; low limits, so it trips and restarts
		World.Heat.AddMachine(SBox(9, 6, 1, 11, 8, 3), 18000.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body);

		// Fluids: a coolant loop on the first machine, and a water line with a tank and a composition.
		World.Fluids.Init(Fluids);
		const int32 Oil = Fluids.Find(TEXT("coolant_oil"));
		const int32 A = World.Fluids.AddJunction(Oil, 0.0);
		const int32 B = World.Fluids.AddJunction(Oil, 0.0);
		const int32 C = World.Fluids.AddJunction(Oil, 3.0);
		World.Fluids.AddPump(A, B, 45.0, 10.0);
		const int32 Hot = World.Fluids.AddPipe(B, C, 90.0, 12.0);
		const int32 Cool = World.Fluids.AddPipe(C, A, 90.0, 12.0);
		World.AddHeatExchanger(Hot, SBox(6, 6, 1, 8, 8, 3), 200.0, 2.0);
		World.AddRadiator(Cool, 300.0, 4.0);

		const int32 Water = Fluids.Find(TEXT("water"));
		Scene.WaterSource = World.Fluids.AddSource(Water, 0.0, 90.0, 12.0, 285.0);
		const FAACompositionPart HardWater[] = { { 9, 0.97 }, { 5, 0.03 } };
		World.Fluids.SetNodeComposition(Scene.WaterSource, FAAComposition::Make(HardWater));
		const int32 Junction = World.Fluids.AddJunction(Water, 0.0);
		const int32 Tank = World.Fluids.AddBuffer(Water, 4.0, 6.0, 1.5, 300.0);
		Scene.WaterSink = World.Fluids.AddSink(Water, 0.0, 70.0);
		const int32 SecondSink = World.Fluids.AddSink(Water, 4.0, 40.0);
		World.Fluids.AddPipe(Scene.WaterSource, Junction, 120.0, 8.0);
		World.Fluids.AddPipe(Junction, Tank, 80.0, 6.0);
		World.Fluids.AddPipe(Tank, Scene.WaterSink, 80.0, 6.0);
		World.Fluids.AddPipe(Junction, SecondSink, 50.0, 9.0);

		// Belts: a line into a splitter with two outputs.
		World.Belts.Init(1.0);
		Scene.BeltInput = World.Belts.AddInput(2);
		const int32 Mid = World.Belts.AddJunction();
		const int32 Splitter = World.Belts.AddSplitter();
		Scene.BeltOutputA = World.Belts.AddOutput(3);
		Scene.BeltOutputB = World.Belts.AddOutput(3);
		World.Belts.AddBelt(Scene.BeltInput, Mid, LotsPerMinute(110.0), 7.0);
		World.Belts.AddBelt(Mid, Splitter, LotsPerMinute(95.0), 5.0);
		World.Belts.AddBelt(Splitter, Scene.BeltOutputA, LotsPerMinute(60.0), 6.0);
		World.Belts.AddBelt(Splitter, Scene.BeltOutputB, LotsPerMinute(60.0), 9.0);
		return true;
	}

	/** One tick: what the outside world does (the same for every run, decided by the tick number), then a step. */
	void DriveAndStep(FAASimWorld& World, const FScene& Scene, int32 TickIndex)
	{
		FAALot Lot;
		Lot.Quantity = 1.0 + (TickIndex % 7);
		const FAACompositionPart Parts[] = { { 1, 0.5 + 0.01 * (TickIndex % 11) }, { 4, 0.4 }, { 3, 0.05 } };
		Lot.Composition = FAAComposition::Make(Parts);
		World.Belts.PushInput(Scene.BeltInput, Lot);

		FAALot Taken;
		while (World.Belts.PopOutput(Scene.BeltOutputA, Taken))
		{
		}
		if (TickIndex % 3 == 0)
		{
			World.Belts.PopOutput(Scene.BeltOutputB, Taken);  // the second output is emptied slowly, so it backs up
		}
		if (TickIndex == 250)
		{
			World.Belts.SetOutputBlocked(Scene.BeltOutputA, true);
		}
		if (TickIndex == 520)
		{
			World.Belts.SetOutputBlocked(Scene.BeltOutputA, false);
		}
		if (TickIndex == 300)
		{
			World.Fluids.SetNodeRate(Scene.WaterSource, 40.0);  // too little: the tank drains
		}
		if (TickIndex == 700)
		{
			World.Fluids.SetNodeEnabled(Scene.WaterSink, false);
		}
		if (TickIndex == 450)
		{
			World.Heat.SetMachineEnabled(2, false);
		}
		World.Step(0.1f);
	}
}

/**
 * Save, load, then step N ticks gives bitwise the same result as stepping N ticks without saving.
 * Tolerance: none. The state hashes are equal, and so is every byte of a second save taken at the end.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveContinuesTest, "AASim.Save.ContinuesBitwise", AASimTests::Flags)
bool FAASaveContinuesTest::RunTest(const FString& Parameters)
{
	const int32 SaveAt = 400;
	const int32 Total = 1000;

	// Run A: save part-way, keep going.
	FAASimWorld WorldA;
	FScene SceneA;
	if (!BuildScene(*this, WorldA, SceneA))
	{
		return false;
	}
	for (int32 Tick = 0; Tick < SaveAt; ++Tick)
	{
		DriveAndStep(WorldA, SceneA, Tick);
	}
	TArray<uint8> Saved;
	TestTrue(TEXT("Save succeeds"), WorldA.Save(Saved));
	const uint64 HashAtSave = WorldA.ComputeStateHash();
	const FAAHeatStats StatsAtSave = WorldA.Heat.GetStats();
	for (int32 Tick = SaveAt; Tick < Total; ++Tick)
	{
		DriveAndStep(WorldA, SceneA, Tick);
	}
	TArray<uint8> EndA;
	WorldA.Save(EndA);

	// Run B: load the save into a fresh world, run the same remaining ticks.
	FAASimWorld WorldB;
	FString Error;
	TestTrue(TEXT("Load succeeds"), WorldB.Load(Saved, Error));
	TestTrue(TEXT("Load reports no error"), Error.IsEmpty());
	TestEqual(TEXT("The loaded world has the state that was saved"), WorldB.ComputeStateHash(), HashAtSave);
	TestEqual(TEXT("The loaded world has the tick count that was saved"), WorldB.GetTickCount(), static_cast<uint64>(SaveAt));
	TArray<uint8> SavedAgain;
	WorldB.Save(SavedAgain);
	TestTrue(TEXT("Saving the loaded world gives the same bytes"), SavedAgain == Saved);
	for (int32 Tick = SaveAt; Tick < Total; ++Tick)
	{
		DriveAndStep(WorldB, SceneA, Tick);
	}
	TArray<uint8> EndB;
	WorldB.Save(EndB);

	// Run C: never saved at all.
	FAASimWorld WorldC;
	FScene SceneC;
	BuildScene(*this, WorldC, SceneC);
	for (int32 Tick = 0; Tick < Total; ++Tick)
	{
		DriveAndStep(WorldC, SceneC, Tick);
	}

	const FAAHeatStats Stats = WorldA.Heat.GetStats();
	AddInfo(FString::Printf(TEXT("save after %d ticks: %d bytes (%d chunks of which %d asleep, %d machines, %d fluid segments, %d belts, %lld lots held); hash after %d ticks %016llx"),
		SaveAt, Saved.Num(), StatsAtSave.NumChunks, StatsAtSave.NumAsleep, Stats.NumMachines, WorldA.Fluids.NumSegments(), WorldA.Belts.NumBelts(),
		WorldA.Belts.CountLotsHeld(), Total, WorldA.ComputeStateHash()));
	TestEqual(TEXT("Save, load, step N: same state hash as stepping on without loading"), WorldB.ComputeStateHash(), WorldA.ComputeStateHash());
	TestTrue(TEXT("...and the same bytes when saved again"), EndA == EndB);
	TestEqual(TEXT("Saving has no side effect: a run that never saved has the same state"), WorldC.ComputeStateHash(), WorldA.ComputeStateHash());

	// The scene really exercised everything.
	TestTrue(TEXT("Heat: a machine tripped along the way"), WorldA.Heat.GetMachine(1).TripCount >= 1);
	TestTrue(TEXT("Heat: machines made heat"), WorldA.Heat.GetEnergyFromMachines() > 0.0);
	TestTrue(TEXT("Fluids: water was delivered"), WorldA.Fluids.GetVolumeConsumed() > 0.0);
	TestTrue(TEXT("Exchangers: the radiator gave off heat"), WorldA.GetEnergyRadiated() != 0.0);
	TestTrue(TEXT("Belts: lots were delivered"), WorldA.Belts.GetLotsPopped() > 100);
	TestTrue(TEXT("Belts: lots were on the belts when saved"), WorldB.Belts.GetLotsPushed() > 0);
	TestTrue(TEXT("Heat: some chunks were asleep and some awake when saved"), StatsAtSave.NumAsleep > 0 && StatsAtSave.NumAwake > 0);
	return true;
}

/**
 * Loading an unknown version fails cleanly, and so does anything else that is not a good save.
 * "Cleanly": Load returns false with a reason, nothing crashes, and the world is left empty and usable.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveRefusesTest, "AASim.Save.RefusesBadData", AASimTests::Flags)
bool FAASaveRefusesTest::RunTest(const FString& Parameters)
{
	FAASimWorld Source;
	FScene Scene;
	if (!BuildScene(*this, Source, Scene))
	{
		return false;
	}
	for (int32 Tick = 0; Tick < 50; ++Tick)
	{
		DriveAndStep(Source, Scene, Tick);
	}
	TArray<uint8> Good;
	TestTrue(TEXT("Save succeeds"), Source.Save(Good));
	const uint64 GoodHash = Source.ComputeStateHash();

	auto ExpectRefused = [&](const TArray<uint8>& Bytes, const TCHAR* What, const TCHAR* MustMention)
	{
		FAASimWorld World;
		FScene Unused;
		BuildScene(*this, World, Unused);  // start from a world that has things in it
		FString Error;
		const bool bLoaded = World.Load(Bytes, Error);
		TestFalse(FString::Printf(TEXT("%s: Load returns false"), What), bLoaded);
		TestTrue(FString::Printf(TEXT("%s: a reason is given (%s)"), What, *Error), !Error.IsEmpty());
		if (MustMention != nullptr)
		{
			TestTrue(FString::Printf(TEXT("%s: the reason mentions '%s' (%s)"), What, MustMention, *Error), Error.Contains(MustMention));
		}
		TestTrue(FString::Printf(TEXT("%s: the world is left empty"), What),
			World.GetTickCount() == 0 && !World.Heat.IsInitialized() && World.Heat.GetStats().NumChunks == 0 &&
			World.Fluids.NumNodes() == 0 && World.Belts.NumBelts() == 0 && World.NumExchangers() == 0);
		World.Step(0.1f);  // and can still be stepped
		TestEqual(FString::Printf(TEXT("%s: the empty world still steps"), What), World.GetTickCount(), static_cast<uint64>(1));
	};

	// An unknown version: the version is the 32-bit number after the 4-byte tag.
	for (const uint32 Version : { 0u, 1u, FAASimWorld::SaveVersion - 1u, FAASimWorld::SaveVersion + 1u, 999u, 0xFFFFFFFFu })
	{
		TArray<uint8> Bytes = Good;
		FMemory::Memcpy(Bytes.GetData() + 4, &Version, sizeof(uint32));
		ExpectRefused(Bytes, *FString::Printf(TEXT("version %u"), Version), TEXT("version"));
	}

	// Not a save at all.
	ExpectRefused(TArray<uint8>(), TEXT("empty data"), nullptr);
	TArray<uint8> WrongTag = Good;
	WrongTag[0] = 'X';
	ExpectRefused(WrongTag, TEXT("wrong tag"), nullptr);
	TArray<uint8> Text;
	Text.Append(reinterpret_cast<const uint8*>("{ \"this\": \"is not a save\" }"), 27);
	ExpectRefused(Text, TEXT("a text file"), nullptr);

	// Cut short, at many places.
	for (const int32 Length : { 1, 3, 4, 8, 15, 16, 17, 100, Good.Num() / 3, Good.Num() / 2, Good.Num() - 9, Good.Num() - 1 })
	{
		TArray<uint8> Bytes(Good.GetData(), Length);
		ExpectRefused(Bytes, *FString::Printf(TEXT("cut to %d bytes"), Length), nullptr);
	}

	// Extra bytes on the end.
	TArray<uint8> Longer = Good;
	Longer.Add(0);
	ExpectRefused(Longer, TEXT("one extra byte"), nullptr);

	// Damaged: one bit flipped in the body, at several places.
	for (const int32 Offset : { 16, 40, Good.Num() / 4, Good.Num() / 2, Good.Num() - 20, Good.Num() - 1 })
	{
		TArray<uint8> Bytes = Good;
		Bytes[Offset] ^= 0x10;
		ExpectRefused(Bytes, *FString::Printf(TEXT("bit flipped at byte %d"), Offset), TEXT("damaged"));
	}

	// After a refused load, a good one still works.
	FAASimWorld World;
	FString Error;
	TArray<uint8> Bad = Good;
	const uint32 Unknown = FAASimWorld::SaveVersion + 100;  // a version this build does not know (it was a fixed 7 until 7 became real)
	FMemory::Memcpy(Bad.GetData() + 4, &Unknown, sizeof(uint32));
	TestFalse(TEXT("Refused first"), World.Load(Bad, Error));
	TestTrue(TEXT("Then a good save loads"), World.Load(Good, Error));
	TestEqual(TEXT("...into the saved state"), World.ComputeStateHash(), GoodHash);
	TestEqual(TEXT("The format version is 10"), FAASimWorld::SaveVersion, 10u);
	return true;
}

/** Saving to a file and loading it back, and an empty world. Tolerance: none. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveFileTest, "AASim.Save.FileRoundTrip", AASimTests::Flags)
bool FAASaveFileTest::RunTest(const FString& Parameters)
{
	// An empty world saves and loads.
	FAASimWorld Empty;
	Empty.Step(0.1f);
	Empty.Step(0.1f);
	TArray<uint8> EmptyBytes;
	TestTrue(TEXT("An empty world saves"), Empty.Save(EmptyBytes));
	FAASimWorld EmptyAgain;
	FString Error;
	TestTrue(TEXT("...and loads"), EmptyAgain.Load(EmptyBytes, Error));
	TestEqual(TEXT("...with its tick count"), EmptyAgain.GetTickCount(), static_cast<uint64>(2));
	TestEqual(TEXT("...and the same state"), EmptyAgain.ComputeStateHash(), Empty.ComputeStateHash());

	// Through a file.
	FAASimWorld World;
	FScene Scene;
	if (!BuildScene(*this, World, Scene))
	{
		return false;
	}
	for (int32 Tick = 0; Tick < 120; ++Tick)
	{
		DriveAndStep(World, Scene, Tick);
	}
	const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AASimTests"), TEXT("roundtrip.aasw"));
	TestTrue(TEXT("SaveToFile succeeds"), World.SaveToFile(Path, Error));
	TestTrue(TEXT("The file exists"), IFileManager::Get().FileExists(*Path));

	FAASimWorld Loaded;
	TestTrue(TEXT("LoadFromFile succeeds"), Loaded.LoadFromFile(Path, Error));
	TestEqual(TEXT("The file gives back the saved state"), Loaded.ComputeStateHash(), World.ComputeStateHash());
	for (int32 Tick = 120; Tick < 240; ++Tick)
	{
		DriveAndStep(World, Scene, Tick);
		DriveAndStep(Loaded, Scene, Tick);
	}
	TestEqual(TEXT("...and the two then stay in step"), Loaded.ComputeStateHash(), World.ComputeStateHash());

	IFileManager::Get().Delete(*Path);
	FAASimWorld Missing;
	TestFalse(TEXT("A missing file is refused"), Missing.LoadFromFile(Path, Error));
	TestTrue(TEXT("...with a reason"), !Error.IsEmpty());
	return true;
}

namespace
{
	constexpr int32 TestedHeaderBytes = 16;   // tag, version, body length
	constexpr int32 SaveTrailerBytes = 8;   // checksum

	/** Makes a changed save look undamaged from outside: sets the body length and the checksum again. */
	void Reseal(TArray<uint8>& Bytes)
	{
		const uint64 Length = static_cast<uint64>(Bytes.Num() - TestedHeaderBytes - SaveTrailerBytes);
		FMemory::Memcpy(Bytes.GetData() + 8, &Length, sizeof(uint64));
		uint64 Hash = 14695981039346656037ull;
		for (uint64 Index = 0; Index < Length; ++Index)
		{
			Hash ^= Bytes[TestedHeaderBytes + Index];
			Hash *= 1099511628211ull;
		}
		FMemory::Memcpy(Bytes.GetData() + TestedHeaderBytes + Length, &Hash, sizeof(uint64));
	}

	/** A small world with every kind of thing in it, in one heat chunk, so that most of a save is structure. */
	bool BuildSmallScene(FAutomationTestBase& Test, FAASimWorld& World)
	{
		FAAMaterialTable Materials;
		FAAFluidTable Fluids;
		FString Error;
		if (!LoadFastMaterials(Test, Materials) || !LoadFastFluids(Fluids, Error))
		{
			return false;
		}
		World.Heat.Init(Materials, FAAHeatParams());
		World.Heat.EnsureChunks(SBox(0, 0, 0, 16, 16, 16));
		World.Heat.SetMaterial(SBox(0, 0, 0, 16, 16, 1), Materials.Find(TEXT("concrete")));
		const int32 Body = AAScenarios::FindMachineBody(Materials);
		World.Heat.AddMachine(SBox(4, 4, 1, 6, 6, 3), 20000.0f, AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body);
		World.Heat.AddMachine(SBox(10, 10, 1, 12, 12, 3), 9000.0f, 300.0f, 300.0f, 285.0f, Body);

		World.Fluids.Init(Fluids);
		const int32 Oil = Fluids.Find(TEXT("coolant_oil"));
		const int32 A = World.Fluids.AddJunction(Oil, 0.0);
		const int32 B = World.Fluids.AddJunction(Oil, 2.0);
		World.Fluids.AddPump(A, B, 30.0, 10.0);
		const int32 Back = World.Fluids.AddPipe(B, A, 60.0, 10.0);
		World.AddHeatExchanger(Back, SBox(4, 4, 1, 6, 6, 3), 150.0, 2.0);
		World.AddRadiator(Back, 200.0, 3.0);
		const int32 Water = Fluids.Find(TEXT("water"));
		const int32 Source = World.Fluids.AddSource(Water, 0.0, 60.0, 10.0, 290.0);
		const FAACompositionPart Hard[] = { { 9, 0.98 }, { 5, 0.02 } };
		World.Fluids.SetNodeComposition(Source, FAAComposition::Make(Hard));
		const int32 Tank = World.Fluids.AddBuffer(Water, 3.0, 5.0, 1.0, 300.0);
		const int32 Sink = World.Fluids.AddSink(Water, 0.0, 40.0);
		World.Fluids.AddPipe(Source, Tank, 80.0, 6.0);
		World.Fluids.AddPipe(Tank, Sink, 80.0, 6.0);

		World.Belts.Init(1.0);
		const int32 In = World.Belts.AddInput(2);
		const int32 Splitter = World.Belts.AddSplitter();
		const int32 OutA = World.Belts.AddOutput(2);
		const int32 OutB = World.Belts.AddOutput(2);
		World.Belts.AddBelt(In, Splitter, LotsPerMinute(120.0), 4.0);
		World.Belts.AddBelt(Splitter, OutA, LotsPerMinute(60.0), 3.0);
		World.Belts.AddBelt(Splitter, OutB, LotsPerMinute(60.0), 5.0);
		for (int32 Tick = 0; Tick < 80; ++Tick)
		{
			FAALot Lot;
			Lot.Quantity = 1.0 + Tick % 3;
			const FAACompositionPart Parts[] = { { 1, 0.7 }, { 4, 0.3 } };
			Lot.Composition = FAAComposition::Make(Parts);
			World.Belts.PushInput(In, Lot);
			if (Tick % 4 == 0)
			{
				World.Belts.PopOutput(OutA, Lot);
			}
			World.Step(0.1f);
		}
		return true;
	}
}

/**
 * Damaged contents behind a correct checksum. The checksum catches accidents; this test is for
 * everything behind it: 20,000 saves each changed in one to three places (a flipped bit; a count,
 * index or number replaced by an extreme value or NaN; the body cut short) and then given a correct
 * length and checksum again. Load must either refuse the save (with a reason, leaving an empty
 * world) or give a world that can be stepped and saved. It must never crash or hang.
 * Caps: 20,000 saves and 60 seconds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveDamagedTest, "AASim.Save.SurvivesDamagedContents", AASimTests::Flags)
bool FAASaveDamagedTest::RunTest(const FString& Parameters)
{
	// The engine itself reports some kinds of damage as errors in the log. They are expected here.
	AddExpectedError(TEXT("Invalid boolean encountered"), EAutomationExpectedErrorFlags::Contains, 0);
	AddExpectedError(TEXT("String is too large"), EAutomationExpectedErrorFlags::Contains, 0);
	AddExpectedError(TEXT("Archive is corrupted"), EAutomationExpectedErrorFlags::Contains, 0);

	FAASimWorld Source;
	if (!BuildSmallScene(*this, Source))
	{
		return false;
	}
	TArray<uint8> Good;
	TestTrue(TEXT("Save succeeds"), Source.Save(Good));
	const int32 BodyBytes = Good.Num() - TestedHeaderBytes - SaveTrailerBytes;

	// Resealing an unchanged save changes nothing, so the helper matches the real format.
	{
		TArray<uint8> Same = Good;
		Reseal(Same);
		TestTrue(TEXT("Resealing an unchanged save gives the same bytes"), Same == Good);
	}

	// Where the structure is: everything except the block of cell data in the middle of the heat part.
	// The heat world comes first in the body, after 24 bytes of counters; its cells sit between its
	// settings and its machines.
	const int32 CellBlockBytes = 16 * 16 * 16 * (4 + 4 + 1);
	const int32 HeadBytes = FMath::Min(700, BodyBytes);
	const int32 TailStart = FMath::Clamp(HeadBytes + CellBlockBytes - 300, 0, BodyBytes - 1);

	const int32 IntValues[] = { 0, 1, -1, 2, 255, 65536, 1 << 20, 1 << 24, MAX_int32, MIN_int32, MAX_int32 - 1, -2 };
	const double DoubleValues[] = { 0.0, -1.0, 1.0e300, -1.0e300, 1.0e-300, TNumericLimits<double>::Max(),
		std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN() };
	const float FloatValues[] = { 0.0f, -1.0f, 1.0e30f, -1.0e30f, 1.0e-30f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN() };

	FRandomStream Random(20261219);
	const int32 MaxSaves = 20000;
	const double MaxSeconds = 60.0;
	const double StartSeconds = FPlatformTime::Seconds();
	int32 Tried = 0;
	int32 Refused = 0;
	int32 Loaded = 0;
	int32 BadRefusals = 0;
	for (; Tried < MaxSaves && FPlatformTime::Seconds() - StartSeconds < MaxSeconds; ++Tried)
	{
		TArray<uint8> Bytes = Good;
		const int32 Changes = 1 + Random.RandHelper(3);
		for (int32 Change = 0; Change < Changes; ++Change)
		{
			const int32 Body = Bytes.Num() - TestedHeaderBytes - SaveTrailerBytes;
			if (Body < 16)
			{
				break;
			}
			// Three in four changes go where the structure is, the rest anywhere.
			int32 Offset = Random.RandHelper(Body - 8);
			const int32 Where = Random.RandHelper(4);
			if (Where == 0 && HeadBytes > 8)
			{
				Offset = Random.RandHelper(FMath::Min(HeadBytes, Body) - 8);
			}
			else if (Where <= 2 && TailStart < Body - 8)
			{
				Offset = TailStart + Random.RandHelper(Body - 8 - TailStart);
			}
			uint8* At = Bytes.GetData() + TestedHeaderBytes + Offset;
			switch (Random.RandHelper(6))
			{
			case 0:
				*At ^= static_cast<uint8>(1 << Random.RandHelper(8));
				break;
			case 1:
			case 2:
				FMemory::Memcpy(At, &IntValues[Random.RandHelper(UE_ARRAY_COUNT(IntValues))], sizeof(int32));
				break;
			case 3:
				FMemory::Memcpy(At, &DoubleValues[Random.RandHelper(UE_ARRAY_COUNT(DoubleValues))], sizeof(double));
				break;
			case 4:
				FMemory::Memcpy(At, &FloatValues[Random.RandHelper(UE_ARRAY_COUNT(FloatValues))], sizeof(float));
				break;
			default:
				// Cut the body short here (the trailer is put back by Reseal).
				Bytes.SetNum(TestedHeaderBytes + Offset + SaveTrailerBytes);
				break;
			}
		}
		Reseal(Bytes);

		FAASimWorld World;
		FString Error;
		if (World.Load(Bytes, Error))
		{
			++Loaded;
			World.Step(0.1f);
			World.Step(0.1f);
			TArray<uint8> Again;
			World.Save(Again);
		}
		else
		{
			++Refused;
			const bool bClean = !Error.IsEmpty() && World.GetTickCount() == 0 && World.Heat.GetStats().NumChunks == 0 &&
				World.Fluids.NumNodes() == 0 && World.Belts.NumBelts() == 0 && World.NumExchangers() == 0;
			BadRefusals += bClean ? 0 : 1;
		}
	}
	AddInfo(FString::Printf(TEXT("%d damaged saves of %d bytes: %d refused, %d loaded and stepped, in %.1f s"),
		Tried, Good.Num(), Refused, Loaded, FPlatformTime::Seconds() - StartSeconds));
	TestEqual(TEXT("All the damaged saves were tried within the time cap"), Tried, MaxSaves);
	TestEqual(TEXT("Every refusal gave a reason and left an empty world"), BadRefusals, 0);
	TestTrue(TEXT("Some damage was caught by the checks behind the checksum"), Refused > 100);
	TestTrue(TEXT("Some damage was harmless and the world went on"), Loaded > 100);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
