// Hostile inputs for machines, fires, recipe lists and stores (spec 004, A5 to A7), in the manner of
// AASimHostileTests.cpp: nothing may crash, hang, or let a NaN or an infinity in. Bad input is
// refused, and what was refused has changed nothing. All of it runs on the toy workshop of
// AASimProcessTestCommon.h, whose saves are small enough to damage every byte.

#include "AASimLot.h"
#include "AASimProcess.h"
#include "AASimProcessTestCommon.h"
#include "AASimWorld.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	using namespace AASimTests;

	/** Everything the process system can hold at once: stores, lists, batches in hand, part of a piece, fires, hearths, free indices. */
	struct FBusyWorkshop
	{
		int32 Store = -1;
		int32 Bench = -1;    // at the store
		int32 Oven = -1;     // at the store
		int32 ByHand = -1;   // an oven without a store
		int32 Heater = -1;

		bool Build(const FToyWorkshop& T, FAutomationTestBase& Test, FAASimWorld& World)
		{
			if (!T.Init(Test, World))
			{
				return false;
			}
			FAAProcessSystem& P = World.Processes;
			const int32 Gone = P.AddStore();
			Store = P.AddStore();
			T.Put(World, Store, T.Clump, 40.0, 310.0);
			T.Put(World, Store, T.Mud, 25.0);
			T.Put(World, Store, T.Log, 30.0, 280.0);
			T.Put(World, Store, T.Coke, 3.0);
			Bench = T.Add(World, T.Bench, { T.Pegs, T.Grind }, Store, 0);
			const int32 Leaves = T.Add(World, T.Oven, { T.Bake }, Store, 1);
			Oven = T.Add(World, T.Oven, { T.Roast, T.Dry, T.Bake }, Store, 2);
			ByHand = T.Add(World, T.Oven, { T.Bake }, -1, 3);
			Heater = T.Add(World, T.Heater, {}, -1, 4);
			T.Offer(World, ByHand, T.Clump, 35.0);
			T.Offer(World, ByHand, T.Coke, 9.0);
			T.Offer(World, Heater, T.Log, 9.0);
			TArray<FAALot> Back;
			return Test.TestTrue(TEXT("The busy workshop is built"), Bench >= 0 && Oven >= 0 && ByHand >= 0 && Heater >= 0 && P.RemoveStore(Gone, Back) && P.RemoveMachine(World.Heat, Leaves, Back));
		}
	};
}

