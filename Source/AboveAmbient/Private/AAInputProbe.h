#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Harness support for Tools/harness/input-check.ps1: presses keys and moves the mouse in the
 * running game and writes down what the player did.
 *
 *   -AAInputProbeOut=<path to .json>   turns it on
 *
 * The events go in where the game viewport hands them to the player controller
 * (APlayerController::InputKey), so everything after that is the real thing: the engine's own
 * loop, Enhanced Input's mapping context, the actions and what they are bound to. Only the step
 * from the operating system to the viewport is left out. It holds W for a second, moves the mouse,
 * taps 2, Q and V (twice) and jumps. The capture runner calls Tick once a frame after its warm-up.
 * Time cap: 10 s for the whole sequence.
 */
class FAAInputProbe
{
public:
	static bool IsRequested();

	/** Advances the sequence by one frame. Returns true once it has finished (or was never asked for). */
	static bool Tick(UWorld* World);
};
