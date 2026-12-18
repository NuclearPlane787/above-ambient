#pragma once

#include "Commandlets/Commandlet.h"

#include "AASimRunCommandlet.generated.h"

/**
 * Harness support for Tools/harness/sim.ps1: steps an FAASimWorld N times with no rendering and
 * no game world, times every step, and writes the result as JSON.
 *
 *   UnrealEditor-Cmd <project> -run=AASimRun -Ticks=10000 -Out=<path to sim.json>
 *
 * Switches:
 *   -Ticks=N        steps to run (required, 1 .. 10,000,000)
 *   -Out=<path>     JSON file to write (required)
 *   -Dt=<seconds>   step size (default 0.1, the 10 Hz sim tick in docs/sim-model.md)
 *   -MaxSeconds=N   stop early after this much wall time (default 300)
 *
 * Returns 0 when all requested ticks ran and the file was written, 1 otherwise.
 */
UCLASS()
class ABOVEAMBIENT_API UAASimRunCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UAASimRunCommandlet();

	virtual int32 Main(const FString& Params) override;
};
