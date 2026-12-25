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
	int32 Chunks = 0;             // blocks of 16 x 16 x 16 m in which something is built: only they cost time
	int32 ChunksAwake = 0;        // parts of the base that pass heat to each other (a hut with all that is in it) and are not at rest
	int32 Machines = 0;
};

/**
 * The heat bridge: the ONE place where the game talks to the simulation (module AASim).
 *
 * It owns the FAASimWorld. The base stands in a box of 128 x 128 m around the world origin and 32 m of
 * height, of which the lowest 2 m are ground. Sim cells are the build grid's cells, 1 m, shifted by a
 * fixed offset. The sim keeps only what is built: the air of rooms, foundations, machines and walls.
 * Everything else is outdoors, and there the clock's temperature holds.
 *
 * It steps the sim at a fixed rate (10 Hz of sim time), separately from rendering and with a time
 * cap per frame: if the sim cannot keep up it runs slow, and the frame is never held up. The game
 * clock moves on with every step and by nothing else, so clock and sim run slow together. The bridge
 * gives the clock's outdoor temperature to the sim before every step, and it mirrors the placed
 * pieces of UAABuildSubsystem into the sim:
 *  - foundations are concrete cells with a floor on top and the ground below;
 *  - walls and roofs are panels on cell faces, of timber or of brick, that hold heat;
 *  - a door, a wall's vent or a roof's vent is an opening, shut by a timber panel of its own;
 *  - a machine is a process machine with its body, its fire and its recipes, and it takes its goods from
 *    the nearest store within reach (UAAEconomySubsystem::StoreReachMetres);
 *  - a store is a store. Its cells, and those of the notice board, are air.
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

	/** False if the sim could not be set up (a file in Data is missing or broken). */
	bool IsReady() const { return bReady; }

	/** The grid cells the base may stand in: x and y from -64 to 64, z from -2 (ground) to 30. */
	static FAAGridBox GetSimBox();
	/** Grid cells below this z are ground. */
	static constexpr int32 GroundTopZ = 0;

	/** Seconds of sim time per step (0.1 by default). */
	double GetStepSeconds() const;

	/**
	 * Steps the sim right now by this much sim time, ignoring the per-frame budget. For tests and
	 * for the capture scenarios. If bAdvanceClock is set the game clock moves along, so the outdoor
	 * temperature follows; without it the clock stands still meanwhile, which a game never does.
	 * Caps: MaxSteps steps and MaxWallSeconds of real time. Returns steps taken.
	 */
	int32 AdvanceSim(double SimSeconds, bool bAdvanceClock = false, int32 MaxSteps = 200000, double MaxWallSeconds = 120.0);

	/** Stops and restarts the stepping done by Tick, and with it the clock. AdvanceSim works either way. */
	void SetPaused(bool bInPaused) { bPaused = bInPaused; }
	bool IsPaused() const { return bPaused; }

	// ---- Reading temperatures (degrees Celsius) ----

	/** Temperature of a grid cell: of a room's air, a machine's body, a foundation; outdoors the clock's. */
	double GetCellCelsius(const FIntVector& GridCell) const;
	/** Temperature at a world position (centimetres). */
	double GetCelsiusAt(const FVector& WorldCm) const;
	/**
	 * Temperature of the surface at a world position with the given outward normal. A machine shows its
	 * own. Everything else is thin, and shows what belongs to the cell one looks from: the near face of a
	 * wall, a roof or a floor, and otherwise the air. The thermal visor goes by the same rule.
	 */
	double GetSurfaceCelsius(const FVector& WorldCm, const FVector& Normal) const;
	/** Mean temperature of the air cells in a box of grid cells. bOutAny is false if it holds no air cell. */
	double GetMeanAirCelsius(const FAAGridBox& GridBox, bool* bOutAny = nullptr) const;
	/** The outdoor temperature. */
	double GetAmbientCelsius() const;

	/** True if the grid cell is air (false for the ground, foundations, machines, and outside the box). Walls take up no cell. */
	bool IsAirCell(const FIntVector& GridCell) const;

	/**
	 * Copies one horizontal layer of the box (grid z = GridZ) as kelvin, 128 x 128 values, row by
	 * row (y outer, x inner), into Out.
	 */
	void CopyLayerKelvin(int32 GridZ, TArray<float>& Out) const;

	// ---- By chunks of 16 x 16 x 16 cells, for the thermal visor ----

	static constexpr int32 ChunkCells = 16;
	static constexpr int32 CellsPerChunk = ChunkCells * ChunkCells * ChunkCells;
	/** Chunks of the box along x, y and z: 8 x 8 x 2. Chunk (0, 0, 0) starts at the lowest corner of GetSimBox. */
	static FIntVector GetChunkCount();

	// Zones. Cells of one zone run into each other in the picture; between two zones stands something.
	static constexpr int32 OutdoorZone = 0;           // the clock's temperature, whatever the numbers say
	static constexpr int32 FirstRoomZone = 1;         // to 60: the air of a room
	static constexpr int32 NumRoomZones = 60;
	static constexpr int32 FoundationZone = 62;
	static constexpr int32 OutsideOfWallZone = 63;    // outdoors, with a wall or a roof beside it that is seen from here
	// From here on a machine: 64 for each, and the zone it stands in, because a wall goes on behind it and a floor under it.
	static constexpr int32 MachineZones = 64;
	static constexpr int32 NumMachineZones = 31;
	static constexpr bool IsMachineZone(int32 Zone) { return Zone >= MachineZones; }
	/** A machine's own temperature is what W has beyond its zone, times this. */
	static constexpr float KelvinPerZone = 1024.0f;
	static constexpr float MostMachineKelvin = 1000.0f;

	/**
	 * Copies what the visor shows in a chunk, x innermost, then y, then z, four numbers a cell. X, Y and Z:
	 * the kelvin that a surface shows which is seen from this cell and is square to that axis (three
	 * because two walls and a floor meet in a corner's cell). W: the cell's zone; for a machine's cell a
	 * little more, by which one knows the kelvin of the machine itself: X, Y and Z are there what is behind
	 * and under it. False, and nothing is written, for a chunk outside the box or an array that doesn't
	 * hold CellsPerChunk values.
	 */
	bool CopyChunk(const FIntVector& Chunk, TArrayView<FVector4f> Out) const;
	/** The zone of a grid cell; outdoors outside the box. */
	int32 GetZone(const FIntVector& GridCell) const;
	/**
	 * A number that goes up when something in the chunk has moved by 0.02 K since it last went up, when
	 * its zones change and when a game is loaded. The same number twice means that an earlier copy is
	 * still good. It stays as it is in a chunk where everything is outdoors.
	 */
	uint32 GetChunkRevision(const FIntVector& Chunk) const;
	/** Goes up with every step, with every piece that changes and with a load. While it stays, no revision has changed. */
	uint64 GetStateNumber() const { return StateNumber; }

	// ---- Machines, rooms, goods (spec 004). Piece ids are those of UAABuildSubsystem. ----

	/** Everything the game shows about a placed machine. False if the piece is none. */
	bool GetMachineView(int32 PieceId, FAAMachineView& Out) const;
	/** What the picture of a machine or a store goes by: cheap enough to ask for all of them after every step. False for any other piece. */
	bool GetMachineLook(int32 PieceId, FAAMachineLook& Out) const;
	/** The room, or the open air, at a place (world centimetres). bWithWayOut: also give the way to the gap if it is under an open roof. */
	bool GetRoomView(const FVector& WorldCm, FAARoomView& Out, bool bWithWayOut = false) const;
	/**
	 * Every room with a door that stands open to the outdoors now, however warm it is, with its distance from a place (world
	 * centimetres). Its vents don't count: a door is left open, a vent is open on purpose, and often for days. A door just
	 * opened counts at once, though the air that comes in is only known after the next step.
	 */
	void GetOpenRooms(const FVector& WorldCm, TArray<FAAOpenRoomView>& Out) const;
	/**
	 * The air that a wall or roof keeps apart: of all places along it those where the two sides differ most. A
	 * foundation keeps what stands on it apart from the outdoors: a room without a floor is none. False if nothing is
	 * kept apart, because both sides are one room, or all is open. What is no room counts as outdoors here. Only Kind,
	 * Room and Celsius are filled in. Cheap enough for every frame.
	 */
	bool GetAirsBeside(const FAAPiece& Piece, FAARoomView& OutWarm, FAARoomView& OutCold) const;

	/** Every recipe a kind of machine can do, in the order of Data/recipes.json. */
	TArray<FAARecipeView> GetRecipesFor(EAAPieceType Type) const;
	/** What its fire is like; one without fuels for a machine that has none. */
	FAAFireView GetFireOf(EAAPieceType Type) const;
	/** The temperatures between which it works; none for a machine that no cold and no heat stops. */
	FAALimitsView GetLimitsOf(EAAPieceType Type) const;
	/** Whether one can come by an item at all: at the start, with the sledge or from a machine. Coal burns, but there is none to be had yet. */
	bool CanBeHad(FName Item) const { return ToBeHad.Contains(Item); }
	/** What a machine is set to make when it is placed, first choice first. None for a kiln and a stove: a kiln waits to be told, a stove to be lit. */
	static const TArray<FName>& GetFirstRecipes(EAAPieceType Type);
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
	/** Moves everything from one store into another, heat and all. For a store that is about to be removed. */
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

	// ---- For tests ----

	/** The kind of wall (its name in Data/walls.json) on the low side of a grid cell, square to Axis (0 = x, 1 = y, 2 = z). Empty: none. */
	FString GetWallTypeName(const FIntVector& GridCell, uint8 Axis) const;
	bool IsFoundationCell(const FIntVector& GridCell) const;
	bool IsMachineCell(const FIntVector& GridCell) const;
	/** Whether the door or vent of a piece stands open in the sim. False if the sim knows no opening of this piece. */
	bool GetOpeningState(int32 PieceId, bool& bOutOpen) const;
	/** Makes a machine give off this much heat at full speed, on top of what its recipes and its fire give. */
	bool SetSteadyHeat(int32 PieceId, double Watts);
	/** The sim itself, for tests that compare it with one of their own. Nothing in the game may use it. */
	const FAASimWorld* GetSimForTests() const { return Sim.Get(); }

