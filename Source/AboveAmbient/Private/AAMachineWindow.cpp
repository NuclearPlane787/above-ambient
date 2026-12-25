#include "AAGameWindows.h"

#include "AABuildSubsystem.h"
#include "AAEconomySubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AANightSubsystem.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AANightPanel.h"
#include "AAOrders.h"
#include "AAPanels.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AATimeOfDaySubsystem.h"
#include "Engine/World.h"

// The window of a machine and the window of a store (E). The drawing takes a scene, a plain struct; only
// the Gather functions and the windows at the end of this file ask the game.

namespace AAMachineWindowParts
{
	using namespace AAPanels;

	constexpr double Pad = 26.0;
	/** The player's reach with E: walk farther away and the window closes. */
	constexpr double CloseMetres = 6.0;

	FLinearColor Faint(double Alpha) { return FAAHudPainter::Fade(FAAHudPainter::Ink(), Alpha); }

	/** "40 kg", "120 t" or "4": a quantity whose item is named beside it. The last grams are "0.1 kg", as in AAGoods::AmountText. */
	FText QuantityText(FName Item, double Quantity)
	{
		FNumberFormattingOptions Format;
		Format.UseGrouping = true;
		if (AAGoods::IsPieces(Item))
		{
			return FText::AsNumber(FMath::RoundToInt64(AAGoods::WholeQuantity(Item, Quantity)), &Format);
		}
		if (FMath::Abs(Quantity) >= 99999.5)
		{
			Format.MaximumFractionalDigits = 0;
			return FText::Format(NSLOCTEXT("AboveAmbient", "Machine_Tonnes", "{0} t"), FText::AsNumber(Quantity / 1000.0, &Format));
		}
		Format.MaximumFractionalDigits = FMath::Abs(Quantity) < 10.0 ? 1 : 0;
		return FText::Format(NSLOCTEXT("AboveAmbient", "Machine_Kilograms", "{0} kg"), FText::AsNumber(Quantity > AAGoods::Tolerance ? FMath::Max(Quantity, 0.1) : Quantity, &Format));
	}

	/** The same for what falls short of the quantity that is asked for: with a digit more where it would read as if it were enough. */
	FText QuantityShortOf(FName Item, double Quantity, double Asked)
	{
		const FText Text = QuantityText(Item, Quantity);
		if (Quantity >= Asked - AAGoods::Tolerance || !Text.EqualTo(QuantityText(Item, Asked)))
		{
			return Text;
		}
		FNumberFormattingOptions Format;
		Format.MinimumFractionalDigits = Format.MaximumFractionalDigits = 1;
		const double Tenth = FMath::Min(FMath::RoundHalfFromZero(Quantity * 10.0), FMath::CeilToDouble(Asked * 10.0) - 1.0) / 10.0;
		return FText::Format(NSLOCTEXT("AboveAmbient", "Machine_Kilograms", "{0} kg"), FText::AsNumber(Tenth, &Format));
	}

	const FAARecipeView* FindRecipe(const TArray<FAARecipeView>& Recipes, FName Id)
	{
		return Id.IsNone() ? nullptr : Recipes.FindByPredicate([Id](const FAARecipeView& Recipe) { return Recipe.Id == Id; });
	}

	/** The recipe the window speaks of: the batch in hand, else the first it was told to make. */
	const FAARecipeView* ShownRecipe(const FMachineScene& Scene)
	{
		if (const FAARecipeView* InHand = FindRecipe(Scene.Recipes, Scene.View.Recipe))
		{
			return InHand;
		}
		return Scene.View.Recipes.Num() > 0 ? FindRecipe(Scene.Recipes, Scene.View.Recipes[0]) : nullptr;
	}

	void Heading(FAAHudPainter& Painter, double X, double Y, double Width, const FText& Text)
	{
		Painter.TextIn(X, Y, Width, Text, 18.0, FAAHudPainter::Dim(), EAAAlign::Left, true);
	}

	/** The marker above a scale: a number and an arrow down to the bar whose top is at BarY. */
	void Marker(FAAHudPainter& Painter, double X, double Width, double At, double BarY, const FText& Number, const FLinearColor& Color)
	{
		const double Wide = Painter.Measure(Number, 22.0, true).X;
		const double Middle = FMath::Clamp(At, X + Wide * 0.5, X + Width - Wide * 0.5);
		Painter.Text(Middle, BarY - 42.0, Number, 22.0, Color, EAAAlign::Center, true);
		const double Tip = FMath::Clamp(At, X + 7.0, X + Width - 7.0);
		Painter.Triangle(FVector2D(Tip - 7.0, BarY - 13.0), FVector2D(Tip + 7.0, BarY - 13.0), FVector2D(Tip, BarY - 2.0), Color);
	}

