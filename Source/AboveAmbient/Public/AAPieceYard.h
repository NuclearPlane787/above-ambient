#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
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
};
