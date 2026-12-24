#pragma once

#include "AASimHeat.h"

/** Fixed numbers of worlds with rooms. */
namespace AARooms
{
	/** Cells, either way from 0: as far out as 20 bits a coordinate can number, with room to spare all round. At 1 m cells 524 km. */
	constexpr int32 CoordLimit = (1 << 19) - 64;
	/** Cells or faces one call may build on: a square kilometre at 1 m cells. */
	constexpr int64 MaxCellsPerCall = 1 << 20;
	/** Places (FSite) that may be built on: 2 x 2 km, 16 m high, at 1 m cells. What would need more is refused: each takes 190 KiB. */
	constexpr int32 MaxSites = 1 << 14;
	/** Cells of one machine. */
	constexpr int64 MaxMachineCells = 1 << 16;
	/** Cells a room may have. What is larger is outdoors. */
	constexpr int32 MaxRoomCells = 1 << 20;
	/** Cells FindWayOut looks at before it gives up. */
	constexpr int32 MaxWayCells = 1 << 20;
	/** How far LooksOut looks. */
	constexpr int32 SightCells = 64;
	/** Open ground of more cells than this is no hole in a roof and no yard. */
	constexpr int32 MaxPitCells = 1024;
	/** How far up FindWayOut climbs out of one. */
	constexpr int32 MaxPitDepth = 1024;
	/** What a save may say a room's index is. */
	constexpr int32 MaxRoomIndex = 1 << 20;
	constexpr double GravityOnEarth = 9.81;  // m/s2
	/** kg/m3 times kelvin: the density of air at a temperature is this over the temperature. */
	constexpr double AirDensityKelvin = 353.0;
	/** The most of a room's air that openings replace in one substep. A room of a few cells with a large door would swing without it. */
	constexpr double MostAirPerStep = 0.25;
	/** Cells and layers from which on it pays to step islands on several threads. */
	constexpr int64 LeastParallelWork = 30000;
}

/**
 * A heat world with rooms (FAAHeatParams::bRooms; spec 004, part A).
 *
 * Only what is built is simulated: the air of rooms, foundations, the bodies of machines, and walls,
 * which hold heat in layers. Everything else is outdoors, costs nothing and always has the outdoor
 * temperature.
 *
 * What stands where is kept by place, in FSite: 16 x 16 x 16 cells each. What is stepped is kept by
 * island, in FIsland: everything that can pass heat to each other directly or through others (a hut
 * with its slab, machines and walls; two huts on one platform). An island's temperatures lie side by
 * side in arrays and its faces in short lists, so a step runs straight through them. Islands know
 * nothing of each other, so they can be stepped on several threads, and each can sleep on its own.
 *
 * Building something takes the islands it touches apart: their heat goes back to the places
 * (FSite::Energy, FWall::Energy). Refresh, which runs before the next step or question, then works
 * out the rooms that can have changed and puts what is loose together into islands again. How an
 * island is laid out depends only on what stands, never on the order in which it was built, and all
 * sums run in that order. So a world gives the same bits however it came to be, also from a save.
 *
 * AASimRooms.cpp has the building and the questions, AASimRoomsStep.cpp the step, the save and the hash.
 */
struct FAAHeatWorld::FRooms
{
	static constexpr int32 CS = FAAHeatWorld::ChunkSize;
	static constexpr int32 CS2 = CS * CS;
	static constexpr int32 CS3 = FAAHeatWorld::CellsPerChunk;
	/** A resistance that nothing passes. */
	static constexpr double Never = TNumericLimits<double>::Max();

	explicit FRooms(FAAHeatWorld& InWorld);

	// ---- Building -----------------------------------------------------------------------------

