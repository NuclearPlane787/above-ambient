#include "AASimBelt.h"

#include "AASimArchive.h"
#include "AASimJson.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"

namespace
{
	constexpr double Never = -1.0e300;
	/** Longest belt, in lots it can hold. */
	constexpr int32 MaxSlotsPerBelt = AALimits::MaxSlotsPerBelt;
	/** No node hands over more lots than this in one step: a guard against endless loops, far above any real rate. */
	constexpr int32 MaxTransfersPerNodeStep = 100000;
	/** No step makes more passes over the nodes than this. A second pass is rare; this is a guard. */
	constexpr int32 MaxPassesPerStep = 1024;

	/** Lots a belt of this length holds (at least 1), or 0 if that is more than one belt may hold. */
	int32 SlotsForLength(double Length, double SlotLength)
	{
		const double Slots = FMath::RoundToDouble(Length / SlotLength);
		return Slots > MaxSlotsPerBelt ? 0 : FMath::Max(static_cast<int32>(Slots), 1);
	}

	void HashBeltValue(uint64& Hash, const void* Data, int32 NumBytes)
	{
		const uint8* Bytes = static_cast<const uint8*>(Data);
		for (int32 Index = 0; Index < NumBytes; ++Index)
		{
			Hash ^= Bytes[Index];
			Hash *= 1099511628211ull;
		}
	}

	void HashItem(uint64& Hash, const FAABeltItem& Item)
	{
		HashBeltValue(Hash, &Item.Serial, sizeof(uint64));
		HashBeltValue(Hash, &Item.ReadyTime, sizeof(double));
		AALots::AppendHash(Item.Lot, Hash);
	}

	/** Saves or loads one lot on a belt. False if a loaded one breaks a rule the sim keeps: see PushInput. */
	bool SerializeItem(FArchive& Ar, FAABeltItem& Item, uint64 NextSerial, int32 ComponentCount, int32 NumItems)
	{
		Ar << Item.Serial << Item.ReadyTime;
		AALots::Serialize(Ar, Item.Lot);
		return !Ar.IsLoading() || (!Ar.IsError() && FMath::IsFinite(Item.ReadyTime) && Item.Serial < NextSerial && AALots::IsValid(Item.Lot, ComponentCount) && (NumItems == 0 || Item.Lot.Item < NumItems));
	}

	template <typename ArrayType>
	bool SerializeIndexList(FArchive& Ar, ArrayType& List, int32 Limit)
	{
		int32 Count = List.Num();
		Ar << Count;
		if (Ar.IsLoading())
		{
			if (Ar.IsError() || Count < 0 || Count > Limit)
			{
				return false;
			}
			List.SetNum(Count);
		}
		for (int32& Value : List)
		{
			Ar << Value;
			if (Ar.IsLoading() && (Value < 0 || Value >= Limit))
			{
				return false;
			}
		}
		return !Ar.IsError();
	}
}

// ---------------------------------------------------------------------------------------------
// Belt tiers
// ---------------------------------------------------------------------------------------------

bool FAABeltTier::IsUsable() const
{
	return AALimits::InRange(CrossSection, AALimits::MinBeltCrossSection, AALimits::MaxBeltCrossSection) &&
		AALimits::InRange(Speed, AALimits::MinBeltMetresPerMinute, AALimits::MaxBeltMetresPerMinute) &&
		AALimits::InRange(MaxLotTemperature, 0.0, AALimits::MaxTemperature) &&
		AALimits::InRange(HeatUAPerMetre, 0.0, AALimits::MaxBeltHeatUAPerMetre);
}

bool FAABeltTierTable::LoadFromJsonString(const FString& Json, FString& OutError)
{
	Tiers.Reset();
	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	const FAAJsonValue* List = Root.IsObject() ? Root.Find(TEXT("tiers")) : nullptr;
	if (List == nullptr || !List->IsArray() || List->Items.Num() == 0)
	{
		OutError = TEXT("belts: 'tiers' must be a non-empty array");
		return false;
	}
	for (const FAAJsonValue& Entry : List->Items)
	{
		FAABeltTier Tier;
		if (!Entry.GetString(TEXT("name"), Tier.Name) || !Entry.GetNumber(TEXT("cross_section"), Tier.CrossSection) ||
			!Entry.GetNumber(TEXT("speed"), Tier.Speed) || !Entry.GetNumber(TEXT("max_lot_temperature"), Tier.MaxLotTemperature) ||
			!Entry.GetNumber(TEXT("heat_ua_per_metre"), Tier.HeatUAPerMetre) || Add(Tier) < 0)
		{
			OutError = FString::Printf(TEXT("belts: tier %d ('%s') needs a unique name and cross_section, speed, max_lot_temperature and heat_ua_per_metre within limits"), Tiers.Num(), *Tier.Name);
			Tiers.Reset();
			return false;
		}
	}
	return true;
}

bool FAABeltTierTable::LoadFromFile(const FString& Path, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	if (!LoadFromJsonString(Text, OutError))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}

bool FAABeltTierTable::LoadDefault(FString& OutError)
{
	return LoadFromFile(FPaths::Combine(AASim::GetDataDir(), TEXT("belts.json")), OutError);
}

int32 FAABeltTierTable::Add(const FAABeltTier& Tier)
{
	if (!AASim::NameIsUsable(Tier.Name) || Find(*Tier.Name) >= 0 || Tiers.Num() >= AALimits::MaxBeltTiers || !Tier.IsUsable())
	{
		return -1;
	}
	return Tiers.Add(Tier);
}

