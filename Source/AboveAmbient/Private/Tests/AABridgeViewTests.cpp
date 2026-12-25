#include "AABridgeRig.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AAEconomySubsystem.h"
#include "AAGameSettings.h"
#include "AAPieceYard.h"

// What the heat bridge tells the windows, the panels and the picture, asked for through the game.

namespace AABridgeViews
{
	using FGame = AATests::FBridgeRig;

	const TCHAR* Name(EAAWork Work)
	{
		switch (Work)
		{
		case EAAWork::Working: return TEXT("Working");
		case EAAWork::WaitingForGoods: return TEXT("WaitingForGoods");
		case EAAWork::NoFuel: return TEXT("NoFuel");
		case EAAWork::HeatingUp: return TEXT("HeatingUp");
		case EAAWork::TooCold: return TEXT("TooCold");
		case EAAWork::TooHot: return TEXT("TooHot");
		case EAAWork::NoStore: return TEXT("NoStore");
		case EAAWork::NoRecipe: return TEXT("NoRecipe");
		case EAAWork::Off: return TEXT("Off");
		}
		return TEXT("?");
	}

	bool Is(FAutomationTestBase& Test, const TCHAR* What, const FAAMachineView& View, EAAWork Work)
	{
		return Test.TestEqual(What, Name(View.Work), Name(Work));
	}