	int32 AddFoundation(const FAACellBox& Cells);
	int32 RemoveFoundation(const FAACellBox& Cells);
	int32 SetWalls(const FAACellBox& Cells, int32 Axis, int32 Type);
	/** Whether walls on all six sides of a box can be built: all of them or none. */
	bool CanBuildAround(const FAACellBox& Room) const;
	int32 ClearWalls(const FAACellBox& Cells, int32 Axis);
	/** Gives the world another table of wall types. Standing walls keep their temperature. */
	void ChangeWallTypes(const FAAWallTable& NewTypes);
	int32 AddOpening(const FAAOpening& Opening);
	void SetOpeningOpen(int32 Opening, bool bOpen);
	void RemoveOpening(int32 Opening);
	/** Whether a machine may stand here, before AddMachine changes anything. */
	bool CanPlaceMachine(const FAACellBox& Box, int32 BodyMaterial) const;
	/** The machine is in the world's list already. */
	void MachineAdded(int32 Machine, int32 BodyMaterial);
	/** Takes the machine's cells out; the caller then empties its place in the list. */
	void MachineRemoved(int32 Machine);

	// ---- Cells and walls ----------------------------------------------------------------------

	bool IsSimulated(const FIntVector& Cell);
	double GetKelvin(const FIntVector& Cell);
	double GetEnergy(const FIntVector& Cell);
	int32 GetMaterial(const FIntVector& Cell);
	double GetMeanTemperature(const FAACellBox& Box);
	double GetHeatCapacity(const FAACellBox& Box);
	double GetLumpTemperature(const FAACellBox& Box);
	void SetTemperature(const FAACellBox& Box, double Kelvin);
	double AddHeat(const FAACellBox& Box, double Joules);
	double AddHeatAsLump(const FAACellBox& Box, double Joules);
	double ExchangeWithCell(const FIntVector& Cell, double BodyHeatCapacity, double& BodyEnergy, double UA, double Dt);
	double AddMachineHeat(int32 Machine, double Joules);
	bool IsFoundation(const FIntVector& Cell) const;
	int32 GetWall(const FIntVector& Cell, int32 Axis) const;
	int32 HighestWallType() const;
	int64 NumWalls() const { return WallCount; }
	double GetFaceConductance(const FIntVector& Cell, int32 Axis);
	bool GetWallFaceTemperature(const FIntVector& From, int32 Axis, bool bHighFace, float& OutKelvin);
	void SetWallTemperature(const FAACellBox& Cells, int32 Axis, double Kelvin);

	// ---- Rooms and openings -------------------------------------------------------------------

	int32 NumOpenings() const { return Openings.Num(); }
	const FAAOpening& GetOpening(int32 Opening);
	int32 GetRoomAt(const FIntVector& Cell);
	int32 NumRooms();
	const FAARoom& GetRoom(int32 Room);
	bool FindWayOut(const FIntVector& Cell, TArray<FIntVector>& OutPath);
	bool FindGap(const TArray<FIntVector>& Way, FIntVector& OutCell, int32& OutAxis) const;

	// ---- Stepping -----------------------------------------------------------------------------

	/** Brings rooms, islands, openings and the longest stable step up to date with what stands. Cheap if nothing was built. */
	void Refresh();
	/** After the settings or the tables have changed. */
	void UpdateCoefficients();
	/** One step of Dt seconds, cut into Substeps. */
	void Step(double Dt, int32 Substeps);
	void AmbientChanged();
	void WakeAll();
	/** After a machine was switched, or given other watts. */
	void WakeMachine(int32 Machine);
	/** What a machine feels (spec 004, A4), from what stands and as warm as it is now; and its body. They don't bring anything up to date. */
	double FeltKelvin(int32 Machine) const;
	double BodyKelvin(int32 Machine) const;

	// ---- Reading ------------------------------------------------------------------------------

