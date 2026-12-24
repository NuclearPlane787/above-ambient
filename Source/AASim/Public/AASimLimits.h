#pragma once

#include "CoreMinimal.h"

/**
 * The largest and smallest values the simulation accepts, in one place (spec 002c).
 *
 * The rule: a value outside its range, or one that is NaN or infinite, is refused. It is never
 * clamped. Every public add / set / push call checks its arguments against these before it changes
 * anything, and loading a save checks every loaded field against the same numbers, so a world can
 * only ever hold values from inside these ranges.
 *
 * Every limit is placed far above (or below) anything a real factory uses, and low enough that no
 * sum or product the sim forms from accepted values can overflow a float or a double. The table in
 * docs/reports/002c-sim-fixes.md gives the reasoning for each.
 */
namespace AALimits
{
	// ---- Time ----

	/** Seconds. The longest single step: a minute (spec 003a). The game ticks at 0.1 s; a fast-forward may take seconds at a time. */
	constexpr float MaxStepSeconds = 60.0f;
	/** How many times faster than real time the game may run (Data/scale.json, spec 004): 36 there. 1 is real time. */
	constexpr double MinTimeScale = 1.0e-3;
	constexpr double MaxTimeScale = 1.0e6;
	/** Conduction substeps one step may need. A step that would need more is refused and changes nothing. */
	constexpr int32 MaxConductionSubsteps = 1024;

	// ---- Heat ----

	/**
	 * Kelvin. The highest temperature anything may be given or may reach: cells, ambient, fluid,
	 * machine thresholds. A million kelvin is a hundred times hotter than anything that stays solid.
	 * Heat that would take a cell above this is not taken (the call reports what was), exactly as
	 * heat that would take a cell below 0 K is not removed.
	 */
	constexpr float MaxTemperature = 1.0e6f;
	/**
	 * Kelvin. What a loaded cell may read: MaxTemperature plus room for the float rounding of a
	 * conduction step on a cell that sits exactly at the limit.
	 */
	constexpr float MaxLoadedTemperature = 1.001e6f;
	/** Joules, either sign. Most heat one AddHeat / AddHeatAsLump / AddSegmentHeat call may carry: a terajoule a millisecond. */
	constexpr double MaxHeatPerCall = 1.0e15;
	/** Watts, either sign. Waste heat of one machine: a gigawatt, a large power station in one box. */
	constexpr float MaxMachineWatts = 1.0e9f;
	/** Metres. Edge of a cell. */
	constexpr float MinCellSize = 0.01f;
	constexpr float MaxCellSize = 100.0f;
	/** kg/m3, for materials and fluids. From a thin gas to well above osmium (22,600). */
	constexpr double MinDensity = 1.0e-3;
	constexpr double MaxDensity = 1.0e6;
	/** J/(kg K), divided by the time scale, for materials and fluids. */
	constexpr double MinSpecificHeat = 1.0e-3;
	constexpr double MaxSpecificHeat = 1.0e9;
	/** Kelvin. Lowest melting or boiling point a material or fluid may have (0 means it has none). */
	constexpr double MinMeltingPoint = 1.0;
	/** J/kg, divided by the time scale. Latent heat of fusion or of vaporisation. */
	constexpr double MaxLatentHeat = 1.0e9;
	/** W/(m K). Zero is allowed: a perfect insulator. */
	constexpr double MaxConductivity = 1.0e9;
	/** W/(m2 K). Ambient loss coefficient of the heat world, and U of a heat exchanger or radiator. */
	constexpr double MaxHeatTransferCoefficient = 1.0e12;
	/** m2. Area of a heat exchanger or radiator. */
	constexpr double MaxExchangerArea = 1.0e6;
	/** m2/s. Buoyancy diffusivity of the heat world. */
	constexpr float MaxBuoyancyDiffusivity = 1.0e9f;
	// ---- Items, recipes and process machines (spec 003a) ----
	constexpr int32 MaxItems = 4096;
	constexpr int32 MaxBuildingTypes = 256;
	constexpr int32 MaxRecipes = 4096;
	/** Inputs, outputs or reactions of one recipe. */
	constexpr int32 MaxRecipeParts = 16;
	constexpr int32 MaxProcessMachines = 1 << 20;
	constexpr int32 MaxStores = 1 << 20;
	/** Batches an input or output buffer of a process machine holds. */
	constexpr int32 MaxBufferBatches = 1024;
	/** Batches one machine may finish in one step (a step is at most 60 s). */
	constexpr int32 MaxBatchesPerStep = 64;
	/** kg/m3 of a loose pile: from aerogel dust to solid osmium. */
	constexpr double MinBulkDensity = 1.0e-3;
	constexpr double MaxBulkDensity = 1.0e5;
	/** kg and m3 of one piece of a part. */
	constexpr double MinPieceMass = 1.0e-9;
	constexpr double MaxPieceMass = 1.0e9;
	constexpr double MinPieceVolume = 1.0e-12;
	constexpr double MaxPieceVolume = 1.0e6;
	/** J/(kg K), divided by the time scale. Specific heat of an item. */
	constexpr double MinItemSpecificHeat = 1.0e-6;
	constexpr double MaxItemSpecificHeat = 1.0e6;
	/** Seconds a batch takes at full speed. */
	constexpr double MinBatchSeconds = 1.0e-3;
	constexpr double MaxBatchSeconds = 1.0e7;
	/** kg or pieces of one input or output per batch. */
	constexpr double MinBatchAmount = 1.0e-9;
	constexpr double MaxBatchAmount = 1.0e9;
	/** Joules a batch gives or takes (divided by the time scale). */
	constexpr double MaxBatchJoules = 1.0e15;
	/** Recipes one machine may have in its list. */
	constexpr int32 MaxMachineRecipes = 64;

