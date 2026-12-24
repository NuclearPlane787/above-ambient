#include "AANightPanel.h"

#include "AAEconomySubsystem.h"
#include "AAHudPainter.h"

TArray<FText> AANightPanel::BreakLines(const FAAHudPainter& Painter, const FText& Text, double Size, double MaxWidth)
{
	TArray<FString> Parts;
	Text.ToString().ParseIntoArray(Parts, TEXT(" "));
	TArray<FText> Lines;
	FString Line;
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		// "80 %", "-21 °C", "600 kg" and "3 frames" are one word.
		FString Word = Parts[Index];
		while (Parts[Index].Replace(TEXT(","), TEXT("")).IsNumeric() && Parts.IsValidIndex(Index + 1)
			&& (Parts[Index + 1][0] == TEXT('%') || Parts[Index + 1][0] == TCHAR(0x00B0) || FChar::IsLower(Parts[Index + 1][0])))
		{
			Word += TEXT(" ") + Parts[++Index];
		}
		const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
		if (!Line.IsEmpty() && Painter.Measure(FText::FromString(Longer), Size).X > MaxWidth)
		{
			Lines.Add(FText::FromString(Line));
			Line = Word;
		}
		else
		{
			Line = Longer;
		}
	}
	if (!Line.IsEmpty())
	{
		Lines.Add(FText::FromString(Line));
	}
	return Lines;
}

double AANightPanel::DrawLines(FAAHudPainter& Painter, double X, double Y, const TArray<FText>& Lines, double Size, const FLinearColor& Color)
{
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		Painter.Text(X, Y + Index * FAAHudPainter::LineHeight(Size), Lines[Index], Size, Color);
	}
	return Lines.Num() * FAAHudPainter::LineHeight(Size);
}

TArray<AANightPanel::FScore> AANightPanel::ScoresOf(const FAANightResult& Night)
{
	auto ColorOf = [&Night](bool bMet, bool bLost)
	{
		return bLost ? FAAHudPainter::Hot() : bMet ? FAAHudPainter::Good() : FAAHudPainter::Ink();
	};
	const FText Asked = NSLOCTEXT("AboveAmbient", "Night_AskedFor", "asked: {0}");
	const bool bIronLost = Night.bOver ? Night.IronShare < AANight::IronShare - 1.0e-9 : Night.HasLostIron();
	const bool bFrames = Night.Frames >= AANight::LeastFrames;
	const FAANightStrip* Slowest = Night.FindSlowest();
	const bool bSlow = Night.Strips.ContainsByPredicate([](const FAANightStrip& Strip) { return Strip.bWasSlow; })
		|| Night.SlowestSpeed < AANight::LeastSpeed - 1.0e-9;

	TArray<FScore> Scores;
	Scores.Add({ NSLOCTEXT("AboveAmbient", "Night_Iron", "Iron"), AANight::PercentText(Night.IronShare),
		FText::Format(Asked, AANight::PercentText(AANight::IronShare)), ColorOf(Night.bOver, bIronLost) });
	Scores.Add({ NSLOCTEXT("AboveAmbient", "Night_Frames", "Frames"), FText::AsNumber(Night.Frames),
		FText::Format(Asked, FText::AsNumber(AANight::LeastFrames)), ColorOf(bFrames, Night.bOver && !bFrames) });
	Scores.Add({ NSLOCTEXT("AboveAmbient", "Night_Slowest", "Slowest machine"),
		Slowest == nullptr && Night.SlowestSpeed >= 1.0 ? NSLOCTEXT("AboveAmbient", "Night_NoneWorked", "none") : AANight::PercentText(Night.SlowestSpeed),
		FText::Format(Asked, AANight::PercentText(AANight::LeastSpeed)), ColorOf(Night.bOver, bSlow) });
	return Scores;
}

FText AANightPanel::SledgeText(bool bWhereTo)
{
	return FText::Format(bWhereTo
		? NSLOCTEXT("AboveAmbient", "Sledge_ComesTo", "Every morning at {0} the sledge brings {1} to the station's store.")
		: NSLOCTEXT("AboveAmbient", "Sledge_Comes", "Every morning at {0} the sledge brings {1}."),
		AANight::ClockText(UAAEconomySubsystem::SledgeHour), UAAEconomySubsystem::SledgeGoods().ToText());
}

FText AANightPanel::CountOf(const FAAOrder& Order)
{
	if (Order.Want.Lines.Num() == 0)
	{
		return FText::GetEmpty();
	}
	const FAAGoodsLine& First = Order.Want.Lines[0];
	const FText Have = FText::AsNumber(FMath::FloorToInt32(Order.Have.Count(First.Item) + AAGoods::Tolerance));
	const int32 Want = FMath::RoundToInt32(First.Quantity);
	return Want == 1
		? FText::Format(NSLOCTEXT("AboveAmbient", "Order_CountOne", "{0} of 1 {1}"), Have, AAGoods::ItemName(First.Item))
		: FText::Format(NSLOCTEXT("AboveAmbient", "Order_Count", "{0} of {1}"), Have, FText::AsNumber(Want));
}

double AANightPanel::ShareOf(const FAAOrder& Order)
{
	return Order.Want.Lines.Num() == 0 ? 0.0
		: FMath::Clamp(Order.Have.Count(Order.Want.Lines[0].Item) / FMath::Max(1.0e-6, Order.Want.Lines[0].Quantity), 0.0, 1.0);
}
