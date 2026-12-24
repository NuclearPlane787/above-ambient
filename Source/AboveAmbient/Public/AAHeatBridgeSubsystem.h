#pragma once

#include "CoreMinimal.h"
#include "AABuildSubsystem.h"
#include "AABuildTypes.h"
#include "AAGameViews.h"
#include "Subsystems/WorldSubsystem.h"
#include "AAHeatBridgeSubsystem.generated.h"

class FAASimWorld;
class FJsonObject;

/** Called right after every sim step, with the step's length in seconds of sim time. The clock has already moved on. */
DECLARE_MULTICAST_DELEGATE_OneParam(FAAOnSimStepped, double /*DtSeconds*/);

/** Numbers about the sim's stepping, for the HUD and the report. Wall-clock milliseconds. */
struct FAAHeatBridgeStats
{
	uint64 Steps = 0;             // sim steps taken
	double LastStepMs = 0.0;      // the most recent step
	double MeanStepMs = 0.0;      // mean over all steps
	double MaxStepMs = 0.0;       // slowest step
	uint64 Frames = 0;            // frames in which the bridge ticked
	uint64 FramesBehind = 0;      // frames in which the sim could not keep up within its budget
	double SimSecondsDropped = 0.0;  // sim time skipped because of that: the sim ran slow by this much
	int32 Chunks = 0;
	int32 ChunksAwake = 0;
	int32 Machines = 0;
};

/**
 * The heat bridge: the ONE place where the game talks to the simulation (module AASim).
 *
 * It owns the FAASimWorld for a box around the base: 8 x 8 x 2 chunks of 16 cells at 1 m, that is
 * 128 x 128 m around the world origin and 32 m of height, of which the lowest 2 m are ground. Sim
 * cells are the build grid's cells, shifted by a fixed offset.
 *
 * It steps the sim at a fixed rate (10 Hz of sim time), separately from rendering and with a time
 * cap per frame: if the sim cannot keep up it runs slow, and the frame is never held up. The game
 * clock moves on with every step and by nothing else, so clock and sim run slow together. The bridge
 * feeds the clock's ambient temperature into the sim before every step, and it mirrors the placed
 * pieces of UAABuildSubsystem into sim cells and machines.
 *
 * Mapping (placeholders, all in the .cpp):
 *  - foundations fill their cells with the insulation placeholder (set in config);
 *  - walls and roofs lie on cell faces, but this sim is still given cells: a wall is the row of cells
 *    along its inside, a roof the layer above its underside. STAND-IN until the sim has rooms;
 *  - a door or vent is an opening: its cells are air while it is open, wall material while shut;
 *  - a stove is a machine of 10 kW, a bloomery one of 60 kW.
 */