	double GetTotalEnergy();
	void AddStats(FAAHeatStats& Stats);
	void CopyChunk(const FIntVector& Chunk, float* Out);
	uint32 GetChunkRevision(const FIntVector& Chunk);
	/** Adds everything that makes up the state to a hash. */
	void Hash(TFunctionRef<void(const void*, int64)> Mix);
	/** Saves, or loads into an empty world whose settings, wall types and machines are loaded. False: damaged. */
	bool Serialize(FArchive& Ar);
	/** The highest number GetChunkRevision has given out. */
	uint32 HighestRevision = 0;

private:
	enum EKind : uint8
	{
		Air,   // the air of a room, or outdoors: FSite::Room says which
		Slab,  // foundation
		Body,  // part of a machine
	};

	/** A cell by its place in FSite. Site -1: nowhere, there is no such site. */
	struct FRef
	{
		int32 Site = -1;
		int32 Cell = 0;
	};

	/** 16 x 16 x 16 cells and what stands on them. MakeSite fills in what has no value here. */
	struct FSite
	{
		FIntVector Coord = FIntVector::ZeroValue;
		int32 Neighbor[6];      // -X, +X, -Y, +Y, -Z, +Z: index of the site there, or -1
		int32 Column = -1;      // see FColumn
		int32 Built = 0;        // foundation cells, machine cells and walls in it
		int32 Labelled = 0;     // cells that belong to a room
		int32 LoneIsland = -1;  // the island of those of its walls that touch nothing simulated
		uint8 Kind[CS3];
		uint8 WallBits[CS3];    // bit a: a wall stands on the cell's low face on axis a
		int32 Machine[CS3];     // Body: the machine
		int32 Room[CS3];        // the room of an air cell, or of the machine cell in it; -1: none
		int32 Island[CS3];      // where the cell is simulated; -1: nowhere, or loose
		int32 Node[CS3];        // its place there
		int32 Wall[3][CS3];     // on the low face on each axis: index into Walls, or -1
		double Energy[CS3];     // J above 0 K while the cell is in no island; below 0: the cell is not simulated
		uint32 Visit[CS3];      // scratch of the searches: the last one that came here
		uint8 From[CS3];        // scratch of FindWayOut: the way it came
		// What GetChunkRevision goes by.
		uint32 Revision = 0;
		uint64 ShownAt = 0;     // Changes when Shown was last compared
		float Shown[CS3];
	};

	/** 16 x 16 columns of cells, and in each how high the topmost foundation, floor or roof reaches. */
	struct FColumn
	{
		FIntPoint Coord = FIntPoint::ZeroValue;
		int32 Top[CS2];       // a cell with z at or above this has open sky above it
		TArray<int32> Sites;  // the sites in it, highest first
	};

	struct FWall
	{
		FIntVector Cell = FIntVector::ZeroValue;  // it stands on the low face of this cell
		FRef Place;  // the same cell: its site stays while the wall stands
		uint8 Axis = 0;
		uint8 Type = 0;
		bool bAlive = false;
		int32 Opening = -1;
		int32 Island = -1;  // where it is simulated; -1: loose
		int32 Run = -1;     // its place there, in Runs, or in Bare if it holds no heat
		uint32 Round = 0;   // scratch of the search for islands
		double Energy[AALimits::MaxWallLayers] = {};  // J per layer, from the low side, while in no island
	};

	struct FRoomRec
	{
		FAARoom Info;
		TArray<FRef> Cells;    // its air, in the order of CellKey
		TArray<FRef> Bodies;   // the machine cells in it, in the same order
		int32 Island = -1;
		int32 Span = -1;       // its place there
		uint32 Round = 0;      // scratch of the search for islands
		bool bTouched = false; // to be worked out again
		double PendingJoules = 0.0;  // heat its machines got since the last step (AddMachineHeat)
	};

	/** Beside FAAHeatWorld::Machines. */
	struct FMachineRec
	{
		int32 Material = -1;   // -1: no machine
		int32 Island = -1;
		int32 Body = -1;       // its place there
		uint32 Round = 0;      // scratch of the search for islands
	};

