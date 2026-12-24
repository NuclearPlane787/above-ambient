#include "AAGameWindows.h"

#include "AAHeatBridgeSubsystem.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AANightPanel.h"
#include "AANightSubsystem.h"
#include "AAPanels.h"
#include "AAPlayerController.h"
#include "AATimeOfDaySubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

/** The top left corner of the screen: the time and the air outside, the order, tonight's test, and what the survey says. */
namespace
{
	constexpr double StatusLeft = AAPanels::CornerMargin;
	constexpr double StatusTop = AAPanels::CornerMargin;
	constexpr double StatusWide = 400.0;  // where there is the place for it
	constexpr double StatusPad = 14.0;
	constexpr double StatusSmall = 16.0;
	constexpr double StatusBody = 18.0;
	/** Messages stay for some seconds, longer the more there is to read, and go within the last one. */
	constexpr int32 StatusMessages = 3;
	constexpr double StatusSecondsLeast = 8.0;
	constexpr double StatusLettersPerSecond = 13.0;

	/** Behind text over bright snow: darker than the painter's shade, or the small print drowns. */
	FLinearColor StatusShade(double Fade = 1.0)
	{
		return FLinearColor(0.0f, 0.0f, 0.0f, static_cast<float>(0.62 * Fade));
	}

	FLinearColor StatusFaded(const FLinearColor& Color, double Fade)
	{
		return FLinearColor(Color.R, Color.G, Color.B, static_cast<float>(Color.A * Fade));
	}

	/**
	 * How much of a message is still to be seen: 1, falling to 0 in its last second. ReadUntil: until then the
	 * reader is busy with the messages before it, for nobody reads two at a time; it moves on by this one.
	 */
	double StatusFadeOf(const FAAMessage& Message, double NowSeconds, double& ReadUntil)
	{
		if (Message.SaidAt < 0.0)
		{
			return 0.0;  // said before this game was loaded
		}
		ReadUntil = FMath::Max(Message.SaidAt, ReadUntil) + Message.Text.ToString().Len() / StatusLettersPerSecond;
		return FMath::Clamp(ReadUntil + StatusSecondsLeast - NowSeconds, 0.0, 1.0);
	}
}