int32 FAABeltTierTable::Find(const TCHAR* Name) const
{
	for (int32 Index = 0; Index < Tiers.Num(); ++Index)
	{
		if (Tiers[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Index;
		}
	}
	return -1;
}

// ---------------------------------------------------------------------------------------------
// Building
// ---------------------------------------------------------------------------------------------

bool FAABeltSystem::Init(double InSlotLength)
{
	// Init always leaves a usable system: a slot length outside the limits is refused and the
	// default of 1 m stands.
	const bool bTaken = AALimits::InRange(InSlotLength, AALimits::MinSlotLength, AALimits::MaxSlotLength);
	SlotLength = bTaken ? InSlotLength : 1.0;
	Nodes.Reset();
	Belts.Reset();
	Order.Reset();
	bOrderDirty = true;
	TotalSlots = 0;
	ComponentCount = AALimits::MaxComponents;
	ItemTable = FAAItemTable();
	Time = 0.0;
	NextSerial = 0;
	LotsPushed = LotsPopped = LotsRemoved = 0;
	QuantityPushed = QuantityPopped = QuantityRemoved = 0.0;
	return bTaken;
}

bool FAABeltSystem::SetComponentCount(int32 Count)
{
	if (Count < 1 || Count > AALimits::MaxComponents)
	{
		return false;
	}
	for (const FAABeltNode& Node : Nodes)
	{
		for (const FAABeltItem& Item : Node.Buffer)
		{
			if (!Item.Lot.Composition.IsValid(Count))
			{
				return false;
			}
		}
	}
	for (const FAABelt& Belt : Belts)
	{
		for (int32 Index = 0; Belt.bAlive && Index < Belt.Count; ++Index)
		{
			if (!Belt.GetItem(Index).Lot.Composition.IsValid(Count))
			{
				return false;
			}
		}
	}
	ComponentCount = Count;
	return true;
}

int32 FAABeltSystem::AddNode(EAABeltNodeKind Kind, int32 BufferCapacity)
{
	if (BufferCapacity < 1 || BufferCapacity > AALimits::MaxBufferCapacity)
	{
		return -1;
	}
	FAABeltNode Node;
	Node.Kind = Kind;
	Node.bAlive = true;
	Node.BufferCapacity = BufferCapacity;
	bOrderDirty = true;
	return Nodes.Add(MoveTemp(Node));
}

int32 FAABeltSystem::AddInput(int32 BufferCapacity) { return AddNode(EAABeltNodeKind::Input, BufferCapacity); }
int32 FAABeltSystem::AddOutput(int32 BufferCapacity) { return AddNode(EAABeltNodeKind::Output, BufferCapacity); }
int32 FAABeltSystem::AddJunction() { return AddNode(EAABeltNodeKind::Junction, 1); }
int32 FAABeltSystem::AddSplitter() { return AddNode(EAABeltNodeKind::Splitter, 1); }
int32 FAABeltSystem::AddMerger() { return AddNode(EAABeltNodeKind::Merger, 1); }

int32 FAABeltSystem::AddBelt(int32 FromNode, int32 ToNode, double ItemsPerMinute, double Length)
{
	if (!IsNode(FromNode) || !IsNode(ToNode) || FromNode == ToNode ||
		!AALimits::InRange(ItemsPerMinute, AALimits::MinBeltSpeed, AALimits::MaxBeltSpeed) || !FMath::IsFinite(Length) || Length <= 0.0)
	{
		return -1;
	}
	FAABeltNode& From = Nodes[FromNode];
	FAABeltNode& To = Nodes[ToNode];
	// An output has no belt leaving it, an input none arriving and exactly one leaving.
	if (From.Kind == EAABeltNodeKind::Output || To.Kind == EAABeltNodeKind::Input ||
		(From.Kind == EAABeltNodeKind::Input && From.Out.Num() > 0))
	{
		return -1;
	}
	const int32 Slots = SlotsForLength(Length, SlotLength);
	if (Slots < 1 || TotalSlots + Slots > AALimits::MaxTotalBeltSlots)
	{
		return -1;
	}

	FAABelt Belt;
	Belt.bAlive = true;
	Belt.From = FromNode;
	Belt.To = ToNode;
	Belt.ItemsPerMinute = ItemsPerMinute;
	Belt.Length = Length;
	Belt.NumSlots = Slots;
	TotalSlots += Slots;
	Belt.Items.SetNum(Belt.NumSlots);
	const int32 Index = Belts.Add(MoveTemp(Belt));
	From.Out.Add(Index);
	To.In.Add(Index);
	bOrderDirty = true;
	return Index;
}

void FAABeltSystem::RemoveBelt(int32 BeltIndex, TArray<FAALot>* OutLots)
{
	if (!IsBelt(BeltIndex))
	{
		return;
	}
	FAABelt& Belt = Belts[BeltIndex];
	for (int32 Index = 0; Index < Belt.Count; ++Index)
	{
		if (OutLots)
		{
			OutLots->Add(Belt.GetItem(Index).Lot);
		}
		++LotsRemoved;
		QuantityRemoved += Belt.GetItem(Index).Lot.Quantity;
	}

	const auto Unlink = [BeltIndex](TArray<int32, TInlineAllocator<3>>& List, int32& Turn)
	{
		const int32 Slot = List.Find(BeltIndex);
		if (Slot != INDEX_NONE)
		{
			List.RemoveAt(Slot);
			if (Turn > Slot)
			{
				--Turn;
			}
			Turn = List.Num() > 0 ? Turn % List.Num() : 0;
		}
	};
	Unlink(Nodes[Belt.From].Out, Nodes[Belt.From].NextOut);
	Unlink(Nodes[Belt.To].In, Nodes[Belt.To].NextIn);

	TotalSlots -= Belt.NumSlots;
	Belt.bAlive = false;
	Belt.Items.Empty();
	Belt.Count = 0;
	Belt.First = 0;
	Belt.NumSlots = 1;
	bOrderDirty = true;
}

// ---------------------------------------------------------------------------------------------
// Belts by volume, and hot lots
// ---------------------------------------------------------------------------------------------

bool FAABeltSystem::SetItemTable(const FAAItemTable& InItems)
{
	const auto Known = [&InItems](const FAALot& Lot) { return Lot.Item < InItems.Num(); };
	for (const FAABeltNode& Node : Nodes)
	{
		for (const FAABeltItem& Item : Node.Buffer)
		{
			if (!Known(Item.Lot))
			{
				return false;
			}
		}
	}
	for (const FAABelt& Belt : Belts)
	{
		for (int32 Index = 0; Belt.bAlive && Index < Belt.Count; ++Index)
		{
			if (!Known(Belt.GetItem(Index).Lot))
			{
				return false;
			}
		}
	}
	ItemTable = InItems;
	return true;
}

int32 FAABeltSystem::AddBelt(int32 FromNode, int32 ToNode, const FAABeltTier& Tier, double Length)
{
	if (!Tier.IsUsable())
	{
		return -1;
	}
	const int32 Index = AddBelt(FromNode, ToNode, Tier.Speed / SlotLength, Length);
	if (Index >= 0)
	{
		FAABelt& Belt = Belts[Index];
		Belt.CrossSection = Tier.CrossSection;
		Belt.MetresPerMinute = Tier.Speed;
		Belt.MaxLotVolume = Tier.CrossSection * SlotLength;
		Belt.MaxLotTemperature = Tier.MaxLotTemperature;
		Belt.HeatUAPerMetre = Tier.HeatUAPerMetre;
	}
	return Index;
}

bool FAABeltSystem::SetBeltPath(int32 BeltIndex, const FIntVector& FromCell, const FIntVector& ToCell)
{
	if (!IsBelt(BeltIndex))
	{
		return false;
	}
	// Far apart is fine, but the difference must fit an int32 on every axis.
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const int64 Span = static_cast<int64>(ToCell[Axis]) - FromCell[Axis];
		if (Span > MAX_int32 || Span < -MAX_int32)
		{
			return false;
		}
	}
	Belts[BeltIndex].bHasPath = true;
	Belts[BeltIndex].PathFrom = FromCell;
	Belts[BeltIndex].PathTo = ToCell;
	return true;
}

