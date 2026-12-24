#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAEconomySubsystem.h"
#include "AAGoods.h"
#include "AAHeatBridgeSubsystem.h"
#include "AASaveSubsystem.h"
#include "AATimeOfDaySubsystem.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include <limits>

namespace AAEconomyTest
{
	/** A world with the subsystems that prices need. Nothing is drawn and nobody plays. */
	struct FRig
	{
		AATests::FTestWorld World;
		UAABuildSubsystem* Pieces = nullptr;
		UAAHeatBridgeSubsystem* Heat = nullptr;
		UAAEconomySubsystem* Economy = nullptr;
		UAATimeOfDaySubsystem* Clock = nullptr;
		UAASaveSubsystem* Saves = nullptr;

		FRig()
			: World(/*bWithFloor*/ false)
		{
			Pieces = World->GetSubsystem<UAABuildSubsystem>();
			Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
			Economy = World->GetSubsystem<UAAEconomySubsystem>();
			Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
			Saves = World->GetSubsystem<UAASaveSubsystem>();
			if (Pieces)
			{
				Pieces->SetVisualsEnabled(false);
			}
		}

		bool IsReady() const { return Pieces && Heat && Economy && Clock && Saves; }

		/** Puts a store somewhere without paying for it, as the field station does. Its middle is a metre in from At. */
		int32 AddStore(int32 X, int32 Y, const FAAGoods& Goods = FAAGoods())
		{
			const int32 Id = Pieces->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(X, Y, 0)));
			if (!Goods.IsEmpty())
			{
				Heat->PutGoods(Id, Goods);
			}
			return Id;
		}

		FString GoodsOf(int32 StoreId) const
		{
			FAAGoods Goods;
			return Heat->GetStoreGoods(StoreId, Goods) ? Goods.ToText().ToString() : FString(TEXT("no store"));
		}

		/** The same to the last digit, also parts of a piece. */
		FString ExactGoodsOf(int32 StoreId) const
		{
			FAAGoods Goods;
			Heat->GetStoreGoods(StoreId, Goods);
			FString Text;
			for (const FAAGoodsLine& Line : Goods.Lines)
			{
				Text += FString::Printf(TEXT("%s %.17g "), *Line.Item.ToString(), Line.Quantity);
			}
			return Text;
		}

		/** Everything prices could change, as text: what each piece is, what each store holds, the crates. */
		FString Everything() const
		{
			FString Text;
			for (const FAAPiece& Piece : Pieces->GetPieces())
			{
				Text += FString::Printf(TEXT("%d %s (%d %d %d) %d"), Piece.Id, AABuild::TypeId(Piece.Type), Piece.Origin.X, Piece.Origin.Y, Piece.Origin.Z, Piece.Rotation);
				Text += Piece.Type == EAAPieceType::Store ? FString::Printf(TEXT(" [%s]\n"), *ExactGoodsOf(Piece.Id)) : FString(TEXT("\n"));
			}
			for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
			{
				Text += FString::Printf(TEXT("%d "), Economy->GetCrates(static_cast<EAAPieceType>(Index)));
			}
			return Text;
		}

		/** Moves the clock on to an hour of a day, without a sim step. */
		void MoveClockTo(int32 Day, double Hours)
		{
			const double Ahead = (Day * 24.0 + Hours) - (Clock->GetDay() * 24.0 + Clock->GetHours());
			Clock->AdvanceGameSeconds(Ahead * 3600.0 / UAATimeOfDaySubsystem::ClockSecondsPerSimSecond());
		}
	};

	FAAPiece Piece(EAAPieceType Type, int32 X, int32 Y, int32 Z = 0, uint8 Rotation = 0)
	{
		return FAAPiece(Type, FIntVector(X, Y, Z), Rotation);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomyPricesTest, "AboveAmbient.Economy.PricesAreTheTable", AATests::Flags)
