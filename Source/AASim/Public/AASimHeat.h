#pragma once

#include "CoreMinimal.h"
#include "AASimLimits.h"

class FArchive;
class FAASimWorld;

/** One thermal material. What stores heat is already divided by the time scale (see AASim::LoadTimeScale); the rest is real. */
struct FAAMaterial
{
	FString Name;
	float Density = 1.0f;       // kg/m3
	float SpecificHeat = 1.0f;  // J/(kg K), divided by the time scale
	float Conductivity = 0.0f;  // W/(m K), real
	bool bIsSolid = false;      // solids take no part in buoyancy

	// Phase change (spec 003a, stage G). MeltingPoint 0: the material has none.
	// Below the melting point the cell is solid and goes by SolidSpecificHeat; above it, by
	// SpecificHeat; at it, the cell takes in (or gives out) LatentHeatFusion per kilogram without
	// changing temperature. Conductivity and bIsSolid are the same for both phases in this version.
	float MeltingPoint = 0.0f;        // kelvin
	float LatentHeatFusion = 0.0f;    // J/kg, divided by the time scale
	float SolidSpecificHeat = 0.0f;   // J/(kg K), divided by the time scale; 0 = the same as SpecificHeat
};

/** The list of thermal materials. Index 0 is what new chunks are filled with (air in the data file). */
class AASIM_API FAAMaterialTable
{
public:
	static constexpr int32 MaxMaterials = 64;

	/** Reads Data/materials.json style text (real values) and divides specific and latent heats by the time scale. */
	bool LoadFromJsonString(const FString& Json, FString& OutError, double InTimeScale = 1.0);
	/** The same from a file, with the time scale of <project>/Data/scale.json. */
	bool LoadFromFile(const FString& Path, FString& OutError);
	/** Loads <project>/Data/materials.json. */
	bool LoadDefault(FString& OutError);

	/** Adds a material whose specific and latent heats are already divided by the time scale. Returns its index, or -1 if the table is full or the values are unusable. */
	int32 Add(const FAAMaterial& Material);

	/** Index of the material with this name, or -1. */
	int32 Find(const TCHAR* Name) const;

	int32 Num() const { return Materials.Num(); }
	const FAAMaterial& operator[](int32 Index) const { return Materials[Index]; }

	/** What the heats were divided by when the table was loaded (1 if it was built by hand). */
	double TimeScale = 1.0;

private:
	TArray<FAAMaterial> Materials;
};

/** One kind of wall that can stand on a cell face (see Data/walls.json). */
struct FAAWallType
{
	FString Name;
	double Thickness = 0.1;      // m
	double Conductivity = 1.0;   // W/(m K), real. 0 is a perfect insulator.
};

/** The kinds of wall. Loaded from Data/walls.json. */
class AASIM_API FAAWallTable
{
public:
	/** Reads Data/walls.json style text (real values). */
	bool LoadFromJsonString(const FString& Json, FString& OutError, double InTimeScale = 1.0);
	/** The same from a file, with the time scale of <project>/Data/scale.json. */
	bool LoadFromFile(const FString& Path, FString& OutError);
	/** Loads <project>/Data/walls.json. */
	bool LoadDefault(FString& OutError);

	/** Adds a wall type. Returns its index, or -1 if the table is full (AALimits::MaxWallTypes) or a value is outside AALimits. */
	int32 Add(const FAAWallType& Type);
	int32 Find(const TCHAR* Name) const;
	int32 Num() const { return Types.Num(); }
	const FAAWallType& operator[](int32 Index) const { return Types[Index]; }

	/** The time scale the table was loaded with (1 if it was built by hand). */
	double TimeScale = 1.0;

private:
	TArray<FAAWallType> Types;
};

/** An axis of the cell grid. A wall stands on a face; a face is named by a cell and the axis it is square to. */
enum class EAAAxis : uint8
{
	X = 0,
	Y = 1,
	Z = 2,  // faces square to Z are floors and roofs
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
	Tripped,  // too hot: stopped until it cools below TReset
	Frozen,   // too cold: stopped until it warms above TFreezeReset (spec 003a)
};

/**
 * The temperatures a machine responds to, kelvin. The hot band is as before; the cold band is new
 * in spec 003a. Defaults load from Data/machines.json and are PLACEHOLDERS.
 */
