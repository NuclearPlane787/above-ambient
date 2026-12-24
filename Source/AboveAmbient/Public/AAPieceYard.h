#pragma once

#include "CoreMinimal.h"

class UAABuildSubsystem;
class UWorld;

/**
 * Pieces laid out for tests and pictures; the game itself uses none of it.
 *
 * For pictures of every piece: `-AAYard=1` lays out a yard east of the station.
 *
 * Eight huts of one foundation in two rows, the first row shut (y = -24), the second open (y = -14):
 * x = 14, 24, 34, 44, each a quarter turn on from the last. Each has a wall with a door, a brick wall,
 * a wall with a vent, a plain wall, and a roof with a vent. Behind them, at y = 0, 6, 12 and 18, the
 * machines, the store and the board, a row for each way they can be turned.
 */
class FAAPieceYard
{
public:
	/** Builds the yard if the command line asks for it. */
	static void Apply(UWorld* World);
	/** Builds it. Returns the number of pieces placed. */
	static int32 Build(UWorld* World);

	/**
	 * A hut of 8 x 8 m with a stove: 4 foundations, 8 walls (one with a door, in the second stretch of
	 * the -X side), 4 roofs, and the stove at Origin + (5, 2, 0). Beside the hut, on the ground at Origin +
	 * (2, -4, 0), stands a store with timber for days, and the stove burns. It was the field station until
	 * spec 004; the tests of heat still need a warm room. Returns the number of pieces placed, StoveHutPieces.
	 */
	static int32 PlaceStoveHut(UAABuildSubsystem& Build, const FIntVector& Origin);
	static constexpr int32 StoveHutPieces = 18;
	/** Timber in that store, kg. The stove burns 1.44 kg a minute at normal game speed, 58 kg a day. */
	static constexpr double StoveHutTimber = 400.0;
};
