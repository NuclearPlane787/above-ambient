#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"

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
 *
 * `-AAWorkshop=1` puts the workshop up east of the station, with its corner at WorkshopOrigin: a hut of
 * 8 x 12 m with all it takes to make frames of ore, at work. 2: its door stands open; 3: its roof vent too.
 * 4: the stretch of wall across from the door is missing; 5: the whole roof is.
 *
 * `-AAPlace=Press,14,0,0,1/Foundation,8,0,0,0` places single pieces: type (its TypeId), x, y, z in cells, quarter turns.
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

	/**
	 * The timber hut of the first evenings, table 4 of spec 004: 8 x 12 m, a door in the middle of the -X
	 * side, a vent in the roof, both shut; a bloomery, a crusher, a press and an assembler in its corners, and
	 * a store at the +X side. The pieces in the order in which one would build them.
	 */
	static TArray<FAAPiece> GetWorkshop(const FIntVector& Origin);
	/** Builds it, with ore and charcoal for days in its store. Returns the number of pieces placed. */
	static int32 PlaceWorkshop(UAABuildSubsystem& Build, const FIntVector& Origin);
	inline static const FIntVector WorkshopOrigin = FIntVector(6, -6, 0);
};