struct AASIM_API FAAMachineThresholds
{
	float TWarn = 343.15f;            // above this it slows down
	float TTrip = 363.15f;            // at this it trips
	float TReset = 323.15f;           // a tripped machine restarts below this
	float TCold = 0.0f;               // below this it slows down. 0 = no cold band.
	float TFreeze = 0.0f;             // at this it stops
	float FreezeResetMargin = 0.0f;   // a frozen machine restarts only above TFreeze + this

	/** Reads the "defaults" object of Data/machines.json style text. */
	bool LoadFromJsonString(const FString& Json, FString& OutError);
	bool LoadFromFile(const FString& Path, FString& OutError);
	/** Loads <project>/Data/machines.json. */
	bool LoadDefault(FString& OutError);
	/** In range, in order, and a frozen machine can restart below its trip temperature. */
	bool IsUsable() const;
};

/** A heat-producing machine: a box of cells that receives waste heat while it runs. */
struct FAAMachine
{
	FAACellBox Box;
	float WasteHeatWatts = 0.0f;  // at full speed
	float TWarn = 0.0f;           // kelvin: above this it slows down
	float TTrip = 0.0f;           // kelvin: at this it trips
	float TReset = 0.0f;          // kelvin: a tripped machine restarts below this
	// The cold band (spec 003a). TCold = 0 means the machine has none and never minds the cold.
	float TCold = 0.0f;           // kelvin: below this it slows down
	float TFreeze = 0.0f;         // kelvin: at this it stops
	float TFreezeReset = 0.0f;    // kelvin: a frozen machine restarts only above this (TFreeze + the reset margin)

	EAAMachineState State = EAAMachineState::Running;
	float Speed = 1.0f;            // 0..1: HotFactor x ColdFactor
	float HotFactor = 1.0f;        // 0..1; falls linearly from 1 at TWarn to 0 at TTrip; 0 while tripped
	float ColdFactor = 1.0f;       // 0..1; falls linearly from 1 at TCold to 0 at TFreeze; 0 while frozen
	float MeanTemperature = 0.0f;  // as read by the last machine-response step
	bool bEnabled = true;          // a disabled machine makes no heat but still tracks its temperature
	int32 TripCount = 0;           // times it has tripped so far
	int32 FreezeCount = 0;         // times it has frozen so far

	bool HasColdBand() const { return TCold > 0.0f; }

	// Internal: chunks the box overlaps, and the speed at which those chunks were last woken.
	TArray<int32> Chunks;
	float WakeSpeed = 1.0f;
	// No longer used (always 0): cells hold energy in double since spec 003a, so nothing is owed.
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
	 * Heat loss through a cell face on the edge of the simulated region, W/(m2 K).
	 * A cell with N such faces relaxes toward ambient with h = N * coefficient / (rho * c * CellSize),
	 * which is the "dT = -h (T - T_amb) dt" of docs/sim-model.md, written per face so that the
	 * loss in watts does not depend on the cell size. 0 turns ambient loss off.
	 */
	float AmbientLossCoefficient = 5.0f;

	/** Which region faces lose heat: bit 0 = -X, 1 = +X, 2 = -Y, 3 = +Y, 4 = -Z (down), 5 = +Z (up, the sky). */
	uint8 AmbientLossFaces = 0x3F;

