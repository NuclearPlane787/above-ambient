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

	/** Seconds. The longest single step: a day. The game ticks at 0.1 s; a fast-forward may take seconds at a time. */
	constexpr float MaxStepSeconds = 86400.0f;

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
	/** J/(kg K), game-scaled, for materials and fluids. */
	constexpr double MinSpecificHeat = 1.0e-3;
	constexpr double MaxSpecificHeat = 1.0e9;
	/** W/(m K), game-scaled. Zero is allowed: a perfect insulator. */
	constexpr double MaxConductivity = 1.0e9;
	/** W/(m2 K). Ambient loss coefficient of the heat world, and U of a heat exchanger or radiator. */
	constexpr double MaxHeatTransferCoefficient = 1.0e12;
	/** m2. Area of a heat exchanger or radiator. */
	constexpr double MaxExchangerArea = 1.0e6;
	/** m2/s. Buoyancy diffusivity of the heat world. */
	constexpr float MaxBuoyancyDiffusivity = 1.0e9f;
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

	/** Lots per minute. Speed of a belt. */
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
	/** Parts in one composition (the placeholder data has 10 components in all). */
	constexpr int32 MaxCompositionParts = 4096;
	/** How far the fractions of a composition may be from summing to 1 (rounding is about 1e-15). */
	constexpr double FractionSumTolerance = 1.0e-9;

	/** A finite number in [Min, Max]. False for NaN and infinity. */
	FORCEINLINE bool InRange(double Value, double Min, double Max)
	{
		return Value >= Min && Value <= Max;  // every comparison with NaN is false
	}
}
