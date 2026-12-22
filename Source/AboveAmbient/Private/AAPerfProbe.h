#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Harness support for Tools/harness/perf.ps1: measures frame, sim and visor times in the running
 * game and writes them to a JSON file.
 *
 *   -AAPerfOut=<path to .json>   turns it on
 *   -AAPerfFrames=N              frames measured in each of the two halves (default 300, 30 to 5000)
 *
 * It measures N frames with the thermal visor off, then N frames with it on, so the visor's cost
 * is the difference between the two. The capture runner calls Tick once a frame after its warm-up
 * and takes its picture when the probe is done. Count caps: the frame counts above.
 */
class FAAPerfProbe
{
public:
	static bool IsRequested();

	/** Advances the measurement by one frame. Returns true once it has finished (or was never asked for). */
	static bool Tick(UWorld* World);
};