bool FAAEconomyPricesTest::RunTest(const FString& Parameters)
{
	// Spec 004, B4, for whole pieces: a wall or roof is 16 m2, a door or vent comes on top.
	const TPair<EAAPieceType, const TCHAR*> Table[] = {
		{ EAAPieceType::Foundation, TEXT("16 kg timber") },
		{ EAAPieceType::Wall, TEXT("48 kg timber") },
		{ EAAPieceType::DoorWall, TEXT("58 kg timber, 2 rods") },
		{ EAAPieceType::Roof, TEXT("48 kg timber") },
		{ EAAPieceType::Stove, TEXT("6 bricks, 2 plates") },
		{ EAAPieceType::Bloomery, TEXT("27 bricks, 40 kg clay, 4 rods") },
		{ EAAPieceType::BrickWall, TEXT("4 bricks, 6.4 kg quicklime") },
		{ EAAPieceType::RoofVent, TEXT("56 kg timber, 2 rods") },
		{ EAAPieceType::WallVent, TEXT("53 kg timber, 1 rod") },
		{ EAAPieceType::Kiln, TEXT("18 bricks, 30 kg clay") },
		{ EAAPieceType::Crusher, TEXT("2 frames, 2 plates") },
		{ EAAPieceType::Press, TEXT("3 frames, 1 coil") },
		{ EAAPieceType::Assembler, TEXT("2 frames, 2 coils") },
		{ EAAPieceType::Store, TEXT("60 kg timber, 4 rods") },
		{ EAAPieceType::Board, TEXT("") },
	};
	TestEqual(TEXT("every type is in the table"), static_cast<int32>(UE_ARRAY_COUNT(Table)), static_cast<int32>(EAAPieceType::Count));
	for (const TPair<EAAPieceType, const TCHAR*>& Row : Table)
	{
		const FAAGoods Price = UAAEconomySubsystem::PriceOf(Row.Key);
		TestEqual(FString::Printf(TEXT("price of %s"), AABuild::TypeId(Row.Key)), Price.ToText().ToString(), FString(Row.Value));
		TestEqual(FString::Printf(TEXT("%s can be built if it has a price"), AABuild::TypeId(Row.Key)), UAAEconomySubsystem::CanBeBuilt(Row.Key), Row.Key != EAAPieceType::Board);
		for (const FAAGoodsLine& Line : Price.Lines)
		{
			TestTrue(FString::Printf(TEXT("%s is an item"), *Line.Item.ToString()), AAGoods::AllItems().Contains(Line.Item));
		}
	}
	TestTrue(TEXT("no price for something that is no piece"), UAAEconomySubsystem::PriceOf(EAAPieceType::Count).IsEmpty());

	// What the player arrives with is enough for the first hut, 8 x 12 m of timber.
	FAAGoods Hut;
	Hut.Add(UAAEconomySubsystem::PriceOf(EAAPieceType::Foundation), 6.0);
	Hut.Add(UAAEconomySubsystem::PriceOf(EAAPieceType::Wall), 9.0);
	Hut.Add(UAAEconomySubsystem::PriceOf(EAAPieceType::DoorWall), 1.0);
	Hut.Add(UAAEconomySubsystem::PriceOf(EAAPieceType::Roof), 6.0);
	TestEqual(TEXT("an 8 x 12 m hut"), Hut.ToText().ToString(), FString(TEXT("874 kg timber, 2 rods")));
	TestTrue(TEXT("the arrival pays for it"), UAAEconomySubsystem::StartingGoods().Lacks(Hut).IsEmpty());

	// The words that prices are read with.
	TestEqual(TEXT("what is asked and what there is"), AAGoods::AmountOfText(TEXT("timber"), 48.0, 1000.0).ToString(), FString(TEXT("48 of 1,000 kg timber")));
	TestEqual(TEXT("in pieces"), AAGoods::AmountOfText(TEXT("iron_rod"), 2.0, 24.0).ToString(), FString(TEXT("2 of 24 rods")));
	const FAAGoods Have = { { TEXT("brick"), 5.0 }, { TEXT("clay"), 40.0 } };
	TestEqual(TEXT("what is lacking"), Have.Lacks(UAAEconomySubsystem::PriceOf(EAAPieceType::Bloomery)).ToText().ToString(), FString(TEXT("22 bricks, 4 rods")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomyPayingTest, "AboveAmbient.Economy.TheNearestStoreThatCanPays", AATests::Flags)
bool FAAEconomyPayingTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	FRig Rig;
	if (!TestTrue(TEXT("the subsystems"), Rig.IsReady()))
	{
		return false;
	}
	FText Why;
	TestEqual(TEXT("no store anywhere: nothing is built"), Rig.Economy->Build(Piece(EAAPieceType::Wall, 0, 10), &Why), 0);
	TestEqual(TEXT("and why"), Why.ToString(), FString(TEXT("No store within 40 m")));

	// Two stores 30 m apart, middles at (1, 1) and (31, 1).
	const int32 West = Rig.AddStore(0, 0, { { TEXT("timber"), 100.0 }, { TEXT("iron_rod"), 1.0 } });
	const int32 East = Rig.AddStore(30, 0, { { TEXT("timber"), 100.0 }, { TEXT("iron_rod"), 10.0 } });
	TestEqual(TEXT("the nearest store to a place in the west"), Rig.Economy->FindStore(FVector(10.0, 5.0, 0.0)), West);
	TestEqual(TEXT("the nearest store to a place in the east"), Rig.Economy->FindStore(FVector(20.0, 5.0, 0.0)), East);
	TestEqual(TEXT("just in the middle: the older one"), Rig.Economy->FindStore(FVector(16.0, 5.0, 0.0)), West);
	TestEqual(TEXT("height does not count"), Rig.Economy->FindStore(FVector(10.0, 5.0, 25.0)), West);

	TestTrue(TEXT("a wall in the west"), Rig.Economy->Build(Piece(EAAPieceType::Wall, 8, 4)) != 0);
	TestEqual(TEXT("the west has paid"), Rig.GoodsOf(West), FString(TEXT("52 kg timber, 1 rod")));
	TestEqual(TEXT("the east has not"), Rig.GoodsOf(East), FString(TEXT("100 kg timber, 10 rods")));

	// The west has 52 of the 58 kg and one of the two rods of a wall with a door: the east pays all of it.
	TestTrue(TEXT("a wall with a door in the west"), Rig.Economy->Build(Piece(EAAPieceType::DoorWall, 8, 8)) != 0);
	TestEqual(TEXT("the west has not paid"), Rig.GoodsOf(West), FString(TEXT("52 kg timber, 1 rod")));
	TestEqual(TEXT("the east has paid all of it"), Rig.GoodsOf(East), FString(TEXT("42 kg timber, 8 rods")));

	// Together they have enough for another, alone neither has: never from two.
	const FString Before = Rig.Everything();
	TestFalse(TEXT("not from two stores: asked"), Rig.Economy->CanAfford(Piece(EAAPieceType::DoorWall, 8, 12)));
	TestEqual(TEXT("not from two stores: built"), Rig.Economy->Build(Piece(EAAPieceType::DoorWall, 8, 12), &Why), 0);
	TestEqual(TEXT("what is missing: of the store that lacks least"), Why.ToString(), FString(TEXT("16 kg timber missing")));
	TestEqual(TEXT("neither has paid"), Rig.Everything(), Before);
	TestEqual(TEXT("several things missing"), Rig.Economy->PlanPayment(EAAPieceType::Bloomery, FVector(8.0, 8.0, 0.0)).Why.ToString(), FString(TEXT("27 bricks, 40 kg clay missing")));

	// The last 48 kg go, to nothing.
	TestTrue(TEXT("a wall for 48 of 52 kg"), Rig.Economy->Build(Piece(EAAPieceType::Wall, 8, 12)) != 0);
	TestTrue(TEXT("exactly what is there is enough"), Rig.Heat->PutGoods(West, { { TEXT("timber"), 44.0 } }) && Rig.Economy->Build(Piece(EAAPieceType::Wall, 8, 16)) != 0);
	TestEqual(TEXT("nothing but the rod is left"), Rig.GoodsOf(West), FString(TEXT("1 rod")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomyReachTest, "AboveAmbient.Economy.AStoreReaches40Metres", AATests::Flags)
bool FAAEconomyReachTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	FRig Rig;
	if (!TestTrue(TEXT("the subsystems"), Rig.IsReady()))
	{
		return false;
	}
	Rig.AddStore(0, 0, { { TEXT("timber"), 5000.0 }, { TEXT("iron_rod"), 100.0 } });  // its middle is (1, 1)
	TestTrue(TEXT("a foundation with its middle 40 m away"), Rig.Economy->CanAfford(Piece(EAAPieceType::Foundation, 39, -1)));
	TestFalse(TEXT("one 41 m away"), Rig.Economy->CanAfford(Piece(EAAPieceType::Foundation, 40, -1)));
	TestTrue(TEXT("the other way too"), Rig.Economy->CanAfford(Piece(EAAPieceType::Foundation, -41, -1)));
	TestFalse(TEXT("and one farther"), Rig.Economy->CanAfford(Piece(EAAPieceType::Foundation, -42, -1)));

	// The middle of a wall is that of its base line, whichever way it runs; that of a machine turns with it.
	TestEqual(TEXT("wall along y"), UAAEconomySubsystem::FootprintMiddle(Piece(EAAPieceType::Wall, 4, 0, 0, 0)), FVector(4.0, 2.0, 0.0));
	TestEqual(TEXT("wall along x"), UAAEconomySubsystem::FootprintMiddle(Piece(EAAPieceType::BrickWall, 4, 0, 0, 3)), FVector(6.0, 0.0, 0.0));
	TestEqual(TEXT("roof"), UAAEconomySubsystem::FootprintMiddle(Piece(EAAPieceType::RoofVent, 4, 0, 4, 0)), FVector(6.0, 2.0, 4.0));
	TestEqual(TEXT("crusher"), UAAEconomySubsystem::FootprintMiddle(Piece(EAAPieceType::Crusher, 4, 0, 0, 0)), FVector(5.0, 1.5, 0.0));
	TestEqual(TEXT("crusher, turned"), UAAEconomySubsystem::FootprintMiddle(Piece(EAAPieceType::Crusher, 4, 0, 0, 1)), FVector(5.5, 1.0, 0.0));

	// A new site: its first store is paid from here too, and then it serves from there.
	const int32 Site = Rig.Economy->Build(Piece(EAAPieceType::Store, 38, 0));
	TestTrue(TEXT("a store 38 m away"), Site != 0);
	TestEqual(TEXT("it is empty"), Rig.GoodsOf(Site), FString());
	FText Why;
	TestEqual(TEXT("beyond the first store only the empty one is in reach"), Rig.Economy->Build(Piece(EAAPieceType::Foundation, 50, 0), &Why), 0);
	TestEqual(TEXT("so everything is missing"), Why.ToString(), FString(TEXT("16 kg timber missing")));
	Rig.Heat->PutGoods(Site, { { TEXT("timber"), 20.0 } });
	TestTrue(TEXT("with timber in it, it pays"), Rig.Economy->Build(Piece(EAAPieceType::Foundation, 50, 0), &Why) != 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomyCratesTest, "AboveAmbient.Economy.CratesAndRefunds", AATests::Flags)
bool FAAEconomyCratesTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	FRig Rig;
	if (!TestTrue(TEXT("the subsystems"), Rig.IsReady()))
	{
		return false;
	}
	const FAAGoods TwoStoves = { { TEXT("brick"), 12.0 }, { TEXT("iron_plate"), 4.0 }, { TEXT("timber"), 200.0 }, { TEXT("iron_rod"), 10.0 } };
	const int32 Station = Rig.AddStore(0, 0, TwoStoves);
	const FString Full = Rig.GoodsOf(Station);
	TestEqual(TEXT("no crates at first"), Rig.Economy->GetCrates(EAAPieceType::Stove), 0);
	Rig.Economy->AddCrates(EAAPieceType::Stove, 1);
	Rig.Economy->AddCrates(EAAPieceType::Wall, 3);
	TestEqual(TEXT("walls don't come in crates"), Rig.Economy->GetCrates(EAAPieceType::Wall), 0);

	// The first stove comes from its crate, the second is bought.
	const int32 Crated = Rig.Economy->Build(Piece(EAAPieceType::Stove, 5, 0));
	TestTrue(TEXT("a stove from its crate"), Crated != 0);
	TestEqual(TEXT("costs no goods"), Rig.GoodsOf(Station), Full);
	TestEqual(TEXT("the crate is gone"), Rig.Economy->GetCrates(EAAPieceType::Stove), 0);
	const int32 Bought = Rig.Economy->Build(Piece(EAAPieceType::Stove, 7, 0));
	TestTrue(TEXT("a stove that is bought"), Bought != 0);
	// A store lists its goods in the order of Data/items.json, whatever came first.
	TestEqual(TEXT("costs its price"), Rig.GoodsOf(Station), FString(TEXT("200 kg timber, 6 bricks, 2 plates, 10 rods")));

	// Removed in the same order: the crate comes back as a crate, the goods as goods.
	const FAARefund Plan = Rig.Economy->PlanRefund(Crated);
	TestTrue(TEXT("told before: back into the crate, no goods"), Plan.bPossible && Plan.bToCrate && Plan.Paid.IsEmpty());
	TestTrue(TEXT("removed"), Rig.Economy->Remove(Crated));
	TestEqual(TEXT("one crate again"), Rig.Economy->GetCrates(EAAPieceType::Stove), 1);
	TestEqual(TEXT("and no goods"), Rig.GoodsOf(Station), FString(TEXT("200 kg timber, 6 bricks, 2 plates, 10 rods")));
	TestTrue(TEXT("the bought one is removed"), Rig.Economy->Remove(Bought));
	TestEqual(TEXT("still one crate"), Rig.Economy->GetCrates(EAAPieceType::Stove), 1);
	TestEqual(TEXT("and everything is back"), Rig.GoodsOf(Station), Full);

	// Every kind of piece gives back exactly what it took.
	Rig.Heat->PutGoods(Station, { { TEXT("brick"), 100.0 }, { TEXT("clay"), 100.0 }, { TEXT("quicklime"), 10.0 }, { TEXT("iron_plate"), 10.0 }, { TEXT("frame"), 10.0 }, { TEXT("coil"), 10.0 } });
	Rig.Economy->AddCrates(EAAPieceType::Stove, -5);
	TestEqual(TEXT("fewer than none is none"), Rig.Economy->GetCrates(EAAPieceType::Stove), 0);
	FAAGoods Before;
	Rig.Heat->GetStoreGoods(Station, Before);
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		if (!UAAEconomySubsystem::CanBeBuilt(Type))
		{
			continue;
		}
		FText Why;
		const int32 Id = Rig.Economy->Build(Piece(Type, 12, 12, AABuild::IsRoof(Type) ? 4 : 0, 1), &Why);
		if (!TestTrue(FString::Printf(TEXT("%s is built (%s)"), AABuild::TypeId(Type), *Why.ToString()), Id != 0))
		{
			continue;
		}
		FAAGoods Now;
		Rig.Heat->GetStoreGoods(Station, Now);
		const FAAGoods Price = UAAEconomySubsystem::PriceOf(Type);
		const FAAGoods Cost = Now.Lacks(Before);
		TestTrue(FString::Printf(TEXT("%s has cost its price (%s)"), AABuild::TypeId(Type), *Cost.ToText().ToString()), Cost.Lacks(Price).IsEmpty() && Price.Lacks(Cost).IsEmpty());
		TestTrue(FString::Printf(TEXT("%s is removed"), AABuild::TypeId(Type)), Rig.Economy->Remove(Id));
		Rig.Heat->GetStoreGoods(Station, Now);
		TestTrue(FString::Printf(TEXT("%s: all is back, and no more"), AABuild::TypeId(Type)), Now.Lacks(Before).IsEmpty() && Before.Lacks(Now).IsEmpty());
	}

	// A piece that nobody paid for, such as the station's walls, gives nothing back.
	const int32 Gift = Rig.Pieces->PlacePiece(Piece(EAAPieceType::Wall, 20, 0));
	const FAARefund GiftPlan = Rig.Economy->PlanRefund(Gift);
	TestTrue(TEXT("a wall of the station can go, for nothing"), GiftPlan.bPossible && GiftPlan.Paid.IsEmpty() && Rig.Economy->Remove(Gift));
	FAAGoods After;
	Rig.Heat->GetStoreGoods(Station, After);
	TestTrue(TEXT("nothing came of it"), Before.Lacks(After).IsEmpty());
	Rig.Economy->AddCrates(EAAPieceType::Press, MAX_int32);
	Rig.Economy->AddCrates(EAAPieceType::Press, MAX_int32);
	TestTrue(TEXT("an absurd number of crates stays a number"), Rig.Economy->GetCrates(EAAPieceType::Press) > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomyStoresTest, "AboveAmbient.Economy.StoresHandOverTheirGoods", AATests::Flags)
bool FAAEconomyStoresTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	FRig Rig;
	if (!TestTrue(TEXT("the subsystems"), Rig.IsReady()))
	{
		return false;
	}
	// The station with its board; a store 38 m to the east; one 22 m farther on, out of the station's reach.
	const FAAGoods Rich = { { TEXT("timber"), 500.0 }, { TEXT("iron_rod"), 20.0 }, { TEXT("brick"), 20.0 }, { TEXT("iron_plate"), 4.0 } };
	const int32 Station = Rig.AddStore(0, 0, Rich);
	const int32 Board = Rig.Pieces->PlacePiece(Piece(EAAPieceType::Board, 3, 0));
	const int32 Middle = Rig.Economy->Build(Piece(EAAPieceType::Store, 38, 0));
	Rig.Heat->PutGoods(Middle, Rich);
	const int32 Far = Rig.Economy->Build(Piece(EAAPieceType::Store, 60, 0));
	TestTrue(TEXT("three stores"), Station != 0 && Board != 0 && Middle != 0 && Far != 0);
	TestEqual(TEXT("the station's store"), Rig.Economy->GetStationStore(), Station);

	FText Why;
	FString Before = Rig.Everything();
	TestFalse(TEXT("the station's store stays"), Rig.Economy->Remove(Station, &Why));
	TestEqual(TEXT("why"), Why.ToString(), FString(TEXT("The station's store can't be removed")));
	TestFalse(TEXT("the station's board stays"), Rig.Economy->Remove(Board, &Why));
	TestEqual(TEXT("why"), Why.ToString(), FString(TEXT("The station's board can't be removed")));
	TestEqual(TEXT("nothing has changed"), Rig.Everything(), Before);

	// A stove from a crate and one that is bought, both near the far store only.
	Rig.Heat->PutGoods(Far, { { TEXT("brick"), 6.0 }, { TEXT("iron_plate"), 2.0 }, { TEXT("coal"), 5.0 } });
	Rig.Economy->AddCrates(EAAPieceType::Stove, 1);
	const int32 Crated = Rig.Economy->Build(Piece(EAAPieceType::Stove, 60, 5));
	const int32 Bought = Rig.Economy->Build(Piece(EAAPieceType::Stove, 62, 5));
	TestTrue(TEXT("two stoves"), Crated != 0 && Bought != 0);

	// The middle store goes: 440 kg of its timber are left after the far store was paid. All of it, and what the
	// store cost, goes to the far store, which is nearer than the station's.
	TestTrue(TEXT("the middle store is removed"), Rig.Economy->Remove(Middle, &Why));
	TestEqual(TEXT("the nearest other store has everything"), Rig.Heat->CountGoods(Far, TEXT("timber")), 500.0 - 60.0 + 60.0);
	TestEqual(TEXT("rods too"), Rig.Heat->CountGoods(Far, TEXT("iron_rod")), 20.0 - 4.0 + 4.0);
	TestEqual(TEXT("and what was there stays"), Rig.Heat->CountGoods(Far, TEXT("coal")), 5.0);

	// The far store is alone now: it holds goods, and nothing near could take them.
	Before = Rig.Everything();
	TestFalse(TEXT("the last store near can't go"), Rig.Economy->Remove(Far, &Why));
	TestTrue(FString::Printf(TEXT("why: %s"), *Why.ToString()), Why.ToString().StartsWith(TEXT("No other store within 40 m for ")));
	TestEqual(TEXT("nothing has changed"), Rig.Everything(), Before);

	// Emptied, it still can't: what it cost has no store to go to.
	FAAGoods All;
	Rig.Heat->GetStoreGoods(Far, All);
	TestTrue(TEXT("emptied"), Rig.Heat->TakeGoods(Far, All));
	TestFalse(TEXT("nor empty, for its price"), Rig.Economy->Remove(Far, &Why));
	TestEqual(TEXT("why"), Why.ToString(), FString(TEXT("No other store within 40 m for 60 kg timber, 4 rods")));

	// Out of every store's reach: a crate can be packed, goods can't come back.
	Rig.Pieces->RemovePiece(Far);
	Before = Rig.Everything();
	TestFalse(TEXT("a bought stove out of reach stays"), Rig.Economy->Remove(Bought, &Why));
	TestEqual(TEXT("why"), Why.ToString(), FString(TEXT("No store within 40 m for 6 bricks, 2 plates")));
	TestEqual(TEXT("nothing has changed"), Rig.Everything(), Before);
	TestTrue(TEXT("one from a crate is packed"), Rig.Economy->Remove(Crated, &Why));
	TestEqual(TEXT("its crate is back"), Rig.Economy->GetCrates(EAAPieceType::Stove), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomyRefusalsTest, "AboveAmbient.Economy.RefusalsChangeNothing", AATests::Flags)
bool FAAEconomyRefusalsTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	FRig Rig;
	if (!TestTrue(TEXT("the subsystems"), Rig.IsReady()))
	{
		return false;
	}
	Rig.AddStore(0, 0, { { TEXT("timber"), 100.0 } });
	Rig.Economy->AddCrates(EAAPieceType::Kiln, 1);
	TestTrue(TEXT("a wall"), Rig.Economy->Build(Piece(EAAPieceType::Wall, 8, 0)) != 0);
	const FString Before = Rig.Everything();
	const FAAPiece Refused[] = {
		Piece(EAAPieceType::Wall, 8, 0),                             // taken
		Piece(EAAPieceType::Kiln, 0, 0),                             // from its crate, but the store stands there
		Piece(EAAPieceType::Foundation, 500, 0),                     // outside
		Piece(EAAPieceType::Foundation, MAX_int32 - 8, MIN_int32 + 8), // absurd
		Piece(EAAPieceType::Bloomery, 20, 0),                        // nothing to pay with
		Piece(EAAPieceType::Board, 20, 0),                           // not for sale
		Piece(EAAPieceType::Count, 20, 0),                           // no piece
	};
	for (const FAAPiece& Candidate : Refused)
	{
		FText Why;
		TestEqual(FString::Printf(TEXT("refused: %s at (%d, %d)"), AABuild::TypeId(Candidate.Type), Candidate.Origin.X, Candidate.Origin.Y), Rig.Economy->Build(Candidate, &Why), 0);
		TestFalse(TEXT("with a reason"), Why.IsEmpty());
		TestEqual(TEXT("and nothing has changed"), Rig.Everything(), Before);
	}
	for (const int32 Id : { 0, -1, 9999, MAX_int32 })
	{
		FText Why;
		TestFalse(FString::Printf(TEXT("piece %d can't be removed"), Id), Rig.Economy->Remove(Id, &Why));
		TestFalse(TEXT("with a reason"), Why.IsEmpty());
	}
	TestEqual(TEXT("asked without wanting to know why"), Rig.Economy->Build(Piece(EAAPieceType::Bloomery, 20, 0)), 0);
	TestFalse(TEXT("the same for removing"), Rig.Economy->Remove(0));
	TestEqual(TEXT("still nothing has changed"), Rig.Everything(), Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomyArrivalTest, "AboveAmbient.Economy.ArrivalOnceAGame", AATests::Flags)
bool FAAEconomyArrivalTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	FRig Rig;
	if (!TestTrue(TEXT("the subsystems"), Rig.IsReady()))
	{
		return false;
	}
	Rig.Economy->GiveStartingGoods(0);  // no such store: nothing, and the real call still counts
	TestEqual(TEXT("no crates without a store"), Rig.Economy->GetCrates(EAAPieceType::Press), 0);
	const int32 Station = Rig.AddStore(0, 0);
	Rig.Economy->GiveStartingGoods(Station);
	TestEqual(TEXT("the goods"), Rig.GoodsOf(Station), FString(TEXT("1,000 kg timber, 150 kg charcoal, 260 kg ore, 80 kg crushed ore, 24 rods")));
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		TestEqual(FString::Printf(TEXT("crates of %s"), AABuild::TypeId(Type)), Rig.Economy->GetCrates(Type), AABuild::IsMachine(Type) ? 1 : 0);
	}
	Rig.Economy->GiveStartingGoods(Station);
	TestEqual(TEXT("a second call gives nothing"), Rig.Heat->CountGoods(Station, TEXT("timber")), 1000.0);
	TestEqual(TEXT("nor crates"), Rig.Economy->GetCrates(EAAPieceType::Press), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomySledgeTest, "AboveAmbient.Economy.TheSledgeComesOnceAMorning", AATests::Flags)
bool FAAEconomySledgeTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	TestEqual(TEXT("what it brings"), UAAEconomySubsystem::SledgeGoods().ToText().ToString(), FString(TEXT("900 kg timber, 300 kg ore, 100 kg clay, 60 kg limestone, 40 kg copper")));
	const double Load = UAAEconomySubsystem::SledgeGoods().Count(TEXT("timber"));

	/** Counts what the delegate says. */
	struct FCounter
	{
		int32 Calls = 0;
		FAAGoods Last;
		explicit FCounter(UAAEconomySubsystem* Economy)
		{
			Economy->OnSledge.AddLambda([this](const FAAGoods& Goods) { ++Calls; Last = Goods; });
		}
	};

	{
		// Sim step by sim step (3.6 s of the clock each) over the first morning, and an hour on.
		FRig Rig;
		if (!TestTrue(TEXT("the subsystems"), Rig.IsReady()))
		{
			return false;
		}
		const int32 Station = Rig.AddStore(0, 0);
		FCounter Counter(Rig.Economy);
		Rig.Heat->AdvanceSim(1.0, true);
		Rig.MoveClockTo(1, 7.49);
		TestTrue(TEXT("steps up to just before half past seven"), Rig.Heat->AdvanceSim(0.5, true) > 0 && Rig.Clock->GetHours() < 7.5);
		TestEqual(TEXT("not yet"), Counter.Calls, 0);
		Rig.Heat->AdvanceSim(1.0, true);
		TestTrue(TEXT("past half past seven"), Rig.Clock->GetHours() > 7.5);
		TestEqual(TEXT("it has come"), Counter.Calls, 1);
		TestEqual(TEXT("with its goods, as a store lists them"), Rig.GoodsOf(Station), FString(TEXT("900 kg timber, 100 kg clay, 60 kg limestone, 300 kg ore, 40 kg copper")));
		TestEqual(TEXT("and says so"), Counter.Last.ToText().ToString(), UAAEconomySubsystem::SledgeGoods().ToText().ToString());
		Rig.Heat->AdvanceSim(30.0, true);
		TestEqual(TEXT("only once"), Counter.Calls, 1);

		// One long step over two more mornings, then a longer one over none.
		Rig.MoveClockTo(3, 8.0);
		Rig.Heat->OnSimStepped.Broadcast(0.1);
		TestEqual(TEXT("a step over two mornings brings two loads"), Rig.Heat->CountGoods(Station, TEXT("timber")), 3.0 * Load);
		Rig.MoveClockTo(4, 7.4);
		Rig.Heat->OnSimStepped.Broadcast(0.1);
		TestEqual(TEXT("a night brings none"), Rig.Heat->CountGoods(Station, TEXT("timber")), 3.0 * Load);
		Rig.Clock->SetHours(6.0);  // the harness may set the clock back
		Rig.Heat->OnSimStepped.Broadcast(0.1);
		TestEqual(TEXT("nor does a clock that is set back"), Rig.Heat->CountGoods(Station, TEXT("timber")), 3.0 * Load);
	}
	{
		// Frame by frame at 8 times speed, slow frames, half an hour before and after.
		FRig Rig;
		const int32 Station = Rig.AddStore(0, 0);
		FCounter Counter(Rig.Economy);
		Rig.Clock->SetGameSpeed(8.0);
		Rig.MoveClockTo(1, 7.2);
		for (int32 Frame = 0; Frame < 200 && Rig.Clock->GetHours() < 8.0; ++Frame)
		{
			Rig.World.Tick(1, 1.0f / 20.0f);
		}
		TestTrue(TEXT("the frames have passed half past seven"), Rig.Clock->GetHours() > 7.6);
		TestEqual(TEXT("once at 8 times speed"), Counter.Calls, 1);
		TestEqual(TEXT("one load"), Rig.Heat->CountGoods(Station, TEXT("timber")), Load);
	}
	{
		// Without a store there is nowhere to bring it, and later it does not come after all.
		FRig Rig;
		FCounter Counter(Rig.Economy);
		Rig.MoveClockTo(1, 7.6);
		Rig.Heat->AdvanceSim(0.2, true);
		const int32 Late = Rig.AddStore(0, 0);
		Rig.Heat->AdvanceSim(0.2, true);
		TestEqual(TEXT("no store, no sledge"), Counter.Calls, 0);
		TestEqual(TEXT("nor later that morning"), Rig.GoodsOf(Late), FString());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomySledgeAfterLoadTest, "AboveAmbient.Economy.TheSledgeAfterALoad", AATests::Flags)
bool FAAEconomySledgeAfterLoadTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	// Saved a minute before the sledge and a minute after it, loaded into a new game, and on for an hour.
	const double Load = UAAEconomySubsystem::SledgeGoods().Count(TEXT("timber"));
	for (const bool bBefore : { true, false })
	{
		const TCHAR* Name = bBefore ? TEXT("07:29") : TEXT("07:31");
		const double SavedHour = 7.5 + (bBefore ? -1.0 : 1.0) / 60.0;
		FString Text;
		{
			FRig Saved;
			if (!TestTrue(TEXT("the subsystems"), Saved.IsReady()))
			{
				return false;
			}
			Saved.AddStore(0, 0);
			Saved.MoveClockTo(1, SavedHour);
			Saved.Heat->OnSimStepped.Broadcast(0.1);
			TestEqual(FString::Printf(TEXT("%s: saved with the right goods"), Name), Saved.Heat->CountGoods(Saved.Economy->GetStationStore(), TEXT("timber")), bBefore ? 0.0 : Load);
			Text = Saved.Saves->SaveToString();
		}
		FRig Loaded;
		Loaded.AddStore(0, 0);
		int32 Calls = 0;
		Loaded.Economy->OnSledge.AddLambda([&Calls](const FAAGoods&) { ++Calls; });
		// The clock is another section's to load. Set here as that will do, so that this test stands alone.
		Loaded.MoveClockTo(1, SavedHour);
		FString Error;
		TestTrue(FString::Printf(TEXT("%s: loads (%s)"), Name, *Error), Loaded.Saves->LoadFromString(Text, Error));
		Loaded.Heat->AdvanceSim(100.0, true);  // an hour of the clock
		TestTrue(FString::Printf(TEXT("%s: an hour later"), Name), Loaded.Clock->GetHours() > 8.4);
		TestEqual(FString::Printf(TEXT("%s: the sledge comes %s"), Name, bBefore ? TEXT("once") : TEXT("no second time")), Calls, bBefore ? 1 : 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomySavingTest, "AboveAmbient.Economy.SavedAndLoaded", AATests::Flags)
bool FAAEconomySavingTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	FRig Rig;
	if (!TestTrue(TEXT("the subsystems"), Rig.IsReady()))
	{
		return false;
	}
	const int32 Station = Rig.AddStore(0, 0);
	Rig.Economy->GiveStartingGoods(Station);
	Rig.Heat->PutGoods(Station, { { TEXT("brick"), 20.0 }, { TEXT("iron_plate"), 4.0 }, { TEXT("quicklime"), 6.4 } });
	const int32 Crated = Rig.Economy->Build(Piece(EAAPieceType::Stove, 5, 0));
	const int32 Bought = Rig.Economy->Build(Piece(EAAPieceType::Stove, 7, 0));
	const int32 Brick = Rig.Economy->Build(Piece(EAAPieceType::BrickWall, 10, 0));
	const int32 Gift = Rig.Pieces->PlacePiece(Piece(EAAPieceType::Wall, 20, 0));
	TestTrue(TEXT("two stoves, a brick wall, a wall for nothing"), Crated != 0 && Bought != 0 && Brick != 0 && Gift != 0);
	const FString Before = Rig.Everything();
	const FString Text = Rig.Saves->SaveToString();

	// Afterwards other things happen, then it is loaded.
	Rig.Economy->AddCrates(EAAPieceType::Stove, 7);
	Rig.Economy->AddCrates(EAAPieceType::Press, -1);
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("loads (%s)"), *Error), Rig.Saves->LoadFromString(Text, Error)))
	{
		return false;
	}
	TestEqual(TEXT("all is as it was saved"), Rig.Everything(), Before);
	Rig.Economy->GiveStartingGoods(Station);
	TestEqual(TEXT("nobody arrives twice"), Rig.Everything(), Before);

	// The loaded game knows how each piece was paid for.
	TestTrue(TEXT("from its crate"), Rig.Economy->PlanRefund(Crated).bToCrate && Rig.Economy->PlanRefund(Crated).Paid.IsEmpty());
	TestEqual(TEXT("bought"), Rig.Economy->PlanRefund(Bought).Paid.ToText().ToString(), FString(TEXT("6 bricks, 2 plates")));
	TestTrue(TEXT("to the last digit"), Rig.Economy->PlanRefund(Brick).Paid.Count(TEXT("quicklime")) == UAAEconomySubsystem::PriceOf(EAAPieceType::BrickWall).Count(TEXT("quicklime")));
	TestTrue(TEXT("for nothing"), Rig.Economy->PlanRefund(Gift).bPossible && Rig.Economy->PlanRefund(Gift).Paid.IsEmpty());

	// Damaged saves are refused, and nothing changes.
	auto Damage = [this, &Rig, &Text, &Before](const TCHAR* What, TFunctionRef<void(FJsonObject&)> Change)
	{
		TSharedPtr<FJsonObject> Root;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root);
		Change(*Root->GetObjectField(TEXT("economy")));
		FString Damaged;
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Damaged));
		FString Why;
		TestFalse(FString::Printf(TEXT("refused: %s"), What), Rig.Saves->LoadFromString(Damaged, Why));
		TestTrue(FString::Printf(TEXT("%s: the reason names the part (%s)"), What, *Why), Why.StartsWith(TEXT("economy: ")));
		TestEqual(FString::Printf(TEXT("%s: nothing has changed"), What), Rig.Everything(), Before);
	};
	auto Number = [](double Value) { return MakeShared<FJsonValueNumber>(Value); };
	auto Paid = [](double Id, const TCHAR* Item, double Quantity)
	{
		const TSharedRef<FJsonObject> Goods = MakeShared<FJsonObject>();
		Goods->SetNumberField(Item, Quantity);
		const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("id"), Id);
		Entry->SetObjectField(TEXT("goods"), Goods);
		return TArray<TSharedPtr<FJsonValue>>{ MakeShared<FJsonValueObject>(Entry) };
	};
	Damage(TEXT("no sledge clock"), [](FJsonObject& Section) { Section.RemoveField(TEXT("sledgeClock")); });
	Damage(TEXT("no word on the arrival"), [](FJsonObject& Section) { Section.RemoveField(TEXT("arrived")); });
	Damage(TEXT("no crates"), [](FJsonObject& Section) { Section.RemoveField(TEXT("crates")); });
	Damage(TEXT("half a crate"), [](FJsonObject& Section) { Section.GetObjectField(TEXT("crates"))->SetNumberField(TEXT("Press"), 0.5); });
	Damage(TEXT("fewer crates than none"), [](FJsonObject& Section) { Section.GetObjectField(TEXT("crates"))->SetNumberField(TEXT("Press"), -1.0); });
	Damage(TEXT("a wall in a crate"), [](FJsonObject& Section) { Section.GetObjectField(TEXT("crates"))->SetNumberField(TEXT("Wall"), 1.0); });
	Damage(TEXT("a machine nobody knows"), [](FJsonObject& Section) { Section.GetObjectField(TEXT("crates"))->SetNumberField(TEXT("Teapot"), 1.0); });
	Damage(TEXT("a crate for piece 0"), [&Number](FJsonObject& Section) { Section.SetArrayField(TEXT("fromCrates"), { Number(0.0) }); });
	Damage(TEXT("no list of crates' pieces"), [](FJsonObject& Section) { Section.RemoveField(TEXT("fromCrates")); });
	Damage(TEXT("no list of what was paid"), [](FJsonObject& Section) { Section.RemoveField(TEXT("paid")); });
	Damage(TEXT("paid with something unknown"), [&Paid](FJsonObject& Section) { Section.SetArrayField(TEXT("paid"), Paid(3.0, TEXT("gold"), 1.0)); });
	Damage(TEXT("paid less than nothing"), [&Paid](FJsonObject& Section) { Section.SetArrayField(TEXT("paid"), Paid(3.0, TEXT("timber"), -5.0)); });
	Damage(TEXT("paid for piece 1.5"), [&Paid](FJsonObject& Section) { Section.SetArrayField(TEXT("paid"), Paid(1.5, TEXT("timber"), 5.0)); });

	// Loaded before the arrival (a save from a world without a station): the arrival is still to come.
	{
		FRig Fresh;
		const FString Empty = Fresh.Saves->SaveToString();
		const int32 Store = Fresh.AddStore(0, 0);
		TestTrue(TEXT("a save of an empty world loads"), Fresh.Saves->LoadFromString(Empty, Error));
		if (Fresh.Pieces->FindPiece(Store) != nullptr)  // gone once saves hold the pieces too
		{
			Fresh.Economy->GiveStartingGoods(Store);
			TestEqual(TEXT("the arrival"), Fresh.Economy->GetCrates(EAAPieceType::Kiln), 1);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEconomyGivesWayTest, "AboveAmbient.Economy.OnlyTheDifferenceIsPaid", AATests::Flags)
bool FAAEconomyGivesWayTest::RunTest(const FString& Parameters)
{
	using namespace AAEconomyTest;
	FRig Rig;
	if (!TestTrue(TEXT("the subsystems"), Rig.IsReady()))
	{
		return false;
	}
	const FAAGoods Plenty = { { TEXT("timber"), 1000.0 }, { TEXT("brick"), 40.0 }, { TEXT("quicklime"), 60.0 }, { TEXT("iron_rod"), 20.0 } };
	const int32 Store = Rig.AddStore(20, 0, Plenty);
	auto Holds = [&Rig](int32 StoreId, const FAAGoods& Wanted)
	{
		FAAGoods There;
		Rig.Heat->GetStoreGoods(StoreId, There);
		return There.Lacks(Wanted).IsEmpty() && Wanted.Lacks(There).IsEmpty();
	};

	// Every kind for every other: the store has what it had, less what the piece that stands there now costs.
	const EAAPieceType Walls[] = { EAAPieceType::Wall, EAAPieceType::DoorWall, EAAPieceType::BrickWall, EAAPieceType::WallVent };
	const EAAPieceType Roofs[] = { EAAPieceType::Roof, EAAPieceType::RoofVent };
	FText Why;
	auto TryAll = [&](TConstArrayView<EAAPieceType> Types, int32 Z)
	{
		int32 Id = Rig.Economy->Build(Piece(Types[0], 0, 0, Z), &Why);
		for (int32 Round = 1; Round < 24; ++Round)
		{
			// Through all ordered pairs, among them the same again.
			const EAAPieceType Old = Rig.Pieces->FindPiece(Id)->Type;
			const EAAPieceType New = Types[(Round * 7 / 3 + Round / Types.Num()) % Types.Num()];
			const FString What = FString::Printf(TEXT("%s for %s: "), AABuild::TypeId(New), AABuild::TypeId(Old));
			const FAAPiece Wanted = Piece(New, 0, 0, Z, static_cast<uint8>(AABuild::IsWall(New) ? Round % 2 * 2 : 0));
			const FAAPayment Plan = Rig.Economy->PlanPayment(Wanted);
			const FString Before = Rig.Everything();
			const int32 NewId = Rig.Economy->Build(Wanted, &Why);
			if (Old == New)
			{
				TestTrue(What + TEXT("refused, and nothing has changed"), NewId == 0 && Rig.Everything() == Before);
				continue;
			}
			TestTrue(What + TEXT("built"), NewId != 0 && Plan.bPossible && Plan.ReplacedId == Id);
			Id = NewId;
			for (const FAAGoodsLine& Line : Plan.Price.Lines)
			{
				TestTrue(What + TEXT("each good is paid or given back"), Line.Quantity > 0.0 && Plan.GivenBack.Count(Line.Item) == 0.0);
			}
			FAAGoods Left = Plenty;
			Left.Add(UAAEconomySubsystem::PriceOf(New), -1.0);
			TestTrue(What + TEXT("the store has all but its price: ") + Rig.GoodsOf(Store), Holds(Store, Left));
			TestTrue(What + TEXT("which would come back"), Rig.Economy->PlanRefund(Id).Paid.ToText().EqualTo(UAAEconomySubsystem::PriceOf(New).ToText()));
		}
		TestTrue(TEXT("the last one goes"), Rig.Economy->Remove(Id, &Why));
		TestTrue(TEXT("and all is there again: ") + Rig.GoodsOf(Store), Holds(Store, Plenty));
	};
	TryAll(Walls, 0);
	TryAll(Roofs, 4);

	const FAAPayment VentForWall = [&]()
	{
		Rig.Economy->Build(Piece(EAAPieceType::Wall, 0, 0));
		return Rig.Economy->PlanPayment(Piece(EAAPieceType::WallVent, 0, 0));
	}();
	TestEqual(TEXT("a vent for a wall costs 5 kg and a rod"), VentForWall.Price.ToText().ToString(), FString(TEXT("5 kg timber, 1 rod")));
	TestTrue(TEXT("and gives nothing back"), VentForWall.GivenBack.IsEmpty());
	const FAAPayment BricksForWall = Rig.Economy->PlanPayment(Piece(EAAPieceType::BrickWall, 0, 0));
	TestEqual(TEXT("bricks for a wall"), BricksForWall.Price.ToText().ToString(), FString(TEXT("4 bricks, 6.4 kg quicklime")));
	TestEqual(TEXT("give its timber back"), BricksForWall.GivenBack.ToText().ToString(), FString(TEXT("48 kg timber")));

	// With nothing in the store but what comes back.
	FRig Poor;
	const int32 Small = Poor.AddStore(20, 0, { { TEXT("timber"), 48.0 } });
	TestTrue(TEXT("the only wall there is timber for"), Poor.Economy->Build(Piece(EAAPieceType::Wall, 0, 0)) != 0);
	FString Before = Poor.Everything();
	TestTrue(TEXT("not enough: refused as a whole"), Poor.Economy->Build(Piece(EAAPieceType::DoorWall, 0, 0), &Why) == 0 && !Poor.Economy->CanAfford(Piece(EAAPieceType::DoorWall, 0, 0)));
	TestEqual(TEXT("and why"), Why.ToString(), FString(TEXT("10 kg timber, 2 rods missing")));
	TestEqual(TEXT("the wall stands and nothing is gone"), Poor.Everything(), Before);
	Poor.Heat->PutGoods(Small, { { TEXT("timber"), 10.0 }, { TEXT("iron_rod"), 2.0 } });
	TestTrue(TEXT("with just that it goes"), Poor.Economy->Build(Piece(EAAPieceType::DoorWall, 0, 0)) != 0);
	FAAGoods Nothing;
	Poor.Heat->GetStoreGoods(Small, Nothing);
	TestTrue(TEXT("the store is empty"), Nothing.IsEmpty());
	TestTrue(TEXT("back to a plain wall, from an empty store"), Poor.Economy->Build(Piece(EAAPieceType::Wall, 0, 0)) != 0);
	TestEqual(TEXT("and the door's timber and rods are back"), Poor.GoodsOf(Small), FString(TEXT("10 kg timber, 2 rods")));

	// Of two stores the near one lacks a rod: the far one pays, and has what comes back.
	FRig Two;
	const int32 Near = Two.AddStore(6, 0, { { TEXT("timber"), 60.0 } });
	const int32 Far = Two.AddStore(20, 0, { { TEXT("brick"), 9.0 }, { TEXT("quicklime"), 9.0 } });
	TestTrue(TEXT("a wall from the near one"), Two.Economy->Build(Piece(EAAPieceType::Wall, 0, 0)) != 0);
	TestTrue(TEXT("bricks from the far one"), Two.Economy->Build(Piece(EAAPieceType::BrickWall, 0, 0)) != 0);
	TestEqual(TEXT("the near one"), Two.GoodsOf(Near), FString(TEXT("12 kg timber")));
	TestEqual(TEXT("the far one"), Two.GoodsOf(Far), FString(TEXT("48 kg timber, 5 bricks, 2.6 kg quicklime")));

	// The station's own walls gave nobody anything: the new one costs its full price, and gives that back.
	FRig Station;
	Station.Pieces->PlaceFieldStation(FIntVector(-4, -4, 0));
	const int32 Own = Station.Pieces->GetStationStore();
	Station.Heat->PutGoods(Own, { { TEXT("timber"), 53.0 }, { TEXT("iron_rod"), 1.0 } });
	const FAAPiece OldWall = *Station.Pieces->GetPieces().FindByPredicate([](const FAAPiece& Each) { return Each.Type == EAAPieceType::Wall; });
	FAAPiece Vent = OldWall;
	Vent.Type = EAAPieceType::WallVent;
	TestEqual(TEXT("the full price"), Station.Economy->PlanPayment(Vent).Price.ToText().ToString(), FString(TEXT("53 kg timber, 1 rod")));
	const int32 VentId = Station.Economy->Build(Vent);
	FAAGoods Left;
	Station.Heat->GetStoreGoods(Own, Left);
	TestTrue(TEXT("paid, and nothing came back"), VentId != 0 && Left.IsEmpty());

	// It is remembered through a save.
	FString Error;
	TestTrue(TEXT("saved and loaded"), Station.Saves->LoadFromString(Station.Saves->SaveToString(), Error));
	TestEqual(TEXT("then a plain wall for it gives 5 kg and a rod back"), Station.Economy->PlanPayment(OldWall).GivenBack.ToText().ToString(), FString(TEXT("5 kg timber, 1 rod")));
	TestTrue(TEXT("and it does"), Station.Economy->Build(OldWall) != 0 && Station.GoodsOf(Own) == TEXT("5 kg timber, 1 rod"));

	// Beyond the reach of any store nothing changes hands.
	FRig Away;
	Away.AddStore(0, 0, Plenty);
	Away.Pieces->PlacePiece(Piece(EAAPieceType::Wall, 50, 0));
	Before = Away.Everything();
	TestTrue(TEXT("no store near"), Away.Economy->Build(Piece(EAAPieceType::WallVent, 50, 0), &Why) == 0 && Why.ToString() == TEXT("No store within 40 m"));
	TestEqual(TEXT("the wall stands"), Away.Everything(), Before);
	return true;
}

#endif
