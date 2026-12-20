#pragma once

#include "CoreMinimal.h"
#include "AASimLimits.h"

class FArchive;
class FAASimWorld;

/** One thermal material. The values held here are already game-scaled (see Data/materials.json). */
struct FAAMaterial
{
	FString Name;
	float Density = 1.0f;       // kg/m3
	float SpecificHeat = 1.0f;  // J/(kg K), game-scaled
	float Conductivity = 0.0f;  // W/(m K), game-scaled
	bool bIsSolid = false;      // solids take no part in buoyancy
};

/** The list of thermal materials. Index 0 is what new chunks are filled with (air in the data file). */
class AASIM_API FAAMaterialTable
{
public:
	static constexpr int32 MaxMaterials = 64;

	/** Reads Data/materials.json style text and applies the scale factors it states. */
	bool LoadFromJsonString(const FString& Json, FString& OutError);
	bool LoadFromFile(const FString& Path, FString& OutError);
	/** Loads <project>/Data/materials.json. */
	bool LoadDefault(FString& OutError);

	/** Adds a material whose values are already game-scaled. Returns its index, or -1 if the table is full or the values are unusable. */
	int32 Add(const FAAMaterial& Material);

	/** Index of the material with this name, or -1. */
	int32 Find(const TCHAR* Name) const;

	int32 Num() const { return Materials.Num(); }
	const FAAMaterial& operator[](int32 Index) const { return Materials[Index]; }

	/** The factors the file asked for (1 if built by hand). Kept so tools can show them. */
	double ConductivityScale = 1.0;
	double SpecificHeatScale = 1.0;

private:
	TArray<FAAMaterial> Materials;
};

/** A box of cells. Min is inside, Max is one past the end, like a half-open range on each axis. */
struct FAACellBox
{
	FIntVector Min = FIntVector::ZeroValue;
	FIntVector Max = FIntVector::ZeroValue;

	FAACellBox() = default;
	FAACellBox(const FIntVector& InMin, const FIntVector& InMax) : Min(InMin), Max(InMax) {}

	bool IsEmpty() const { return Max.X <= Min.X || Max.Y <= Min.Y || Max.Z <= Min.Z; }
	/** Cells in the box. A box with more cells than an int64 can count gives the largest int64. */
	int64 NumCells() const
	{
		if (IsEmpty())
		{
			return 0;
		}
		// Each edge is at most 2^32 - 1 cells: worked out in 64 bits, where neither the differences nor
		// the product of two of them can overflow.
		const uint64 X = static_cast<uint64>(static_cast<int64>(Max.X) - Min.X);
		const uint64 Y = static_cast<uint64>(static_cast<int64>(Max.Y) - Min.Y);
		const uint64 Z = static_cast<uint64>(static_cast<int64>(Max.Z) - Min.Z);
		const uint64 Layer = X * Y;
		return Layer > static_cast<uint64>(MAX_int64) / Z ? MAX_int64 : static_cast<int64>(Layer * Z);
	}
};

enum class EAAMachineState : uint8
{
	Running,
	Tripped,
};

/** A heat-producing machine: a box of cells that receives waste heat while it runs. */
struct FAAMachine
{
	FAACellBox Box;
	float WasteHeatWatts = 0.0f;  // at full speed
	float TWarn = 0.0f;           // kelvin: above this it slows down
	float TTrip = 0.0f;           // kelvin: at this it trips
	float TReset = 0.0f;          // kelvin: a tripped machine restarts below this

	EAAMachineState State = EAAMachineState::Running;
	float Speed = 1.0f;            // 0..1; falls linearly from 1 at TWarn to 0 at TTrip; 0 while tripped
	float MeanTemperature = 0.0f;  // as read by the last machine-response step
	bool bEnabled = true;          // a disabled machine makes no heat but still tracks its temperature
	int32 TripCount = 0;           // times it has tripped so far

	// Internal: chunks the box overlaps, and the speed at which those chunks were last woken.
	TArray<int32> Chunks;
	float WakeSpeed = 1.0f;
	// Internal: heat owed to the cells. A float temperature cannot take every small amount of heat
	// exactly; what rounding kept back or gave too much is settled on the next tick.
	double CarryJoules = 0.0;
};

/** Settings of one heat world. All defaults are placeholders. */
struct FAAHeatParams
{
	/** Edge length of a cell in metres. 1.0 and 0.5 are the supported sizes; anything positive works. */
	float CellSize = 1.0f;

	/** Temperature of everything outside the simulated chunks, in kelvin. */
	float AmbientTemperature = 263.15f;

