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

	// What the wall itself stores (spec 004, A2). Only a world with rooms goes by these two
	// (FAAHeatParams::bRooms); without rooms a wall is a resistance and nothing else.
	double HeatCapacity = 0.0;   // J/(m2 K) of wall face, divided by the time scale. 0: the wall holds no heat.
	int32 Layers = 1;            // layers in series the heat is held in, 1 to AALimits::MaxWallLayers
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

	/** For what neither heat nor cold ever stops: a stove, a kiln, a bloomery (spec 004, A4). It always runs at full speed. */
	static FAAMachineThresholds NoLimits();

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
	bool bAlive = true;           // false: removed. The index is free and the next AddMachine may get it.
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
	/**
	 * Kelvin: what the machine responds to, as read at the end of the last step. In a world with rooms
	 * (spec 004, A4) it is the mean of the air cells that touch its sides or its top with no wall
	 * between; an outdoor cell counts with the outdoor temperature. If it touches no air, and in a
	 * world without rooms, it is the machine's own temperature.
	 */
	float MeanTemperature = 0.0f;
	/** Kelvin: the mean of the machine's own cells, as read at the end of the last step. */
	float BodyTemperature = 0.0f;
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

/**
 * An opening in a wall, a floor or a roof (spec 004, A3): a door, a wall vent, a roof vent. It takes
 * whole cell faces and joins what lies on either side of them: a room and outdoors, or two rooms.
 *
 * A wall of its own type stands in its faces, open or shut: AddOpening puts it there and
 * RemoveOpening takes it away. So a door always closes a room, and an open one goes on conducting
 * like a shut one; what being open adds is the air that passes.
 */
struct AASIM_API FAAOpening
{
	/** Its faces: the low face, on Axis, of every cell in this box, as in SetWalls. The box is one cell thick on Axis. */
	FAACellBox Cells;
	EAAAxis Axis = EAAAxis::X;
	/** The kind of wall in its faces: an index into the world's wall types. */
	int32 WallType = -1;
	/** m2 of air that passes when it is open. */
	double Area = 0.0;
	/** m from its lower edge to its upper edge. 0 for one that lies flat, like a vent in a roof. */
	double Height = 0.0;
	/** m: the height of its middle, counted from the bottom of cell layer z = 0. (A 2 m door on a floor whose air starts at cell z = 1 has its middle at 2.) */
	double Middle = 0.0;
	bool bOpen = false;

	/**
	 * The opening that fills these faces from edge to edge: area, height and middle are worked out
	 * from the box. A door of 1 x 2 m is two faces one above the other, a roof vent of 2 m2 is two
	 * faces on Z side by side.
	 */
	static FAAOpening OnFaces(const FAACellBox& Cells, EAAAxis Axis, int32 WallType, bool bOpen = false, float CellSize = 1.0f);

	// What the world says about it.
	bool bAlive = false;   // false: removed, or never added
	int32 RoomLow = -1;    // the room on the side of the cells before its faces; -1: outdoors
	int32 RoomHigh = -1;   // the room on the side of Cells; -1: outdoors
};

/**
 * A room (spec 004, A3): air cells closed in on every side by walls, foundations, floors, roofs, or
 * doors and vents, whether those are open or shut. A machine inside takes up room but does not divide it.
 *
 * The four watts are averages over the last step, and ALL FOUR ARE POSITIVE INTO THE ROOM: a heated
 * room in the cold has WattsFromMachines above zero and the other three below. "The room" is its air
 * and the machines that stand in it, so the four together are what these two gained in the step.
 */
struct FAARoom
{
	bool bAlive = false;             // false: no such room (the index is free)
	FIntVector Cell = FIntVector::ZeroValue;  // its lowest air cell: lowest z, then y, then x
	FAACellBox Bounds;               // the smallest box round its air and machines
	int32 NumAirCells = 0;
	double Volume = 0.0;             // m3 of air
	double MeanKelvin = 0.0;         // mean temperature of its air cells now
	double WattsFromMachines = 0.0;  // heat the machines inside put into themselves: waste heat, and recipe and fire heat (AddMachineHeat)
	double WattsThroughWalls = 0.0;  // walls, roof and shut or open doors, by conduction
	double WattsThroughFloor = 0.0;  // to and from the foundations under it
	double WattsThroughOpenings = 0.0;  // with the air that passes open doors and vents, to outdoors and to other rooms
	double OutdoorAir = 0.0;         // m3/s of outdoor air that came in, and of room air that went out for it
	TArray<int32> Openings;          // every opening in its walls, floor and roof, open or shut
};

