#include "AAPanels.h"

#include "AAEconomySubsystem.h"
#include "AAHudPainter.h"
#include "AATimeOfDaySubsystem.h"

namespace AAPanelWords
{
	FText Number(double Value, int32 Digits)
	{
		FNumberFormattingOptions Format;
		Format.UseGrouping = true;
		Format.MinimumFractionalDigits = Digits;
		Format.MaximumFractionalDigits = Digits;
		const double Step = FMath::Pow(10.0, Digits);
		double Rounded = FMath::RoundHalfFromZero(Value * Step) / Step;
		if (Rounded == 0.0)
		{
			Rounded = 0.0;  // no "-0"
		}
		return FText::AsNumber(Rounded, &Format);
	}

	FText DegreesOf(double Celsius, int32 Digits)
	{
		return FText::Format(NSLOCTEXT("AboveAmbient", "Panel_Degrees", "{0} °C"), Number(Celsius, Digits));
	}

	/** Real heat values, MJ/kg (spec 004, A5). Only how they compare matters here. */
	double MegajoulesOf(FName Fuel)
	{
		static const FName Charcoal(TEXT("charcoal"));
		static const FName Coal(TEXT("coal"));
		return Fuel == Charcoal ? 30.0 : Fuel == Coal ? 25.0 : 15.0;
	}

	/** "No charcoal.", "No timber, charcoal or coal." */
	FText NoFuelLine(EAAPieceType Type)
	{
		const TArray<FName>& Fuels = AAPanels::FuelsOf(Type);
		if (Fuels.Num() == 3)
		{
			return FText::Format(NSLOCTEXT("AboveAmbient", "Work_NoFuelOfThree", "No {0}, {1} or {2}."), AAGoods::ItemName(Fuels[0]), AAGoods::ItemName(Fuels[1]), AAGoods::ItemName(Fuels[2]));
		}
		return Fuels.Num() == 1
			? FText::Format(NSLOCTEXT("AboveAmbient", "Work_NoFuelOfOne", "No {0}."), AAGoods::ItemName(Fuels[0]))
			: NSLOCTEXT("AboveAmbient", "Work_NoFuel", "No fuel.");
	}
}

FText AAPanels::Degrees(double Celsius)
{
	return AAPanelWords::DegreesOf(Celsius, 0);
}

FText AAPanels::DegreesShortOf(double Celsius, double Limit)
{
	if (FMath::RoundHalfFromZero(Celsius) != FMath::RoundHalfFromZero(Limit) || Celsius == Limit)
	{
		return Degrees(Celsius);
	}
	// One digit, and never the limit itself: -19.97 has not reached -20.
	const double Tenth = FMath::RoundHalfFromZero(Celsius * 10.0) / 10.0;
	const bool bBelow = Celsius < Limit;
	const double Nearest = (bBelow ? FMath::CeilToDouble(Limit * 10.0) - 1.0 : FMath::FloorToDouble(Limit * 10.0) + 1.0) / 10.0;
	return AAPanelWords::DegreesOf(bBelow ? FMath::Min(Tenth, Nearest) : FMath::Max(Tenth, Nearest), 1);
}

FText AAPanels::Percent(double Share)
{
	const double Clamped = FMath::IsFinite(Share) ? FMath::Clamp(Share, 0.0, 1.0) : 0.0;
	int32 Whole = FMath::FloorToInt32(Clamped * 100.0 + 1.0e-6);
	if (Whole == 0 && Clamped > 0.0)
	{
		Whole = 1;
	}
	return FText::Format(NSLOCTEXT("AboveAmbient", "Panel_Percent", "{0} %"), FText::AsNumber(Whole));
}

FText AAPanels::Duration(double Seconds)
{
	const double Whole = FMath::Clamp(FMath::IsFinite(Seconds) ? FMath::CeilToDouble(Seconds - 1.0e-6) : 0.0, 0.0, 3.6e6);
	const int32 Total = static_cast<int32>(Whole);
	if (Total >= 3600)
	{
		return FText::Format(NSLOCTEXT("AboveAmbient", "Panel_HoursMinutes", "{0} h {1} min"), FText::AsNumber(Total / 3600), FText::FromString(FString::Printf(TEXT("%02d"), Total / 60 % 60)));
	}
	return FText::FromString(FString::Printf(TEXT("%d:%02d"), Total / 60, Total % 60));
}

