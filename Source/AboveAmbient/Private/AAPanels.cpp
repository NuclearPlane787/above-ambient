#include "AAPanels.h"

#include "AAEconomySubsystem.h"
#include "AAHeatBridgeSubsystem.h"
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

	/** "Charcoal", to begin a sentence with. */
	FText Capital(const FText& Word)
	{
		const FString Text = Word.ToString();
		return FText::FromString(Text.Left(1).ToUpper() + Text.Mid(1));
	}

	/** "No charcoal.", "No timber or charcoal.", "No timber, charcoal or coal." */
	FText NoFuelLine(const TArray<FName>& Fuels)
	{
		switch (Fuels.Num())
		{
		case 1: return FText::Format(NSLOCTEXT("AboveAmbient", "Work_NoFuelOfOne", "No {0}."), AAGoods::ItemName(Fuels[0]));
		case 2: return FText::Format(NSLOCTEXT("AboveAmbient", "Work_NoFuelOfTwo", "No {0} or {1}."), AAGoods::ItemName(Fuels[0]), AAGoods::ItemName(Fuels[1]));
		case 3: return FText::Format(NSLOCTEXT("AboveAmbient", "Work_NoFuelOfThree", "No {0}, {1} or {2}."), AAGoods::ItemName(Fuels[0]), AAGoods::ItemName(Fuels[1]), AAGoods::ItemName(Fuels[2]));
		default: return NSLOCTEXT("AboveAmbient", "Work_NoFuel", "No fuel.");
		}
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

double AAPanels::ClockHours(double SimSeconds)
{
	return SimSeconds * UAATimeOfDaySubsystem::ClockSecondsPerSimSecond() / 3600.0;
}

double AAPanels::PerClockHour(double PerSimMinute)
{
	return PerSimMinute / ClockHours(60.0);
}

FText AAPanels::ClockSpan(double Hours)
{
	const double Minutes = FMath::Clamp(FMath::IsFinite(Hours) ? FMath::RoundHalfFromZero(Hours * 60.0) : 0.0, 1.0, 1.0e8);
	const int32 Whole = static_cast<int32>(Minutes);
	if (Whole >= 24 * 60)
	{
		return FText::Format(NSLOCTEXT("AboveAmbient", "Span_Days", "{0} days"), AAPanelWords::Number(FMath::FloorToDouble(Minutes / 144.0) / 10.0, 1));
	}
	if (Whole < 60)
	{
		return FText::Format(NSLOCTEXT("AboveAmbient", "Span_Minutes", "{0} min"), FText::AsNumber(Whole));
	}
	// From ten hours up the minutes say nothing more.
	const int32 Rest = Whole % 60;
	return Whole >= 600 || Rest == 0
		? FText::Format(NSLOCTEXT("AboveAmbient", "Span_Hours", "{0} h"), FText::AsNumber(FMath::RoundToInt32(Whole / 60.0)))
		: FText::Format(NSLOCTEXT("AboveAmbient", "Span_HoursMinutes", "{0} h {1} min"), FText::AsNumber(Whole / 60), FText::AsNumber(Rest));
}

namespace AAPanelWords
{
	/** Full speed is what Percent writes as 100 %: "Works at full speed." beside "99 %" would be two answers. */
	bool IsFull(double Speed)
	{
		return Speed * 100.0 + 1.0e-6 >= 100.0;
	}
}

AAPanels::EHeldBack AAPanels::HeldBack(const FAAMachineView& View)
{
	if (!View.bHasLimits || View.Work != EAAWork::Working || AAPanelWords::IsFull(View.Speed))
	{
		return EHeldBack::No;
	}
	// By the side of the full-speed band it is on, and not by its edges: speed and temperature may be a step apart.
	return View.FeltCelsius < (View.SlowColdCelsius + View.SlowHotCelsius) * 0.5 ? EHeldBack::Cold : EHeldBack::Heat;
}

FText AAPanels::FeltText(const FAAMachineView& View)
{
	if (View.bHasLimits)
	{
		const bool bStopped = View.Work == EAAWork::TooCold || View.Work == EAAWork::TooHot;
		const double Again = View.Work == EAAWork::TooCold ? View.RestartColdCelsius : View.RestartHotCelsius;
		for (const double Limit : { View.StopColdCelsius, View.SlowColdCelsius, View.SlowHotCelsius, View.StopHotCelsius, bStopped ? Again : View.StopColdCelsius })
		{
			if (FMath::RoundHalfFromZero(View.FeltCelsius) == FMath::RoundHalfFromZero(Limit))
			{
				return DegreesShortOf(View.FeltCelsius, Limit);
			}
		}
	}
	return Degrees(View.FeltCelsius);
}

FText AAPanels::WorkLine(const FAAMachineView& View)
{
	switch (View.Work)
	{
	case EAAWork::Working:
		switch (HeldBack(View))
		{
		case EHeldBack::Cold:
			return FText::Format(NSLOCTEXT("AboveAmbient", "Work_SlowCold", "Too cold: {0}. Stops at {1}."), FeltText(View), Degrees(View.StopColdCelsius));
		case EHeldBack::Heat:
			return FText::Format(NSLOCTEXT("AboveAmbient", "Work_SlowHot", "Too hot: {0}. Stops at {1}."), FeltText(View), Degrees(View.StopHotCelsius));
		default:
			break;
		}
		if (View.Type == EAAPieceType::Stove)
		{
			return View.FireKilowatts > 0.0
				? FText::Format(NSLOCTEXT("AboveAmbient", "Work_StoveKilowatts", "Burns at {0}."), Kilowatts(View.FireKilowatts))
				: NSLOCTEXT("AboveAmbient", "Work_Stove", "Burns.");
		}
		return AAPanelWords::IsFull(View.Speed)
			? NSLOCTEXT("AboveAmbient", "Work_Full", "Works at full speed.")
			: FText::Format(NSLOCTEXT("AboveAmbient", "Work_Part", "Works at {0} of its speed."), Percent(View.Speed));

	case EAAWork::WaitingForGoods:
	{
		// Of several recipes the first one's goods are named; those of another would do as well.
		const FText Line = View.Missing.IsEmpty() ? NSLOCTEXT("AboveAmbient", "Work_NoGoods", "Waits for goods.")
			: FText::Format(View.Recipes.Num() > 1 ? NSLOCTEXT("AboveAmbient", "Work_GoodsOrOther", "Waits for {0}, or other goods.")
			: NSLOCTEXT("AboveAmbient", "Work_Goods", "Waits for {0}."), View.Missing.ToText());
		// Nothing burns meanwhile, whatever lies in the store. Said here: this line is all that a store's window and the message
		// at the end of fast time have of it.
		return FuelsOf(View.Type).Num() > 0 ? FText::Format(NSLOCTEXT("AboveAmbient", "Work_FireOut", "{0} Its fire is out."), Line) : Line;
	}

	case EAAWork::NoFuel:
		return AAPanelWords::NoFuelLine(View.WouldBurn);

	case EAAWork::HeatingUp:
		// After a hotter recipe the hearth has to cool first.
		return View.WindowHighCelsius > View.WindowLowCelsius && View.HearthCelsius > View.WindowHighCelsius
			? FText::Format(NSLOCTEXT("AboveAmbient", "Work_Cooling", "Cools down: {0}. Works below {1}."), Degrees(View.HearthCelsius), Degrees(View.WindowHighCelsius))
			: FText::Format(NSLOCTEXT("AboveAmbient", "Work_Heating", "Heats up: {0} of {1}."), DegreesShortOf(View.HearthCelsius, View.WindowLowCelsius), Degrees(View.WindowLowCelsius));

	case EAAWork::TooCold:
		return FText::Format(NSLOCTEXT("AboveAmbient", "Work_StoppedCold", "Stopped by the cold at {0}. Runs again at {1}."), FeltText(View), Degrees(View.RestartColdCelsius));

	case EAAWork::TooHot:
		return FText::Format(NSLOCTEXT("AboveAmbient", "Work_StoppedHot", "Stopped by the heat at {0}. Runs again at {1}."), FeltText(View), Degrees(View.RestartHotCelsius));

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

TArray<FText> AAPanels::KindLines(EAAPieceType Type, const TArray<FAARecipeView>& Recipes, const FAAFireView& Fire, const FAALimitsView& Limits, double OutdoorCelsius)
{
	TArray<FText> Lines;
	if (!AABuild::IsMachine(Type))
	{
		return Lines;
	}
	// From the least to the most of its recipes.
	const bool bFire = Fire.Fuels.Num() > 0;
	const bool bHearth = bFire && Fire.HearthKilojoulesPerKelvin > 0.0;
	FDoubleInterval Heat;
	FDoubleInterval Minutes;
	if (bFire && !bHearth)
	{
		Heat.Include(AAFuel::KilowattsGiven(Fire, Type, nullptr, OutdoorCelsius));
	}
	for (const FAARecipeView& Recipe : Recipes)
	{
		Heat.Include(bFire ? AAFuel::KilowattsGiven(Fire, Type, &Recipe, OutdoorCelsius) : Recipe.HeatKilowatts);
		const double Seconds = bHearth ? AAFuel::SecondsToHeat(Fire, Recipe.LowCelsius, OutdoorCelsius, OutdoorCelsius) : 0.0;
		if (Seconds > 0.0)
		{
			Minutes.Include(ClockHours(Seconds) * 60.0);
		}
	}
	// "8" for 8.1, but "1.5".
	auto Short = [](double Value) { return AAPanelWords::Number(Value, Value >= 3.0 || FMath::IsNearlyEqual(Value, FMath::RoundToDouble(Value), 0.05) ? 0 : 1); };
	if (Heat.IsValid())
	{
		const FText Least = Short(Heat.Min);
		const FText Most = Short(Heat.Max);
		Lines.Add(Least.EqualTo(Most) ? FText::Format(NSLOCTEXT("AboveAmbient", "Kind_Heat", "gives {0} kW of heat"), Most)
			: FText::Format(NSLOCTEXT("AboveAmbient", "Kind_HeatFromTo", "gives {0} to {1} kW of heat"), Least, Most));
	}
	if (Minutes.IsValid())
	{
		const FText Soonest = ClockSpan(Minutes.Min / 60.0);
		const FText Latest = ClockSpan(Minutes.Max / 60.0);
		Lines.Add(Soonest.EqualTo(Latest) ? FText::Format(NSLOCTEXT("AboveAmbient", "Kind_Hot", "hot after {0}"), Latest)
			: FText::Format(NSLOCTEXT("AboveAmbient", "Kind_HotFromTo", "hot after {0} to {1}"), Minutes.Max < 59.5 ? AAPanelWords::Number(FMath::Max(1.0, Minutes.Min), 0) : Soonest, Latest));
	}
	auto Bare = [](double Celsius) { return AAPanelWords::Number(Celsius, 0); };
	Lines.Add(Limits.bAny
		? FText::Format(NSLOCTEXT("AboveAmbient", "Kind_Limits", "full speed from {0} to {1} °C, stops at {2} and {3} °C"),
			Bare(Limits.SlowColdCelsius), Bare(Limits.SlowHotCelsius), Bare(Limits.StopColdCelsius), Bare(Limits.StopHotCelsius))
		: NSLOCTEXT("AboveAmbient", "Kind_NoLimits", "works at any temperature"));
	return Lines;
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
	return UAAHeatBridgeSubsystem::GetFirstRecipes(Type);
}

FText AAPanels::LastsText(const AAFuel::FForecast& Forecast, double NowHours)
{
	if (Forecast.Fuel.IsNone())
	{
		return FText::GetEmpty();
	}
	const FText Name = AAPanelWords::Capital(AAGoods::ItemName(Forecast.Fuel));
	const FText Fuel = Forecast.Fires > 2 ? FText::Format(Forecast.bGoods ? NSLOCTEXT("AboveAmbient", "Ore_ForAll", "{0} for all {1} bloomeries")
			: NSLOCTEXT("AboveAmbient", "Fuel_ForAll", "{0} for all {1} fires"), Name, FText::AsNumber(Forecast.Fires))
		: Forecast.Fires == 2 ? FText::Format(Forecast.bGoods ? NSLOCTEXT("AboveAmbient", "Ore_ForBoth", "{0} for both bloomeries")
			: NSLOCTEXT("AboveAmbient", "Fuel_ForBoth", "{0} for both fires"), Name) : Name;
	const double Hours = ClockHours(Forecast.Seconds);
	if (Forecast.Makers > 0)
	{
		// The store alone would not do for that long: beside its number and what the fires burn, the time alone reads like a fault.
		AAFuel::FForecast Bare = Forecast;
		Bare.Makers = 0;
		FString Lasts = LastsText(Bare, NowHours).ToString();
		Lasts.RemoveFromEnd(TEXT("."));
		const FText With = Forecast.bGoods
			? (Forecast.Makers == 1 ? NSLOCTEXT("AboveAmbient", "Ore_WithCrusher", "{0}, with what the crusher makes.") : NSLOCTEXT("AboveAmbient", "Ore_WithCrushers", "{0}, with what the crushers make."))
			: (Forecast.Makers == 1 ? NSLOCTEXT("AboveAmbient", "Fuel_WithKiln", "{0}, with what the kiln makes.") : NSLOCTEXT("AboveAmbient", "Fuel_WithKilns", "{0}, with what the kilns make."));
		return FText::Format(With, FText::FromString(Lasts));
	}
	if (Forecast.bLonger)
	{
		return FText::Format(NSLOCTEXT("AboveAmbient", "Fuel_LastsLonger", "{0} lasts more than {1}."), Fuel, ClockSpan(Hours));
	}
	if (Hours >= 24.0)
	{
		return FText::Format(NSLOCTEXT("AboveAmbient", "Fuel_LastsDays", "{0} lasts {1}."), Fuel, ClockSpan(Hours));
	}
	// From the minute on the clock to the minute named, so that the three add up on the screen.
	const double End = NowHours + Hours;
	const double Minutes = FMath::FloorToDouble(End * 60.0 + 1.0e-6) - FMath::FloorToDouble(NowHours * 60.0 + 1.0e-6);
	return FText::Format(NSLOCTEXT("AboveAmbient", "Fuel_LastsUntil", "{0} lasts {1}, until {2}."), Fuel, ClockSpan(Minutes / 60.0), ClockText(End));
}

namespace AAPanelPlaces
{
	/** Between a panel in a corner and a window. */
	constexpr double Gap = 12.0;
	/** The panels' texts need so much; at 16:10 there are two units more than that. */
	constexpr double LeastWidth = 340.0;

	double BesideWindow(double ScreenWidth) { return (ScreenWidth - AAPanels::WindowWidth) * 0.5 - AAPanels::CornerMargin - Gap; }
}

double AAPanels::CornerWidth(double ScreenWidth, double Wanted)
{
	return FMath::Clamp(AAPanelPlaces::BesideWindow(ScreenWidth), AAPanelPlaces::LeastWidth, Wanted);
}

bool AAPanels::HasPlaceBesideWindow(double ScreenWidth)
{
	return AAPanelPlaces::BesideWindow(ScreenWidth) >= AAPanelPlaces::LeastWidth;
}