	/**
	 * Buoyancy, m2/s. Where a fluid cell is warmer than the fluid cell above it, the fraction
	 * BuoyancyDiffusivity * dt / CellSize^2 of that temperature excess moves up per substep (capped so
	 * that conduction, buoyancy and ambient loss together never take more than 95 % of a cell's energy;
	 * the placeholder values are far from the cap). Written as a diffusivity so the upward heat flow
	 * does not depend on the cell size.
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
	int32 NumFrozen = 0;
	int32 Substeps = 0;      // conduction substeps taken by the last Step
	int64 NumCells = 0;
	int64 AllocatedBytes = 0;
};

/** Where the time of Step() went, summed over steps. Wall-clock seconds; not part of the sim state. */
struct FAAHeatProfile
{
	double PrepareSeconds = 0.0;     // wake-ups, list of awake chunks, reference snapshots
	double SourcesSeconds = 0.0;     // machine heat
	double ConductionSeconds = 0.0;  // all substeps: conduction, buoyancy, ambient loss and the sleep test in one pass
	double BuoyancySeconds = 0.0;    // always 0 since spec 003a: part of the pass above
	double MachinesSeconds = 0.0;    // machine response and sleep bookkeeping
	int64 Steps = 0;
};

/**
 * The heat solver of docs/sim-model.md: a sparse grid of 16 x 16 x 16 cell chunks, each cell
 * holding its heat energy (joules above 0 K, in double) and a material index. A cell's temperature
 * is derived from its energy and is what queries return.
 *
 * Step(Dt) runs machine heat sources, then conduction, buoyancy and loss to ambient together, in as
 * many substeps as stability needs, then machine response. Heat moves in joules: what crosses a
 * face is one number, taken from one cell and given to the other, so the energy books close to the
 * rounding of a double. Temperatures are double-buffered, so a step's result does not depend on
 * the order in which cells or chunks are visited, and the serial and the parallel path give the
 * same bits. Plain data, no UObjects.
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
	 * where a cell stopped at a limit. A caller that needs exact books counts what is returned.
	 * More than AALimits::MaxHeatPerCall joules either way, NaN or infinity is refused: 0 is
	 * returned and nothing changes.
	 */
	double AddHeat(const FAACellBox& Box, double Joules);

	/** Temperature of a cell; ambient if the cell is in no chunk. */
	float GetTemperature(const FIntVector& Cell) const;
	/** Heat energy of a cell, joules above 0 K; 0 if the cell is in no chunk. */
	double GetEnergy(const FIntVector& Cell) const;
	/** Heat capacity of one cell of a material, J/K; 0 for an unknown material. */
	double GetCellHeatCapacity(int32 MaterialIndex) const { return CellHeatCapacity.IsValidIndex(MaterialIndex) ? CellHeatCapacity[MaterialIndex] : 0.0; }
	/**
	 * How much of a cell is melted, 0 (all solid) to 1 (all liquid): where its energy stands between
	 * the start and the end of melting. 0 for a material with no melting point or a cell in no chunk.
	 */
	double GetMeltedFraction(const FIntVector& Cell) const;
	/** Joules a cell of a material holds at a temperature (for a material that melts: all solid at the melting point itself, all liquid above it). */
	double GetCellEnergyAt(int32 MaterialIndex, double Kelvin) const { return CellHeatCapacity.IsValidIndex(MaterialIndex) ? EnergyAt(MaterialIndex, Kelvin) : 0.0; }
	/** Bytes of state the solver keeps per cell (energy, two temperature buffers, sleep reference, materials). */
	static int32 GetBytesPerCell();
	/** Material of a cell; 0 if the cell is in no chunk. */
	int32 GetMaterial(const FIntVector& Cell) const;
	bool HasChunkAt(const FIntVector& Cell) const;
	/** Mean temperature over a box. Cells in no chunk count as ambient. */
	double GetMeanTemperature(const FAACellBox& Box) const;
	/**
	 * Heat capacity of the cells in a box, J/K. Cells in no chunk count as nothing. A cell of a
	 * material that melts counts as it is now: its solid's heat capacity below the melting point,
	 * its liquid's from there up.
	 */
	double GetHeatCapacity(const FAACellBox& Box) const;

	/**
	 * The box seen as one lump, as a heat exchanger sees it. Its temperature is the mean weighted by
	 * heat capacity (cells in no chunk are left out), and heat added to the lump changes every
	 * cell by the same number of kelvin, so the lump's temperature moves by exactly joules / capacity
	 * whatever the box is made of, unless a cell stops at 0 K or at AALimits::MaxTemperature, or is
	 * melting or freezing: such a cell takes its share as latent heat and changes by less. No cell
	 * ever changes by more kelvin than the lump was meant to.
	 * Returns the joules really added, and refuses what AddHeat refuses. Never creates chunks.
	 */
	double GetLumpTemperature(const FAACellBox& Box) const;
	double AddHeatAsLump(const FAACellBox& Box, double Joules);

	/** False if Step(Dt) would be refused: Dt is not a positive number, is above AALimits::MaxStepSeconds, or needs too many substeps. */
	bool CanStep(float Dt) const;

