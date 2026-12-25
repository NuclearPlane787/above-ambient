#include "AAShowView.h"

#include "AAFastTime.h"
#include "AAHUD.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudWindow.h"
#include "AAPlayerController.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace AAShowViewParts
{
	using namespace AAPanels;

	/** A machine at this temperature, set to what it does by habit, with the limits of Data/machines.json. */
	FMachineScene Machine(const UWorld& World, EAAPieceType Type, EAAWork Work, double Felt)
	{
		FMachineScene Scene;
		Scene.Name = AABuild::DisplayName(Type);
		Scene.Recipes = RecipesOf(World, Type);
		Scene.StoreMetres = 12.0;
		const UAATimeOfDaySubsystem* Clock = World.GetSubsystem<UAATimeOfDaySubsystem>();
		Scene.ClockHours = Clock ? Clock->GetHours() : 23.4;
		FAAMachineView& View = Scene.View;
		View.PieceId = 1;
		View.Type = Type;
		View.Work = Work;
		View.Recipes = OwnHabit(Type);
		View.FeltCelsius = Felt;
		View.BodyCelsius = Felt + 3.0;
		View.StorePieceId = Work == EAAWork::NoStore ? 0 : 2;
		View.bInRoom = true;
		View.bOn = Work != EAAWork::Off;
		View.BatchesDone = 38;
		View.bHasLimits = FuelsOf(Type).Num() == 0;
		if (const UAAHeatBridgeSubsystem* Heat = World.GetSubsystem<UAAHeatBridgeSubsystem>(); Heat && Work == EAAWork::NoFuel)
		{
			View.WouldBurn = FuelsOf(Type).FilterByPredicate([Heat](FName Fuel) { return Heat->CanBeHad(Fuel); });
		}
		if (View.bHasLimits)
		{
			View.SlowColdCelsius = -5.0;
			View.StopColdCelsius = -20.0;
			View.RestartColdCelsius = -15.0;
			View.SlowHotCelsius = 70.0;
			View.StopHotCelsius = 90.0;
			View.RestartHotCelsius = 50.0;
			View.Speed = FMath::Clamp((Felt + 20.0) / 15.0, 0.0, 1.0) * FMath::Clamp((90.0 - Felt) / 20.0, 0.0, 1.0);
		}
		return Scene;
	}

	/** Puts a batch into the machine's hands. */
	void Take(FMachineScene& Scene, FName Recipe, double Progress)
	{
		Scene.View.Recipe = Recipe;
		Scene.View.Progress = Progress;
		Scene.View.bHasWork = true;
	}

	/** Lights the fire: hearth and window in degrees, fuel in kg a minute. */
	void Fire(FMachineScene& Scene, double Hearth, double Low, double High, double FuelKgPerMinute, double Room, double Flue)
	{
		FAAMachineView& View = Scene.View;
		View.bBurnsFuel = true;
		View.bHasHearth = View.Type != EAAPieceType::Stove;
		View.HearthCelsius = Hearth;
		View.WindowLowCelsius = Low;
		View.WindowHighCelsius = High;
		View.FuelKgPerMinute = FuelKgPerMinute;
		View.RoomKilowatts = Room;
		View.FlueKilowatts = Flue;
		View.FireKilowatts = Room + Flue;
	}

	/** Fills the store, and works out how long the fuel and the ore in it last, for this fire and so many stoves, a kiln that makes charcoal, a second bloomery and a crusher. */
	void Stock(const UWorld& World, FMachineScene& Scene, const FAAGoods& Goods, int32 Stoves = 0, bool bKiln = false, bool bBloomery = false, bool bCrusher = false)
	{
		Scene.Store = Goods;
		for (const FName Fuel : FuelsOf(Scene.View.Type))
		{
			Scene.View.Fuel.Add(Fuel, Goods.Count(Fuel));
		}
		TArray<AAFuel::FFire> Fires;
		Fires.Add({ Scene.View, &FireOf(World, Scene.View.Type), Scene.Recipes });
		for (int32 Stove = 0; Stove < Stoves; ++Stove)
		{
			AAFuel::FFire& Fire = Fires.AddDefaulted_GetRef();
			Fire.View.Type = EAAPieceType::Stove;
			Fire.View.Work = EAAWork::Working;
			Fire.View.bBurnsFuel = true;
			Fire.Kind = &FireOf(World, EAAPieceType::Stove);
		}
		if (bKiln)
		{
			AAFuel::FFire& Fire = Fires.AddDefaulted_GetRef();
			Fire.View.Type = EAAPieceType::Kiln;
			Fire.View.Work = EAAWork::Working;
			Fire.View.bBurnsFuel = Fire.View.bHasHearth = true;
			Fire.View.HearthCelsius = 500.0;
			Fire.View.Recipe = TEXT("charcoal");
			Fire.View.Recipes = { TEXT("charcoal") };
			Fire.View.Progress = 0.3;
			Fire.Kind = &FireOf(World, EAAPieceType::Kiln);
			Fire.Recipes = RecipesOf(World, EAAPieceType::Kiln);
		}
		if (bBloomery)
		{
			AAFuel::FFire& Fire = Fires.Add_GetRef(AAFuel::FFire(Fires[0]));
			Fire.View.Work = EAAWork::Working;
			Fire.View.HearthCelsius = 1300.0;
			Fire.View.Recipe = TEXT("iron_bloom");
			Fire.View.Progress = 0.6;
		}
		TArray<AAFuel::FMaker> Crushers;
		if (bCrusher)
		{
			// At work if there is ore for it.
			AAFuel::FMaker& Crusher = Crushers.AddDefaulted_GetRef();
			const bool bOre = Goods.Count(TEXT("hematite_ore")) >= 50.0;
			Crusher.View.Type = EAAPieceType::Crusher;
			Crusher.View.Work = bOre ? EAAWork::Working : EAAWork::WaitingForGoods;
			Crusher.View.Recipe = bOre ? FName(TEXT("crushed_ore")) : FName();
			Crusher.View.Recipes = { TEXT("crushed_ore") };
			Crusher.View.Progress = bOre ? 0.5 : 0.0;
			Crusher.Recipes = RecipesOf(World, EAAPieceType::Crusher);
		}
		Scene.Lasts = AAFuel::Forecast(Goods, Fires, 0);
		Scene.OreLasts = Scene.View.Type == EAAPieceType::Bloomery ? AAFuel::ForecastGoods(Goods, Fires, 0, Crushers) : AAFuel::FForecast();
		Scene.HotSeconds = SecondsUntilHot(World, Scene);
		Scene.Held = HeldIn(World, Scene);
	}

	/** The goods of an evening's base. */
	FAAGoods Evening()
	{
		return { { TEXT("timber"), 640.0 }, { TEXT("charcoal"), 85.0 }, { TEXT("hematite_ore"), 1240.0 }, { TEXT("crushed_hematite"), 150.0 },
			{ TEXT("clay"), 220.0 }, { TEXT("limestone"), 90.0 }, { TEXT("slag"), 310.5 }, { TEXT("iron_bloom"), 3.0 }, { TEXT("wrought_iron_bar"), 7.0 },
			{ TEXT("soft_copper"), 4.0 }, { TEXT("brick"), 27.0 }, { TEXT("iron_plate"), 12.0 }, { TEXT("iron_rod"), 46.0 }, { TEXT("copper_wire"), 9.0 } };
	}

	using FMachineMaker = TFunction<FMachineScene(const UWorld&)>;

	const TArray<TPair<FString, FMachineMaker>>& Machines()
	{
		static const TArray<TPair<FString, FMachineMaker>> All = {
			{ TEXT("Press"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Press, EAAWork::Working, 12.4);
				Take(Scene, TEXT("iron_plate_and_rod"), 0.62);
				Scene.View.RoomKilowatts = 0.5;
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("PressSlow"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Press, EAAWork::Working, -14.0);
				Take(Scene, TEXT("wrought_iron"), 0.35);
				Scene.View.Recipes = { TEXT("wrought_iron") };
				Scene.View.RoomKilowatts = 0.3;
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("PressCold"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Press, EAAWork::TooCold, -21.3);
				Scene.Name = FText::FromString(TEXT("Press 2"));
				Take(Scene, TEXT("copper_wire"), 0.8);
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("AssemblerWarm"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Assembler, EAAWork::Working, 78.0);
				Take(Scene, TEXT("frame"), 0.08);
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("AssemblerHot"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Assembler, EAAWork::TooHot, 92.0);
				Take(Scene, TEXT("coil"), 0.5);
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("AssemblerWaits"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Assembler, EAAWork::WaitingForGoods, 4.0);
				Scene.View.Missing = { { TEXT("iron_plate"), 1.0 }, { TEXT("iron_rod"), 4.0 } };
				Stock(World, Scene, { { TEXT("iron_plate"), 1.0 } });
				return Scene;
			} },
			{ TEXT("CrusherOff"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Crusher, EAAWork::Off, -32.0);
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("CrusherNoStore"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Crusher, EAAWork::NoStore, -3.0);
				Scene.View.BatchesDone = 0;
				return Scene;
			} },
			{ TEXT("Bloomery"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Bloomery, EAAWork::Working, 24.0);
				Fire(Scene, 1300.0, 1100.0, 1500.0, 0.0, 19.0, 34.0);
				Take(Scene, TEXT("iron_bloom"), 0.41);
				Scene.View.Inside = { { TEXT("crushed_hematite"), 40.0 }, { TEXT("charcoal"), 20.0 } };
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("BloomeryHeats"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Bloomery, EAAWork::HeatingUp, -11.0);
				Fire(Scene, 640.0, 1100.0, 1500.0, 5.04, 9.6, 0.0);
				Scene.View.bInRoom = false;
				Scene.View.BatchesDone = 0;
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("BloomeryFirst"), [](const UWorld& World)
			{
				// The first bloom is in it, and the hearth not yet as hot as it will be.
				FMachineScene Scene = Machine(World, EAAPieceType::Bloomery, EAAWork::Working, -4.0);
				Fire(Scene, 1180.0, 1100.0, 1500.0, 5.04, 17.0, 0.0);
				Take(Scene, TEXT("iron_bloom"), 0.02);
				Scene.View.Inside = { { TEXT("crushed_hematite"), 40.0 }, { TEXT("charcoal"), 21.0 } };
				Scene.View.BatchesDone = 0;
				Stock(World, Scene, Evening(), 0, /*bKiln*/ true);
				return Scene;
			} },
			{ TEXT("BloomeryOre"), [](const UWorld& World)
			{
				// The second afternoon as a player had it at 14:57: the ore is gone before the night is over, and long before the charcoal.
				FMachineScene Scene = Machine(World, EAAPieceType::Bloomery, EAAWork::Working, 35.0);
				Fire(Scene, 1300.0, 1100.0, 1500.0, 0.0, 18.0, 35.0);
				Take(Scene, TEXT("iron_bloom"), 0.995);
				Scene.View.Inside = { { TEXT("crushed_hematite"), 40.0 }, { TEXT("charcoal"), 20.0 } };
				Scene.View.BatchesDone = 8;
				Stock(World, Scene, { { TEXT("timber"), 581.0 }, { TEXT("charcoal"), 110.0 }, { TEXT("crushed_hematite"), 270.0 }, { TEXT("hematite_ore"), 10.0 } }, 0, /*bKiln*/ true, /*bBloomery*/ false, /*bCrusher*/ true);
				return Scene;
			} },
			{ TEXT("BloomeryBoth"), [](const UWorld& World)
			{
				// Two of them, with a kiln and a crusher at work: the longest its two lines get.
				FMachineScene Scene = Machine(World, EAAPieceType::Bloomery, EAAWork::Working, 24.0);
				Fire(Scene, 1300.0, 1100.0, 1500.0, 0.0, 19.0, 34.0);
				Take(Scene, TEXT("iron_bloom"), 0.41);
				Scene.View.Inside = { { TEXT("crushed_hematite"), 40.0 }, { TEXT("charcoal"), 20.0 } };
				Stock(World, Scene, { { TEXT("timber"), 300.0 }, { TEXT("charcoal"), 85.0 }, { TEXT("hematite_ore"), 160.0 }, { TEXT("crushed_hematite"), 90.0 } }, 0, /*bKiln*/ true, /*bBloomery*/ true, /*bCrusher*/ true);
				return Scene;
			} },
			{ TEXT("BloomeryWaits"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Bloomery, EAAWork::WaitingForGoods, 3.0);
				Fire(Scene, 410.0, 1100.0, 1500.0, 0.0, 6.1, 0.0);
				Scene.View.Missing = { { TEXT("crushed_hematite"), 4.0 } };
				Scene.View.Inside = { { TEXT("charcoal"), 3.2 } };
				Stock(World, Scene, { { TEXT("crushed_hematite"), 36.0 }, { TEXT("charcoal"), 60.0 } });
				return Scene;
			} },
			{ TEXT("BloomeryNoCharcoal"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Bloomery, EAAWork::NoFuel, -18.0);
				Fire(Scene, 96.0, 1100.0, 1500.0, 0.0, 1.5, 0.0);
				Stock(World, Scene, { { TEXT("crushed_hematite"), 80.0 }, { TEXT("timber"), 300.0 } });
				return Scene;
			} },
			{ TEXT("KilnNew"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Kiln, EAAWork::NoRecipe, -26.0);
				Fire(Scene, -26.0, 0.0, 0.0, 0.0, 0.0, 0.0);
				Scene.View.bInRoom = false;
				Scene.View.BatchesDone = 0;
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("Kiln"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Kiln, EAAWork::Working, 31.0);
				Scene.View.Recipes = { TEXT("bricks") };
				Fire(Scene, 1050.0, 900.0, 1200.0, 4.1, 17.0, 8.5);
				Take(Scene, TEXT("bricks"), 0.73);
				Scene.View.Inside = { { TEXT("clay"), 30.0 } };
				Stock(World, Scene, Evening(), 2);
				return Scene;
			} },
			{ TEXT("KilnAsks"), [](const UWorld& World)
			{
				// Told to make soft copper with the charcoal nearly done: 4 was pressed once.
				FMachineScene Scene = Machine(World, EAAPieceType::Kiln, EAAWork::Working, 7.0);
				Scene.View.Recipes = { TEXT("charcoal") };
				Fire(Scene, 500.0, 300.0, 700.0, 0.0, 7.6, 4.0);
				Take(Scene, TEXT("charcoal"), 0.9);
				Scene.View.Inside = { { TEXT("timber"), 100.0 } };
				Stock(World, Scene, Evening());
				Scene.AskedRow = 3;
				return Scene;
			} },
			{ TEXT("PressAsks"), [](const UWorld& World)
			{
				// The longest such a line gets, by a click.
				FMachineScene Scene = Machine(World, EAAPieceType::Press, EAAWork::Working, 12.4);
				Scene.View.Recipes = { TEXT("copper_wire") };
				Take(Scene, TEXT("copper_wire"), 0.62);
				Scene.View.Inside = { { TEXT("soft_copper"), 1.0 } };
				Scene.View.RoomKilowatts = 0.5;
				Stock(World, Scene, Evening());
				Scene.AskedRow = 1;
				Scene.bAskedByClick = true;
				return Scene;
			} },
			{ TEXT("KilnHeats"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Kiln, EAAWork::HeatingUp, -9.0);
				Scene.View.Recipes = { TEXT("bricks") };
				Fire(Scene, 420.0, 900.0, 1200.0, 7.2, 6.8, 15.0);
				Scene.View.FireKilowatts = 50.0;
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("KilnCools"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Kiln, EAAWork::HeatingUp, 18.0);
				Scene.View.Recipes = { TEXT("charcoal") };
				Fire(Scene, 1010.0, 300.0, 700.0, 0.0, 16.5, 0.0);
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("KilnWaits"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Kiln, EAAWork::WaitingForGoods, 6.0);
				Scene.View.Recipes = { TEXT("charcoal") };
				Fire(Scene, 410.0, 300.0, 700.0, 0.0, 6.4, 0.0);
				Scene.View.Missing = { { TEXT("timber"), 76.0 } };
				Stock(World, Scene, { { TEXT("timber"), 24.0 }, { TEXT("charcoal"), 146.0 } });
				return Scene;
			} },
			{ TEXT("KilnNoFuel"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Kiln, EAAWork::NoFuel, -9.0);
				Scene.View.Recipes = { TEXT("quicklime") };
				Fire(Scene, 210.0, 900.0, 1200.0, 0.0, 3.6, 0.0);
				Stock(World, Scene, { { TEXT("limestone"), 400.0 } });
				return Scene;
			} },
			{ TEXT("Stove"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Stove, EAAWork::Working, 21.0);
				Fire(Scene, 0.0, 0.0, 0.0, 1.44, 10.0, 0.0);
				Stock(World, Scene, Evening());
				return Scene;
			} },
			{ TEXT("StoveNoFuel"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Stove, EAAWork::NoFuel, 6.0);
				Fire(Scene, 0.0, 0.0, 0.0, 0.0, 0.4, 0.0);
				Stock(World, Scene, { { TEXT("clay"), 100.0 } });
				return Scene;
			} },
			{ TEXT("StoveOff"), [](const UWorld& World)
			{
				FMachineScene Scene = Machine(World, EAAPieceType::Stove, EAAWork::Off, -2.0);
				Fire(Scene, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
				Stock(World, Scene, Evening());
				return Scene;
			} },
		};
		return All;
	}

	const TArray<FString>& Stores()
	{
		static const TArray<FString> All = { TEXT("Store"), TEXT("StoreEmpty"), TEXT("StoreFull") };
		return All;
	}

	const TArray<FString>& Rooms()
	{
		static const TArray<FString> All = { TEXT("Room"), TEXT("RoomCold"), TEXT("RoomHall"), TEXT("RoomVent"), TEXT("Outdoors"), TEXT("OutdoorsOpen"), TEXT("OutdoorsOpenFar"), TEXT("UnderRoof"), TEXT("UnderRoofOpen"), TEXT("UnderRoofAhead") };
		return All;
	}
}