FText AAPanels::Kilowatts(double Kilowatts, bool bSigned)
{
	const int32 Digits = FMath::Abs(Kilowatts) < 9.95 ? 1 : 0;
	const FText Number = AAPanelWords::Number(Kilowatts, Digits);
	const bool bPlus = bSigned && FMath::RoundHalfFromZero(Kilowatts * 10.0) > 0.0;
	return FText::Format(bPlus ? NSLOCTEXT("AboveAmbient", "Panel_KilowattsPlus", "+{0} kW") : NSLOCTEXT("AboveAmbient", "Panel_Kilowatts", "{0} kW"), Number);
}

FText AAPanels::ClockText(double Hours)
{
	const double Wrapped = Hours - 24.0 * FMath::FloorToDouble(Hours / 24.0);
	const int32 Minutes = FMath::Clamp(FMath::FloorToInt32(Wrapped * 60.0 + 1.0e-6), 0, 24 * 60 - 1);
	return FText::FromString(FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60));
}

AAPanels::EHeldBack AAPanels::HeldBack(const FAAMachineView& View)
{
	if (!View.bHasLimits || View.Work != EAAWork::Working || View.Speed >= 0.995)
	{
		return EHeldBack::No;
	}
	// By the side of the full-speed band it is on, and not by its edges: speed and temperature may be a step apart.
	return View.FeltCelsius < (View.SlowColdCelsius + View.SlowHotCelsius) * 0.5 ? EHeldBack::Cold : EHeldBack::Heat;
}

FText AAPanels::WorkLine(const FAAMachineView& View)
{
	switch (View.Work)
	{
	case EAAWork::Working:
		switch (HeldBack(View))
		{
		case EHeldBack::Cold:
			return FText::Format(NSLOCTEXT("AboveAmbient", "Work_SlowCold", "Too cold: {0}. Stops at {1}."), DegreesShortOf(View.FeltCelsius, View.StopColdCelsius), Degrees(View.StopColdCelsius));
		case EHeldBack::Heat:
			return FText::Format(NSLOCTEXT("AboveAmbient", "Work_SlowHot", "Too hot: {0}. Stops at {1}."), DegreesShortOf(View.FeltCelsius, View.StopHotCelsius), Degrees(View.StopHotCelsius));
		default:
			break;
		}
		if (View.Type == EAAPieceType::Stove)
		{
			return View.FireKilowatts > 0.0
				? FText::Format(NSLOCTEXT("AboveAmbient", "Work_StoveKilowatts", "Burns at {0}."), Kilowatts(View.FireKilowatts))
				: NSLOCTEXT("AboveAmbient", "Work_Stove", "Burns.");
		}
		return View.Speed >= 0.995
			? NSLOCTEXT("AboveAmbient", "Work_Full", "Works at full speed.")
			: FText::Format(NSLOCTEXT("AboveAmbient", "Work_Part", "Works at {0} of its speed."), Percent(View.Speed));

	case EAAWork::WaitingForGoods:
		return View.Missing.IsEmpty()
			? NSLOCTEXT("AboveAmbient", "Work_NoGoods", "Waits for goods.")
			: FText::Format(NSLOCTEXT("AboveAmbient", "Work_Goods", "Waits for {0}."), View.Missing.ToText());

	case EAAWork::NoFuel:
		return AAPanelWords::NoFuelLine(View.Type);

	case EAAWork::HeatingUp:
		// After a hotter recipe the hearth has to cool first.
		return View.WindowHighCelsius > View.WindowLowCelsius && View.HearthCelsius > View.WindowHighCelsius
			? FText::Format(NSLOCTEXT("AboveAmbient", "Work_Cooling", "Cools down: {0}. Works below {1}."), Degrees(View.HearthCelsius), Degrees(View.WindowHighCelsius))
			: FText::Format(NSLOCTEXT("AboveAmbient", "Work_Heating", "Heats up: {0} of {1}."), DegreesShortOf(View.HearthCelsius, View.WindowLowCelsius), Degrees(View.WindowLowCelsius));

	case EAAWork::TooCold:
		return FText::Format(NSLOCTEXT("AboveAmbient", "Work_StoppedCold", "Stopped by the cold at {0}. Runs again at {1}."), DegreesShortOf(View.FeltCelsius, View.RestartColdCelsius), Degrees(View.RestartColdCelsius));

	case EAAWork::TooHot:
		return FText::Format(NSLOCTEXT("AboveAmbient", "Work_StoppedHot", "Stopped by the heat at {0}. Runs again at {1}."), DegreesShortOf(View.FeltCelsius, View.RestartHotCelsius), Degrees(View.RestartHotCelsius));

	case EAAWork::NoStore:
		return FText::Format(NSLOCTEXT("AboveAmbient", "Work_NoStore", "No store within {0} m."), FText::AsNumber(FMath::RoundToInt32(UAAEconomySubsystem::StoreReachMetres)));

	case EAAWork::NoRecipe:
		return View.Type == EAAPieceType::Stove
			? NSLOCTEXT("AboveAmbient", "Work_StoveOut", "Not burning.")  // it makes nothing but heat
			: NSLOCTEXT("AboveAmbient", "Work_NoRecipe", "Nothing chosen to make.");

	case EAAWork::Off:
	default:
		return NSLOCTEXT("AboveAmbient", "Work_Off", "Switched off.");
	}
}

