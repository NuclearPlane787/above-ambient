#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Harness support: machine models in the open, south of the hut, for pictures and frame times. Part of
 * FAAHarnessScenario, which passes these switches on:
 *
 *   -AAMachineRow=run      one row of the eight models in this state: rest, run, half (half frosted) or
 *                          frozen. Several with commas make several rows, the first one nearest the hut
 *   -AAMachineTurn=2       quarter turns; 0 has the fronts to the north, 2 (the default) to the south, where
 *                          the sun is. Several with commas: one for each row
 *   -AAMachineBoxes=1      draws the cells (white), the collision boxes (red) and the ports (green in, blue
 *                          out, yellow neither) of the machines in rows
 *   -AAMachines=N          N machines (at most 100) at work, close together: placed pieces of all seven kinds
 *                          in turn, which the sim runs from the full stores among them. Give them time with
 *                          -AASimAdvance: a hearth needs some minutes until it is hot
 *
 * Row 1 stands at y = -16 to -13 m and each further row 8 m to the south, from x = -20 m on, 5 m for each
 * model: stove, bloomery, crusher, kiln, press, assembler, bin, crate. A machine renderer of its own draws the
 * rows; they are not placed pieces, and the sim does not know them. The N machines stand in rows 4 m apart,
 * x = -18 to 18 m, from y = -14 m to the south.
 *
 * With one of these switches (N may be 0) -AAView may put the player into the air: he stays there.
 */
class FAAMachineScenario
{
public:
	/** True if one of the switches is on the command line. */
	static bool IsRequested();

	/** Puts the machines up. Call once, after the player was moved. */
	static void Apply(UWorld* World);
};
