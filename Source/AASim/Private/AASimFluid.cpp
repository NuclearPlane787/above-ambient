#include "AASimFluid.h"

#include "AASimJson.h"
#include "Async/ParallelFor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "AASimArchive.h"
#include "Serialization/Archive.h"

// ---------------------------------------------------------------------------------------------
// Fluid table
// ---------------------------------------------------------------------------------------------

bool FAAFluidTable::LoadFromJsonString(const FString& Json, FString& OutError, const FAAComponentTable* Components)
{
	Fluids.Reset();
	SpecificHeatScale = 1.0;

	// Compositions are written with component names; they are looked up here.
	FAAComponentTable DefaultComponents;
	if (Components == nullptr)
	{
		if (!DefaultComponents.LoadDefault(OutError))
		{
			return false;
		}
		Components = &DefaultComponents;
	}

	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	if (const FAAJsonValue* Scale = Root.Find(TEXT("scale")))
	{
		Scale->GetNumber(TEXT("specificHeat"), SpecificHeatScale);
	}
	if (!(SpecificHeatScale > 0.0))
	{
		OutError = TEXT("fluids: the specific heat scale must be positive");
		return false;
	}
	const FAAJsonValue* List = Root.Find(TEXT("fluids"));
	if (List == nullptr || !List->IsArray() || List->Items.Num() == 0)
	{
		OutError = TEXT("fluids: 'fluids' must be a non-empty array");
		return false;
	}
	for (const FAAJsonValue& Entry : List->Items)
	{
		FAAFluid Fluid;
		if (!Entry.GetString(TEXT("name"), Fluid.Name) || !Entry.GetNumber(TEXT("density"), Fluid.Density) ||
			!Entry.GetNumber(TEXT("specificHeat"), Fluid.SpecificHeat))
		{
			OutError = FString::Printf(TEXT("fluids: entry %d needs name, density and specificHeat"), Fluids.Num());
			Fluids.Reset();
			return false;
		}
		Fluid.SpecificHeat *= SpecificHeatScale;
		// Optional: melting and boiling points with their latent heats (scaled like specific heat).
		if (Entry.GetNumber(TEXT("meltingPoint"), Fluid.MeltingPoint))
		{
			Entry.GetNumber(TEXT("latentHeatFusion"), Fluid.LatentHeatFusion);
			Fluid.LatentHeatFusion *= SpecificHeatScale;
		}
		if (Entry.GetNumber(TEXT("boilingPoint"), Fluid.BoilingPoint))
		{
			Entry.GetNumber(TEXT("latentHeatVaporisation"), Fluid.LatentHeatVaporisation);
			Fluid.LatentHeatVaporisation *= SpecificHeatScale;
		}

		// "composition": { "<component name>": amount, ... }. Fluid always has one (spec 003a).
		TArray<FAACompositionPart, TInlineAllocator<4>> Amounts;
		const FAAJsonValue* Composition = Entry.Find(TEXT("composition"));
		bool bCompositionOk = Composition != nullptr && Composition->IsObject() && Composition->Items.Num() > 0;
		for (int32 Index = 0; bCompositionOk && Index < Composition->Items.Num(); ++Index)
		{
			const int32 Component = Components->Find(*Composition->Keys[Index]);
			const FAAJsonValue& Amount = Composition->Items[Index];
			bCompositionOk = Component >= 0 && Amount.IsNumber() && Amount.Number > 0.0 && FMath::IsFinite(Amount.Number);
			Amounts.Add(FAACompositionPart{ Component, Amount.Number });
		}
		if (!bCompositionOk)
		{
			OutError = FString::Printf(TEXT("fluids: '%s' needs a 'composition' of known components with positive amounts"), *Fluid.Name);
			Fluids.Reset();
			return false;
		}
		Fluid.Composition = FAAComposition::Make(Amounts);

		if (Find(*Fluid.Name) >= 0 || Add(Fluid) < 0)
		{
			OutError = FString::Printf(TEXT("fluids: '%s' is a duplicate or has unusable values"), *Fluid.Name);
			Fluids.Reset();
			return false;
		}
	}
	return true;
}

bool FAAFluidTable::LoadFromFile(const FString& Path, FString& OutError, const FAAComponentTable* Components)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	if (!LoadFromJsonString(Text, OutError, Components))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}

bool FAAFluidTable::LoadDefault(FString& OutError)
{
	return LoadFromFile(FPaths::Combine(AASim::GetDataDir(), TEXT("fluids.json")), OutError);
}

int32 FAAFluidTable::Add(const FAAFluid& Fluid)
{
	const bool bUsable = AALimits::InRange(Fluid.Density, AALimits::MinDensity, AALimits::MaxDensity) &&
		AALimits::InRange(Fluid.SpecificHeat, AALimits::MinSpecificHeat, AALimits::MaxSpecificHeat) &&
		// No melting point and no latent heat of fusion, or a melting point with a latent heat above 0;
		// the same for boiling; and a fluid that has both boils above where it melts.
		(Fluid.MeltingPoint == 0.0 ? Fluid.LatentHeatFusion == 0.0
			: (AALimits::InRange(Fluid.MeltingPoint, AALimits::MinMeltingPoint, AALimits::MaxTemperature) && Fluid.LatentHeatFusion > 0.0 && Fluid.LatentHeatFusion <= AALimits::MaxLatentHeat)) &&
		(Fluid.BoilingPoint == 0.0 ? Fluid.LatentHeatVaporisation == 0.0
			: (AALimits::InRange(Fluid.BoilingPoint, AALimits::MinMeltingPoint, AALimits::MaxTemperature) && Fluid.LatentHeatVaporisation > 0.0 && Fluid.LatentHeatVaporisation <= AALimits::MaxLatentHeat)) &&
		(Fluid.MeltingPoint == 0.0 || Fluid.BoilingPoint == 0.0 || Fluid.BoilingPoint > Fluid.MeltingPoint) &&
		// Fluid above zero volume must have a valid composition, so a fluid must come with one.
		!Fluid.Composition.IsEmpty() && Fluid.Composition.IsValid();
	return bUsable ? Fluids.Add(Fluid) : -1;
}

