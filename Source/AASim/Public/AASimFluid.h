#pragma once

#include "CoreMinimal.h"
#include "AASimLot.h"

class FArchive;
class FAASimWorld;

/** One fluid. Specific and latent heats are already divided by the time scale (see AASim::LoadTimeScale). */
struct FAAFluid
{
	FString Name;
	double Density = 1000.0;      // kg/m3
	double SpecificHeat = 1.0;    // J/(kg K), divided by the time scale
	// Phase change (spec 003a, stage G). 0 = the fluid has no such point. Latent heats are divided by
	// the time scale as well.
	double MeltingPoint = 0.0;            // kelvin: below this it freezes as heat leaves
	double LatentHeatFusion = 0.0;        // J/kg
	double BoilingPoint = 0.0;            // kelvin: in a tank, above this it boils off as heat enters
	double LatentHeatVaporisation = 0.0;  // J/kg
	/**
	 * What the fluid is made of unless a source says otherwise. Fluid above zero volume must have a
	 * composition, like a lot (spec 003a), so a fluid without one cannot be added to a table.
	 */
	FAAComposition Composition;
};

class AASIM_API FAAFluidTable
{
public:
	/**
	 * Reads Data/fluids.json style text. Every fluid names its composition by component name
	 * ("composition": { "water": 1.0 }); the names are looked up in Components, or in
	 * Data/components.json if none is given. A fluid without a composition is refused.
	 * Specific and latent heats in the text are real; they are divided by the time scale.
	 */
	bool LoadFromJsonString(const FString& Json, FString& OutError, const FAAComponentTable* Components = nullptr, double InTimeScale = 1.0);
	/** The same from a file, with the time scale of <project>/Data/scale.json. */
	bool LoadFromFile(const FString& Path, FString& OutError, const FAAComponentTable* Components = nullptr);
	/** Loads <project>/Data/fluids.json. */
	bool LoadDefault(FString& OutError);

	/** Returns the fluid's index, or -1 if a value is outside AALimits or the composition is empty or not valid. */
	int32 Add(const FAAFluid& Fluid);
	int32 Find(const TCHAR* Name) const;
	int32 Num() const { return Fluids.Num(); }
	const FAAFluid& operator[](int32 Index) const { return Fluids[Index]; }

	/** What the heats were divided by when the table was loaded (1 if it was built by hand). */
	double TimeScale = 1.0;

private:
	TArray<FAAFluid> Fluids;
};

enum class EAAFluidNodeKind : uint8
{
	Junction,  // pipes meet; what flows in flows out
	Source,    // an extractor: makes up to Rate
	Sink,      // a consumer: takes up to Rate
	Buffer,    // a tank: holds up to Capacity
};

/** A point of a fluid network. Rates are in m3/min, volumes in m3, heights in m, temperatures in kelvin. */
struct FAAFluidNode
{
	EAAFluidNodeKind Kind = EAAFluidNodeKind::Junction;
	bool bAlive = false;
	bool bEnabled = true;    // a disabled source makes nothing, a disabled sink takes nothing
	int32 Fluid = 0;
	double Elevation = 0.0;
	double Rate = 0.0;       // Source: most it can make. Sink: what it asks for.
	double Head = 0.0;       // Source, Buffer: how far above itself it can push the fluid
	double Capacity = 0.0;   // Buffer: volume it can hold
	double Volume = 0.0;     // Buffer: volume it holds now
	double Temperature = 293.15;  // Source: what it makes. Buffer: its content. Others: what last flowed through.
	double Frozen = 0.0;          // Buffer: the part of its content that is frozen, 0..1. A tank more than half frozen gives nothing.
	FAAComposition Composition;   // Source: what it makes. Buffer: its content. Others: what last flowed through. Never empty.

	// Results of the last step
	double Flow = 0.0;       // Source: output. Sink: intake. Buffer: net filling (negative when draining).
	double Drain = 0.0;      // Buffer: drawn from its content
	double Fill = 0.0;       // Buffer: added to its content
	int32 Network = -1;

	// Internal: place in its network, and what leaves the node this step.
	int32 LocalIndex = -1;
	double OutTemperature = 293.15;
	FAAComposition OutComposition;
};