	// ---- Walls on cell faces (spec 003a, stage C) ----
	//
	// Any face between two cells can carry a wall. A face is named by a cell and an axis: it is the
	// face on the low side of that cell, between it and the cell before it on that axis. So the
	// wall on (Cell, X) stands between Cell - (1, 0, 0) and Cell; floors and roofs are walls on Z.
	//
	// A wall conducts across its face in series with the two half-cells: the face passes
	// 1 / (R_half_a + R_wall + R_half_b) watts per kelvin, with R_wall = thickness / (k x area).
	// And it blocks buoyancy through that face. A face with no wall is open. In this version a wall
	// is a resistance only: it holds no heat of its own. A wall on a face at the edge of the
	// simulated region (no chunk on the other side) does nothing: loss to ambient is not changed by it.

	/**
	 * Gives the world its kinds of wall. May be called again later with a longer table. Refused
	 * (false, nothing changes) if the table has more than AALimits::MaxWallTypes types or fewer than
	 * a wall already standing needs.
	 */
	bool SetWallTypes(const FAAWallTable& InWalls);
	const FAAWallTable& GetWallTypes() const { return WallTypes; }

	/**
	 * Puts a wall of one type on the low face (on Axis) of every cell in the box, replacing what
	 * stands there. A 4 x 4 m wall at x = 10 is the box (10, 0, 0) to (11, 4, 4) with Axis X: 16
	 * faces at 1 m cells. Creates chunks as needed. Returns the number of faces set, or 0 if refused
	 * (unknown wall type, empty or absurd box).
	 */
	int32 SetWalls(const FAACellBox& Cells, EAAAxis Axis, int32 WallType);
	/** Takes the walls off the low face (on Axis) of every cell in the box. Returns how many were standing. */
	int32 ClearWalls(const FAACellBox& Cells, EAAAxis Axis);
	/** One face. */
	bool SetWall(const FIntVector& Cell, EAAAxis Axis, int32 WallType) { return SetWalls(FAACellBox(Cell, Cell + FIntVector(1, 1, 1)), Axis, WallType) == 1; }
	bool ClearWall(const FIntVector& Cell, EAAAxis Axis) { return ClearWalls(FAACellBox(Cell, Cell + FIntVector(1, 1, 1)), Axis) == 1; }
	/** Wall type on the low face (on Axis) of a cell, or -1 if the face is open. */
	int32 GetWall(const FIntVector& Cell, EAAAxis Axis) const;
	/**
	 * Walls all round a room: on the six sides of the box of cells (floor and roof included).
	 * Returns the number of faces set, or 0 if refused.
	 */
	int32 SetWallsAround(const FAACellBox& Room, int32 WallType);
	/** Wall faces standing in the whole world. */
	int64 NumWallFaces() const;
	/**
	 * What the low face (on Axis) of a cell passes by conduction, in watts per kelvin of difference
	 * between the two cells: the two half-cells in series, and the wall if there is one. 0 if either
	 * cell is in no chunk. For overlays and tests; the solver uses the same numbers.
	 */
	double GetFaceConductance(const FIntVector& Cell, EAAAxis Axis) const;

	// ---- Machines ----

