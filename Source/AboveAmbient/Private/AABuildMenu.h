#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "InputCoreTypes.h"

class FAAHudPainter;

/**
 * Where everything in the build menu is, for a screen of some width, in the painter's units. It needs no
 * canvas: a click and a test ask it the same way as the drawing does.
 */
struct FAABuildMenuLayout
{
	struct FTile
	{
		/** What the tile puts into the hand. EAAPieceType::Count: the remover. */
		EAAPieceType Type = EAAPieceType::Count;
		FKey Key;
		FBox2D Box = FBox2D(ForceInit);
	};
	struct FHeading
	{
		FText Text;
		FVector2D At = FVector2D::ZeroVector;
	};

	explicit FAABuildMenuLayout(double ScreenWide);

	const FTile* FindTile(const FVector2D& At) const;
	const FTile* FindTile(const FKey& Key) const;

	FBox2D Panel = FBox2D(ForceInit);
	/** The screen is less wide than 16:10: names and prices take more lines, and the pictures make room for them. */
	bool bNarrow = false;
	TArray<FTile> Tiles;
	TArray<FHeading> Headings;
};

/** The small pictures of the pieces: a few boxes and cones, seen from above at an angle. AABuildPictures.cpp */
namespace AABuildPictures
{
	/** Draws a piece as large as fits into a box. */
	void Draw(FAAHudPainter& Painter, EAAPieceType Type, const FBox2D& Into);
}