/** A pipe (flows either way) or a pump (flows A to B only and adds head). */
struct FAAFluidSegment
{
	bool bAlive = false;
	bool bPump = false;
	int32 A = -1;
	int32 B = -1;
	double Capacity = 0.0;   // most it can carry, m3/min
	double Length = 0.0;     // m
	double Volume = 0.0;     // fluid it holds, m3 (pipes are always full)
	double PumpHead = 0.0;   // Pump: it can push fluid this far above its own height
	double Temperature = 293.15;
	double Frozen = 0.0;     // the part of the fluid in it that is frozen, 0..1. More than half: the segment is blocked and carries nothing.
	double TraceWatts = 0.0;      // heat tracing: up to this much heat goes into the fluid...
	double TraceSetpoint = 0.0;   // ...while it is below this temperature (kelvin)
	bool IsBlocked() const { return Frozen > 0.5; }
	FAAComposition Composition;

	// Result of the last step: positive from A to B, m3/min.
	double Flow = 0.0;
	int32 Network = -1;
};

/**
 * Fluid networks: pipes, junctions, sources, sinks, pumps and buffers (spec 002, stage B).
 *
 * Not a pressure simulation. Each step, every network (a connected set of nodes) gets the flows
 * that follow from four rules, worked out exactly, so the same inputs always give the same flows
 * and a steady network stays steady:
 *
 *  1. Head. Head is how high fluid can get, and it belongs to the fluid that has it. Source water
 *     gets its head from the sources that are making something (own height plus outlet head),
 *     tank water from the tanks that hold something (own height plus outlet head). A pump lifts
 *     whatever reaches it to its own height plus its pump head. Each kind of water spreads from
 *     node to node through every pipe its own head can climb: it goes from A to B only if its
 *     head at A is at least the height of B, and a node it cannot reach gets none of it. So a tank
 *     up a hill does not lend its height to water from a source at the bottom. Pipes have no
 *     friction: head is not used up by distance, and what comes down can go up again to the same
 *     height. (Within one kind head is shared: a strong source lends its head to water from a
 *     weak source that meets it.)
 *  2. Capacity. No pipe or pump carries more than its capacity, whatever kinds of water are in it.
 *  3. Consumers first, fair shares, sources before tanks. Source water is shared out among the
 *     sinks first, then tank water on top of it. Each time, if there is not enough for every sink,
 *     each gets the same total, except that a sink asking for less gets what it asks for, and one
 *     that this water cannot reach, or can reach only through a bottleneck, gets what gets through
 *     (max-min fairness). If tanks gave anything, the source water is shared out once more, so
 *     that it goes first to the sinks only it can reach, and then the tanks again. Whatever the
 *     sources can still make after that fills the tanks their water can reach. Tanks do not fill
 *     other tanks.
 *  4. Pumps circulate. A pump with capacity to spare drives fluid around any closed loop through
 *     itself, which is what makes a coolant loop turn.
 *
 * Pipes are always full. The fluid carries a temperature (and optionally a composition): each
 * pipe and tank is a mixed volume, junctions mix what flows in, and the flows move heat along.
 *
 * Phase change (spec 003a, stage G). A fluid with a melting point freezes in a pipe or tank as
 * heat leaves it: at the melting point the temperature holds while the frozen part grows, and
 * only fully frozen fluid gets colder. A segment more than half frozen is blocked (it carries
 * nothing, and no head) until it thaws; a tank more than half frozen gives nothing. Heat tracing
 * on a segment puts heat into it while it is below a set temperature. A fluid with a boiling
 * point boils in a tank as heat enters: the temperature holds at the boiling point and the tank
 * loses volume as steam, which is vented and booked (there are no steam networks yet). In a
 * pipe, fluid may be hotter than its boiling point (it is under pressure). Slush that is less
 * than half frozen flows, and takes its ice with it.
 */
class AASIM_API FAAFluidSystem
{
public:
	/** Empties the system and gives it its fluids. */
	void Init(const FAAFluidTable& InFluids);

	/**
	 * How many components the component table has: compositions may name only components
	 * 0 .. Count - 1. AALimits::MaxComponents until told otherwise. Refused (false, nothing changes)
	 * if Count is not 1 .. AALimits::MaxComponents or something in the system already names a
	 * component at or above it.
	 */
	bool SetComponentCount(int32 Count);
	int32 GetComponentCount() const { return ComponentCount; }
	const FAAFluidTable& GetFluids() const { return Fluids; }