	/**
	 * The temperature a machine feels, on a scale of five stretches: stops, slow, full speed, slow, stops.
	 * Each stretch has a width of its own and is even within itself: in degrees the slow stretch of the cold
	 * side would be too narrow to read. 88 units high.
	 */
	void DrawFeltScale(FAAHudPainter& Painter, double X, double Y, double Width, const FAAMachineView& View)
	{
		const double Limits[] = { View.StopColdCelsius, View.SlowColdCelsius, View.SlowHotCelsius, View.StopHotCelsius };
		const double Share[] = { 0.0, 0.16, 0.37, 0.63, 0.84, 1.0 };
		constexpr double Beyond = 20.0;  // degrees shown past each stop
		auto PlaceOf = [&](double Celsius)
		{
			const double Edges[] = { Limits[0] - Beyond, Limits[0], Limits[1], Limits[2], Limits[3], Limits[3] + Beyond };
			for (int32 Index = 0; Index < 5; ++Index)
			{
				if (Celsius < Edges[Index + 1] || Index == 4)
				{
					const double Span = FMath::Max(1.0e-6, Edges[Index + 1] - Edges[Index]);
					return X + Width * FMath::Lerp(Share[Index], Share[Index + 1], FMath::Clamp((Celsius - Edges[Index]) / Span, 0.0, 1.0));
				}
			}
			return X;
		};

		const double BarY = Y + 42.0;
		constexpr double BarHeight = 24.0;
		const FText Words[] = {
			NSLOCTEXT("AboveAmbient", "Scale_Stops", "stops"), NSLOCTEXT("AboveAmbient", "Scale_Slow", "slow"), NSLOCTEXT("AboveAmbient", "Scale_Full", "full speed"),
			NSLOCTEXT("AboveAmbient", "Scale_Slow", "slow"), NSLOCTEXT("AboveAmbient", "Scale_Stops", "stops") };
		const FLinearColor Colors[] = { FAAHudPainter::Cold(), FAAHudPainter::Cold(), FAAHudPainter::Good(), FAAHudPainter::Hot(), FAAHudPainter::Hot() };
		const double Strengths[] = { 0.55, 0.28, 0.30, 0.28, 0.55 };
		for (int32 Index = 0; Index < 5; ++Index)
		{
			const double From = X + Width * Share[Index];
			const double To = X + Width * Share[Index + 1];
			Painter.Box(From, BarY, To - From, BarHeight, FAAHudPainter::Fade(Colors[Index], Strengths[Index]));
			Painter.TextIn((From + To) * 0.5, BarY + 2.5, To - From - 8.0, Words[Index], 15.0, FAAHudPainter::Ink(), EAAAlign::Center);
		}
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const double At = X + Width * Share[Index + 1];
			Painter.Box(At - 0.75, BarY, 1.5, BarHeight + 5.0, Faint(0.8));
			Painter.Text(At, BarY + BarHeight + 5.0, Degrees(Limits[Index]), 16.0, FAAHudPainter::Dim(), EAAAlign::Center);
		}
		Marker(Painter, X, Width, PlaceOf(View.FeltCelsius), BarY, FeltText(View), WorkColor(View));
		if (View.Work == EAAWork::TooCold || View.Work == EAAWork::TooHot)
		{
			// Where it starts again: a notch above and below, clear of the words on the bar.
			const double Again = PlaceOf(View.Work == EAAWork::TooCold ? View.RestartColdCelsius : View.RestartHotCelsius);
			Painter.Box(Again - 1.5, BarY - 6.0, 3.0, 9.0, FAAHudPainter::Ink());
			Painter.Box(Again - 1.5, BarY + BarHeight - 3.0, 3.0, 9.0, FAAHudPainter::Ink());
		}
	}

	/** The hearth's temperature, with the stretch in which its recipe works. 88 units high. */
	void DrawHearthScale(FAAHudPainter& Painter, double X, double Y, double Width, const FAAMachineView& View)
	{
		const bool bWindow = View.WindowHighCelsius > View.WindowLowCelsius;
		const double Top = FMath::Max3(bWindow ? View.WindowHighCelsius * 1.15 : 0.0, View.HearthCelsius * 1.05, 200.0);
		auto PlaceOf = [&](double Celsius) { return X + Width * FMath::Clamp(Celsius / Top, 0.0, 1.0); };
		const double BarY = Y + 42.0;
		constexpr double BarHeight = 24.0;
		Painter.Box(X, BarY, Width, BarHeight, Faint(0.10));
		if (bWindow)
		{
			const double From = PlaceOf(View.WindowLowCelsius);
			const double To = PlaceOf(View.WindowHighCelsius);
			Painter.Box(From, BarY, To - From, BarHeight, FAAHudPainter::Fade(FAAHudPainter::Good(), 0.30));
		}
		Painter.Box(X, BarY, PlaceOf(View.HearthCelsius) - X, BarHeight, FAAHudPainter::Fade(FAAHudPainter::Hot(), 0.55));
		if (bWindow)
		{
			const double From = PlaceOf(View.WindowLowCelsius);
			const double To = PlaceOf(View.WindowHighCelsius);
			Painter.TextIn((From + To) * 0.5, BarY + 2.5, To - From - 8.0, NSLOCTEXT("AboveAmbient", "Scale_Works", "works"), 15.0, FAAHudPainter::Ink(), EAAAlign::Center);
			for (const double Celsius : { View.WindowLowCelsius, View.WindowHighCelsius })
			{
				Painter.Box(PlaceOf(Celsius) - 0.75, BarY, 1.5, BarHeight + 5.0, Faint(0.8));
				const double HalfWide = Painter.Measure(Degrees(Celsius), 16.0).X * 0.5;
				Painter.Text(FMath::Clamp(PlaceOf(Celsius), X + HalfWide, X + Width - HalfWide), BarY + BarHeight + 5.0, Degrees(Celsius), 16.0, FAAHudPainter::Dim(), EAAAlign::Center);
			}
		}
		const FLinearColor Color = View.HearthCelsius > 300.0 ? FAAHudPainter::Hot() : FAAHudPainter::Ink();
		Marker(Painter, X, Width, PlaceOf(View.HearthCelsius), BarY, Degrees(View.HearthCelsius), Color);
	}

	/** What burns now, by the hour of the clock, or that nothing does. */
	FText BurnsText(const FMachineScene& Scene)
	{
		const FAAMachineView& View = Scene.View;
		const FName Fuel = Scene.Lasts.Fuel;
		const FAARecipeView* InHand = View.Work == EAAWork::Working ? FindRecipe(Scene.Recipes, View.Recipe) : nullptr;
		const double Burnt = PerClockHour(View.FuelKgPerMinute);
		// The charcoal that a bloom takes is what heats the hearth, not something beside it.
		const bool bBloom = View.Type == EAAPieceType::Bloomery;
		const double Batch = bBloom && InHand && !Fuel.IsNone() ? InHand->In.Count(Fuel) : 0.0;
		const double BatchHour = Batch > 0.0 ? Batch / ClockHours(InHand->BatchSeconds) : 0.0;
		// Full fire, until the hearth is where it is held: the rate alone would read as if it burned so all night. Every
		// batch comes in cold and pulls the hearth down a little, for a second or two: that is not worth a word.
		constexpr double WorthAWord = 3.0;
		if (Burnt > 0.05 && !Fuel.IsNone() && Scene.Held.Seconds > WorthAWord && (Batch > 0.0 || !bBloom))
		{
			const FText Now = AAGoods::AmountText(Fuel, BatchHour + Burnt);
			const double Then = BatchHour + (View.FireKilowatts > 0.0 ? Burnt * Scene.Held.Kilowatts / View.FireKilowatts : 0.0);
			return Then > 0.05
				? FText::Format(NSLOCTEXT("AboveAmbient", "Fire_BurnsUntilThen", "Burns {0} an hour until {1}, then {2}."), Now, Degrees(Scene.Held.Celsius), QuantityText(Fuel, Then))
				: FText::Format(NSLOCTEXT("AboveAmbient", "Fire_BurnsUntil", "Burns {0} an hour until {1}."), Now, Degrees(Scene.Held.Celsius));
		}
		if (Batch > 0.0)
		{
			return FText::Format(NSLOCTEXT("AboveAmbient", "Fire_BurnsBatch", "Burns the batch's {0}, {1} an hour."), AAGoods::AmountText(Fuel, Batch), QuantityText(Fuel, BatchHour));
		}
		if (Burnt > 0.0 && !Fuel.IsNone())
		{
			return FText::Format(NSLOCTEXT("AboveAmbient", "Fire_BurnsHour", "Burns {0} an hour."), AAGoods::AmountText(Fuel, Burnt));
		}
		return View.Work == EAAWork::Working && View.bHasHearth
			? NSLOCTEXT("AboveAmbient", "Fire_Itself", "The batch keeps itself hot.")
			: NSLOCTEXT("AboveAmbient", "Fire_Out", "The fire is out.");
	}

	/** Where its heat goes. */
	FText HeatText(const FAAMachineView& View)
	{
		const FText Where = View.bInRoom ? NSLOCTEXT("AboveAmbient", "Heat_Room", "into the room") : NSLOCTEXT("AboveAmbient", "Heat_Open", "into the open air");
		return View.FlueKilowatts > 0.05
			? FText::Format(NSLOCTEXT("AboveAmbient", "Machine_HeatGoes", "{0} {1}, {2} lost up the flue."), Kilowatts(View.RoomKilowatts), Where, Kilowatts(View.FlueKilowatts))
			: FText::Format(NSLOCTEXT("AboveAmbient", "Machine_HeatGoesOne", "{0} {1}."), Kilowatts(View.RoomKilowatts), Where);
	}

	/** One line of the table of goods. */
	struct FGoodsRow
	{
		FText Name;
		FText Takes;
		FText Has;
		bool bLacks = false;
	};

	TArray<FGoodsRow> GoodsRows(const FMachineScene& Scene)
	{
		TArray<FGoodsRow> Rows;
		const FAARecipeView* Recipe = ShownRecipe(Scene);
		if (Recipe)
		{
			for (const FAAGoodsLine& Line : Recipe->In.Lines)
			{
				const double Has = Scene.Store.Count(Line.Item);
				Rows.Add({ AAGoods::ItemName(Line.Item, /*bMany*/ true), QuantityText(Line.Item, Line.Quantity), QuantityShortOf(Line.Item, Has, Line.Quantity), Has < Line.Quantity - AAGoods::Tolerance });
			}
		}
		// And what it burns next: the first of its fuels that lies there, timber before charcoal. No other one is named: "charcoal, to
		// burn" in the window of a kiln that has timber was read as if it ate the bloomery's. A recipe that takes a fuel has its
		// line already, and a fire that has too little of that is out, whatever else there is to burn.
		const TArray<FName>& Fuels = FuelsOf(Scene.View.Type);
		const bool bListed = Recipe && Fuels.ContainsByPredicate([Recipe](FName Fuel) { return Recipe->In.Count(Fuel) > 0.0; });
		if (Fuels.Num() > 0 && !bListed)
		{
			const FText ToBurn = Scene.View.Type == EAAPieceType::Stove ? FText::GetEmpty() : NSLOCTEXT("AboveAmbient", "Machine_AsFuel", "to burn");
			const FName* Next = Fuels.FindByPredicate([&Scene](FName Fuel) { return Scene.Store.Count(Fuel) > 0.0; });
			Rows.Add(Next ? FGoodsRow{ AAGoods::ItemName(*Next), ToBurn, QuantityText(*Next, Scene.Store.Count(*Next)), false }
				: FGoodsRow{ NSLOCTEXT("AboveAmbient", "Machine_FuelRow", "fuel"), ToBurn, NSLOCTEXT("AboveAmbient", "Machine_None", "none"), true });
		}
		return Rows;
	}

	constexpr double GoodsRowHeight = 28.0;

	/**
	 * How long its fuel lasts, and a bloomery's ore: what is gone first stands first. Two players had read "Charcoal lasts 1.2 days"
	 * as if everything lasted that long; the ore would have ended two hours before the night.
	 */
	TArray<FText> LastsLines(const FMachineScene& Scene)
	{
		const bool bOreFirst = !Scene.OreLasts.Fuel.IsNone() && Scene.OreLasts.Seconds < Scene.Lasts.Seconds;
		TArray<FText> Lines = { LastsText(bOreFirst ? Scene.OreLasts : Scene.Lasts, Scene.ClockHours), LastsText(bOreFirst ? Scene.Lasts : Scene.OreLasts, Scene.ClockHours) };
		Lines.RemoveAll([](const FText& Line) { return Line.IsEmpty(); });
		return Lines;
	}

	/** Whether such a line takes two: it is much too long for its column. */
	bool IsLastsLong(const FAAHudPainter& Painter, double Width, const FText& Line) { return Painter.Measure(Line, 18.0).X > Width * 1.06; }

	/** Above the first of these lines, and between one that takes two and the next. */
	constexpr double LastsGap = 6.0;

	/** How high these lines are together. */
	double LastsHeight(const FAAHudPainter& Painter, double Width, const TArray<FText>& Lines)
	{
		double Height = 0.0;
		bool bGap = true;
		for (const FText& Line : Lines)
		{
			const bool bLong = IsLastsLong(Painter, Width, Line);
			Height += (bGap ? LastsGap : 0.0) + GoodsRowHeight + (bLong ? FAAHudPainter::LineHeight(18.0) : 0.0);
			bGap = bLong;
		}
		return Height;
	}

	/** The store a machine works from: what a batch takes, and what is there. */
	void DrawGoods(FAAHudPainter& Painter, double X, double Y, double Width, const FMachineScene& Scene, const TArray<FGoodsRow>& Rows)
	{
		if (Scene.View.StorePieceId == 0)
		{
			Heading(Painter, X, Y, Width, NSLOCTEXT("AboveAmbient", "Machine_Store", "Store"));
			FAAMachineView Without;
			Without.Work = EAAWork::NoStore;
			Painter.TextIn(X, Y + 32.0, Width, WorkLine(Without), 18.0, FAAHudPainter::Ink());
			return;
		}
		Heading(Painter, X, Y, Width * 0.48, FText::Format(NSLOCTEXT("AboveAmbient", "Machine_StoreAway", "Store, {0} m away"), FText::AsNumber(FMath::RoundToInt32(Scene.StoreMetres))));
		const double TakesX = X + Width * 0.74;
		if (ShownRecipe(Scene))
		{
			Painter.TextIn(TakesX, Y + 2.0, Width * 0.26, NSLOCTEXT("AboveAmbient", "Machine_BatchTakes", "a batch takes"), 16.0, FAAHudPainter::Dim(), EAAAlign::Right);
		}
		if (Rows.Num() > 0)
		{
			Painter.TextIn(X + Width, Y + 2.0, Width * 0.24, NSLOCTEXT("AboveAmbient", "Machine_InStore", "in the store"), 16.0, FAAHudPainter::Dim(), EAAAlign::Right);
		}
		double Top = Y + 30.0;
		for (const FGoodsRow& Row : Rows)
		{
			const FLinearColor Color = Row.bLacks ? FAAHudPainter::Hot() : FAAHudPainter::Ink();
			Painter.TextIn(X, Top, Width * 0.46, Row.Name, 18.0, FAAHudPainter::Ink());
			Painter.TextIn(TakesX, Top, Width * 0.25, Row.Takes, 18.0, FAAHudPainter::Dim(), EAAAlign::Right);
			Painter.TextIn(X + Width, Top, Width * 0.24, Row.Has, 18.0, Color, EAAAlign::Right, Row.bLacks);
			Top += GoodsRowHeight;
		}
		Top += LastsGap;
		for (const FText& Line : LastsLines(Scene))
		{
			if (IsLastsLong(Painter, Width, Line))
			{
				Painter.Paragraph(X, Top, Width, Line, 18.0, FAAHudPainter::Ink());
				Top += FAAHudPainter::LineHeight(18.0) + LastsGap;
			}
			else
			{
				Painter.TextIn(X, Top, Width, Line, 18.0, FAAHudPainter::Ink());
			}
			Top += GoodsRowHeight;
		}
	}

	/** The switch in the top right corner of the window. */
	void DrawSwitch(FAAHudPainter& Painter, double Right, double Y, const FAAMachineView& View, const FVector2D& Cursor, TArray<FButton>& OutButtons)
	{
		const bool bStove = View.Type == EAAPieceType::Stove;
		const FText Word = View.bOn
			? (bStove ? NSLOCTEXT("AboveAmbient", "Switch_BurnOn", "Burn: on") : NSLOCTEXT("AboveAmbient", "Switch_On", "On"))
			: (bStove ? NSLOCTEXT("AboveAmbient", "Switch_BurnOff", "Burn: off") : NSLOCTEXT("AboveAmbient", "Switch_Off", "Off"));
		const double Width = bStove ? 212.0 : 164.0;
		constexpr double Height = 44.0;
		const double X = Right - Width;
		FButton Button;
		Button.Area = FBox2D(FVector2D(X, Y), FVector2D(Right, Y + Height));
		Button.Action = SwitchAction;
		OutButtons.Add(Button);
		const bool bHover = Button.Area.IsInside(Cursor);
		Painter.Box(X, Y, Width, Height, Faint(bHover ? 0.14 : 0.07));
		if (bHover)
		{
			Painter.Frame(X, Y, Width, Height, 1.5, FAAHudPainter::Accent());
		}
		Painter.KeyCap(X + 12.0, Y + 10.0, FText::FromString(TEXT("X")), 18.0);
		// A slider: to the right and green for on.
		const double SlideX = X + 52.0;
		Painter.Box(SlideX, Y + 11.0, 46.0, 22.0, View.bOn ? FAAHudPainter::Fade(FAAHudPainter::Good(), 0.55) : Faint(0.18));
		Painter.Box(SlideX + (View.bOn ? 26.0 : 2.0), Y + 13.0, 18.0, 18.0, View.bOn ? FAAHudPainter::Ink() : FAAHudPainter::Dim());
		Painter.TextIn(SlideX + 58.0, Y + 9.0, Width - 120.0, Word, 20.0, FAAHudPainter::Ink(), EAAAlign::Left, true);
	}

	constexpr double ChoiceHeight = 42.0;
	constexpr double ChoiceStep = 46.0;

	/** Question: what a second press on this row would do, in place of its goods; none for most. */
	void DrawChoice(FAAHudPainter& Painter, double X, double Y, double Width, int32 Row, const FChoice& Choice, const FText& Question, const FVector2D& Cursor, TArray<FButton>& OutButtons)
	{
		FButton Button;
		Button.Area = FBox2D(FVector2D(X, Y), FVector2D(X + Width, Y + ChoiceHeight));
		Button.Action = Row;
		OutButtons.Add(Button);
		const bool bHover = Button.Area.IsInside(Cursor);
		const bool bAsks = !Question.IsEmpty();
		Painter.Box(X, Y, Width, ChoiceHeight, bAsks ? FAAHudPainter::Fade(FAAHudPainter::Hot(), 0.26) : Choice.bChosen ? FAAHudPainter::Fade(FAAHudPainter::Accent(), 0.20) : Faint(bHover ? 0.12 : 0.05));
		if (bAsks || Choice.bChosen)
		{
			Painter.Box(X, Y, 5.0, ChoiceHeight, bAsks ? FAAHudPainter::Hot() : FAAHudPainter::Accent());
		}
		if (bHover)
		{
			Painter.Frame(X, Y, Width, ChoiceHeight, 1.5, FAAHudPainter::Accent());
		}
		const double TextY = Y + 9.0;
		Painter.KeyCap(X + 16.0, TextY + 1.0, FText::AsNumber(Row + 1), 18.0);
		Painter.TextIn(X + 56.0, TextY, 162.0, Choice.Name, 20.0, Choice.bChosen ? FAAHudPainter::Accent() : FAAHudPainter::Ink(), EAAAlign::Left, true);
		const double DetailX = X + 226.0;
		const double Right = X + Width - 14.0;
		if (Choice.BatchSeconds > 0.0)
		{
			const FText Time = ClockSpan(ClockHours(Choice.BatchSeconds));
			const double TimeWidth = 94.0;
			if (bAsks)
			{
				// It needs all the room there is: only how long a batch takes stays beside it.
				Painter.TextIn(DetailX, TextY + 1.0, Right - FMath::Min(TimeWidth, Painter.Measure(Time, 18.0).X) - 14.0 - DetailX, Question, 18.0, FAAHudPainter::Ink());
			}
			else
			{
				Painter.TextIn(DetailX, TextY + 1.0, Right - 214.0 - DetailX, Choice.Detail, 18.0, FAAHudPainter::Ink());
			}
			if (Choice.GoodsFor >= 0 && !bAsks)
			{
				const FText Goods = Choice.GoodsFor > 99 ? NSLOCTEXT("AboveAmbient", "Choice_GoodsMany", "goods for 99+")
					: FText::Format(NSLOCTEXT("AboveAmbient", "Choice_GoodsFor", "goods for {0}"), FText::AsNumber(Choice.GoodsFor));
				Painter.TextIn(Right - 104.0, TextY + 2.0, 102.0, Goods, 16.0, FAAHudPainter::Dim(), EAAAlign::Right);
			}
			Painter.TextIn(Right, TextY + 1.0, TimeWidth, Time, 18.0, FAAHudPainter::Ink(), EAAAlign::Right);
		}
		else
		{
			Painter.TextIn(DetailX, TextY + 1.0, Right - DetailX, bAsks ? Question : Choice.Detail, 18.0, FAAHudPainter::Ink());
		}
	}

	/** The top of a window: sign, name, what it is for. */
	void DrawHead(FAAHudPainter& Painter, double X, double Y, double Width, EAAPieceType Type, const FText& Name, const FText& Under)
	{
		DrawSign(Painter, Type, X + Pad, Y + 18.0, 62.0);
		Painter.TextIn(X + Pad + 80.0, Y + 16.0, Width, Name, 30.0, FAAHudPainter::Ink(), EAAAlign::Left, true);
		Painter.TextIn(X + Pad + 80.0, Y + 56.0, Width, Under, 18.0, FAAHudPainter::Dim());
	}

	/** The bottom line: something in small print on the left, how to close it on the right. */
	void DrawFoot(FAAHudPainter& Painter, double X, double Y, double Width, const FText& Left)
	{
		const double CloseWide = AAPanels::DrawClose(Painter, X + Width - Pad, Y);
		Painter.TextIn(X + Pad, Y, Width - 2.0 * Pad - CloseWide - 38.0, Left, 16.0, FAAHudPainter::Dim());
	}

	void DrawPlate(FAAHudPainter& Painter, double X, double Y, double W, double H)
	{
		Painter.Box(X, Y, W, H, FAAHudPainter::Panel());
		Painter.Frame(X, Y, W, H, 1.0, Faint(0.22));
	}

	/** Draws in a square of 64 x 64, wherever that is and however large. */
	struct FPen
	{
		FAAHudPainter& Painter;
		double X, Y, K;
		FVector2D At(double PX, double PY) const { return FVector2D(X + PX * K, Y + PY * K); }
		void Box(double PX, double PY, double W, double H, const FLinearColor& Color) const { Painter.Box(X + PX * K, Y + PY * K, W * K, H * K, Color); }
		void Line(double AX, double AY, double BX, double BY, double Thick, const FLinearColor& Color) const { Painter.Line(At(AX, AY), At(BX, BY), Thick * K, Color); }
		void Tri(double AX, double AY, double BX, double BY, double CX, double CY, const FLinearColor& Color) const { Painter.Triangle(At(AX, AY), At(BX, BY), At(CX, CY), Color); }
		/** Four corners, in order round the shape. */
		void Quad(double AX, double AY, double BX, double BY, double CX, double CY, double DX, double DY, const FLinearColor& Color) const
		{
			Tri(AX, AY, BX, BY, CX, CY, Color);
			Tri(AX, AY, CX, CY, DX, DY, Color);
		}
		void Flame(double PX, double PY, double Size) const
		{
			const FLinearColor Outer = FAAHudPainter::Hot();
			const FLinearColor Inner = FAAHudPainter::Accent();
			Tri(PX - Size * 0.38, PY - Size * 0.30, PX + Size * 0.38, PY - Size * 0.30, PX + Size * 0.06, PY - Size, Outer);
			Quad(PX - Size * 0.38, PY - Size * 0.31, PX + Size * 0.38, PY - Size * 0.31, PX + Size * 0.22, PY, PX - Size * 0.22, PY, Outer);
			Tri(PX - Size * 0.19, PY - Size * 0.10, PX + Size * 0.19, PY - Size * 0.10, PX, PY - Size * 0.55, Inner);
		}
	};
}

