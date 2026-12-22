#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Harness support for Tools/harness/first-night.ps1: the field station hut with its stove from
 * dusk through the night, in the running game at a raised game speed, with one picture through the
 * thermal visor and one row of temperatures per game hour.
 *
 *   -AANightOut=<folder>   turns it on; night-00.png, night-01.png, ... and night.json go there
 *   -AANightStart=H        clock hour at which it starts (default 17, half an hour before sunset)
 *   -AANightHours=N        game hours to run (default 14, 1 to 24): N + 1 pictures
 *   -AANightSpeed=S        game speed while it runs (default 10, 1 to 100)
 *
 * The capture runner calls Tick once a frame after its warm-up and takes its own picture when the
 * night is over. The clock and the sim stand still while a picture is taken. Count cap: N + 1
 * pictures; time cap: the capture runner's.
 */
class FAAFirstNight
{
public:
	static bool IsRequested();

	/** Advances the scenario by one frame. Returns true once it has finished (or was never asked for). */
	static bool Tick(UWorld* World);
};