	// ---- Building. Every Add returns an index, or -1 if the arguments are unusable or outside AALimits. ----
	int32 AddJunction(int32 Fluid, double Elevation);
	int32 AddSource(int32 Fluid, double Elevation, double MaxRate, double OutletHead, double Temperature);
	int32 AddSink(int32 Fluid, double Elevation, double Demand);
	int32 AddBuffer(int32 Fluid, double Elevation, double Capacity, double InitialVolume, double Temperature, double OutletHead = 0.0);

	/**
	 * Adds a pipe between two nodes of the same fluid. Its height change is the difference of the
	 * nodes' elevations. Volume is the fluid it holds; 0 means "work it out": the pipe is as wide
	 * as it needs to be to carry its capacity at 2 m/s. Refused if capacity, length or the volume
	 * (given or worked out) is outside AALimits.
	 */
	int32 AddPipe(int32 NodeA, int32 NodeB, double Capacity, double Length, double Volume = 0.0);
	/** Adds a pump that moves fluid from NodeA to NodeB. */
	int32 AddPump(int32 NodeA, int32 NodeB, double MaxRate, double Head);

	/** Removes a pipe or pump. The fluid in it goes too, and is counted in GetVolumeRemoved and GetEnergyRemoved. */
	void RemoveSegment(int32 Segment);
	/** Removes a node and every segment attached to it. What a tank held is counted as removed too. */
	void RemoveNode(int32 Node);

	void SetNodeRate(int32 Node, double Rate);
	void SetNodeEnabled(int32 Node, bool bEnabled);
	/**
	 * What a source makes, or what a tank holds. Refused (false, nothing changes) if the composition
	 * is empty, is not valid (FAAComposition::IsValid) or names a component outside the component
	 * table: fluid always has a composition.
	 */
	bool SetNodeComposition(int32 Node, const FAAComposition& Composition);

	// ---- Stepping ----
	/** Advances every network by Dt seconds. A Dt that is zero, negative, not a number or above AALimits::MaxStepSeconds is refused: nothing changes. */
	void Step(float Dt);

	/** With the cache off, every network is solved again on every step even if nothing changed. For benchmarks. */
	void SetSolveCacheEnabled(bool bEnabled) { bUseCache = bEnabled; }
	/** Solve networks that need it on several threads. Results are bitwise identical either way. On by default. */
	void SetParallel(bool bEnabled) { bParallel = bEnabled; }

	// ---- Queries ----
	int32 NumNodes() const { return Nodes.Num(); }
	int32 NumSegments() const { return Segments.Num(); }
	const FAAFluidNode& GetNode(int32 Index) const { return Nodes[Index]; }
	const FAAFluidSegment& GetSegment(int32 Index) const { return Segments[Index]; }
	bool IsNode(int32 Index) const { return Nodes.IsValidIndex(Index) && Nodes[Index].bAlive; }
	bool IsSegment(int32 Index) const { return Segments.IsValidIndex(Index) && Segments[Index].bAlive; }
	double GetSegmentHeightChange(int32 Segment) const;

	/** Number of networks: connected groups of nodes (a node with no pipes is a network of one). */
	int32 NumNetworks();
	/** Network a node belongs to. Network numbers follow the lowest node index in each network. */
	int32 GetNetworkOf(int32 Node);

	/** Volume held in all pipes and tanks, m3. */
	double GetTotalVolume() const;
	/** Heat held in all pipes and tanks, J: density x volume x (specific heat x temperature - latent heat of fusion x the part frozen). */
	double GetTotalEnergy() const;
	double GetVolumeProduced() const { return VolumeProduced; }   // by sources since Init, m3
	double GetVolumeConsumed() const { return VolumeConsumed; }   // by sinks since Init, m3
	double GetEnergyProduced() const { return EnergyProduced; }   // carried in by sources, J
	double GetEnergyConsumed() const { return EnergyConsumed; }   // carried out by sinks, J
	/** Heat added to fluid from outside (heat exchangers), J; negative when heat was taken out. */
	double GetEnergyExchanged() const { return EnergyExchanged; }
	/** Fluid, and the heat in it, that went with removed pipes and tanks since Init: m3 and J. */
	double GetVolumeRemoved() const { return VolumeRemoved; }
	double GetEnergyRemoved() const { return EnergyRemoved; }

	/** Network solves done since Init, and how many steps reused the previous solution instead. */
	int64 GetSolveCount() const { return SolveCount; }
	int64 GetCacheHitCount() const { return CacheHitCount; }