double AAPanels::DrawClose(FAAHudPainter& Painter, double Right, double Y, const TCHAR* Key)
{
	const double WordWide = Painter.Text(Right, Y, NSLOCTEXT("AboveAmbient", "Window_Close", "Close"), 16.0, FAAHudPainter::Dim(), EAAAlign::Right);
	const FText KeyText = FText::FromString(Key);
	const double Wide = WordWide + 8.0 + Painter.KeyCapWidth(KeyText, 16.0);
	Painter.KeyCap(Right - Wide, Y, KeyText, 16.0);
	return Wide;
}

void AAPanels::DrawSign(FAAHudPainter& Painter, EAAPieceType Type, double X, double Y, double Size)
{
	const AAMachineWindowParts::FPen Pen{ Painter, X, Y, Size / 64.0 };
	const FLinearColor Body(0.56f, 0.59f, 0.62f, 1.0f);
	const FLinearColor Dark(0.10f, 0.11f, 0.13f, 1.0f);
	const FLinearColor Light = FAAHudPainter::Ink();
	const FLinearColor Glow = FAAHudPainter::Accent();
	const FLinearColor Clay(0.66f, 0.38f, 0.28f, 1.0f);
	switch (Type)
	{
	case EAAPieceType::Stove:  // a box with a flue and a fire behind its door
		Pen.Box(38, 2, 8, 22, Body);
		Pen.Box(8, 22, 48, 34, Body);
		Pen.Box(10, 56, 6, 5, Body);
		Pen.Box(48, 56, 6, 5, Body);
		Pen.Box(17, 29, 30, 22, Dark);
		Pen.Flame(32, 51, 20);
		break;
	case EAAPieceType::Kiln:  // a vaulted chamber, fire in the mouth
		Pen.Quad(16, 18, 48, 18, 58, 34, 6, 34, Clay);
		Pen.Quad(24, 11, 40, 11, 48, 18, 16, 18, Clay);
		Pen.Box(6, 34, 52, 26, Clay);
		Pen.Box(29, 3, 7, 10, Clay);
		Pen.Box(20, 36, 24, 24, Dark);
		Pen.Flame(32, 60, 22);
		break;
	case EAAPieceType::Bloomery:  // a tall shaft, flame at the throat, iron at the foot
		Pen.Quad(22, 20, 42, 20, 52, 60, 12, 60, Clay);
		Pen.Box(20, 17, 24, 5, Body);
		Pen.Flame(32, 18, 17);
		Pen.Box(25, 46, 14, 14, Dark);
		Pen.Box(27, 52, 10, 8, Glow);
		break;
	case EAAPieceType::Crusher:  // two jaws, a stone above, small ones below
		Pen.Quad(4, 16, 16, 16, 28, 44, 4, 44, Body);
		Pen.Quad(60, 16, 48, 16, 36, 44, 60, 44, Body);
		Pen.Quad(24, 6, 38, 4, 43, 16, 27, 20, Clay);
		Pen.Quad(26, 23, 34, 22, 36, 30, 28, 31, Clay);
		Pen.Box(26, 48, 5, 5, Clay);
		Pen.Box(34, 51, 5, 5, Clay);
		Pen.Box(29, 57, 5, 5, Clay);
		break;
	case EAAPieceType::Press:  // a ram over a glowing bar on its anvil
		Pen.Box(6, 4, 52, 9, Body);
		Pen.Box(8, 13, 6, 43, Body);
		Pen.Box(50, 13, 6, 43, Body);
		Pen.Box(28, 13, 8, 10, Light);
		Pen.Box(20, 23, 24, 14, Light);
		Pen.Box(17, 41, 30, 6, Glow);
		Pen.Box(14, 48, 36, 12, Body);
		break;
	case EAAPieceType::Assembler:  // a frame, bolted at its corners
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			Pen.Line(Corner < 2 ? 10 : 54, 10, Corner % 2 == 0 ? 10 : 54, 54, 4, Body);
		}
		Pen.Box(6, 6, 52, 8, Body);
		Pen.Box(6, 50, 52, 8, Body);
		Pen.Box(6, 6, 8, 52, Body);
		Pen.Box(50, 6, 8, 52, Body);
		for (const FVector2D& Bolt : { FVector2D(7, 7), FVector2D(51, 7), FVector2D(7, 51), FVector2D(51, 51), FVector2D(29, 29) })
		{
			Pen.Box(Bolt.X, Bolt.Y, 6, 6, Glow);
		}
		break;
	case EAAPieceType::Store:  // a crate
	{
		const FLinearColor Wood(0.62f, 0.46f, 0.28f, 1.0f);
		const FLinearColor Shadow(0.38f, 0.27f, 0.16f, 1.0f);
		Pen.Box(6, 10, 52, 48, Shadow);
		Pen.Line(12, 52, 52, 16, 7, Wood);
		Pen.Box(6, 10, 52, 8, Wood);
		Pen.Box(6, 50, 52, 8, Wood);
		Pen.Box(6, 10, 8, 48, Wood);
		Pen.Box(50, 10, 8, 48, Wood);
		break;
	}
	default:
		break;
	}
}