	/**
	 * Heat loss through a cell face on the edge of the simulated region, W/(m2 K), game-scaled.
	 * A cell with N such faces relaxes toward ambient with h = N * coefficient / (rho * c * CellSize),
	 * which is the "dT = -h (T - T_amb) dt" of docs/sim-model.md, written per face so that the
	 * loss in watts does not depend on the cell size. 0 turns ambient loss off.
	 */
	float AmbientLossCoefficient = 5.0f;

	/** Which region faces lose heat: bit 0 = -X, 1 = +X, 2 = -Y, 3 = +Y, 4 = -Z (down), 5 = +Z (up, the sky). */
	uint8 AmbientLossFaces = 0x3F;

	/**
	 * Buoyancy, m2/s. Where a fluid cell is warmer than the fluid cell above it, the fraction
	 * BuoyancyDiffusivity * dt / CellSize^2 (at most 0.5) of that temperature excess moves up per
	 * step. Written as a diffusivity so the upward heat flow does not depend on the cell size.
	 * 0 turns buoyancy off.
	 */
	float BuoyancyDiffusivity = 1.0f;

	/**
	 * Sleeping. A chunk keeps a reference copy of its temperatures. While no cell has moved more
	 * than SleepThreshold (kelvin) from that reference, the chunk counts as quiet; after
	 * SleepAfterSteps quiet steps in a row it sleeps and is skipped. When a cell does move that
	 * far, the chunk counts as changed: it takes a new reference and wakes its six neighbours.
	 * Measuring against a kept reference, and not step to step, means a slow drift is not mistaken
	 * for rest: the slowest drift that still keeps a chunk awake is SleepThreshold / SleepAfterSteps
	 * per step. The threshold sits a few float steps above zero (one float step is 3e-5 K near
	 * 300 K) so that a steady state that flickers by a step or two can still sleep.
	 */
	bool bEnableSleeping = true;
	float SleepThreshold = 1.0e-4f;
	int32 SleepAfterSteps = 64;

	/**
	 * Step rows of cells that are all one material four cells at a time. Off, every cell goes through
	 * the general one-at-a-time code: the reference. Results are bitwise identical either way.
	 */
	bool bUseFastKernels = true;

	/** Step chunks on several threads. Results are bitwise identical either way. */
	bool bParallel = true;
};

struct FAAHeatStats
{
	int32 NumChunks = 0;
	int32 NumAwake = 0;
	int32 NumAsleep = 0;
	int32 NumMachines = 0;
	int32 NumTripped = 0;
	int32 Substeps = 0;      // conduction substeps taken by the last Step
	int64 NumCells = 0;
	int64 AllocatedBytes = 0;
};

/** Where the time of Step() went, summed over steps. Wall-clock seconds; not part of the sim state. */
struct FAAHeatProfile
{
	double PrepareSeconds = 0.0;     // wake-ups, list of awake chunks, reference snapshots
	double SourcesSeconds = 0.0;     // machine heat
	double ConductionSeconds = 0.0;  // all conduction substeps
	double BuoyancySeconds = 0.0;    // buoyancy, ambient loss and the sleep test
	double MachinesSeconds = 0.0;    // machine response and sleep bookkeeping
	int64 Steps = 0;
};

/**
 * The heat solver of docs/sim-model.md: a sparse grid of 16 x 16 x 16 cell chunks, each cell
 * holding a temperature (kelvin) and a material index.
 *
 * Step(Dt) runs, in this order: machine heat sources, conduction, buoyancy, loss to ambient,
 * machine response. Temperatures are double-buffered, so a step's result does not depend on the
 * order in which cells or chunks are visited, and the serial and the parallel path give the same
 * bits. Plain data, no UObjects.
 *
 * Cells outside every chunk are not simulated: they read as ambient air and conduct nothing.
 * Faces on the edge of the simulated region lose heat to ambient instead (AmbientLossCoefficient).
 */
class AASIM_API FAAHeatWorld
{
public:
	static constexpr int32 ChunkSize = 16;
	static constexpr int32 CellsPerChunk = ChunkSize * ChunkSize * ChunkSize;

	FAAHeatWorld();
	~FAAHeatWorld();
	FAAHeatWorld(const FAAHeatWorld&) = delete;
	FAAHeatWorld& operator=(const FAAHeatWorld&) = delete;

	/** Empties the world and gives it materials and settings. Returns false if the materials or the cell size are unusable. */
	bool Init(const FAAMaterialTable& InMaterials, const FAAHeatParams& InParams);
	bool IsInitialized() const { return NumMaterials > 0; }

	const FAAHeatParams& GetParams() const { return Params; }
	const FAAMaterialTable& GetMaterials() const { return Materials; }