	/** The air of one room in an island. */
	struct FSpan
	{
		int32 Room = -1;
		int32 First = 0;  // nodes First .. First + Num - 1
		int32 Num = 0;
		double Draught = 0.0;  // sum of A sqrt(z - n) over the strips above the neutral height n, of its open openings to outdoors
		// In the substep in hand
		double Mean = 0.0;     // K
		double Flow = 0.0;     // m3/s through openings to outdoors
		double OutG = 0.0;     // W/K that passes with it
		double DoorG = 0.0;    // W/K through openings to other rooms
		double Share = 1.0;    // of both, by the limit
		// J into the room, and m3 of outdoor air, since the step began
		double Machines = 0.0;
		double Walls = 0.0;
		double Floor = 0.0;
		double Openings = 0.0;
		double OutdoorAir = 0.0;
	};

	/** The body of one machine in an island. */
	struct FBody
	{
		int32 Machine = -1;
		int32 First = 0;
		int32 Num = 0;
		int32 FirstFelt = 0;     // the air cells it feels, once for every face: FIsland::Felt
		int32 NumFelt = 0;
		int32 FeltOutdoors = 0;  // faces to outdoor air it feels
	};

	/** Two air cells that share an open face. */
	struct FPair
	{
		int32 A;
		int32 B;
	};
	/** A face that passes heat between two cells in the same place, inside or outside: no wall, no floor. */
	struct FLink
	{
		int32 A;
		int32 B;
		double G;    // W/K
	};
	/** The top or the bottom of a foundation, with a room or a machine on the other side. */
	struct FFloorLink
	{
		int32 A;     // the air or machine cell
		int32 B;     // the foundation cell
		int32 Span;  // the room of A; -1: none
		double G;
	};
	/** A cell's way to outdoors, or to the deep ground. */
	struct FOutLink
	{
		int32 A;
		double G;
	};
	/** A wall. */
	struct FRun
	{
		int32 Wall = -1;
		int32 First = 0;     // its layers: FIsland::LayerE and LayerT
		int32 A = -1;        // the cells on its low and high side; -1: outdoors, or nothing passes there
		int32 B = -1;
		int32 SpanA = -1;    // their rooms; -1: none
		int32 SpanB = -1;
		int32 Type = 0;
		double Ga = 0.0;     // W/K from the cell (or outdoors) to the first layer. For a wall that holds no heat: what it passes.
		double Gb = 0.0;     // to the last layer
	};
	/** An open opening between two rooms of the island. */
	struct FDoor
	{
		int32 A;  // spans
		int32 B;
		double Size;          // RoomExchange x area x sqrt(g x height)
		double G;             // W/K in the substep in hand
	};

	struct FIsland
	{
		bool bAlive = false;
		bool bLone = false;   // only walls that touch nothing simulated, all of one site
		int32 LoneSite = -1;
		uint64 Key = 0;       // orders the islands: by their lowest cell or wall
		TArray<FRef> Where;   // the cell of each node: rooms, then machines, then foundations
		TArray<double> E, T, D, InvC;  // J, K, W into it in the substep in hand, K/J
		TArray<int32> BodySpan;        // for the nodes of machines, from FirstBody on: the room, or -1
		int32 FirstBody = 0;
		int32 FirstSlab = 0;
		TArray<FSpan> Spans;
		TArray<FBody> Bodies;
		TArray<int32> Felt;
		TArray<FPair> Side;       // air to air, sideways
		TArray<FPair> Up;         // air (A) to the air above it (B)
		TArray<FLink> Links;
		TArray<FFloorLink> Floors;
		TArray<FOutLink> Outside;
		TArray<FOutLink> Ground;
		TArray<FRun> Runs;        // walls that hold heat
		TArray<FRun> Bare;        // walls that hold none
		TArray<double> LayerE, LayerT;
		TArray<int32> Openings;
		TArray<FDoor> Doors;
		// Sleep, as for the chunks of a world without rooms. Reference has the temperatures of the nodes, then of the layers.
		bool bAsleep = false;
		bool bNeedSnapshot = true;
		int32 QuietSteps = 0;
		float AmbientAtRest = 0.0f;  // the outdoor temperature of the last step it took
		TArray<float> Reference;
		float MaxDelta = 0.0f;
		// J in the last step
		double FromMachines = 0.0;
		double ToOutdoorAir = 0.0;
		double ThroughOpenings = 0.0;
		double ToGround = 0.0;
	};