/**
 * Where the heat of a world came from and went, in joules since Init (spec 004, A3). At any time, and
 * to the rounding of a double,
 *   GetTotalEnergy() = FromMachines + FromBodies + FromBuilding + (what AddHeat, AddHeatAsLump and
 *   heat exchangers returned) - ToOutdoorAir - ThroughOpenings - ToGround.
 * What sleeps adds to none of them.
 */
struct FAAHeatBooks
{
	double FromMachines = 0.0;     // waste heat and AddMachineHeat
	double FromBodies = 0.0;       // lots on belts (ExchangeWithCell)
	/**
	 * What came in (or left, negative) because something was built, taken away or set by hand: the heat
	 * a new wall, foundation or machine brings and an old one takes along, the outdoor air a new room
	 * closes in, the air a room loses when it is opened up, SetTemperature and SetWallTemperature.
	 */
	double FromBuilding = 0.0;
	double ToOutdoorAir = 0.0;     // through walls and roofs, from bare foundations and from the sides of machines in the open
	double ThroughOpenings = 0.0;  // to outdoors with the air that passed open doors and vents
	double ToGround = 0.0;         // from foundations to the deep ground
	/** Everything that left: GetEnergyLostToAmbient. */
	double Lost() const { return ToOutdoorAir + ThroughOpenings + ToGround; }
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

	// ---- Rooms (spec 004, part A). None of what follows does anything while bRooms is off. ----

	/**
	 * Off, the old way: every cell of every chunk is simulated, open air too, walls are resistances,
	 * and heat leaves through the faces of the simulated region (AmbientLossCoefficient). Older tests
	 * and scenarios run this way.
	 *
	 * On, what the game uses: only what is built is simulated. That is the air of rooms, foundations,
	 * machines and walls, which hold heat. All other air is outdoors: it is not simulated and always has
	 * AmbientTemperature. AmbientLossCoefficient, AmbientLossFaces and the conductivity of material 0
	 * in the table do nothing. Cells are made by AddFoundation and AddMachine only; SetMaterial does nothing.
	 */
	bool bRooms = false;
	/**
	 * How many times faster than real time the world runs: air that passes an opening counts this many
	 * times. 0 (the default) takes the time scale the material table was loaded with, which is the one
	 * number of Data/scale.json. GetParams() gives the number in use.
	 */
	double TimeScale = 0.0;
	/** W/(m K). Air in a room: moving air, not still air. */
	double AirConductivity = 40.0;
	/** Seconds of sim time in which an air cell comes 63 % closer to the mean of its room. 0: no mixing. */
	double MixingSeconds = 30.0;
	/** m2 K/W. Surface film on the side of a wall that faces a room, a machine or a floor, and on a floor. */
	double IndoorFilm = 0.13;
	/** m2 K/W. Surface film on a side that faces outdoors. */
	double OutdoorFilm = 0.04;
	/** m2 K/W. The floor that lies on every foundation: between the slab and the room (the film comes on top), or the slab and a machine on it. */
	double FloorResistance = 2.4;
	/** m2 K/W. Between a foundation and the deep ground. */
	double GroundResistance = 1.5;
	/** Kelvin. The deep ground: -12 C. */
	float DeepGroundTemperature = 261.15f;
	/** What sleeps is woken by a change of the outdoor temperature only when that has moved this far (kelvin) since it fell asleep. */
	float AmbientWakeThreshold = 0.05f;
	/** Kelvin a cell must have moved for GetChunkRevision to go up. */
	float RevisionThreshold = 0.02f;
	/** Openings to outdoors: the discharge coefficient, and the tallest strip (m) an opening is cut into. */
	double OpeningDischarge = 0.6;
	double OpeningStrip = 0.125;
	/** Openings between two rooms: air each way = this x A sqrt(g H dT / T). */
	double RoomExchange = 0.2;
};

