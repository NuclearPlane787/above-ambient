#pragma once

#include "CoreMinimal.h"
#include "AANightRules.h"
#include "AAOrders.h"

class FAAHudPainter;

/** What the notice board and the status panel share: lines of text, and the test's three numbers. */
namespace AANightPanel
{
	/** Breaks a text into lines no wider than this. A number and its unit stay on one line. */
	TArray<FText> BreakLines(const FAAHudPainter& Painter, const FText& Text, double Size, double MaxWidth);
	/** Draws lines below each other. Returns the height they took. */
	double DrawLines(FAAHudPainter& Painter, double X, double Y, const TArray<FText>& Lines, double Size, const FLinearColor& Color);

	/** One of the three things the test asks for, as it stands. */
	struct FScore
	{
		FText Name;    // "Iron"
		FText Value;   // "98 %"
		FText Asked;   // "asked: 97 %"
		FLinearColor Color;
	};
	/** Iron, frames, slowest machine. Of a night under way a number is red only when it can't be made good any more. */
	TArray<FScore> ScoresOf(const FAANightResult& Night);

	/** "Every morning at 07:30 the sledge brings 900 kg timber, 300 kg ore, ..." On the board also where to; in the window of that store it is plain. */
	FText SledgeText(bool bWhereTo);

	/** "6 of 10"; "0 of 1 bloom" where one thing is asked for. */
	FText CountOf(const FAAOrder& Order);
	/** How much of it there is, 0 to 1. */
	double ShareOf(const FAAOrder& Order);
}