	/**
	 * Adds a machine. If BodyMaterial >= 0 the box is filled with that material first.
	 * WasteHeatWatts may be negative (the machine then cools its box, down to 0 K at most) and is
	 * at most AALimits::MaxMachineWatts either way; the three temperatures are from 0 to
	 * AALimits::MaxTemperature.
	 * Returns the machine's index, or -1 if the box is empty or too large or a value is out of range.
	 */
	int32 AddMachine(const FAACellBox& Box, float WasteHeatWatts, float TWarn, float TTrip, float TReset, int32 BodyMaterial = -1);
	/**
	 * The same, with a cold band as well (spec 003a): all six temperatures at once. Refused (-1) if
	 * the thresholds are not usable (see FAAMachineThresholds::IsUsable). The machine responds to
	 * the temperature it starts at straight away: one added in the cold starts slow, or frozen.
	 */
	int32 AddMachine(const FAACellBox& Box, float WasteHeatWatts, const FAAMachineThresholds& Thresholds, int32 BodyMaterial = -1);
	/**
	 * Gives a machine a cold band, or changes it: below TCold it slows linearly, at TFreeze it stops,
	 * and it restarts only above TFreeze + ResetMargin. Speed = hot factor x cold factor. (0, 0, 0)
	 * takes the band away. Refused (false, nothing changes) unless 0 <= TFreeze <= TCold, the margin
	 * is not negative and TFreeze + ResetMargin is below the machine's trip temperature. The machine
	 * responds to its present temperature straight away.
	 */
	bool SetMachineColdBand(int32 Index, float TCold, float TFreeze, float ResetMargin);
	/**
	 * Heat from what a machine does, on top of its steady waste heat: a process machine's recipe
	 * heat (spec 003a). Joules go into the machine's cells and are booked as energy from machines;
	 * a negative amount takes heat out (down to 0 K at most). Returns the joules the cells took.
	 * Refused (0) if the machine does not exist or Joules is not finite or is beyond
	 * AALimits::MaxMachineWatts x AALimits::MaxStepSeconds either way.
	 */
	double AddMachineHeat(int32 Index, double Joules);
	int32 NumMachines() const { return Machines.Num(); }
	const FAAMachine& GetMachine(int32 Index) const { return Machines[Index]; }
	void SetMachineEnabled(int32 Index, bool bEnabled);
	/** Refused (nothing changes) beyond AALimits::MaxMachineWatts either way. */
	void SetMachineWatts(int32 Index, float WasteHeatWatts);

	// ---- Stepping ----

	/** Advances the world by Dt seconds. A Dt that is zero, negative, not a number or above AALimits::MaxStepSeconds is refused: nothing changes. */
	void Step(float Dt);

	/** How far under the stability limit a conduction substep is kept. */
	static constexpr double StabilityMargin = 0.9;
	/**
	 * The longest step that needs no substeps, in seconds: StabilityMargin x GetStabilityLimit().
	 * A longer step is cut into ceil(Dt / this) equal substeps.
	 */
	double GetMaxStableDt() const { return MaxStableDt; }
	/**
	 * The stability limit of explicit conduction, CellSize^2 / (6 * alpha_max), in seconds: the step
	 * at which the most diffusive cell, with every neighbour at 0 K, would give away all its energy.
	 */
	double GetStabilityLimit() const { return StabilityLimit; }
	/** alpha_max: the largest effective diffusivity k_ij / (rho_i c_i) over all pairs of materials, m2/s. */
	double GetMaxDiffusivity() const { return MaxDiffusivity; }

	// ---- Queries ----

	/** Total stored heat energy: the sum of every cell's energy, in joules above 0 K. */
	double GetTotalEnergy() const;
	/** Joules put in by machines, and lost to ambient, since Init. Sleeping chunks add to neither. */
	double GetEnergyFromMachines() const { return EnergyFromMachines; }
	/** Joules put into cells by bodies that are not cells (lots on belts, spec 003a) since Init: negative if they took more than they gave. */
	double GetEnergyFromBodies() const { return EnergyFromBodies; }

	/**
	 * Heat exchange between one cell and a body that is not a cell (a lot on a belt), for Dt seconds
	 * through UA watts per kelvin. The body has heat capacity BodyHeatCapacity (J/K) and energy
	 * BodyEnergy (J above 0 K), which is changed. The two approach their common temperature and
	 * never pass it, whatever UA and Dt are. Returns the joules the cell got (negative: gave), which
	 * are booked under GetEnergyFromBodies. Nothing happens (0) if the cell is in no chunk or a
	 * value is unusable.
	 */
	double ExchangeWithCell(const FIntVector& Cell, double BodyHeatCapacity, double& BodyEnergy, double UA, double Dt);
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
	void RebuildWallDerived();
	double WallFaceConductance(int32 MaterialA, int32 MaterialB, int32 WallType) const;
	void CollectMachineChunks(FAAMachine& Machine) const;

	void StepChunk(FChunk& Chunk, bool bMeasureDelta) const;
	void ApplySources(float Dt);
	void UpdateMachines();
	void RespondToTemperature(FAAMachine& Machine, float Mean);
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
	FAAWallTable WallTypes;