TArray<AAPanels::FChoice> AAPanels::ChoicesOf(const FMachineScene& Scene)
{
	TArray<FChoice> Choices;
	auto NameOf = [&Scene](FName Id)
	{
		const FAARecipeView* Recipe = AAMachineWindowParts::FindRecipe(Scene.Recipes, Id);
		return Recipe ? Recipe->Name : FText::FromName(Id);
	};

	// A machine with a habit of several recipes: left to itself, it does the first one it has the goods for.
	const TArray<FName>& Habit = OwnHabit(Scene.View.Type);
	if (Habit.Num() > 1)
	{
		FChoice& Itself = Choices.AddDefaulted_GetRef();
		Itself.Name = NSLOCTEXT("AboveAmbient", "Choice_Itself", "By itself");
		TArray<FText> Names;
		for (const FName Id : Habit)
		{
			Names.Add(NameOf(Id).ToLower());
		}
		Itself.Detail = FText::Format(NSLOCTEXT("AboveAmbient", "Choice_ItselfDetail", "The first it has the goods for: {0}"), FText::Join(NSLOCTEXT("AboveAmbient", "Choice_Then", ", then "), Names));
		Itself.Recipes = Habit;
		Itself.bChosen = Scene.View.Recipes == Habit;
	}
	for (const FAARecipeView& Recipe : Scene.Recipes)
	{
		FChoice& Choice = Choices.AddDefaulted_GetRef();
		Choice.Name = Recipe.Name;
		Choice.Detail = FText::Format(NSLOCTEXT("AboveAmbient", "Choice_InOut", "{0}  \u2192  {1}"), Recipe.In.ToText(), Recipe.Out.ToText());
		Choice.Recipes = { Recipe.Id };
		Choice.BatchSeconds = Recipe.BatchSeconds;
		// Any other list than the habit (from an older save, say) shows as the recipes that are in it.
		Choice.bChosen = Scene.View.Recipes.Contains(Recipe.Id) && !(Choices[0].bChosen && Habit.Num() > 1);
		if (Scene.View.StorePieceId != 0)
		{
			double Batches = 1.0e6;
			for (const FAAGoodsLine& Line : Recipe.In.Lines)
			{
				Batches = FMath::Min(Batches, (Scene.Store.Count(Line.Item) + AAGoods::Tolerance) / Line.Quantity);
			}
			Choice.GoodsFor = FMath::Max(0, FMath::FloorToInt32(Batches));
		}
	}
	return Choices;
}

