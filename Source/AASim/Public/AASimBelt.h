#pragma once

#include "CoreMinimal.h"
#include "AASimLot.h"
#include "AASimProcess.h"

class FArchive;

/**
 * A kind of belt (spec 003a, stage F): one entry of Data/belts.json. A belt carries load by
 * volume: its cross-section is the m3 of load a metre of belt holds, and its capacity is
 * cross-section x speed, in m3 per minute. All numbers are PLACEHOLDERS.
 */
struct FAABeltTier
{
	FString Name;
	double CrossSection = 0.02;            // m3 of load per metre of belt
	double Speed = 60.0;                   // m/min
	double MaxLotTemperature = 353.15;     // kelvin: a hotter lot is not taken onto the belt and waits
	double HeatUAPerMetre = 5.0;           // W/K per metre of belt, game-scaled: a lot's heat exchange with the cell it is passing

	/** m3 per minute. */
	double GetCapacity() const { return CrossSection * Speed; }
	bool IsUsable() const;
};

/** The kinds of belt. Loaded from Data/belts.json. */
class AASIM_API FAABeltTierTable
{
public:
	bool LoadFromJsonString(const FString& Json, FString& OutError);
	bool LoadFromFile(const FString& Path, FString& OutError);
	/** Loads <project>/Data/belts.json. */
	bool LoadDefault(FString& OutError);

	int32 Add(const FAABeltTier& Tier);
	int32 Find(const TCHAR* Name) const;
	int32 Num() const { return Tiers.Num(); }
	const FAABeltTier& operator[](int32 Index) const { return Tiers[Index]; }

private:
	TArray<FAABeltTier> Tiers;
};

/** One lot riding a belt. */
struct FAABeltItem
{
	FAALot Lot;
	uint64 Serial = 0;       // order in which lots entered the system, counted from 0
	double ReadyTime = 0.0;  // sim time (s) at which it reaches the end of what it is on
};

enum class EAABeltNodeKind : uint8
{
	Input,     // lots enter the belts here (a machine's output)
	Output,    // lots leave the belts here (a machine's input)
	Junction,  // one belt runs into the next
	Splitter,  // one belt in, several out: lots go to the outputs in turn
	Merger,    // several belts in, one out: lots are taken from the inputs in turn
};

/** Where belts meet. Splitters, mergers and junctions all work the same way: in turn, in and out. */
struct FAABeltNode
{
	EAABeltNodeKind Kind = EAABeltNodeKind::Junction;
	bool bAlive = false;
	TArray<int32, TInlineAllocator<3>> In;   // belts ending here
	TArray<int32, TInlineAllocator<3>> Out;  // belts starting here
	int32 NextIn = 0;    // whose turn it is
	int32 NextOut = 0;

	// Input: lots waiting to get on. Output: lots waiting to be taken.
	TArray<FAABeltItem> Buffer;
	int32 BufferCapacity = 1;
	bool bBlocked = false;      // Output: takes nothing while blocked
	double FreeTime = -1.0e300; // Output: sim time at which room last became available
};

/** A belt segment: a row of slots that lots move along, first in first out. */
struct FAABelt
{
	bool bAlive = false;
	int32 From = -1;
	int32 To = -1;
	double ItemsPerMinute = 60.0;  // speed: lots that pass a point per minute when the belt is full
	double Length = 1.0;           // m
	int32 NumSlots = 1;            // lots it can hold

	// Belts by volume (spec 003a). CrossSection 0: a belt added the old way, with no limit on a lot's size.
	double CrossSection = 0.0;             // m3 of load per metre
	double MetresPerMinute = 0.0;          // m/min
	double MaxLotVolume = 0.0;             // m3 a slot holds: CrossSection x slot length. 0 = no limit.
	double MaxLotTemperature = 1.0e6;      // kelvin: a hotter lot is not taken on
	double HeatUAPerMetre = 0.0;           // W/K per metre
	bool bHasPath = false;                 // where it runs in the heat world
	FIntVector PathFrom = FIntVector::ZeroValue;
	FIntVector PathTo = FIntVector::ZeroValue;

	// A ring of NumSlots items; the one at First is nearest the end.
	TArray<FAABeltItem> Items;
	int32 First = 0;
	int32 Count = 0;
	double LastEntryTime = -1.0e300;  // sim time the newest lot got on
	double FullUntil = -1.0e300;      // sim time at which a full belt last got room