	struct FOpeningRec
	{
		FAAOpening Info;
		uint64 Key = 0;       // of its lowest face
		bool bJoins = false;  // there is air on both sides, and not the same air
	};

	/** What an island is to be made of. */
	struct FParts
	{
		TArray<int32> Rooms, Machines, Walls;
		TArray<FRef> Slabs;
		void Reset()
		{
			Rooms.Reset();
			Machines.Reset();
			Walls.Reset();
			Slabs.Reset();
		}
	};

	/** What stands on both sides of a wall, and how well it is joined to the wall. */
	struct FSides
	{
		FRef Low, High;
		double RLow = Never;       // m2 K/W from the middle of the cell (or from outdoors) to the surface of the wall
		double RHigh = Never;
		bool bLowJoined = false;   // a simulated cell that exchanges heat with the wall
		bool bHighJoined = false;
	};

	struct FWallCoef
	{
		int32 Layers = 0;                // 0: the wall holds no heat
		double Resistance = Never;       // m2 K/W, of the whole wall
		double LayerResistance = Never;
		double HalfLayer = Never;
		double LayerG = 0.0;             // W/K from the middle of one layer to the next
		double LayerC = 0.0;             // J/K
		double InvLayerC = 0.0;
		int32 Standing = 0;              // walls of this type
	};

	// ---- Places ----
	static uint64 CellKey(const FIntVector& Cell);
	static bool CoordOk(const FIntVector& Cell);
	/** Whether something may be built on this box: not absurd, and there is memory for its places. */
	bool CanBuildOn(const FAACellBox& Box) const;
	static FIntVector ToSite(const FIntVector& Cell) { return FIntVector(Cell.X >> 4, Cell.Y >> 4, Cell.Z >> 4); }
	static int32 ToLocal(const FIntVector& Cell) { return (Cell.X & 15) | ((Cell.Y & 15) << 4) | ((Cell.Z & 15) << 8); }
	FIntVector CellOf(const FRef& Ref) const;
	int32 FindSite(const FIntVector& Coord) const;
	int32 MakeSite(const FIntVector& Coord);
	void DropSite(int32 Index);
	/** The cell, or Site -1 if there is no site. */
	FRef Find(const FIntVector& Cell) const;
	FRef Make(const FIntVector& Cell);
	/** The site of a cell that is in one. It is asked for every face of every cell, so the index is not checked. */
	FSite& SiteOf(const FRef& Ref) const { return *Sites.GetData()[Ref.Site]; }
	/** The cell on the other side of a face (0 .. 5: -X, +X, -Y, +Y, -Z, +Z). */
	FRef Next(const FRef& Ref, int32 Face) const;
	/** The wall on a face of a cell, or -1. */
	int32 WallOn(const FRef& Ref, int32 Face) const;
	int32 WallAt(const FIntVector& Cell, int32 Axis) const;
	template <typename FuncType>
	static void ForEachCell(const FAACellBox& Box, FuncType&& Func);
	template <typename FuncType>
	void ForEachSiteIn(const FAACellBox& Box, FuncType&& Func) const;
	template <typename FuncType>
	void ForEachNodeIn(const FAACellBox& Box, FuncType&& Func);
	template <typename FuncType>
	void ForEachAirAt(int32 Machine, FuncType&& Func) const;