void AAGameWindows::DrawStatusPanel(AAAPlayerController& Player, FAAHudPainter& Painter)
{
	const UWorld* World = Player.GetWorld();
	const UAATimeOfDaySubsystem* Clock = World ? World->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr;
	const UAANightSubsystem* Night = World ? World->GetSubsystem<UAANightSubsystem>() : nullptr;
	if (Clock == nullptr || Night == nullptr || Player.GetWindows().IsOpen(TEXT("Board")))
	{
		return;  // the notice board says all this itself, and lies over it
	}
	const FAAOrder* Order = Night->GetOrder();
	const FAANightResult* Tonight = Night->GetTonight();
	const double PanelWide = AAPanels::CornerWidth(Painter.Width(), StatusWide);
	const double Left = StatusLeft + StatusPad;
	const double Right = StatusLeft + PanelWide - StatusPad;
	const double Inner = Right - Left;

	const double ClockTall = 50.0;
	const double OrderTall = Order ? 46.0 : 0.0;
	const double TestTall = Tonight ? 62.0 : 0.0;
	double Y = StatusTop;
	Painter.Box(StatusLeft, StatusTop, PanelWide, StatusPad + ClockTall + OrderTall + TestTall, StatusShade());
	Y += StatusPad;

	// The time, big; the day and the air outside beside it. That air is the only air there is outside
	// of a closed room, and there the card at the top right says how cold it is.
	const APawn* Pawn = Player.GetPawn();
	const FAARoomView* Here = Pawn ? AAPanels::RoomWatchOf(Player).Look(*World, Pawn->GetActorLocation(), World->GetRealTimeSeconds()) : nullptr;
	const double ClockWide = Painter.Text(Left, Y - 6.0, AANight::ClockText(Clock->GetHours()), 34.0, FAAHudPainter::Ink(), EAAAlign::Left, true);
	Painter.Text(Left + ClockWide + 16.0, Y + 8.0, FText::Format(NSLOCTEXT("AboveAmbient", "Status_Day", "Day {0}"), FText::AsNumber(Clock->GetDay() + 1)), StatusBody, FAAHudPainter::Ink());
	if (Here == nullptr || Here->Kind == FAARoomView::EKind::Room)
	{
		Painter.Text(Right, Y + 8.0, FText::Format(NSLOCTEXT("AboveAmbient", "Status_Outdoors", "{0} outdoors"), AANight::CelsiusText(Clock->GetAmbientCelsius())),
			StatusBody, FAAHudPainter::Ink(), EAAAlign::Right);
	}
	Y += ClockTall;

	if (Order)
	{
		FText Count = AANightPanel::CountOf(*Order);
		if (Order->DueHours >= 0.0)
		{
			Count = FText::Format(NSLOCTEXT("AboveAmbient", "Status_CountAndTime", "{0}, {1}"), Count, FAAOrderBook::TimeLeftText(Order->DueHours));
		}
		const double CountWide = Painter.Text(Right, Y, Count, StatusBody, FAAHudPainter::Ink(), EAAAlign::Right);
		Painter.TextIn(Left, Y, Inner - CountWide - 12.0, Order->Title, StatusBody, FAAHudPainter::Accent());
		// How far it is, as a thin line under it.
		Painter.Box(Left, Y + 29.0, Right - Left, 3.0, FLinearColor(1.0f, 1.0f, 1.0f, 0.16f));
		Painter.Box(Left, Y + 29.0, (Right - Left) * AANightPanel::ShareOf(*Order), 3.0, FAAHudPainter::Accent());
		Y += OrderTall;
	}

	if (Tonight)
	{
		// Tonight's test: iron, frames, the slowest machine with its name.
		const TArray<AANightPanel::FScore> Scores = AANightPanel::ScoresOf(*Tonight);
		const FAANightStrip* Slowest = Tonight->FindSlowest();
		const double Columns[] = { Left, Left + Inner * 0.24, Left + Inner * 0.52 };
		const double ColumnWide[] = { Inner * 0.22, Inner * 0.27, Inner * 0.48 };
		const FText Names[] = { Scores[0].Name, Scores[1].Name, Slowest && Slowest->LowestSpeed < 1.0
			? FText::Format(NSLOCTEXT("AboveAmbient", "Status_Slowest", "Slowest: {0}"), Slowest->Name) : Scores[2].Name };
		// More than was asked for is no "4 of 3".
		const bool bMore = Tonight->Frames > AANight::LeastFrames;
		const FText Values[] = { Scores[0].Value, bMore ? Scores[1].Value
			: FText::Format(NSLOCTEXT("AboveAmbient", "Status_Frames", "{0} of {1}"), Scores[1].Value, FText::AsNumber(AANight::LeastFrames)), Scores[2].Value };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Painter.TextIn(Columns[Index], Y, ColumnWide[Index], Names[Index], StatusSmall, FAAHudPainter::Dim());
			const double Wide = Painter.Text(Columns[Index], Y + 21.0, Values[Index], 20.0, Scores[Index].Color, EAAAlign::Left, true);
			if (Index == 1 && bMore)
			{
				Painter.Text(Columns[Index] + Wide + 6.0, Y + 25.0, Scores[1].Asked, 15.0, FAAHudPainter::Dim());
			}
		}
		Y += TestTall;
	}

	// What the survey said in the last seconds, the latest at the bottom.
	const TArray<FAAMessage>& News = Night->GetNews();
	const double Now = Night->GetNewsSeconds();
	double ReadUntil = 0.0;
	Y += 8.0;
	for (int32 Index = FMath::Max(0, News.Num() - StatusMessages); Index < News.Num(); ++Index)
	{
		const double Fade = StatusFadeOf(News[Index], Now, ReadUntil);
		if (Fade <= 0.0)
		{
			continue;
		}
		const TArray<FText> Lines = AANightPanel::BreakLines(Painter, News[Index].Text, StatusBody, Inner);
		const double Tall = Lines.Num() * FAAHudPainter::LineHeight(StatusBody) + 16.0;
		Painter.Box(StatusLeft, Y, PanelWide, Tall, StatusShade(Fade));
		Painter.Box(StatusLeft, Y, 3.0, Tall, StatusFaded(FAAHudPainter::Accent(), Fade));
		AANightPanel::DrawLines(Painter, Left, Y + 7.0, Lines, StatusBody, StatusFaded(FAAHudPainter::Ink(), Fade));
		Y += Tall + 6.0;
	}
}