	/** Four timber walls, a roof and a floor of 4 x 4 m with its corner here; the wall towards -Y is left out if asked. */
	void PlaceSmallHut(FGame& Game, int32 X, int32 Y, bool bWithFrontWall = true, bool bWithRoof = true)
	{
		Game.Place(EAAPieceType::Foundation, X, Y);
		if (bWithFrontWall)
		{
			Game.Place(EAAPieceType::Wall, X, Y, 1);
		}
		Game.Place(EAAPieceType::Wall, X, Y, 2);
		Game.Place(EAAPieceType::Wall, X, Y + 4, 1);
		Game.Place(EAAPieceType::Wall, X + 4, Y, 0);
		if (bWithRoof)
		{
			Game.Place(EAAPieceType::Roof, X, Y, 0, AABuild::WallHeight);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAViewWorkTest, "AboveAmbient.Views.WhyAMachineStandsStill", AATests::Flags)
bool FAAViewWorkTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeViews;
	FGame Game(14.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	// In a hut of its own: in the open a machine feels the outdoor air, which is never as cold or as hot as to stop it at 14:00.
	PlaceSmallHut(Game, 0, 0);
	const int32 Crusher = Game.Place(EAAPieceType::Crusher, 1, 0);
	Is(*this, TEXT("A crusher without a store"), Game.See(Crusher), EAAWork::NoStore);
	const int32 Store = Game.Place(EAAPieceType::Store, 0, 6);
	Is(*this, TEXT("The store is empty"), Game.See(Crusher), EAAWork::WaitingForGoods);
	TestTrue(TEXT("It names what it lacks: 50 kg of ore"), Game.See(Crusher).Missing.Lines.Num() == 1 && Game.See(Crusher).Missing.Count(TEXT("hematite_ore")) == 50.0);
	TestFalse(TEXT("So it has no work"), Game.See(Crusher).bHasWork);
	Game.Heat->PutGoods(Store, { { TEXT("hematite_ore"), 20.0 } });
	Game.Heat->AdvanceSim(0.5, false);
	Is(*this, TEXT("20 kg are too little"), Game.See(Crusher), EAAWork::WaitingForGoods);
	TestEqual(TEXT("30 kg are missing"), Game.See(Crusher).Missing.Count(TEXT("hematite_ore")), 30.0);

	// At work: the numbers of the recipe.
	Game.Heat->PutGoods(Store, { { TEXT("hematite_ore"), 80.0 } });
	Is(*this, TEXT("Enough: said at once, before the next step"), Game.See(Crusher), EAAWork::Working);
	Game.Heat->AdvanceSim(5.0, false);
	{
		const FAAMachineView View = Game.See(Crusher);
		Is(*this, TEXT("At work"), View, EAAWork::Working);
		TestTrue(TEXT("with ore in hand"), View.bHasWork && View.Recipe == TEXT("crushed_ore") && View.Inside.Count(TEXT("hematite_ore")) == 50.0 && View.Missing.IsEmpty());
		TestEqual(TEXT("5 s of 20 at the speed it says"), View.Progress, 5.0 / 20.0 * View.Speed, 0.01);
		TestEqual(TEXT("It gives its 5 kW at the speed it has"), View.RoomKilowatts, 5.0 * View.Speed, 0.05);
		TestTrue(TEXT("The limits are the design's"), View.bHasLimits && FMath::IsNearlyEqual(View.SlowColdCelsius, -5.0, 1.0e-3) && FMath::IsNearlyEqual(View.StopColdCelsius, -20.0, 1.0e-3) && FMath::IsNearlyEqual(View.SlowHotCelsius, 70.0, 1.0e-3) && FMath::IsNearlyEqual(View.StopHotCelsius, 90.0, 1.0e-3));
		TestTrue(TEXT("It burns nothing"), !View.bBurnsFuel && !View.bHasHearth && View.FireKilowatts == 0.0 && View.Fuel.IsEmpty());
		TestEqual(TEXT("Its store"), View.StorePieceId, Store);
	}

	// The player's own doing.
	TestTrue(TEXT("Switched off"), Game.Heat->SetMachineOn(Crusher, false));
	Is(*this, TEXT("Off"), Game.See(Crusher), EAAWork::Off);
	const double Halted = Game.See(Crusher).Progress;
	Game.Heat->AdvanceSim(5.0, false);
	TestTrue(TEXT("The batch stands, and is still in hand"), Game.See(Crusher).Progress == Halted && Game.See(Crusher).bHasWork && !Game.See(Crusher).bOn);
	Game.Heat->SetMachineOn(Crusher, true);
	Is(*this, TEXT("On again"), Game.See(Crusher), EAAWork::Working);
	TestTrue(TEXT("Told to make nothing"), Game.Heat->SetRecipes(Crusher, {}));
	Is(*this, TEXT("Nothing chosen"), Game.See(Crusher), EAAWork::NoRecipe);
	TestTrue(TEXT("The ore went back"), Game.See(Crusher).Inside.IsEmpty() && Game.Heat->CountGoods(Store, TEXT("hematite_ore")) == 100.0);
	TestTrue(TEXT("and told again"), Game.Heat->SetRecipes(Crusher, { TEXT("crushed_ore") }));
	Is(*this, TEXT("It will work: said before the next step"), Game.See(Crusher), EAAWork::Working);
	TestFalse(TEXT("A crusher makes no bricks"), Game.Heat->SetRecipes(Crusher, { TEXT("bricks") }));

	// Too hot: as if a fire were lit under it.
	Game.Heat->SetSteadyHeat(Crusher, 1000000.0);  // it gives less the slower it runs
	bool bSlowed = false;
	for (int32 Turn = 0; Turn < 4000 && Game.See(Crusher).Work != EAAWork::TooHot; ++Turn)
	{
		Game.Heat->AdvanceSim(0.1, false);
		const FAAMachineView View = Game.See(Crusher);
		bSlowed |= View.Work == EAAWork::Working && View.FeltCelsius > 71.0 && View.Speed < 1.0 && View.Speed > 0.0;
	}
	Is(*this, TEXT("Too hot"), Game.See(Crusher), EAAWork::TooHot);
	TestTrue(TEXT("After it had slowed down"), bSlowed);
	TestTrue(TEXT("It feels more than 90 C and does nothing"), Game.See(Crusher).FeltCelsius >= 89.9 && Game.See(Crusher).Speed == 0.0);
	Game.Heat->SetSteadyHeat(Crusher, 0.0);
	for (int32 Turn = 0; Turn < 2000 && Game.See(Crusher).Work == EAAWork::TooHot; ++Turn)
	{
		Game.Heat->AdvanceSim(1.0, false);
	}
	TestTrue(FString::Printf(TEXT("It starts again below %.0f C, at %.1f"), Game.See(Crusher).RestartHotCelsius, Game.See(Crusher).FeltCelsius),
		Game.See(Crusher).Work != EAAWork::TooHot && Game.See(Crusher).FeltCelsius <= Game.See(Crusher).RestartHotCelsius && Game.See(Crusher).RestartHotCelsius < 90.0);

	// Too cold: as if ice were laid under it.
	Game.Heat->PutGoods(Store, { { TEXT("hematite_ore"), 5000.0 } });
	Game.Heat->SetSteadyHeat(Crusher, -300000.0);
	bSlowed = false;
	for (int32 Turn = 0; Turn < 20000 && Game.See(Crusher).Work != EAAWork::TooCold; ++Turn)
	{
		Game.Heat->AdvanceSim(0.1, false);
		const FAAMachineView View = Game.See(Crusher);
		bSlowed |= View.Work == EAAWork::Working && View.FeltCelsius < -6.0 && View.Speed < 1.0 && View.Speed > 0.0;
	}
	Is(*this, TEXT("Too cold"), Game.See(Crusher), EAAWork::TooCold);
	TestTrue(TEXT("After it had slowed down"), bSlowed);
	TestTrue(TEXT("It feels -20 C and does nothing"), Game.See(Crusher).FeltCelsius <= -19.9 && Game.See(Crusher).Speed == 0.0);
	Game.Heat->SetMachineOn(Crusher, false);
	Is(*this, TEXT("Switched off counts before the cold"), Game.See(Crusher), EAAWork::Off);
	Game.Heat->SetMachineOn(Crusher, true);
	Is(*this, TEXT("Switched on again it is as cold as before"), Game.See(Crusher), EAAWork::TooCold);
	Game.Heat->SetSteadyHeat(Crusher, 0.0);
	for (int32 Turn = 0; Turn < 2000 && Game.See(Crusher).Work == EAAWork::TooCold; ++Turn)
	{
		Game.Heat->AdvanceSim(1.0, false);
	}
	TestTrue(FString::Printf(TEXT("It starts again above %.0f C, at %.1f"), Game.See(Crusher).RestartColdCelsius, Game.See(Crusher).FeltCelsius),
		Game.See(Crusher).Work == EAAWork::Working && Game.See(Crusher).FeltCelsius >= Game.See(Crusher).RestartColdCelsius && Game.See(Crusher).RestartColdCelsius > -20.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAViewFireTest, "AboveAmbient.Views.FiresSayWhatTheyBurn", AATests::Flags)
bool FAAViewFireTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeViews;
	FGame Game(12.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	const int32 Stove = Game.Place(EAAPieceType::Stove, 0, 0);
	const int32 Kiln = Game.Place(EAAPieceType::Kiln, 4, 0);
	const int32 Bloomery = Game.Place(EAAPieceType::Bloomery, 9, 0);
	Is(*this, TEXT("A new stove is off"), Game.See(Stove), EAAWork::Off);
	Game.Heat->SetMachineOn(Stove, true);
	Is(*this, TEXT("A stove without a store"), Game.See(Stove), EAAWork::NoStore);
	const int32 Store = Game.Place(EAAPieceType::Store, 4, 6);
	Is(*this, TEXT("Nothing to burn"), Game.See(Stove), EAAWork::NoFuel);
	Is(*this, TEXT("A new kiln has not been told what to make"), Game.See(Kiln), EAAWork::NoRecipe);
	TestTrue(TEXT("A kiln is told to make bricks"), Game.Heat->SetRecipes(Kiln, { TEXT("bricks") }) && Game.Heat->PutGoods(Store, { { TEXT("clay"), 60.0 } }));
	Game.Heat->AdvanceSim(0.5, false);
	Is(*this, TEXT("Clay, but nothing to burn"), Game.See(Kiln), EAAWork::NoFuel);
	TestTrue(TEXT("It has work to do: the night counts it"), Game.See(Kiln).bHasWork);

	Game.Heat->PutGoods(Store, { { TEXT("timber"), 300.0 } });
	Is(*this, TEXT("The stove will burn"), Game.See(Stove), EAAWork::Working);
	Game.Heat->AdvanceSim(10.0, false);
	Is(*this, TEXT("The kiln heats up"), Game.See(Kiln), EAAWork::HeatingUp);
	{
		const FAAMachineView View = Game.See(Kiln);
		TestTrue(TEXT("At full fire"), FMath::IsNearlyEqual(View.FireKilowatts, 50.0, 0.1) && View.FlueKilowatts > 0.0 && View.FlueKilowatts < View.FireKilowatts);
		TestTrue(TEXT("Its window is that of bricks, and it is not hot enough yet"), View.bHasHearth && View.WindowLowCelsius > 800.0 && View.WindowHighCelsius > View.WindowLowCelsius && View.HearthCelsius < View.WindowLowCelsius);
		TestTrue(TEXT("It can burn timber and charcoal, and sees the timber"), View.bBurnsFuel && View.Fuel.Count(TEXT("timber")) > 0.0);
		TestFalse(TEXT("Neither cold nor heat stops it"), View.bHasLimits);
	}

	// Kilograms a minute, as said and as gone from the store and the firebox.
	Is(*this, TEXT("The stove burns"), Game.See(Stove), EAAWork::Working);
	Game.Heat->SetMachineOn(Kiln, false);
	Game.Heat->AdvanceSim(1.0, false);
	auto Timber = [&]() { return Game.Heat->CountGoods(Store, TEXT("timber")) + Game.See(Stove).Inside.Count(TEXT("timber")) + Game.See(Kiln).Inside.Count(TEXT("timber")); };
	const double Before = Timber();
	const double Said = Game.See(Stove).FuelKgPerMinute;
	TestTrue(TEXT("10 kW, some of them up the flue, the rest to the room"), FMath::IsNearlyEqual(Game.See(Stove).FireKilowatts, 10.0, 0.01)
		&& FMath::IsNearlyEqual(Game.See(Stove).FlueKilowatts + Game.See(Stove).RoomKilowatts, 10.0, 0.01) && Game.See(Stove).RoomKilowatts > 5.0);
	Game.Heat->AdvanceSim(60.0, false);
	TestEqual(FString::Printf(TEXT("%.2f kg of timber a minute, as said"), Said), Before - Timber(), Said, 0.01 * Said);

	// The bloomery: charcoal only.
	Is(*this, TEXT("The bloomery waits for ore"), Game.See(Bloomery), EAAWork::WaitingForGoods);
	TestTrue(TEXT("It names ore and charcoal"), Game.See(Bloomery).Missing.Count(TEXT("crushed_hematite")) == 40.0 && Game.See(Bloomery).Missing.Count(TEXT("charcoal")) == 20.0);
	TestFalse(TEXT("No iron"), Game.Heat->IsIronBeingMade());
	Game.Heat->PutGoods(Store, { { TEXT("crushed_hematite"), 80.0 }, { TEXT("charcoal"), 150.0 } });
	Is(*this, TEXT("It will heat up"), Game.See(Bloomery), EAAWork::HeatingUp);
	Game.Heat->AdvanceSim(30.0, false);
	Is(*this, TEXT("It heats up"), Game.See(Bloomery), EAAWork::HeatingUp);
	TestFalse(TEXT("and that is not iron being made"), Game.Heat->IsIronBeingMade());
	{
		FAAMachineLook Look;
		TestTrue(TEXT("Its look"), Game.Heat->GetMachineLook(Bloomery, Look) && FMath::IsNearlyEqual(Look.Fire, 1.0, 1.0e-3) && Look.HearthCelsius > 200.0 && Look.Speed == 0.0);
	}
	for (int32 Turn = 0; Turn < 200 && Game.See(Bloomery).Work != EAAWork::Working; ++Turn)
	{
		Game.Heat->AdvanceSim(1.0, false);
	}
	Is(*this, TEXT("Hot enough: at work"), Game.See(Bloomery), EAAWork::Working);
	Game.Heat->AdvanceSim(1.0, false);
	TestTrue(TEXT("Iron is being made"), Game.Heat->IsIronBeingMade());
	TestTrue(TEXT("in the window of its recipe"), Game.See(Bloomery).HearthCelsius >= Game.See(Bloomery).WindowLowCelsius - 1.0 && Game.See(Bloomery).HearthCelsius <= Game.See(Bloomery).WindowHighCelsius + 1.0);
	TestEqual(TEXT("None is made yet"), Game.Heat->GetMadeSoFar(TEXT("iron_bloom")), 0.0);
	Game.Heat->AdvanceSim(245.0, false);
	TestTrue(TEXT("One bloom and 17 kg of slag"), Game.Heat->GetMadeSoFar(TEXT("iron_bloom")) == 1.0 && Game.Heat->GetMadeSoFar(TEXT("slag")) == 17.0 && Game.See(Bloomery).BatchesDone == 1);
	TestEqual(TEXT("in the store"), Game.Heat->CountGoods(Store, TEXT("iron_bloom")), 1.0);
	Game.Build->RemovePiece(Bloomery);
	TestTrue(TEXT("The count outlives the bloomery, the making does not"), Game.Heat->GetMadeSoFar(TEXT("iron_bloom")) == 1.0 && !Game.Heat->IsIronBeingMade());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAViewRoomTest, "AboveAmbient.Views.ARoomAndWhereItsHeatGoes", AATests::Flags)
bool FAAViewRoomTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeViews;
	FGame Game(20.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	TestEqual(TEXT("The workshop"), FAAPieceYard::PlaceWorkshop(*Game.Build, FIntVector(0, 0, 0)), FAAPieceYard::GetWorkshop(FIntVector(0, 0, 0)).Num());
	const FIntVector Inside(3, 6, 1);
	const FIntVector Outside(-3, 6, 1);
	FAARoomView Room = Game.Room(Inside);
	TestTrue(TEXT("A room"), Room.Kind == FAARoomView::EKind::Room && Room.Room >= 0 && Room.WayOut.Num() == 0);
	// 8 x 12 x 4 m less a bloomery of 12, a crusher of 12, a press of 12, an assembler of 18 and a store that is air.
	TestEqual(TEXT("Its air"), Room.AirCubicMetres, 384.0 - 12.0 - 12.0 - 12.0 - 18.0);
	TestTrue(TEXT("A door and a vent, both shut"), Room.Openings == 2 && Room.OpeningsOpen == 0);
	TestTrue(TEXT("Outdoors is no room"), Game.Room(Outside).Kind == FAARoomView::EKind::Outdoors && Game.Room(Outside).Room < 0 && Game.Room(Outside).Celsius == Game.Heat->GetAmbientCelsius());

	// An hour of iron. What the machines give never jumps as goods come out of them.
	Game.Heat->AdvanceSim(100.0, true);
	double Before = Game.Room(Inside).FromMachines;
	double Jump = 0.0;
	double SumOff = 0.0;
	for (int32 Step = 0; Step < 6000; ++Step)
	{
		Game.Heat->AdvanceSim(0.1, true);
		const double Now = Game.Room(Inside).FromMachines;
		Jump = FMath::Max(Jump, FMath::Abs(Now - Before));
		Before = Now;
		if (Step % 100 == 0)
		{
			double Sum = 0.0;
			for (const EAAPieceType Type : { EAAPieceType::Bloomery, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler })
			{
				Sum += Game.See(Game.Find(Type)).RoomKilowatts;
			}
			SumOff = FMath::Max(SumOff, FMath::Abs(Sum - Now));
		}
	}
	TestTrue(FString::Printf(TEXT("%.0f bars were pressed"), Game.Heat->GetMadeSoFar(TEXT("wrought_iron_bar"))), Game.Heat->GetMadeSoFar(TEXT("wrought_iron_bar")) >= 2.0);
	TestEqual(TEXT("The room's machines are its machines' windows added up"), SumOff, 0.0, 1.0e-9);
	TestTrue(FString::Printf(TEXT("Its machines' heat moves by at most what one of them gives (%.1f kW in a step)"), Jump), Jump < 21.0);

	Room = Game.Room(Inside);
	AddInfo(FString::Printf(TEXT("At 03:00, shut: %.1f C, machines %.1f, walls %.1f, floor %.1f, openings %.2f kW"), Room.Celsius, Room.FromMachines, Room.ThroughWalls, Room.ThroughFloor, Room.ThroughOpenings));
	TestTrue(TEXT("Warm, and heat goes out through the walls and into the floor"), Room.Celsius > 10.0 && Room.FromMachines > 5.0 && Room.ThroughWalls < -1.0 && Room.ThroughFloor < 0.0);
	TestTrue(TEXT("Nothing goes through a shut door"), Room.ThroughOpenings == 0.0 && Room.AirPerSecond == 0.0 && !Room.bNoDraught);

	// The vent in the roof alone: open, and nothing passes. The view says why, and the sim agrees.
	const int32 Vent = Game.Find(EAAPieceType::RoofVent);
	TestTrue(TEXT("The vent opens"), Game.Build->SetDoorOpen(Vent, true));
	Game.Heat->AdvanceSim(1.0, true);
	Room = Game.Room(Inside);
	TestTrue(TEXT("Open, and no draught"), Room.OpeningsOpen == 1 && Room.bNoDraught && Room.AirPerSecond == 0.0 && Room.ThroughOpenings == 0.0);
	Game.Build->SetDoorOpen(Game.Find(EAAPieceType::DoorWall), true);
	TestFalse(TEXT("With the door there will be one: said before the next step"), Game.Room(Inside).bNoDraught);
	Game.Heat->AdvanceSim(0.1, true);
	TestTrue(TEXT("and there is"), Game.Room(Inside).AirPerSecond > 0.5 && !Game.Room(Inside).bNoDraught);
	Game.Build->SetDoorOpen(Vent, false);
	Game.Build->SetDoorOpen(Game.Find(EAAPieceType::DoorWall), false);
	Game.Heat->AdvanceSim(20.0, true);
	Room = Game.Room(Inside);
	TestTrue(TEXT("The door opens"), Game.Build->SetDoorOpen(Game.Find(EAAPieceType::DoorWall), true));
	Game.Heat->AdvanceSim(1.0, true);
	const FAARoomView Open = Game.Room(Inside);
	TestTrue(TEXT("The door is open: cold air comes in and takes the most heat"), Open.OpeningsOpen == 1 && Open.Openings == 2 && Open.AirPerSecond > 0.2 && Open.ThroughOpenings < -5.0);
	// Air that comes in at the outdoors' temperature and goes out at the room's: 1.3 kJ a cubic metre and degree at -20 C, in kW.
	TestEqual(TEXT("as much as that air is colder"), -Open.ThroughOpenings, Open.AirPerSecond * 1.21 * (Open.Celsius - Game.Heat->GetAmbientCelsius()), 0.35 * -Open.ThroughOpenings);
	Game.Heat->AdvanceSim(100.0, true);
	TestTrue(FString::Printf(TEXT("The room is colder after an hour: %.1f, was %.1f"), Game.Room(Inside).Celsius, Room.Celsius), Game.Room(Inside).Celsius < Room.Celsius - 10.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAViewPartsTest, "AboveAmbient.Views.PartsOfPiecesAreNotToldOf", AATests::Flags)
bool FAAViewPartsTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeViews;
	FGame Game(14.0);
	UAAEconomySubsystem* Economy = Game.World->GetSubsystem<UAAEconomySubsystem>();
	if (!TestTrue(TEXT("The bridge and the prices are ready"), Game.Heat->IsReady() && Economy))
	{
		return false;
	}
	PlaceSmallHut(Game, 0, 0);
	const int32 Press = Game.Place(EAAPieceType::Press, 1, 1);
	const int32 Store = Game.Place(EAAPieceType::Store, 0, 6);
	Game.Heat->SetRecipes(Press, { TEXT("wrought_iron") });
	Game.Heat->PutGoods(Store, { { TEXT("iron_bloom"), 1.0 } });
	for (int32 Turn = 0; Turn < 400 && Game.See(Press).BatchesDone == 0; ++Turn)
	{
		Game.Heat->AdvanceSim(1.0, false);
	}
	Game.Heat->AdvanceSim(1.0, false);
	const FAAGoods Inside = Game.See(Press).Inside;
	const double Rest = Inside.Count(TEXT("wrought_iron_bar"));
	TestTrue(FString::Printf(TEXT("One bloom made: the press has given out whole bars and keeps a part of one, %.3f"), Rest), Game.See(Press).BatchesDone == 1 && Rest > 0.0 && Rest < 1.0);
	TestTrue(TEXT("Nobody is told of that"), Inside.ToText().IsEmpty());

	// Taken down with no other store about: a part of a bar needs a place as well, and it has no number.
	Game.Build->RemovePiece(Store);
	const FAARefund Refund = Economy->PlanRefund(Press);
	TestFalse(TEXT("It can't be taken down"), Refund.bPossible);
	TestEqual(TEXT("and says so in words"), Refund.Why.ToString(), TEXT("No store within 40 m for what is left in it"));

	// With a store the part goes there. It is no bar to work with: a whole one is missing.
	const int32 Second = Game.Place(EAAPieceType::Store, 0, 6);
	TestTrue(TEXT("Now it can"), Economy->PlanRefund(Press).bPossible && Economy->Remove(Press));
	TestEqual(TEXT("The part is in the store"), Game.Heat->CountGoods(Second, TEXT("wrought_iron_bar")), Rest, 1.0e-9);
	const int32 Other = Game.Place(EAAPieceType::Press, 1, 1);
	Game.Heat->SetRecipes(Other, { TEXT("iron_plate_and_rod") });
	Game.Heat->AdvanceSim(0.5, false);
	Is(*this, TEXT("The next press waits"), Game.See(Other), EAAWork::WaitingForGoods);
	TestEqual(TEXT("for one bar"), Game.See(Other).Missing.Count(TEXT("wrought_iron_bar")), 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAViewWayOutTest, "AboveAmbient.Views.TheWayOutUnderAnOpenRoof", AATests::Flags)
bool FAAViewWayOutTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeViews;
	FGame Game(12.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	PlaceSmallHut(Game, 0, 0, /*bWithFrontWall*/ false);
	const FIntVector Here(1, 3, 1);
	FAARoomView Room = Game.Room(Here);
	TestTrue(TEXT("A roof, but a wall is missing"), Room.Kind == FAARoomView::EKind::UnderRoof && Room.Room < 0);
	TestEqual(TEXT("As cold as outdoors"), Room.Celsius, Game.Heat->GetAmbientCelsius());
	if (TestTrue(TEXT("There is a way out"), Room.WayOut.Num() >= 3))
	{
		TestTrue(TEXT("It begins here"), Room.WayOut[0] == Here);
		bool bNeighbours = true;
		for (int32 Index = 1; Index < Room.WayOut.Num(); ++Index)
		{
			const FIntVector Step = Room.WayOut[Index] - Room.WayOut[Index - 1];
			bNeighbours &= FMath::Abs(Step.X) + FMath::Abs(Step.Y) + FMath::Abs(Step.Z) == 1;
		}
		TestTrue(TEXT("and goes cell by cell"), bNeighbours);
		const FIntVector Last = Room.WayOut.Last();
		TestTrue(TEXT("to the open air"), Last.X < 0 || Last.X >= 4 || Last.Y < 0 || Last.Y >= 4 || Last.Z >= 4);
		TestTrue(FString::Printf(TEXT("through the missing wall, at (%.1f, %.1f, %.1f)"), Room.Gap.X, Room.Gap.Y, Room.Gap.Z), Room.Gap.Y == 0.0 && Room.Gap.X > 0.0 && Room.Gap.X < 4.0 && Room.Gap.Z > 0.0 && Room.Gap.Z < 4.0);
	}
	FAARoomView Short;
	Game.Heat->GetRoomView(AABuild::GridToWorld(FVector(Here) + FVector(0.5)), Short, /*bWithWayOut*/ false);
	TestTrue(TEXT("Asked without the way: only that there is a roof"), Short.Kind == FAARoomView::EKind::UnderRoof && Short.WayOut.Num() == 0);

	// Closed in, the roof taken off, and closed in again.
	const int32 Front = Game.Place(EAAPieceType::Wall, 0, 0, 1);
	TestTrue(TEXT("With the wall it is a room at once, before any step"), Game.Room(Here).Kind == FAARoomView::EKind::Room && Game.Room(Here).AirCubicMetres == 64.0 && Game.Room(Here).Gap.IsZero());
	const int32 Roof = Game.Find(EAAPieceType::Roof);
	Game.Build->RemovePiece(Roof);
	Room = Game.Room(Here);
	TestTrue(TEXT("Four walls and no roof: not closed in, and the gap is the roof"), Room.Kind == FAARoomView::EKind::UnderRoof && Room.WayOut.Num() > 1 && Room.WayOut.Last().Z == 4 && Room.Gap == FVector(1.5, 3.5, 4.0));
	TestTrue(TEXT("Beside the hut it is outdoors"), Game.Room(FIntVector(-2, 2, 1)).Kind == FAARoomView::EKind::Outdoors && Game.Room(FIntVector(-2, 2, 1)).WayOut.Num() == 0);
	Game.Place(EAAPieceType::RoofVent, 0, 0, 0, AABuild::WallHeight);
	TestTrue(TEXT("A roof with a vent in it closes it in, shut and open"), Game.Room(Here).Kind == FAARoomView::EKind::Room && Game.Build->SetDoorOpen(Game.Find(EAAPieceType::RoofVent), true)
		&& Game.Room(Here).Kind == FAARoomView::EKind::Room && Game.Room(Here).OpeningsOpen == 1);
	Game.Build->RemovePiece(Front);
	TestTrue(TEXT("The wall gone: under a roof again, with another way than before"), Game.Room(Here).Kind == FAARoomView::EKind::UnderRoof && Game.Room(Here).WayOut.Num() >= 2);

	// Whether a machine's heat stays in a room goes by the same.
	const int32 Stove = Game.Place(EAAPieceType::Stove, 2, 1);
	const int32 Outside = Game.Place(EAAPieceType::Stove, 7, 1);
	TestTrue(TEXT("Under a mere roof the stove heats the open air"), Stove != 0 && Outside != 0 && !Game.See(Stove).bInRoom);
	Game.Place(EAAPieceType::Wall, 0, 0, 1);
	TestTrue(TEXT("With the wall it heats a room; the one outside does not"), Game.See(Stove).bInRoom && !Game.See(Outside).bInRoom);
	Game.Build->RemovePiece(Game.Find(EAAPieceType::RoofVent));
	TestFalse(TEXT("No roof, no room"), Game.See(Stove).bInRoom);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAViewOpenRoomsTest, "AboveAmbient.Views.RoomsThatStandOpen", AATests::Flags)
bool FAAViewOpenRoomsTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeViews;
	FGame Game(20.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	const FVector Here = AABuild::GridToWorld(FVector(0.0, 2.0, 1.0));
	TArray<FAAOpenRoomView> Rooms;
	auto Ask = [&]() { Game.Heat->GetOpenRooms(Here, Rooms); return Rooms.Num(); };
	TestEqual(TEXT("Nothing is built"), Ask(), 0);

	// A hut of 4 x 4 m with a stove in it, its door towards the one who asks, 10 m away.
	int32 Door = 0;
	Game.Build->PlaceSmallHut(FIntVector(10, 0, 0), &Door);
	const int32 Stove = Game.Place(EAAPieceType::Stove, 12, 1);
	Game.Heat->SetMachineOn(Stove, true);
	Game.Heat->SetSteadyHeat(Stove, 10000.0);
	Game.Heat->AdvanceSim(60.0, true);
	const FIntVector Inside(11, 3, 2);
	const FAARoomView Warm = Game.Room(Inside);
	TestTrue(FString::Printf(TEXT("It is warm: %.1f C"), Warm.Celsius), Warm.Celsius > 15.0);
	TestEqual(TEXT("Its door is shut"), Ask(), 0);
	Game.Build->SetDoorOpen(Door, true);
	if (TestEqual(TEXT("Open: told at once, before the next step"), Ask(), 1))
	{
		TestTrue(TEXT("this room, as warm as its own card says"), Rooms[0].Room == Warm.Room && FMath::IsNearlyEqual(Rooms[0].Celsius, Warm.Celsius, 1.0e-6));
		TestEqual(TEXT("from here to its wall"), Rooms[0].Metres, 10.0, 1.0e-6);
	}
	Game.Heat->AdvanceSim(1.0, true);
	TestTrue(TEXT("Then with the air that comes in"), Ask() == 1 && Rooms[0].AirPerSecond > 0.2 && Rooms[0].AirPerSecond == Game.Room(Inside).AirPerSecond);
	TArray<FAAOpenRoomView> Other;
	Game.Heat->GetOpenRooms(AABuild::GridToWorld(FVector(17.0, 8.0, 1.0)), Other);
	TestTrue(TEXT("Past its corner: 3 m and 4 m are 5 m"), Other.Num() == 1 && FMath::IsNearlyEqual(Other[0].Metres, 5.0, 1.0e-6));
	Game.Heat->GetOpenRooms(AABuild::GridToWorld(FVector(Inside)), Other);
	TestTrue(TEXT("In it: none"), Other.Num() == 1 && Other[0].Metres == 0.0);
	Game.Build->SetDoorOpen(Door, false);
	TestEqual(TEXT("Shut: gone at once, before the next step"), Ask(), 0);
	TestTrue(TEXT("though the last one still let air in"), Game.Room(Inside).AirPerSecond > 0.2);

	// Vents are open on purpose, and for days: they bring no word, whether air passes them or not. First one in the roof alone.
	Game.Build->RemovePiece(Game.Find(EAAPieceType::Roof));
	const int32 Vent = Game.Place(EAAPieceType::RoofVent, 10, 0, 0, AABuild::WallHeight);
	Game.Build->SetDoorOpen(Vent, true);
	Game.Heat->AdvanceSim(1.0, true);
	TestTrue(TEXT("A roof vent alone: open, but nothing passes, and no word"), Vent != 0 && Ask() == 0 && Game.Room(Inside).OpeningsOpen == 1 && Game.Room(Inside).bNoDraught);
	// Then one low in a wall as well: cold air comes in below, and warm air leaves above.
	const FAAPiece Plain = *Game.Build->FindPiece(Game.Find(EAAPieceType::Wall));
	Game.Build->RemovePiece(Plain.Id);
	const int32 Low = Game.Build->PlacePiece(FAAPiece(EAAPieceType::WallVent, Plain.Origin, Plain.Rotation));
	Game.Build->SetDoorOpen(Low, true);
	TestTrue(TEXT("Two vents, a low one and a high one: no word before the next step"), Low != 0 && Ask() == 0);
	Game.Heat->AdvanceSim(30.0, true);
	const FAARoomView Aired = Game.Room(Inside);
	TestTrue(FString::Printf(TEXT("%.2f m3/s of air pass them, and %.1f kW with it"), Aired.AirPerSecond, Aired.ThroughOpenings), Aired.OpeningsOpen == 2 && !Aired.bNoDraught && Aired.AirPerSecond > 0.2 && Aired.ThroughOpenings < -1.0);
	TestEqual(TEXT("and still no word"), Ask(), 0);
	Game.Build->SetDoorOpen(Door, true);
	TestTrue(TEXT("The door with them: told at once, one room and not three"), Ask() == 1 && Rooms[0].Room == Aired.Room);
	Game.Heat->AdvanceSim(1.0, true);
	TestTrue(TEXT("with all the air that comes in"), Ask() == 1 && Rooms[0].AirPerSecond > Aired.AirPerSecond && Rooms[0].AirPerSecond == Game.Room(Inside).AirPerSecond);
	Game.Build->SetDoorOpen(Vent, false);
	Game.Build->SetDoorOpen(Low, false);
	TestEqual(TEXT("The door alone: the same, whatever the vents do"), Ask(), 1);
	Game.Build->SetDoorOpen(Vent, true);
	Game.Build->SetDoorOpen(Low, true);
	Game.Build->SetDoorOpen(Door, false);
	TestEqual(TEXT("The door shut, both vents open: gone at once"), Ask(), 0);
	Game.Heat->AdvanceSim(1.0, true);
	TestTrue(TEXT("and it stays away, though air passes"), Ask() == 0 && Game.Room(Inside).AirPerSecond > 0.2);
	Game.Build->SetDoorOpen(Vent, false);
	Game.Build->SetDoorOpen(Low, false);

	// Two rooms behind each other. The door between them opens neither to the outdoors.
	for (const int32 X : { 30, 34 })
	{
		Game.Place(EAAPieceType::Foundation, X, 0);
		Game.Place(EAAPieceType::Wall, X, 0, 1);
		Game.Place(EAAPieceType::Wall, X, 4, 1);
		Game.Place(EAAPieceType::Roof, X, 0, 0, AABuild::WallHeight);
	}
	Game.Place(EAAPieceType::Wall, 30, 0, 2);
	const int32 Between = Game.Place(EAAPieceType::DoorWall, 34, 0, 2);
	const int32 Outer = Game.Place(EAAPieceType::DoorWall, 38, 0, 0);
	const int32 Back = Game.Room(FIntVector(31, 1, 1)).Room;
	const int32 Front = Game.Room(FIntVector(36, 1, 1)).Room;
	TestTrue(TEXT("Two rooms"), Between != 0 && Outer != 0 && Back >= 0 && Front >= 0 && Back != Front);
	Game.Build->SetDoorOpen(Between, true);
	Game.Heat->AdvanceSim(1.0, true);
	TestEqual(TEXT("Open to each other: both are closed in"), Ask(), 0);
	Game.Build->SetDoorOpen(Outer, true);
	Game.Heat->AdvanceSim(1.0, true);
	TestTrue(TEXT("The front one stands open, cold as it is: the bridge does not judge"), Ask() == 1 && Rooms[0].Room == Front && Rooms[0].Celsius < Game.Heat->GetAmbientCelsius() + 1.0);
	Game.Build->SetDoorOpen(Door, true);
	TestTrue(TEXT("Two at once"), Ask() == 2 && Rooms[0].Room != Rooms[1].Room);

	// A porch: a roof before the outer door, with a wall beside it. It isn't closed in, so the door opens to the outdoors as before.
	Game.Place(EAAPieceType::Foundation, 38, 0);
	Game.Place(EAAPieceType::Wall, 38, 0, 1);
	Game.Place(EAAPieceType::Roof, 38, 0, 0, AABuild::WallHeight);
	TestTrue(TEXT("Under a mere roof"), Game.Room(FIntVector(40, 1, 1)).Kind == FAARoomView::EKind::UnderRoof);
	TestTrue(TEXT("a door to it stands open to the outdoors"), Ask() == 2 && Rooms.ContainsByPredicate([&](const FAAOpenRoomView& Room) { return Room.Room == Game.Room(FIntVector(36, 1, 1)).Room; }));
	Game.Build->RemovePiece(Outer);
	TestTrue(TEXT("Without its wall the front one is no room, and the back one opens to where it was"), Ask() == 2 && !Rooms.ContainsByPredicate([&](const FAAOpenRoomView& Room) { return Room.Room != Game.Room(Inside).Room && Room.Room != Game.Room(FIntVector(31, 1, 1)).Room; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAViewOpenRoomsCostTest, "AboveAmbient.Views.AskingWhatStandsOpenCostsNothing", AATests::Flags)
bool FAAViewOpenRoomsCostTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeViews;
	FGame Game(20.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	TArray<FAAOpenRoomView> Rooms;
	auto Microseconds = [&]()
	{
		// The best of several: other things run on this PC as well.
		double Best = 1.0e9;
		for (int32 Turn = 0; Turn < 20; ++Turn)
		{
			const double Start = FPlatformTime::Seconds();
			for (int32 Time = 0; Time < 100; ++Time)
			{
				Game.Heat->GetOpenRooms(FVector(Time, 0.0, 90.0), Rooms);
			}
			Best = FMath::Min(Best, (FPlatformTime::Seconds() - Start) * 1.0e6 / 100.0);
		}
		return Best;
	};
	const double Nothing = Microseconds();
	TArray<int32> Doors;
	for (int32 Hut = 0; Hut < 48; ++Hut)
	{
		int32 Door = 0;
		Game.Build->PlaceSmallHut(FIntVector(-60 + 8 * (Hut % 12), -20 + 8 * (Hut / 12), 0), &Door);
		Doors.Add(Door);
	}
	Game.Heat->AdvanceSim(1.0, true);
	const double Shut = Microseconds();
	TestEqual(TEXT("All shut"), Rooms.Num(), 0);
	for (const int32 Door : Doors)
	{
		Game.Build->SetDoorOpen(Door, true);
	}
	const double Open = Microseconds();
	TestEqual(TEXT("All 48 stand open"), Rooms.Num(), 48);
	AddInfo(FString::Printf(TEXT("One question, asked four times a second: %.2f us with nothing built, %.2f us with 48 huts shut, %.2f us with all of them open"), Nothing, Shut, Open));
	TestTrue(TEXT("Far less than a frame has"), Open < 500.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAViewLookTest, "AboveAmbient.Views.WhatThePictureGoesBy", AATests::Flags)
bool FAAViewLookTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeViews;
	FGame Game(23.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	const int32 Store = Game.Place(EAAPieceType::Store, 0, 0);
	const int32 Press = Game.Place(EAAPieceType::Press, 4, 0);
	const int32 Stove = Game.Place(EAAPieceType::Stove, 8, 0);
	const int32 Wall = Game.Place(EAAPieceType::Wall, 0, 12);
	FAAMachineLook Look;
	TestTrue(TEXT("An empty store"), Game.Heat->GetMachineLook(Store, Look) && Look.Fill == 0.0 && Look.Speed == 0.0 && FMath::IsNearlyEqual(Look.BodyCelsius, Game.Heat->GetAmbientCelsius(), 1.0e-3));
	double Last = 0.0;
	bool bMore = true;
	for (int32 Load = 0; Load < 5; ++Load)
	{
		Game.Heat->PutGoods(Store, { { TEXT("timber"), 300.0 } });
		Game.Heat->GetMachineLook(Store, Look);
		bMore &= Look.Fill > Last && Look.Fill <= 1.0;
		Last = Look.Fill;
	}
	TestTrue(FString::Printf(TEXT("It fills: %.2f with 1.5 t of timber"), Last), bMore && Last > 0.3);
	TestFalse(TEXT("A wall has no look of its own"), Game.Heat->GetMachineLook(Wall, Look));
	TestFalse(TEXT("nor has a piece that is not there"), Game.Heat->GetMachineLook(9999, Look));

	Game.Heat->PutGoods(Store, { { TEXT("wrought_iron_bar"), 2.0 } });
	Game.Heat->SetMachineOn(Stove, true);
	Game.Heat->AdvanceSim(60.0, true);
	TestTrue(TEXT("The press runs as fast as its window says"), Game.Heat->GetMachineLook(Press, Look) && Look.Speed == Game.See(Press).Speed && Look.Speed > 0.0 && Look.Speed < 1.0
		&& Look.BodyCelsius == Game.See(Press).BodyCelsius && Look.Fire == 0.0 && Look.HearthCelsius == 0.0);
	TestTrue(TEXT("The stove burns, and is warmer than the air"), Game.Heat->GetMachineLook(Stove, Look) && FMath::IsNearlyEqual(Look.Fire, 1.0, 1.0e-3) && Look.BodyCelsius > Game.Heat->GetAmbientCelsius() + 5.0);
	Game.Heat->SetMachineOn(Press, false);
	Game.Heat->SetMachineOn(Stove, false);
	Game.Heat->AdvanceSim(0.1, true);
	TestTrue(TEXT("Switched off they stand still"), Game.Heat->GetMachineLook(Press, Look) && Look.Speed == 0.0 && Game.Heat->GetMachineLook(Stove, Look) && Look.Fire == 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAViewGiveBackTest, "AboveAmbient.Views.AMachineRemovedAtWorkGivesAllBack", AATests::Flags)
bool FAAViewGiveBackTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeViews;
	FGame Game(12.0);
	UAAEconomySubsystem* Economy = Game.World->GetSubsystem<UAAEconomySubsystem>();
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	const int32 Store = Game.Place(EAAPieceType::Store, 0, 0);
	// Goods for a crusher's and a bloomery's price and work.
	const FAAGoods Start = { { TEXT("timber"), 600.0 }, { TEXT("iron_plate"), 40.0 }, { TEXT("iron_rod"), 40.0 }, { TEXT("frame"), 10.0 }, { TEXT("clay"), 500.0 }, { TEXT("brick"), 300.0 },
		{ TEXT("limestone"), 300.0 }, { TEXT("quicklime"), 200.0 }, { TEXT("coil"), 10.0 }, { TEXT("copper_wire"), 40.0 }, { TEXT("hematite_ore"), 100.0 }, { TEXT("crushed_hematite"), 80.0 }, { TEXT("charcoal"), 100.0 } };
	Game.Heat->PutGoods(Store, Start);
	for (const EAAPieceType Type : { EAAPieceType::Crusher, EAAPieceType::Bloomery })
	{
		FAAGoods Before;
		Game.Heat->GetStoreGoods(Store, Before);
		FText Why;
		const int32 Placed = Economy->Build(FAAPiece(Type, FIntVector(6, 0, 0)), &Why);
		if (!TestTrue(FString::Printf(TEXT("%s is bought (%s)"), AABuild::TypeId(Type), *Why.ToString()), Placed != 0))
		{
			continue;
		}
		Game.Heat->AdvanceSim(Type == EAAPieceType::Crusher ? 7.0 : 100.0, true);
		const FAAMachineView View = Game.See(Placed);
		TestTrue(TEXT("In the middle of a batch"), View.Work == EAAWork::Working && View.Progress > 0.0 && View.Progress < 1.0 && !View.Inside.IsEmpty());
		TestTrue(TEXT("Removed"), Economy->Remove(Placed));
		for (const FAAGoodsLine& Line : Before.Lines)
		{
			if (Line.Item == TEXT("charcoal"))
			{
				TestTrue(TEXT("Only what was burnt is gone"), Game.Heat->CountGoods(Store, Line.Item) <= Line.Quantity && Game.Heat->CountGoods(Store, Line.Item) > Line.Quantity - 15.0);
				continue;
			}
			TestEqual(FString::Printf(TEXT("%s back"), *Line.Item.ToString()), Game.Heat->CountGoods(Store, Line.Item), Line.Quantity, 1.0e-9);
		}
	}
	return true;
}

#endif
