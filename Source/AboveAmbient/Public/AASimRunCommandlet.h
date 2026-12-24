#pragma once

#include "Commandlets/Commandlet.h"

#include "AASimRunCommandlet.generated.h"

/**
 * Harness support for Tools/harness/sim.ps1: runs simulation benchmarks with no rendering and no
 * game world, times every step, and writes the results as JSON. It can also write a heat-map
 * picture of the `hall` scenario straight from the sim data.
 *
 *   UnrealEditor-Cmd <project> -run=AASimRun -Scenario=all -Ticks=300 -Out=<path to sim.json>
 *
 * Switches:
 *   -Scenario=<name>   all (default), hall, large, building, fluid, belt, stub (an empty world), or
 *                      workshops (spec 004, A8: an evening in twelve huts, as the game builds them; not part of all)
 *   -Ticks=N           steps per run (required, 1 .. 10,000,000): the count cap
 *   -MaxSeconds=N      each run stops early after this much wall time (default 120): the time cap
 *   -Out=<path>        JSON file to write (required)
 *   -Dt=<seconds>      step size (default 0.1, the 10 Hz sim tick in docs/sim-model.md)
 *   -CellSize=<m>      heat scenarios: 1.0 or 0.5; 0 (default) runs both
 *   -Parallel=<0|1|2>  heat scenarios: serial, parallel, or 2 (default) for both
 *   -Sleep=<0|1>       heat scenarios: chunk sleeping off or on (default 1)
 *   -Huts=N            workshops: how many huts (default 12, at most 400)
 *   -Repeats=N         workshops: how many times the evening is run (default 5, at most 100); the JSON has every
 *                      run, and under "workshops" what they say together
 *   -Changes=N         workshops: pieces built or removed one by one after each evening (default 600)
 *   -HeatMap=<path>    also write a PNG heat map of the hall (one horizontal slice through the machines)
 *   -HeatMapTicks=N    warm-up steps before the picture (default 3000, at most 100,000)
 *   -HeatMapCell=<m>   cell size for the picture (default 0.5)
 *
 * Returns 0 when every run completed all its ticks and the files were written, 1 otherwise.
 */
UCLASS()
class ABOVEAMBIENT_API UAASimRunCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UAASimRunCommandlet();

	virtual int32 Main(const FString& Params) override;
};