	// ---- State of one cell or wall, wherever it is kept ----
	bool HasHeat(const FRef& Ref) const;
	double CellEnergy(const FRef& Ref) const;
	double CellCapacity(const FRef& Ref) const;
	double CellKelvin(const FRef& Ref) const;
	double WallEnergy(const FWall& Wall) const;
	double WallKelvin(const FWall& Wall) const;
	void FillWall(FWall& Wall, double Kelvin) const;
	double Give(FIsland& Island, int32 Node, double Joules);

	// ---- Building ----
	void Touch(const FIntVector& Cell);
	void TouchAround(const FIntVector& Cell);
	void TouchRoom(int32 Room);
	void TouchColumn(const FIntVector& Cell);
	void TakeApart(int32 Index);
	int32 PutWall(const FIntVector& Cell, int32 Axis, int32 Type, int32 Opening);
	void ChangeWall(int32 Index, int32 Type);
	void TakeWall(int32 Index);
	bool OpeningOk(const FAAOpening& Opening) const;
	void PutOpening(int32 Index, const FAAOpening& Opening);

	// ---- Refresh ----
	void FindTops();
	bool SeesSky(const FIntVector& Cell) const;
	bool SeesSky(const FSite& Site, int32 Cell) const;
	bool LooksOut(const FIntVector& Cell) const;
	bool IsPit(const FIntVector& Cell) const;
	bool IsBlocked(const FIntVector& From, int32 Face) const;
	void FindRooms();
	bool IsClosed(const FRef& Seed, uint32 Stamp, uint32 Outside);
	void SortCells(TArray<FRef>& Cells) const;
	bool IsNode(const FRef& Ref) const;
	double Pass(double Resistance) const;
	double Half(const FRef& Ref) const;
	double SideResistance(const FRef& Ref, int32 Face, const FRef& Beyond) const;
	FSides SidesOf(const FWall& Wall) const;
	double OpenConductance(const FRef& Low, const FRef& High, int32 Axis) const;
	void FindIslands();
	void Gather(FParts& Parts);
	void ReachRoom(FParts& Parts, int32 Room);
	void ReachMachine(FParts& Parts, int32 Machine);
	void ReachSlab(FParts& Parts, const FRef& Ref);
	void ReachWall(FParts& Parts, int32 Wall);
	void ReachCell(FParts& Parts, const FRef& Ref);
	int32 MakeIsland(FParts& Parts, int32 LoneSite);
	void OrderIslands();
	void FindOpeningSides(FOpeningRec& Rec);
	void FindDraughts(FIsland& Island);
	void FindStableDt();
	void SweepSites();

	// ---- Step ----
	void StepIsland(FIsland& Island, double Dt) const;
	void FindFlows(FIsland& Island, double Dt) const;
	void MeasureRest(FIsland& Island) const;
	static void Wake(FIsland& Island);
	double FeltIn(const FIsland& Island, const FBody& Part) const;
	double BodyIn(const FIsland& Island, const FBody& Part) const;
	float ShownKelvin(const FSite& Site, int32 Cell) const;
	bool SerializeIslands(FArchive& Ar);

	FAAHeatWorld& W;

	TArray<TUniquePtr<FSite>> Sites;
	TArray<int32> FreeSites;
	TMap<FIntVector, int32> SiteMap;
	TArray<TUniquePtr<FColumn>> Columns;
	TMap<FIntPoint, int32> ColumnMap;
	TArray<FWall> Walls;
	TArray<int32> FreeWalls;
	int64 WallCount = 0;
	TArray<FRoomRec> RoomList;
	TArray<FMachineRec> MachineList;
	TArray<FOpeningRec> Openings;
	TArray<TUniquePtr<FIsland>> Islands;
	TArray<int32> FreeIslands;
	TArray<int32> Order;              // the living islands by Key
	int32 LowestSite = MAX_int32;     // z of the lowest site in which something is built