	/** Seconds between two lots at full speed. */
	double GetHeadway() const { return 60.0 / ItemsPerMinute; }
	/** Seconds a lot needs from one end to the other on a clear belt. */
	double GetTransitTime() const { return NumSlots * GetHeadway(); }
	const FAABeltItem& GetItem(int32 Index) const { return Items[(First + Index) % NumSlots]; }
};

/**
 * Item transport (spec 002, stage E): belts as a graph of segments, carrying lots in order.
 *
 * A belt segment holds one lot per SlotLength metres and moves them at ItemsPerMinute. Lots never
 * overtake. A lot leaves a segment when it has reached the end and the next thing has room; if not
 * it waits, the segment fills up behind it, and the blockage reaches back to the input
 * (backpressure). Nothing is ever dropped.
 *
 * Timing is exact, not rounded to ticks: every lot carries the sim time at which it reaches the
 * end of its segment, and a hand-over that is worked out a tick late is still stamped with the
 * time at which it could really happen. So a line delivers exactly its slowest segment's rate,
 * whatever the tick length.
 */
class AASIM_API FAABeltSystem
{
public:
	/**
	 * Empties the system. SlotLength is the length of belt one lot takes up, in metres. A slot
	 * length outside AALimits::MinSlotLength..MaxSlotLength is refused: the system is emptied all
	 * the same, keeps the default of 1 m, and false is returned.
	 */
	bool Init(double InSlotLength = 1.0);

	/**
	 * How many components the component table has: a lot may name only components 0 .. Count - 1.
	 * AALimits::MaxComponents until told otherwise (Init puts it back). Refused (false, nothing
	 * changes) if Count is not 1 .. AALimits::MaxComponents or a lot already held names a
	 * component at or above it.
	 */
	bool SetComponentCount(int32 Count);
	int32 GetComponentCount() const { return ComponentCount; }

	// ---- Building. Every Add returns an index, or -1 if the arguments are unusable or outside AALimits. ----
	int32 AddInput(int32 BufferCapacity = 1);
	int32 AddOutput(int32 BufferCapacity = 1);
	int32 AddJunction();
	int32 AddSplitter();
	int32 AddMerger();
	/** OLD CALL (by lots per minute, no limit on a lot's size or temperature): a belt from one node to another. Inputs take no incoming belts, outputs no outgoing ones. New code names a tier. */
	int32 AddBelt(int32 FromNode, int32 ToNode, double ItemsPerMinute, double Length);
	/** Removes a belt. The lots on it are returned through OutLots (in order), if given. */
	void RemoveBelt(int32 Belt, TArray<FAALot>* OutLots = nullptr);

	// ---- Belts by volume, and hot lots (spec 003a, stage F) ----

	/**
	 * Gives the belts the item table, so they know what volume a lot takes up and how warm it is.
	 * Without it every lot counts as taking no room and having no temperature, as in spec 002.
	 * Refused (false) if a lot already held is of an item the table does not have.
	 */
	bool SetItemTable(const FAAItemTable& InItems);
	const FAAItemTable& GetItemTable() const { return ItemTable; }

	/**
	 * A belt of a tier. It moves Speed / slot length lots a minute, and a slot holds at most
	 * CrossSection x slot length m3: so its capacity is CrossSection x Speed m3 a minute, whatever
	 * the slot length. A lot that is too big for a slot, or hotter than the tier allows, is not
	 * taken onto the belt: it waits where it is (and so does everything behind it) until it fits.
	 * Returns the belt's index, or -1 if refused.
	 */
	int32 AddBelt(int32 FromNode, int32 ToNode, const FAABeltTier& Tier, double Length);
	/**
	 * Where a belt runs in the heat world: in a straight line from one cell to another. A lot on a
	 * belt with a path exchanges heat with the cell it is passing (ExchangeHeat). No path, no exchange.
	 */
	bool SetBeltPath(int32 Belt, const FIntVector& FromCell, const FIntVector& ToCell);
	/** The cell the Index-th lot of a belt (0 = nearest the end) is passing now. False if the belt has no path. */
	bool GetLotCell(int32 Belt, int32 Index, FIntVector& OutCell) const;

	/** m3 per minute a belt carries when full. 0 for a belt added the old way (by lots per minute). */
	double GetBeltCapacity(int32 Belt) const;
	/** The same in kg per minute of one item: capacity x bulk density, or capacity / volume per piece x mass per piece. */
	double GetBeltCapacityKgPerMinute(int32 Belt, int32 Item) const;
	/** m3 one slot of a belt holds: the biggest lot it takes. 0 for a belt added the old way (no limit). */
	double GetBeltSlotVolume(int32 Belt) const;
	/** Whether a belt would take this lot: it fits a slot and is not too hot. */
	bool BeltTakes(int32 Belt, const FAALot& Lot) const;