int32 FAAFluidTable::Find(const TCHAR* Name) const
{
	for (int32 Index = 0; Index < Fluids.Num(); ++Index)
	{
		if (Fluids[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Index;
		}
	}
	return -1;
}

// ---------------------------------------------------------------------------------------------
// Max-flow on a small graph (Dinic's algorithm)
// ---------------------------------------------------------------------------------------------

namespace
{
	/** Flows below this (m3/min) count as nothing. */
	constexpr double FlowEpsilon = 1.0e-9;
	/** Heights closer than this (m) count as equal. */
	constexpr double HeadEpsilon = 1.0e-9;
	/** Head of a node that no fluid can reach. */
	constexpr double NoHead = -1.0e300;
	constexpr int32 MaxAdvectSubsteps = 4096;

	bool IsUsable(double Value) { return FMath::IsFinite(Value); }

	// ---- Phase change (spec 003a, stage G) ----
	// The fluid's heat is counted as an "equivalent temperature": its enthalpy over its specific
	// heat, which is the true temperature less L/c for the part that is frozen. Mixing and moving
	// fluid is linear in it, so the flows work with it and it is turned back into a temperature and
	// a frozen part afterwards. For liquid at or above the melting point it IS the temperature.

	/** Kelvin-equivalents of the whole latent heat of fusion: L / c. 0 for a fluid that does not freeze. */
	double FreezeSpan(const FAAFluid& Fluid)
	{
		return Fluid.MeltingPoint > 0.0 ? Fluid.LatentHeatFusion / Fluid.SpecificHeat : 0.0;
	}

	double ToEquivalent(const FAAFluid& Fluid, double Temperature, double Frozen)
	{
		return (Fluid.MeltingPoint > 0.0 && Frozen > 0.0) ? Temperature - Frozen * FreezeSpan(Fluid) : Temperature;
	}

	void FromEquivalent(const FAAFluid& Fluid, double Equivalent, double& OutTemperature, double& OutFrozen)
	{
		OutTemperature = Equivalent;
		OutFrozen = 0.0;
		if (!(Fluid.MeltingPoint > 0.0) || Equivalent >= Fluid.MeltingPoint)
		{
			return;  // liquid
		}
		const double Span = FreezeSpan(Fluid);
		if (Equivalent <= Fluid.MeltingPoint - Span)
		{
			OutTemperature = Equivalent + Span;  // all frozen, and colder than the melting point
			OutFrozen = 1.0;
		}
		else
		{
			OutTemperature = Fluid.MeltingPoint;  // freezing or thawing: the temperature holds
			OutFrozen = (Fluid.MeltingPoint - Equivalent) / Span;
		}
	}

	/** The state a fluid may be in: frozen part 0..1, none above the melting point, all of it below. */
	bool PhaseIsConsistent(const FAAFluid& Fluid, double Temperature, double Frozen)
	{
		if (!(Frozen >= 0.0 && Frozen <= 1.0))
		{
			return false;
		}
		if (!(Fluid.MeltingPoint > 0.0))
		{
			return Frozen == 0.0;
		}
		return Temperature > Fluid.MeltingPoint ? Frozen == 0.0 : (Temperature < Fluid.MeltingPoint ? Frozen == 1.0 : true);
	}


	/** The numbers a node may have: used when one is added and when a save is loaded. */
	bool NodeNumbersAreUsable(const FAAFluidNode& Node, double MaxTemperature = AALimits::MaxTemperature)
	{
		return AALimits::InRange(Node.Elevation, -AALimits::MaxElevation, AALimits::MaxElevation) &&
			AALimits::InRange(Node.Rate, 0.0, AALimits::MaxFlowRate) &&
			AALimits::InRange(Node.Head, 0.0, AALimits::MaxHead) &&
			AALimits::InRange(Node.Capacity, 0.0, AALimits::MaxFluidVolume) &&
			AALimits::InRange(Node.Volume, 0.0, Node.Capacity) &&
			AALimits::InRange(Node.Temperature, 0.0, MaxTemperature);
	}

	/**
	 * The numbers a pipe or pump may have. bNew: it is being added, and a volume of 0 asks for the
	 * volume to be worked out. A segment that exists always has a volume.
	 */
	bool SegmentNumbersAreUsable(const FAAFluidSegment& Segment, bool bNew)
	{
		return AALimits::InRange(Segment.Capacity, AALimits::MinPipeCapacity, AALimits::MaxFlowRate) &&
			AALimits::InRange(Segment.Length, AALimits::MinPipeLength, AALimits::MaxPipeLength) &&
			((bNew && Segment.Volume == 0.0) || AALimits::InRange(Segment.Volume, AALimits::MinPipeVolume, AALimits::MaxFluidVolume)) &&
			AALimits::InRange(Segment.PumpHead, 0.0, AALimits::MaxHead);
	}

	// The kinds of fluid the solver tells apart. An arc is marked with the kinds that may use it.
	constexpr uint8 KindSource = 1;  // made by a source
	constexpr uint8 KindTank = 2;    // drawn from a tank
	constexpr uint8 KindLoop = 4;    // turned round a closed loop by a pump

	struct FFlowGraph
	{
		struct FArc
		{
			int32 To;
			int32 Next;
			double Cap;
			double Flow;
		};

		TArray<FArc> Arcs;       // arc i and arc i^1 are a pair: forward and reverse
		TArray<int32> Head;
		TArray<int32> Level;
		TArray<int32> Iter;
		TArray<int32> Queue;
		TArray<int32> Path;      // arcs of the path being walked by Push
		TArray<uint8> PairKinds;  // per arc pair: the kinds of fluid that may use the forward arc
		TArray<double> TankFlow;  // per arc pair: how much of the flow on the forward arc is tank water
		uint8 Mode = KindLoop;    // the kind of fluid being routed now
		int32 BlockedNodeA = -1;  // nodes a search may not enter
		int32 BlockedNodeB = -1;
		int32 BlockedPair = -1;   // arc pair (index >> 1) a search may not use

		void Reset(int32 NumNodes)
		{
			Arcs.Reset();
			PairKinds.Reset();
			TankFlow.Reset();
			Mode = KindLoop;
			Head.Init(-1, NumNodes);
			Level.SetNumUninitialized(NumNodes);
			Iter.SetNumUninitialized(NumNodes);
			BlockedNodeA = BlockedNodeB = BlockedPair = -1;
		}

		int32 AddArc(int32 From, int32 To, double Cap, uint8 Kinds)
		{
			Arcs.Add(FArc{ To, Head[From], Cap, 0.0 });
			Head[From] = Arcs.Num() - 1;
			Arcs.Add(FArc{ From, Head[To], 0.0, 0.0 });
			Head[To] = Arcs.Num() - 1;
			PairKinds.Add(Kinds);
			TankFlow.Add(0.0);
			return Arcs.Num() - 2;
		}

		void ClearFlows()
		{
			for (FArc& Arc : Arcs)
			{
				Arc.Flow = 0.0;
			}
			for (double& Value : TankFlow)
			{
				Value = 0.0;
			}
		}

		/** Takes the source water out again and leaves the tank water where it is. */
		void ClearSourceFlows()
		{
			for (int32 Pair = 0; Pair < TankFlow.Num(); ++Pair)
			{
				Arcs[Pair * 2].Flow = TankFlow[Pair];
				Arcs[Pair * 2 + 1].Flow = 0.0 - TankFlow[Pair];
			}
		}

		/** Takes the tank water out again and leaves the source water where it is. */
		void ClearTankFlows()
		{
			for (int32 Pair = 0; Pair < TankFlow.Num(); ++Pair)
			{
				Arcs[Pair * 2].Flow -= TankFlow[Pair];
				Arcs[Pair * 2 + 1].Flow += TankFlow[Pair];
				TankFlow[Pair] = 0.0;
			}
		}

		/**
		 * How much more of the kind being routed fits along an arc. A forward arc has room up to
		 * its capacity, if this kind may use it. Going back along an arc takes flow off it, and
		 * only flow of the same kind can be taken off.
		 */
		FORCEINLINE double Room(int32 ArcIndex) const
		{
			const int32 Pair = ArcIndex >> 1;
			if ((ArcIndex & 1) == 0)
			{
				return (PairKinds[Pair] & Mode) != 0 ? Arcs[ArcIndex].Cap - Arcs[ArcIndex].Flow : 0.0;
			}
			const double OnIt = Arcs[ArcIndex ^ 1].Flow;
			return Mode == KindTank ? TankFlow[Pair] : (Mode == KindSource ? OnIt - TankFlow[Pair] : OnIt);
		}

		FORCEINLINE bool Usable(int32 ArcIndex) const
		{
			const FArc& Arc = Arcs[ArcIndex];
			return (ArcIndex >> 1) != BlockedPair && Arc.To != BlockedNodeA && Arc.To != BlockedNodeB &&
				Room(ArcIndex) > FlowEpsilon;
		}

		/** Breadth-first levels from S over arcs with room left. Returns whether T was reached. */
		bool BuildLevels(int32 S, int32 T)
		{
			for (int32& Value : Level)
			{
				Value = -1;
			}
			Queue.Reset();
			Queue.Add(S);
			Level[S] = 0;
			for (int32 Read = 0; Read < Queue.Num(); ++Read)
			{
				const int32 Node = Queue[Read];
				for (int32 ArcIndex = Head[Node]; ArcIndex != -1; ArcIndex = Arcs[ArcIndex].Next)
				{
					const int32 To = Arcs[ArcIndex].To;
					if (Level[To] < 0 && Usable(ArcIndex))
					{
						Level[To] = Level[Node] + 1;
						Queue.Add(To);
					}
				}
			}
			return T >= 0 && Level[T] >= 0;
		}

		/**
		 * Sends flow along one path from Node to T that follows the levels: as much as fits, at
		 * most Pushed. Returns what was sent, 0 if there is no path left. Walks with a list of its
		 * own instead of calling itself, so a pipe line of any length cannot overflow the stack.
		 */
		double Push(int32 Node, int32 T, double Pushed)
		{
			Path.Reset();
			for (;;)
			{
				if (Node == T)
				{
					double Sent = Pushed;
					for (const int32 ArcIndex : Path)
					{
						Sent = FMath::Min(Sent, Room(ArcIndex));
					}
					if (Sent > 0.0)
					{
						for (const int32 ArcIndex : Path)
						{
							Arcs[ArcIndex].Flow += Sent;
							Arcs[ArcIndex ^ 1].Flow -= Sent;
							if (Mode == KindTank)
							{
								TankFlow[ArcIndex >> 1] += (ArcIndex & 1) != 0 ? -Sent : Sent;
							}
						}
						return Sent;
					}
					return 0.0;
				}
				bool bWentOn = false;
				for (int32& ArcIndex = Iter[Node]; ArcIndex != -1; ArcIndex = Arcs[ArcIndex].Next)
				{
					const int32 To = Arcs[ArcIndex].To;
					if (Level[To] == Level[Node] + 1 && Usable(ArcIndex))
					{
						Path.Add(ArcIndex);
						Node = To;
						bWentOn = true;
						break;
					}
				}
				if (!bWentOn)
				{
					// A dead end. Back to the node before, which moves on to its next arc.
					if (Path.Num() == 0)
					{
						return 0.0;
					}
					const int32 Last = Path.Pop(EAllowShrinking::No);
					Node = Arcs[Last ^ 1].To;
					Iter[Node] = Arcs[Last].Next;
				}
			}
		}

		/** Adds as much flow from S to T as fits (at most Limit) on top of the flows already there. */
		double MaxFlow(int32 S, int32 T, double Limit = TNumericLimits<double>::Max())
		{
			double Total = 0.0;
			while (Limit - Total > FlowEpsilon && BuildLevels(S, T))
			{
				Iter = Head;
				while (Limit - Total > FlowEpsilon)
				{
					const double Sent = Push(S, T, Limit - Total);
					if (!(Sent > 0.0))
					{
						break;
					}
					Total += Sent;
				}
			}
			return Total;
		}
	};

	/** Solves sum over Demands of min(Demand, Level) = Target for Level. Demands must be sorted ascending. */
	double WaterLevel(const TArray<double>& SortedDemands, double Target)
	{
		double Below = 0.0;  // sum of the demands already fully met
		const int32 Count = SortedDemands.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double Level = (Target - Below) / static_cast<double>(Count - Index);
			if (Level <= SortedDemands[Index])
			{
				return FMath::Max(Level, 0.0);
			}
			Below += SortedDemands[Index];
		}
		return Count > 0 ? SortedDemands.Last() : 0.0;
	}

	/** A sink behind a bottleneck: what it already has, and what it asks for in all. */
	struct FBaseAndDemand
	{
		double Base;
		double Demand;
	};

	/**
	 * Solves sum over sinks of clamp(Level - Base, 0, Demand - Base) = Target for Level: the level
	 * to which Target more fills sinks that already hold Base each. Where the sum does not move
	 * (Target 0), the highest such level. With no base anywhere this is WaterLevel, and is
	 * worked out by it, so those results are the same bits as before bases existed.
	 */
	double WaterLevelAbove(const TArray<FBaseAndDemand>& Cut, double Target)
	{
		bool bAnyBase = false;
		for (const FBaseAndDemand& Entry : Cut)
		{
			bAnyBase |= Entry.Base > 0.0;
		}
		if (!bAnyBase)
		{
			TArray<double> Sorted;
			for (const FBaseAndDemand& Entry : Cut)
			{
				Sorted.Add(Entry.Demand);
			}
			Sorted.Sort();
			return WaterLevel(Sorted, Target);
		}

		// The sum is a chain of straight pieces: it starts to rise by one more unit per unit of
		// level at each Base, and by one less at each Demand.
		struct FBend
		{
			double At;
			int32 Slope;
		};
		TArray<FBend> Bends;
		double LowestBase = TNumericLimits<double>::Max();
		for (const FBaseAndDemand& Entry : Cut)
		{
			if (Entry.Demand > Entry.Base)
			{
				Bends.Add(FBend{ Entry.Base, 1 });
				Bends.Add(FBend{ Entry.Demand, -1 });
				LowestBase = FMath::Min(LowestBase, Entry.Base);
			}
		}
		if (Bends.Num() == 0)
		{
			return 0.0;  // nobody here wants more
		}
		if (!(Target > 0.0))
		{
			return LowestBase;
		}
		Bends.Sort([](const FBend& A, const FBend& B) { return A.At != B.At ? A.At < B.At : A.Slope > B.Slope; });
		double Level = Bends[0].At;
		double Sum = 0.0;
		int32 Slope = 0;
		for (const FBend& Bend : Bends)
		{
			const double SumThere = Sum + Slope * (Bend.At - Level);
			if (Slope > 0 && SumThere >= Target)
			{
				return Level + (Target - Sum) / Slope;
			}
			Sum = SumThere;
			Level = Bend.At;
			Slope += Bend.Slope;
		}
		return Level;  // more than they all ask for: the highest demand
	}

	void HashValue(uint64& Hash, const void* Data, int32 NumBytes)
	{
		const uint8* Bytes = static_cast<const uint8*>(Data);
		for (int32 Index = 0; Index < NumBytes; ++Index)
		{
			Hash ^= Bytes[Index];
			Hash *= 1099511628211ull;
		}
	}

	/**
	 * FAAComposition::Mix for fluid, with one rule on top: the same thing poured into the same thing
	 * is still exactly that thing. (The weighted average of two equal compositions can differ from
	 * both in the last bit.) Most networks carry one composition throughout, and this keeps it fixed.
	 */
	FAAComposition MixFluid(const FAAComposition& A, double QuantityA, const FAAComposition& B, double QuantityB)
	{
		if (A.Equals(B))
		{
			return A;
		}
		return FAAComposition::Mix(A, QuantityA, B, QuantityB);
	}
}

