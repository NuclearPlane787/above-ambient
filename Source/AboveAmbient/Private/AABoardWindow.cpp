#include "AAGameWindows.h"

#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AANightPanel.h"
#include "AANightSubsystem.h"
#include "AAPanels.h"
#include "AAPlayerController.h"
#include "AATimeOfDaySubsystem.h"
#include "Engine/World.h"

namespace
{
	constexpr double BoardWidest = 1560.0;
	constexpr double BoardTallest = 1080.0 - 24.0 - AAPanels::WindowTop;
	constexpr double BoardPad = 34.0;
	constexpr double BoardGap = 24.0;      // between its three parts
	constexpr double VerdictHead = 118.0;  // the verdict and its numbers, above what went wrong
	constexpr double VerdictTallest = 300.0;
	constexpr double VerdictLowest = 180.0;
	constexpr double NightRowTall = 30.0;
	constexpr double OrdersTall = 226.0;
	constexpr double StripsHead = 30.0;    // the line above the strips
	constexpr double StripsFoot = 46.0;    // the hours below them
	constexpr double RowTallest = 34.0;
	constexpr double RowLowest = 20.0;
	constexpr double NameWide = 140.0;     // left of a strip
	constexpr double LowWide = 172.0;      // right of it
	constexpr double BoardSmall = 16.0;     // nothing smaller: on a screen 720 high the spaces between words would close up
	constexpr double BoardBody = 20.0;

	const FLinearColor BoardTrack(1.0f, 1.0f, 1.0f, 0.07f);
	const FLinearColor BoardLine(1.0f, 1.0f, 1.0f, 0.16f);

	/** The colour of a machine at this speed: well at the speed the test asks for, else by what slows it. */
	FLinearColor BoardSpeedColor(double Speed, bool bHot)
	{
		return Speed >= AANight::LeastSpeed ? FAAHudPainter::Good() : bHot ? FAAHudPainter::Hot() : FAAHudPainter::Cold();
	}