	// Per material, derived in RebuildDerived.
	TArray<double> CellHeatCapacity;  // rho * c * CellSize^3, J/K per cell
	TArray<double> InvCellHeatCapacity;  // 1 / the above
	// What the stability limit and the caps go by: the cell's smallest heat capacity (for a material
	// that melts, the smaller of its solid and liquid ones; otherwise the same numbers as above).
	TArray<double> StableCellHeatCapacity;
	TArray<double> InvStableCellHeatCapacity;
	// Materials that melt. Energy runs: solid up to MeltStartEnergy (= solid capacity x melting
	// point), the latent heat from there to MeltEndEnergy, liquid above.
	TArray<uint8> PhaseFlags;
	TArray<double> SolidCellHeatCapacity;
	TArray<double> MeltKelvin;
	TArray<double> MeltStartEnergy;
	TArray<double> MeltEndEnergy;
	TArray<double> CellEnergyMax;        // what a cell holds at AALimits::MaxTemperature, J
	TArray<double> FaceConductance;      // per pair of materials: the two half-cells in series, W/K
	TArray<double> MaxFaceConductance;   // per material: its best face
	TArray<uint8> SolidFlags;
	TArray<double> HalfCellResistance;   // per material: half a cell across one face, K/W (infinite for a perfect insulator)
	TArray<double> WallResistance;       // per wall type: the wall across one face, K/W
	TArray<double> WallConductCoef;      // per wall type and pair of materials, for one substep, J/K
	double MaxDiffusivity = 0.0;
	double StabilityLimit = 0.0;
	double MaxStableDt = 0.0;

	// Derived in UpdateCoefficients for one substep of the current Dt, in joules per kelvin of
	// temperature difference. The per-pair tables are symmetric: one number per pair of materials.
	TArray<double> ConductCoef;   // per pair: through a shared face
	TArray<double> BuoyancyCoef;  // per pair: carried up per kelvin of excess, 0 unless both are fluids
	TArray<double> LossCoef;      // per material: through one exposed face
	float CoefDt = -1.0f;
	int32 Substeps = 1;

	TArray<int32> ActiveChunks;   // scratch: chunks stepped this tick
	TArray<uint8> SleepCandidate; // scratch

	/** Kelvin of a cell of this material holding this energy. The exact value, and the float the solver and the queries use. */
	FORCEINLINE double PhaseTemperature(int32 Material, double Energy) const
	{
		if (Energy <= MeltStartEnergy[Material])
		{
			return Energy / SolidCellHeatCapacity[Material];
		}
		if (Energy >= MeltEndEnergy[Material])
		{
			return MeltKelvin[Material] + (Energy - MeltEndEnergy[Material]) * InvCellHeatCapacity[Material];
		}
		return MeltKelvin[Material];  // melting: the energy goes into the change, not the temperature
	}
	FORCEINLINE double PhaseEnergy(int32 Material, double Kelvin) const
	{
		return Kelvin <= MeltKelvin[Material] ? SolidCellHeatCapacity[Material] * Kelvin : MeltEndEnergy[Material] + CellHeatCapacity[Material] * (Kelvin - MeltKelvin[Material]);
	}
	/** J/K of a cell as it is now: a material that melts has the heat capacity of its solid below the melting point. */
	FORCEINLINE double CellCapacityNow(int32 Material, double Energy) const
	{
		return (PhaseFlags[Material] && Energy < MeltStartEnergy[Material]) ? SolidCellHeatCapacity[Material] : CellHeatCapacity[Material];
	}
	FORCEINLINE double TemperatureOfExact(int32 Material, double Energy) const { return PhaseFlags[Material] ? PhaseTemperature(Material, Energy) : Energy * InvCellHeatCapacity[Material]; }
	FORCEINLINE float TemperatureOf(int32 Material, double Energy) const { return PhaseFlags[Material] ? static_cast<float>(PhaseTemperature(Material, Energy)) : static_cast<float>(Energy * InvCellHeatCapacity[Material]); }
	/** Joules a cell of this material holds at this temperature. */
	FORCEINLINE double EnergyAt(int32 Material, double Kelvin) const { return PhaseFlags[Material] ? PhaseEnergy(Material, Kelvin) : CellHeatCapacity[Material] * Kelvin; }

	uint64 StepCount = 0;
	double EnergyFromMachines = 0.0;
	double EnergyFromBodies = 0.0;
	double EnergyLostToAmbient = 0.0;

	FAAHeatProfile Profile;
};