/**
 * The save of a busy workshop's process system with every four bytes in turn overwritten: refused, and
 * then the system is empty, or loaded, and then every number in it is one it could have had, it goes
 * on stepping, and saves and loads again.
 * Caps: one pass over the bytes, eight values each, and 60 seconds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileWorkshopSweepTest, "AASim.Hostile.WorkshopSaveSweep", AASimTests::Flags)
bool FAAHostileWorkshopSweepTest::RunTest(const FString& Parameters)
{
	AddExpectedError(TEXT("Invalid boolean encountered"), EAutomationExpectedErrorFlags::Contains, -1);
	AddExpectedError(TEXT("String is too large"), EAutomationExpectedErrorFlags::Contains, -1);
	AddExpectedError(TEXT("Archive is corrupted"), EAutomationExpectedErrorFlags::Contains, -1);
	FToyWorkshop T;
	FAASimWorld World;
	FBusyWorkshop S;
	if (!T.Load(*this) || !S.Build(T, *this, World))
	{
		return false;
	}
	RunFor(World, 93.0);
	const FAAProcessSystem& P = World.Processes;
	const FAAProcessMachine& Bench = P.GetMachine(S.Bench);
	const FAAProcessMachine& Oven = P.GetMachine(S.Oven);
	AddInfo(FString::Printf(TEXT("the workshop after 93 s: bench %lld batches, %.2f of a peg over; oven %lld batches, hearth %.0f K, %.2f kg in the firebox; stove burnt %.2f kg; %d lots in the store"),
		Bench.Batches, Bench.Outputs.Num() > 0 ? Bench.Outputs[0].Quantity + Bench.Outputs.Last().Quantity : 0.0, Oven.Batches, P.GetHearthKelvin(S.Oven), P.GetFuel(S.Oven, T.Log) + P.GetFuel(S.Oven, T.Coke),
		P.GetBurntKg(S.Heater, T.Log), P.GetStore(S.Store).Lots.Num()));
	TestTrue(TEXT("It has a free store and a free machine, a batch in hand, a hot hearth, a burning stove and a part of a peg"), !P.IsStore(0) && !P.IsMachine(1) && Bench.Batch.Num() + Oven.Batch.Num() > 0 &&
		P.GetHearthKelvin(S.Oven) > 450.0 && P.GetMachine(S.Heater).FireWatts > 0.0 && P.GetStore(S.Store).Lots.Num() >= 4 && P.GetMassInBuffers() > 0.0);

	TArray<uint8> Good;
	TArray<uint8> HeatBytes;
	{
		FMemoryWriter Writer(Good);
		TestTrue(TEXT("The process system saves"), World.Processes.Serialize(Writer, World.Heat.NumMachines()));
		FMemoryWriter HeatWriter(HeatBytes);
		TestTrue(TEXT("...and the heat world"), World.Heat.Serialize(HeatWriter));
	}
	const int32 NumHeatMachines = World.Heat.NumMachines();
	int32 Outcomes[3] = { 0, 0, 0 };  // refused, loaded and good, wrong
	int32 Reported = 0;
	// One heat world serves many tries (loading one is slow), a new one as soon as a damaged system has made it hot.
	TUniquePtr<FAAHeatWorld> Heat;
	const auto Try = [&](TArray<uint8>& Bytes, const TCHAR* What, int32 Offset)
	{
		FMemoryReader Reader(Bytes);
		Reader.ArMaxSerializeSize = Bytes.Num();  // as FAASimWorld::Load does: no string inside can claim to be longer than the save
		FAAProcessSystem Loaded;
		FString Why;
		if (!Loaded.Serialize(Reader, NumHeatMachines))
		{
			const bool bEmpty = !Loaded.IsInitialized() && Loaded.NumMachines() == 0 && Loaded.NumStores() == 0 && Loaded.GetMassIn() == 0.0 && Loaded.GetHearthJoules() == 0.0 && Loaded.AddStore() == -1;
			++Outcomes[bEmpty ? 0 : 2];
			Why = TEXT("refused, but something is left in the system");
			Reported += bEmpty ? 0 : 1;
			if (!bEmpty && Reported <= 12)
			{
				AddError(FString::Printf(TEXT("%s at byte %d: %s"), What, Offset, *Why));
			}
			return;
		}
		bool bOk = ProcessesOk(Loaded, Why);
		if (!Heat.IsValid() || Heat->GetMeanTemperature(PBox(0, 0, 0, 16, 16, 16)) > 310.0f)
		{
			Heat = MakeUnique<FAAHeatWorld>();
			FMemoryReader HeatReader(HeatBytes);
			bOk = bOk && Heat->Serialize(HeatReader);
		}
		for (int32 Step = 0; Step < 4 && bOk; ++Step)
		{
			Loaded.Step(Step == 0 ? 0.1f : 1.0f, *Heat);
			bOk = ProcessesOk(Loaded, Why) && FMath::IsFinite(Heat->GetEnergyFromMachines());
		}
		if (bOk)
		{
			// What loaded must also save and load again: no state may be reached that is a dead end.
			TArray<uint8> Again;
			FMemoryWriter Writer(Again);
			FAAProcessSystem Second;
			const bool bSaves = Loaded.Serialize(Writer, NumHeatMachines);
			FMemoryReader SecondReader(Again);
			const bool bLoads = bSaves && Second.Serialize(SecondReader, NumHeatMachines);
			bOk = bLoads && Second.ComputeStateHash() == Loaded.ComputeStateHash();
			Why = bOk ? Why : !bSaves ? TEXT("what was loaded no longer saves") : !bLoads ? TEXT("what was loaded saves, but that save does not load") : TEXT("what was loaded, saved and loaded is no longer the same");
		}
		++Outcomes[bOk ? 1 : 2];
		Reported += bOk ? 0 : 1;
		if (!bOk && Reported <= 12)
		{
			AddError(FString::Printf(TEXT("%s at byte %d: %s"), What, Offset, *Why));
		}
	};
	{
		TArray<uint8> Bytes = Good;
		Try(Bytes, TEXT("the save as it is"), 0);
		if (!TestTrue(TEXT("The save as it is loads and runs"), Outcomes[1] == 1))
		{
			return false;
		}
	}

	const double StartSeconds = FPlatformTime::Seconds();
	const double TimeCap = 60.0;
	bool bInTime = true;
	const int32 Ints[] = { -1, 0, 1, 7, MAX_int32 };
	const double Doubles[] = { NotANumber, -1.0, 1.0e300 };
	for (int32 Offset = 0; Offset + 4 <= Good.Num() && bInTime; ++Offset)
	{
		for (const int32 Value : Ints)
		{
			TArray<uint8> Bytes = Good;
			FMemory::Memcpy(Bytes.GetData() + Offset, &Value, sizeof(Value));
			if (Bytes != Good)
			{
				Try(Bytes, *FString::Printf(TEXT("the number %d"), Value), Offset);
			}
		}
		for (const double Value : Doubles)
		{
			if (Offset + 8 <= Good.Num())
			{
				TArray<uint8> Bytes = Good;
				FMemory::Memcpy(Bytes.GetData() + Offset, &Value, sizeof(Value));
				Try(Bytes, *FString::Printf(TEXT("the number %g"), Value), Offset);
			}
		}
		bInTime = FPlatformTime::Seconds() - StartSeconds < TimeCap;
	}
	// Cut short, at every length.
	int32 Short = 0;
	for (int32 Length = 0; Length < Good.Num(); ++Length)
	{
		const TArray<uint8> Bytes(Good.GetData(), Length);
		FMemoryReader Reader(Bytes);
		Reader.ArMaxSerializeSize = Bytes.Num();
		FAAProcessSystem Loaded;
		Short += Loaded.Serialize(Reader, NumHeatMachines) || Loaded.IsInitialized() ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("the workshop's save of %d bytes: %d damaged ones refused, %d loaded and sound, %d wrong; %d cut-off ones loaded; %.1f s"),
		Good.Num(), Outcomes[0], Outcomes[1], Outcomes[2], Short, FPlatformTime::Seconds() - StartSeconds));
	TestTrue(TEXT("The sweep went over every byte within its time cap"), bInTime);
	TestTrue(TEXT("...and tried many saves"), Outcomes[0] + Outcomes[1] > 20000);
	TestEqual(TEXT("No damaged save loads into a system with a number it could not have had, and none that is refused leaves anything behind"), Outcomes[2], 0);
	TestEqual(TEXT("No cut-off save loads"), Short, 0);

	// A save that points outside the heat world, or two machines at one heat machine.
	{
		FMemoryReader Reader(Good);
		FAAProcessSystem Loaded;
		TestFalse(TEXT("A save is refused for a heat world with fewer machines"), Loaded.Serialize(Reader, 2));
	}
	return true;
}

/**
 * Calls at random, good ones and the worst there are, on a busy workshop while it runs: after each of
 * them every number is sound, and the books hold throughout. What a call says went in or came out
 * is what the books of mass and heat have moved by.
 *
 * Even seeds get usable numbers only, and their books must close to 1e-11 of what went through.
 * Odd ones get NaN, infinities, 1e300, trillions of kilograms, and indices that do not exist: 1e-9 of the largest mass or heat there has been.
 * Caps: 400 seeds of 80 steps with 4 calls each, and 60 seconds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHostileWorkshopCallsTest, "AASim.Hostile.WorkshopCalls", AASimTests::Flags)
bool FAAHostileWorkshopCallsTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	if (!T.Load(*this))
	{
		return false;
	}
	const double BadDoubles[] = { NotANumber, InfiniteNumber, -InfiniteNumber, -1.0, 0.0, -0.0, 4.9e-324, 1.0e-310, 1.0e300, -1.0e300, std::numeric_limits<double>::max(), 1.0e12, 1.0e15, 1.0e-7, 0.999999, 1.0, 2.5 };
	const int32 BadInts[] = { -1, 0, 1, 2, 3, 4, 5, 7, 99, 4096, MAX_int32, MIN_int32 };
	const double StartSeconds = FPlatformTime::Seconds();
	int32 SeedsDone = 0;
	int64 Calls = 0;
	int64 Took = 0;
	int32 Reported = 0;
	double WorstMass = 0.0;
	double WorstHeat = 0.0;
	bool bAllOk = true;
	for (int32 Seed = 0; Seed < 400 && FPlatformTime::Seconds() - StartSeconds < 60.0; ++Seed)
	{
		const bool bUsable = Seed % 2 == 0;
		FRandomStream Random(40100 + Seed);
		FAASimWorld World;
		FBusyWorkshop S;
		if (!S.Build(T, *this, World))
		{
			return false;
		}
		FAAProcessSystem& P = World.Processes;
		const auto D = [&]() { return bUsable ? 0.5 * Random.RandRange(0, 60) : BadDoubles[Random.RandRange(0, UE_ARRAY_COUNT(BadDoubles) - 1)]; };
		const auto Any = [&](int32 Num) { return bUsable || Random.RandRange(0, 1) == 0 ? Random.RandRange(0, FMath::Max(0, Num - 1)) : BadInts[Random.RandRange(0, UE_ARRAY_COUNT(BadInts) - 1)]; };
		const auto Machine = [&]() { return Any(P.NumMachines()); };
		const auto Store = [&]() { return Any(P.NumStores()); };
		const auto Item = [&]() { return Any(T.Items.Num()); };
		const auto Recipe = [&]() { return Any(T.Recipes.Num()); };

		const FProcessBooks Start(World);
		double In = 0.0;        // kg handed in, less what was handed out
		double HeatIn = 0.0;    // joules that came with it, and with hearths and machine bodies
		double MostMass = Start.Mass;
		double MostHeat = FMath::Abs(Start.Energy);
		const auto Sound = [&](const FAALot& Lot) { return Lot.Quantity == 0.0 || (AALots::IsValid(Lot, T.Components.Num()) && Lot.Item >= 0 && Lot.Item < T.Items.Num()); };
		const auto Book = [&](const FAALot& Lot, double Sign)
		{
			In += Sign * T.Items.MassOf(Lot);
			HeatIn += Sign * Lot.Energy;
			MostMass = FMath::Max(MostMass, T.Items.MassOf(Lot));
			MostHeat = FMath::Max(MostHeat, FMath::Abs(Lot.Energy));
		};
		const auto MakeLot = [&]()
		{
			FAALot Lot = T.Items.MakeLot(Random.RandRange(0, T.Items.Num() - 1), 0.25 * Random.RandRange(1, 80), 250.0 + 10.0 * Random.RandRange(0, 30));
			if (!bUsable)
			{
				switch (Random.RandRange(0, 6))
				{
				case 0: Lot.Quantity = D(); break;
				case 1: Lot.Energy = D(); break;
				case 2: Lot.Item = Item(); break;
				case 3: Lot.Composition.Parts.Reset(); break;
				case 4:
				{
					FAACompositionPart Part;
					Part.Component = Any(8);
					Part.Fraction = D();
					Lot.Composition.Parts.Add(Part);
					break;
				}
				default: break;
				}
			}
			return Lot;
		};

		FString Why;
		int32 LastCall = -1;
		bool bOk = true;
		for (int32 Tick = 0; Tick < 80 && bOk; ++Tick)
		{
			for (int32 Call = 0; Call < 4 && bOk; ++Call)
			{
				LastCall = Random.RandRange(0, 13);
				const uint64 Before = P.ComputeStateHash();
				bool bTook = false;
				double Answer = 0.0;
				switch (LastCall)
				{
				case 0: bTook = P.AddStore() >= 0; break;
				case 1:
				{
					TArray<FAALot> Back;
					bTook = Random.RandRange(0, 9) == 0 && P.RemoveStore(Store(), Back);
					for (const FAALot& Lot : Back)
					{
						bOk &= Sound(Lot);
						Book(Lot, -1.0);
					}
					break;
				}
				case 2:
				case 3:
				{
					// Into a store or a machine: what went in is what is missing from the lot.
					FAALot Lot = MakeLot();
					const FAALot Whole = Lot;
					Answer = LastCall == 2 ? P.Put(Store(), Lot) : P.OfferInput(Machine(), Lot);
					bTook = Answer > 0.0;
					if (bTook)
					{
						Book(Whole, 1.0);
						Book(Lot, -1.0);
						bOk &= Sound(Lot) && FMath::Abs(Whole.Quantity - Lot.Quantity - Answer) <= 1.0e-9 * Whole.Quantity;
					}
					else
					{
						bOk &= FMemory::Memcmp(&Whole.Quantity, &Lot.Quantity, sizeof(double)) == 0 && FMemory::Memcmp(&Whole.Energy, &Lot.Energy, sizeof(double)) == 0 && Whole.Item == Lot.Item;
					}
					break;
				}
				case 4:
				case 5:
				{
					const FAALot Lot = LastCall == 4 ? P.Take(Store(), Item(), D()) : P.TakeOutput(Machine(), Any(6), D());
					bTook = Lot.Quantity > 0.0;
					bOk &= Sound(Lot);
					Answer = Lot.Quantity + Lot.Energy;
					if (LastCall == 5 && bTook && T.Items[Lot.Item].Kind == EAAItemKind::Part)
					{
						bOk &= Lot.Quantity > 1.0e9 || IsWhole(Lot.Quantity);
					}
					Book(Lot, -1.0);
					break;
				}
				case 6: bTook = P.LinkStore(Machine(), Random.RandRange(0, 3) == 0 ? -1 : Store()); break;
				case 7:
				{
					TArray<int32> List;
					const int32 Num = Random.RandRange(0, 3);
					for (int32 Index = 0; Index < Num; ++Index)
					{
						List.Add(Recipe());
					}
					TArray<FAALot> Back;
					bTook = P.SetRecipes(Machine(), List, Random.RandRange(0, 1) == 0 ? &Back : nullptr);
					for (const FAALot& Lot : Back)
					{
						bOk &= Sound(Lot);
						Book(Lot, -1.0);
					}
					break;
				}
				case 8: bTook = P.SetMachineOn(World.Heat, Machine(), Random.RandRange(0, 2) > 0); break;
				case 9:
				{
					const double Added = P.GetHearthJoulesAdded();
					bTook = P.SetHearthKelvin(Machine(), bUsable ? 300.0 + 20.0 * Random.RandRange(0, 60) : D());
					HeatIn += P.GetHearthJoulesAdded() - Added;
					MostHeat = FMath::Max(MostHeat, FMath::Abs(P.GetHearthJoulesAdded() - Added));
					break;
				}
				case 10:
				{
					// A few new machines at most, on free ground; or a bad box.
					const int32 Place = P.NumMachines();
					const double HeatBefore = World.Heat.GetTotalEnergy();
					const double Added = P.GetHearthJoulesAdded();
					const FAACellBox Box = bUsable || Random.RandRange(0, 1) == 0 ? PBox(3 * Place, 4, 0, 3 * Place + 2, 6, 2) : PBox(Any(9), 4, 0, Any(9), 6, Any(9));
					bTook = World.Heat.NumMachines() < 12 && P.AddMachine(World.Heat, Any(T.Buildings.Num()), Box, bUsable ? 1 : Any(3)) >= 0;
					HeatIn += World.Heat.GetTotalEnergy() - HeatBefore + P.GetHearthJoulesAdded() - Added;
					break;
				}
				case 11:
				{
					TArray<FAALot> Back;
					const double HeatBefore = World.Heat.GetTotalEnergy();
					const double Added = P.GetHearthJoulesAdded();
					bTook = Random.RandRange(0, 9) == 0 && P.RemoveMachine(World.Heat, Machine(), Back);
					HeatIn += World.Heat.GetTotalEnergy() - HeatBefore + P.GetHearthJoulesAdded() - Added;
					for (const FAALot& Lot : Back)
					{
						bOk &= Sound(Lot);
						Book(Lot, -1.0);
					}
					break;
				}
				default:
				{
					// Everything that only looks.
					const int32 M = Machine();
					Answer = P.GetInputRoom(M, Item()) + P.GetHearthKelvin(M) + P.GetFuel(M, Item()) + P.GetBurntKg(M, Item()) + static_cast<double>(P.GetMachineBatches(M, Recipe()) + P.GetTotalBatches(Recipe())) +
						P.FindMissingInput(M, Recipe()) + P.Count(Store(), Item()) + (P.Has(Store(), Item(), D()) ? 1.0 : 0.0) + P.GetFuels(Any(3)).Num() + (P.IsMachineOn(World.Heat, M) ? 1.0 : 0.0) +
						P.GetVented(Any(5)) + P.GetSmoke(Any(5));
					break;
				}
				}
				++Calls;
				Took += bTook ? 1 : 0;
				if (!bOk)
				{
					Why = TEXT("the call gave back a lot that is not sound, or not what it said");
				}
				else if (!FMath::IsFinite(Answer))
				{
					bOk = false;
					Why = TEXT("the call answered with a number that is not finite");
				}
				else if (!bTook && P.ComputeStateHash() != Before)
				{
					bOk = false;
					Why = TEXT("the call refused, and changed something");
				}
			}
			bOk = bOk && World.Step(Tick % 5 == 0 ? 1.0f : 0.1f) && ProcessesOk(P, Why);
			if (bOk)
			{
				const FProcessBooks Now(World);
				MostMass = FMath::Max(MostMass, Now.Mass);
				MostHeat = FMath::Max(MostHeat, FMath::Abs(Now.Energy) + P.GetFuelJoules() + FMath::Abs(P.GetRecipeJoules()));
				const double MassError = FMath::Abs(Now.Mass - Start.Mass - In) / MostMass;
				const double HeatError = FMath::Abs(Now.Energy - Start.Energy - HeatIn) / MostHeat;
				WorstMass = bUsable ? FMath::Max(WorstMass, MassError) : WorstMass;
				WorstHeat = bUsable ? FMath::Max(WorstHeat, HeatError) : WorstHeat;
				const double Allowed = bUsable ? 1.0e-11 : 1.0e-9;
				if (!(MassError <= Allowed) || !(HeatError <= Allowed))
				{
					bOk = false;
					Why = FString::Printf(TEXT("the books do not close: mass by %g, heat by %g of the most there has been (%g kg, %g J)"), MassError, HeatError, MostMass, MostHeat);
				}
			}
		}
		if (bOk)
		{
			TArray<uint8> Bytes;
			FAASimWorld Loaded;
			FString Error;
			bOk = World.Save(Bytes) && Loaded.Load(Bytes, Error) && Loaded.ComputeStateHash() == World.ComputeStateHash();
			for (int32 Step = 0; Step < 20 && bOk; ++Step)
			{
				bOk = Loaded.Step(0.1f) && World.Step(0.1f) && Loaded.ComputeStateHash() == World.ComputeStateHash();
			}
			Why = bOk ? Why : FString::Printf(TEXT("it does not save, load and go on the same (%s)"), *Error);
		}
		if (!bOk && ++Reported <= 12)
		{
			AddError(FString::Printf(TEXT("seed %d, after call kind %d: %s"), Seed, LastCall, *Why));
		}
		bAllOk &= bOk;
		++SeedsDone;
	}
	AddInfo(FString::Printf(TEXT("%d seeds, %lld calls, %lld of them did something, in %.1f s. With usable numbers the books close to %.1e (mass) and %.1e (heat) of the most there has been"),
		SeedsDone, Calls, Took, FPlatformTime::Seconds() - StartSeconds, WorstMass, WorstHeat));
	TestTrue(TEXT("Whatever is called, every number stays sound and the books hold"), bAllOk);
	TestTrue(FString::Printf(TEXT("Many seeds ran within the time cap (%d)"), SeedsDone), SeedsDone >= 200);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