// ---------------------------------------------------------------------------------------------
// Building
// ---------------------------------------------------------------------------------------------

void FAAFluidSystem::Init(const FAAFluidTable& InFluids)
{
	Fluids = InFluids;
	Nodes.Reset();
	Segments.Reset();
	Networks.Reset();
	bTopologyDirty = true;
	VolumeProduced = VolumeConsumed = 0.0;
	EnergyProduced = EnergyConsumed = EnergyExchanged = 0.0;
	VolumeRemoved = EnergyRemoved = 0.0;
	EnergyTraced = VolumeVented = EnergyVented = 0.0;
	HighestMeltingPoint = 0.0;
	LowestBoilingPoint = 1.0e300;
	for (int32 Index = 0; Index < Fluids.Num(); ++Index)
	{
		HighestMeltingPoint = FMath::Max(HighestMeltingPoint, Fluids[Index].MeltingPoint);
		if (Fluids[Index].BoilingPoint > 0.0)
		{
			LowestBoilingPoint = FMath::Min(LowestBoilingPoint, Fluids[Index].BoilingPoint);
		}
	}
	bAnyTrace = bAnyBlocked = false;
	SolveCount = CacheHitCount = 0;
	StepCount = 0;
	bCustomCompositions = false;
	ComponentCount = AALimits::MaxComponents;  // as everything else: back to the start
}

bool FAAFluidSystem::SetComponentCount(int32 Count)
{
	if (Count < 1 || Count > AALimits::MaxComponents)
	{
		return false;
	}
	for (int32 Index = 0; Index < Fluids.Num(); ++Index)
	{
		if (!Fluids[Index].Composition.IsValid(Count))
		{
			return false;
		}
	}
	for (const FAAFluidNode& Node : Nodes)
	{
		if (!Node.Composition.IsValid(Count) || !Node.OutComposition.IsValid(Count))
		{
			return false;
		}
	}
	for (const FAAFluidSegment& Segment : Segments)
	{
		if (!Segment.Composition.IsValid(Count))
		{
			return false;
		}
	}
	ComponentCount = Count;
	return true;
}

int32 FAAFluidSystem::AddNode(const FAAFluidNode& Node)
{
	if (Node.Fluid < 0 || Node.Fluid >= Fluids.Num() || !NodeNumbersAreUsable(Node))
	{
		return -1;
	}
	FAAFluidNode Copy = Node;
	Copy.bAlive = true;
	// A tank filled below its fluid's melting point holds ice at that temperature.
	Copy.Frozen = (Copy.Kind == EAAFluidNodeKind::Buffer && Fluids[Copy.Fluid].MeltingPoint > 0.0 && Copy.Temperature < Fluids[Copy.Fluid].MeltingPoint) ? 1.0 : 0.0;
	Copy.OutTemperature = Copy.Temperature;
	// Fluid always has a composition: its own, until SetNodeComposition says otherwise.
	Copy.Composition = Fluids[Node.Fluid].Composition;
	Copy.OutComposition = Copy.Composition;
	bTopologyDirty = true;
	return Nodes.Add(MoveTemp(Copy));
}

int32 FAAFluidSystem::AddJunction(int32 Fluid, double Elevation)
{
	FAAFluidNode Node;
	Node.Kind = EAAFluidNodeKind::Junction;
	Node.Fluid = Fluid;
	Node.Elevation = Elevation;
	return AddNode(Node);
}

int32 FAAFluidSystem::AddSource(int32 Fluid, double Elevation, double MaxRate, double OutletHead, double Temperature)
{
	FAAFluidNode Node;
	Node.Kind = EAAFluidNodeKind::Source;
	Node.Fluid = Fluid;
	Node.Elevation = Elevation;
	Node.Rate = MaxRate;
	Node.Head = OutletHead;
	Node.Temperature = Temperature;
	return AddNode(Node);
}

int32 FAAFluidSystem::AddSink(int32 Fluid, double Elevation, double Demand)
{
	FAAFluidNode Node;
	Node.Kind = EAAFluidNodeKind::Sink;
	Node.Fluid = Fluid;
	Node.Elevation = Elevation;
	Node.Rate = Demand;
	return AddNode(Node);
}

int32 FAAFluidSystem::AddBuffer(int32 Fluid, double Elevation, double Capacity, double InitialVolume, double Temperature, double OutletHead)
{
	FAAFluidNode Node;
	Node.Kind = EAAFluidNodeKind::Buffer;
	Node.Fluid = Fluid;
	Node.Elevation = Elevation;
	Node.Capacity = Capacity;
	Node.Volume = InitialVolume;
	Node.Head = OutletHead;
	Node.Temperature = Temperature;
	return AddNode(Node);
}

int32 FAAFluidSystem::AddSegment(const FAAFluidSegment& Segment)
{
	if (!IsNode(Segment.A) || !IsNode(Segment.B) || Segment.A == Segment.B || Nodes[Segment.A].Fluid != Nodes[Segment.B].Fluid ||
		!SegmentNumbersAreUsable(Segment, true))
	{
		return -1;
	}
	FAAFluidSegment Copy = Segment;
	Copy.bAlive = true;
	if (!(Copy.Volume > 0.0))
	{
		// As wide as it needs to be to carry its capacity at 2 m/s: area = (m3/min / 60) / 2.
		Copy.Volume = Copy.Capacity / 120.0 * Copy.Length;
		if (!AALimits::InRange(Copy.Volume, AALimits::MinPipeVolume, AALimits::MaxFluidVolume))
		{
			return -1;  // capacity and length are each allowed, but the pipe they make is not
		}
	}
	// New pipe is filled with fluid at the temperature of the end it was attached to first.
	Copy.Temperature = Nodes[Copy.A].Temperature;
	Copy.Frozen = (Fluids[Nodes[Copy.A].Fluid].MeltingPoint > 0.0 && Copy.Temperature < Fluids[Nodes[Copy.A].Fluid].MeltingPoint) ? 1.0 : 0.0;
	Copy.TraceWatts = 0.0;
	Copy.TraceSetpoint = 0.0;
	bAnyBlocked |= Copy.IsBlocked();
	Copy.Composition = Nodes[Copy.A].Composition;
	bTopologyDirty = true;
	return Segments.Add(MoveTemp(Copy));
}

int32 FAAFluidSystem::AddPipe(int32 NodeA, int32 NodeB, double Capacity, double Length, double Volume)
{
	FAAFluidSegment Segment;
	Segment.A = NodeA;
	Segment.B = NodeB;
	Segment.Capacity = Capacity;
	Segment.Length = Length;
	Segment.Volume = Volume;
	return AddSegment(Segment);
}

int32 FAAFluidSystem::AddPump(int32 NodeA, int32 NodeB, double MaxRate, double Head)
{
	FAAFluidSegment Segment;
	Segment.bPump = true;
	Segment.A = NodeA;
	Segment.B = NodeB;
	Segment.Capacity = MaxRate;
	Segment.Length = 1.0;  // the pump body
	Segment.PumpHead = Head;
	return AddSegment(Segment);
}

void FAAFluidSystem::RemoveSegment(int32 Segment)
{
	if (IsSegment(Segment))
	{
		// The fluid in the pipe goes with it, and is booked as removed.
		const FAAFluid& Fluid = Fluids[Nodes[Segments[Segment].A].Fluid];
		VolumeRemoved += Segments[Segment].Volume;
		EnergyRemoved += Fluid.Density * Fluid.SpecificHeat * Segments[Segment].Volume * ToEquivalent(Fluid, Segments[Segment].Temperature, Segments[Segment].Frozen);
		Segments[Segment].bAlive = false;
		Segments[Segment].Flow = 0.0;
		bTopologyDirty = true;
	}
}

void FAAFluidSystem::RemoveNode(int32 Node)
{
	if (!IsNode(Node))
	{
		return;
	}
	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		if (Segments[Index].bAlive && (Segments[Index].A == Node || Segments[Index].B == Node))
		{
			RemoveSegment(Index);
		}
	}
	if (Nodes[Node].Kind == EAAFluidNodeKind::Buffer)
	{
		// What the tank held goes with it.
		const FAAFluid& Fluid = Fluids[Nodes[Node].Fluid];
		VolumeRemoved += Nodes[Node].Volume;
		EnergyRemoved += Fluid.Density * Fluid.SpecificHeat * Nodes[Node].Volume * ToEquivalent(Fluid, Nodes[Node].Temperature, Nodes[Node].Frozen);
	}
	Nodes[Node].bAlive = false;
	Nodes[Node].Flow = Nodes[Node].Drain = Nodes[Node].Fill = 0.0;
	bTopologyDirty = true;
}

void FAAFluidSystem::SetNodeRate(int32 Node, double Rate)
{
	if (IsNode(Node) && AALimits::InRange(Rate, 0.0, AALimits::MaxFlowRate))
	{
		Nodes[Node].Rate = Rate;
	}
}

void FAAFluidSystem::SetNodeEnabled(int32 Node, bool bEnabled)
{
	if (IsNode(Node))
	{
		Nodes[Node].bEnabled = bEnabled;
	}
}

bool FAAFluidSystem::SetNodeComposition(int32 Node, const FAAComposition& Composition)
{
	// Fluid above zero volume must have a valid composition (the rule for lots), so a node can be
	// given another composition but never none.
	if (!IsNode(Node) || Composition.IsEmpty() || !Composition.IsValid(ComponentCount))
	{
		return false;
	}
	Nodes[Node].Composition = Composition;
	bCustomCompositions |= !Composition.Equals(Fluids[Nodes[Node].Fluid].Composition);
	return true;
}

double FAAFluidSystem::GetSegmentHeightChange(int32 Segment) const
{
	if (!IsSegment(Segment))
	{
		return 0.0;
	}
	return Nodes[Segments[Segment].B].Elevation - Nodes[Segments[Segment].A].Elevation;
}

// ---------------------------------------------------------------------------------------------
// Networks
// ---------------------------------------------------------------------------------------------