	/** These settings may be changed between steps. */
	void SetParallel(bool bInParallel) { Params.bParallel = bInParallel; }
	void SetFastKernels(bool bEnabled) { Params.bUseFastKernels = bEnabled; }
	void SetSleepingEnabled(bool bEnabled);
	void SetAmbientTemperature(float Kelvin);

	// ---- Cells. Writing to a cell creates its chunk (air at ambient) if needed. ----

	/**
	 * Creates every chunk the box touches. A box that would need more than about a million chunks
	 * is refused (nothing happens); the same holds for every call below that creates chunks.
	 */
	void EnsureChunks(const FAACellBox& Box);
	void SetMaterial(const FAACellBox& Box, int32 MaterialIndex);
	/** Refused (nothing changes, no chunk is made) below 0 K, above AALimits::MaxTemperature, or for NaN. */
	void SetTemperature(const FAACellBox& Box, float Kelvin);
	/**
	 * Adds heat (joules, may be negative) spread evenly by volume over the box: every cell gets the
	 * same joules. (Heat exchangers use AddHeatAsLump, which gives every cell the same kelvin.)
	 * A cell holds no less than nothing: heat is removed only down to 0 K, and added only up to
	 * AALimits::MaxTemperature. What a cell could not give or take is left out.
	 * Returns the joules the cells really took (negative: really gave). That is less than was asked
	 * where a cell stopped at a limit, and float temperatures round, so it can differ a little
	 * anyway. A caller that needs exact books counts what is returned.
	 * More than AALimits::MaxHeatPerCall joules either way, NaN or infinity is refused: 0 is
	 * returned and nothing changes.
	 */
	double AddHeat(const FAACellBox& Box, double Joules);

	/** Temperature of a cell; ambient if the cell is in no chunk. */
	float GetTemperature(const FIntVector& Cell) const;
	/** Material of a cell; 0 if the cell is in no chunk. */
	int32 GetMaterial(const FIntVector& Cell) const;
	bool HasChunkAt(const FIntVector& Cell) const;
	/** Mean temperature over a box. Cells in no chunk count as ambient. */
	double GetMeanTemperature(const FAACellBox& Box) const;
	/** Heat capacity of the cells in a box, J/K. Cells in no chunk count as nothing. */
	double GetHeatCapacity(const FAACellBox& Box) const;

	/**
	 * The box seen as one lump, as a heat exchanger sees it. Its temperature is the mean weighted by
	 * heat capacity (cells in no chunk are left out), and heat added to the lump changes every
	 * cell by the same number of kelvin, so the lump's temperature moves by exactly joules / capacity
	 * whatever the box is made of, unless a cell stops at 0 K or at AALimits::MaxTemperature.
	 * Returns the joules really added, and refuses what AddHeat refuses. Never creates chunks.
	 */
	double GetLumpTemperature(const FAACellBox& Box) const;
	double AddHeatAsLump(const FAACellBox& Box, double Joules);

	/** False if Step(Dt) would be refused: Dt is not a positive number, is above AALimits::MaxStepSeconds, or needs too many substeps. */
	bool CanStep(float Dt) const;

	// ---- Machines ----

	/**
	 * Adds a machine. If BodyMaterial >= 0 the box is filled with that material first.
	 * WasteHeatWatts may be negative (the machine then cools its box, down to 0 K at most) and is
	 * at most AALimits::MaxMachineWatts either way; the three temperatures are from 0 to
	 * AALimits::MaxTemperature.
	 * Returns the machine's index, or -1 if the box is empty or too large or a value is out of range.
	 */
	int32 AddMachine(const FAACellBox& Box, float WasteHeatWatts, float TWarn, float TTrip, float TReset, int32 BodyMaterial = -1);
	int32 NumMachines() const { return Machines.Num(); }
	const FAAMachine& GetMachine(int32 Index) const { return Machines[Index]; }
	void SetMachineEnabled(int32 Index, bool bEnabled);
	/** Refused (nothing changes) beyond AALimits::MaxMachineWatts either way. */
	void SetMachineWatts(int32 Index, float WasteHeatWatts);

	// ---- Stepping ----

	/** Advances the world by Dt seconds. A Dt that is zero, negative, not a number or above AALimits::MaxStepSeconds is refused: nothing changes. */
	void Step(float Dt);

	/** The largest conduction step that needs no substeps: CellSize^2 / (6 * alpha_max), in seconds. */
	double GetMaxStableDt() const { return MaxStableDt; }
	/** alpha_max: the largest effective diffusivity k_ij / (rho_i c_i) over all pairs of materials, m2/s. */
	double GetMaxDiffusivity() const { return MaxDiffusivity; }

	// ---- Queries ----