	/**
	 * Offers part of a lot to an input: as much as fits a slot of the belt that leaves it (all of
	 * it if that belt has no volume limit). What is taken leaves Lot. Returns the quantity taken:
	 * 0 if the input is full, the lot is not valid, or the belt would not take it (too hot).
	 */
	double PushInputUpTo(int32 Node, FAALot& Lot);

	/**
	 * Heat exchange between the lots on belts and the cells they are passing, for Dt seconds. Call
	 * once a step, after Step. The heat is booked by the heat world (GetEnergyFromBodies).
	 */
	void ExchangeHeat(float Dt, FAAHeatWorld& Heat);

	// ---- Using ----
	/** Offers a whole lot to an input. Returns false, and takes nothing, if the input is full (backpressure), the lot is not valid (AALots::IsValid), it names a component the component table does not have or an item the item table does not have, or the belt that leaves the input would not take it (too big for a slot, or too hot). */
	bool PushInput(int32 Node, const FAALot& Lot);
	bool CanPushInput(int32 Node) const;
	/** Takes the oldest lot waiting at an output. Returns false if there is none. */
	bool PopOutput(int32 Node, FAALot& OutLot, uint64* OutSerial = nullptr);
	/** A blocked output takes nothing from its belts. */
	void SetOutputBlocked(int32 Node, bool bBlocked);

	/** Advances the belts by Dt seconds. A Dt that is zero, negative, not a number or above AALimits::MaxStepSeconds is refused: nothing changes. */
	void Step(float Dt);

	// ---- Queries ----
	int32 NumNodes() const { return Nodes.Num(); }
	int32 NumBelts() const { return Belts.Num(); }
	const FAABeltNode& GetNode(int32 Index) const { return Nodes[Index]; }
	const FAABelt& GetBelt(int32 Index) const { return Belts[Index]; }
	bool IsNode(int32 Index) const { return Nodes.IsValidIndex(Index) && Nodes[Index].bAlive; }
	bool IsBelt(int32 Index) const { return Belts.IsValidIndex(Index) && Belts[Index].bAlive; }
	double GetTime() const { return Time; }

	/** Lots on belts and in input and output buffers right now. */
	int64 CountLotsHeld() const;
	double GetQuantityHeld() const;
	int64 GetLotsPushed() const { return LotsPushed; }    // accepted by inputs since Init
	int64 GetLotsPopped() const { return LotsPopped; }    // taken from outputs since Init
	int64 GetLotsRemoved() const { return LotsRemoved; }  // handed back by RemoveBelt
	double GetQuantityPushed() const { return QuantityPushed; }
	double GetQuantityPopped() const { return QuantityPopped; }
	double GetQuantityRemoved() const { return QuantityRemoved; }  // on the lots handed back by RemoveBelt

	uint64 ComputeStateHash() const;
	bool Serialize(FArchive& Ar);

private:
	int32 AddNode(EAABeltNodeKind Kind, int32 BufferCapacity);
	void RebuildOrder();
	void ProcessNode(int32 NodeIndex);
	bool LinksAreConsistent() const;
	bool Takes(const FAABelt& Belt, const FAALot& Lot) const;
	/** Whether the lot names no item, or one the item table has (or there is no item table). */
	bool ItemIsKnown(const FAALot& Lot) const;

	double SlotLength = 1.0;
	int32 ComponentCount = AALimits::MaxComponents;
	FAAItemTable ItemTable;
	int64 TotalSlots = 0;  // slots of all live belts; kept within AALimits::MaxTotalBeltSlots
	TArray<FAABeltNode> Nodes;
	TArray<FAABelt> Belts;
	TArray<int32> Order;  // nodes, the ones nearest the outputs first
	bool bOrderDirty = true;
	// Scratch for Step, not part of the state: which pass last handled each node.
	TArray<uint32> NodePass;
	uint32 PassCounter = 0;
	bool bPassAgain = false;

	double Time = 0.0;
	uint64 NextSerial = 0;
	int64 LotsPushed = 0;
	int64 LotsPopped = 0;
	int64 LotsRemoved = 0;
	double QuantityPushed = 0.0;
	double QuantityPopped = 0.0;
	double QuantityRemoved = 0.0;
};
