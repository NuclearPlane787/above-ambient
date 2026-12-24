#include "AASimProcess.h"
#include "AASimProcessTestCommon.h"
#include "AASimWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, A6: stores, whole pieces, lists of recipes, and machines that are changed and removed
// while they work.

namespace
{
	using namespace AASimTests;
}

/**
 * What goes into a store comes out of it: quantity, what it is made of, and heat.
 * Tolerance: 1e-12 relative (a few sums and products of doubles).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAStorePutTakeTest, "AASim.Store.PutTakeCount", AASimTests::Flags)
bool FAAStorePutTakeTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	TestEqual(TEXT("Without tables there are no stores"), World.Processes.AddStore(), -1);
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	const int32 Store = P.AddStore();
	const int32 Second = P.AddStore();
	TestTrue(TEXT("Two stores"), Store == 0 && Second == 1 && P.NumStores() == 2 && P.IsStore(0) && P.IsStore(1));

	FAALot Mud = T.Items.MakeLot(T.Mud, 100.0, 270.0);
	const double MudEnergy = Mud.Energy;
	TestEqual(TEXT("A lot goes in whole"), P.Put(Store, Mud), 100.0);
	TestTrue(TEXT("...and nothing of it stays in hand"), Mud.Quantity == 0.0 && Mud.Energy == 0.0);
	// The same item, but wetter and warmer.
	FAALot Wet = T.Items.MakeLot(T.Mud, 50.0, 330.0);
	const FAACompositionPart WetParts[] = { { T.Components.Find(TEXT("stone")), 0.5 }, { T.Components.Find(TEXT("damp")), 0.5 } };
	Wet.Composition = FAAComposition::Make(WetParts);
	const double WetEnergy = Wet.Energy;
	TestEqual(TEXT("More of the same item"), P.Put(Store, Wet), 50.0);
	TestEqual(TEXT("Quantities add"), P.Count(Store, T.Mud), 150.0, 1.0e-10);
	TestEqual(TEXT("One lot per item"), P.GetStore(Store).Lots.Num(), 1);
	const FAALot& Mixed = P.GetStore(Store).Lots[0];
	TestEqual(TEXT("Heat adds"), Mixed.Energy, MudEnergy + WetEnergy, 1.0e-12 * (MudEnergy + WetEnergy));
	TestEqual(TEXT("...to the mean temperature by mass"), T.Items.TemperatureOf(Mixed), (100.0 * 270.0 + 50.0 * 330.0) / 150.0, 1.0e-9);
	TestEqual(TEXT("...and what it is made of is the mean by mass"), Mixed.Composition.GetFraction(T.Components.Find(TEXT("damp"))), (100.0 * 0.2 + 50.0 * 0.5) / 150.0, 1.0e-12);

	T.Put(World, Store, T.Peg, 3.0);
	T.Put(World, Store, T.Clump, 7.5);
	T.Put(World, Store, T.Peg, 2.0);
	const TArray<FAALot>& Lots = P.GetStore(Store).Lots;
	TestTrue(TEXT("The list is by item index, whatever came first"), Lots.Num() == 3 && Lots[0].Item == T.Clump && Lots[1].Item == T.Mud && Lots[2].Item == T.Peg);
	TestTrue(TEXT("The other store has nothing of it"), P.Count(Second, T.Peg) == 0.0 && P.GetStore(Second).Lots.Num() == 0);
	TestEqual(TEXT("Mass in all stores"), P.GetMassInStores(), 150.0 + 5.0 + 7.5, 1.0e-9);

	const double Before = P.GetEnergyInStores();
	const FAALot Some = P.Take(Store, T.Mud, 60.0);
	TestTrue(TEXT("Taking some gives that much"), Some.Item == T.Mud && Some.Quantity == 60.0 && AALots::IsValid(Some, T.Components.Num()));
	TestEqual(TEXT("...with its share of the heat"), Some.Energy, (MudEnergy + WetEnergy) * 60.0 / 150.0, 1.0e-9);
	TestEqual(TEXT("...the rest stays"), P.Count(Store, T.Mud), 90.0, 1.0e-10);
	const FAALot Rest = P.Take(Store, T.Mud, 1.0e9);
	TestEqual(TEXT("Asking for more than there is gives what there is"), Rest.Quantity, 90.0, 1.0e-10);
	TestEqual(TEXT("No heat was lost on the way"), P.GetEnergyInStores() + Some.Energy + Rest.Energy, Before, 1.0e-12 * Before);
	TestTrue(TEXT("...and the item is gone from the list"), P.GetStore(Store).Lots.Num() == 2 && P.Count(Store, T.Mud) == 0.0);
	TestEqual(TEXT("Nothing there: an empty lot"), P.Take(Store, T.Mud, 5.0).Quantity, 0.0);

	// Close to whole counts as whole, and no dust is left behind.
	T.Put(World, Second, T.Peg, 2.0 - 2.0e-7);
	TestTrue(TEXT("1.9999998 pegs are two pegs"), P.Has(Second, T.Peg, 2.0));
	TestFalse(TEXT("...not two and a bit"), P.Has(Second, T.Peg, 2.00001));
	TestFalse(TEXT("There is no log"), P.Has(Second, T.Log, 1.0));
	TestEqual(TEXT("Taking one leaves the other as it is"), P.Take(Second, T.Peg, 1.0).Quantity, 1.0);
	TestEqual(TEXT("The last one goes out as it is: no gram is made up"), P.Take(Second, T.Peg, 1.0).Quantity, 1.0 - 2.0e-7, 1.0e-12);
	TestEqual(TEXT("...and the store is empty"), P.GetStore(Second).Lots.Num(), 0);
	T.Put(World, Second, T.Clump, 10.0 + 3.0e-7);
	TestEqual(TEXT("A rest too small to see goes along"), P.Take(Second, T.Clump, 10.0).Quantity, 10.0 + 3.0e-7);
	TestEqual(TEXT("...and the store is empty again"), P.GetStore(Second).Lots.Num(), 0);

	// What is refused, and changes nothing.
	const uint64 Hash = P.ComputeStateHash();
	const auto RefusedLot = [&](const TCHAR* What, FAALot Lot)
	{
		const double Quantity = Lot.Quantity;
		TestEqual(FString::Printf(TEXT("Refused by a store: %s"), What), P.Put(Store, Lot), 0.0);
		TestTrue(FString::Printf(TEXT("...and still in hand: %s"), What), Lot.Quantity == Quantity || Quantity != Quantity);
	};
	const FAALot Good = T.Items.MakeLot(T.Clump, 5.0);
	FAALot Bad = Good;
	Bad.Item = -1;
	RefusedLot(TEXT("goods that are no item"), Bad);
	Bad.Item = T.Items.Num();
	RefusedLot(TEXT("an item that does not exist"), Bad);
	for (const double Quantity : { NotANumber, InfiniteNumber, -1.0, 0.0, 1.0e13 })
	{
		Bad = Good;
		Bad.Quantity = Quantity;
		RefusedLot(*FString::Printf(TEXT("a quantity of %g"), Quantity), Bad);
	}
	for (const double Energy : { NotANumber, InfiniteNumber, -1.0 })
	{
		Bad = Good;
		Bad.Energy = Energy;
		RefusedLot(*FString::Printf(TEXT("a heat of %g"), Energy), Bad);
	}
	Bad = Good;
	Bad.Composition = FAAComposition::MakePure(T.Components.Num());
	RefusedLot(TEXT("goods made of an unknown component"), Bad);
	Bad.Composition = FAAComposition();
	RefusedLot(TEXT("goods made of nothing in particular"), Bad);
	for (const int32 NoStore : { -1, 2, 99, MAX_int32, MIN_int32 })
	{
		FAALot Lot = Good;
		TestTrue(FString::Printf(TEXT("There is no store %d"), NoStore), !P.IsStore(NoStore) && P.Put(NoStore, Lot) == 0.0 && Lot.Quantity == 5.0 && P.Take(NoStore, T.Clump, 1.0).Quantity == 0.0 &&
			P.Count(NoStore, T.Clump) == 0.0 && !P.Has(NoStore, T.Clump, 0.0));
	}
	for (const double Quantity : { NotANumber, InfiniteNumber, -1.0, 0.0 })
	{
		TestEqual(FString::Printf(TEXT("Nothing is taken for a quantity of %g"), Quantity), P.Take(Store, T.Peg, Quantity).Quantity, 0.0);
	}
	TestTrue(TEXT("...nor for an item that does not exist"), P.Take(Store, -1, 1.0).Quantity == 0.0 && P.Take(Store, 999, 1.0).Quantity == 0.0 && P.Count(Store, -1) == 0.0 && P.Count(Store, 999) == 0.0);
	TestEqual(TEXT("None of that changed anything"), P.ComputeStateHash(), Hash);

	// A trillion of one item is where a lot ends.
	T.Put(World, Second, T.Clump, AALimits::MaxLotQuantity - 2.0);
	FAALot TooMuch = T.Items.MakeLot(T.Clump, 5.0);
	TestEqual(TEXT("A store that is full to the trillion takes what fits"), P.Put(Second, TooMuch), 2.0, 1.0e-3);
	TestEqual(TEXT("...and leaves the rest in hand"), TooMuch.Quantity, 3.0, 1.0e-3);

	// Removing gives everything back.
	TArray<FAALot> Back;
	Back.Add(Good);
	TestTrue(TEXT("A store can be removed"), P.RemoveStore(Store, Back));
	TestTrue(TEXT("...its goods are added to what the caller has"), Back.Num() == 3 && Back[0].Quantity == 5.0 && Back[1].Item == T.Clump && Back[1].Quantity == 7.5 && Back[2].Item == T.Peg && Back[2].Quantity == 5.0);
	TestFalse(TEXT("...once"), P.RemoveStore(Store, Back));
	TestTrue(TEXT("The other store stays what it was"), !P.IsStore(Store) && P.IsStore(Second) && P.Count(Second, T.Clump) > 1.0e11);
	TestEqual(TEXT("The free index is used again"), P.AddStore(), Store);
	TestEqual(TEXT("...by an empty store"), P.GetStore(Store).Lots.Num(), 0);
	TestEqual(TEXT("...and then a new one follows"), P.AddStore(), 2);
	return true;
}

/**
 * A machine with a store takes one batch's goods at the moment it starts a batch, no sooner and no
 * more, and what it makes is in the store as soon as the batch is done.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAStoreOneBatchTest, "AASim.Store.OneBatchAtATime", AASimTests::Flags)
bool FAAStoreOneBatchTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	const int32 Store = P.AddStore();
	T.Put(World, Store, T.Peg, 2.5);
	const int32 Bench = T.Add(World, T.Bench, { T.Grind }, Store);  // 1 peg, 5 s
	const FAAProcessMachine& M = P.GetMachine(Bench);
	TestEqual(TEXT("Linking alone takes nothing"), P.Count(Store, T.Peg), 2.5);

	World.Step(0.1f);
	TestEqual(TEXT("The first step takes one batch"), P.Count(Store, T.Peg), 1.5);
	TestTrue(TEXT("...which is in hand"), M.State == EAAProcessState::Running && M.Batch.Num() == 1 && M.Batch[0].Item == T.Peg && M.Batch[0].Quantity == 1.0);
	TestTrue(TEXT("...and not in a buffer"), M.Inputs.Num() == 1 && M.Inputs[0].Quantity == 0.0);
	TestEqual(TEXT("A tenth of a second of five"), M.Progress, 0.02, 1.0e-7);
	RunFor(World, 4.8);
	TestTrue(TEXT("Until it is done nothing more is taken and nothing comes out"), P.Count(Store, T.Peg) == 1.5 && P.Count(Store, T.Clump) == 0.0 && M.Batches == 0);
	RunFor(World, 0.2);
	TestTrue(TEXT("Done: the product is in the store and the next batch in hand"), M.Batches == 1 && P.Count(Store, T.Clump) == 1.0 && P.Count(Store, T.Peg) == 0.5 && M.Batch.Num() == 1);
	RunFor(World, 5.0);
	TestTrue(TEXT("Half a peg is not enough for a third"), M.Batches == 2 && P.Count(Store, T.Clump) == 2.0 && P.Count(Store, T.Peg) == 0.5);
	TestTrue(TEXT("...the machine says it waits, and for what"), M.State == EAAProcessState::WaitingForInput && M.WaitsFor == T.Peg && M.Batch.Num() == 0 && M.Progress == 0.0 && M.Recipe == T.Grind);
	TestEqual(TEXT("...and gives no heat"), M.BodyWatts, 0.0);
	TestTrue(TEXT("FindMissingInput says the same, and answers for a recipe that is not on the list"), P.FindMissingInput(Bench, T.Grind) == T.Peg && P.FindMissingInput(Bench, T.Pegs) == T.Clump);
	T.Put(World, Store, T.Peg, 0.5);
	World.Step(0.1f);
	TestTrue(TEXT("With the other half it goes on by itself"), M.State == EAAProcessState::Running && M.WaitsFor == -1 && P.Count(Store, T.Peg) == 0.0);
	TestTrue(TEXT("Batches by recipe"), P.GetMachineBatches(Bench, T.Grind) == 2 && P.GetTotalBatches(T.Grind) == 2 && P.GetMachineBatches(Bench, T.Pegs) == 0);

	// A machine with a store is not fed by hand.
	FAALot Peg = T.Items.MakeLot(T.Peg, 1.0);
	TestTrue(TEXT("A machine with a store takes nothing by hand"), P.OfferInput(Bench, Peg) == 0.0 && Peg.Quantity == 1.0 && P.GetInputRoom(Bench, T.Peg) == 0.0);

	// Goods a hair short of a batch are a batch; more than a hair is not.
	RunFor(World, 10.0);
	T.Put(World, Store, T.Peg, 1.0 - 5.0e-7);
	World.Step(0.1f);
	TestEqual(TEXT("0.9999995 pegs are a batch"), M.State, EAAProcessState::Running);
	TestEqual(TEXT("...taken as they are"), M.Batch[0].Quantity, 1.0 - 5.0e-7);
	RunFor(World, 10.0);
	T.Put(World, Store, T.Peg, 1.0 - 5.0e-6);
	World.Step(0.1f);
	TestEqual(TEXT("0.999995 pegs are not"), M.State, EAAProcessState::WaitingForInput);

	// Two machines at one store: the goods of a batch go to one of them, the one with the lower index.
	const int32 Shared = P.AddStore();
	const int32 First = T.Add(World, T.Bench, { T.Grind }, Shared, 1);
	const int32 Other = T.Add(World, T.Bench, { T.Grind }, Shared, 2);
	T.Put(World, Shared, T.Peg, 1.0);
	World.Step(0.1f);
	TestTrue(TEXT("One batch's goods go to one machine"), P.GetMachine(First).State == EAAProcessState::Running && P.GetMachine(Other).State == EAAProcessState::WaitingForInput && P.Count(Shared, T.Peg) == 0.0);

	// Without the store it goes on with what is in hand, and then from its buffers.
	T.Put(World, Shared, T.Peg, 5.0);
	RunFor(World, 1.0);
	TestTrue(TEXT("The link can be taken away in mid-batch"), P.LinkStore(First, -1) && P.GetMachine(First).Batch.Num() == 1);
	RunFor(World, 6.0);
	const FAAProcessMachine& Unlinked = P.GetMachine(First);
	TestTrue(TEXT("...the batch is finished, and its product stays in the machine"), Unlinked.Batches == 1 && Unlinked.Outputs[0].Quantity == 1.0 && Unlinked.State == EAAProcessState::WaitingForInput);
	TestEqual(TEXT("It takes four batches by hand"), T.Offer(World, First, T.Peg, 10.0), 4.0);
	World.Step(0.1f);
	TestTrue(TEXT("...and one of them goes into the batch in hand"), Unlinked.Inputs[0].Quantity == 3.0 && Unlinked.Batch[0].Quantity == 1.0);
	const double PegsInStore = P.Count(Shared, T.Peg);
	const double ClumpInStore = P.Count(Shared, T.Clump);  // the other bench's
	TestTrue(TEXT("Linked again"), P.LinkStore(First, Shared));
	TestTrue(TEXT("...what its buffers held is in the store, the batch in hand stays"), P.Count(Shared, T.Peg) == PegsInStore + 3.0 && P.Count(Shared, T.Clump) == ClumpInStore + 1.0 && Unlinked.Inputs[0].Quantity == 0.0 &&
		Unlinked.Outputs[0].Quantity == 0.0 && Unlinked.Batch.Num() == 1);
	TArray<FAALot> Back;
	TestTrue(TEXT("A store with machines at it can be removed"), P.RemoveStore(Shared, Back) && Unlinked.Store == -1 && P.GetMachine(Other).Store == -1);
	for (const int32 NoStore : { -2, Shared, 99, MAX_int32, MIN_int32 })
	{
		TestFalse(FString::Printf(TEXT("There is no store %d to link to"), NoStore), P.LinkStore(First, NoStore));
	}
	TestTrue(TEXT("...and no machine 77"), !P.LinkStore(77, -1) && !P.LinkStore(-1, -1));
	return true;
}

/** At each start a machine takes the first recipe of its list whose goods are all there. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAStoreListTest, "AASim.Store.FirstInTheList", AASimTests::Flags)
bool FAAStoreListTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	FAASimWorld World;
	D.InitHeat(World.Heat);
	FAAProcessSystem& P = World.Processes;
	if (!TestTrue(TEXT("The process system takes the tables"), P.Init(D.Components, D.Items, D.Buildings, D.Recipes)))
	{
		return false;
	}
	const int32 Plates = D.Recipes.Find(TEXT("iron_plate_and_rod"));
	const int32 Bars = D.Recipes.Find(TEXT("wrought_iron"));
	const int32 Wire = D.Recipes.Find(TEXT("copper_wire"));
	const int32 Bloom = D.Items.Find(TEXT("iron_bloom"));
	const int32 Copper = D.Items.Find(TEXT("soft_copper"));
	const auto Stock = [&](int32 Store, int32 Item, double Quantity)
	{
		FAALot Lot = D.Items.MakeLot(Item, Quantity);
		P.Put(Store, Lot);
	};
	// What a press makes, batch by batch, until it waits. A big body, so that its own heat does not slow it.
	const auto Order = [&](std::initializer_list<int32> List, int32 Place)
	{
		const int32 Store = P.AddStore();
		Stock(Store, Bloom, 2.0);
		Stock(Store, D.Items.Find(TEXT("wrought_iron_bar")), 1.0);
		Stock(Store, Copper, 1.0);
		const int32 Press = P.AddMachine(World.Heat, D.Buildings.Find(TEXT("press")), PBox(8 * Place, 0, 0, 8 * Place + 6, 6, 6), D.BodyMaterial);
		World.Heat.SetTemperature(PBox(8 * Place, 0, 0, 8 * Place + 6, 6, 6), 280.0f);
		P.SetRecipes(Press, MakeArrayView(List.begin(), static_cast<int32>(List.size())));
		P.LinkStore(Press, Store);
		FString Made;
		TMap<int32, int64> Seen;  // batches of each recipe so far: the one that grew is the one just done
		for (int32 Second = 0; Second < 1200; ++Second)
		{
			World.Step(1.0f);
			for (const FAARecipeCount& Count : P.GetMachine(Press).BatchesOf)
			{
				if (Count.Batches != Seen.FindRef(Count.Recipe))
				{
					Made += Count.Recipe == Plates ? TEXT("P") : Count.Recipe == Bars ? TEXT("B") : TEXT("W");
					Seen.Add(Count.Recipe, Count.Batches);
				}
			}
		}
		return Made;
	};
	// One bloom makes two bars.
	TestEqual(TEXT("Plates before bars before wire: a bar is pressed as soon as there is one"), Order({ Plates, Bars, Wire }, 0), FString(TEXT("PBPPBPPW")));
	TestEqual(TEXT("Bars before plates: all the blooms first"), Order({ Bars, Plates, Wire }, 1), FString(TEXT("BBPPPPPW")));
	TestEqual(TEXT("Only wire: the rest is left alone"), Order({ Wire }, 2), FString(TEXT("W")));

	// Goods for a better recipe do not interrupt the batch in hand.
	const int32 Store = P.AddStore();
	Stock(Store, Bloom, 1.0);
	const int32 Press = P.AddMachine(World.Heat, D.Buildings.Find(TEXT("press")), PBox(30, 0, 0, 36, 6, 6), D.BodyMaterial);
	World.Heat.SetTemperature(PBox(30, 0, 0, 36, 6, 6), 280.0f);
	const int32 List[] = { Plates, Bars };
	TestTrue(TEXT("The press takes its list"), P.SetRecipes(Press, List) && P.LinkStore(Press, Store));
	RunFor(World, 10.0, 1.0f);
	Stock(Store, D.Items.Find(TEXT("wrought_iron_bar")), 1.0);
	RunFor(World, 10.0, 1.0f);
	const FAAProcessMachine& M = P.GetMachine(Press);
	TestTrue(TEXT("The bloom in hand is finished first"), M.Recipe == Bars && M.State == EAAProcessState::Running && M.Progress > 0.2 && P.Count(Store, D.Items.Find(TEXT("wrought_iron_bar"))) == 1.0);
	RunFor(World, 75.0, 1.0f);
	TestTrue(TEXT("...then plates"), M.Recipe == Plates && M.Batches == 1);

	// Waiting, it says what its first choice lacks.
	const int32 Idle = P.AddMachine(World.Heat, D.Buildings.Find(TEXT("assembler")), PBox(40, 0, 0, 43, 3, 2), D.BodyMaterial);
	const int32 Empty = P.AddStore();
	const int32 Frame[] = { D.Recipes.Find(TEXT("frame")), D.Recipes.Find(TEXT("coil")) };
	P.SetRecipes(Idle, Frame);
	P.LinkStore(Idle, Empty);
	Stock(Empty, D.Items.Find(TEXT("iron_plate")), 2.0);
	World.Step(1.0f);
	TestTrue(TEXT("An assembler with plates only waits for rods"), P.GetMachine(Idle).State == EAAProcessState::WaitingForInput && P.GetMachine(Idle).Recipe == Frame[0] && P.GetMachine(Idle).WaitsFor == D.Items.Find(TEXT("iron_rod")));
	TestEqual(TEXT("...its second choice would lack wire"), P.FindMissingInput(Idle, Frame[1]), D.Items.Find(TEXT("copper_wire")));
	return true;
}

/**
 * Only whole pieces leave a machine; the rest waits in it, and nothing is lost or made up.
 *
 * A bench makes 2.4 pegs of 1 kg out of 2.4 kg a batch. After n batches floor(2.4 n) pegs are out
 * and the rest is in the machine. Tolerance: 1e-6 of a piece, and 1e-12 of the mass for the books.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAStoreWholePiecesTest, "AASim.Store.WholePieces", AASimTests::Flags)
bool FAAStoreWholePiecesTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	const int32 Store = P.AddStore();
	T.Put(World, Store, T.Clump, 100.0);
	const int32 Bench = T.Add(World, T.Bench, { T.Pegs }, Store);
	const int32 ByHand = T.Add(World, T.Bench, { T.Pegs }, -1, 1);
	double Carried = 0.0;  // taken out of the second bench
	const FProcessBooks Before(World);
	double Offered = 0.0;
	bool bWhole = true;
	bool bFloor = true;
	int64 Seen = 0;
	for (int32 Step = 0; Step < 4100; ++Step)
	{
		Offered += T.Offer(World, ByHand, T.Clump, 100.0);
		World.Step(0.1f);
		const FAAProcessMachine& M = P.GetMachine(Bench);
		bWhole &= IsWhole(P.Count(Store, T.Peg));
		if (M.Batches != Seen)
		{
			Seen = M.Batches;
			// 2.4 n is whole for every fifth batch: rounding must not hold a piece back there.
			const double Expected = FMath::FloorToDouble((24.0 * Seen) / 10.0);
			bFloor &= FMath::Abs(P.Count(Store, T.Peg) - Expected) <= 1.0e-6 && FMath::Abs(M.Outputs[0].Quantity - (2.4 * Seen - Expected)) <= 1.0e-6;
		}
		const FAALot One = P.TakeOutput(ByHand, 0, 1.7);
		bWhole &= One.Quantity == 0.0 || IsWhole(One.Quantity);
		TestTrue(TEXT("Asked for 1.7 pieces, a machine gives one at most"), One.Quantity <= 1.0 + 1.0e-6);
		Carried += One.Quantity;
	}
	Carried += P.TakeOutput(ByHand, 0, 100.0).Quantity;  // the last batch was done in the last step
	TestEqual(TEXT("41 batches in 410 s"), P.GetMachine(Bench).Batches, static_cast<int64>(41));
	TestTrue(TEXT("Every piece in the store is whole, at every step"), bWhole);
	TestTrue(TEXT("After n batches floor(2.4 n) pieces are out and the rest is in the machine"), bFloor);
	TestEqual(TEXT("By hand: whole pieces too, and all there are"), Carried, FMath::FloorToDouble(2.4 * P.GetMachine(ByHand).Batches + 1.0e-6), 1.0e-6);
	const FProcessBooks After(World);
	TestEqual(TEXT("Every gram is somewhere"), After.Mass + Carried, Before.Mass + Offered, 1.0e-12 * Before.Mass);
	TestEqual(TEXT("...and every joule"), After.Energy + Carried * 10.0 * 300.0, Before.Energy + Offered * 10.0 * 300.0, 1.0e-9 * Before.Energy);

	// A bulk item goes out to the last gram.
	const int32 Mill = T.Add(World, T.Bench, { T.Grind }, -1, 2);
	T.Offer(World, Mill, T.Peg, 1.0);
	RunFor(World, 6.0);
	TestEqual(TEXT("Of a bulk item any amount is given"), P.TakeOutput(Mill, 0, 0.3).Quantity, 0.3);
	TestEqual(TEXT("...and the rest"), P.TakeOutput(Mill, 0, 5.0).Quantity, 0.7, 1.0e-12);
	for (const int32 NoOutput : { -1, 1, 99, MAX_int32, MIN_int32 })
	{
		TestEqual(FString::Printf(TEXT("There is no output %d"), NoOutput), P.TakeOutput(Mill, NoOutput, 1.0).Quantity, 0.0);
	}
	return true;
}

/**
 * With the piece masses of spec 004 every batch of the data file gives whole pieces: from fresh
 * goods, the first batch hands out exactly the nominal number, and what is left over is less than
 * 3 % of it. And iron goes down the line by whole numbers: a bloom is two bars, a bar a plate and
 * five rods, a frame two plates and four rods.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAStoreDataPiecesTest, "AASim.Store.BatchesOfTheDataAreWhole", AASimTests::Flags)
bool FAAStoreDataPiecesTest::RunTest(const FString& Parameters)
{
	FProcessData D;
	if (!D.Load(*this))
	{
		return false;
	}
	for (int32 Index = 0; Index < D.Recipes.Num(); ++Index)
	{
		const FAARecipe& R = D.Recipes[Index];
		TArray<FAALot> Goods;
		for (const FAARecipeInput& Input : R.Inputs)
		{
			Goods.Add(D.Items.MakeLot(Input.Item, Input.Amount));
			TestTrue(FString::Printf(TEXT("%s takes whole pieces of %s"), *R.Name, *D.Items[Input.Item].Name), D.Items[Input.Item].Kind == EAAItemKind::Bulk || IsWhole(Input.Amount));
		}
		FAABatchResult Made;
		TestTrue(FString::Printf(TEXT("%s runs"), *R.Name), FAARecipeTable::RunBatch(R, D.Items, Goods, Made));
		for (int32 Output = 0; Output < Made.Outputs.Num(); ++Output)
		{
			const FAAItem& Item = D.Items[R.Outputs[Output].Item];
			if (Item.Kind == EAAItemKind::Part)
			{
				const double Nominal = R.Outputs[Output].Amount;
				const double Real = Made.Outputs[Output].Quantity;
				TestTrue(FString::Printf(TEXT("%s: a whole number of %s is meant (%g)"), *R.Name, *Item.Name, Nominal), IsWhole(Nominal));
				TestTrue(FString::Printf(TEXT("%s: a batch gives them (%.6f for %g)"), *R.Name, Real, Nominal), Real >= Nominal - FAAProcessSystem::QuantityTolerance && Real <= 1.03 * Nominal);
			}
		}
	}
	const auto Mass = [&](const TCHAR* Item) { return D.Items[D.Items.Find(Item)].MassPerPiece; };
	TestEqual(TEXT("A bloom weighs 18 kg"), Mass(TEXT("iron_bloom")), 18.0);
	TestEqual(TEXT("A bar weighs 7.5 kg"), Mass(TEXT("wrought_iron_bar")), 7.5);
	TestEqual(TEXT("...a plate and five rods"), Mass(TEXT("iron_plate")) + 5.0 * Mass(TEXT("iron_rod")), 7.5);
	TestEqual(TEXT("A frame is two plates and four rods"), Mass(TEXT("frame")), 2.0 * Mass(TEXT("iron_plate")) + 4.0 * Mass(TEXT("iron_rod")));
	TestEqual(TEXT("A coil is three wires and a plate"), Mass(TEXT("coil")), 3.0 * Mass(TEXT("copper_wire")) + Mass(TEXT("iron_plate")));
	const auto Seconds = [&](const TCHAR* Recipe) { return D.Recipes[D.Recipes.Find(Recipe)].BatchSeconds; };
	TestTrue(TEXT("Wrought iron takes 90 s, plate and rod 60, a frame 90"), Seconds(TEXT("wrought_iron")) == 90.0 && Seconds(TEXT("iron_plate_and_rod")) == 60.0 && Seconds(TEXT("frame")) == 90.0);
	return true;
}

/**
 * A machine is told to make something else while it works: the goods of the batch in hand come back
 * as they were. Tolerance: 1e-12 relative on mass and heat.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAStoreChangeRecipesTest, "AASim.Store.RecipesChangeWhileItRuns", AASimTests::Flags)
bool FAAStoreChangeRecipesTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;

	// With a store.
	const int32 Store = P.AddStore();
	T.Put(World, Store, T.Clump, 10.0, 350.0);
	const int32 Bench = T.Add(World, T.Bench, { T.Pegs }, Store);
	const FAAProcessMachine& M = P.GetMachine(Bench);
	RunFor(World, 14.0);  // one batch, and 40 % of the next
	TestTrue(TEXT("In mid-batch"), M.Batches == 1 && M.Progress > 0.3 && P.Count(Store, T.Clump) < 5.3 && P.Count(Store, T.Peg) == 2.0);
	const double Heat = P.GetEnergyInBuffers() + P.GetEnergyInStores();
	const double Kilograms = P.GetMassInBuffers() + P.GetMassInStores();
	const int32 Both[] = { T.Grind, T.Pegs };
	TestTrue(TEXT("A longer list with the same recipe in it"), P.SetRecipes(Bench, Both));
	TestTrue(TEXT("...the batch in hand goes on"), M.Batch.Num() == 1 && M.Progress > 0.3 && M.Recipe == T.Pegs);
	const int32 Other[] = { T.Grind };
	TestTrue(TEXT("Something else"), P.SetRecipes(Bench, Other));
	TestTrue(TEXT("...the batch in hand is back in the store"), M.Batch.Num() == 0 && M.Progress == 0.0 && FMath::Abs(P.Count(Store, T.Clump) - 7.6) < 1.0e-12);
	TestEqual(TEXT("...with all of its heat"), P.GetEnergyInBuffers() + P.GetEnergyInStores(), Heat, 1.0e-12 * Heat);
	TestEqual(TEXT("...and no gram is lost, the 0.4 peg that was over included"), P.GetMassInBuffers() + P.GetMassInStores(), Kilograms, 1.0e-12 * Kilograms);
	TestTrue(TEXT("...that waits in the machine"), P.GetMassInBuffers() > 0.39 && P.GetMassInBuffers() < 0.41);
	World.Step(0.1f);
	TestTrue(TEXT("It works by the new list at the next step"), M.Recipe == T.Grind && M.State == EAAProcessState::Running && P.Count(Store, T.Peg) == 1.0);
	RunFor(World, 20.0);
	const int32 First[] = { T.Pegs };
	TestTrue(TEXT("Back to the first"), P.SetRecipes(Bench, First));
	RunFor(World, 11.0);
	TestTrue(TEXT("...the part of a peg from before counts: 0.4 + 2.4 are 2 and 0.8"), P.Count(Store, T.Peg) == 2.0 && FMath::Abs(M.Outputs[0].Quantity - 0.8) < 1.0e-9);
	TestTrue(TEXT("An empty list is a list"), P.SetRecipes(Bench, TConstArrayView<int32>()));
	TestTrue(TEXT("...the machine has nothing to do"), M.State == EAAProcessState::NoRecipe && M.Recipe == -1 && M.WaitsFor == -1 && M.Batch.Num() == 0 && M.Recipes.Num() == 0);
	RunFor(World, 1.0);
	TestTrue(TEXT("...and does nothing"), M.State == EAAProcessState::NoRecipe && M.BodyWatts == 0.0);

	// By hand: back into the buffers as far as the new list takes it, the rest to the caller.
	const int32 ByHand = T.Add(World, T.Bench, { T.Pegs }, -1, 1);
	const FAAProcessMachine& H = P.GetMachine(ByHand);
	T.Offer(World, ByHand, T.Clump, 100.0);
	World.Step(0.1f);
	T.Offer(World, ByHand, T.Clump, 100.0);  // full again: 9.6 and 2.4 in hand
	TArray<FAALot> Back;
	TestTrue(TEXT("The list grows"), P.SetRecipes(ByHand, Both, &Back));
	TestTrue(TEXT("...buffers and batch stay"), Back.Num() == 0 && H.Batch.Num() == 1 && H.Inputs.Num() == 2 && H.Inputs[0].Item == T.Peg && H.Inputs[1].Item == T.Clump && FMath::Abs(H.Inputs[1].Quantity - 9.6) < 1.0e-12);
	TestTrue(TEXT("Something that needs no clump"), P.SetRecipes(ByHand, Other, &Back));
	double Given = 0.0;
	for (const FAALot& Lot : Back)
	{
		Given += Lot.Item == T.Clump ? Lot.Quantity : 0.0;
	}
	TestEqual(TEXT("...all the clump comes back to the caller"), Given, 12.0, 1.0e-12);
	TestEqual(TEXT("...none stays: all there is in machines is the first bench's 0.8 of a peg"), P.GetMassInBuffers(), 0.8, 1.0e-9);

	// With nobody to give it to, it waits among the outputs.
	P.SetRecipes(ByHand, First);
	T.Offer(World, ByHand, T.Clump, 5.0);
	World.Step(0.1f);
	TestTrue(TEXT("Changed with no one to take the goods"), P.SetRecipes(ByHand, Other));
	int32 Held = INDEX_NONE;
	for (int32 Index = 0; Index < H.Outputs.Num(); ++Index)
	{
		Held = H.Outputs[Index].Item == T.Clump ? Index : Held;
	}
	TestTrue(TEXT("...they lie among its outputs"), Held >= 0 && FMath::Abs(H.Outputs[Held].Quantity - 5.0) < 1.0e-12);
	TestEqual(TEXT("...and can be taken there"), P.TakeOutput(ByHand, Held, 100.0).Quantity, 5.0, 1.0e-12);

	// Refused, and nothing changes.
	const uint64 Hash = P.ComputeStateHash();
	const int32 Twice[] = { T.Pegs, T.Pegs };
	const int32 WrongKind[] = { T.Pegs, T.Bake };
	const int32 Unknown[] = { T.Pegs, T.Recipes.Num() };
	const int32 Negative[] = { -1 };
	TestFalse(TEXT("Refused: a recipe twice"), P.SetRecipes(Bench, Twice));
	TestFalse(TEXT("Refused: a recipe of another building"), P.SetRecipes(Bench, WrongKind));
	TestFalse(TEXT("Refused: a recipe that does not exist"), P.SetRecipes(Bench, Unknown) || P.SetRecipes(Bench, Negative));
	TestFalse(TEXT("Refused: a machine that does not exist"), P.SetRecipes(99, First) || P.SetRecipes(-1, First));
	TArray<int32> Long;
	Long.Init(T.Pegs, AALimits::MaxMachineRecipes + 1);
	TestFalse(TEXT("Refused: a list without end"), P.SetRecipes(Bench, Long));
	TestEqual(TEXT("None of that changed anything"), P.ComputeStateHash(), Hash);
	return true;
}

/**
 * A machine that is removed gives back everything in it: the batch in hand, what waits in its
 * buffers, parts of a piece, fuel. Its index is free, here and for the next machine.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAStoreRemoveMachineTest, "AASim.Store.RemovedMachineGivesAllBack", AASimTests::Flags)
bool FAAStoreRemoveMachineTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	const int32 Bench = T.Add(World, T.Bench, { T.Pegs });
	const int32 Oven = T.Add(World, T.Oven, { T.Bake }, -1, 1);
	const int32 Stays = T.Add(World, T.Bench, { T.Grind }, -1, 2);
	double In = T.Offer(World, Bench, T.Clump, 9.0, 310.0) + T.Offer(World, Oven, T.Clump, 25.0, 320.0) + T.Offer(World, Oven, T.Log, 30.0, 290.0);
	T.Offer(World, Stays, T.Peg, 4.0);
	RunFor(World, 25.0);
	const FAAProcessMachine Before = P.GetMachine(Oven);
	TestTrue(TEXT("The oven has a batch in hand, goods and fuel"), Before.Batch.Num() == 1 && Before.Inputs[0].Quantity == 15.0 && Before.Firebox[0].Quantity > 20.0);
	TestTrue(TEXT("The bench has a batch in hand and a part of a peg"), P.GetMachine(Bench).Batch.Num() == 1 && P.GetMachine(Bench).Batches == 2);
	P.TakeOutput(Bench, 0, 10.0);
	In -= 4.0;

	const FProcessBooks Books(World);
	const double HearthJoules = P.GetHearthJoules();
	const double Added = P.GetHearthJoulesAdded();
	const int32 OvenInHeat = Before.HeatMachine;
	// The bodies of the two, 8 cells each of 1 MJ/K; what is left there afterwards is nothing, as warm, at 1 kJ/K a cell.
	const FAACellBox Cells[] = { PBox(0, 0, 0, 2, 2, 2), PBox(3, 0, 0, 5, 2, 2) };
	const double Bodies = (1.0e6 - 1.0e3) * 8.0 * (World.Heat.GetMeanTemperature(Cells[0]) + World.Heat.GetMeanTemperature(Cells[1]));
	TArray<FAALot> Back;
	TestTrue(TEXT("The oven is removed"), P.RemoveMachine(World.Heat, Oven, Back));
	TestTrue(TEXT("...with its batch, its goods and its fuel in three lots"), Back.Num() == 3 && Back[0].Quantity == 10.0 && Back[1].Quantity == 15.0 && Back[2].Item == T.Log && Back[2].Quantity == Before.Firebox[0].Quantity);
	TestTrue(TEXT("...and the bench"), P.RemoveMachine(World.Heat, Bench, Back));
	double Mass = 0.0;
	double Energy = 0.0;
	for (const FAALot& Lot : Back)
	{
		TestTrue(TEXT("Every lot that comes back is a good one"), Lot.Quantity > 0.0 && AALots::IsValid(Lot, T.Components.Num()) && Lot.Item >= 0);
		Mass += T.Items.MassOf(Lot);
		Energy += Lot.Energy;
	}
	const FProcessBooks After(World);
	TestEqual(TEXT("No gram is lost"), After.Mass + Mass, Books.Mass, 1.0e-12 * Books.Mass);
	TestEqual(TEXT("...and what came back is what went in, less what burnt"), Mass + P.GetMassBurnt(), In, 1.0e-9);
	TestEqual(TEXT("No joule is lost: the goods have theirs, the hearth's and the bodies' went with the machines"), After.Energy + Energy + HearthJoules + Bodies, Books.Energy, 1.0e-9 * Books.Energy);
	TestTrue(TEXT("...whose cells are empty again"), World.Heat.GetMaterial(FIntVector(0, 0, 0)) == 0 && World.Heat.GetMaterial(FIntVector(4, 1, 1)) == 0);
	TestEqual(TEXT("...the hearth's left the books of all hearths"), P.GetHearthJoulesAdded(), Added - HearthJoules, 1.0e-6);
	TestEqual(TEXT("...which still close"), P.GetFuelJoules() + P.GetHearthBatchJoules() + P.GetHearthJoulesAdded(), P.GetShellJoules() + P.GetFlueJoules() + P.GetHearthJoules(), 1.0e-9 * P.GetFuelJoules());

	TestTrue(TEXT("Their indices are free"), !P.IsMachine(Bench) && !P.IsMachine(Oven) && P.IsMachine(Stays) && P.NumMachines() == 3);
	TestFalse(TEXT("A machine is removed once"), P.RemoveMachine(World.Heat, Oven, Back));
	TestFalse(TEXT("...and what is no machine not at all"), P.RemoveMachine(World.Heat, -1, Back) || P.RemoveMachine(World.Heat, 3, Back) || P.RemoveMachine(World.Heat, MAX_int32, Back));
	TestFalse(TEXT("The heat world's machine is gone too"), World.Heat.GetMachine(OvenInHeat).bAlive);
	// Nothing answers for an index that is free.
	FAALot Lot = T.Items.MakeLot(T.Clump, 1.0);
	const int32 One[] = { T.Pegs };
	TestTrue(TEXT("A free index is refused everywhere"), P.OfferInput(Bench, Lot) == 0.0 && P.GetInputRoom(Bench, T.Clump) == 0.0 && P.TakeOutput(Bench, 0, 1.0).Quantity == 0.0 && !P.SetRecipes(Bench, One) &&
		!P.LinkStore(Bench, -1) && !P.SetMachineOn(World.Heat, Bench, true) && !P.IsMachineOn(World.Heat, Bench) && P.GetHearthKelvin(Oven) == 0.0 && P.GetFuel(Oven, T.Log) == 0.0 &&
		P.GetBurntKg(Oven, T.Log) == 0.0 && P.GetMachineBatches(Bench, T.Pegs) == 0 && P.FindMissingInput(Bench, T.Pegs) == -1 && !P.SetHearthKelvin(Oven, 500.0));
	TestEqual(TEXT("What removed machines made still counts for the whole"), P.GetTotalBatches(T.Pegs), static_cast<int64>(2));
	RunFor(World, 6.0);
	TestTrue(TEXT("The third machine worked on all the time"), P.GetMachine(Stays).Batches == 4 && P.GetMachine(Stays).State == EAAProcessState::WaitingForInput);
	const int32 New = T.Add(World, T.Oven, { T.Dry }, -1, 0);
	TestEqual(TEXT("The next machine takes the lowest free index"), New, Bench);
	const FAAProcessMachine& Fresh = P.GetMachine(New);
	TestTrue(TEXT("...and starts from nothing"), Fresh.Batches == 0 && Fresh.Batch.Num() == 0 && Fresh.MassIn == 0.0 && Fresh.FuelJoules == 0.0 && Fresh.BurntKg.Num() == 2 && Fresh.Building == T.Oven);

	// The mistake a game could make: only the heat machine is removed. The machine then stands still with all it
	// has, the world still saves and loads, and removing it gives the goods back.
	P.SetHearthKelvin(New, 500.0);
	T.Offer(World, New, T.Mud, 30.0);
	T.Offer(World, New, T.Log, 5.0);
	RunFor(World, 3.0);
	TestTrue(TEXT("The new oven works"), Fresh.State == EAAProcessState::Running && Fresh.Batch.Num() == 1);
	TestTrue(TEXT("Its heat machine is taken away"), World.Heat.RemoveMachine(Fresh.HeatMachine));
	const double Progress = Fresh.Progress;
	RunFor(World, 5.0);
	TestTrue(TEXT("It stands still and keeps all it has"), Fresh.State == EAAProcessState::Stopped && Fresh.Progress == Progress && Fresh.Batch.Num() == 1 && Fresh.FireWatts == 0.0 && Fresh.BodyWatts == 0.0);
	TArray<uint8> Bytes;
	FAASimWorld Loaded;
	FString Error;
	TestTrue(FString::Printf(TEXT("Such a world saves and loads (%s)"), *Error), World.Save(Bytes) && Loaded.Load(Bytes, Error) && Loaded.ComputeStateHash() == World.ComputeStateHash());
	RunFor(Loaded, 1.0);
	Back.Reset();
	TestTrue(TEXT("...and the goods can be got out"), Loaded.Processes.RemoveMachine(Loaded.Heat, New, Back) && Back.Num() == 3 && Back[0].Quantity == 10.0 && Back[1].Quantity == 20.0);
	return true;
}

/**
 * A world with stores, lists, a batch in hand, a part of a piece, fires at work and free indices
 * saves and loads, and the loaded world goes on bit for bit. Tolerances: none.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAStoreSaveLoadTest, "AASim.Store.SaveInMidBatch", AASimTests::Flags)
bool FAAStoreSaveLoadTest::RunTest(const FString& Parameters)
{
	FToyWorkshop T;
	FAASimWorld World;
	if (!T.Load(*this) || !T.Init(*this, World))
	{
		return false;
	}
	FAAProcessSystem& P = World.Processes;
	const int32 Gone = P.AddStore();
	const int32 Store = P.AddStore();
	T.Put(World, Store, T.Clump, 60.0, 310.0);
	T.Put(World, Store, T.Mud, 30.0);
	T.Put(World, Store, T.Log, 1.5, 280.0);
	T.Put(World, Store, T.Coke, 12.0);
	const int32 Bench = T.Add(World, T.Bench, { T.Pegs }, Store, 0);
	const int32 Leaves = T.Add(World, T.Oven, { T.Bake }, Store, 1);
	const int32 Oven = T.Add(World, T.Oven, { T.Dry, T.Bake }, Store, 2);
	const int32 Heater = T.Add(World, T.Heater, {}, -1, 3);
	const int32 Cold = T.Add(World, T.Bench, { T.Grind, T.Pegs }, -1, 4);
	T.Offer(World, Heater, T.Coke, 3.0);
	T.Offer(World, Cold, T.Clump, 4.0);
	World.Heat.SetTemperature(PBox(12, 0, 0, 14, 2, 2), 262.0f);
	TArray<FAALot> Back;
	P.RemoveStore(Gone, Back);
	P.RemoveMachine(World.Heat, Leaves, Back);

	// Save at many moments, so that every state is met: heating up, running, waiting, out of fuel.
	int32 Moments = 0;
	bool bSame = true;
	for (int32 Moment = 0; Moment < 12; ++Moment)
	{
		RunFor(World, 7.3);
		if (Moment == 6)
		{
			T.Put(World, Store, T.Log, 9.0);
			P.SetMachineOn(World.Heat, Heater, false);
		}
		TArray<uint8> Bytes;
		FAASimWorld Loaded;
		FString Error;
		if (!TestTrue(TEXT("Saves"), World.Save(Bytes)) || !TestTrue(FString::Printf(TEXT("Loads (%s)"), *Error), Loaded.Load(Bytes, Error)))
		{
			return false;
		}
		bSame &= Loaded.ComputeStateHash() == World.ComputeStateHash();
		FAASimWorld Copy;
		TArray<uint8> Again;
		bSame &= Loaded.Save(Again) && Again == Bytes;
		for (int32 Step = 0; Step < 200; ++Step)
		{
			Loaded.Step(0.1f);
		}
		// The original, run from the same moment in a world loaded a second time.
		TestTrue(TEXT("Loads twice"), Copy.Load(Bytes, Error));
		Copy.Heat.SetParallel(true);
		for (int32 Step = 0; Step < 200; ++Step)
		{
			Copy.Step(0.1f);
		}
		bSame &= Copy.ComputeStateHash() == Loaded.ComputeStateHash();
		++Moments;
	}
	TestTrue(FString::Printf(TEXT("At %d moments the save holds the same world, to the byte, and it goes on the same"), Moments), bSame);

	// And beside the world that was never saved.
	TArray<uint8> Bytes;
	FAASimWorld Loaded;
	FString Error;
	TestTrue(TEXT("Saved in mid-batch"), World.Save(Bytes) && Loaded.Load(Bytes, Error));
	TestTrue(TEXT("...with a batch in hand"), Loaded.Processes.GetMachine(Bench).Batch.Num() + Loaded.Processes.GetMachine(Oven).Batch.Num() + Loaded.Processes.GetMachine(Cold).Batch.Num() > 0);
	for (int32 Step = 0; Step < 600; ++Step)
	{
		if (Step == 100)
		{
			const int32 List[] = { T.Bake };
			P.SetRecipes(Oven, List);
			Loaded.Processes.SetRecipes(Oven, List);
			T.Put(World, Store, T.Clump, 20.0);
			T.Put(Loaded, Store, T.Clump, 20.0);
		}
		World.Step(0.1f);
		Loaded.Step(0.1f);
	}
	TestEqual(TEXT("A minute later both are the same, bit for bit"), Loaded.ComputeStateHash(), World.ComputeStateHash());
	TestTrue(TEXT("Free indices are the same in both"), World.Processes.AddStore() == Gone && Loaded.Processes.AddStore() == Gone &&
		T.Add(World, T.Bench, { T.Pegs }, -1, 5) == Leaves && T.Add(Loaded, T.Bench, { T.Pegs }, -1, 5) == Leaves);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
