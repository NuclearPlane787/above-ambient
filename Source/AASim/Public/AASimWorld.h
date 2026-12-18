#pragma once

#include "CoreMinimal.h"

/**
 * The simulated world. Plain data: no UObjects, no Actors, no engine or editor types.
 *
 * Stub for spec 001: it only counts steps and accumulates simulated time. The heat model
 * (docs/sim-model.md) arrives with spec 002.
 *
 * The world is advanced only by Step(), which the caller invokes on a fixed tick that is
 * separate from rendering. It never ticks itself.
 */
class AASIM_API FAASimWorld
{
public:
	/**
	 * Advances the simulation by one step of Dt seconds.
	 * A step with Dt <= 0, or a Dt that is not finite, is ignored: nothing changes.
	 */
	void Step(float Dt);

	/** Puts the world back in its initial state. */
	void Reset();

	/** Number of steps taken since construction or the last Reset(). */
	uint64 GetTickCount() const { return TickCount; }

	/** Simulated time in seconds since construction or the last Reset(). */
	double GetSimTimeSeconds() const { return SimTimeSeconds; }

private:
	uint64 TickCount = 0;
	double SimTimeSeconds = 0.0;
};