bool FAABeltSystem::GetLotCell(int32 BeltIndex, int32 Index, FIntVector& OutCell) const
{
	if (!IsBelt(BeltIndex) || !Belts[BeltIndex].bHasPath || Index < 0 || Index >= Belts[BeltIndex].Count)
	{
		return false;
	}
	const FAABelt& Belt = Belts[BeltIndex];
	// How far along it is: by the time it still needs, but never further than its place in the queue.
	const double Remaining = FMath::Max(Belt.GetItem(Index).ReadyTime - Time, 0.0);
	const double ByTime = 1.0 - Remaining / Belt.GetTransitTime();
	const double ByQueue = (Belt.NumSlots - Index - 0.5) / Belt.NumSlots;
	const double Fraction = FMath::Clamp(FMath::Min(ByTime, ByQueue), 0.0, 1.0);
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const double Span = static_cast<double>(Belt.PathTo[Axis]) - Belt.PathFrom[Axis];
		OutCell[Axis] = Belt.PathFrom[Axis] + static_cast<int32>(FMath::RoundToDouble(Span * Fraction));
	}
	return true;
}

double FAABeltSystem::GetBeltCapacity(int32 BeltIndex) const
{
	return IsBelt(BeltIndex) ? Belts[BeltIndex].CrossSection * Belts[BeltIndex].MetresPerMinute : 0.0;
}

double FAABeltSystem::GetBeltCapacityKgPerMinute(int32 BeltIndex, int32 Item) const
{
	if (!IsBelt(BeltIndex) || Item < 0 || Item >= ItemTable.Num())
	{
		return 0.0;
	}
	// kg in a m3 of load: the bulk density, or the pieces that fit times what one weighs.
	const FAAItem& Kind = ItemTable[Item];
	return GetBeltCapacity(BeltIndex) * Kind.MassOf(1.0) / Kind.VolumeOf(1.0);
}

double FAABeltSystem::GetBeltSlotVolume(int32 BeltIndex) const
{
	return IsBelt(BeltIndex) ? Belts[BeltIndex].MaxLotVolume : 0.0;
}

bool FAABeltSystem::ItemIsKnown(const FAALot& Lot) const
{
	// No item at all (-1) is always fine. With an item table, an item must be one of its.
	return Lot.Item < 0 || ItemTable.Num() == 0 || Lot.Item < ItemTable.Num();
}