	/** Total stored heat energy: sum of rho * c * V * T over all cells of all chunks, in joules. */
	double GetTotalEnergy() const;
	/** Joules put in by machines, and lost to ambient, since Init. Sleeping chunks add to neither. */
	double GetEnergyFromMachines() const { return EnergyFromMachines; }
	double GetEnergyLostToAmbient() const { return EnergyLostToAmbient; }

	FAAHeatStats GetStats() const;
	uint64 GetStepCount() const { return StepCount; }

	/**
	 * The most chunks the box of one machine or one heat exchanger may touch: an 8 x 8 x 8 block of
	 * chunks, a cube of 128 m at 1 m cells. Larger boxes are refused, here and when loading a save.
	 */
	static constexpr int64 MaxDeviceChunks = 512;
	/** Whether the box touches at most MaxChunks chunk positions (whether those chunks exist or not). */
	static bool BoxSpansAtMost(const FAACellBox& Box, int64 MaxChunks);

	/** Time spent in each phase of Step() since the last ResetProfile(). */
	const FAAHeatProfile& GetProfile() const { return Profile; }
	void ResetProfile() { Profile = FAAHeatProfile(); }

	/** FNV-1a hash of every chunk's coordinates, temperatures and materials and of every machine's state. For determinism checks. */
	uint64 ComputeStateHash() const;

	/**
	 * Copies one horizontal layer of temperatures (z = CellZ) for x in [MinX, MaxX) and
	 * y in [MinY, MaxY) into Out, row by row (y outer, x inner). Used for heat-map pictures.
	 * A rectangle of more than AALimits::MaxSliceCells cells is refused: Out is left empty.
	 */
	void CopySlice(int32 CellZ, int32 MinX, int32 MinY, int32 MaxX, int32 MaxY, TArray<float>& Out) const;

	/** Saves or loads the whole state. Returns false (leaving an empty world) if loading fails. */
	bool Serialize(FArchive& Ar);

private:
	friend class FAASimWorld;  // heat exchangers move heat with DepositLump, which has no limit per call

	struct FChunk;

	FChunk* FindChunk(const FIntVector& ChunkCoord) const;
	int32 FindChunkIndex(const FIntVector& ChunkCoord) const;
	int32 GetOrCreateChunk(const FIntVector& ChunkCoord);
	void LinkChunk(int32 Index);
	void WakeChunk(int32 Index);
	void WakeChunkAndNeighbours(int32 Index);
	double DepositHeat(const FAACellBox& Box, double Joules, bool bCreate, bool bWake, bool* bOutLimited = nullptr);
	double DepositLump(const FAACellBox& Box, double Joules);
	void RebuildDerived();
	void UpdateCoefficients(float Dt);
	void RefreshDirtyChunks();
	void RebuildPadMat(FChunk& Chunk) const;
	void RebuildExposed(FChunk& Chunk) const;
	void CollectMachineChunks(FAAMachine& Machine) const;

	void ConductChunk(FChunk& Chunk) const;
	void BuoyancyAndLossChunk(FChunk& Chunk, bool bMeasureDelta) const;
	void ApplySources(float Dt);
	void UpdateMachines();
	void UpdateSleeping();

	template <typename FuncType>
	void ForEachChunkSpan(const FAACellBox& Box, bool bCreate, FuncType&& Func);
	template <typename FuncType>
	void ForEachChunkSpanConst(const FAACellBox& Box, FuncType&& Func) const;

	FAAMaterialTable Materials;
	FAAHeatParams Params;
	int32 NumMaterials = 0;

	TArray<TUniquePtr<FChunk>> Chunks;
	TMap<FIntVector, int32> ChunkMap;
	TArray<FAAMachine> Machines;

	// Per material, derived in RebuildDerived.
	TArray<double> CellHeatCapacity;  // rho * c * CellSize^3, J/K per cell
	TArray<uint8> SolidFlags;
	double MaxDiffusivity = 0.0;
	double MaxStableDt = 0.0;

	// Per pair of materials, derived in UpdateCoefficients for the current Dt. Row = the cell's own material.
	TArray<float> ConductCoef;   // dt_sub * k_ij / (rho_i c_i dx^2)
	TArray<float> BuoyancyCoef;  // fraction of the excess moved, 0 unless both are fluids
	TArray<float> LossCoef;      // per material and exposed face: coefficient * dt / (rho c dx)
	float CoefDt = -1.0f;
	int32 Substeps = 1;

	TArray<int32> ActiveChunks;   // scratch: chunks stepped this tick
	TArray<uint8> SleepCandidate; // scratch

	uint64 StepCount = 0;
	double EnergyFromMachines = 0.0;
	double EnergyLostToAmbient = 0.0;

	FAAHeatProfile Profile;
};