void FAAFluidSystem::RebuildNetworks()
{
	Networks.Reset();
	bTopologyDirty = false;

	// Segments attached to each node.
	TArray<TArray<int32, TInlineAllocator<4>>> Attached;
	Attached.SetNum(Nodes.Num());
	for (int32 Index = 0; Index < Segments.Num(); ++Index)
	{
		FAAFluidSegment& Segment = Segments[Index];
		Segment.Network = -1;
		if (Segment.bAlive)
		{
			Attached[Segment.A].Add(Index);
			Attached[Segment.B].Add(Index);
		}
	}
	for (FAAFluidNode& Node : Nodes)
	{
		Node.Network = -1;
	}

	// Flood from each node not yet in a network, lowest index first, so numbering is repeatable.
	TArray<int32> Stack;
	for (int32 Start = 0; Start < Nodes.Num(); ++Start)
	{
		if (!Nodes[Start].bAlive || Nodes[Start].Network >= 0)
		{
			continue;
		}
		const int32 NetworkIndex = Networks.AddDefaulted();
		FNetwork& Network = Networks[NetworkIndex];
		Stack.Reset();
		Stack.Add(Start);
		Nodes[Start].Network = NetworkIndex;
		while (Stack.Num() > 0)
		{
			const int32 Node = Stack.Pop(EAllowShrinking::No);
			Network.Nodes.Add(Node);
			for (const int32 SegmentIndex : Attached[Node])
			{
				FAAFluidSegment& Segment = Segments[SegmentIndex];
				if (Segment.Network < 0)
				{
					Segment.Network = NetworkIndex;
					Network.Segments.Add(SegmentIndex);
				}
				const int32 Other = Segment.A == Node ? Segment.B : Segment.A;
				if (Nodes[Other].Network < 0)
				{
					Nodes[Other].Network = NetworkIndex;
					Stack.Add(Other);
				}
			}
		}
		Network.Nodes.Sort();
		Network.Segments.Sort();

		// Fixed until the layout changes: each node's place in its network, and the most it could
		// pass on through its pipes whatever it wants.
		Network.PipeRoom.SetNumZeroed(Network.Nodes.Num());
		for (int32 Local = 0; Local < Network.Nodes.Num(); ++Local)
		{
			Nodes[Network.Nodes[Local]].LocalIndex = Local;
		}
		for (const int32 SegmentIndex : Network.Segments)
		{
			const FAAFluidSegment& Segment = Segments[SegmentIndex];
			Network.PipeRoom[Nodes[Segment.A].LocalIndex] += Segment.Capacity;
			Network.PipeRoom[Nodes[Segment.B].LocalIndex] += Segment.Capacity;
		}
	}
}

int32 FAAFluidSystem::NumNetworks()
{
	if (bTopologyDirty)
	{
		RebuildNetworks();
	}
	return Networks.Num();
}

int32 FAAFluidSystem::GetNetworkOf(int32 Node)
{
	if (bTopologyDirty)
	{
		RebuildNetworks();
	}
	return IsNode(Node) ? Nodes[Node].Network : -1;
}

// ---------------------------------------------------------------------------------------------
// Solving one network
// ---------------------------------------------------------------------------------------------

void FAAFluidSystem::GatherInputs(const FNetwork& Network, double DtSeconds, TArray<double>& Inputs,
	double* Supply, double* Demand, double* DrainCap, double* FillCap) const
{
	const int32 NumLocal = Network.Nodes.Num();
	const double PerMinute = 60.0 / DtSeconds;  // m3 this tick -> m3/min
	Inputs.Reset(NumLocal * 2 + 1);
	Inputs.Add(DtSeconds);
	for (int32 Local = 0; Local < NumLocal; ++Local)
	{
		const FAAFluidNode& Node = Nodes[Network.Nodes[Local]];
		double NodeSupply = 0.0;
		double NodeDemand = 0.0;
		double NodeDrain = 0.0;
		double NodeFill = 0.0;
		switch (Node.Kind)
		{
		case EAAFluidNodeKind::Source:
			NodeSupply = Node.bEnabled ? FMath::Min(Node.Rate, Network.PipeRoom[Local]) : 0.0;
			break;
		case EAAFluidNodeKind::Sink:
			NodeDemand = Node.bEnabled ? FMath::Min(Node.Rate, Network.PipeRoom[Local]) : 0.0;
			break;
		case EAAFluidNodeKind::Buffer:
			NodeDrain = Node.Frozen > 0.5 ? 0.0 : FMath::Min(Node.Volume * PerMinute, Network.PipeRoom[Local]);  // more than half frozen: it gives nothing
			NodeFill = FMath::Min(FMath::Max(Node.Capacity - Node.Volume, 0.0) * PerMinute, Network.PipeRoom[Local]);
			break;
		default:
			break;
		}
		if (Supply != nullptr)
		{
			Supply[Local] = NodeSupply;
			Demand[Local] = NodeDemand;
			DrainCap[Local] = NodeDrain;
			FillCap[Local] = NodeFill;
		}
		Inputs.Add(NodeSupply + NodeDemand + NodeDrain);
		// A source that is switched on gives head even while it makes nothing, so the switch is an input too.
		Inputs.Add(Node.Kind == EAAFluidNodeKind::Source ? (Node.bEnabled ? 1.0 : 0.0) : NodeFill);
	}
	// A segment that is blocked by ice carries nothing, so which ones are blocked is an input too.
	for (int32 Slot = 0; bAnyBlocked && Slot < Network.Segments.Num(); ++Slot)
	{
		if (Segments[Network.Segments[Slot]].IsBlocked())
		{
			Inputs.Add(-(Slot + 1.0));
		}
	}
}