UCLASS()
class ABOVEAMBIENT_API UAAHeatBridgeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UAAHeatBridgeSubsystem();
	virtual ~UAAHeatBridgeSubsystem() override;
	// Needed because of the TUniquePtr to a forward-declared type.
	UAAHeatBridgeSubsystem(FVTableHelper& Helper);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** False if the sim could not be set up (Data/materials.json missing or broken). */
	bool IsReady() const { return bReady; }

	/** The grid cells the sim covers: x and y from -64 to 64, z from -2 (ground) to 30. */
	static FAAGridBox GetSimBox();
	/** Grid cells below this z are ground. */
	static constexpr int32 GroundTopZ = 0;

	/** Seconds of sim time per step (0.1 by default). */
	double GetStepSeconds() const;

	/**
	 * Steps the sim right now by this much sim time, ignoring the per-frame budget. For tests and
	 * for the capture scenarios. If bAdvanceClock is set the game clock moves along, so the ambient
	 * temperature follows; without it the clock stands still meanwhile, which a game never does.
	 * Caps: MaxSteps steps and MaxWallSeconds of real time. Returns steps taken.
	 */
	int32 AdvanceSim(double SimSeconds, bool bAdvanceClock = false, int32 MaxSteps = 200000, double MaxWallSeconds = 120.0);

	/**
	 * STAND-IN, off by default (bOutdoorAirFollowsAmbient in config). The sim on main couples only the
	 * outer faces of its box to the ambient temperature, so the air around a base does not follow the
	 * clock. While this is on, the bridge sets every air cell with open sky above it to the ambient
	 * temperature every few steps, as wind would. Air under a roof is left to the sim.
	 */
	void SetOutdoorAirFollowsAmbient(bool bOn) { bOutdoorAir = bOn; }
	bool GetOutdoorAirFollowsAmbient() const { return bOutdoorAir; }
	/** Lowest grid z of a column from which there is only air up to the top of the sim box. */
	int32 GetSkyFloor(int32 GridX, int32 GridY) const;

	/** Stops and restarts the stepping done by Tick, and with it the clock. AdvanceSim works either way. */
	void SetPaused(bool bInPaused) { bPaused = bInPaused; }
	bool IsPaused() const { return bPaused; }

	// ---- Reading temperatures (degrees Celsius) ----

	/** Temperature of a grid cell. Cells outside the sim box read as ambient. */
	double GetCellCelsius(const FIntVector& GridCell) const;
	/** Temperature at a world position (centimetres). */
	double GetCelsiusAt(const FVector& WorldCm) const;
	/**
	 * Temperature of the surface at a world position with the given outward normal: read 5 cm behind
	 * the surface, so a wall shows the wall's temperature and not the air's. The thermal visor uses
	 * the same rule.
	 */
	double GetSurfaceCelsius(const FVector& WorldCm, const FVector& Normal) const;
	/** Mean temperature of the air cells in a box of grid cells. bOutAny is false if it holds no air cell. */
	double GetMeanAirCelsius(const FAAGridBox& GridBox, bool* bOutAny = nullptr) const;
	double GetAmbientCelsius() const;

	/** True if the grid cell is air in the sim (false for solids and outside the sim box). */
	bool IsAirCell(const FIntVector& GridCell) const;
	/** Name of the sim material in a grid cell ("air" outside the box). */
	FString GetCellMaterialName(const FIntVector& GridCell) const;

	/** Machine of a placed stove or bloomery: its mean temperature and whether it is running. False if the piece has none. */
	bool GetMachineState(int32 PieceId, double& OutCelsius, bool& bOutRunning, double& OutSpeed) const;

	/**
	 * Copies one horizontal layer of the sim box (grid z = GridZ) as kelvin, 128 x 128 values, row by
	 * row (y outer, x inner), into Out.
	 */
	void CopyLayerKelvin(int32 GridZ, TArray<float>& Out) const;

	// ---- The sim by chunks of 16 x 16 x 16 cells, for the thermal visor ----

	static constexpr int32 ChunkCells = 16;
	static constexpr int32 CellsPerChunk = ChunkCells * ChunkCells * ChunkCells;
	/** Chunks of the sim box along x, y and z: 8 x 8 x 2. Chunk (0, 0, 0) starts at the lowest corner of GetSimBox. */
	static FIntVector GetChunkCount();
	/**
	 * Copies a chunk, x innermost, then y, then z: the temperature of every cell in kelvin, and its zone.
	 * Zone 0 is outdoors: everything there has the clock's temperature, the snow and the outside of a wall
	 * included. Other cells of the same zone run into each other; between cells of two zones stands a wall
	 * or the side of a machine. False, and nothing is written, for a chunk outside the box or arrays that
	 * don't hold CellsPerChunk values.
	 */
	bool CopyChunk(const FIntVector& Chunk, TArrayView<float> OutKelvin, TArrayView<uint8> OutZones) const;
	/**
	 * A number that goes up when a cell of the chunk has moved by 0.02 K since it last went up, and when its
	 * zones change. The same number twice means that an earlier copy is still good.
	 */
	uint32 GetChunkRevision(const FIntVector& Chunk) const;
	/** Goes up with every step, with every piece that changes and with a load. While it stays, no revision has changed. */
	uint64 GetStateNumber() const { return StateNumber; }

	// ---- Machines, rooms, goods (spec 004). Piece ids are those of UAABuildSubsystem. ----

	/** Everything the game shows about a placed machine. False if the piece is none. */
	bool GetMachineView(int32 PieceId, FAAMachineView& Out) const;
	/** The room, or the open air, at a place (world centimetres). bWithWayOut: also look for the gap if it is under an open roof (slower). */
	bool GetRoomView(const FVector& WorldCm, FAARoomView& Out, bool bWithWayOut = false) const;

	/** Every recipe a kind of machine can do, in the order of Data/recipes.json. */
	TArray<FAARecipeView> GetRecipesFor(EAAPieceType Type) const;
	/** What a machine is to make: the first in the list whose goods are there. A batch in hand of another recipe is given back. */
	bool SetRecipes(int32 PieceId, const TArray<FName>& Recipes);
	/** Switches a machine on or off; a stove burns while it is on. */
	bool SetMachineOn(int32 PieceId, bool bOn);

	/** What lies in a store. False if the piece is no store. */
	bool GetStoreGoods(int32 StorePieceId, FAAGoods& Out) const;
	double CountGoods(int32 StorePieceId, FName Item) const;
	/** Puts fresh goods into a store, at the outdoor temperature. False (nothing put) if the store or an item is unknown. */
	bool PutGoods(int32 StorePieceId, const FAAGoods& Goods);
	/** Takes goods out of a store: all of them, or nothing and false. */
	bool TakeGoods(int32 StorePieceId, const FAAGoods& Goods);
	/** Moves everything from one store into another. For a store that is about to be removed. */
	bool MoveAllGoods(int32 FromStorePieceId, int32 ToStorePieceId);

	/** Pieces (or kg) of an item that machines have finished since the game began. Goes on over saves. */
	double GetMadeSoFar(FName Item) const;
	/** True if a bloomery moved on with a batch of iron in the last step. */
	bool IsIronBeingMade() const;

	FAAOnSimStepped OnSimStepped;

	FAAHeatBridgeStats GetStats() const;
	void ResetStats();

	/** Sim steps taken since the game began: goes on over saves, and ResetStats does not reset it. */
	uint64 GetStepCount() const;

