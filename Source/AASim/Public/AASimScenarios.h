#pragma once

#include "CoreMinimal.h"
#include "AASimBelt.h"
#include "AASimFluid.h"
#include "AASimHeat.h"

/** What a scenario builder made, for benchmarks and pictures. */
struct FAAScenarioInfo
{
	FString Name;
	FIntVector SizeCells = FIntVector::ZeroValue;  // the scenario fills cells [0, SizeCells)
	int32 SliceZ = 0;                              // a horizontal layer worth looking at (through the machines)
	int32 NumMachines = 0;
	int64 NumWallFaces = 0;
};

/**
 * Benchmark scenes for the heat solver (spec 002). Everything in them is PLACEHOLDER content:
 * layouts, machine sizes, waste heat and trip temperatures are made up to exercise the solver,
 * not game data.
 *
 * The scenes are given in metres and built at the cell size in Params, so the same scene can be
 * run at 1.0 m and at 0.5 m cells.
 */
namespace AAScenarios
{
	/** Placeholder machine thresholds, kelvin. */
	constexpr float MachineTWarn = 343.15f;
	constexpr float MachineTTrip = 363.15f;
	constexpr float MachineTReset = 323.15f;

	/** The material machine bodies are built from: "machine_body" from the data file, or steel if that is missing. -1 if neither exists. */
	AASIM_API int32 FindMachineBody(const FAAMaterialTable& Materials);

	/** `hall`: a 64 x 64 x 16 m hall with a concrete floor, steel walls, no roof, and 50 machines. */
	AASIM_API bool BuildHall(FAAHeatWorld& World, const FAAMaterialTable& Materials, const FAAHeatParams& Params, FAAScenarioInfo* OutInfo = nullptr);

	/** `large`: 256 x 256 x 32 m of open ground under open sky, with 1,000 machines in 40 clusters. */
	AASIM_API bool BuildLarge(FAAHeatWorld& World, const FAAMaterialTable& Materials, const FAAHeatParams& Params, FAAScenarioInfo* OutInfo = nullptr);

	/**
	 * `fluid`: NumNetworks separate fluid networks of exactly 200 segments each: a long trunk with a
	 * pump and a 15 m lift, twenty branches with consumers, a tank, a second source and two bypass
	 * loops. Network N's main source is node 0 of that network; the first network's is node 0.
	 */
	AASIM_API bool BuildFluidBench(FAAFluidSystem& System, const FAAFluidTable& Fluids, int32 NumNetworks = 100);

	/**
	 * `belt`: NumUnits separate belt lines of exactly 50 segments each (10,000 segments by default):
	 * 20 belts from an input, a splitter into two branches of 10, a merger, and 10 belts to an output.
	 */
	AASIM_API bool BuildBeltBench(FAABeltSystem& System, int32 NumUnits = 200);
	/** One tick of the outside world for the belt benchmark: offers Lot to every input and empties every output. */
	AASIM_API void DriveBeltBench(FAABeltSystem& System, const FAALot& Lot);

	/** Outside temperature of the `building` scenario: a night at -15 C. PLACEHOLDER. */
	constexpr float NightAmbient = 258.15f;

	/**
	 * `building`: a small walled building at night (spec 003a, stage C). 48 x 48 x 16 m of ground at
	 * -15 C with a 16 x 12 x 4 m building on it: brick walls, an insulated roof, a timber partition
	 * with a doorway, an outside door left open, and four machines. The walls stand on cell faces.
	 * The scenario sets the ambient temperature itself (NightAmbient).
	 */
	AASIM_API bool BuildBuilding(FAAHeatWorld& World, const FAAMaterialTable& Materials, const FAAWallTable& Walls, const FAAHeatParams& Params, FAAScenarioInfo* OutInfo = nullptr);

	/** Builds a heat scenario by name ("hall" or "large"). */
	AASIM_API bool Build(const FString& Name, FAAHeatWorld& World, const FAAMaterialTable& Materials, const FAAHeatParams& Params, FAAScenarioInfo* OutInfo = nullptr);
	/** The same, with wall types for the scenarios that have walls ("building"). */
	AASIM_API bool Build(const FString& Name, FAAHeatWorld& World, const FAAMaterialTable& Materials, const FAAWallTable& Walls, const FAAHeatParams& Params, FAAScenarioInfo* OutInfo = nullptr);
}