	// ---- Fires (spec 004, A5) ----
	/** J/kg, divided by the time scale. Heat of a fuel (0: no fire burns it). The most there is, uranium, gives 8e13 before that. */
	constexpr double MinFuelHeat = 1.0;
	constexpr double MaxFuelHeat = 1.0e14;
	/** Watts. The most one fire burns: a gigawatt, as MaxMachineWatts. */
	constexpr double MaxFireWatts = 1.0e9;
	/** Kinds of fuel one fire takes. */
	constexpr int32 MaxFuels = 16;
	/** Share of a fire's heat that may go up the flue. Below 1, or the fire could never heat anything. */
	constexpr double MaxFlueShare = 0.99;
	/** J/K, divided by the time scale. Heat capacity of a hearth (0: none), from a crucible to a blast furnace and more. */
	constexpr double MinHearthHeatCapacity = 1.0;
	constexpr double MaxHearthHeatCapacity = 1.0e9;
	/** W/K. From a hearth to the machine around it. */
	constexpr double MaxShellConductance = 1.0e6;
	/** kg. What a machine weighs to the heat solver (0: what its body material says). */
	constexpr double MinHeatMass = 1.0e-3;
	constexpr double MaxHeatMass = 1.0e9;

	/** Kinds of wall a world may have (walls on cell faces, spec 003a). */
	constexpr int32 MaxWallTypes = 64;
	/** Metres. Thickness of a wall: from foil to a rampart. */
	constexpr double MinWallThickness = 1.0e-5;
	constexpr double MaxWallThickness = 100.0;
	/** Layers a wall may hold its heat in (spec 004). The data uses 4, and 1 for sheet steel. */
	constexpr int32 MaxWallLayers = 8;
	/** J/(m2 K), divided by the time scale: what a wall that holds heat stores at least and at most (a metre of water, real: 4e6). */
	constexpr double MinWallHeatCapacity = 1.0e-3;
	constexpr double MaxWallHeatCapacity = 1.0e12;
	/** m2 K/W. Surface films, floors and the way to the deep ground. */
	constexpr double MaxSurfaceResistance = 1.0e6;
	/** Openings in one world, and faces of one opening. */
	constexpr int32 MaxOpenings = 1 << 20;
	constexpr int32 MaxOpeningFaces = 4096;
	/** m2 and m. The largest door there is could let an airship out. */
	constexpr double MinOpeningArea = 1.0e-6;
	constexpr double MaxOpeningArea = 1.0e6;
	constexpr double MaxOpeningHeight = 1.0e3;
	/** m. The thinnest strips an opening may be cut into, to find what flows through it. */
	constexpr double MinOpeningStrip = 1.0e-2;
	/** Discharge coefficient of openings, and the factor for openings between rooms. Real ones are below 1. */
	constexpr double MaxOpeningFactor = 1.0e2;
	/** Seconds the air of a room takes to mix. */
	constexpr double MaxMixingSeconds = 1.0e9;
	/** kg. The part of a machine that warms and cools with the room. */
	constexpr double MinHeatMass = 1.0e-3;
	constexpr double MaxHeatMass = 1.0e12;
	/** Cells. Most cells one CopySlice call returns: a 4096 x 4096 picture, 64 MB of floats. */
	constexpr int64 MaxSliceCells = 4096 * 4096;

