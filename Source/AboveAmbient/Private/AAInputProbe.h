#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Harness support for Tools/harness/input-check.ps1: presses every key of the running game, moves the
 * mouse and clicks, and writes down whether each did its job.
 *
 *   -AAInputProbeOut=<path to .json>   turns it on
 *
 * The keys are pressed with FAAFingers (AAHands.h): the events go in where the messages of Windows do, and
 * all that comes after is the real thing: Slate, the game viewport, the engine's own loop, Enhanced
 * Input's mapping context, the actions and what they are bound to. What a key did is read from the
 * subsystems and the player. It puts the player where he can reach things and turns his view to them;
 * everything else he does with keys. The pieces he tries E on are placed for him, away from the station.
 *
 * What is not checked yet stands in StillToCheck, in the .cpp. A key of the game that is neither pressed
 * nor listed there is a failure, so none is forgotten.
 *
 * The capture runner calls Tick once a frame after its warm-up. Time cap: 90 s for the whole sequence.
 */
class FAAInputProbe
{
public:
	static bool IsRequested();

	/** Advances the sequence by one frame. Returns true once it has finished (or was never asked for). */
	static bool Tick(UWorld* World);
};