private:
	// ---- The section "sim" of a saved game ----
	struct FSavedSim;
	/** The whole sim as bytes, compressed and as text, and which of its machines, stores and openings belongs to which piece. */
	TSharedRef<FJsonObject> Save() const;
	/**
	 * Reads the section, which speaks of the pieces given. False, with the reason (as in FAASaveSection::Check), if it
	 * is damaged, made with other tables, or does not go with the pieces. Changes nothing here.
	 */
	bool ReadSaved(const FJsonObject& Saved, const TArray<FAAPiece>& Pieces, FSavedSim& Out, FString& OutError, FText& OutToPlayer) const;
	/** Puts a saved sim in place of this one. The pieces must be those of the same save. */
	void Load(FSavedSim& Saved);

	/** Makes the sim's world, empty. False, with an error in the log, if a file in Data does not serve. */
	bool SetUpSim(double OutdoorKelvin);
	/** Looks up names in the sim's tables, once for every world: those of a saved game may have other numbers. */
	void LearnNames();
	/** One step, with the clock moving on first unless it is to stand still. */
	void StepOnce(double Dt, bool bAdvanceClock);

	// ---- Pieces into the sim ----
	void HandlePieceChanged(const FAAPiece& Piece, EAAPieceChange Change);
	bool AddWalls(const FAAPiece& Piece);
	bool RemoveWalls(const FAAPiece& Piece);
	bool AddMachine(const FAAPiece& Piece);
	bool RemoveMachine(const FAAPiece& Piece);
	bool AddStore(const FAAPiece& Piece);
	bool RemoveStore(const FAAPiece& Piece);
	/** Links a machine to the nearest store within reach, or to none. */
	void LinkMachine(const FAAPiece& Piece);
	/** The same for all, after a store has come or gone. */
	void LinkMachines();

	/** The process machine of a piece, or -1. */
	int32 FindMachine(int32 PieceId) const;
	/** The sim's store of a piece, or -1. */
	int32 FindStoreOf(int32 PieceId) const;

	TUniquePtr<FAASimWorld> Sim;
	bool bReady = false;
	bool bPaused = false;
	double Accumulator = 0.0;
	FAAHeatBridgeStats Stats;
	double TotalStepMs = 0.0;

	/** Materials of Data/materials.json: the first ones of the sim's table. It adds one for each kind of machine body. */
	int32 NumDataMaterials = 0;
	/** Kinds of wall, by their place in Data/walls.json. */
	int32 TimberWall = -1;
	int32 BrickWall = -1;

	/** By piece id: its process machine, its store and its opening in the sim. */
	TMap<int32, int32> MachineOfPiece;
	TMap<int32, int32> StoreOfPiece;
	TMap<int32, int32> OpeningOfPiece;

	// Names in the sim's tables.
	TArray<FName> ItemNames;
	TArray<FName> RecipeNames;
	TMap<EAAPieceType, int32> BuildingOfType;
	TMap<EAAPieceType, TArray<FAARecipeView>> RecipesOfType;
	TSet<FName> ToBeHad;

	FDelegateHandle PieceChangedHandle;

	uint64 StateNumber = 1;
	/** Goes up when a piece comes or goes, and with a load. Rooms, gaps and zones change with nothing else. */
	uint64 BuildNumber = 1;

	/** The last way out that was looked for: the panel asks for the same place again and again. */
	struct FWayOut
	{
		uint64 BuildNumber = 0;
		FIntVector Cell = FIntVector::ZeroValue;
		TArray<FIntVector> Way;
		FVector Gap = FVector::ZeroVector;
	};
	mutable FWayOut LastWayOut;

	// ---- What the visor is told ----

	/** A surface that is seen from a cell of a chunk: the near side of a wall or roof, or a floor. */
	struct FSeenFace
	{
		uint16 Cell = 0;      // its place in the chunk
		uint8 Axis = 0;
		bool bHigh = false;   // on the high side of the cell
		bool bFloor = false;  // the floor of the foundation below
		int32 PieceId = 0;    // whose it is: a wall in the place of another is news, though all else is the same
		bool operator==(const FSeenFace& Other) const = default;
	};
	struct FChunkWatch
	{
		uint32 Given = 1;         // the revision the visor is told
		uint32 Seen = 0;          // the sim's own when it was last looked at
		uint64 BuildNumber = 0;   // what the zones and faces go by
		TArray<uint16> Zones;     // one for each cell; empty if everything in the chunk is outdoors
		TArray<FSeenFace> Faces;  // by cell, then axis
	};
	/** The pieces and rooms that reach into each chunk, worked out once for every BuildNumber. */
	void FindWhatIsInChunks() const;
	const FChunkWatch& LookAt(const FIntVector& Chunk) const;
	/** Kelvin of a surface that is seen from a sim cell. */
	float GetShownKelvin(const FIntVector& SimCell, int32 Axis, bool bHigh) const;
	mutable TArray<FChunkWatch> ChunkWatches;
	mutable uint64 InChunksNumber = 0;
	mutable TArray<TArray<int32>> PiecesInChunk;  // places in the build subsystem's list
	mutable TArray<TArray<int32>> RoomsInChunk;
};