bool AAPanels::GivesBatchBack(const FMachineScene& Scene, const FChoice& Choice)
{
	return !Scene.View.Recipe.IsNone() && Scene.View.Progress >= HardlyBegun && !Choice.Recipes.Contains(Scene.View.Recipe);
}

FText AAPanels::AskedText(const FMachineScene& Scene, int32 Row)
{
	const FAARecipeView* InHand = AAMachineWindowParts::FindRecipe(Scene.Recipes, Scene.View.Recipe);
	if (InHand == nullptr)
	{
		return FText::GetEmpty();
	}
	const FText What = InHand->Name.ToLower();
	const FText Done = Percent(Scene.View.Progress);
	return Scene.bAskedByClick
		? FText::Format(NSLOCTEXT("AboveAmbient", "Choice_AskedClick", "Another click stops the {0} at {1} and gives back {2}."), What, Done, InHand->In.ToText())
		: FText::Format(NSLOCTEXT("AboveAmbient", "Choice_AskedKey", "{3} again stops the {0} at {1} and gives back {2}."), What, Done, InHand->In.ToText(), FText::AsNumber(Row + 1));
}

FBox2D AAPanels::DrawMachine(FAAHudPainter& Painter, const FMachineScene& Scene, const FVector2D& Cursor, TArray<FButton>& OutButtons)
{
	using namespace AAMachineWindowParts;
	const FAAMachineView& View = Scene.View;
	const TArray<FChoice> Choices = ChoicesOf(Scene);
	const TArray<FGoodsRow> Rows = GoodsRows(Scene);
	const FAARecipeView* Recipe = ShownRecipe(Scene);
	const bool bStove = View.Type == EAAPieceType::Stove;
	const bool bFire = FuelsOf(View.Type).Num() > 0;

	// ---- How high it is: its parts, one under the other ----
	constexpr double HeadHeight = 98.0;
	const double StateHeight = bStove ? 52.0 : 92.0;
	const double LeftHeight = bStove ? 114.0 : bFire ? 210.0 : 160.0;
	constexpr double FootHeight = 38.0;
	constexpr double Between = 44.0;  // the two columns in the middle
	const double W = FMath::Min(WindowWidth, Painter.Width() - 40.0);
	const double ColumnW = (W - 2.0 * Pad - Between) * 0.5;
	const double RightHeight = 30.0 + GoodsRowHeight * Rows.Num() + LastsHeight(Painter, ColumnW, LastsLines(Scene));
	const double MiddleHeight = FMath::Max(LeftHeight, RightHeight) + 24.0;
	const double ChoicesHeight = Choices.Num() > 0 ? 36.0 + ChoiceStep * Choices.Num() + 12.0 : 0.0;
	const double H = HeadHeight + StateHeight + MiddleHeight + ChoicesHeight + FootHeight;
	const double X = (Painter.Width() - W) * 0.5;
	double Y = FMath::Max(60.0, 510.0 - H * 0.5);
	const FBox2D Area(FVector2D(X, Y), FVector2D(X + W, Y + H));
	const double Inner = W - 2.0 * Pad;
	const double Left = X + Pad;
	const double Right = X + W - Pad;
	DrawPlate(Painter, X, Y, W, H);

	// ---- What it is, and its switch ----
	DrawHead(Painter, X, Y, W - 330.0, View.Type, Scene.Name, Purpose(View.Type));
	DrawSwitch(Painter, Right, Y + 24.0, View, Cursor, OutButtons);
	Y += HeadHeight;

	// ---- What it does now, or why it does not ----
	const FLinearColor State = WorkColor(View);
	Painter.Box(Left, Y + 9.0, 14.0, 14.0, State);
	const FText Line = Scene.HotSeconds < 0.0 ? WorkLine(View)
		: FText::Format(NSLOCTEXT("AboveAmbient", "Machine_HotAt", "{0} Hot at {1}."), WorkLine(View), ClockText(Scene.ClockHours + ClockHours(Scene.HotSeconds)));
	Painter.TextIn(Left + 26.0, Y, Inner - 190.0, Line, 24.0, State, EAAAlign::Left, true);
	if (!bStove)
	{
		const double Speed = View.Work == EAAWork::Working ? View.Speed : 0.0;
		const FText Number = Percent(Speed);
		Painter.Text(Right, Y - 2.0, Number, 26.0, State, EAAAlign::Right, true);
		Painter.Text(Right - Painter.Measure(Number, 26.0, true).X - 10.0, Y + 6.0, NSLOCTEXT("AboveAmbient", "Machine_Speed", "speed"), 16.0, FAAHudPainter::Dim(), EAAAlign::Right);

		// The batch in hand: which, how far, how long still.
		const bool bInHand = FindRecipe(Scene.Recipes, View.Recipe) != nullptr;
		const double LineY = Y + 44.0;
		const double Progress = bInHand ? FMath::Clamp(View.Progress, 0.0, 1.0) : 0.0;
		Painter.TextIn(Left, LineY, 190.0, bInHand ? Recipe->Name : NSLOCTEXT("AboveAmbient", "Machine_NoBatch", "No batch in hand"), 20.0, bInHand ? FAAHudPainter::Ink() : FAAHudPainter::Dim());
		const double BarX = Left + 200.0;
		const double BarW = Inner - 200.0 - 214.0;
		Painter.Box(BarX, LineY + 5.0, BarW, 16.0, Faint(0.12));
		Painter.Box(BarX, LineY + 5.0, BarW * Progress, 16.0, View.Work == EAAWork::Working ? State : FAAHudPainter::Dim());
		if (bInHand)
		{
			Painter.Text(BarX + BarW + 66.0, LineY, Percent(Progress), 20.0, FAAHudPainter::Ink(), EAAAlign::Right, true);
			if (Speed > 0.0 && Recipe->BatchSeconds > 0.0)
			{
				Painter.TextIn(Right, LineY + 1.0, 138.0, FText::Format(NSLOCTEXT("AboveAmbient", "Machine_TimeLeft", "{0} left"), ClockSpan(ClockHours(Recipe->BatchSeconds * (1.0 - Progress) / Speed))),
					18.0, FAAHudPainter::Dim(), EAAAlign::Right);
			}
		}
	}
	Y += StateHeight;

	// ---- Left: the temperature that counts. Right: its store ----
	Painter.Box(Left, Y, Inner, 1.0, Faint(0.16));
	const double MiddleY = Y + 12.0;
	const double SecondX = Left + ColumnW + Between;
	if (bFire)
	{
		double LineY = MiddleY;
		if (View.bHasHearth)
		{
			Heading(Painter, Left, LineY, ColumnW * 0.4, NSLOCTEXT("AboveAmbient", "Machine_Hearth", "Hearth"));
			DrawHearthScale(Painter, Left, LineY + 26.0, ColumnW, View);
			LineY += 128.0;
		}
		else
		{
			Heading(Painter, Left, LineY, ColumnW, NSLOCTEXT("AboveAmbient", "Machine_Fire", "Fire"));
			LineY += 30.0;
		}
		Painter.TextIn(Left, LineY, ColumnW + Between * 0.5, BurnsText(Scene), 18.0, FAAHudPainter::Ink());
		Painter.TextIn(Left, LineY + 27.0, ColumnW, HeatText(View), 18.0, FAAHudPainter::Ink());
		Painter.TextIn(Left, LineY + 56.0, ColumnW, FText::Format(NSLOCTEXT("AboveAmbient", "Machine_FeelsFire", "The air round it: {0}. No cold and no heat stops it."), Degrees(View.FeltCelsius)), 16.0, FAAHudPainter::Dim());
	}
	else
	{
		Heading(Painter, Left, MiddleY, ColumnW * 0.4, NSLOCTEXT("AboveAmbient", "Machine_Feels", "The air it feels"));
		DrawFeltScale(Painter, Left, MiddleY + 26.0, ColumnW, View);
		Painter.TextIn(Left, MiddleY + 130.0, ColumnW, HeatText(View), 18.0, FAAHudPainter::Ink());
	}
	DrawGoods(Painter, SecondX, MiddleY, ColumnW, Scene, Rows);
	Y += MiddleHeight;

	// ---- What it could make ----
	if (Choices.Num() > 0)
	{
		Painter.Box(Left, Y, Inner, 1.0, Faint(0.16));
		Heading(Painter, Left, Y + 8.0, Inner, NSLOCTEXT("AboveAmbient", "Machine_Makes", "What it makes"));
		for (int32 Row = 0; Row < Choices.Num(); ++Row)
		{
			DrawChoice(Painter, Left, Y + 36.0 + ChoiceStep * Row, Inner, Row, Choices[Row], Row == Scene.AskedRow ? AskedText(Scene, Row) : FText::GetEmpty(), Cursor, OutButtons);
		}
		Y += ChoicesHeight;
	}

	// ---- Small print ----
	FText Foot;
	if (!bStove)
	{
		// Two texts, and not one with |plural(): that goes by the locale of the PC, which need not be the text's.
		Foot = View.BatchesDone == 1 ? NSLOCTEXT("AboveAmbient", "Machine_OneBatch", "1 batch done")
			: FText::Format(NSLOCTEXT("AboveAmbient", "Machine_Batches", "{0} batches done"), FText::AsNumber(View.BatchesDone));
		if (const FText Inside = View.Inside.ToText(); !Inside.IsEmpty())
		{
			Foot = FText::Format(NSLOCTEXT("AboveAmbient", "Machine_BatchesInside", "{0}.  In it: {1}."), Foot, Inside);
		}
	}
	DrawFoot(Painter, X, Y + 4.0, W, Foot);
	return Area;
}