const TArray<FString>& AAShowView::Names()
{
	static const TArray<FString> All = []()
	{
		TArray<FString> Result;
		for (const TPair<FString, AAShowViewParts::FMachineMaker>& Machine : AAShowViewParts::Machines())
		{
			Result.Add(Machine.Key);
		}
		Result.Append(AAShowViewParts::Stores());
		Result.Append(AAShowViewParts::Rooms());
		Result.Append({ TEXT("Fast"), TEXT("FastSlow"), TEXT("FastStopped"), TEXT("FastHot"), TEXT("Keys") });
		return Result;
	}();
	return All;
}

bool AAShowView::MakeMachine(const UWorld& World, const FString& Name, AAPanels::FMachineScene& Out)
{
	for (const TPair<FString, AAShowViewParts::FMachineMaker>& Machine : AAShowViewParts::Machines())
	{
		if (Machine.Key == Name)
		{
			Out = Machine.Value(World);
			return true;
		}
	}
	return false;
}

bool AAShowView::MakeStore(const UWorld& World, const FString& Name, AAPanels::FStoreScene& Out)
{
	if (!AAShowViewParts::Stores().Contains(Name))
	{
		return false;
	}
	Out = AAPanels::FStoreScene();
	Out.Name = AABuild::DisplayName(EAAPieceType::Store);
	if (Name == TEXT("StoreEmpty"))
	{
		return true;
	}
	Out.Goods = AAShowViewParts::Evening();
	Out.bSledge = true;
	for (const TCHAR* User : { TEXT("Bloomery"), TEXT("KilnWaits"), TEXT("Press"), TEXT("PressCold"), TEXT("Stove") })
	{
		AAPanels::FMachineScene Machine;
		MakeMachine(World, User, Machine);
		Out.Users.Add({ Machine.Name, Machine.View });
	}
	if (Name == TEXT("StoreFull"))
	{
		// Everything there is, in quantities that take room, and more machines than there are lines.
		Out.Goods = FAAGoods();
		for (const FName Item : AAGoods::AllItems())
		{
			Out.Goods.Add(Item, AAGoods::IsPieces(Item) ? 12345.0 : 1234567.0);
		}
		for (int32 More = 2; More < 12; ++More)
		{
			AAPanels::FMachineScene Machine;
			MakeMachine(World, TEXT("AssemblerWaits"), Machine);
			Out.Users.Add({ FText::Format(FText::FromString(TEXT("{0} {1}")), Machine.Name, FText::AsNumber(More)), Machine.View });
		}
	}
	Out.NoUse = AAPanels::NoUseOf(World, Out.Goods);
	return true;
}