FLinearColor AAPanels::WorkColor(const FAAMachineView& View)
{
	switch (View.Work)
	{
	case EAAWork::Working:
	{
		const EHeldBack Held = HeldBack(View);
		return Held == EHeldBack::Cold ? FAAHudPainter::Cold() : Held == EHeldBack::Heat ? FAAHudPainter::Hot() : FAAHudPainter::Good();
	}
	case EAAWork::TooCold: return FAAHudPainter::Cold();
	case EAAWork::TooHot: return FAAHudPainter::Hot();
	case EAAWork::Off: return FAAHudPainter::Dim();
	default: return FAAHudPainter::Accent();  // it waits for something
	}
}

FText AAPanels::Purpose(EAAPieceType Type)
{
	switch (Type)
	{
	case EAAPieceType::Stove: return NSLOCTEXT("AboveAmbient", "Purpose_Stove", "Burns fuel and warms the air");
	case EAAPieceType::Kiln: return NSLOCTEXT("AboveAmbient", "Purpose_Kiln", "Fires clay, limestone, timber and copper");
	case EAAPieceType::Bloomery: return NSLOCTEXT("AboveAmbient", "Purpose_Bloomery", "Makes iron from crushed ore and charcoal");
	case EAAPieceType::Crusher: return NSLOCTEXT("AboveAmbient", "Purpose_Crusher", "Breaks ore into small pieces");
	case EAAPieceType::Press: return NSLOCTEXT("AboveAmbient", "Purpose_Press", "Presses iron and draws copper wire");
	case EAAPieceType::Assembler: return NSLOCTEXT("AboveAmbient", "Purpose_Assembler", "Puts parts together");
	case EAAPieceType::Store: return NSLOCTEXT("AboveAmbient", "Purpose_Store", "Holds goods of any kind");
	default: return FText::GetEmpty();
	}
}

const TArray<FName>& AAPanels::FuelsOf(EAAPieceType Type)
{
	static const TArray<FName> None;
	static const TArray<FName> Any = { TEXT("timber"), TEXT("charcoal"), TEXT("coal") };
	static const TArray<FName> CharcoalOnly = { TEXT("charcoal") };
	return Type == EAAPieceType::Stove || Type == EAAPieceType::Kiln ? Any : Type == EAAPieceType::Bloomery ? CharcoalOnly : None;
}

const TArray<FName>& AAPanels::OwnHabit(EAAPieceType Type)
{
	static const TArray<FName> None;
	static const TArray<FName> Bloomery = { TEXT("iron_bloom") };
	static const TArray<FName> Crusher = { TEXT("crushed_ore") };
	static const TArray<FName> Press = { TEXT("iron_plate_and_rod"), TEXT("wrought_iron"), TEXT("copper_wire") };
	static const TArray<FName> Assembler = { TEXT("frame"), TEXT("coil") };
	switch (Type)
	{
	case EAAPieceType::Bloomery: return Bloomery;
	case EAAPieceType::Crusher: return Crusher;
	case EAAPieceType::Press: return Press;
	case EAAPieceType::Assembler: return Assembler;
	default: return None;
	}
}