FBox2D AAPanels::DrawStore(FAAHudPainter& Painter, const FStoreScene& Scene)
{
	using namespace AAMachineWindowParts;

	// Four kinds, side by side.
	struct FKind { FText Name; TArray<FName> Items; };
	const FKind Kinds[] = {
		{ NSLOCTEXT("AboveAmbient", "Kind_Fuel", "Fuel"), { TEXT("timber"), TEXT("charcoal"), TEXT("coal") } },
		{ NSLOCTEXT("AboveAmbient", "Kind_Earth", "Ore and earth"), { TEXT("hematite_ore"), TEXT("crushed_hematite"), TEXT("native_copper"), TEXT("clay"), TEXT("limestone"), TEXT("quicklime"), TEXT("slag") } },
		{ NSLOCTEXT("AboveAmbient", "Kind_Metal", "Metal"), { TEXT("iron_bloom"), TEXT("wrought_iron_bar"), TEXT("soft_copper") } },
		{ NSLOCTEXT("AboveAmbient", "Kind_Parts", "Parts"), { TEXT("brick"), TEXT("iron_plate"), TEXT("iron_rod"), TEXT("copper_wire"), TEXT("frame"), TEXT("coil") } } };
	constexpr double RowHeight = 30.0;
	constexpr double NoteHeight = 20.0;  // under a thing that nothing uses
	auto HeightOf = [&Scene](const FAAGoodsLine& Line) { return RowHeight + (Scene.NoUse.Contains(Line.Item) ? NoteHeight : 0.0); };
	TArray<FAAGoodsLine> Lines[UE_ARRAY_COUNT(Kinds)];
	double Heights[UE_ARRAY_COUNT(Kinds)] = {};
	double Tallest = RowHeight;
	const FAAGoods Goods = Scene.Goods.Whole();
	for (const FAAGoodsLine& Line : Goods.Lines)
	{
		// Something this list does not know yet goes to the parts.
		int32 Kind = UE_ARRAY_COUNT(Kinds) - 1;
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Kinds); ++Index)
		{
			Kind = Kinds[Index].Items.Contains(Line.Item) ? Index : Kind;
		}
		Lines[Kind].Add(Line);
		Heights[Kind] += HeightOf(Line);
		Tallest = FMath::Max(Tallest, Heights[Kind]);
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Kinds); ++Index)
	{
		// In the order of the list, so that a thing keeps its place while others come and go.
		Lines[Index].StableSort([&](const FAAGoodsLine& A, const FAAGoodsLine& B) { return Kinds[Index].Items.IndexOfByKey(A.Item) < Kinds[Index].Items.IndexOfByKey(B.Item); });
	}

	constexpr int32 MostUsers = 10;
	const int32 Shown = FMath::Min(Scene.Users.Num(), MostUsers);
	const double SledgeHeight = Scene.bSledge ? RowHeight + 8.0 : 0.0;
	const double GoodsHeight = 46.0 + Tallest + SledgeHeight + 14.0;
	const double UsersHeight = 40.0 + RowHeight * FMath::Max(1, FMath::DivideAndRoundUp(Shown, 2)) + (Scene.Users.Num() > Shown ? RowHeight : 0.0) + 10.0;
	const double W = FMath::Min(WindowWidth, Painter.Width() - 40.0);
	const double H = 98.0 + GoodsHeight + UsersHeight + 38.0;
	const double X = (Painter.Width() - W) * 0.5;
	double Y = FMath::Max(60.0, 510.0 - H * 0.5);
	const FBox2D Area(FVector2D(X, Y), FVector2D(X + W, Y + H));
	const double Left = X + Pad;
	const double Inner = W - 2.0 * Pad;
	DrawPlate(Painter, X, Y, W, H);
	DrawHead(Painter, X, Y, W - 140.0, EAAPieceType::Store, Scene.Name, Purpose(EAAPieceType::Store));
	Y += 98.0;

	Painter.Box(Left, Y, Inner, 1.0, Faint(0.16));
	constexpr double Between = 30.0;
	const double ColumnW = (Inner - 3.0 * Between) / 4.0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Kinds); ++Index)
	{
		const double ColumnX = Left + Index * (ColumnW + Between);
		Heading(Painter, ColumnX, Y + 12.0, ColumnW, Kinds[Index].Name);
		double Top = Y + 46.0;
		for (const FAAGoodsLine& Line : Lines[Index])
		{
			const FText Quantity = QuantityText(Line.Item, Line.Quantity);
			const double Wide = Painter.TextIn(ColumnX + ColumnW, Top, ColumnW * 0.5, Quantity, 20.0, FAAHudPainter::Ink(), EAAAlign::Right, true);
			Painter.TextIn(ColumnX, Top + 1.0, ColumnW - Wide - 8.0, AAGoods::ItemName(Line.Item, /*bMany*/ true), 18.0, FAAHudPainter::Ink());
			if (Scene.NoUse.Contains(Line.Item))
			{
				Painter.TextIn(ColumnX, Top + 24.0, ColumnW, NSLOCTEXT("AboveAmbient", "Store_NoUse", "nothing uses it yet"), 16.0, FAAHudPainter::Dim());
			}
			Top += HeightOf(Line);
		}
		if (Lines[Index].Num() == 0)
		{
			Painter.TextIn(ColumnX, Top + 1.0, ColumnW, NSLOCTEXT("AboveAmbient", "Store_NothingOfIt", "none"), 18.0, FAAHudPainter::Fade(FAAHudPainter::Dim(), 0.7));
		}
	}
	if (Scene.bSledge)
	{
		Painter.TextIn(Left, Y + 46.0 + Tallest + 8.0, Inner, AANightPanel::SledgeText(/*bWhereTo*/ false), 17.0, FAAHudPainter::Ink());
	}
	Y += GoodsHeight;

	Painter.Box(Left, Y, Inner, 1.0, Faint(0.16));
	Heading(Painter, Left, Y + 10.0, Inner, NSLOCTEXT("AboveAmbient", "Store_Users", "Machines that work from it"));
	const double UserW = (Inner - Between) * 0.5;
	for (int32 Index = 0; Index < Shown; ++Index)
	{
		const FStoreScene::FUser& User = Scene.Users[Index];
		const double UserX = Left + (Index % 2) * (UserW + Between);
		const double Top = Y + 40.0 + RowHeight * (Index / 2);
		Painter.Box(UserX, Top + 7.0, 11.0, 11.0, WorkColor(User.View));
		const double NameWide = Painter.TextIn(UserX + 20.0, Top, UserW * 0.36, User.Name, 18.0, FAAHudPainter::Ink(), EAAAlign::Left, true);
		Painter.TextIn(UserX + 20.0 + NameWide + 12.0, Top + 1.0, UserW - NameWide - 32.0, WorkLine(User.View), 17.0, FAAHudPainter::Dim());
	}
	if (Shown == 0)
	{
		Painter.TextIn(Left, Y + 40.0, Inner, FText::Format(NSLOCTEXT("AboveAmbient", "Store_NoUsers", "None. A machine works from the nearest store within {0} m."), FText::AsNumber(FMath::RoundToInt32(UAAEconomySubsystem::StoreReachMetres))), 18.0, FAAHudPainter::Dim());
	}
	else if (Scene.Users.Num() > Shown)
	{
		Painter.TextIn(Left, Y + 40.0 + RowHeight * FMath::DivideAndRoundUp(Shown, 2), Inner, FText::Format(NSLOCTEXT("AboveAmbient", "Store_MoreUsers", "and {0} more"), FText::AsNumber(Scene.Users.Num() - Shown)), 18.0, FAAHudPainter::Dim());
	}
	Y += UsersHeight;
	DrawFoot(Painter, X, Y + 4.0, W, FText::GetEmpty());
	return Area;
}

// ---------------------------------------------------------------------------------------------
// Asking the game
// ---------------------------------------------------------------------------------------------

FText AAPanels::MachineName(const UWorld& World, int32 PieceId)
{
	// The night's names: a machine keeps its number as long as it stands, here as on the notice board.
	UAANightSubsystem* Night = World.GetSubsystem<UAANightSubsystem>();
	return Night ? Night->GetMachineName(PieceId) : FText::GetEmpty();
}

namespace AAMachineWindowParts
{
	/** What the bridge knows of a kind of machine. It comes from data files that do not change while the game runs. */
	struct FKind
	{
		bool bAsked = false;
		TArray<FAARecipeView> Recipes;
		FAAFireView Fire;
		FAALimitsView Limits;
	};

