#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "InputCoreTypes.h"

class FAAHudPainter;
class FAAWindows;

/**
 * Where everything in the build menu is, for a screen of some width, in the painter's units. It needs no
 * canvas: a click and a test ask it the same way as the drawing does. The tiles are as high as the words in
 * them need it; the open menu measures those (AABuildMenu::GetOpenLayout).
 */
struct FAABuildMenuLayout
{
	struct FTile
	{
		/** What the tile puts into the hand. EAAPieceType::Count: the remover. */
		EAAPieceType Type = EAAPieceType::Count;
		FKey Key;
		FBox2D Box = FBox2D(ForceInit);
		/** Where its picture is; the words begin WordsBelow under that. Not valid for the remover. */
		FBox2D Picture = FBox2D(ForceInit);
		/** 0: ground, walls and roofs. 1: machines and store. 2: the remover. */
		int32 Row = 0;
	};
	struct FHeading
	{
		FText Text;
		FVector2D At = FVector2D::ZeroVector;
	};

	/** FirstWords, SecondWords: how high the words get that stand below the pictures, the highest of each row. */
	explicit FAABuildMenuLayout(double ScreenWide, double FirstWords = 150.0, double SecondWords = 280.0);
	/** From the side of a tile to what is in it, and from its picture to the words. */
	static constexpr double TileMargin = 12.0;
	static constexpr double WordsBelow = 8.0;

	const FTile* FindTile(const FVector2D& At) const;
	const FTile* FindTile(const FKey& Key) const;

	FBox2D Panel = FBox2D(ForceInit);
	/** The screen is less wide than 16:10: names and prices take more lines, and the pictures make room for them. */
	bool bNarrow = false;
	TArray<FTile> Tiles;
	TArray<FHeading> Headings;
};

namespace AABuildMenu
{
	/** Where things are in the build menu that is open, as it was drawn last. Null if it is not open. */
	const FAABuildMenuLayout* GetOpenLayout(const FAAWindows& Windows);
}

/** The small pictures of the pieces: a few boxes and cones, seen from above at an angle. AABuildPictures.cpp */
namespace AABuildPictures
{
	/** Draws a piece as large as fits into a box. */
	void Draw(FAAHudPainter& Painter, EAAPieceType Type, const FBox2D& Into);
}