	// ---- Fluids ----

	/** Metres, either sign. Height of a fluid node. */
	constexpr double MaxElevation = 1.0e6;
	/** Metres. Outlet head of a source or tank, head of a pump. */
	constexpr double MaxHead = 1.0e6;
	/** m3/min. Rate of a source, demand of a sink, capacity of a pipe or pump. A large river is about 1e6. */
	constexpr double MaxFlowRate = 1.0e9;
	/** m3/min. Least capacity of a pipe or pump (rates of sources and sinks may be zero). */
	constexpr double MinPipeCapacity = 1.0e-9;
	/** Metres. Length of one pipe. */
	constexpr double MinPipeLength = 1.0e-3;
	constexpr double MaxPipeLength = 1.0e6;
	/** m3. Volume a tank can hold, and volume of the fluid in one pipe (given, or worked out from capacity and length). */
	constexpr double MaxFluidVolume = 1.0e12;
	/** m3. Least volume of the fluid in one pipe: a cubic millimetre. Heat added to a pipe is divided by this. */
	constexpr double MinPipeVolume = 1.0e-9;
	/**
	 * m3/min, either sign. What a loaded node may say flowed through it last step: a million pipes
	 * at full capacity. (A pipe's own flow is never above its capacity.)
	 */
	constexpr double MaxNodeFlow = 1.0e15;

	// ---- Belts and lots ----

	// A belt carries load by volume (spec 003a): a tier has a cross-section and a speed, and its
	// capacity is their product in m3 per minute.
	/** m3 of load per metre of belt. */
	constexpr double MinBeltCrossSection = 1.0e-6;
	constexpr double MaxBeltCrossSection = 1.0e3;
	/** m/min. Speed of a belt. */
	constexpr double MinBeltMetresPerMinute = 1.0e-3;
	constexpr double MaxBeltMetresPerMinute = 1.0e5;
	/** W/K per metre of belt: heat exchange between a lot and the cell it is passing. */
	constexpr double MaxBeltHeatUAPerMetre = 1.0e9;
	constexpr int32 MaxBeltTiers = 256;
	/** Lots per minute: speed / slot length. Also the unit of the old AddBelt call, which gives it directly. */
	constexpr double MinBeltSpeed = 1.0e-3;
	constexpr double MaxBeltSpeed = 1.0e6;
	/** Metres. Length of belt one lot takes up. */
	constexpr double MinSlotLength = 1.0e-3;
	constexpr double MaxSlotLength = 1.0e3;
	/** Lots one belt can hold; its length is at most this many slot lengths (65 km at one lot per metre). */
	constexpr int32 MaxSlotsPerBelt = 1 << 16;
	/** Lots all belts of one system can hold between them: 4,000 km of belt at one lot per metre, about 450 MB. */
	constexpr int64 MaxTotalBeltSlots = 1 << 22;
	/** Lots an input or output can hold waiting. */
	constexpr int32 MaxBufferCapacity = 1 << 16;
	/** Quantity of one lot (kg or m3). A trillion: more than a year's output of a whole mining industry. */
	constexpr double MaxLotQuantity = 1.0e12;
	/** Components the component table may hold; a composition may name only components 0 .. count - 1. */
	constexpr int32 MaxComponents = 1024;
	/** Parts in one composition: one per component at most. */
	constexpr int32 MaxCompositionParts = MaxComponents;
	/** How far the fractions of a composition may be from summing to 1 (rounding is about 1e-15). */
	constexpr double FractionSumTolerance = 1.0e-9;

	/** A finite number in [Min, Max]. False for NaN and infinity. */
	FORCEINLINE bool InRange(double Value, double Min, double Max)
	{
		return Value >= Min && Value <= Max;  // every comparison with NaN is false
	}
}
