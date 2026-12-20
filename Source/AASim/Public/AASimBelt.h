#pragma once

#include "CoreMinimal.h"
#include "AASimLot.h"

class FArchive;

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

	// ---- Building. Every Add returns an index, or -1 if the arguments are unusable or outside AALimits. ----
	int32 AddInput(int32 BufferCapacity = 1);
	int32 AddOutput(int32 BufferCapacity = 1);
	int32 AddJunction();
	int32 AddSplitter();
	int32 AddMerger();
	/** A belt from one node to another. Inputs take no incoming belts, outputs no outgoing ones. */
	int32 AddBelt(int32 FromNode, int32 ToNode, double ItemsPerMinute, double Length);
	/** Removes a belt. The lots on it are returned through OutLots (in order), if given. */
	void RemoveBelt(int32 Belt, TArray<FAALot>* OutLots = nullptr);

	// ---- Using ----
	/** Offers a lot to an input. Returns false, and takes nothing, if the input is full (backpressure) or the lot is not valid (AALots::IsValid). */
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

	double SlotLength = 1.0;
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