	FLinearColor BoardAlpha(const FLinearColor& Color, float Alpha)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Alpha);
	}

	/**
	 * The notice board in the station: how the last night went, the survey's order, what the survey said,
	 * and the nights before; a click on one of those shows it. It says what happened, never what to do.
	 */
	class FAABoardWindow final : public FAAHudWindow
	{
	public:
		explicit FAABoardWindow(UAANightSubsystem* InNight) : Night(InNight) {}

		virtual FName GetId() const override { return TEXT("Board"); }
		virtual bool WantsToClose() const override { return !Night.IsValid(); }

		virtual void Draw(FAAHudPainter& Painter, const FVector2D& Cursor) override
		{
			const UAANightSubsystem* Source = Night.Get();
			if (Source == nullptr)
			{
				return;
			}
			Buttons.Reset();
			const FAANightResult* Shown = FindShown(*Source);
			const TArray<const FAANightStrip*> Strips = Shown ? StripsToShow(*Shown) : TArray<const FAANightStrip*>();
			const double Wide = FMath::Min(BoardWidest, Painter.Width() - 48.0);
			const double Inner = Wide - 2.0 * BoardPad;
			const double ListWide = FMath::Min(470.0, Inner * 0.36);
			const double VerdictWide = Inner - ListWide - 40.0;
			const double VerdictTall = VerdictTallOf(Painter, *Source, Shown, VerdictWide);
			// As tall as it needs to be; with many machines their strips get lower.
			const double Fixed = 2.0 * BoardPad + VerdictTall + BoardGap + OrdersTall;
			const double StripsFixed = StripsHead + StripsFoot + BoardGap;
			const double RowTall = FMath::Clamp((BoardTallest - Fixed - StripsFixed) / (1 + Strips.Num()), RowLowest, RowTallest);
			const double Tall = Fixed + (Shown ? StripsFixed + RowTall * (1 + Strips.Num()) : StripsFoot + BoardGap);
			const double X = (Painter.Width() - Wide) * 0.5;
			double Y = FMath::Max((Painter.Height() - Tall) * 0.5, AAPanels::WindowTop);
			Area = FBox2D(FVector2D(X, Y), FVector2D(X + Wide, Y + Tall));
			Painter.Box(X, Y, Wide, Tall, BoardAlpha(FAAHudPainter::Panel(), 0.93f));
			Painter.Frame(X, Y, Wide, Tall, 1.5, BoardLine);

			const double Left = X + BoardPad;
			Y += BoardPad;
			if (Shown)
			{
				DrawVerdict(Painter, *Source, *Shown, Left, Y, VerdictWide, VerdictTall);
			}
			else
			{
				DrawWhatIsAsked(Painter, Left, Y, VerdictWide);
			}
			DrawNights(Painter, *Source, Shown, Left + Inner - ListWide, Y, ListWide, VerdictTall, Cursor);
			Y += VerdictTall + BoardGap;
			if (Shown)
			{
				DrawStrips(Painter, *Shown, Strips, Left, Y, Inner, RowTall, /*bByDay*/ Source->GetTonight() == nullptr);
				Y += StripsHead + RowTall * (1 + Strips.Num()) + StripsFoot + BoardGap;
			}
			else
			{
				// How cold the night will be is good to know before one builds.
				DrawHours(Painter, NSLOCTEXT("AboveAmbient", "Board_OutdoorsTonight", "Outdoors tonight"), Left, Y, Inner, FAAHudPainter::Ink());
				Y += StripsFoot + BoardGap;
			}
			Painter.Box(Left, Y - BoardGap * 0.5, Inner, 1.0, BoardLine);
			const double Half = Inner * 0.46;
			DrawOrder(Painter, *Source, Left, Y, Half);
			DrawSaid(Painter, *Source, Left + Half + 50.0, Y, Inner - Half - 50.0);
			Painter.Text(Left, Area.Max.Y - 28.0, AANightPanel::SledgeText(/*bWhereTo*/ true), BoardSmall, FAAHudPainter::Ink());
			AAPanels::DrawClose(Painter, Left + Inner, Area.Max.Y - 28.0);
		}

		virtual bool Click(const FVector2D& At) override
		{
			for (const FButton& Button : Buttons)
			{
				if (Button.Area.IsInside(At))
				{
					ChosenDay = Button.Day;
				}
			}
			return Area.bIsValid && Area.IsInside(At);
		}

	private:
		/** The night that was clicked; else the last one that is over; else the first one, under way; or none yet. */
		const FAANightResult* FindShown(const UAANightSubsystem& Source) const
		{
			const TArray<FAANightResult>& Nights = Source.GetNights();
			const FAANightResult* Tonight = Source.GetTonight();
			if (Tonight && Tonight->Day == ChosenDay)
			{
				return Tonight;
			}
			const FAANightResult* Chosen = Nights.FindByPredicate([this](const FAANightResult& Candidate) { return Candidate.Day == ChosenDay; });
			return Chosen ? Chosen : Nights.Num() > 0 ? &Nights.Last() : Tonight;
		}

		/**
		 * The height of the upper part: room for what went wrong in any night one can click on, so that the
		 * rows stay where they are while one clicks through them.
		 */
		static double VerdictTallOf(const FAAHudPainter& Painter, const UAANightSubsystem& Source, const FAANightResult* Shown, double Wide)
		{
			int32 Lines = 1;
			for (const FAANightResult& Each : Source.GetNights())
			{
				Lines = FMath::Max(Lines, Each.Lines.Num());
			}
			if (Shown)
			{
				int32 Broken = 0;
				for (const FText& Line : LinesOf(*Shown))
				{
					Broken += AANightPanel::BreakLines(Painter, Line, BoardBody, Wide - 22.0).Num();
				}
				Lines = FMath::Max(Lines, Broken);
			}
			const int32 Rows = Source.GetNights().Num() + (Source.GetTonight() ? 1 : 0);
			const double Needed = Shown == nullptr ? 256.0 : FMath::Max(VerdictHead + Lines * FAAHudPainter::LineHeight(BoardBody), 28.0 + Rows * NightRowTall);
			return FMath::Clamp(Needed, VerdictLowest, VerdictTallest);
		}

		/** What is said of a night: what went wrong; of one under way also how long it still goes on. */
		static TArray<FText> LinesOf(const FAANightResult& Shown)
		{
			if (Shown.bOver)
			{
				return Shown.Lines;
			}
			const int32 Minutes = FMath::Max(0, FMath::CeilToInt32((AANight::LengthHours - Shown.SoFarHours) * 60.0 - 1.0e-4));
			const FText Now = AANight::ClockText(AANight::FromHour + Shown.SoFarHours);
			TArray<FText> Lines = { Minutes >= 60
				? FText::Format(NSLOCTEXT("AboveAmbient", "Board_ToGo", "It is {0}: {1} h {2} min to go."), Now, FText::AsNumber(Minutes / 60), FText::AsNumber(Minutes % 60))
				: FText::Format(NSLOCTEXT("AboveAmbient", "Board_MinutesToGo", "It is {0}: {1} min to go."), Now, FText::AsNumber(Minutes)) };
			Lines.Append(AANight::WhatWentWrong(Shown));
			return Lines;
		}

		/** What was taken down before it had any work took no part in the night: its row would only make one ask why it is there. */
		static bool TookPart(const FAANightStrip& Strip) { return Strip.bWorked || Strip.GoneHours < 0.0; }

		/** All strips, or, if there are too many, those that went lowest; in the order the machines came. */
		static TArray<const FAANightStrip*> StripsToShow(const FAANightResult& Shown)
		{
			TArray<const FAANightStrip*> Strips;
			for (const FAANightStrip& Strip : Shown.Strips)
			{
				if (TookPart(Strip))
				{
					Strips.Add(&Strip);
				}
			}
			const double Room = BoardTallest - 2.0 * BoardPad - VerdictTallest - OrdersTall - 2.0 * BoardGap - StripsHead - StripsFoot;
			const int32 Most = FMath::Max(1, FMath::FloorToInt32(Room / RowLowest) - 1);
			if (Strips.Num() > Most)
			{
				Strips.StableSort([](const FAANightStrip& A, const FAANightStrip& B) { return A.LowestSpeed < B.LowestSpeed; });
				Strips.SetNum(Most);
				Strips.StableSort([](const FAANightStrip& A, const FAANightStrip& B) { return &A < &B; });
			}
			return Strips;
		}

		static FText NightName(const FAANightResult& Which)
		{
			return FText::Format(NSLOCTEXT("AboveAmbient", "Board_Night", "Night {0}"), FText::AsNumber(Which.Day));
		}

		void DrawVerdict(FAAHudPainter& Painter, const UAANightSubsystem& Source, const FAANightResult& Shown, double X, double Y, double Wide, double Tall) const
		{
			const bool bLast = Source.GetNights().Num() > 0 && &Source.GetNights().Last() == &Shown;
			Painter.Text(X, Y, FText::Format(!Shown.bOver ? NSLOCTEXT("AboveAmbient", "Board_Tonight", "Tonight ({0}), from {1} to {2}")
				: bLast ? NSLOCTEXT("AboveAmbient", "Board_LastNight", "Last night ({0}), from {1} to {2}")
				: NSLOCTEXT("AboveAmbient", "Board_EarlierNight", "{0}, from {1} to {2}"), NightName(Shown), AANight::ClockText(AANight::FromHour), AANight::ClockText(AANight::ToHour)),
				BoardSmall, FAAHudPainter::Dim());

			// Pass or fail in one glance: a sign and a word.
			const FLinearColor Color = !Shown.bOver ? FAAHudPainter::Accent() : Shown.bPassed ? FAAHudPainter::Good() : FAAHudPainter::Hot();
			const FVector2D Sign(X, Y + 38.0);
			if (!Shown.bOver)
			{
				Painter.Frame(Sign.X + 3.0, Sign.Y + 3.0, 34.0, 34.0, 5.0, Color);
			}
			else if (Shown.bPassed)
			{
				Painter.Line(Sign + FVector2D(2.0, 22.0), Sign + FVector2D(15.0, 36.0), 7.0, Color);
				Painter.Line(Sign + FVector2D(14.0, 36.0), Sign + FVector2D(40.0, 4.0), 7.0, Color);
			}
			else
			{
				Painter.Line(Sign + FVector2D(4.0, 4.0), Sign + FVector2D(37.0, 37.0), 7.0, Color);
				Painter.Line(Sign + FVector2D(37.0, 4.0), Sign + FVector2D(4.0, 37.0), 7.0, Color);
			}
			Painter.Text(X + 56.0, Y + 26.0, !Shown.bOver ? NSLOCTEXT("AboveAmbient", "Board_UnderWay", "Under way")
				: Shown.bPassed ? NSLOCTEXT("AboveAmbient", "Board_Passed", "Passed") : NSLOCTEXT("AboveAmbient", "Board_Failed", "Not passed"), 44.0, Color, EAAAlign::Left, true);

			// The three numbers with what was asked.
			const TArray<AANightPanel::FScore> Scores = AANightPanel::ScoresOf(Shown);
			const double Column = (Wide - 350.0) / 3.0;
			for (int32 Index = 0; Index < Scores.Num(); ++Index)
			{
				const double At = X + 350.0 + Index * Column;
				Painter.Text(At, Y + 14.0, Scores[Index].Name, BoardSmall, FAAHudPainter::Dim());
				Painter.Text(At, Y + 32.0, Scores[Index].Value, 30.0, Scores[Index].Color, EAAAlign::Left, true);
				Painter.Text(At, Y + 72.0, Scores[Index].Asked, BoardSmall, FAAHudPainter::Dim());
			}

			// What went wrong, the first thing first.
			double Top = Y + VerdictHead;
			for (const FText& Line : LinesOf(Shown))
			{
				const TArray<FText> Broken = AANightPanel::BreakLines(Painter, Line, BoardBody, Wide - 22.0);
				if (Top + Broken.Num() * FAAHudPainter::LineHeight(BoardBody) > Y + Tall + 4.0)
				{
					break;
				}
				Painter.Box(X + 2.0, Top + 11.0, 7.0, 7.0, Color);
				Top += AANightPanel::DrawLines(Painter, X + 22.0, Top, Broken, BoardBody, FAAHudPainter::Ink());
			}
		}

		void DrawWhatIsAsked(FAAHudPainter& Painter, double X, double Y, double Wide) const
		{
			Painter.Text(X, Y, NSLOCTEXT("AboveAmbient", "Board_Test", "The night's test"), 30.0, FAAHudPainter::Ink(), EAAAlign::Left, true);
			const TArray<FText> Asked = AANight::WhatIsAsked();
			double Top = Y + 58.0;
			for (int32 Index = 0; Index < Asked.Num(); ++Index)
			{
				const double Indent = Index == 0 ? 0.0 : 22.0;
				if (Index > 0)
				{
					Painter.Box(X + 2.0, Top + 11.0, 7.0, 7.0, FAAHudPainter::Accent());
				}
				Top += AANightPanel::DrawLines(Painter, X + Indent, Top, AANightPanel::BreakLines(Painter, Asked[Index], BoardBody, Wide - Indent), BoardBody, FAAHudPainter::Ink()) + 8.0;
			}
			Painter.Text(X, Top + 12.0, NSLOCTEXT("AboveAmbient", "Board_NoNightYet", "No night has been judged yet. In the morning the result is here."), BoardBody, FAAHudPainter::Dim());
		}

		/** The nights in short, the latest first. Each is a button. */
		void DrawNights(FAAHudPainter& Painter, const UAANightSubsystem& Source, const FAANightResult* Shown, double X, double Y, double Wide, double Tall, const FVector2D& Cursor)
		{
			Painter.Text(X + 12.0, Y, NSLOCTEXT("AboveAmbient", "Board_Nights", "Nights"), BoardSmall, FAAHudPainter::Dim());
			if (const int32 Judged = Source.GetNightBook().CountJudged())
			{
				Painter.Text(X + Wide * 0.27, Y, FText::Format(NSLOCTEXT("AboveAmbient", "Board_CountPassed", "{0} of {1} passed"),
					FText::AsNumber(Source.GetNightBook().CountPassed()), FText::AsNumber(Judged)), BoardSmall, FAAHudPainter::Dim());
			}
			Painter.Text(X + Wide * 0.72, Y, NSLOCTEXT("AboveAmbient", "Night_Iron", "Iron"), BoardSmall, FAAHudPainter::Dim(), EAAAlign::Right);
			Painter.Text(X + Wide - 12.0, Y, NSLOCTEXT("AboveAmbient", "Night_Frames", "Frames"), BoardSmall, FAAHudPainter::Dim(), EAAAlign::Right);
			TArray<const FAANightResult*> Rows;
			if (Source.GetTonight())
			{
				Rows.Add(Source.GetTonight());
			}
			for (int32 Index = Source.GetNights().Num() - 1; Index >= 0; --Index)
			{
				Rows.Add(&Source.GetNights()[Index]);
			}
			double Top = Y + 28.0;
			if (Rows.Num() == 0)
			{
				Painter.Text(X + 12.0, Top + 2.0, NSLOCTEXT("AboveAmbient", "Board_NoNights", "none yet"), BoardBody, FAAHudPainter::Dim());
			}
			const int32 Most = FMath::FloorToInt32((Tall - 28.0) / NightRowTall);
			for (int32 Index = 0; Index < FMath::Min(Rows.Num(), Most); ++Index)
			{
				const FAANightResult& Row = *Rows[Index];
				const FBox2D RowArea(FVector2D(X, Top), FVector2D(X + Wide, Top + NightRowTall));
				if (&Row == Shown)
				{
					Painter.Box(X, Top, Wide, NightRowTall, FLinearColor(1.0f, 1.0f, 1.0f, 0.10f));
					Painter.Box(X, Top, 3.0, NightRowTall, FAAHudPainter::Accent());
				}
				else if (RowArea.IsInside(Cursor))
				{
					Painter.Box(X, Top, Wide, NightRowTall, FLinearColor(1.0f, 1.0f, 1.0f, 0.05f));
				}
				const FLinearColor Color = !Row.bOver ? FAAHudPainter::Accent() : Row.bPassed ? FAAHudPainter::Good() : FAAHudPainter::Hot();
				Painter.Text(X + 12.0, Top, Row.bOver ? NightName(Row) : NSLOCTEXT("AboveAmbient", "Board_TonightShort", "Tonight"), BoardBody, FAAHudPainter::Ink());
				Painter.Text(X + Wide * 0.27, Top, !Row.bOver ? NSLOCTEXT("AboveAmbient", "Board_SoFar", "so far")
					: Row.bPassed ? NSLOCTEXT("AboveAmbient", "Board_PassedShort", "passed") : NSLOCTEXT("AboveAmbient", "Board_FailedShort", "not passed"), BoardBody, Color);
				Painter.Text(X + Wide * 0.72, Top, AANight::PercentText(Row.IronShare), BoardBody, FAAHudPainter::Ink(), EAAAlign::Right);
				Painter.Text(X + Wide - 12.0, Top, FText::AsNumber(Row.Frames), BoardBody, FAAHudPainter::Ink(), EAAAlign::Right);
				Buttons.Add({ RowArea, Row.Day });
				Top += NightRowTall;
			}
		}

		/**
		 * Iron and every machine over the night, as wide as the night, with the hours and the air outside below. By day that
		 * row is looked at for the night to come, as on the arrival: then it says that this one will be the same.
		 */
		void DrawStrips(FAAHudPainter& Painter, const FAANightResult& Shown, const TArray<const FAANightStrip*>& Strips, double X, double Y, double Wide, double RowTall, bool bByDay) const
		{
			const double StripX = X + NameWide;
			const double StripWide = Wide - NameWide - LowWide;
			auto XOf = [StripX, StripWide](double HoursIntoNight) { return StripX + StripWide * FMath::Clamp(HoursIntoNight / AANight::LengthHours, 0.0, 1.0); };
			const double Rows = Y + StripsHead;
			const double Bottom = Rows + RowTall * (1 + Strips.Num());

			// What the colours mean, and how many machines there was no room for.
			double At = StripX;
			const TPair<FLinearColor, FText> Keys[] = {
				{ FAAHudPainter::Good(), NSLOCTEXT("AboveAmbient", "Board_KeyWork", "at work: the higher, the faster") },
				{ FAAHudPainter::Cold(), FText::Format(NSLOCTEXT("AboveAmbient", "Board_KeyCold", "too cold, below {0}"), AANight::PercentText(AANight::LeastSpeed)) },
				{ FAAHudPainter::Hot(), FText::Format(NSLOCTEXT("AboveAmbient", "Board_KeyHot", "too hot, below {0}"), AANight::PercentText(AANight::LeastSpeed)) },
				{ BoardAlpha(FLinearColor::White, 0.18f), NSLOCTEXT("AboveAmbient", "Board_KeyIdle", "nothing to do") } };
			for (const TPair<FLinearColor, FText>& Key : Keys)
			{
				Painter.Box(At, Y + 5.0, 13.0, 13.0, Key.Key);
				At += 21.0 + Painter.Text(At + 21.0, Y, Key.Value, BoardSmall, FAAHudPainter::Dim()) + 28.0;
			}
			int32 TookPartInAll = 0;
			for (const FAANightStrip& Strip : Shown.Strips)
			{
				TookPartInAll += TookPart(Strip) ? 1 : 0;
			}
			if (const int32 NotShown = TookPartInAll - Strips.Num(); NotShown > 0)
			{
				Painter.Text(X + Wide, Y, NotShown == 1 ? NSLOCTEXT("AboveAmbient", "Board_OneNotShown", "1 faster machine not shown")
					: FText::Format(NSLOCTEXT("AboveAmbient", "Board_NotShown", "{0} faster machines not shown"), FText::AsNumber(NotShown)), BoardSmall, FAAHudPainter::Dim(), EAAAlign::Right);
			}
			else
			{
				Painter.Text(X + Wide, Y, NSLOCTEXT("AboveAmbient", "Board_Lowest", "lowest"), BoardSmall, FAAHudPainter::Dim(), EAAAlign::Right);
			}

			// The hours: a thin line through all strips every two, the time and the air outside below.
			for (int32 Hour = FirstHour; Hour <= LastHour; Hour += 2)
			{
				Painter.Box(XOf(Hour - AANight::FromHour), Rows, 1.0, Bottom - Rows + 4.0, BoardLine);
			}
			DrawHours(Painter, NSLOCTEXT("AboveAmbient", "Board_Outdoors", "Outdoors"), X, Bottom, Wide, bByDay ? FAAHudPainter::Ink() : FAAHudPainter::Dim());
			if (bByDay)
			{
				Painter.Text(X + Wide, Bottom + HoursCelsiusDown, NSLOCTEXT("AboveAmbient", "Board_TonightTheSame", "the same tonight"), BoardSmall, FAAHudPainter::Ink(), EAAAlign::Right);
			}

			DrawIron(Painter, Shown, X, Rows, Wide, RowTall, XOf);
			for (int32 Index = 0; Index < Strips.Num(); ++Index)
			{
				DrawStrip(Painter, Shown, *Strips[Index], X, Rows + RowTall * (1 + Index), Wide, RowTall, XOf);
			}
			if (!Shown.bOver)
			{
				Painter.Box(XOf(Shown.SoFarHours), Rows - 2.0, 2.0, Bottom - Rows + 4.0, FAAHudPainter::Ink());  // now
			}
		}

		static constexpr int32 FirstHour = 18;
		static constexpr int32 LastHour = 30;  // 06:00
		static constexpr double HoursCelsiusDown = 23.0;  // from the hours down to the air outside

		/** The hours of a night, every second one, and the air outside at each: by the clock's curve, which every night follows. */
		static void DrawHours(FAAHudPainter& Painter, const FText& Name, double X, double Y, double Wide, const FLinearColor& Color)
		{
			Painter.Text(X, Y + HoursCelsiusDown, Name, BoardSmall, Color);
			for (int32 Hour = FirstHour; Hour <= LastHour; Hour += 2)
			{
				const double HourX = X + NameWide + (Wide - NameWide - LowWide) * (Hour - AANight::FromHour) / AANight::LengthHours;
				Painter.Text(HourX, Y + 3.0, AANight::ClockText(Hour), BoardSmall, FAAHudPainter::Ink(), EAAAlign::Center);
				Painter.Text(HourX, Y + HoursCelsiusDown, AANight::CelsiusText(UAATimeOfDaySubsystem::AmbientCelsiusAt(Hour % 24)), BoardSmall, Color, EAAAlign::Center);
			}
		}

		static double RowText(double RowTall) { return FMath::Clamp(RowTall * 0.6, BoardSmall, 18.0); }

		void DrawIron(FAAHudPainter& Painter, const FAANightResult& Shown, double X, double Y, double Wide, double RowTall, TFunctionRef<double(double)> XOf) const
		{
			const double Size = RowText(RowTall);
			const double TextY = Y + (RowTall - Size * 1.25) * 0.5;
			const double Evening = (Shown.Day - 1) * 24.0 + AANight::FromHour;
			const double Inset = RowTall * 0.12;
			Painter.Text(X, TextY, NSLOCTEXT("AboveAmbient", "Night_Iron", "Iron"), Size, FAAHudPainter::Ink());
			Painter.Text(X + Wide, TextY, FText::Format(Shown.bOver ? NSLOCTEXT("AboveAmbient", "Board_IronShare", "{0} of the night")
				: NSLOCTEXT("AboveAmbient", "Board_IronSoFar", "{0} so far"), AANight::PercentText(Shown.IronShare)),
				Size, AANightPanel::ScoresOf(Shown)[0].Color, EAAAlign::Right);
			if (Shown.Strips.Num() == 0 && Shown.Gaps.Num() == 0 && Shown.IronShare < 1.0)
			{
				// An old night, of which only the numbers were kept.
				Painter.Text(XOf(0.0), TextY, NSLOCTEXT("AboveAmbient", "Board_StripsGone", "Only the last nights keep their strips."), Size, FAAHudPainter::Dim());
				return;
			}
			double From = 0.0;
			auto Made = [&](double To)
			{
				// Not what is left over when small steps are added up: the painter makes at least a pixel of it.
				if (To - From > 1.0e-6)
				{
					Painter.Box(XOf(From), Y + Inset, XOf(To) - XOf(From), RowTall - 2.0 * Inset, BoardAlpha(FAAHudPainter::Accent(), 0.95f));
				}
			};
			for (const FAANightGap& Gap : Shown.Gaps)
			{
				Made(Gap.From - Evening);
				From = Gap.To - Evening;
				const double GapX = XOf(Gap.From - Evening);
				const double GapWide = XOf(From) - GapX;
				Painter.Box(GapX, Y + Inset, GapWide, RowTall - 2.0 * Inset, BoardTrack);
				const FText NoIron = NSLOCTEXT("AboveAmbient", "Board_NoIron", "no iron");
				if (GapWide > Painter.Measure(NoIron, BoardSmall).X + 8.0)
				{
					Painter.Text(GapX + GapWide * 0.5, Y + (RowTall - BoardSmall * 1.25) * 0.5, NoIron, BoardSmall, FAAHudPainter::Ink(), EAAAlign::Center);
				}
			}
			Made(Shown.SoFarHours);
		}

		void DrawStrip(FAAHudPainter& Painter, const FAANightResult& Shown, const FAANightStrip& Strip, double X, double Y, double Wide, double RowTall, TFunctionRef<double(double)> XOf) const
		{
			const double Size = RowText(RowTall);
			const double TextY = Y + (RowTall - Size * 1.25) * 0.5;
			const double Top = Y + RowTall * 0.12;
			const double Full = RowTall * 0.76;
			Painter.Text(X, TextY, Strip.Name, Size, FAAHudPainter::Ink());

			const double Slot = AANight::SlotHours;
			auto EndOf = [&Shown, Slot](int32 Index) { return FMath::Min(Shown.SoFarHours, (Index + 1) * Slot); };
			if (Strip.Speed.Num() > Strip.FirstSlot)
			{
				const double From = XOf(Strip.FirstSlot * Slot);
				Painter.Box(From, Top, XOf(EndOf(Strip.Speed.Num() - 1)) - From, Full, BoardTrack);
			}
			// Slots that look the same are drawn as one.
			for (int32 Index = 0; Index < Strip.Speed.Num();)
			{
				int32 Last = Index;
				while (Last + 1 < Strip.Speed.Num() && Strip.Speed[Last + 1] == Strip.Speed[Index] && Strip.Hot[Last + 1] == Strip.Hot[Index])
				{
					++Last;
				}
				const double Speed = Strip.Speed[Index];
				if (Speed >= 0.0)
				{
					const double From = XOf(Index * Slot);
					const double Across = XOf(EndOf(Last)) - From;
					const FLinearColor Color = BoardSpeedColor(Speed, Strip.Hot[Index]);
					if (Speed < AANight::LeastSpeed)
					{
						Painter.Box(From, Top, Across, Full, BoardAlpha(Color, 0.22f));
					}
					const double High = FMath::Max(3.0, Full * Speed);  // at a standstill a line is left
					Painter.Box(From, Top + Full - High, Across, High, BoardAlpha(Color, 0.92f));
				}
				Index = Last + 1;
			}

			if (!Strip.bWorked)
			{
				Painter.Text(X + Wide, TextY, NSLOCTEXT("AboveAmbient", "Board_NoWork", "nothing to do"), Size, FAAHudPainter::Dim(), EAAAlign::Right);
				return;
			}
			const bool bLow = Strip.LowestSpeed < AANight::LeastSpeed - 1.0e-9;
			const FText Lowest = Strip.LowestSpeed >= 1.0 ? AANight::PercentText(1.0)
				: FText::Format(NSLOCTEXT("AboveAmbient", "Board_LowestAt", "{0} at {1}"), AANight::PercentText(Strip.LowestSpeed), AANight::ClockText(Strip.LowestHours));
			Painter.Text(X + Wide, TextY, Lowest, Size, bLow ? BoardSpeedColor(Strip.LowestSpeed, !Strip.bCold) : FAAHudPainter::Dim(), EAAAlign::Right);

			// Its lowest point, with what it felt there.
			double FeltX = XOf(0.0);
			double FeltEnd = FeltX;
			if (Strip.LowestSpeed < 1.0)
			{
				const double LowX = XOf(AANight::HoursIntoNight(Strip.LowestHours));
				Painter.Box(LowX - 1.0, Y + 1.0, 2.0, RowTall - 2.0, FAAHudPainter::Ink());
				if (RowTall >= 23.0)
				{
					const FText Felt = AANight::CelsiusText(Strip.LowestCelsius);
					const double FeltWide = StripLabelWide(Painter, Felt);
					// Right of the mark, or left of it where the night (or what there was of it so far) ends.
					const bool bRight = LowX + 6.0 + FeltWide <= XOf(Shown.SoFarHours) || LowX - 4.0 - FeltWide < XOf(0.0);
					FeltX = bRight ? LowX + 4.0 : LowX - 4.0 - FeltWide;
					FeltEnd = FeltX + FeltWide;
					StripLabel(Painter, FeltX, Y, RowTall, Felt);
				}
			}

			// Behind its end when it was taken down: there may be a new one of the same name in the next row.
			if (Strip.GoneHours >= 0.0)
			{
				const FText Gone = FText::Format(NSLOCTEXT("AboveAmbient", "Board_TakenDown", "taken down at {0}"), AANight::ClockText(Strip.GoneHours));
				const double GoneWide = StripLabelWide(Painter, Gone);
				const double EndX = XOf(AANight::HoursIntoNight(Strip.GoneHours));
				const double NowX = XOf(Shown.SoFarHours);
				double GoneX = FMath::Max(EndX, FeltEnd) + 4.0;
				if (!Shown.bOver && NowX + 2.0 > GoneX && NowX < GoneX + GoneWide)
				{
					GoneX = NowX + 6.0;  // the line that says how late it is would go through it
				}
				if (GoneX + GoneWide > XOf(AANight::LengthHours))
				{
					// Towards morning there is no room behind it: then on the strip, beside what it felt at its lowest.
					GoneX = EndX - 4.0 - GoneWide;
					if (GoneX < FeltEnd + 4.0 && GoneX + GoneWide > FeltX - 4.0)
					{
						GoneX = FeltX - 4.0 - GoneWide;
					}
				}
				StripLabel(Painter, GoneX, Y, RowTall, Gone);
			}
		}

		/** A few words on a strip, or beside it: on a dark ground of their own, so that they can be read over any colour. */
		static double StripLabelWide(const FAAHudPainter& Painter, const FText& Text) { return Painter.Measure(Text, BoardSmall).X + 10.0; }
		static void StripLabel(FAAHudPainter& Painter, double X, double RowY, double RowTall, const FText& Text)
		{
			Painter.Box(X, RowY + (RowTall - 20.0) * 0.5, StripLabelWide(Painter, Text), 20.0, FLinearColor(0.0f, 0.0f, 0.0f, 0.75f));
			Painter.Text(X + 5.0, RowY + (RowTall - BoardSmall * 1.25) * 0.5, Text, BoardSmall, FAAHudPainter::Ink());
		}

		void DrawOrder(FAAHudPainter& Painter, const UAANightSubsystem& Source, double X, double Y, double Wide) const
		{
			const FAAOrder* Order = Source.GetOrder();
			Painter.Text(X, Y, NSLOCTEXT("AboveAmbient", "Board_Order", "The survey's order"), BoardSmall, FAAHudPainter::Dim());
			double Top = Y + 24.0;
			if (Order)
			{
				Painter.Text(X, Top, Order->Title, 24.0, FAAHudPainter::Accent(), EAAAlign::Left, true);
				if (Order->DueHours >= 0.0)
				{
					Painter.Text(X + Wide, Top + 4.0, FAAOrderBook::TimeLeftText(Order->DueHours), BoardBody, FAAHudPainter::Ink(), EAAAlign::Right);
				}
				Top += 42.0;
				const FText Count = AANightPanel::CountOf(*Order);
				const double CountWide = Painter.Measure(Count, BoardBody).X + 16.0;
				Painter.Box(X, Top + 7.0, Wide - CountWide, 13.0, FLinearColor(1.0f, 1.0f, 1.0f, 0.12f));
				Painter.Box(X, Top + 7.0, (Wide - CountWide) * AANightPanel::ShareOf(*Order), 13.0, FAAHudPainter::Accent());
				Painter.Text(X + Wide, Top, Count, BoardBody, FAAHudPainter::Ink(), EAAAlign::Right);
				Top += 38.0;
				Top += AANightPanel::DrawLines(Painter, X, Top, AANightPanel::BreakLines(Painter, Order->Text, 18.0, Wide), 18.0, FAAHudPainter::Ink()) + 10.0;
			}
			else
			{
				const FText None = Source.GetOrders().IsDone() ? FAAOrderBook::NoMoreText() : NSLOCTEXT("AboveAmbient", "Board_NoOrder", "None stands.");
				Top += AANightPanel::DrawLines(Painter, X, Top, AANightPanel::BreakLines(Painter, None, BoardBody, Wide), BoardBody, FAAHudPainter::Ink()) + 12.0;
			}
			AANightPanel::DrawLines(Painter, X, Top, AANightPanel::BreakLines(Painter, Source.GetOrders().LastOrderText(), BoardSmall, Wide), BoardSmall, FAAHudPainter::Dim());
		}

		/** What the survey said, the latest first, as much as there is room for. */
		void DrawSaid(FAAHudPainter& Painter, const UAANightSubsystem& Source, double X, double Y, double Wide) const
		{
			constexpr double TimeWide = 124.0;
			Painter.Text(X, Y, NSLOCTEXT("AboveAmbient", "Board_Said", "What the survey said"), BoardSmall, FAAHudPainter::Dim());
			double Top = Y + 28.0;
			for (int32 Index = Source.GetNews().Num() - 1; Index >= 0; --Index)
			{
				const FAAMessage& Message = Source.GetNews()[Index];
				const TArray<FText> Lines = AANightPanel::BreakLines(Painter, Message.Text, BoardSmall, Wide - TimeWide);
				const double Tall = Lines.Num() * FAAHudPainter::LineHeight(BoardSmall);
				if (Top + Tall > Y + OrdersTall)
				{
					break;
				}
				Painter.Text(X, Top, FText::Format(NSLOCTEXT("AboveAmbient", "Board_When", "Day {0}, {1}"), FText::AsNumber(AANight::DayOf(Message.Hours)), AANight::ClockText(Message.Hours)),
					BoardSmall, FAAHudPainter::Dim());
				AANightPanel::DrawLines(Painter, X + TimeWide, Top, Lines, BoardSmall, FAAHudPainter::Ink());
				Top += Tall + 9.0;
			}
		}

		struct FButton
		{
			FBox2D Area = FBox2D(ForceInit);
			int32 Day = 0;
		};

		TWeakObjectPtr<UAANightSubsystem> Night;
		FBox2D Area = FBox2D(ForceInit);  // of the window, as last drawn
		TArray<FButton> Buttons;
		int32 ChosenDay = 0;              // of the night that was clicked; 0: none
	};
}

TSharedRef<FAAHudWindow> AAGameWindows::MakeBoardWindow(AAAPlayerController& Player)
{
	return MakeShared<FAABoardWindow>(Player.GetWorld() ? Player.GetWorld()->GetSubsystem<UAANightSubsystem>() : nullptr);
}
