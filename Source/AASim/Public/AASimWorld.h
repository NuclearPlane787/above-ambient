#pragma once

#include "CoreMinimal.h"
#include "AASimBelt.h"
#include "AASimFluid.h"
#include "AASimHeat.h"
#include "AASimProcess.h"

class FArchive;

enum class EAAExchangerKind : uint8
{
	Cells,       // a heat exchanger: fluid in a pipe against a box of cells of the heat world
	OutsideAir,  // a radiator: fluid in a pipe against the outside air at ambient temperature
};

/**
 * Links the fluid in one pipe segment to a box of cells (a heat exchanger) or to the outside air
 * (a radiator). Heat moves by Q = U x A x (T_other - T_fluid).
 */
struct FAAHeatExchanger
{
	bool bAlive = false;
	EAAExchangerKind Kind = EAAExchangerKind::Cells;
	int32 Segment = -1;   // fluid segment
	FAACellBox Box;       // Cells only
	double U = 0.0;       // W/(m2 K)
	double Area = 0.0;    // m2

	// Results
	double Watts = 0.0;        // last step: heat flowing into the fluid (negative: out of it)
	double TotalJoules = 0.0;  // heat put into the fluid since it was added
};

/**
 * The simulated world. Plain data: no UObjects, no Actors, no engine or editor types.
 *
 * It owns the parts of the simulation and advances them together: the fluid networks, the heat
 * exchangers that tie fluids to the heat world, the heat solver of docs/sim-model.md, the process machines, and the
 * belts, in that
 * order. The world is advanced only by Step(), which the caller invokes on a fixed tick that is
 * separate from rendering. It never ticks itself.
 */
class AASIM_API FAASimWorld
{
public:
	/**
	 * Advances the simulation by one step of Dt seconds.
	 * A step with Dt <= 0, a Dt that is not finite or above AALimits::MaxStepSeconds is refused, and so is one too long for the
	 * heat solver (FAAHeatWorld::CanStep): nothing changes and false is returned. True if the step
	 * was taken.
	 */
	bool Step(float Dt);

	/** Puts the world back in its initial, empty state. */
	void Reset();

	/** Number of steps taken since construction or the last Reset(). */
	uint64 GetTickCount() const { return TickCount; }

	/** Simulated time in seconds since construction or the last Reset(). */
	double GetSimTimeSeconds() const { return SimTimeSeconds; }

	/** The heat solver. Empty until Heat.Init() is called. */
	FAAHeatWorld Heat;

	/** Belts carrying lots. */
	FAABeltSystem Belts;

	/** Process machines running recipes (spec 003a). Empty until Processes.Init() is called. Stepped after the heat solver. */
	FAAProcessSystem Processes;

	/** Pipes, pumps, tanks. Empty until Fluids.Init() is called. */
	FAAFluidSystem Fluids;

	// ---- Heat exchange between fluids and the heat world ----

	/**
	 * Adds a heat exchanger between the fluid in a pipe segment and a box of cells.
	 * U is in W/(m2 K), Area in m2. Returns its index, or -1 if the arguments are unusable or outside AALimits.
	 */
	int32 AddHeatExchanger(int32 FluidSegment, const FAACellBox& Box, double U, double Area);
	/** Adds a radiator between the fluid in a pipe segment and the outside air. */
	int32 AddRadiator(int32 FluidSegment, double U, double Area);
	void RemoveExchanger(int32 Index);
	int32 NumExchangers() const { return Exchangers.Num(); }
	const FAAHeatExchanger& GetExchanger(int32 Index) const { return Exchangers[Index]; }

	/** Heat given to the outside air by radiators since Reset, J (negative if they took heat in). */
	double GetEnergyRadiated() const { return EnergyRadiated; }

	/**
	 * Tells the belts and the fluid networks how many components the component table has, so that
	 * they refuse a composition that names a component outside it. False, and nothing changes, if
	 * either of them refuses (see their SetComponentCount).
	 */
	bool SetComponentTable(const FAAComponentTable& Components);

	/** Hash of the whole state, for determinism checks. */
	uint64 ComputeStateHash() const;

	// ---- Save and load ----

	/** Version written by Save. Load refuses anything else. */
	static constexpr uint32 SaveVersion = 10;

	/**
	 * Writes the whole world (heat cells, machines, fluid networks, exchangers, belts and the lots
	 * on them, process machines, their fires, stores) into OutBytes, in a versioned binary format
	 * with a checksum.
	 */
	bool Save(TArray<uint8>& OutBytes);
	/**
	 * Replaces the world with a saved one. A loaded world continues exactly as the saved one would
	 * have: stepping it gives the same bits. On any problem (not a save, another version, cut short,
	 * damaged) it returns false, says why in OutError, and leaves the world empty.
	 */
	bool Load(const TArray<uint8>& Bytes, FString& OutError);
	bool SaveToFile(const FString& Path, FString& OutError);
	bool LoadFromFile(const FString& Path, FString& OutError);

private:
	void StepExchangers(double Dt);
	bool SerializeBody(FArchive& Ar);

	TArray<FAAHeatExchanger> Exchangers;
	double EnergyRadiated = 0.0;

	uint64 TickCount = 0;
	double SimTimeSeconds = 0.0;
};