struct FAAHeatStats
{
	int32 NumChunks = 0;     // with rooms: blocks of 16 x 16 x 16 cells in which something stands
	int32 NumAwake = 0;      // chunks. With rooms: parts of the world that pass heat to each other, like a hut with all that is in it
	int32 NumAsleep = 0;
	int32 NumMachines = 0;
	int32 NumTripped = 0;
	int32 NumFrozen = 0;
	int32 NumRooms = 0;      // with rooms: how many there are
	int32 NumOpenings = 0;
	int32 Substeps = 0;      // conduction substeps taken by the last Step
	int64 NumCells = 0;      // cells simulated: with rooms, only the air of rooms, foundations and machines
	int64 NumWallLayers = 0; // with rooms: layers of walls, which are stepped as well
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
	/** The outdoor temperature. With rooms, a change wakes what sleeps only once it adds up to AmbientWakeThreshold. */
	void SetAmbientTemperature(float Kelvin);
	/** The temperature of the deep ground under foundations (worlds with rooms). Refused outside 0 K .. AALimits::MaxTemperature. */
	void SetDeepGroundTemperature(float Kelvin);
	/** Whether this world has rooms: FAAHeatParams::bRooms. */
	bool HasRooms() const { return Params.bRooms; }

	// ---- Cells. Writing to a cell creates its chunk (air at ambient) if needed. ----

	/**
	 * Creates every chunk the box touches. A box that would need more than about a million chunks
	 * is refused (nothing happens); the same holds for every call below that creates chunks.
	 */
	void EnsureChunks(const FAACellBox& Box);
	/** Does nothing in a world with rooms: cells are made by AddFoundation and AddMachine there. */
	void SetMaterial(const FAACellBox& Box, int32 MaterialIndex);
	/**
	 * Refused (nothing changes, no chunk is made) below 0 K, above AALimits::MaxTemperature, or for NaN.
	 * With rooms only the cells that are simulated change; outdoor air stays what it is, and walls have SetWallTemperature.
	 */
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

	/** Temperature of a cell; ambient if the cell is in no chunk, and for every outdoor cell of a world with rooms. */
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
	/** Whether the cell is in a chunk. With rooms: whether it is simulated (air of a room, foundation or machine). */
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
	 *
	 * With rooms (spec 004, A2) a wall holds heat, in its layers, and stands between two surface films. A new
	 * wall is as cold as outdoors; one that replaces another starts at the mean temperature of the old one.
	 * Faces that belong to an opening are left alone, by this call and by ClearWalls, and don't count: only
	 * RemoveOpening frees them.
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
	/**
	 * The temperature of a wall's surface as seen from a cell (worlds with rooms): From is the cell you
	 * look from, and the wall is the one on its low face on Axis, or on its high face if bHighFace. The
	 * two sides of a wall differ: seen from inside it is warm, from outdoors cold. False (and OutKelvin
	 * is left alone) if no wall stands there or the world has no rooms.
	 */
	bool GetWallFaceTemperature(const FIntVector& From, EAAAxis Axis, bool bHighFace, float& OutKelvin) const;
	/** Brings the walls on the low faces (on Axis) of the cells in the box to a temperature through and through (worlds with rooms). Refused outside 0 K .. AALimits::MaxTemperature. */
	void SetWallTemperature(const FAACellBox& Cells, EAAAxis Axis, float Kelvin);

	// ---- Foundations (spec 004, A2; worlds with rooms) ----
	//
	// A foundation is a slab of concrete cells with a floor on top and the ground below. The floor
	// (FloorResistance) lies between the slab and the room above, or a machine that stands on it. Below,
	// the slab loses heat to the deep ground through GroundResistance. Its cells pass heat sideways to each
	// other, and nothing goes out of its sides. It closes a room at the bottom. Bare ground does not: the
	// sim knows no ground, so a hut without a foundation (or a floor of walls on Z faces) is no room.

	/**
	 * Turns the cells of the box into foundation: concrete ("concrete" in the material table) at the
	 * outdoor temperature. The room above starts at the cells one higher. Cells that are foundation
	 * already stay as they are.
	 * Returns the number of cells in the box that are foundation now, or 0 if refused: no rooms in
	 * this world, no "concrete", an empty or absurd box, or a machine stands in one of the cells.
	 */
	int32 AddFoundation(const FAACellBox& Cells);
	/** Takes foundation cells away: they are air again, of the room that closes round them or of outdoors. Returns how many there were. */
	int32 RemoveFoundation(const FAACellBox& Cells);
	bool IsFoundation(const FIntVector& Cell) const;