bool AAShowView::MakeRoom(const FString& Name, const FIntVector& Cell, FAARoomView& Out)
{
	auto Set = [&Out](FAARoomView::EKind Kind, double Celsius, double Air = 0.0, double Machines = 0.0, double Walls = 0.0, double Floor = 0.0, double Openings = 0.0, int32 Count = 0, int32 Open = 0)
	{
		Out = FAARoomView();
		Out.Kind = Kind;
		Out.Celsius = Celsius;
		Out.AirCubicMetres = Air;
		Out.FromMachines = Machines;
		Out.ThroughWalls = Walls;
		Out.ThroughFloor = Floor;
		Out.ThroughOpenings = Openings;
		Out.Openings = Count;
		Out.OpeningsOpen = Open;
		return true;
	};
	if (Name == TEXT("Room"))
	{
		return Set(FAARoomView::EKind::Room, 21.4, 128.0, 12.4, -6.1, -1.2, -3.0, 2, 1);
	}
	if (Name == TEXT("RoomCold"))
	{
		return Set(FAARoomView::EKind::Room, -12.6, 64.0, 0.0, -0.8, 0.3);
	}
	if (Name == TEXT("RoomHall"))
	{
		return Set(FAARoomView::EKind::Room, 38.0, 12288.0, 1240.0, -212.0, -38.5, -986.0, 14, 11);
	}
	if (Name == TEXT("RoomVent"))
	{
		// Only the vent in the roof is open.
		Set(FAARoomView::EKind::Room, 71.0, 256.0, 52.0, -43.6, -8.4, 0.0, 3, 1);
		Out.bNoDraught = true;
		return true;
	}
	if (Name == TEXT("Outdoors"))
	{
		return Set(FAARoomView::EKind::Outdoors, -37.2);
	}
	if (Name == TEXT("OutdoorsOpen"))
	{
		// The workshop's door was left open.
		Set(FAARoomView::EKind::Outdoors, -15.4);
		Out.OpenRoom = { 0, 47.1, 0.9, 12.2 };
		return true;
	}
	if (Name == TEXT("OutdoorsOpenFar"))
	{
		// Several, and the longest the line can get.
		Set(FAARoomView::EKind::Outdoors, -20.0);
		Out.OpenRoom = { 0, 143.5, 1.7, 188.0 };
		Out.OtherOpenRooms = 11;
		return true;
	}
	if (Name == TEXT("UnderRoofAhead"))
	{
		// The gap straight ahead, two and a half metres away.
		Set(FAARoomView::EKind::UnderRoof, -11.0);
		Out.WayOut = { Cell, Cell + FIntVector(1, 0, 0), Cell + FIntVector(2, 0, 0), Cell + FIntVector(3, 0, 0) };
		Out.Gap = FVector(Cell) + FVector(3.0, 0.5, 0.5);
		return true;
	}
	if (Name == TEXT("UnderRoof") || Name == TEXT("UnderRoofOpen"))
	{
		// Three cells ahead, two to the right, and out between the last two.
		Set(FAARoomView::EKind::UnderRoof, -11.0);
		for (const FIntVector& Step : { FIntVector(0, 0, 0), FIntVector(1, 0, 0), FIntVector(2, 0, 0), FIntVector(3, 0, 0), FIntVector(3, 1, 0), FIntVector(3, 2, 0), FIntVector(3, 3, 0) })
		{
			Out.WayOut.Add(Cell + Step);
		}
		Out.Gap = FVector(Cell) + FVector(3.5, 3.0, 0.5);
		if (Name == TEXT("UnderRoofOpen"))
		{
			Out.OpenRoom = { 0, 21.0, 0.6, 6.0 };
			Out.OtherOpenRooms = 1;
		}
		return true;
	}
	return false;
}