bool FAABeltSystem::Takes(const FAABelt& Belt, const FAALot& Lot) const
{
	if (Lot.Item < 0 || Lot.Item >= ItemTable.Num())
	{
		return true;  // a lot with no item takes no room and has no temperature
	}
	if (Belt.MaxLotVolume > 0.0 && ItemTable.VolumeOf(Lot) > Belt.MaxLotVolume * (1.0 + 1.0e-9))
	{
		return false;
	}
	return !(ItemTable.TemperatureOf(Lot) > Belt.MaxLotTemperature);
}

bool FAABeltSystem::BeltTakes(int32 BeltIndex, const FAALot& Lot) const
{
	return IsBelt(BeltIndex) && Takes(Belts[BeltIndex], Lot);
}

double FAABeltSystem::PushInputUpTo(int32 Node, FAALot& Lot)
{
	if (!CanPushInput(Node) || !AALots::IsValid(Lot, ComponentCount) || !ItemIsKnown(Lot) || !(Lot.Quantity > 0.0))
	{
		return 0.0;
	}
	double Quantity = Lot.Quantity;
	if (Nodes[Node].Out.Num() > 0 && Lot.Item >= 0 && Lot.Item < ItemTable.Num())
	{
		const FAABelt& Belt = Belts[Nodes[Node].Out[0]];
		if (Belt.MaxLotVolume > 0.0)
		{
			Quantity = FMath::Min(Quantity, Belt.MaxLotVolume / ItemTable[Lot.Item].VolumeOf(1.0));
		}
	}
	FAALot Rest = Lot;
	const FAALot Part = AALots::Split(Rest, Quantity);
	if (!(Part.Quantity > 0.0) || !PushInput(Node, Part))
	{
		return 0.0;
	}
	Lot = Rest;
	return Part.Quantity;
}