// Reads and writes only the nodes and segments of its own network, so different networks can
// be solved on different threads at the same time.
void FAAFluidSystem::SolveNetwork(FNetwork& Network, double DtSeconds)
{
	const int32 NumLocal = Network.Nodes.Num();

	// What the solve depends on, besides the layout (a layout change rebuilds the networks).
	TArray<double, TInlineAllocator<64>> Supply;   // sources: what they can make
	TArray<double, TInlineAllocator<64>> Demand;   // sinks: what they ask for
	TArray<double, TInlineAllocator<64>> DrainCap; // buffers: what they can give
	TArray<double, TInlineAllocator<64>> FillCap;  // buffers: what they can take
	Supply.SetNumZeroed(NumLocal);
	Demand.SetNumZeroed(NumLocal);
	DrainCap.SetNumZeroed(NumLocal);
	FillCap.SetNumZeroed(NumLocal);
	GatherInputs(Network, DtSeconds, Network.LastInputs, Supply.GetData(), Demand.GetData(), DrainCap.GetData(), FillCap.GetData());
	Network.bSolved = true;

	// ---- Rule 1: head ----
	// Head belongs to the fluid that has it, so it is worked out once for each kind of fluid:
	//  - source water gets its head from the sources that are making something;
	//  - tank water gets its head from the tanks that hold something;
	//  - fluid that a pump turns round a closed loop gets it from everything in the network.
	// Each kind may use a pipe only if its own head climbs it. With one head for all, a tank up
	// a hill would lend its height to water from a source at the bottom, which could then fill
	// the tank without a pump.
	using FHeads = TArray<double, TInlineAllocator<64>>;
	FHeads Elevation;
	FHeads HeadOfSources;
	FHeads HeadOfTanks;
	FHeads HeadOfLoops;
	Elevation.SetNumUninitialized(NumLocal);
	HeadOfSources.SetNumUninitialized(NumLocal);
	HeadOfTanks.SetNumUninitialized(NumLocal);
	HeadOfLoops.SetNumUninitialized(NumLocal);
	for (int32 Local = 0; Local < NumLocal; ++Local)
	{
		const FAAFluidNode& Node = Nodes[Network.Nodes[Local]];
		Elevation[Local] = Node.Elevation;
		// A plain junction has no head until a pipe brings it some (NoHead = nothing can reach it).
		const double Own = Node.Elevation + Node.Head;
		HeadOfSources[Local] = (Node.Kind == EAAFluidNodeKind::Source && Supply[Local] > FlowEpsilon) ? Own : NoHead;
		HeadOfTanks[Local] = (Node.Kind == EAAFluidNodeKind::Buffer && DrainCap[Local] > FlowEpsilon) ? Own : NoHead;
		const bool bPushes = (Node.Kind == EAAFluidNodeKind::Source && Node.bEnabled) || Node.Kind == EAAFluidNodeKind::Buffer;
		HeadOfLoops[Local] = bPushes ? Own : NoHead;
	}
	// What leaves a segment at its B end, for fluid arriving at A with HeadAtA. A pump lifts
	// whatever reaches it to its own height plus its pump head. For loops a pump always pushes
	// (pipes are full, so there is fluid at its inlet); for source and tank water only if that
	// water gets to the pump at all.
	const auto HeadFromA = [&Elevation](const FAAFluidSegment& Segment, int32 A, double HeadAtA, bool bPumpsAlwaysPush)
	{
		if (!Segment.bPump)
		{
			return HeadAtA;
		}
		return (bPumpsAlwaysPush || HeadAtA > NoHead) ? FMath::Max(HeadAtA, Elevation[A] + Segment.PumpHead) : NoHead;
	};
	// Head spreads through every pipe it can climb, until nothing changes. Each pass can only
	// raise heads, and they are bounded by the highest source, tank or pump, so this ends.
	const auto SpreadHead = [&](FHeads& Head, bool bPumpsAlwaysPush)
	{
		for (int32 Pass = 0; Pass <= NumLocal + 1; ++Pass)
		{
			bool bChanged = false;
			for (const int32 SegmentIndex : Network.Segments)
			{
				const FAAFluidSegment& Segment = Segments[SegmentIndex];
				if (Segment.IsBlocked())
				{
					continue;  // frozen shut: no head passes
				}
				const int32 A = Nodes[Segment.A].LocalIndex;
				const int32 B = Nodes[Segment.B].LocalIndex;
				const double FromA = HeadFromA(Segment, A, Head[A], bPumpsAlwaysPush);
				if (FromA >= Elevation[B] - HeadEpsilon && FromA > Head[B])
				{
					Head[B] = FromA;
					bChanged = true;
				}
				if (!Segment.bPump && Head[B] >= Elevation[A] - HeadEpsilon && Head[B] > Head[A])
				{
					Head[A] = Head[B];
					bChanged = true;
				}
			}
			if (!bChanged)
			{
				break;
			}
		}
	};
	SpreadHead(HeadOfSources, false);
	SpreadHead(HeadOfTanks, false);
	SpreadHead(HeadOfLoops, true);

	// ---- The flow graph: rule 2, capacity ----
	const int32 SuperSource = NumLocal;
	const int32 SuperSink = NumLocal + 1;
	FFlowGraph Graph;
	Graph.Reset(NumLocal + 2);

	struct FSegmentArcs
	{
		int32 Forward = -1;   // A to B
		int32 Backward = -1;  // B to A
	};
	TArray<FSegmentArcs, TInlineAllocator<256>> SegmentArcs;
	SegmentArcs.SetNum(Network.Segments.Num());
	for (int32 Slot = 0; Slot < Network.Segments.Num(); ++Slot)
	{
		const FAAFluidSegment& Segment = Segments[Network.Segments[Slot]];
		const int32 A = Nodes[Segment.A].LocalIndex;
		const int32 B = Nodes[Segment.B].LocalIndex;
		// Which kinds of fluid may go from A to B, and from B to A.
		uint8 Forward = 0;
		Forward |= HeadFromA(Segment, A, HeadOfSources[A], false) >= Elevation[B] - HeadEpsilon ? KindSource : 0;
		Forward |= HeadFromA(Segment, A, HeadOfTanks[A], false) >= Elevation[B] - HeadEpsilon ? KindTank : 0;
		Forward |= HeadFromA(Segment, A, HeadOfLoops[A], true) >= Elevation[B] - HeadEpsilon ? KindLoop : 0;
		if (Forward != 0 && !Segment.IsBlocked())
		{
			SegmentArcs[Slot].Forward = Graph.AddArc(A, B, Segment.Capacity, Forward);
		}
		if (!Segment.bPump && !Segment.IsBlocked())
		{
			uint8 Backward = 0;
			Backward |= HeadOfSources[B] >= Elevation[A] - HeadEpsilon ? KindSource : 0;
			Backward |= HeadOfTanks[B] >= Elevation[A] - HeadEpsilon ? KindTank : 0;
			Backward |= HeadOfLoops[B] >= Elevation[A] - HeadEpsilon ? KindLoop : 0;
			if (Backward != 0)
			{
				SegmentArcs[Slot].Backward = Graph.AddArc(B, A, Segment.Capacity, Backward);
			}
		}
	}

	TArray<int32, TInlineAllocator<64>> SupplyArc;
	TArray<int32, TInlineAllocator<64>> DemandArc;
	TArray<int32, TInlineAllocator<64>> DrainArc;
	TArray<int32, TInlineAllocator<64>> FillArc;
	SupplyArc.Init(-1, NumLocal);
	DemandArc.Init(-1, NumLocal);
	DrainArc.Init(-1, NumLocal);
	FillArc.Init(-1, NumLocal);
	TArray<int32, TInlineAllocator<32>> Sinks;  // local indices of sinks that ask for something
	for (int32 Local = 0; Local < NumLocal; ++Local)
	{
		const FAAFluidNode& Node = Nodes[Network.Nodes[Local]];
		if (Node.Kind == EAAFluidNodeKind::Source && Supply[Local] > FlowEpsilon)
		{
			SupplyArc[Local] = Graph.AddArc(SuperSource, Local, Supply[Local], KindSource);
		}
		else if (Node.Kind == EAAFluidNodeKind::Sink && Demand[Local] > FlowEpsilon)
		{
			DemandArc[Local] = Graph.AddArc(Local, SuperSink, Demand[Local], KindSource | KindTank);
			Sinks.Add(Local);
		}
		else if (Node.Kind == EAAFluidNodeKind::Buffer)
		{
			// A tank gives tank water and takes source water: tanks do not feed other tanks.
			DrainArc[Local] = Graph.AddArc(SuperSource, Local, DrainCap[Local], KindTank);
			FillArc[Local] = Graph.AddArc(Local, SuperSink, FillCap[Local], KindSource);
		}
	}

	// ---- Rule 3: consumers first, fair shares; sources before tanks ----
	// Total[Slot] is what sink Slot gets in all: FromSources[Slot] + FromTanks[Slot]. First the
	// source water is shared out, then the tank water on top of it. Each time the shares are
	// max-min fair: everyone gets the same total, except that a sink asking for less gets what
	// it asks for, and one that this kind of fluid cannot reach, or can reach only through a
	// bottleneck, gets what gets through.
	TArray<double, TInlineAllocator<32>> Total;
	TArray<double, TInlineAllocator<32>> Base;
	TArray<double, TInlineAllocator<32>> FromSources;
	TArray<double, TInlineAllocator<32>> FromTanks;
	TArray<uint8, TInlineAllocator<32>> Frozen;
	TArray<FBaseAndDemand> Cut;
	Total.SetNumZeroed(Sinks.Num());
	FromSources.SetNumZeroed(Sinks.Num());
	FromTanks.SetNumZeroed(Sinks.Num());
	// Tanks take nothing while the sinks are being served.
	for (int32 Local = 0; Local < NumLocal; ++Local)
	{
		if (FillArc[Local] >= 0)
		{
			Graph.Arcs[FillArc[Local]].Cap = 0.0;
		}
	}
	const auto ShareOut = [&](uint8 Kind)
	{
		Graph.Mode = Kind;
		const auto ClearThisKind = [&Graph, Kind]()
		{
			if (Kind == KindTank)
			{
				Graph.ClearTankFlows();
			}
			else
			{
				Graph.ClearSourceFlows();
			}
		};
		const auto DemandCap = [&](int32 Slot) -> double& { return Graph.Arcs[DemandArc[Sinks[Slot]]].Cap; };
		// What the other kind of fluid has brought stays; this kind is shared out afresh on top.
		TArray<double, TInlineAllocator<32>>& Mine = Kind == KindTank ? FromTanks : FromSources;
		Base = Kind == KindTank ? FromSources : FromTanks;
		Frozen.Reset();
		Frozen.SetNumZeroed(Sinks.Num());
		int32 NumFrozen = 0;

		for (int32 Round = 0; Round <= Sinks.Num() && NumFrozen < Sinks.Num(); ++Round)
		{
			// The level every unfrozen sink is offered. Start with "all they ask for".
			double Level = 0.0;
			for (int32 Slot = 0; Slot < Sinks.Num(); ++Slot)
			{
				if (!Frozen[Slot])
				{
					Level = FMath::Max(Level, Demand[Sinks[Slot]]);
				}
			}

			// Lower the level until the network can deliver it. Each failed try names the
			// bottleneck (a minimum cut), and the level that fits through it is computed exactly.
			for (int32 Try = 0; Try < 64; ++Try)
			{
				double Wanted = 0.0;
				for (int32 Slot = 0; Slot < Sinks.Num(); ++Slot)
				{
					const double Target = Frozen[Slot] ? Total[Slot] : FMath::Max(Base[Slot], FMath::Min(Demand[Sinks[Slot]], Level));
					DemandCap(Slot) = Target;
					Wanted += Target - Base[Slot];
				}
				ClearThisKind();
				const double Delivered = Graph.MaxFlow(SuperSource, SuperSink);
				if (Delivered >= Wanted - FlowEpsilon * FMath::Max(1.0, static_cast<double>(Sinks.Num())))
				{
					break;
				}

				// Sinks the supply side can no longer reach are behind the bottleneck.
				Graph.BuildLevels(SuperSource, -1);
				double ThroughCut = Delivered;
				Cut.Reset();
				for (int32 Slot = 0; Slot < Sinks.Num(); ++Slot)
				{
					if (Graph.Level[Sinks[Slot]] >= 0)
					{
						ThroughCut -= DemandCap(Slot) - Base[Slot];
					}
					else if (Frozen[Slot])
					{
						ThroughCut -= Total[Slot] - Base[Slot];
					}
					else
					{
						Cut.Add(FBaseAndDemand{ Base[Slot], Demand[Sinks[Slot]] });
					}
				}
				if (Cut.Num() == 0)
				{
					break;
				}
				const double Lower = WaterLevelAbove(Cut, FMath::Max(ThroughCut, 0.0));
				if (!(Lower < Level))
				{
					break;
				}
				Level = Lower;
			}

			// A sink is settled if it got all it asked for, or if no more can reach it.
			Graph.BuildLevels(SuperSource, -1);
			int32 FrozenThisRound = 0;
			for (int32 Slot = 0; Slot < Sinks.Num(); ++Slot)
			{
				if (Frozen[Slot])
				{
					continue;
				}
				const double Asked = Demand[Sinks[Slot]];
				Total[Slot] = FMath::Max(Base[Slot], FMath::Min(Asked, Level));
				if (Asked <= Level || Graph.Level[Sinks[Slot]] < 0)
				{
					Frozen[Slot] = 1;
					++NumFrozen;
					++FrozenThisRound;
				}
			}
			if (FrozenThisRound == 0)
			{
				break;  // cannot happen with exact arithmetic; guards against a rounding stalemate
			}
		}

		// Deliver the shares.
		for (int32 Slot = 0; Slot < Sinks.Num(); ++Slot)
		{
			DemandCap(Slot) = Total[Slot];
		}
		ClearThisKind();
		Graph.MaxFlow(SuperSource, SuperSink);
		// What really arrived is what counts from here on (it can differ from the share by rounding).
		for (int32 Slot = 0; Slot < Sinks.Num(); ++Slot)
		{
			Total[Slot] = FMath::Min(Total[Slot], FMath::Max(Graph.Arcs[DemandArc[Sinks[Slot]]].Flow, Base[Slot]));
			Mine[Slot] = Total[Slot] - Base[Slot];
			DemandCap(Slot) = Total[Slot];
		}
	};
	if (Sinks.Num() > 0)
	{
		ShareOut(KindSource);
		ShareOut(KindTank);
		// If tanks gave anything, share the source water out once more, now that it is known what
		// the tanks bring: it then goes first to sinks that tank water cannot reach. Then the
		// tanks again, on top of that. (One round of this, not repeated until nothing changes.)
		double TankGave = 0.0;
		for (const double Amount : FromTanks)
		{
			TankGave += Amount;
		}
		if (TankGave > FlowEpsilon)
		{
			ShareOut(KindSource);
			ShareOut(KindTank);
		}
	}

	// What the sources can still make fills the tanks their water can reach.
	Graph.Mode = KindSource;
	for (int32 Local = 0; Local < NumLocal; ++Local)
	{
		if (FillArc[Local] >= 0)
		{
			Graph.Arcs[FillArc[Local]].Cap = FillCap[Local];
		}
	}
	Graph.MaxFlow(SuperSource, SuperSink);

	// ---- Rule 4: pumps circulate ----
	Graph.Mode = KindLoop;
	Graph.BlockedNodeA = SuperSource;
	Graph.BlockedNodeB = SuperSink;
	for (int32 Slot = 0; Slot < Network.Segments.Num(); ++Slot)
	{
		const FAAFluidSegment& Segment = Segments[Network.Segments[Slot]];
		const int32 Arc = SegmentArcs[Slot].Forward;
		if (!Segment.bPump || Arc < 0)
		{
			continue;
		}
		const double Spare = Graph.Arcs[Arc].Cap - Graph.Arcs[Arc].Flow;
		if (Spare > FlowEpsilon)
		{
			Graph.BlockedPair = Arc >> 1;
			const double Around = Graph.MaxFlow(Nodes[Segment.B].LocalIndex, Nodes[Segment.A].LocalIndex, Spare);
			Graph.Arcs[Arc].Flow += Around;
			Graph.Arcs[Arc ^ 1].Flow -= Around;
		}
	}
	Graph.BlockedNodeA = Graph.BlockedNodeB = Graph.BlockedPair = -1;

	// ---- Results ----
	const auto Clean = [](double Flow) { return FMath::Abs(Flow) > FlowEpsilon ? Flow : 0.0; };
	for (int32 Slot = 0; Slot < Network.Segments.Num(); ++Slot)
	{
		FAAFluidSegment& Segment = Segments[Network.Segments[Slot]];
		double Flow = 0.0;
		if (SegmentArcs[Slot].Forward >= 0)
		{
			Flow += Graph.Arcs[SegmentArcs[Slot].Forward].Flow;
		}
		if (SegmentArcs[Slot].Backward >= 0)
		{
			Flow -= Graph.Arcs[SegmentArcs[Slot].Backward].Flow;
		}
		Segment.Flow = Clean(Flow);
	}
	for (int32 Local = 0; Local < NumLocal; ++Local)
	{
		FAAFluidNode& Node = Nodes[Network.Nodes[Local]];
		Node.Flow = Node.Drain = Node.Fill = 0.0;
		if (SupplyArc[Local] >= 0)
		{
			Node.Flow = Clean(Graph.Arcs[SupplyArc[Local]].Flow);
		}
		else if (DemandArc[Local] >= 0)
		{
			Node.Flow = Clean(Graph.Arcs[DemandArc[Local]].Flow);
		}
		else if (DrainArc[Local] >= 0)
		{
			Node.Drain = Clean(Graph.Arcs[DrainArc[Local]].Flow);
			Node.Fill = Clean(Graph.Arcs[FillArc[Local]].Flow);
			Node.Flow = Node.Fill - Node.Drain;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Moving the fluid: volumes, heat and composition
// ---------------------------------------------------------------------------------------------

void FAAFluidSystem::Advect(double DtSeconds)
{
	// A pipe is a mixed volume, so no more than its own volume may pass through it in one go.
	// If the flow is faster than that, the tick is cut into equal parts.
	double MostTurnover = 0.0;
	const bool bAnyComposition = bCustomCompositions;  // otherwise every composition is its fluid's own and stays so
	// Fluid that is partly or wholly frozen: from here to the end of the function its Temperature
	// holds the equivalent temperature (see ToEquivalent), which mixes and moves like a temperature.
	// Segments are turned here, tanks where they are first mixed below.
	bool bSegmentsBelowAtStart = false;
	for (FAAFluidSegment& Segment : Segments)
	{
		if (Segment.bAlive)
		{
			MostTurnover = FMath::Max(MostTurnover, FMath::Abs(Segment.Flow) * DtSeconds / 60.0 / Segment.Volume);
			if (Segment.Frozen > 0.0)
			{
				Segment.Temperature = ToEquivalent(Fluids[Nodes[Segment.A].Fluid], Segment.Temperature, Segment.Frozen);
				Segment.Frozen = 0.0;
			}
			bSegmentsBelowAtStart |= Segment.Temperature < HighestMeltingPoint;
		}
	}
	const int32 Parts = FMath::Clamp(FMath::CeilToInt32(MostTurnover), 1, MaxAdvectSubsteps);

	const double Minutes = DtSeconds / 60.0 / Parts;
	// Whether anything ends colder than the highest melting point of any fluid (so it may have to
	// freeze), and whether a tank or a junction needs its phase looked at. Noted where the values
	// are read or written anyway, so that fluid which is nowhere near freezing or boiling costs
	// no pass of its own.
	bool bSegmentsBelow = bSegmentsBelowAtStart;
	bool bNodesNeedBack = false;

	TArray<double> InVolume;
	TArray<double> InHeat;      // volume x temperature
	TArray<double> OutVolume;
	TArray<FAAComposition> InComposition;
	InVolume.SetNumUninitialized(Nodes.Num());
	InHeat.SetNumUninitialized(Nodes.Num());
	OutVolume.SetNumUninitialized(Nodes.Num());
	if (bAnyComposition)
	{
		InComposition.SetNum(Nodes.Num());
	}

	for (int32 Part = 0; Part < Parts; ++Part)
	{
		for (int32 Index = 0; Index < Nodes.Num(); ++Index)
		{
			InVolume[Index] = InHeat[Index] = OutVolume[Index] = 0.0;
			if (bAnyComposition)
			{
				InComposition[Index].Parts.Reset();
			}
		}

		// What each pipe hands to the node at its downstream end: its own (old) content.
		for (const FAAFluidSegment& Segment : Segments)
		{
			if (!Segment.bAlive || Segment.Flow == 0.0)
			{
				continue;
			}
			const double Moved = FMath::Abs(Segment.Flow) * Minutes;
			const int32 Down = Segment.Flow > 0.0 ? Segment.B : Segment.A;
			const int32 Up = Segment.Flow > 0.0 ? Segment.A : Segment.B;
			if (bAnyComposition)
			{
				InComposition[Down] = MixFluid(InComposition[Down], InVolume[Down], Segment.Composition, Moved);
			}
			InVolume[Down] += Moved;
			InHeat[Down] += Moved * Segment.Temperature;
			OutVolume[Up] += Moved;
		}

		// What each node sends on: the mix of what reached it (and, for a tank, what it held).
		for (int32 Index = 0; Index < Nodes.Num(); ++Index)
		{
			FAAFluidNode& Node = Nodes[Index];
			if (!Node.bAlive)
			{
				continue;
			}
			const double HeatCapacityPerVolume = Fluids[Node.Fluid].Density * Fluids[Node.Fluid].SpecificHeat;
			if (Node.Kind == EAAFluidNodeKind::Source)
			{
				const double Made = Node.Flow * Minutes;
				if (Made > 0.0)
				{
					if (bAnyComposition)
					{
						InComposition[Index] = MixFluid(InComposition[Index], InVolume[Index], Node.Composition, Made);
					}
					InVolume[Index] += Made;
					InHeat[Index] += Made * Node.Temperature;
					VolumeProduced += Made;
					EnergyProduced += HeatCapacityPerVolume * Made * Node.Temperature;
				}
				if (InVolume[Index] > 0.0)
				{
					Node.OutTemperature = InHeat[Index] / InVolume[Index];
					if (bAnyComposition)
					{
						Node.OutComposition = InComposition[Index];
					}
				}
			}
			else if (Node.Kind == EAAFluidNodeKind::Buffer)
			{
				if (Node.Frozen > 0.0)
				{
					// A tank with ice in it: to its equivalent temperature, as the segments above.
					Node.Temperature = ToEquivalent(Fluids[Node.Fluid], Node.Temperature, Node.Frozen);
					Node.Frozen = 0.0;
				}
				// Mix what arrives into the tank, then draw what leaves from the mix.
				const double Total = Node.Volume + InVolume[Index];
				if (Total > 0.0)
				{
					Node.Temperature = (Node.Volume * Node.Temperature + InHeat[Index]) / Total;
					if (bAnyComposition)
					{
						Node.Composition = MixFluid(Node.Composition, Node.Volume, InComposition[Index], InVolume[Index]);
					}
				}
				bNodesNeedBack |= Node.Temperature < HighestMeltingPoint || Node.Temperature > LowestBoilingPoint;
				Node.OutTemperature = Node.Temperature;
				if (bAnyComposition)
				{
					Node.OutComposition = Node.Composition;
				}
				Node.Volume = FMath::Clamp(Total - OutVolume[Index], 0.0, Node.Capacity);
			}
			else
			{
				if (InVolume[Index] > 0.0)
				{
					Node.OutTemperature = InHeat[Index] / InVolume[Index];
					Node.Temperature = Node.OutTemperature;
					bNodesNeedBack |= Node.OutTemperature < HighestMeltingPoint;
					if (bAnyComposition)
					{
						Node.OutComposition = InComposition[Index];
						Node.Composition = Node.OutComposition;
					}
				}
				if (Node.Kind == EAAFluidNodeKind::Sink)
				{
					const double Taken = Node.Flow * Minutes;
					VolumeConsumed += Taken;
					EnergyConsumed += HeatCapacityPerVolume * Taken * Node.OutTemperature;
				}
			}
		}

		// Each pipe takes in the same volume from the node at its upstream end.
		for (FAAFluidSegment& Segment : Segments)
		{
			if (!Segment.bAlive || Segment.Flow == 0.0)
			{
				continue;
			}
			const double Moved = FMath::Min(FMath::Abs(Segment.Flow) * Minutes, Segment.Volume);
			const FAAFluidNode& Up = Nodes[Segment.Flow > 0.0 ? Segment.A : Segment.B];
			if (bAnyComposition)
			{
				Segment.Composition = MixFluid(Segment.Composition, Segment.Volume - Moved, Up.OutComposition, Moved);
			}
			Segment.Temperature = (Segment.Temperature * (Segment.Volume - Moved) + Moved * Up.OutTemperature) / Segment.Volume;
			bSegmentsBelow |= Segment.Temperature < HighestMeltingPoint;
		}
	}

	// Back from equivalent temperatures to a temperature and a frozen part; tanks boil off what is
	// above their fluid's boiling point. Fluid that does not freeze or boil is not touched, and the
	// passes are left out when nothing is cold or hot enough.
	bAnyBlocked = false;  // every frozen part was taken out above, so only what is put back here counts
	if (bSegmentsBelow)
	{
		for (FAAFluidSegment& Segment : Segments)
		{
			if (Segment.bAlive && Segment.Temperature < Fluids[Nodes[Segment.A].Fluid].MeltingPoint)
			{
				FromEquivalent(Fluids[Nodes[Segment.A].Fluid], Segment.Temperature, Segment.Temperature, Segment.Frozen);
				bAnyBlocked |= Segment.IsBlocked();
			}
		}
	}
	if (bNodesNeedBack)
	{
		for (FAAFluidNode& Node : Nodes)
		{
			if (!Node.bAlive || Node.Kind == EAAFluidNodeKind::Source)
			{
				continue;  // a source's temperature is what it is set to make
			}
			const FAAFluid& Fluid = Fluids[Node.Fluid];
			if (Node.Kind == EAAFluidNodeKind::Buffer)
			{
				if (Node.Temperature < Fluid.MeltingPoint)
				{
					FromEquivalent(Fluid, Node.Temperature, Node.Temperature, Node.Frozen);
				}
				BoilOff(Node);
			}
			else if (Node.OutTemperature < Fluid.MeltingPoint)
			{
				// A junction or sink shows what last flowed through it. That is kept in OutTemperature
				// as an equivalent temperature; what is shown is worked out from it afresh each time.
				double Frozen = 0.0;
				FromEquivalent(Fluid, Node.OutTemperature, Node.Temperature, Frozen);
			}
		}
	}
}

void FAAFluidSystem::Step(float Dt)
{
	if (!(Dt > 0.0f) || Dt > AALimits::MaxStepSeconds)  // also refuses NaN
	{
		return;
	}
	if (bTopologyDirty)
	{
		RebuildNetworks();
	}
	const double DtSeconds = static_cast<double>(Dt);

	// Heat tracing: up to its watts into each traced segment, but no more than brings the fluid to
	// the set temperature (thawing it first). Before the flows are worked out, so a pipe that
	// thaws in this step carries fluid in this step.
	bool bStillTraced = false;
	for (int32 Index = 0; bAnyTrace && Index < Segments.Num(); ++Index)
	{
		FAAFluidSegment& Segment = Segments[Index];
		if (Segment.bAlive && Segment.TraceWatts > 0.0)
		{
			bStillTraced = true;
			const FAAFluid& Fluid = Fluids[Nodes[Segment.A].Fluid];
			const double Needed = GetSegmentHeatCapacity(Index) * (Segment.TraceSetpoint - ToEquivalent(Fluid, Segment.Temperature, Segment.Frozen));
			if (Needed > 0.0)
			{
				EnergyTraced += HeatSegment(Index, FMath::Min(Needed, Segment.TraceWatts * DtSeconds));
			}
		}
	}

	bAnyTrace = bStillTraced;

	// Which networks have new inputs since their last solve? The others keep their flows.
	DirtyNetworks.Reset();
	for (int32 Index = 0; Index < Networks.Num(); ++Index)
	{
		FNetwork& Network = Networks[Index];
		GatherInputs(Network, DtSeconds, Network.PendingInputs, nullptr, nullptr, nullptr, nullptr);
		if (bUseCache && Network.bSolved && Network.LastInputs == Network.PendingInputs)
		{
			++CacheHitCount;
		}
		else
		{
			DirtyNetworks.Add(Index);
		}
	}
	SolveCount += DirtyNetworks.Num();

	// Networks share no nodes or segments, and each solve depends only on its own network, so
	// the result is the same bits whether they are solved one after another or side by side.
	const bool bSideBySide = bParallel && DirtyNetworks.Num() > 1;
	ParallelFor(DirtyNetworks.Num(), [this, DtSeconds](int32 Slot)
	{
		SolveNetwork(Networks[DirtyNetworks[Slot]], DtSeconds);
	}, bSideBySide ? EParallelForFlags::None : EParallelForFlags::ForceSingleThread);
	Advect(DtSeconds);
	++StepCount;
}

// ---------------------------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------------------------

double FAAFluidSystem::GetTotalVolume() const
{
	double Total = 0.0;
	for (const FAAFluidSegment& Segment : Segments)
	{
		if (Segment.bAlive)
		{
			Total += Segment.Volume;
		}
	}
	for (const FAAFluidNode& Node : Nodes)
	{
		if (Node.bAlive && Node.Kind == EAAFluidNodeKind::Buffer)
		{
			Total += Node.Volume;
		}
	}
	return Total;
}

double FAAFluidSystem::GetTotalEnergy() const
{
	double Total = 0.0;
	for (const FAAFluidSegment& Segment : Segments)
	{
		if (Segment.bAlive)
		{
			const FAAFluid& Fluid = Fluids[Nodes[Segment.A].Fluid];
			Total += Fluid.Density * Fluid.SpecificHeat * Segment.Volume * ToEquivalent(Fluid, Segment.Temperature, Segment.Frozen);
		}
	}
	for (const FAAFluidNode& Node : Nodes)
	{
		if (Node.bAlive && Node.Kind == EAAFluidNodeKind::Buffer)
		{
			const FAAFluid& Fluid = Fluids[Node.Fluid];
			Total += Fluid.Density * Fluid.SpecificHeat * Node.Volume * ToEquivalent(Fluid, Node.Temperature, Node.Frozen);
		}
	}
	return Total;
}

double FAAFluidSystem::GetSegmentHeatCapacity(int32 Segment) const
{
	if (!IsSegment(Segment))
	{
		return 0.0;
	}
	const FAAFluid& Fluid = Fluids[Nodes[Segments[Segment].A].Fluid];
	return Fluid.Density * Fluid.SpecificHeat * Segments[Segment].Volume;
}

double FAAFluidSystem::AddSegmentHeat(int32 Segment, double Joules)
{
	if (!AALimits::InRange(Joules, -AALimits::MaxHeatPerCall, AALimits::MaxHeatPerCall))
	{
		return 0.0;  // refused: nothing changes
	}
	return ApplySegmentHeat(Segment, Joules);
}

double FAAFluidSystem::ApplySegmentHeat(int32 Segment, double Joules)
{
	const FAAFluid* Fluid = IsSegment(Segment) ? &Fluids[Nodes[Segments[Segment].A].Fluid] : nullptr;
	if (Fluid != nullptr && Fluid->MeltingPoint > 0.0)
	{
		const double Given = HeatSegment(Segment, Joules);
		EnergyExchanged += Given;
		return Given;
	}
	const double Capacity = GetSegmentHeatCapacity(Segment);
	if (!(Capacity > 0.0) || !FMath::IsFinite(Joules))
	{
		return 0.0;
	}
	// Like a cell, fluid holds no less than nothing and gets no hotter than the highest temperature:
	// it gives or takes only as far as that, and the amount it really took is what is counted.
	double& Temperature = Segments[Segment].Temperature;
	const double Wanted = Temperature + Joules / Capacity;
	double Taken = Joules;
	if (!(Wanted >= 0.0))
	{
		Taken = -Capacity * Temperature;
		Temperature = 0.0;
	}
	else if (Wanted > AALimits::MaxTemperature)
	{
		Taken = Capacity * (AALimits::MaxTemperature - Temperature);
		Temperature = AALimits::MaxTemperature;
	}
	else
	{
		Temperature = Wanted;
	}
	EnergyExchanged += Taken;
	return Taken;
}

double FAAFluidSystem::HeatSegment(int32 Segment, double Joules)
{
	const double Capacity = GetSegmentHeatCapacity(Segment);
	if (!(Capacity > 0.0) || !FMath::IsFinite(Joules))
	{
		return 0.0;
	}
	FAAFluidSegment& Pipe = Segments[Segment];
	const FAAFluid& Fluid = Fluids[Nodes[Pipe.A].Fluid];
	// A fluid that freezes: the heat goes into (or comes out of) the ice first. No lower than all
	// frozen at 0 K, no higher than the highest temperature.
	const double Before = ToEquivalent(Fluid, Pipe.Temperature, Pipe.Frozen);
	const double After = FMath::Clamp(Before + Joules / Capacity, -FreezeSpan(Fluid), static_cast<double>(AALimits::MaxTemperature));
	FromEquivalent(Fluid, After, Pipe.Temperature, Pipe.Frozen);
	bAnyBlocked |= Pipe.IsBlocked();
	return Capacity * (After - Before);
}

double FAAFluidSystem::GetNodeHeatCapacity(int32 Node) const
{
	if (!IsNode(Node) || Nodes[Node].Kind != EAAFluidNodeKind::Buffer)
	{
		return 0.0;
	}
	const FAAFluid& Fluid = Fluids[Nodes[Node].Fluid];
	return Fluid.Density * Fluid.SpecificHeat * Nodes[Node].Volume;
}

double FAAFluidSystem::AddNodeHeat(int32 NodeIndex, double Joules)
{
	const double Capacity = GetNodeHeatCapacity(NodeIndex);
	if (!AALimits::InRange(Joules, -AALimits::MaxHeatPerCall, AALimits::MaxHeatPerCall) || !(Capacity > 0.0))
	{
		return 0.0;  // refused, or an empty tank: nothing changes
	}
	FAAFluidNode& Node = Nodes[NodeIndex];
	const FAAFluid& Fluid = Fluids[Node.Fluid];
	const double Before = ToEquivalent(Fluid, Node.Temperature, Node.Frozen);
	const double After = FMath::Clamp(Before + Joules / Capacity, -FreezeSpan(Fluid), static_cast<double>(AALimits::MaxTemperature));
	FromEquivalent(Fluid, After, Node.Temperature, Node.Frozen);
	const double Taken = Capacity * (After - Before);
	EnergyExchanged += Taken;
	BoilOff(Node);
	return Taken;
}

void FAAFluidSystem::BoilOff(FAAFluidNode& Node)
{
	const FAAFluid& Fluid = Fluids[Node.Fluid];
	if (Node.Kind != EAAFluidNodeKind::Buffer || !(Fluid.BoilingPoint > 0.0) || !(Node.Temperature > Fluid.BoilingPoint) || !(Node.Volume > 0.0))
	{
		return;
	}
	// Everything above the boiling point turns liquid into steam: so many joules boil so many
	// cubic metres. The steam leaves at the boiling point, taking its own heat and the latent heat
	// (and, if the tank boils dry, whatever heat is left over).
	const double PerVolume = Fluid.Density * Fluid.SpecificHeat;
	const double Excess = PerVolume * Node.Volume * (Node.Temperature - Fluid.BoilingPoint);
	const double LatentPerVolume = Fluid.Density * Fluid.LatentHeatVaporisation;
	const double Boiled = LatentPerVolume > 0.0 ? FMath::Min(Excess / LatentPerVolume, Node.Volume) : Node.Volume;
	Node.Volume -= Boiled;
	Node.Temperature = Fluid.BoilingPoint;
	VolumeVented += Boiled;
	EnergyVented += PerVolume * Boiled * Fluid.BoilingPoint + Excess;
}

bool FAAFluidSystem::SetSegmentHeatTrace(int32 Segment, double Watts, double SetpointKelvin)
{
	if (!IsSegment(Segment) || !AALimits::InRange(Watts, 0.0, static_cast<double>(AALimits::MaxMachineWatts)) ||
		!AALimits::InRange(SetpointKelvin, 0.0, static_cast<double>(AALimits::MaxTemperature)))
	{
		return false;
	}
	Segments[Segment].TraceWatts = Watts;
	Segments[Segment].TraceSetpoint = Watts > 0.0 ? SetpointKelvin : 0.0;
	bAnyTrace |= Watts > 0.0;
	return true;
}

uint64 FAAFluidSystem::ComputeStateHash() const
{
	uint64 Hash = 14695981039346656037ull;
	for (const FAAFluidNode& Node : Nodes)
	{
		const uint8 Flags = (Node.bAlive ? 1 : 0) | (Node.bEnabled ? 2 : 0) | (static_cast<uint8>(Node.Kind) << 2);
		HashValue(Hash, &Flags, 1);
		HashValue(Hash, &Node.Volume, sizeof(double));
		HashValue(Hash, &Node.Temperature, sizeof(double));
		HashValue(Hash, &Node.Flow, sizeof(double));
		HashValue(Hash, &Node.Drain, sizeof(double));
		HashValue(Hash, &Node.Fill, sizeof(double));
		if (Node.Frozen != 0.0)  // so fluid that never froze hashes as it did before it could
		{
			HashValue(Hash, &Node.Frozen, sizeof(double));
		}
		Node.Composition.AppendHash(Hash);
	}
	for (const FAAFluidSegment& Segment : Segments)
	{
		const uint8 Flags = (Segment.bAlive ? 1 : 0) | (Segment.bPump ? 2 : 0);
		HashValue(Hash, &Flags, 1);
		HashValue(Hash, &Segment.Temperature, sizeof(double));
		HashValue(Hash, &Segment.Flow, sizeof(double));
		if (Segment.Frozen != 0.0)
		{
			HashValue(Hash, &Segment.Frozen, sizeof(double));
		}
		if (Segment.TraceWatts != 0.0)
		{
			HashValue(Hash, &Segment.TraceWatts, sizeof(double));
			HashValue(Hash, &Segment.TraceSetpoint, sizeof(double));
		}
		Segment.Composition.AppendHash(Hash);
	}
	HashValue(Hash, &VolumeProduced, sizeof(double));
	HashValue(Hash, &VolumeConsumed, sizeof(double));
	HashValue(Hash, &EnergyProduced, sizeof(double));
	HashValue(Hash, &EnergyConsumed, sizeof(double));
	HashValue(Hash, &EnergyExchanged, sizeof(double));
	HashValue(Hash, &VolumeRemoved, sizeof(double));
	HashValue(Hash, &EnergyRemoved, sizeof(double));
	if (EnergyTraced != 0.0 || VolumeVented != 0.0 || EnergyVented != 0.0)
	{
		HashValue(Hash, &EnergyTraced, sizeof(double));
		HashValue(Hash, &VolumeVented, sizeof(double));
		HashValue(Hash, &EnergyVented, sizeof(double));
	}
	HashValue(Hash, &StepCount, sizeof(uint64));
	return Hash;
}

// ---------------------------------------------------------------------------------------------
// Save and load
// ---------------------------------------------------------------------------------------------

bool FAAFluidSystem::Serialize(FArchive& Ar)
{
	const bool bLoading = Ar.IsLoading();
	const auto Fail = [this]()
	{
		Init(FAAFluidTable());
		return false;
	};

	int32 FluidCount = Fluids.Num();
	double Scale = Fluids.SpecificHeatScale;
	int32 SavedComponentCount = ComponentCount;
	Ar << FluidCount << Scale << SavedComponentCount;
	if (bLoading && (Ar.IsError() || FluidCount < 0 || FluidCount > 4096 || !(Scale > 0.0) || !FMath::IsFinite(Scale) ||
		SavedComponentCount < 1 || SavedComponentCount > AALimits::MaxComponents))
	{
		return Fail();
	}
	FAAFluidTable Table;
	Table.SpecificHeatScale = Scale;
	for (int32 Index = 0; Index < FluidCount; ++Index)
	{
		FAAFluid Fluid = bLoading ? FAAFluid() : Fluids[Index];
		Ar << Fluid.Name << Fluid.Density << Fluid.SpecificHeat << Fluid.MeltingPoint << Fluid.LatentHeatFusion << Fluid.BoilingPoint << Fluid.LatentHeatVaporisation;
		Fluid.Composition.Serialize(Ar);
		// Add refuses a fluid with no composition; the component table's size is checked here.
		if (bLoading && (Ar.IsError() || !Fluid.Composition.IsValid(SavedComponentCount) || Table.Add(Fluid) < 0))
		{
			return Fail();
		}
	}
	if (bLoading)
	{
		Init(Table);
		ComponentCount = SavedComponentCount;
	}

	Ar << VolumeProduced << VolumeConsumed << EnergyProduced << EnergyConsumed << EnergyExchanged << StepCount << VolumeRemoved << EnergyRemoved;
	Ar << EnergyTraced << VolumeVented << EnergyVented;
	if (bLoading && (Ar.IsError() || !(EnergyTraced >= 0.0) || !FMath::IsFinite(EnergyTraced) || !(VolumeVented >= 0.0) || !FMath::IsFinite(VolumeVented) ||
		!(EnergyVented >= 0.0) || !FMath::IsFinite(EnergyVented)))
	{
		return Fail();
	}
	if (bLoading && (Ar.IsError() || !(VolumeProduced >= 0.0) || !FMath::IsFinite(VolumeProduced) || !(VolumeConsumed >= 0.0) || !FMath::IsFinite(VolumeConsumed) ||
		!FMath::IsFinite(EnergyProduced) || !FMath::IsFinite(EnergyConsumed) || !FMath::IsFinite(EnergyExchanged) ||
		!(VolumeRemoved >= 0.0) || !FMath::IsFinite(VolumeRemoved) || !(EnergyRemoved >= 0.0) || !FMath::IsFinite(EnergyRemoved)))
	{
		return Fail();
	}

	int32 NodeCount = Nodes.Num();
	Ar << NodeCount;
	if (bLoading)
	{
		if (Ar.IsError() || NodeCount < 0 || NodeCount > (1 << 24) || !AASim::CountFitsInArchive(Ar, NodeCount, 96))
		{
			return Fail();
		}
		Nodes.SetNum(NodeCount);
	}
	for (FAAFluidNode& Node : Nodes)
	{
		uint8 Kind = static_cast<uint8>(Node.Kind);
		Ar << Kind << Node.bAlive << Node.bEnabled << Node.Fluid << Node.Elevation << Node.Rate << Node.Head << Node.Capacity;
		Ar << Node.Volume << Node.Temperature << Node.Flow << Node.Drain << Node.Fill << Node.OutTemperature << Node.Frozen;
		Node.Composition.Serialize(Ar);
		Node.OutComposition.Serialize(Ar);
		if (bLoading)
		{
			// The rules of AddNode, and what a step keeps true of its results.
			const bool bNumbersOk = NodeNumbersAreUsable(Node, AALimits::MaxLoadedTemperature) &&
				AALimits::InRange(Node.Flow, -AALimits::MaxNodeFlow, AALimits::MaxNodeFlow) &&
				AALimits::InRange(Node.Drain, -AALimits::MaxNodeFlow, AALimits::MaxNodeFlow) &&
				AALimits::InRange(Node.Fill, -AALimits::MaxNodeFlow, AALimits::MaxNodeFlow) &&
				// What leaves a node is kept as an equivalent temperature (see ToEquivalent), which for slush can be below 0.
				AALimits::InRange(Node.OutTemperature, -AALimits::MaxLatentHeat / AALimits::MinSpecificHeat, AALimits::MaxLoadedTemperature) &&
				// Fluid always has a composition, made of components the table has.
				!Node.Composition.IsEmpty() && Node.Composition.IsValid(ComponentCount) &&
				!Node.OutComposition.IsEmpty() && Node.OutComposition.IsValid(ComponentCount);
			if (Ar.IsError() || Kind > static_cast<uint8>(EAAFluidNodeKind::Buffer) || Node.Fluid < 0 || Node.Fluid >= Fluids.Num() || !bNumbersOk)
			{
				return Fail();
			}
			Node.Kind = static_cast<EAAFluidNodeKind>(Kind);
			// Frozen part: only a tank has one, and it agrees with the temperature.
			if (Node.Kind == EAAFluidNodeKind::Buffer ? !PhaseIsConsistent(Fluids[Node.Fluid], Node.Temperature, Node.Frozen) : Node.Frozen != 0.0)
			{
				return Fail();
			}
			const FAAComposition& Own = Fluids[Node.Fluid].Composition;
			bCustomCompositions |= !Node.Composition.Equals(Own) || !Node.OutComposition.Equals(Own);
		}
	}

	int32 SegmentCount = Segments.Num();
	Ar << SegmentCount;
	if (bLoading)
	{
		if (Ar.IsError() || SegmentCount < 0 || SegmentCount > (1 << 24) || !AASim::CountFitsInArchive(Ar, SegmentCount, 64))
		{
			return Fail();
		}
		Segments.SetNum(SegmentCount);
	}
	for (FAAFluidSegment& Segment : Segments)
	{
		Ar << Segment.bAlive << Segment.bPump << Segment.A << Segment.B << Segment.Capacity << Segment.Length << Segment.Volume;
		Ar << Segment.PumpHead << Segment.Temperature << Segment.Flow << Segment.Frozen << Segment.TraceWatts << Segment.TraceSetpoint;
		Segment.Composition.Serialize(Ar);
		if (bLoading)
		{
			const bool bEndsOk = Nodes.IsValidIndex(Segment.A) && Nodes.IsValidIndex(Segment.B) && Segment.A != Segment.B &&
				(!Segment.bAlive || (Nodes[Segment.A].bAlive && Nodes[Segment.B].bAlive && Nodes[Segment.A].Fluid == Nodes[Segment.B].Fluid));
			// The rules of AddPipe and AddPump; no pipe carries more than its capacity.
			const bool bNumbersOk = SegmentNumbersAreUsable(Segment, false) &&
				AALimits::InRange(Segment.Temperature, 0.0, AALimits::MaxLoadedTemperature) &&
				AALimits::InRange(Segment.Flow, -Segment.Capacity * (1.0 + 1.0e-9), Segment.Capacity * (1.0 + 1.0e-9)) &&
				!Segment.Composition.IsEmpty() && Segment.Composition.IsValid(ComponentCount);
			if (Ar.IsError() || !bEndsOk || !bNumbersOk)
			{
				return Fail();
			}
			if (!PhaseIsConsistent(Fluids[Nodes[Segment.A].Fluid], Segment.Temperature, Segment.Frozen) ||
				!AALimits::InRange(Segment.TraceWatts, 0.0, static_cast<double>(AALimits::MaxMachineWatts)) ||
				!AALimits::InRange(Segment.TraceSetpoint, 0.0, static_cast<double>(AALimits::MaxTemperature)))
			{
				return Fail();
			}
			bCustomCompositions |= !Segment.Composition.Equals(Fluids[Nodes[Segment.A].Fluid].Composition);
			bAnyBlocked |= Segment.IsBlocked();
			bAnyTrace |= Segment.TraceWatts > 0.0;
		}
	}
	if (bLoading)
	{
		bTopologyDirty = true;
	}
	return !Ar.IsError();
}