private:
	// ---- The section "sim" of a saved game ----
	struct FSavedSim;
	/** The whole sim as bytes, compressed and as text, and which of its machines belongs to which piece. */
	TSharedRef<FJsonObject> Save() const;
	/**
	 * Reads the section, which speaks of the pieces given. False, with the reason, if it is damaged, made
	 * with other materials, or does not go with the pieces. Changes nothing here.
	 */
	bool ReadSaved(const FJsonObject& Saved, const TArray<FAAPiece>& Pieces, FSavedSim& Out, FString& OutError) const;
	/** Puts a saved sim in place of this one. The pieces must be those of the same save. */
	void Load(FSavedSim& Saved);

	void HandlePieceChanged(const FAAPiece& Piece, EAAPieceChange Change);
	void AddOpening(const FAAPiece& Piece);
	/** Sets the sim materials of a box of grid cells from the ground rule and the pieces that touch it. */
	void RefreshCells(const FAAGridBox& GridBox);
	/** One step, with the clock moving on first unless it is to stand still. */
	void StepOnce(double Dt, bool bAdvanceClock);
	void MixOpenings();
	void UpdateSkyFloor(const FAAGridBox& GridBox);
	void ApplyOutdoorAir();

	TUniquePtr<FAASimWorld> Sim;
	bool bReady = false;
	bool bPaused = false;
	double Accumulator = 0.0;
	FAAHeatBridgeStats Stats;
	double TotalStepMs = 0.0;

	// Sim material indices, looked up by name when the sim is set up.
	int32 AirMaterial = 0;
	int32 GroundMaterial = 0;
	int32 FoundationMaterial = 0;
	int32 RoofMaterial = 0;
	int32 WallMaterial = 0;
	int32 MachineMaterial = 0;

	/** Sim machine index of each placed stove and bloomery. */
	TMap<int32, int32> MachineOfPiece;
	/** Open doorways and vents, by piece id: the grid cells of the opening and the outward normal of its wall or roof. */
	struct FOpening
	{
		int32 PieceId = 0;
		FAAGridBox Cells;
		FIntVector Normal = FIntVector::ZeroValue;
	};
	TArray<FOpening> Openings;

	// Outdoor-air stand-in: per column the lowest z with open sky above, and the same as a short
	// list of boxes of sim cells, rebuilt when a column changes.
	bool bOutdoorAir = false;
	bool bOutdoorBoxesDirty = true;
	int32 StepsSinceOutdoorPass = 0;
	TArray<int8> SkyFloor;
	TArray<FAAGridBox> OutdoorBoxes;

	FDelegateHandle PieceChangedHandle;

	uint64 StateNumber = 1;
	/** STAND-IN: the last copy of each chunk, to tell whether it changed. The new sim counts for itself. */
	struct FChunkWatch
	{
		uint32 Revision = 0;
		uint64 LookedAt = 0;  // the state number then
		TArray<float> Kelvin;
		TArray<uint8> Zones;
	};
	mutable TArray<FChunkWatch> ChunkWatches;

	// STAND-INS until the bridge uses the sim's stores and recipes (B3): goods by store piece, lists by machine piece.
	TMap<int32, FAAGoods> StandInStores;
	TMap<int32, TArray<FName>> StandInRecipes;
	TSet<int32> StandInOff;
};