bool AAShowView::Show(AAAPlayerController& Player, const FString& Name)
{
	const UWorld* World = Player.GetWorld();
	if (World == nullptr)
	{
		return false;
	}
	AAPanels::FMachineScene Machine;
	if (MakeMachine(*World, Name, Machine))
	{
		Player.GetWindows().Open(AAPanels::MakeWindow(Machine));
		return true;
	}
	AAPanels::FStoreScene Store;
	if (MakeStore(*World, Name, Store))
	{
		Player.GetWindows().Open(AAPanels::MakeWindow(Store));
		return true;
	}
	FAARoomView Room;
	if (MakeRoom(Name, AABuild::WorldToCell(Player.GetPawn() ? Player.GetPawn()->GetActorLocation() : FVector::ZeroVector), Room))
	{
		AAPanels::RoomWatchOf(Player).Pretend(Room);
		return true;
	}
	if (Name == TEXT("Keys"))
	{
		Player.GetWindows().Open(AAPanels::MakeKeyList());
		return true;
	}
	AAAHUD* Hud = Cast<AAAHUD>(Player.GetHUD());
	if (Hud == nullptr || !Name.StartsWith(TEXT("Fast")))
	{
		return false;
	}
	if (Name == TEXT("Fast") || Name == TEXT("FastSlow"))
	{
		Hud->PretendFast(8.0, Name == TEXT("Fast") ? 8.0 : 6.1, FText::GetEmpty());
		return true;
	}
	if (Name == TEXT("FastStopped") && MakeMachine(*World, TEXT("PressCold"), Machine))
	{
		// As UAAFastTimeComponent says it.
		Hud->PretendFast(1.0, 1.0, FText::Format(NSLOCTEXT("AboveAmbient", "Fast_Stopped", "{0}: {1}"), Machine.Name, AAPanels::WorkLine(Machine.View)));
		return true;
	}
	if (Name == TEXT("FastHot") && MakeMachine(*World, TEXT("Press"), Machine))
	{
		// A press too near to the bloomery, and time has let go.
		Machine.View.FeltCelsius = 72.2;
		Machine.View.Speed = (Machine.View.StopHotCelsius - Machine.View.FeltCelsius) / (Machine.View.StopHotCelsius - Machine.View.SlowHotCelsius);
		Hud->PretendFast(1.0, 1.0, FAARunWatch::SlowText(Machine.Name, Machine.View));
		return true;
	}
	return false;
}

void AAShowView::ApplySwitch(AAAPlayerController* Player)
{
	FString Name;
	if (Player && FParse::Value(FCommandLine::Get(), TEXT("AAShowView="), Name) && !Show(*Player, Name))
	{
		UE_LOG(LogAboveAmbient, Warning, TEXT("AAScenario: no view named %s for -AAShowView; there are %s"), *Name, *FString::Join(Names(), TEXT(", ")));
	}
}