	/** Heat capacity of the fluid in a segment, J/K. */
	double GetSegmentHeatCapacity(int32 Segment) const;
	/**
	 * Adds heat (J, may be negative) to the fluid in a segment. The fluid goes no lower than 0 K and
	 * no higher than AALimits::MaxTemperature: it gives or takes only as far as that. Returns the
	 * joules it really took. More than AALimits::MaxHeatPerCall joules either way, NaN or infinity
	 * is refused: 0 is returned and nothing changes.
	 */
	double AddSegmentHeat(int32 Segment, double Joules);
	/**
	 * The same for the content of a tank. An empty tank takes nothing. Heat that would take a fluid
	 * with a boiling point above it boils some of it off instead (see GetVolumeVented).
	 */
	double AddNodeHeat(int32 Node, double Joules);
	/** Heat capacity of what a tank holds, J/K. */
	double GetNodeHeatCapacity(int32 Node) const;

	/**
	 * Heat tracing on a segment: each step, up to Watts of heat goes into the fluid in it, but no
	 * more than brings it to SetpointKelvin (melting any ice first). Watts 0 turns it off. Refused
	 * (false) for a segment that does not exist or values outside AALimits.
	 */
	bool SetSegmentHeatTrace(int32 Segment, double Watts, double SetpointKelvin);
	/** Heat put into fluid by heat tracing since Init, J. */
	double GetEnergyTraced() const { return EnergyTraced; }
	/** Liquid boiled off from tanks since Init, m3, and the heat the steam carried away, J. */
	double GetVolumeVented() const { return VolumeVented; }
	double GetEnergyVented() const { return EnergyVented; }

	uint64 ComputeStateHash() const;
	bool Serialize(FArchive& Ar);

private:
	struct FNetwork
	{
		TArray<int32> Nodes;
		TArray<int32> Segments;
		TArray<double> PipeRoom;    // per node of the network: sum of the capacities of its pipes
		TArray<double> LastInputs;  // what the last solve was given
		TArray<double> PendingInputs;  // what a solve would be given now
		bool bSolved = false;
	};

	friend class FAASimWorld;  // heat exchangers move heat with ApplySegmentHeat, which has no limit per call
	double ApplySegmentHeat(int32 Segment, double Joules);
	double HeatSegment(int32 Segment, double Joules);  // the same without booking it
	void BoilOff(FAAFluidNode& Node);
	int32 AddNode(const FAAFluidNode& Node);
	int32 AddSegment(const FAAFluidSegment& Segment);
	void RebuildNetworks();
	void GatherInputs(const FNetwork& Network, double DtSeconds, TArray<double>& Inputs,
		double* Supply, double* Demand, double* DrainCap, double* FillCap) const;
	void SolveNetwork(FNetwork& Network, double DtSeconds);
	void Advect(double DtSeconds);

	FAAFluidTable Fluids;
	TArray<FAAFluidNode> Nodes;
	TArray<FAAFluidSegment> Segments;

	TArray<FNetwork> Networks;
	bool bTopologyDirty = true;
	bool bUseCache = true;
	bool bParallel = true;
	int32 ComponentCount = AALimits::MaxComponents;
	// Whether any node or pipe holds something other than its fluid's own composition. While none
	// does, moving the fluid cannot change any composition and that work is skipped. Not saved:
	// found again on load. The results are the same bits either way.
	bool bCustomCompositions = false;
	TArray<int32> DirtyNetworks;  // scratch: networks to solve this step

	double VolumeProduced = 0.0;
	double VolumeConsumed = 0.0;
	double EnergyProduced = 0.0;
	double EnergyConsumed = 0.0;
	double EnergyExchanged = 0.0;
	double VolumeRemoved = 0.0;
	double EnergyRemoved = 0.0;
	double EnergyTraced = 0.0;
	double VolumeVented = 0.0;
	double EnergyVented = 0.0;

	// Worked out from the above, to leave out passes that have nothing to do. Not saved, not hashed.
	double HighestMeltingPoint = 0.0;        // of any fluid in the table; 0 if none freezes
	double LowestBoilingPoint = 1.0e300;     // of any fluid in the table; out of reach if none boils
	bool bAnyTrace = false;                  // some segment may have heat tracing
	bool bAnyBlocked = false;                // some segment may be more than half frozen
	int64 SolveCount = 0;
	int64 CacheHitCount = 0;
	uint64 StepCount = 0;
};
