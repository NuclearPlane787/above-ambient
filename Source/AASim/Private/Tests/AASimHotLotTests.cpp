#include "AASimBelt.h"
#include "AASimProcess.h"
#include "AASimTestCommon.h"
#include "AASimWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

// Spec 003a, stage F: belts by volume, and hot lots.

namespace
{
	using namespace AASimTests;

	FAACellBox HBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	struct FBeltData
	{
		FAAComponentTable Components;
		FAAItemTable Items;
		FAABuildingTable Buildings;
		FAARecipeTable Recipes;
		FAABeltTierTable Tiers;
		FAAMaterialTable Materials;
		int32 Normal = -1;
		int32 Hot = -1;

		bool Load(FAutomationTestBase& Test)
		{
			FString Error;
			// The fast materials, and items and recipes with the same time scale: lots that cool within the tests' runs.
			if (!Components.LoadDefault(Error) || !LoadFastItems(Items, Components, Error) || !Buildings.LoadDefault(Error) ||
				!LoadFastRecipes(Recipes, Components, Items, Buildings, Error) || !Tiers.LoadDefault(Error) || !LoadFastMaterials(Test, Materials))
			{
				Test.AddError(FString::Printf(TEXT("data did not load: %s"), *Error));
				return false;
			}
			Normal = Tiers.Find(TEXT("belt"));
			Hot = Tiers.Find(TEXT("hot_belt"));
			return Normal >= 0 && Hot >= 0;
		}

		void InitBelts(FAABeltSystem& Belts, double SlotLength = 1.0) const
		{
			Belts.Init(SlotLength);
			Belts.SetComponentCount(Components.Num());
			Belts.SetItemTable(Items);
		}

		/** A heat world of still air in which nothing leaves and nothing rises. */
		void InitHeat(FAAHeatWorld& Heat, float Kelvin, const FAACellBox& Region) const
		{
			FAAHeatParams Params = TestParams(1.0f);
			Params.AmbientLossCoefficient = 0.0f;
			Params.BuoyancyDiffusivity = 0.0f;
			Params.AmbientTemperature = Kelvin;
			Heat.Init(Materials, Params);
			Heat.EnsureChunks(Region);
			Heat.SetTemperature(Region, Kelvin);
		}
	};
}