	const FKind& KindOf(const UWorld& World, EAAPieceType Type)
	{
		static FKind Known[static_cast<int32>(EAAPieceType::Count)];
		static const FKind None;
		const UAAHeatBridgeSubsystem* Heat = World.GetSubsystem<UAAHeatBridgeSubsystem>();
		if (!AABuild::IsMachine(Type) || Heat == nullptr || !Heat->IsReady())
		{
			return None;
		}
		FKind& Kind = Known[static_cast<int32>(Type)];
		if (!Kind.bAsked)
		{
			Kind.bAsked = true;
			Kind.Recipes = Heat->GetRecipesFor(Type);
			Kind.Fire = Heat->GetFireOf(Type);
			Kind.Limits = Heat->GetLimitsOf(Type);
		}
		return Kind;
	}
}

const TArray<FAARecipeView>& AAPanels::RecipesOf(const UWorld& World, EAAPieceType Type)
{
	return AAMachineWindowParts::KindOf(World, Type).Recipes;
}

const FAAFireView& AAPanels::FireOf(const UWorld& World, EAAPieceType Type)
{
	return AAMachineWindowParts::KindOf(World, Type).Fire;
}

const FAALimitsView& AAPanels::LimitsOf(const UWorld& World, EAAPieceType Type)
{
	return AAMachineWindowParts::KindOf(World, Type).Limits;
}

bool AAPanels::GatherMachine(const UWorld& World, int32 PieceId, FMachineScene& Out, bool bWithForecast)
{
	const UAABuildSubsystem* Build = World.GetSubsystem<UAABuildSubsystem>();
	const UAAHeatBridgeSubsystem* Heat = World.GetSubsystem<UAAHeatBridgeSubsystem>();
	const FAAPiece* Piece = Build ? Build->FindPiece(PieceId) : nullptr;
	Out = FMachineScene();
	if (Piece == nullptr || Heat == nullptr || !AABuild::IsMachine(Piece->Type) || !Heat->GetMachineView(PieceId, Out.View))
	{
		return false;
	}
	Out.View.PieceId = PieceId;
	Out.View.Type = Piece->Type;
	Out.Name = MachineName(World, PieceId);
	Out.Recipes = RecipesOf(World, Piece->Type);
	Out.Held = HeldIn(World, Out);
	if (const UAATimeOfDaySubsystem* Clock = World.GetSubsystem<UAATimeOfDaySubsystem>())
	{
		Out.ClockHours = Clock->GetHours();
	}
	const FAAPiece* Store = Out.View.StorePieceId != 0 ? Build->FindPiece(Out.View.StorePieceId) : nullptr;
	if (Store == nullptr)
	{
		Out.View.StorePieceId = 0;
		return true;
	}
	Heat->GetStoreGoods(Store->Id, Out.Store);
	auto Middle = [](const FAAPiece& Of) { const FAAGridBox Cells = AABuild::GetCells(Of); return FVector2D(Cells.Min.X + Cells.Max.X, Cells.Min.Y + Cells.Max.Y) * 0.5; };
	Out.StoreMetres = FVector2D::Distance(Middle(*Piece), Middle(*Store));

	// How long the fuel lasts depends on every fire that burns from the same store, and a bloomery's ore on the crushers there too.
	// The others need no such line: what a kiln fires is a choice of the day, and the rest is made next door, batch by batch.
	if (bWithForecast && AAFuel::IsLit(Out.View))
	{
		const bool bOre = Piece->Type == EAAPieceType::Bloomery;
		TArray<AAFuel::FFire, TInlineAllocator<8>> Fires;
		TArray<AAFuel::FMaker, TInlineAllocator<4>> Crushers;
		Fires.Add({ Out.View, &FireOf(World, Piece->Type), Out.Recipes });
		for (const FAAPiece& Other : Build->GetPieces())
		{
			FAAMachineView View;
			if (Other.Id != PieceId && FuelsOf(Other.Type).Num() > 0 && Heat->GetMachineView(Other.Id, View) && View.StorePieceId == Store->Id && AAFuel::IsLit(View))
			{
				Fires.Add({ MoveTemp(View), &FireOf(World, Other.Type), RecipesOf(World, Other.Type) });
			}
			else if (bOre && Other.Type == EAAPieceType::Crusher && Heat->GetMachineView(Other.Id, View) && View.StorePieceId == Store->Id)
			{
				Crushers.Add({ MoveTemp(View), RecipesOf(World, Other.Type) });
			}
		}
		Out.Lasts = AAFuel::Forecast(Out.Store, Fires, 0);
		Out.OreLasts = bOre ? AAFuel::ForecastGoods(Out.Store, Fires, 0, Crushers) : AAFuel::FForecast();
		Out.HotSeconds = SecondsUntilHot(World, Out);
	}
	return true;
}

bool AAPanels::FMachineWatch::Look(const UWorld& World, int32 PieceId, double NowSeconds, FMachineScene& Out)
{
	const UAABuildSubsystem* Build = World.GetSubsystem<UAABuildSubsystem>();
	const UAAHeatBridgeSubsystem* Heat = World.GetSubsystem<UAAHeatBridgeSubsystem>();
	if (!GatherMachine(World, PieceId, Out, /*bWithForecast*/ false))
	{
		return false;
	}
	const double Sim = static_cast<double>(Heat->GetStepCount()) * Heat->GetStepSeconds();
	const FAAMachineView& Now = Out.View;
	const FAAMachineView& Before = Then.View;
	const bool bSame = TimesForetold > 0 && Before.PieceId == PieceId && ThenRevision == Build->GetRevision() && Now.Work == Before.Work && Now.bOn == Before.bOn
		&& Now.Recipe == Before.Recipe && Now.Recipes == Before.Recipes && Now.StorePieceId == Before.StorePieceId && Sim >= ThenSim;
	if (bSame && NowSeconds >= ThenSeconds && NowSeconds - ThenSeconds < SecondsBetween)
	{
		const double Passed = Sim - ThenSim;
		auto Later = [Passed](AAFuel::FForecast Of) { Of.Seconds = Of.bLonger ? Of.Seconds : FMath::Max(0.0, Of.Seconds - Passed); return Of; };
		Out.Lasts = Later(Then.Lasts);
		Out.OreLasts = Later(Then.OreLasts);
		Out.HotSeconds = Then.HotSeconds < 0.0 ? -1.0 : FMath::Max(0.0, Then.HotSeconds - Passed);
		return true;
	}
	GatherMachine(World, PieceId, Out);
	++TimesForetold;
	Then = Out;
	ThenSeconds = NowSeconds;
	ThenSim = Sim;
	ThenRevision = Build->GetRevision();
	return true;
}

double AAPanels::SecondsUntilHot(const UWorld& World, const FMachineScene& Scene)
{
	const FAAMachineView& View = Scene.View;
	if (View.Work != EAAWork::HeatingUp || View.HearthCelsius >= View.WindowLowCelsius)
	{
		return -1.0;  // it is hot, or cools down to a recipe that wants less
	}
	const double Seconds = AAFuel::SecondsToHeat(FireOf(World, View.Type), View.WindowLowCelsius, View.HearthCelsius, View.BodyCelsius);
	const bool bOre = Scene.OreLasts.Fuel.IsNone() || Scene.OreLasts.bLonger || Scene.OreLasts.Seconds >= Seconds;
	return bOre && !Scene.Lasts.Fuel.IsNone() && (Scene.Lasts.bLonger || Scene.Lasts.Seconds >= Seconds) ? Seconds : -1.0;
}

AAFuel::FHeld AAPanels::HeldIn(const UWorld& World, const FMachineScene& Scene)
{
	const FAARecipeView* Recipe = AAMachineWindowParts::ShownRecipe(Scene);
	return Recipe && Scene.View.bHasHearth ? AAFuel::HeldFor(FireOf(World, Scene.View.Type), Scene.View, *Recipe) : AAFuel::FHeld();
}

TArray<FName> AAPanels::NoUseOf(const UWorld& World, const FAAGoods& Goods)
{
	// Everything that something takes. It comes from data that does not change while the game runs.
	static TSet<FName> Used;
	if (Used.Num() == 0)
	{
		for (int32 Index = 0; Index < static_cast<int32>(EAAPieceType::Count); ++Index)
		{
			const EAAPieceType Type = static_cast<EAAPieceType>(Index);
			FAAGoods Takes = UAAEconomySubsystem::PriceOf(Type);
			for (const FAARecipeView& Recipe : RecipesOf(World, Type))
			{
				Takes.Add(Recipe.In);
			}
			for (const FAAFireView::FFuel& Fuel : FireOf(World, Type).Fuels)
			{
				Takes.Add(Fuel.Item, 1.0);
			}
			for (const FAAGoodsLine& Line : Takes.Lines)
			{
				Used.Add(Line.Item);
			}
		}
	}
	TArray<FName> Result;
	for (const FAAGoodsLine& Line : Goods.Lines)
	{
		if (!Used.Contains(Line.Item) && !FAAOrderBook::AsksFor(Line.Item))
		{
			Result.Add(Line.Item);
		}
	}
	return Result;
}