	// What was built since the last Refresh.
	bool bDirty = false;
	TArray<FIntVector> Seeds;         // cells whose surroundings changed
	TArray<int32> TouchedRooms;
	TArray<TPair<int32, int32>> TouchedTops;  // column, place in it
	TArray<int32> LooseRooms, LooseMachines, LooseWalls;
	TArray<FRef> LooseSlabs;
	TArray<int32> Suspects;           // sites that may have nothing left in them
	uint32 LastVisit = 0;
	uint32 LastRound = 0;
	/** While a save is loaded: the index each room had, by the key of its lowest cell. */
	const TMap<uint64, int32>* RoomIndexes = nullptr;

	// Coefficients that depend on the settings and the tables only.
	double Dx = 1.0;
	double Area = 1.0;
	double AirC = 1.0;
	double InvAirC = 1.0;
	double AirHalf = Never;
	double AirG = 0.0;        // air to air, W/K
	int32 SlabMaterial = -1;
	double SlabC = 1.0;
	double SlabHalf = Never;
	double SlabG = 0.0;       // foundation to foundation, W/K
	double GroundG = 0.0;
	TArray<double> BodyHalf;  // m2 K/W, half a cell of each material
	double WattsPerFlow = 0.0;  // W/K that 1 m3/s of air of 1 K carries, times the kelvin: see FindFlows
	TArray<FWallCoef> WallCoef;
	double BestAirG = 0.0;    // through any face of an air cell, for what stands
	// For the step in hand
	double StepRisingG = 0.0;   // W/K, on top of AirG, from a warmer cell to the one above
	double StepMixingG = 0.0;   // W/K, from an air cell to the mean of its room

	uint64 Changes = 1;       // goes up whenever a temperature may have changed: see GetChunkRevision
	float ShownAmbient = 0.0f;
	uint32 AmbientRevision = 0;

	TArray<FRef> Stack, Region;  // scratch of the searches
	FParts Reached;              // scratch of FindIslands
	TArray<int32> Active;        // scratch of Step
	FAARoom NoRoom;
	FAAOpening NoOpening;
};

FORCEINLINE FAAHeatWorld::FRooms::FRef FAAHeatWorld::FRooms::Next(const FRef& Ref, int32 Face) const
{
	constexpr int32 StepOf[6] = { -1, 1, -CS, CS, -CS2, CS2 };
	constexpr int32 ShiftOf[6] = { 0, 0, 4, 4, 8, 8 };
	constexpr int32 EdgeOf[6] = { 0, 15, 0, 15, 0, 15 };
	if (((Ref.Cell >> ShiftOf[Face]) & 15) != EdgeOf[Face])
	{
		return FRef{ Ref.Site, Ref.Cell + StepOf[Face] };
	}
	return FRef{ SiteOf(Ref).Neighbor[Face], Ref.Cell - 15 * StepOf[Face] };
}

FORCEINLINE int32 FAAHeatWorld::FRooms::WallOn(const FRef& Ref, int32 Face) const
{
	const int32 Axis = Face >> 1;
	const FRef Owner = (Face & 1) ? Next(Ref, Face) : Ref;  // a face belongs to the cell above it on its axis
	if (Owner.Site < 0)
	{
		return -1;
	}
	const FSite& Site = SiteOf(Owner);
	return (Site.WallBits[Owner.Cell] >> Axis) & 1 ? Site.Wall[Axis][Owner.Cell] : -1;
}

FORCEINLINE bool FAAHeatWorld::FRooms::IsNode(const FRef& Ref) const
{
	return Ref.Site >= 0 && (SiteOf(Ref).Kind[Ref.Cell] != Air || SiteOf(Ref).Room[Ref.Cell] >= 0);
}

FORCEINLINE double FAAHeatWorld::FRooms::Pass(double Resistance) const
{
	return Resistance < Never ? Area / Resistance : 0.0;
}