AAPanels::FFuelUse AAPanels::FuelUseOf(const FAAMachineView& View, const TArray<FAARecipeView>& Recipes)
{
	FFuelUse Use;
	Use.Burns = FuelsOf(View.Type);
	if (Use.Burns.Num() == 0)
	{
		return Use;
	}
	if (View.FuelKgPerMinute > 0.0)
	{
		// The kilograms are of what burns now: its first choice of what the store has.
		const FName* Burning = Use.Burns.FindByPredicate([&View](FName Fuel) { return View.Fuel.Count(Fuel) > 0.0; });
		Use.FireMegajoules = View.FuelKgPerMinute * AAPanelWords::MegajoulesOf(Burning ? *Burning : Use.Burns[0]);
	}
	const FAARecipeView* Recipe = View.Work == EAAWork::Working && !View.Recipe.IsNone()
		? Recipes.FindByPredicate([&View](const FAARecipeView& Candidate) { return Candidate.Id == View.Recipe; }) : nullptr;
	if (Recipe && Recipe->BatchSeconds > 0.0)
	{
		for (const FAAGoodsLine& Line : Recipe->In.Lines)
		{
			if (Use.Burns.Contains(Line.Item))
			{
				Use.Takes = Line.Item;
				Use.TakesKg = Line.Quantity * 60.0 / Recipe->BatchSeconds * FMath::Clamp(View.Speed, 0.0, 1.0);
			}
		}
	}
	return Use;
}

double AAPanels::FuelLastsMinutes(const FAAGoods& Store, TArrayView<const FFuelUse> Users, int32 Which)
{
	if (!Users.IsValidIndex(Which) || Users[Which].IsNothing())
	{
		return -1.0;
	}
	constexpr double None = 1.0e-9;
	FAAGoods Left = Store;
	auto Has = [&Left](FName Fuel) { return Left.Count(Fuel) > None; };
	auto FirstOf = [&Has](const FFuelUse& Use) { const FName* Fuel = Use.Burns.FindByPredicate(Has); return Fuel ? *Fuel : FName(); };

	// From one fuel running out to the next. In each stretch every fire burns its first choice of what is left.
	double Minutes = 0.0;
	for (int32 Stretch = 0; Stretch < 16; ++Stretch)
	{
		const FFuelUse& Asked = Users[Which];
		if ((Asked.FireMegajoules > 0.0 && FirstOf(Asked).IsNone()) || (Asked.TakesKg > 0.0 && !Has(Asked.Takes)))
		{
			break;
		}
		TMap<FName, double> KgPerMinute;
		for (const FFuelUse& Use : Users)
		{
			const FName Burning = FirstOf(Use);
			if (Use.FireMegajoules > 0.0 && !Burning.IsNone())
			{
				KgPerMinute.FindOrAdd(Burning) += Use.FireMegajoules / AAPanelWords::MegajoulesOf(Burning);
			}
			if (Use.TakesKg > 0.0 && Has(Use.Takes))
			{
				KgPerMinute.FindOrAdd(Use.Takes) += Use.TakesKg;
			}
		}
		double Next = TNumericLimits<double>::Max();
		FName Empties;
		for (const TPair<FName, double>& Rate : KgPerMinute)
		{
			const double Until = Left.Count(Rate.Key) / Rate.Value;
			if (Until < Next)
			{
				Next = Until;
				Empties = Rate.Key;
			}
		}
		for (const TPair<FName, double>& Rate : KgPerMinute)
		{
			Left.Add(Rate.Key, Rate.Key == Empties ? -Left.Count(Rate.Key) : -Rate.Value * Next);
		}
		Minutes += Next;
	}
	return Minutes;
}

FText AAPanels::LastsText(double Minutes, double NowHours, int32 Fires)
{
	if (Minutes < 0.0 || !FMath::IsFinite(Minutes))
	{
		return FText::GetEmpty();
	}
	const FText Fuel = Fires > 1
		? FText::Format(NSLOCTEXT("AboveAmbient", "Fuel_ForFires", "Fuel for all {0} fires"), FText::AsNumber(Fires))
		: NSLOCTEXT("AboveAmbient", "Fuel_ForOne", "Fuel");
	const double ClockHours = Minutes * UAATimeOfDaySubsystem::ClockSecondsPerSimSecond() / 60.0;
	if (ClockHours >= 24.0)
	{
		return FText::Format(NSLOCTEXT("AboveAmbient", "Fuel_LastsDays", "{0} lasts {1} days."), Fuel, AAPanelWords::Number(FMath::FloorToDouble(ClockHours / 24.0 * 10.0) / 10.0, 1));
	}
	const int32 Whole = FMath::FloorToInt32(Minutes + 1.0e-6);
	return Whole >= 1
		? FText::Format(NSLOCTEXT("AboveAmbient", "Fuel_Lasts", "{0} lasts {1} min, until {2}."), Fuel, FText::AsNumber(Whole), ClockText(NowHours + ClockHours))
		: FText::Format(NSLOCTEXT("AboveAmbient", "Fuel_LastsSeconds", "{0} lasts less than a minute, until {1}."), Fuel, ClockText(NowHours + ClockHours));
}