bool AAPanels::GatherStore(const UWorld& World, int32 PieceId, FStoreScene& Out)
{
	const UAABuildSubsystem* Build = World.GetSubsystem<UAABuildSubsystem>();
	const UAAHeatBridgeSubsystem* Heat = World.GetSubsystem<UAAHeatBridgeSubsystem>();
	const FAAPiece* Piece = Build ? Build->FindPiece(PieceId) : nullptr;
	Out = FStoreScene();
	if (Piece == nullptr || Heat == nullptr || Piece->Type != EAAPieceType::Store || !Heat->GetStoreGoods(PieceId, Out.Goods))
	{
		return false;
	}
	Out.Name = AABuild::DisplayName(EAAPieceType::Store);
	Out.NoUse = NoUseOf(World, Out.Goods);
	const UAAEconomySubsystem* Economy = World.GetSubsystem<UAAEconomySubsystem>();
	Out.bSledge = Economy && Economy->GetStationStore() == PieceId;
	for (const FAAPiece& Other : Build->GetPieces())
	{
		FStoreScene::FUser User;
		if (AABuild::IsMachine(Other.Type) && Heat->GetMachineView(Other.Id, User.View) && User.View.StorePieceId == PieceId)
		{
			User.View.Type = Other.Type;
			User.Name = MachineName(World, Other.Id);
			Out.Users.Add(User);
		}
	}
	return true;
}

namespace AAMachineWindowParts
{
	/** What both windows share: which piece they are about, and when they close. */
	class FPieceWindow : public FAAHudWindow
	{
	public:
		FPieceWindow() = default;
		FPieceWindow(AAAPlayerController& InPlayer, int32 InPieceId) : Player(&InPlayer), PieceId(InPieceId) {}

		virtual FName GetId() const override { return TEXT("Machine"); }
		virtual bool WantsToClose() const override
		{
			if (PieceId == 0)
			{
				return false;  // a made-up one stays
			}
			const UWorld* World = GetWorld();
			const UAABuildSubsystem* Build = World ? World->GetSubsystem<UAABuildSubsystem>() : nullptr;
			const FAAPiece* Piece = Build ? Build->FindPiece(PieceId) : nullptr;
			const AAAPlayerCharacter* Avatar = Player.IsValid() ? Cast<AAAPlayerCharacter>(Player->GetPawn()) : nullptr;
			if (Piece == nullptr || Avatar == nullptr)
			{
				return true;
			}
			// From the eye to the nearest point of the piece, as E measures. A flue may stand 1 m above its cells.
			FVector Eye;
			FVector Direction;
			Avatar->GetAim(Eye, Direction);
			const FAAGridBox Cells = AABuild::GetCells(*Piece);
			const FBox Body(FVector(Cells.Min), FVector(Cells.Max) + FVector(0.0, 0.0, 1.0));
			return FMath::Sqrt(Body.ComputeSquaredDistanceToPoint(AABuild::WorldToGrid(Eye))) > CloseMetres;
		}
		/** Inside it a click is always used up; beside it, it closes the window. */
		virtual bool Click(const FVector2D& At) override { return Area.bIsValid && Area.IsInside(At); }

	protected:
		UWorld* GetWorld() const { return Player.IsValid() ? Player->GetWorld() : nullptr; }

		TWeakObjectPtr<AAAPlayerController> Player;
		int32 PieceId = 0;
		FBox2D Area = FBox2D(ForceInit);
	};

	class FMachineWindow final : public FPieceWindow
	{
	public:
		FMachineWindow(AAAPlayerController& InPlayer, int32 InPieceId) : FPieceWindow(InPlayer, InPieceId) { Refresh(); }
		explicit FMachineWindow(const FMachineScene& InScene) : Scene(InScene) { Asked = { Scene.AskedRow, Scene.bAskedByClick }; }

		virtual void Draw(FAAHudPainter& Painter, const FVector2D& Cursor) override
		{
			Refresh();
			Buttons.Reset();
			Area = DrawMachine(Painter, Scene, Cursor, Buttons);
		}

		virtual bool Key(const FKey& Key) override
		{
			static const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine };
			static const FKey NumPad[] = { EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree, EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadSix, EKeys::NumPadSeven, EKeys::NumPadEight, EKeys::NumPadNine };
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Digits); ++Index)
			{
				if (Key == Digits[Index] || Key == NumPad[Index])
				{
					Do(Index, /*bByClick*/ false);
					return true;  // also a number without a row: it must not pick a tool behind the window
				}
			}
			if (Key == EKeys::X)
			{
				Do(SwitchAction, /*bByClick*/ false);
				return true;
			}
			return false;
		}

		virtual bool Click(const FVector2D& At) override
		{
			for (const FButton& Button : Buttons)
			{
				if (Button.Area.IsInside(At))
				{
					Do(Button.Action, /*bByClick*/ true);
					return true;
				}
			}
			return FPieceWindow::Click(At);
		}

	private:
		/** A choice that waits for its second press. */
		struct FAsked
		{
			int32 Row = INDEX_NONE;
			bool bByClick = false;
			double At = 0.0;        // real seconds, when it was made
			int64 BatchesDone = 0;  // of the machine then: the batch in hand was the next
		};

		void Refresh()
		{
			const UWorld* World = GetWorld();
			if (World == nullptr)
			{
				return;
			}
			const double Now = World->GetRealTimeSeconds();
			Watch.Look(*World, PieceId, Now, Scene);
			if (Asked.Row != INDEX_NONE)
			{
				const TArray<FChoice> Choices = ChoicesOf(Scene);
				if (!Choices.IsValidIndex(Asked.Row) || Now - Asked.At > AskedSeconds)
				{
					Asked = FAsked();
				}
				else if (Scene.View.BatchesDone != Asked.BatchesDone || !GivesBatchBack(Scene, Choices[Asked.Row]))
				{
					// The batch is done meanwhile. Nothing is lost any more, and what was chosen begins.
					Choose(Choices[Asked.Row]);
					Watch.Look(*World, PieceId, Now, Scene);
				}
			}
			ShowAsked();
		}

		void Do(int32 Action, bool bByClick)
		{
			Refresh();
			const UWorld* World = GetWorld();
			const TArray<FChoice> Choices = ChoicesOf(Scene);
			if (Action == SwitchAction)
			{
				Asked = FAsked();
				Scene.View.bOn = !Scene.View.bOn;
				if (UAAHeatBridgeSubsystem* Heat = World ? World->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr)
				{
					Heat->SetMachineOn(PieceId, Scene.View.bOn);
				}
			}
			else if (Choices.IsValidIndex(Action))
			{
				// The same choice again changes nothing: the batch in hand goes on.
				const bool bNew = Choices[Action].Recipes != Scene.View.Recipes;
				const double Now = World ? World->GetRealTimeSeconds() : 0.0;
				if (!bNew)
				{
					Asked = FAsked();
				}
				else if (!GivesBatchBack(Scene, Choices[Action]))
				{
					Choose(Choices[Action]);
				}
				else if (Asked.Row != Action)
				{
					Asked = { Action, bByClick, Now, Scene.View.BatchesDone };
				}
				else if (World == nullptr || Now - Asked.At >= SecondPressAfter)
				{
					Choose(Choices[Action]);
				}
			}
			ShowAsked();
		}

		void Choose(const FChoice& Choice)
		{
			Asked = FAsked();
			Scene.View.Recipes = Choice.Recipes;
			if (UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr)
			{
				Heat->SetRecipes(PieceId, Choice.Recipes);
			}
		}

		void ShowAsked()
		{
			Scene.AskedRow = Asked.Row;
			Scene.bAskedByClick = Asked.bByClick;
		}

		/** Sooner than this a second press is the other half of a double click: nobody has read yet what it would do. */
		static constexpr double SecondPressAfter = 1.0 / 3.0;

		FAsked Asked;
		FMachineScene Scene;
		FMachineWatch Watch;
		TArray<FButton> Buttons;
	};

	class FStoreWindow final : public FPieceWindow
	{
	public:
		FStoreWindow(AAAPlayerController& InPlayer, int32 InPieceId) : FPieceWindow(InPlayer, InPieceId) {}
		explicit FStoreWindow(const FStoreScene& InScene) : Scene(InScene) {}

		virtual void Draw(FAAHudPainter& Painter, const FVector2D& /*Cursor*/) override
		{
			if (const UWorld* World = GetWorld())
			{
				GatherStore(*World, PieceId, Scene);
			}
			Area = DrawStore(Painter, Scene);
		}

	private:
		FStoreScene Scene;
	};
}

TSharedRef<FAAHudWindow> AAPanels::MakeWindow(const FMachineScene& Scene)
{
	return MakeShared<AAMachineWindowParts::FMachineWindow>(Scene);
}

TSharedRef<FAAHudWindow> AAPanels::MakeWindow(const FStoreScene& Scene)
{
	return MakeShared<AAMachineWindowParts::FStoreWindow>(Scene);
}

TSharedRef<FAAHudWindow> AAGameWindows::MakeMachineWindow(AAAPlayerController& Player, int32 PieceId)
{
	const UAABuildSubsystem* Build = Player.GetWorld() ? Player.GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	const FAAPiece* Piece = Build ? Build->FindPiece(PieceId) : nullptr;
	if (Piece && Piece->Type == EAAPieceType::Store)
	{
		return MakeShared<AAMachineWindowParts::FStoreWindow>(Player, PieceId);
	}
	return MakeShared<AAMachineWindowParts::FMachineWindow>(Player, PieceId);
}