void FAABeltSystem::ExchangeHeat(float Dt, FAAHeatWorld& Heat)
{
	if (!(Dt > 0.0f) || Dt > AALimits::MaxStepSeconds || ItemTable.Num() == 0)
	{
		return;
	}
	for (int32 BeltIndex = 0; BeltIndex < Belts.Num(); ++BeltIndex)
	{
		FAABelt& Belt = Belts[BeltIndex];
		if (!Belt.bAlive || !Belt.bHasPath || !(Belt.HeatUAPerMetre > 0.0))
		{
			continue;
		}
		// A lot takes up one slot of belt, so that is the length it exchanges heat over.
		const double UA = Belt.HeatUAPerMetre * SlotLength;
		for (int32 Index = 0; Index < Belt.Count; ++Index)
		{
			FAALot& Lot = Belt.Items[(Belt.First + Index) % Belt.NumSlots].Lot;
			const double Capacity = ItemTable.HeatCapacityOf(Lot);
			FIntVector Cell;
			if (Capacity > 0.0 && GetLotCell(BeltIndex, Index, Cell))
			{
				Heat.ExchangeWithCell(Cell, Capacity, Lot.Energy, UA, static_cast<double>(Dt));
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Using
// ---------------------------------------------------------------------------------------------

bool FAABeltSystem::CanPushInput(int32 Node) const
{
	return IsNode(Node) && Nodes[Node].Kind == EAABeltNodeKind::Input && Nodes[Node].Buffer.Num() < Nodes[Node].BufferCapacity;
}

bool FAABeltSystem::PushInput(int32 Node, const FAALot& Lot)
{
	// A lot that is not valid (a bad quantity, a bad composition, or something with no composition) is refused,
	// and so is a lot of an item the item table does not have (a save holding one would not load).
	if (!CanPushInput(Node) || !AALots::IsValid(Lot, ComponentCount) || !ItemIsKnown(Lot) || (Nodes[Node].Out.Num() > 0 && !Takes(Belts[Nodes[Node].Out[0]], Lot)))
	{
		return false;
	}
	FAABeltItem Item;
	Item.Lot = Lot;
	Item.Serial = NextSerial++;
	Item.ReadyTime = Time;
	Nodes[Node].Buffer.Add(MoveTemp(Item));
	++LotsPushed;
	QuantityPushed += Lot.Quantity;
	return true;
}

bool FAABeltSystem::PopOutput(int32 Node, FAALot& OutLot, uint64* OutSerial)
{
	if (!IsNode(Node) || Nodes[Node].Kind != EAABeltNodeKind::Output || Nodes[Node].Buffer.Num() == 0)
	{
		return false;
	}
	FAABeltNode& Output = Nodes[Node];
	if (Output.Buffer.Num() >= Output.BufferCapacity)
	{
		Output.FreeTime = Time;  // it was full: a lot waiting on the belt can come in from now
	}
	OutLot = MoveTemp(Output.Buffer[0].Lot);
	if (OutSerial)
	{
		*OutSerial = Output.Buffer[0].Serial;
	}
	Output.Buffer.RemoveAt(0);
	++LotsPopped;
	QuantityPopped += OutLot.Quantity;
	return true;
}

void FAABeltSystem::SetOutputBlocked(int32 Node, bool bBlocked)
{
	if (IsNode(Node) && Nodes[Node].Kind == EAABeltNodeKind::Output && Nodes[Node].bBlocked != bBlocked)
	{
		Nodes[Node].bBlocked = bBlocked;
		if (!bBlocked)
		{
			Nodes[Node].FreeTime = Time;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Stepping
// ---------------------------------------------------------------------------------------------

void FAABeltSystem::RebuildOrder()
{
	// Nodes nearest an output come first, so that room made at the end of a line can be used by
	// the belts behind it in the same step. The order only affects how soon a hand-over is
	// worked out, never the time it is stamped with.
	bOrderDirty = false;
	TArray<int32> Distance;
	Distance.Init(MAX_int32, Nodes.Num());
	TArray<int32> Queue;
	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		if (Nodes[Index].bAlive && Nodes[Index].Kind == EAABeltNodeKind::Output)
		{
			Distance[Index] = 0;
			Queue.Add(Index);
		}
	}
	for (int32 Read = 0; Read < Queue.Num(); ++Read)
	{
		const int32 Node = Queue[Read];
		for (const int32 BeltIndex : Nodes[Node].In)
		{
			const int32 Upstream = Belts[BeltIndex].From;
			if (Distance[Upstream] == MAX_int32)
			{
				Distance[Upstream] = Distance[Node] + 1;
				Queue.Add(Upstream);
			}
		}
	}
	Order.Reset();
	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		if (Nodes[Index].bAlive)
		{
			Order.Add(Index);
		}
	}
	Order.StableSort([&Distance](int32 A, int32 B) { return Distance[A] < Distance[B]; });
	NodePass.Init(0, Nodes.Num());
	PassCounter = 0;
}

void FAABeltSystem::ProcessNode(int32 NodeIndex)
{
	FAABeltNode& Node = Nodes[NodeIndex];
	for (int32 Guard = 0; Guard < MaxTransfersPerNodeStep; ++Guard)
	{
		// ---- Which lot is next: the input's own, or the first ready belt, taking turns ----
		FAABelt* SourceBelt = nullptr;
		int32 SourceSlot = -1;
		double ReadyTime = 0.0;
		if (Node.Kind == EAABeltNodeKind::Input)
		{
			if (Node.Buffer.Num() == 0)
			{
				return;
			}
			ReadyTime = Node.Buffer[0].ReadyTime;
		}
		else
		{
			const int32 NumIn = Node.In.Num();
			for (int32 Offset = 0; Offset < NumIn; ++Offset)
			{
				const int32 Slot = (Node.NextIn + Offset) % NumIn;
				FAABelt& Belt = Belts[Node.In[Slot]];
				if (Belt.Count > 0 && Belt.Items[Belt.First].ReadyTime <= Time)
				{
					SourceBelt = &Belt;
					SourceSlot = Slot;
					ReadyTime = Belt.Items[Belt.First].ReadyTime;
					break;
				}
			}
			if (SourceBelt == nullptr)
			{
				return;
			}
		}

		// The lot that is next to move, where it is now.
		FAABeltItem& Candidate = SourceBelt != nullptr ? SourceBelt->Items[SourceBelt->First] : Node.Buffer[0];
		bool bRefused = false;  // a belt had its turn but would not take this lot (too big for a slot, or too hot)

		// ---- Where it can go: the output's own buffer, or the first belt with room, taking turns ----
		FAABelt* TargetBelt = nullptr;
		int32 TargetSlot = -1;
		double RoomTime = Never;
		if (Node.Kind == EAABeltNodeKind::Output)
		{
			if (Node.bBlocked || Node.Buffer.Num() >= Node.BufferCapacity)
			{
				return;
			}
			RoomTime = Node.FreeTime;
		}
		else
		{
			const int32 NumOut = Node.Out.Num();
			for (int32 Offset = 0; Offset < NumOut; ++Offset)
			{
				const int32 Slot = (Node.NextOut + Offset) % NumOut;
				FAABelt& Belt = Belts[Node.Out[Slot]];
				if (!Takes(Belt, Candidate.Lot))
				{
					bRefused = true;
					continue;
				}
				if (Belt.Count < Belt.NumSlots)
				{
					// A lot may follow the previous one no closer than one headway, and may not
					// enter a belt that was full before the moment it got room.
					const double At = FMath::Max(Belt.LastEntryTime + Belt.GetHeadway(), Belt.FullUntil);
					if (At <= Time)
					{
						TargetBelt = &Belt;
						TargetSlot = Slot;
						RoomTime = At;
						break;
					}
				}
			}
			if (TargetBelt == nullptr)
			{
				if (bRefused)
				{
					// It could not have gone before now: when it does go, that is no earlier than this.
					Candidate.ReadyTime = FMath::Max(Candidate.ReadyTime, Time);
				}
				return;
			}
		}

		// The hand-over happens at the moment both sides allow it, which may be earlier than now.
		const double When = FMath::Max(ReadyTime, RoomTime);

		// ---- Take it off ----
		FAABeltItem Moving;
		if (SourceBelt != nullptr)
		{
			FAABelt& Belt = *SourceBelt;
			Moving = MoveTemp(Belt.Items[Belt.First]);
			if (Belt.Count == Belt.NumSlots)
			{
				Belt.FullUntil = When;
				// Room on a full belt. If the node that feeds it has had its turn in this pass, it
				// gets another, or a line of short belts would move one belt's worth per tick.
				bPassAgain |= NodePass[Belt.From] == PassCounter;
			}
			Belt.First = (Belt.First + 1) % Belt.NumSlots;
			--Belt.Count;
			if (Belt.Count > 0)
			{
				// The lot behind cannot reach the end sooner than one headway after this one left.
				FAABeltItem& Next = Belt.Items[Belt.First];
				Next.ReadyTime = FMath::Max(Next.ReadyTime, When + Belt.GetHeadway());
			}
			Node.NextIn = (SourceSlot + 1) % Node.In.Num();
		}
		else
		{
			Moving = MoveTemp(Node.Buffer[0]);
			Node.Buffer.RemoveAt(0);
		}

		// ---- Put it on ----
		if (TargetBelt != nullptr)
		{
			FAABelt& Belt = *TargetBelt;
			Moving.ReadyTime = When + Belt.GetTransitTime();
			if (Belt.Count > 0)
			{
				const FAABeltItem& Ahead = Belt.Items[(Belt.First + Belt.Count - 1) % Belt.NumSlots];
				Moving.ReadyTime = FMath::Max(Moving.ReadyTime, Ahead.ReadyTime + Belt.GetHeadway());
			}
			// A belt so short and fast that the lot is already at its far end: the node there may
			// have had its turn in this pass, so it gets another.
			bPassAgain |= Belt.Count == 0 && Moving.ReadyTime <= Time && NodePass[Belt.To] == PassCounter;
			Belt.Items[(Belt.First + Belt.Count) % Belt.NumSlots] = MoveTemp(Moving);
			++Belt.Count;
			Belt.LastEntryTime = When;
			Node.NextOut = (TargetSlot + 1) % Node.Out.Num();
		}
		else
		{
			Moving.ReadyTime = When;  // the moment it arrived
			Node.Buffer.Add(MoveTemp(Moving));
		}
	}
}

void FAABeltSystem::Step(float Dt)
{
	if (!(Dt > 0.0f) || Dt > AALimits::MaxStepSeconds)  // also refuses NaN
	{
		return;
	}
	if (bOrderDirty)
	{
		RebuildOrder();
	}
	Time += static_cast<double>(Dt);
	// One pass over the nodes, nearest the outputs first, is nearly always all there is to do.
	// More passes run only while a pass leaves something that can still happen in this tick.
	for (int32 Pass = 0; Pass < MaxPassesPerStep; ++Pass)
	{
		++PassCounter;
		bPassAgain = false;
		for (const int32 Index : Order)
		{
			ProcessNode(Index);
			NodePass[Index] = PassCounter;
		}
		if (!bPassAgain)
		{
			break;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------------------------

int64 FAABeltSystem::CountLotsHeld() const
{
	int64 Total = 0;
	for (const FAABelt& Belt : Belts)
	{
		Total += Belt.bAlive ? Belt.Count : 0;
	}
	for (const FAABeltNode& Node : Nodes)
	{
		Total += Node.bAlive ? Node.Buffer.Num() : 0;
	}
	return Total;
}

double FAABeltSystem::GetQuantityHeld() const
{
	double Total = 0.0;
	for (const FAABelt& Belt : Belts)
	{
		if (Belt.bAlive)
		{
			for (int32 Index = 0; Index < Belt.Count; ++Index)
			{
				Total += Belt.GetItem(Index).Lot.Quantity;
			}
		}
	}
	for (const FAABeltNode& Node : Nodes)
	{
		if (Node.bAlive)
		{
			for (const FAABeltItem& Item : Node.Buffer)
			{
				Total += Item.Lot.Quantity;
			}
		}
	}
	return Total;
}

uint64 FAABeltSystem::ComputeStateHash() const
{
	uint64 Hash = 14695981039346656037ull;
	HashBeltValue(Hash, &Time, sizeof(double));
	HashBeltValue(Hash, &NextSerial, sizeof(uint64));
	HashBeltValue(Hash, &LotsPushed, sizeof(int64));
	HashBeltValue(Hash, &LotsPopped, sizeof(int64));
	HashBeltValue(Hash, &LotsRemoved, sizeof(int64));
	HashBeltValue(Hash, &QuantityPushed, sizeof(double));
	HashBeltValue(Hash, &QuantityPopped, sizeof(double));
	HashBeltValue(Hash, &QuantityRemoved, sizeof(double));
	for (const FAABeltNode& Node : Nodes)
	{
		const uint8 Flags = (Node.bAlive ? 1 : 0) | (Node.bBlocked ? 2 : 0) | (static_cast<uint8>(Node.Kind) << 2);
		HashBeltValue(Hash, &Flags, 1);
		HashBeltValue(Hash, &Node.NextIn, sizeof(int32));
		HashBeltValue(Hash, &Node.NextOut, sizeof(int32));
		HashBeltValue(Hash, &Node.FreeTime, sizeof(double));
		const int32 Count = Node.Buffer.Num();
		HashBeltValue(Hash, &Count, sizeof(int32));
		for (const FAABeltItem& Item : Node.Buffer)
		{
			HashItem(Hash, Item);
		}
	}
	for (const FAABelt& Belt : Belts)
	{
		const uint8 Alive = Belt.bAlive ? 1 : 0;
		HashBeltValue(Hash, &Alive, 1);
		HashBeltValue(Hash, &Belt.Count, sizeof(int32));
		HashBeltValue(Hash, &Belt.LastEntryTime, sizeof(double));
		HashBeltValue(Hash, &Belt.FullUntil, sizeof(double));
		if (Belt.CrossSection > 0.0 || Belt.bHasPath)  // so belts added the old way hash as they did before
		{
			HashBeltValue(Hash, &Belt.CrossSection, sizeof(double));
			HashBeltValue(Hash, &Belt.MetresPerMinute, sizeof(double));
			HashBeltValue(Hash, &Belt.MaxLotTemperature, sizeof(double));
			HashBeltValue(Hash, &Belt.HeatUAPerMetre, sizeof(double));
			const uint8 HasPath = Belt.bHasPath ? 1 : 0;
			HashBeltValue(Hash, &HasPath, 1);
			HashBeltValue(Hash, &Belt.PathFrom, sizeof(FIntVector));
			HashBeltValue(Hash, &Belt.PathTo, sizeof(FIntVector));
		}
		for (int32 Index = 0; Index < Belt.Count; ++Index)
		{
			HashItem(Hash, Belt.GetItem(Index));
		}
	}
	return Hash;
}

// ---------------------------------------------------------------------------------------------
// Save and load
// ---------------------------------------------------------------------------------------------

bool FAABeltSystem::Serialize(FArchive& Ar)
{
	const bool bLoading = Ar.IsLoading();
	const auto Fail = [this]()
	{
		Init(1.0);
		return false;
	};

	double SavedSlotLength = SlotLength;
	int32 SavedComponentCount = ComponentCount;
	Ar << SavedSlotLength << SavedComponentCount;
	if (bLoading)
	{
		if (Ar.IsError() || !AALimits::InRange(SavedSlotLength, AALimits::MinSlotLength, AALimits::MaxSlotLength) ||
			SavedComponentCount < 1 || SavedComponentCount > AALimits::MaxComponents)
		{
			return Fail();
		}
		Init(SavedSlotLength);
		ComponentCount = SavedComponentCount;
	}
	// The item table, if the belts were given one (it may be empty).
	{
		bool bItemsOk = true;
		ItemTable.Serialize(Ar, ComponentCount, bItemsOk);
		if (bLoading && (!bItemsOk || Ar.IsError()))
		{
			return Fail();
		}
	}
	Ar << Time << NextSerial << LotsPushed << LotsPopped << LotsRemoved << QuantityPushed << QuantityPopped << QuantityRemoved;
	if (bLoading && (Ar.IsError() || !(Time >= 0.0) || !FMath::IsFinite(Time) || LotsPushed < 0 || LotsPopped < 0 || LotsRemoved < 0 ||
		static_cast<uint64>(LotsPushed) != NextSerial || !(QuantityPushed >= 0.0) || !FMath::IsFinite(QuantityPushed) ||
		!(QuantityPopped >= 0.0) || !FMath::IsFinite(QuantityPopped) || !(QuantityRemoved >= 0.0) || !FMath::IsFinite(QuantityRemoved)))
	{
		return Fail();
	}

	int32 NodeCount = Nodes.Num();
	int32 BeltCount = Belts.Num();
	Ar << NodeCount << BeltCount;
	if (bLoading)
	{
		if (Ar.IsError() || NodeCount < 0 || NodeCount > (1 << 24) || BeltCount < 0 || BeltCount > (1 << 24) ||
			!AASim::CountFitsInArchive(Ar, NodeCount, 40) || !AASim::CountFitsInArchive(Ar, BeltCount, 48))
		{
			return Fail();
		}
		Nodes.SetNum(NodeCount);
		Belts.SetNum(BeltCount);
	}

	for (FAABeltNode& Node : Nodes)
	{
		uint8 Kind = static_cast<uint8>(Node.Kind);
		Ar << Kind << Node.bAlive << Node.NextIn << Node.NextOut << Node.BufferCapacity << Node.bBlocked << Node.FreeTime;
		if (!SerializeIndexList(Ar, Node.In, BeltCount) || !SerializeIndexList(Ar, Node.Out, BeltCount))
		{
			return bLoading ? Fail() : false;
		}
		int32 Waiting = Node.Buffer.Num();
		Ar << Waiting;
		if (bLoading)
		{
			const bool bTurnsOk = Node.NextIn >= 0 && Node.NextIn < FMath::Max(Node.In.Num(), 1) && Node.NextOut >= 0 && Node.NextOut < FMath::Max(Node.Out.Num(), 1);
			// Only inputs and outputs hold lots, and never more than their capacity.
			const bool bHolds = Kind == static_cast<uint8>(EAABeltNodeKind::Input) || Kind == static_cast<uint8>(EAABeltNodeKind::Output);
			if (Ar.IsError() || Kind > static_cast<uint8>(EAABeltNodeKind::Merger) || Waiting < 0 ||
				Node.BufferCapacity < 1 || Node.BufferCapacity > AALimits::MaxBufferCapacity || Waiting > (bHolds ? Node.BufferCapacity : 0) ||
				!bTurnsOk || !FMath::IsFinite(Node.FreeTime) || !AASim::CountFitsInArchive(Ar, Waiting, 24))
			{
				return Fail();
			}
			Node.Kind = static_cast<EAABeltNodeKind>(Kind);
			Node.Buffer.SetNum(Waiting);
		}
		for (FAABeltItem& Item : Node.Buffer)
		{
			if (!SerializeItem(Ar, Item, NextSerial, ComponentCount, ItemTable.Num()) && bLoading)
			{
				return Fail();
			}
		}
	}

	int64 LoadedSlots = 0;
	for (FAABelt& Belt : Belts)
	{
		Ar << Belt.bAlive << Belt.From << Belt.To << Belt.ItemsPerMinute << Belt.Length << Belt.NumSlots << Belt.Count;
		Ar << Belt.LastEntryTime << Belt.FullUntil;
		Ar << Belt.CrossSection << Belt.MetresPerMinute << Belt.MaxLotTemperature << Belt.HeatUAPerMetre << Belt.bHasPath << Belt.PathFrom << Belt.PathTo;
		if (bLoading)
		{
			const bool bEndsOk = !Belt.bAlive || (Nodes.IsValidIndex(Belt.From) && Nodes.IsValidIndex(Belt.To));
			// A belt by volume has a usable tier and the speed its tier gives; one added the old way has none of it.
			FAABeltTier Tier;
			Tier.CrossSection = Belt.CrossSection;
			Tier.Speed = Belt.MetresPerMinute;
			Tier.MaxLotTemperature = Belt.MaxLotTemperature;
			Tier.HeatUAPerMetre = Belt.HeatUAPerMetre;
			const bool bTierOk = Belt.CrossSection == 0.0
				? (Belt.MetresPerMinute == 0.0 && Belt.HeatUAPerMetre == 0.0 && AALimits::InRange(Belt.MaxLotTemperature, 0.0, AALimits::MaxTemperature))
				: (Tier.IsUsable() && Belt.ItemsPerMinute == Belt.MetresPerMinute / SlotLength);
			Belt.MaxLotVolume = Belt.CrossSection * SlotLength;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				const int64 Span = static_cast<int64>(Belt.PathTo[Axis]) - Belt.PathFrom[Axis];
				if (Span > MAX_int32 || Span < -MAX_int32)
				{
					return Fail();
				}
			}
			if (Ar.IsError() || !bEndsOk || !bTierOk || Belt.NumSlots < 1 || Belt.NumSlots > MaxSlotsPerBelt || Belt.Count < 0 || Belt.Count > Belt.NumSlots ||
				!AALimits::InRange(Belt.ItemsPerMinute, AALimits::MinBeltSpeed, AALimits::MaxBeltSpeed) || !(Belt.Length > 0.0) || !FMath::IsFinite(Belt.Length) ||
				!FMath::IsFinite(Belt.LastEntryTime) || !FMath::IsFinite(Belt.FullUntil) ||
				// A live belt has the slots its length gives it, and all belts together stay within the limit,
				// so a short save cannot ask for more memory than a world could have had.
				(Belt.bAlive && (Belt.NumSlots != SlotsForLength(Belt.Length, SlotLength) || (LoadedSlots += Belt.NumSlots) > AALimits::MaxTotalBeltSlots)))
			{
				return Fail();
			}
			Belt.First = 0;
			Belt.Items.Reset();
			if (Belt.bAlive)
			{
				Belt.Items.SetNum(Belt.NumSlots);
			}
			else if (Belt.Count != 0)
			{
				return Fail();
			}
		}
		// Saved front to back; where the ring happened to start does not matter.
		for (int32 Index = 0; Index < Belt.Count; ++Index)
		{
			FAABeltItem& Item = Belt.Items[(Belt.First + Index) % Belt.NumSlots];
			if (!SerializeItem(Ar, Item, NextSerial, ComponentCount, ItemTable.Num()) && bLoading)
			{
				return Fail();
			}
		}
	}
	if (bLoading)
	{
		bOrderDirty = true;
		TotalSlots = LoadedSlots;
		// Every lot that ever got on is still on, was taken off, or was handed back by RemoveBelt.
		// The same for their quantity, as far as sums of doubles go.
		const double QuantityOff = QuantityPushed - (QuantityPopped + QuantityRemoved + GetQuantityHeld());
		if (Ar.IsError() || !LinksAreConsistent() || LotsPushed != LotsPopped + LotsRemoved + CountLotsHeld() ||
			!(FMath::Abs(QuantityOff) <= 1.0e-9 * FMath::Max(1.0, QuantityPushed)))
		{
			return Fail();
		}
	}
	return !Ar.IsError();
}

bool FAABeltSystem::LinksAreConsistent() const
{
	// Every belt in a node's lists is a live belt that really ends (or starts) at that node, and
	// every live belt is in exactly one list at each of its ends.
	TArray<uint8> SeenIn;
	TArray<uint8> SeenOut;
	SeenIn.SetNumZeroed(Belts.Num());
	SeenOut.SetNumZeroed(Belts.Num());
	for (int32 NodeIndex = 0; NodeIndex < Nodes.Num(); ++NodeIndex)
	{
		const FAABeltNode& Node = Nodes[NodeIndex];
		for (const int32 BeltIndex : Node.In)
		{
			if (!Belts.IsValidIndex(BeltIndex) || !Belts[BeltIndex].bAlive || Belts[BeltIndex].To != NodeIndex || SeenIn[BeltIndex] != 0)
			{
				return false;
			}
			SeenIn[BeltIndex] = 1;
		}
		for (const int32 BeltIndex : Node.Out)
		{
			if (!Belts.IsValidIndex(BeltIndex) || !Belts[BeltIndex].bAlive || Belts[BeltIndex].From != NodeIndex || SeenOut[BeltIndex] != 0)
			{
				return false;
			}
			SeenOut[BeltIndex] = 1;
		}
	}
	for (int32 BeltIndex = 0; BeltIndex < Belts.Num(); ++BeltIndex)
	{
		const FAABelt& Belt = Belts[BeltIndex];
		if (Belt.bAlive && (SeenIn[BeltIndex] == 0 || SeenOut[BeltIndex] == 0 || Belt.From == Belt.To))
		{
			return false;
		}
	}
	return true;
}