	// ---- Rooms and openings (spec 004, A3; worlds with rooms) ----
	//
	// Rooms are worked out from what stands: nobody declares one. What is built or removed between two
	// steps counts as one change, however many calls it took (unless a room or a temperature is asked for
	// in between), so swapping a wall for one with a door does not let the warm air out. Only what the
	// change can have touched is worked out again.
	//
	// Each open opening to outdoors is cut into strips. Where as much air comes in below as goes out
	// above is the neutral height, and the flow follows from the strips above it: this gives a single
	// door's own exchange, and the draught between a low and a high opening. That air replaces a share of
	// the room's air. Two rooms exchange air through an opening between them, both sides booked.

	/**
	 * Adds an opening and puts a wall of its type into its faces. Returns its index, or -1 if refused: no
	 * rooms in this world, an unknown wall type, a box that is empty, absurd or thicker than one cell on
	 * its axis, faces that already belong to an opening, or an area, height or middle outside AALimits
	 * (MaxOpeningArea, MaxOpeningHeight, MaxElevation).
	 */
	int32 AddOpening(const FAAOpening& Opening);
	/** Opens or shuts an opening. Nothing happens for an index that is no opening. */
	void SetOpeningOpen(int32 Opening, bool bOpen);
	/** Takes an opening away, with the wall in its faces: there is a hole until something else is put there. The index is free again. */
	void RemoveOpening(int32 Opening);
	/** One more than the highest index an opening has had. Removed ones count: see FAAOpening::bAlive. */
	int32 NumOpenings() const;
	/** The opening with this index; one that is not alive for an index that is none. */
	const FAAOpening& GetOpening(int32 Opening) const;

	/** The room a cell is in: the room of an air cell, or of the machine in it. -1: outdoors, a foundation, or a world without rooms. */
	int32 GetRoomAt(const FIntVector& Cell) const;
	/** One more than the highest room index in use. Some below it may be free: see FAARoom::bAlive. */
	int32 NumRooms() const;
	/**
	 * The room with this index; one that is not alive for an index that is none. An index is good until something is built or
	 * removed that touches the room: ask GetRoomAt again then. The reference is good until the next step or change.
	 */
	const FAARoom& GetRoom(int32 Room) const;
	/**
	 * Why this is no room: the shortest way from a cell outdoors, as cells that each share an open face with
	 * the one before, from the cell itself to the first one with open sky above it. In a hut with a gap it
	 * leads through the gap; under a hole in the roof, up through the hole; in a hut without a floor, down through
	 * the ground cell and out under the wall. A cell in the open is its own way out: a path of one cell.
	 * A machine is no obstacle. False, with an empty path, if the cell is in a room or in a foundation, or if the
	 * world has no rooms.
	 */
	bool FindWayOut(const FIntVector& Cell, TArray<FIntVector>& OutPath) const;
	/**
	 * The gap a way from FindWayOut leads through: the open face, named as a wall's is, where a piece of wall,
	 * floor or roof is missing. (Where several are, the one the way goes through; closing it may lead to the next.)
	 * It is the face whose neighbours in the same plane are closed. False for a way of one cell, and for cells that are no way.
	 */
	bool FindGap(const TArray<FIntVector>& Way, FIntVector& OutCell, EAAAxis& OutAxis) const;

	// ---- Machines ----

	/**
	 * The material for the body of a machine, for AddMachine: the part of the machine that warms and
	 * cools with the room, HeatMassKg of steel at 490 J/(kg K) (divided by the time scale), spread evenly over
	 * NumCells cells that conduct 5 W/(m K). The first call with given numbers adds a material to this
	 * world's table (it is saved with the world); later ones find it again.
	 * -1 if refused: a heat mass or a number of cells that is not positive or gives a density outside
	 * AALimits, or a full table (FAAMaterialTable::MaxMaterials).
	 */
	int32 GetBodyMaterial(double HeatMassKg, int64 NumCells);