/**
 * A lot carries its temperature as energy: making, merging and splitting.
 * Tolerances: 1e-12 relative (one multiplication and one division of doubles).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAALotEnergyTest, "AASim.Lot.CarriesHeat", AASimTests::Flags)
bool FAALotEnergyTest::RunTest(const FString& Parameters)
{
	FBeltData D;
	FAAMaterialTable Materials;
	FString Error;
	if (!D.Load(*this) || !LoadFastMaterials(*this, Materials))
	{
		return false;
	}
	TestEqual(TEXT("Item specific heat is scaled by the same factor as materials"), D.Items.TimeScale, Materials.TimeScale, 1.0e-12);
	const int32 Bloom = D.Items.Find(TEXT("iron_bloom"));
	const int32 Charcoal = D.Items.Find(TEXT("charcoal"));
	const FAAItem& BloomItem = D.Items[Bloom];

	FAALot A = D.Items.MakeLot(Bloom, 2.0, 1400.0);
	TestEqual(TEXT("A made lot has energy mass x specific heat x temperature"), A.Energy, 2.0 * BloomItem.MassPerPiece * BloomItem.SpecificHeat * 1400.0, 1.0e-6);
	TestEqual(TEXT("...and reads back its temperature"), D.Items.TemperatureOf(A), 1400.0, 1.0e-9);
	TestEqual(TEXT("A lot made without a temperature is at 20 C"), D.Items.TemperatureOf(D.Items.MakeLot(Charcoal, 10.0)), 293.15, 1.0e-9);
	TestEqual(TEXT("Its heat capacity is mass x specific heat"), D.Items.HeatCapacityOf(A), 2.0 * BloomItem.MassPerPiece * BloomItem.SpecificHeat, 1.0e-9);
	TestTrue(TEXT("A lot with heat is a valid lot"), AALots::IsValid(A, D.Components.Num()));

	const FAALot B = D.Items.MakeLot(Bloom, 1.0, 500.0);
	FAALot Mixed;
	TestTrue(TEXT("Hot and cool lots of one item merge"), AALots::TryMerge(A, B, Mixed));
	TestEqual(TEXT("...their energies add"), Mixed.Energy, A.Energy + B.Energy);
	TestEqual(TEXT("...and the temperature is the mass-weighted mean"), D.Items.TemperatureOf(Mixed), (2.0 * 1400.0 + 1.0 * 500.0) / 3.0, 1.0e-9);

	const double Before = Mixed.Energy;
	const double KelvinBefore = D.Items.TemperatureOf(Mixed);
	const FAALot Taken = AALots::Split(Mixed, 1.2);
	TestEqual(TEXT("A split divides the heat and loses none"), Taken.Energy + Mixed.Energy, Before, 1.0e-12 * Before);
	TestEqual(TEXT("...the part taken is at the same temperature"), D.Items.TemperatureOf(Taken), KelvinBefore, 1.0e-9);
	TestEqual(TEXT("...and so is the part left"), D.Items.TemperatureOf(Mixed), KelvinBefore, 1.0e-9);
	const FAALot All = AALots::Split(Mixed, 1.0e9);
	TestEqual(TEXT("Taking everything takes all the heat"), Mixed.Energy, 0.0);
	TestEqual(TEXT("...exactly"), All.Energy + Taken.Energy, Before, 1.0e-12 * Before);

	FAALot Bad = A;
	Bad.Energy = -1.0;
	TestFalse(TEXT("A lot with negative energy is not valid"), AALots::IsValid(Bad));
	Bad.Energy = std::numeric_limits<double>::quiet_NaN();
	TestFalse(TEXT("A lot with NaN energy is not valid"), AALots::IsValid(Bad));
	TestEqual(TEXT("A lot cannot be made hotter than the limit"), D.Items.MakeLot(Bloom, 1.0, 2.0e6).Quantity, 0.0);

	FAALot NoItem;
	NoItem.Quantity = 5.0;
	NoItem.Composition = FAAComposition::MakePure(1);
	TestEqual(TEXT("A lot with no item has no temperature"), D.Items.TemperatureOf(NoItem), 0.0);
	TestEqual(TEXT("...and takes no room"), D.Items.VolumeOf(NoItem), 0.0);
	return true;
}

/**
 * A belt carries load by volume: the same belt moves close to ten times the mass of crushed
 * hematite as of charcoal.
 *
 * A 20 m belt of the normal tier, fed as fast as it takes with lots as big as a slot holds.
 * Measured over 8 minutes after a 2 minute run-in. Tolerance: 1 % of the capacity
 * cross-section x speed x bulk density (one lot more or less at the edges of the window).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABeltVolumeTest, "AASim.Belt.CapacityByVolume", AASimTests::Flags)
bool FAABeltVolumeTest::RunTest(const FString& Parameters)
{
	FBeltData D;
	if (!D.Load(*this))
	{
		return false;
	}
	const FAABeltTier& Tier = D.Tiers[D.Normal];
	const FAABeltTier& HotTier = D.Tiers[D.Hot];
	TestEqual(TEXT("The normal belt takes nothing hotter than 80 C"), Tier.MaxLotTemperature, 353.15, 1.0e-9);
	TestEqual(TEXT("The hot belt takes nothing hotter than 700 C"), HotTier.MaxLotTemperature, 973.15, 1.0e-9);
	TestEqual(TEXT("A tier's capacity is cross-section x speed"), Tier.GetCapacity(), Tier.CrossSection * Tier.Speed, 1.0e-15);

	const int32 Charcoal = D.Items.Find(TEXT("charcoal"));
	const int32 Crushed = D.Items.Find(TEXT("crushed_hematite"));
	const int32 Brick = D.Items.Find(TEXT("brick"));

	// Measured rate of one item on one belt, kg a minute.
	const auto Measure = [&](int32 Item, double SlotLength, const FAABeltTier& UseTier, double& OutLotsPerMinute, double& OutLotKg)
	{
		FAABeltSystem Belts;
		D.InitBelts(Belts, SlotLength);
		const int32 In = Belts.AddInput(1);
		const int32 Out = Belts.AddOutput(8);
		const int32 Belt = Belts.AddBelt(In, Out, UseTier, 20.0);
		if (Belt < 0)
		{
			return -1.0;
		}
		FAALot Supply = D.Items.MakeLot(Item, 1.0e7);
		const float Dt = 0.1f;
		double Delivered = 0.0;
		int32 Lots = 0;
		OutLotKg = 0.0;
		for (int32 Step = 0; Step < 6000; ++Step)  // 10 minutes
		{
			Belts.PushInputUpTo(In, Supply);
			Belts.Step(Dt);
			FAALot Lot;
			while (Belts.PopOutput(Out, Lot))
			{
				if (Step >= 1200)
				{
					Delivered += D.Items.MassOf(Lot);
					++Lots;
					OutLotKg = D.Items.MassOf(Lot);
				}
			}
		}
		OutLotsPerMinute = Lots / 8.0;
		return Delivered / 8.0;
	};

	FAABeltSystem Belts;
	D.InitBelts(Belts);
	const int32 In = Belts.AddInput(1);
	const int32 Out = Belts.AddOutput(8);
	const int32 Belt = Belts.AddBelt(In, Out, Tier, 20.0);
	if (!TestTrue(TEXT("A belt of a tier is added"), Belt >= 0))
	{
		return false;
	}
	TestEqual(TEXT("Its capacity is the tier's, m3 a minute"), Belts.GetBeltCapacity(Belt), Tier.GetCapacity(), 1.0e-12);
	TestEqual(TEXT("A slot holds cross-section x slot length"), Belts.GetBeltSlotVolume(Belt), Tier.CrossSection * 1.0, 1.0e-15);
	const double CharcoalCapacity = Belts.GetBeltCapacityKgPerMinute(Belt, Charcoal);
	const double CrushedCapacity = Belts.GetBeltCapacityKgPerMinute(Belt, Crushed);
	TestEqual(TEXT("Capacity in kg a minute of a bulk item is m3 a minute x bulk density"), CharcoalCapacity, Tier.GetCapacity() * D.Items[Charcoal].BulkDensity, 1.0e-9);
	TestEqual(TEXT("...for crushed hematite too"), CrushedCapacity, Tier.GetCapacity() * D.Items[Crushed].BulkDensity, 1.0e-9);
	TestEqual(TEXT("Capacity in kg a minute of a part is m3 a minute / volume per piece x mass per piece"), Belts.GetBeltCapacityKgPerMinute(Belt, Brick),
		Tier.GetCapacity() / D.Items[Brick].VolumePerPiece * D.Items[Brick].MassPerPiece, 1.0e-9);
	TestEqual(TEXT("An unknown item has no capacity figure"), Belts.GetBeltCapacityKgPerMinute(Belt, 9999), 0.0);

	// A whole lot that is too big for a slot is refused; one that fits is taken; part of a big one is taken.
	const double SlotKg = Tier.CrossSection * D.Items[Charcoal].BulkDensity;
	TestFalse(TEXT("A lot bigger than a slot is refused whole"), Belts.PushInput(In, D.Items.MakeLot(Charcoal, SlotKg * 1.2)));
	TestFalse(TEXT("...the belt says it would not take it"), Belts.BeltTakes(Belt, D.Items.MakeLot(Charcoal, SlotKg * 1.2)));
	TestTrue(TEXT("A lot that fills a slot is taken"), Belts.PushInput(In, D.Items.MakeLot(Charcoal, SlotKg)));
	Belts.Step(1.5f);
	FAALot Big = D.Items.MakeLot(Charcoal, 100.0, 300.0);
	const double BigEnergy = Big.Energy;
	TestEqual(TEXT("Of a big lot, one slot's worth is taken"), Belts.PushInputUpTo(In, Big), SlotKg, 1.0e-9);
	TestEqual(TEXT("...and the rest stays in hand"), Big.Quantity, 100.0 - SlotKg, 1.0e-9);
	TestEqual(TEXT("...with its share of the heat"), Big.Energy, BigEnergy * (100.0 - SlotKg) / 100.0, 1.0e-9 * BigEnergy);
	TestEqual(TEXT("A full input takes nothing more"), Belts.PushInputUpTo(In, Big), 0.0);

	// A belt added the old way has no volume limit and no capacity figure.
	const int32 OldIn = Belts.AddInput(1);
	const int32 OldOut = Belts.AddOutput(1);
	const int32 OldBelt = Belts.AddBelt(OldIn, OldOut, 60.0, 10.0);
	TestEqual(TEXT("A belt added by lots per minute has no capacity by volume"), Belts.GetBeltCapacity(OldBelt), 0.0);
	TestTrue(TEXT("...and takes a lot of any size"), Belts.PushInput(OldIn, D.Items.MakeLot(Charcoal, 1.0e6)));

	// Tiers that are refused.
	{
		const auto Refused = [&](const TCHAR* What, TFunctionRef<void(FAABeltTier&)> Change)
		{
			FAABeltTier Bad = Tier;
			Change(Bad);
			FAABeltSystem B;
			D.InitBelts(B);
			const int32 A0 = B.AddInput(1);
			const int32 A1 = B.AddOutput(1);
			TestEqual(FString::Printf(TEXT("Refused: a tier with %s"), What), B.AddBelt(A0, A1, Bad, 10.0), -1);
		};
		Refused(TEXT("no cross-section"), [](FAABeltTier& T) { T.CrossSection = 0.0; });
		Refused(TEXT("a negative speed"), [](FAABeltTier& T) { T.Speed = -1.0; });
		Refused(TEXT("a NaN speed"), [](FAABeltTier& T) { T.Speed = std::numeric_limits<double>::quiet_NaN(); });
		Refused(TEXT("a negative temperature limit"), [](FAABeltTier& T) { T.MaxLotTemperature = -1.0; });
		Refused(TEXT("an infinite heat exchange"), [](FAABeltTier& T) { T.HeatUAPerMetre = std::numeric_limits<double>::infinity(); });
		FString Error;
		FAABeltTierTable BadTable;
		TestFalse(TEXT("A tier without a speed is refused"), BadTable.LoadFromJsonString(
			TEXT("{ \"tiers\": [ { \"name\": \"x\", \"cross_section\": 0.02, \"max_lot_temperature\": 300, \"heat_ua_per_metre\": 1 } ] }"), Error));
	}

	// Measured.
	double CharcoalLots = 0.0, CrushedLots = 0.0, CharcoalLotKg = 0.0, CrushedLotKg = 0.0, Unused = 0.0, UnusedKg = 0.0;
	const double CharcoalRate = Measure(Charcoal, 1.0, Tier, CharcoalLots, CharcoalLotKg);
	const double CrushedRate = Measure(Crushed, 1.0, Tier, CrushedLots, CrushedLotKg);
	const double Ratio = CrushedRate / CharcoalRate;
	AddInfo(FString::Printf(TEXT("normal belt (%.3g m3 per m, %.0f m/min): capacity %.2f m3/min. Charcoal: %.1f kg/min measured, %.1f by the formula (%.1f lots/min of %.2f kg). Crushed hematite: %.1f kg/min measured, %.1f by the formula (%.1f lots/min of %.2f kg). Ratio %.3f"),
		Tier.CrossSection, Tier.Speed, Tier.GetCapacity(), CharcoalRate, CharcoalCapacity, CharcoalLots, CharcoalLotKg, CrushedRate, CrushedCapacity, CrushedLots, CrushedLotKg, Ratio));
	TestTrue(FString::Printf(TEXT("Charcoal moves at the belt's capacity (%.1f against %.1f kg/min)"), CharcoalRate, CharcoalCapacity), FMath::Abs(CharcoalRate - CharcoalCapacity) <= 0.01 * CharcoalCapacity);
	TestTrue(FString::Printf(TEXT("Crushed hematite moves at the belt's capacity (%.1f against %.1f kg/min)"), CrushedRate, CrushedCapacity), FMath::Abs(CrushedRate - CrushedCapacity) <= 0.01 * CrushedCapacity);
	TestTrue(FString::Printf(TEXT("The same belt moves close to ten times the mass of crushed hematite as of charcoal (%.2f times)"), Ratio), Ratio > 9.0 && Ratio < 10.5);
	TestEqual(TEXT("...which is the ratio of their bulk densities"), Ratio, D.Items[Crushed].BulkDensity / D.Items[Charcoal].BulkDensity, 0.01 * Ratio);

	// The capacity does not depend on the slot length: half-metre slots carry half the lot, twice as often.
	const double HalfSlotRate = Measure(Crushed, 0.5, Tier, Unused, UnusedKg);
	TestTrue(FString::Printf(TEXT("With 0.5 m slots the belt carries the same (%.1f kg/min in lots of %.2f kg)"), HalfSlotRate, UnusedKg),
		FMath::Abs(HalfSlotRate - CrushedCapacity) <= 0.01 * CrushedCapacity && FMath::Abs(UnusedKg - 0.5 * CrushedLotKg) <= 1.0e-9);
	// The hot belt runs at half the speed, so it carries half.
	const double HotRate = Measure(Crushed, 1.0, HotTier, Unused, UnusedKg);
	TestTrue(FString::Printf(TEXT("The hot belt carries its own capacity (%.1f kg/min)"), HotRate),
		FMath::Abs(HotRate - HotTier.GetCapacity() * D.Items[Crushed].BulkDensity) <= 0.01 * HotRate);
	return true;
}

/**
 * A hot bloom warms the cells along a hot belt; a normal belt refuses it.
 *
 * Still air at 280 K in a closed world. A hot belt runs 20 m along x; blooms at 900 K ride it.
 * Checked: the normal belt refuses the bloom and takes a cool one; the hot belt refuses one hotter
 * than 700 C; the cells along the belt warm; the blooms arrive cooler; and the heat books close
 * (what the blooms lost is what the cells gained, and the world's energy rose by exactly that).
 * Tolerances: 1e-9 of the heat the blooms carried.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHotBeltTest, "AASim.Belt.HotLotsWarmCells", AASimTests::Flags)
bool FAAHotBeltTest::RunTest(const FString& Parameters)
{
	FBeltData D;
	if (!D.Load(*this))
	{
		return false;
	}
	const int32 Bloom = D.Items.Find(TEXT("iron_bloom"));
	const float Start = 280.0f;
	const FAACellBox Region = HBox(0, 0, 0, 32, 16, 16);

	FAASimWorld World;
	D.InitHeat(World.Heat, Start, Region);
	D.InitBelts(World.Belts);
	FAABeltSystem& Belts = World.Belts;
	const int32 HotIn = Belts.AddInput(1);
	const int32 HotOut = Belts.AddOutput(8);
	const int32 HotBelt = Belts.AddBelt(HotIn, HotOut, D.Tiers[D.Hot], 20.0);
	const int32 NormalIn = Belts.AddInput(1);
	const int32 NormalOut = Belts.AddOutput(8);
	const int32 NormalBelt = Belts.AddBelt(NormalIn, NormalOut, D.Tiers[D.Normal], 20.0);
	const int32 BlindIn = Belts.AddInput(1);
	const int32 BlindOut = Belts.AddOutput(8);
	const int32 BlindBelt = Belts.AddBelt(BlindIn, BlindOut, D.Tiers[D.Hot], 20.0);  // a hot belt with no path: no heat exchange
	if (!TestTrue(TEXT("The belts are added"), HotBelt >= 0 && NormalBelt >= 0 && BlindBelt >= 0))
	{
		return false;
	}
	TestTrue(TEXT("The hot belt is given its path"), Belts.SetBeltPath(HotBelt, FIntVector(5, 8, 8), FIntVector(24, 8, 8)));
	TestFalse(TEXT("A belt that does not exist has no path"), Belts.SetBeltPath(99, FIntVector(0, 0, 0), FIntVector(1, 0, 0)));

	const FAALot HotBloom = D.Items.MakeLot(Bloom, 1.0, 900.0);
	const FAALot CoolBloom = D.Items.MakeLot(Bloom, 1.0, 330.0);
	const FAALot WhiteHot = D.Items.MakeLot(Bloom, 1.0, 1400.0);
	TestFalse(TEXT("The normal belt refuses a bloom at 900 K"), Belts.PushInput(NormalIn, HotBloom));
	TestFalse(TEXT("...and says so"), Belts.BeltTakes(NormalBelt, HotBloom));
	TestEqual(TEXT("...by part as well"), [&]() { FAALot Copy = HotBloom; return Belts.PushInputUpTo(NormalIn, Copy); }(), 0.0);
	TestTrue(TEXT("The normal belt takes a bloom at 330 K"), Belts.PushInput(NormalIn, CoolBloom));
	TestFalse(TEXT("The hot belt refuses a bloom at 1,400 K"), Belts.PushInput(HotIn, WhiteHot));
	TestTrue(TEXT("The hot belt takes a bloom at 900 K"), Belts.BeltTakes(HotBelt, HotBloom));
	TestEqual(TEXT("Nothing refused was counted as pushed"), Belts.GetLotsPushed(), static_cast<int64>(1));

	const double WorldStart = World.Heat.GetTotalEnergy();
	const float Dt = 0.5f;
	double Pushed = 0.0;
	double Popped = 0.0;
	double BlindPopped = 0.0;
	int32 Arrived = 0;
	int32 BlindArrived = 0;
	double WarmestArrival = 0.0;
	double CoolestArrival = 1.0e9;
	TArray<uint8> Saved;
	FAASimWorld Twin;
	bool bTwin = false;
	float AlongStart = 0.0f, AlongMiddle = 0.0f, AlongEnd = 0.0f, Beside = 0.0f, FarCorner = 0.0f;
	for (int32 Step = 0; Step < 600; ++Step)  // 300 s
	{
		if (Step < 400 && Step % 8 == 0)  // a bloom every 4 s for 200 s
		{
			if (Belts.PushInput(HotIn, HotBloom))
			{
				Pushed += HotBloom.Energy;
			}
			if (bTwin)
			{
				Twin.Belts.PushInput(HotIn, HotBloom);
			}
			Belts.PushInput(BlindIn, HotBloom);
			if (bTwin)
			{
				Twin.Belts.PushInput(BlindIn, HotBloom);
			}
		}
		if (!TestTrue(TEXT("The world steps"), World.Step(Dt)) || (bTwin && !Twin.Step(Dt)))
		{
			return false;
		}
		FAALot Lot;
		while (Belts.PopOutput(HotOut, Lot))
		{
			Popped += Lot.Energy;
			++Arrived;
			WarmestArrival = FMath::Max(WarmestArrival, D.Items.TemperatureOf(Lot));
			CoolestArrival = FMath::Min(CoolestArrival, D.Items.TemperatureOf(Lot));
		}
		while (Belts.PopOutput(BlindOut, Lot))
		{
			BlindPopped += Lot.Energy;
			++BlindArrived;
			TestEqual(TEXT("On a belt with no path a bloom keeps its heat to the bit"), Lot.Energy, HotBloom.Energy);
		}
		while (Belts.PopOutput(NormalOut, Lot))
		{
		}
		if (bTwin)
		{
			while (Twin.Belts.PopOutput(HotOut, Lot) || Twin.Belts.PopOutput(BlindOut, Lot) || Twin.Belts.PopOutput(NormalOut, Lot))
			{
			}
		}
		if (Step == 380)
		{
			// While blooms are still riding: afterwards the air evens out within a minute.
			AlongStart = World.Heat.GetTemperature(FIntVector(6, 8, 8));
			AlongMiddle = World.Heat.GetTemperature(FIntVector(14, 8, 8));
			AlongEnd = World.Heat.GetTemperature(FIntVector(23, 8, 8));
			Beside = World.Heat.GetTemperature(FIntVector(14, 11, 8));
			FarCorner = World.Heat.GetTemperature(FIntVector(30, 1, 1));
		}
		if (Step == 150)
		{
			// Save with hot blooms on the belts; a second world carries on from the save.
			TestTrue(TEXT("Saves with hot lots on the belts"), World.Save(Saved));
			FString Error;
			bTwin = Twin.Load(Saved, Error);
			TestTrue(FString::Printf(TEXT("Loads (%s)"), *Error), bTwin);
			TestEqual(TEXT("The loaded world hashes the same"), Twin.ComputeStateHash(), World.ComputeStateHash());
		}
	}
	TestEqual(TEXT("The world loaded from the save ran on bit for bit"), Twin.ComputeStateHash(), World.ComputeStateHash());

	// Heat still on the hot belt.
	double OnBelt = 0.0;
	for (int32 Index = 0; Index < Belts.GetBelt(HotBelt).Count; ++Index)
	{
		OnBelt += Belts.GetBelt(HotBelt).GetItem(Index).Lot.Energy;
	}
	for (const FAABeltItem& Item : Belts.GetNode(HotIn).Buffer)
	{
		OnBelt += Item.Lot.Energy;
	}
	const double ToCells = World.Heat.GetEnergyFromBodies();
	const double WorldGain = World.Heat.GetTotalEnergy() - WorldStart;
	AddInfo(FString::Printf(TEXT("%d blooms at 900 K rode 20 m of hot belt: they arrived at %.1f to %.1f K, having given %.0f J of their %.0f J to the cells. Air along the belt after 190 s: %.2f K near the start, %.2f K in the middle, %.2f K near the end; 3 m to the side %.2f K; far corner %.2f K (all began at %.0f K)"),
		Arrived, CoolestArrival, WarmestArrival, ToCells, Pushed, AlongStart, AlongMiddle, AlongEnd, Beside, FarCorner, Start));
	TestTrue(TEXT("Blooms arrived"), Arrived >= 40 && BlindArrived >= 40);
	TestTrue(TEXT("They arrived cooler than they set out"), WarmestArrival < 900.0);
	TestTrue(TEXT("...but warmer than the air"), CoolestArrival > AlongEnd);
	TestTrue(TEXT("The blooms gave heat to the cells"), ToCells > 0.0);
	TestTrue(TEXT("The cells along the belt warmed by more than 5 K"), AlongStart > Start + 5.0f && AlongMiddle > Start + 5.0f && AlongEnd > Start + 5.0f);
	TestTrue(TEXT("...more than the air 3 m to the side"), AlongMiddle > Beside);
	TestTrue(TEXT("...which warmed more than the far corner"), Beside > FarCorner);
	TestTrue(FString::Printf(TEXT("What the blooms lost is what the cells gained (%.6f against %.6f J)"), Pushed - Popped - OnBelt, ToCells),
		FMath::Abs((Pushed - Popped - OnBelt) - ToCells) <= 1.0e-9 * Pushed);
	TestTrue(FString::Printf(TEXT("The heat world's energy rose by exactly that (%.6f against %.6f J)"), WorldGain, ToCells),
		FMath::Abs(WorldGain - ToCells) <= 1.0e-9 * Pushed);
	TestEqual(TEXT("The blind belt's blooms gave nothing"), BlindPopped, BlindArrived * HotBloom.Energy, 1.0e-9 * Pushed);

	// Where a lot is: the first bloom of a fresh belt, a little after it got on.
	{
		FAABeltSystem B;
		D.InitBelts(B);
		const int32 A0 = B.AddInput(1);
		const int32 A1 = B.AddOutput(1);
		const int32 Belt = B.AddBelt(A0, A1, D.Tiers[D.Hot], 20.0);
		B.SetBeltPath(Belt, FIntVector(5, 8, 8), FIntVector(24, 8, 8));
		B.PushInput(A0, HotBloom);
		B.Step(0.5f);
		FIntVector Cell;
		TestTrue(TEXT("A lot on a belt with a path has a cell"), B.GetLotCell(Belt, 0, Cell));
		TestEqual(TEXT("...the first cell of the path, just after it got on"), Cell, FIntVector(5, 8, 8));
		B.Step(20.0f);  // half of the 40 s the belt takes
		B.GetLotCell(Belt, 0, Cell);
		TestTrue(FString::Printf(TEXT("...and near the middle after half the transit time (x = %d)"), Cell.X), Cell.X >= 14 && Cell.X <= 15 && Cell.Y == 8 && Cell.Z == 8);
		B.Step(60.0f);  // it waits at the end: the output is full
		B.SetOutputBlocked(A1, true);
		TestFalse(TEXT("A lot that has left the belt has no cell on it"), B.GetLotCell(Belt, 0, Cell));
	}
	return true;
}

/**
 * A lot too hot for the next belt waits where it is until it has cooled.
 *
 * A hot belt (with a path, in still air at 280 K) runs into a normal belt. A bloom at 600 K rides
 * the hot belt, waits at its end while it is above 80 C, cooling to the air there, and then goes
 * on. The bloom behind it waits too: lots never overtake.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHotLotWaitsTest, "AASim.Belt.HotLotWaitsToCool", AASimTests::Flags)
bool FAAHotLotWaitsTest::RunTest(const FString& Parameters)
{
	FBeltData D;
	if (!D.Load(*this))
	{
		return false;
	}
	const int32 Bloom = D.Items.Find(TEXT("iron_bloom"));
	FAASimWorld World;
	D.InitHeat(World.Heat, 280.0f, HBox(0, 0, 0, 32, 16, 16));
	D.InitBelts(World.Belts);
	FAABeltSystem& Belts = World.Belts;
	const int32 In = Belts.AddInput(2);
	const int32 Join = Belts.AddJunction();
	const int32 Out = Belts.AddOutput(4);
	const int32 HotBelt = Belts.AddBelt(In, Join, D.Tiers[D.Hot], 10.0);
	const int32 NormalBelt = Belts.AddBelt(Join, Out, D.Tiers[D.Normal], 10.0);
	Belts.SetBeltPath(HotBelt, FIntVector(5, 8, 8), FIntVector(14, 8, 8));
	Belts.SetBeltPath(NormalBelt, FIntVector(15, 8, 8), FIntVector(24, 8, 8));
	const double Limit = D.Tiers[D.Normal].MaxLotTemperature;
	const double FreeRun = 10.0 / D.Tiers[D.Hot].Speed * 60.0 + 10.0 / D.Tiers[D.Normal].Speed * 60.0;  // seconds with nothing in the way

	TestTrue(TEXT("The hot bloom gets on"), Belts.PushInput(In, D.Items.MakeLot(Bloom, 1.0, 600.0)));
	TestTrue(TEXT("A cool bloom gets on behind it"), Belts.PushInput(In, D.Items.MakeLot(Bloom, 1.0, 300.0)));

	const float Dt = 0.5f;
	double WaitedHottest = 0.0;
	int32 WaitingSteps = 0;
	double ArrivedAt[2] = { -1.0, -1.0 };
	double ArrivedKelvin[2] = { 0.0, 0.0 };
	uint64 ArrivedSerial[2] = { 99, 99 };
	int32 Arrived = 0;
	for (int32 Step = 0; Step < 4000 && Arrived < 2; ++Step)  // count cap: 2,000 s
	{
		if (!World.Step(Dt))
		{
			AddError(TEXT("the world did not step"));
			return false;
		}
		const FAABelt& Hot = Belts.GetBelt(HotBelt);
		if (Hot.Count > 0 && Hot.GetItem(0).ReadyTime <= Belts.GetTime())
		{
			// At the end of the hot belt and not gone: it is waiting.
			++WaitingSteps;
			const double Kelvin = D.Items.TemperatureOf(Hot.GetItem(0).Lot);
			WaitedHottest = FMath::Max(WaitedHottest, Kelvin);
			if (Hot.GetItem(0).Lot.Energy > 0.0 && Kelvin <= Limit && Hot.GetItem(0).Serial == 0)
			{
				// Cool enough but still here: only for the one step in which it is handed over.
			}
		}
		FAALot Lot;
		uint64 Serial = 0;
		while (Arrived < 2 && Belts.PopOutput(Out, Lot, &Serial))
		{
			ArrivedAt[Arrived] = Belts.GetTime();
			ArrivedKelvin[Arrived] = D.Items.TemperatureOf(Lot);
			ArrivedSerial[Arrived] = Serial;
			++Arrived;
		}
	}
	AddInfo(FString::Printf(TEXT("a 600 K bloom and a 300 K bloom behind it: a clear run takes %.0f s; the hot one arrived after %.1f s at %.1f K, the cool one after %.1f s at %.1f K; the hot one waited %.1f s at the end of the hot belt (hottest while waiting %.1f K; the normal belt's limit is %.2f K)"),
		FreeRun, ArrivedAt[0], ArrivedKelvin[0], ArrivedAt[1], ArrivedKelvin[1], WaitingSteps * Dt, WaitedHottest, Limit));
	if (!TestEqual(TEXT("Both blooms arrived"), Arrived, 2))
	{
		return false;
	}
	TestTrue(TEXT("The hot bloom arrived first: no overtaking"), ArrivedSerial[0] == 0 && ArrivedSerial[1] == 1);
	TestTrue(TEXT("It waited at the end of the hot belt while it was too hot"), WaitingSteps > 10 && WaitedHottest > Limit);
	TestTrue(FString::Printf(TEXT("It arrived later than a clear run would (%.1f against %.1f s)"), ArrivedAt[0], FreeRun), ArrivedAt[0] > FreeRun + 5.0);
	TestTrue(FString::Printf(TEXT("It was no hotter than the normal belt allows when it arrived (%.2f K)"), ArrivedKelvin[0]), ArrivedKelvin[0] <= Limit);
	TestTrue(TEXT("The cool bloom was held up behind it"), ArrivedAt[1] > ArrivedAt[0]);
	return true;
}

/**
 * Hot charging: a lot that enters a machine brings its heat in.
 *
 * A press in a closed world that conducts nothing, pressing one bloom. With a bloom at 1,400 K the
 * press ends warmer than with a bloom at 293 K, by the heat the bloom brought less what the bars
 * and slag carry off at the press's temperature. A cold charge into a hot furnace cools it.
 * Tolerances: 1e-9 of the heat involved for the books.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHotChargingTest, "AASim.Process.HotCharging", AASimTests::Flags)
bool FAAHotChargingTest::RunTest(const FString& Parameters)
{
	FBeltData D;
	if (!D.Load(*this))
	{
		return false;
	}
	// The data file's materials behind a filler that conducts nothing, so a machine keeps its heat.
	FAAMaterialTable Materials;
	FAAMaterial Insulator;
	Insulator.Name = TEXT("perfect_insulator");
	Insulator.Density = 100.0f;
	Insulator.SpecificHeat = 10.0f;
	Insulator.Conductivity = 0.0f;
	Insulator.bIsSolid = true;
	Materials.Add(Insulator);
	for (int32 Index = 0; Index < D.Materials.Num(); ++Index)
	{
		Materials.Add(D.Materials[Index]);
	}
	const int32 BodyMaterial = Body(Materials);
	const int32 Bloom = D.Items.Find(TEXT("iron_bloom"));
	const FAARecipe& R = D.Recipes[D.Recipes.Find(TEXT("wrought_iron"))];

	struct FRun
	{
		double PressRise = 0.0;
		double LotHeat = 0.0;
		double RecipeHeat = 0.0;
		double ProductsKelvin = 0.0;
		double ProductsCapacity = 0.0;  // J/K: mass x specific heat of bars and slag
	};
	const auto Press = [&](double BloomKelvin, FRun& Out)
	{
		FAAHeatParams Params = TestParams(1.0f);
		Params.AmbientLossCoefficient = 0.0f;
		Params.BuoyancyDiffusivity = 0.0f;
		FAAHeatWorld Heat;
		Heat.Init(Materials, Params);
		FAAProcessSystem Processes;
		Processes.Init(D.Components, D.Items, D.Buildings, D.Recipes);
		const FAACellBox Box = HBox(4, 4, 4, 6, 6, 6);
		const int32 Recipe = D.Recipes.Find(TEXT("wrought_iron"));
		const int32 Machine = Processes.AddMachine(Heat, D.Recipes[Recipe].Building, Box, BodyMaterial);
		Processes.SetRecipes(Machine, MakeArrayView(&Recipe, 1));
		Heat.SetTemperature(Box, 293.15f);
		const double WorldStart = Heat.GetTotalEnergy();
		FAALot Charge = D.Items.MakeLot(Bloom, 1.0, BloomKelvin);
		const double ChargeEnergy = Charge.Energy;
		if (Processes.OfferInput(Machine, Charge) != 1.0)
		{
			return false;
		}
		TestEqual(TEXT("The bloom's heat went into the buffer with it"), Processes.GetMachine(Machine).Inputs[0].Energy, ChargeEnergy);
		TestEqual(TEXT("...and left the lot in hand"), Charge.Energy, 0.0);
		for (int32 Step = 0; Step < R.BatchSeconds + 10.0 && Processes.GetMachine(Machine).Batches < 1; ++Step)
		{
			Heat.Step(1.0f);
			Processes.Step(1.0f, Heat);
		}
		Heat.Step(1.0f);
		const FAAProcessMachine& M = Processes.GetMachine(Machine);
		if (M.Batches != 1)
		{
			return false;
		}
		const double Products = M.Outputs[0].Energy + M.Outputs[1].Energy;
		Out.LotHeat = M.LotHeatJoules;
		Out.RecipeHeat = M.HeatJoules;
		Out.PressRise = Heat.GetMachine(M.HeatMachine).MeanTemperature - 293.15;
		Out.ProductsKelvin = D.Items.TemperatureOf(M.Outputs[0]);
		for (const FAALot& Lot : M.Outputs)
		{
			Out.ProductsCapacity += D.Items.MassOf(Lot) * D.Items[Lot.Item].SpecificHeat;
		}
		// The lots' books: what the bloom brought = what the products hold + what went into the press.
		TestTrue(FString::Printf(TEXT("Bloom at %.0f K: its heat is in the products or in the press (%.3f = %.3f + %.3f J)"), BloomKelvin, ChargeEnergy, Products, M.LotHeatJoules),
			FMath::Abs(ChargeEnergy - Products - M.LotHeatJoules - M.EnergyVented) <= 1.0e-9 * ChargeEnergy);
		// The heat world's books: it gained the recipe's heat and the lots' heat, and nothing else.
		TestTrue(FString::Printf(TEXT("Bloom at %.0f K: the cells gained the recipe's heat and the bloom's"), BloomKelvin),
			FMath::Abs((Heat.GetTotalEnergy() - WorldStart) - (M.HeatJoules + M.LotHeatJoules)) <= 1.0e-9 * FMath::Max(ChargeEnergy, 1.0));
		TestEqual(FString::Printf(TEXT("Bloom at %.0f K: bars and slag leave at the press's temperature"), BloomKelvin),
			D.Items.TemperatureOf(M.Outputs[1]), Out.ProductsKelvin, 1.0e-9);
		return true;
	};
	FRun Cold;
	FRun Hot;
	if (!TestTrue(TEXT("The press presses a bloom at 293 K"), Press(293.15, Cold)) || !TestTrue(TEXT("...and one at 1,400 K"), Press(1400.0, Hot)))
	{
		return false;
	}
	const FAAItem& BloomItem = D.Items[Bloom];
	const double BodyCapacity = 8.0 * 785.0 * 490.0 / D.Items.TimeScale;  // 8 cells of machine_body, J/K
	AddInfo(FString::Printf(TEXT("pressing one bloom: charged at 293 K the press warms by %.3f K (recipe heat %.0f J, lots %.1f J); charged at 1,400 K by %.3f K (lots %.0f J). The bloom carried %.0f J more; the press body holds %.0f J/K"),
		Cold.PressRise, Cold.RecipeHeat, Cold.LotHeat, Hot.PressRise, Hot.LotHeat, BloomItem.MassPerPiece * BloomItem.SpecificHeat * (1400.0 - 293.15), BodyCapacity));
	// Not exactly nothing: bars and slag together hold more heat per kelvin than the bloom they were (slag's
	// specific heat is higher), and energy is counted from 0 K, so making them takes a little heat
	// from the press even at one temperature. It is in the books above.
	TestTrue(TEXT("A bloom at the press's own temperature brings next to nothing (under 5 % of what the hot one brings)"), FMath::Abs(Cold.LotHeat) < 0.05 * Hot.LotHeat);
	TestTrue(TEXT("A hot bloom brings heat in"), Hot.LotHeat > 0.0);
	TestTrue(FString::Printf(TEXT("The press ends warmer for it (%.3f against %.3f K)"), Hot.PressRise, Cold.PressRise), Hot.PressRise > Cold.PressRise + 1.0);
	// By hand: the bloom cools from 1,400 K to the press's final temperature and the press takes that heat,
	// less what bars and slag hold more than the bloom would at that temperature (see above).
	const double BloomCapacity = BloomItem.MassPerPiece * BloomItem.SpecificHeat;
	const double Cooling = BloomCapacity * (1400.0 - Hot.ProductsKelvin);
	const double HandHeat = Cooling - (Hot.ProductsCapacity - BloomCapacity) * Hot.ProductsKelvin;
	TestTrue(FString::Printf(TEXT("The heat brought in is the bloom's mass x specific heat x its cooling, less what the products hold more (%.1f against %.1f J)"), Hot.LotHeat, HandHeat),
		FMath::Abs(Hot.LotHeat - HandHeat) <= 1.0e-9 * HandHeat);
	TestTrue(FString::Printf(TEXT("...and that second part is small (%.1f %% of the cooling)"), 100.0 * (Cooling - HandHeat) / Cooling), FMath::Abs(Cooling - HandHeat) < 0.05 * Cooling);
	TestEqual(TEXT("The recipe's own heat is the same either way"), Hot.RecipeHeat, Cold.RecipeHeat, 1.0e-9 * R.HeatJoules);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