	/**
	 * Adds a machine. If BodyMaterial >= 0 the box is filled with that material first.
	 * WasteHeatWatts may be negative (the machine then cools its box, down to 0 K at most) and is
	 * at most AALimits::MaxMachineWatts either way; the three temperatures are from 0 to
	 * AALimits::MaxTemperature.
	 * Returns the machine's index, or -1 if the box is empty or too large or a value is out of range.
	 * The index of a machine that was removed is used again (the lowest first).
	 *
	 * With rooms a machine must have a body (see GetBodyMaterial): a solid that does not melt. Refused as well
	 * if a foundation or another machine is in one of its cells, or if it has more than 65,536. Its body starts at the temperature of the air it
	 * replaces. It responds to the air around it (FAAMachine::MeanTemperature), not to its body.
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
	/**
	 * Takes a machine away. Its cells turn back into air: of the room it stood in, at that room's mean
	 * temperature, or of outdoors. The heat of its body leaves with it and is booked (FAAHeatBooks::FromBuilding).
	 * (Without rooms the cells become material 0 as SetMaterial does it: at the temperature they have, and not booked.)
	 * Its index is free again: the next AddMachine may return it. False if there is no such machine.
	 */
	bool RemoveMachine(int32 Index);
	/** One more than the highest index in use. Machines that were removed count: see FAAMachine::bAlive. */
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
	 * A longer step is cut into ceil(Dt / this) equal substeps. With rooms this and the two numbers below go
	 * by what stands: the walls and the machines there are, not every material and wall in the tables.
	 */
	double GetMaxStableDt() const;
	/**
	 * The stability limit of explicit conduction, CellSize^2 / (6 * alpha_max), in seconds: the step
	 * at which the most diffusive cell, with every neighbour at 0 K, would give away all its energy.
	 */
	double GetStabilityLimit() const;
	/** alpha_max: the largest effective diffusivity k_ij / (rho_i c_i) over all pairs of materials, m2/s. */
	double GetMaxDiffusivity() const;

	// ---- Queries ----

	/** Total stored heat energy: the sum of every cell's energy, in joules above 0 K. With rooms: of every simulated cell and every wall. */
	double GetTotalEnergy() const;
	/** All the energy books at once: what came in, by where from, and what left, by where to. */
	FAAHeatBooks GetBooks() const;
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
	 * value is unusable. With rooms a cell outdoors takes part as well, at the outdoor temperature: what
	 * a lot gives to it is returned like any other heat, and booked as lost to outdoor air.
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

	/** The chunk a cell is in: its coordinates are the cell's, divided by ChunkSize and rounded down. */
	static FIntVector ChunkOfCell(const FIntVector& Cell);
	/**
	 * Copies the temperatures of all 4,096 cells of a chunk (kelvin), x fastest, then y, then z. Outdoor
	 * cells, and all cells of a chunk with nothing in it, have the outdoor temperature. False, and
	 * nothing is written, unless OutKelvin holds exactly CellsPerChunk values.
	 */
	bool CopyChunk(const FIntVector& Chunk, TArrayView<float> OutKelvin) const;
	/**
	 * A number that goes up when a cell of the chunk has moved by RevisionThreshold (0.02 K) since it last
	 * went up, when the outdoor temperature has, and when something in the chunk is built or removed. The
	 * same number twice means that a copy made at the first is still good to twice that, 0.04 K. Works for every
	 * chunk, also one with nothing in it. It never goes back, not even after Init or loading a save (those raise
	 * it), and it is not saved. Without rooms it goes up with every step in which the chunk is awake.
	 */
	uint32 GetChunkRevision(const FIntVector& Chunk) const;

	/** Saves or loads the whole state. Returns false (leaving an empty world) if loading fails. */
	bool Serialize(FArchive& Ar);

private:
	friend class FAASimWorld;  // heat exchangers move heat with DepositLump, which has no limit per call

	struct FChunk;
	struct FRooms;  // everything of a world with rooms: AASimRooms.cpp
	friend struct FRooms;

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
	bool RespondToTemperature(FAAMachine& Machine, float Mean);  // true if its state or its speed changed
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
	int32 FreeMachines = 0;    // places in it whose machine was removed
	TUniquePtr<FRooms> Rooms;  // only in a world with rooms; Chunks and ChunkMap are empty then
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
	double EnergyFromBuilding = 0.0;
	double EnergyLostToAmbient = 0.0;  // everything that left; with rooms the sum of the two below and what went to outdoor air
	double EnergyThroughOpenings = 0.0;
	double EnergyToGround = 0.0;
	uint32 RevisionBase = 1;  // see GetChunkRevision: raised by Init, so numbers never go back

	FAAHeatProfile Profile;
};
