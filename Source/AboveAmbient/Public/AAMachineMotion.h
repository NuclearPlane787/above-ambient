#pragma once

#include "CoreMinimal.h"

/**
 * How a moving part of a machine moves. The kinds are those of Art/machines/kit/motion.py, which the models
 * were made with: AAMachineMotion::Pose() does the same sums as its pose(), and a test holds the two together.
 */
enum class EAAMotionKind : uint8
{
	// These go round by themselves while the machine runs.
	Turn,        // round the axis, for ever
	Swing,       // round the axis, Degrees to each side
	Rock,        // round the axis, from 0 to Degrees and back
	Slide,       // along the axis, from 0 to Metres and back, in step with Rock
	Screw,       // Slide and Rock at once
	Loop,        // along the axis by Metres (and round it by Degrees), then again from the start: buckets, slats
	CrankSlide,  // along the axis, as a piston does on its crank
	CrankRod,    // the rod between a crank and its piston
	// These stand where the game puts them.
	Level,       // contents: as modelled when full, Metres lower along the axis when empty
	Set,         // a lever, valve, needle or switch: round the axis, from Low to High degrees
	Shift,       // a gate or a damper plate: along the axis, from Low to High metres
	// The part stands still and its surface runs, which the material does.
	Run,
};

/** One part's motion, in the machine's own space, metres and degrees. Which numbers count depends on the kind. */
struct FAAMachineMotion
{
	EAAMotionKind Kind = EAAMotionKind::Run;
	/** Unit vector. The part moves along it or turns round it. */
	FVector Axis = FVector::UpVector;
	/** CrankRod: unit vector from the crank to the piston. */
	FVector Along = FVector::YAxisVector;
	/** Cycles a minute at full run. */
	double PerMinute = 0.0;
	double Metres = 0.0;
	double Degrees = 0.0;
	/** Set (degrees) and Shift (metres): the two ends of the way. */
	double Low = 0.0;
	double High = 0.0;
	/** Set and Shift: where the part stands between the two ends while the machine runs, 0 to 1. */
	double AtWork = 0.6;
	/** CrankSlide and CrankRod: the crank's radius and the rod's length. */
	double Radius = 0.0;
	double Rod = 0.0;
};

/** Where the moving parts of machines are. Pure functions: the same numbers in, the same place out. */
namespace AAMachineMotion
{
	/** The kind of a name in a description ("turn", "crank_rod", ...); false if there is no such kind. */
	ABOVEAMBIENT_API bool KindFromName(const FString& Name, EAAMotionKind& OutKind);

	/** True for a kind that goes round by itself while the machine runs. */
	ABOVEAMBIENT_API bool GoesRound(EAAMotionKind Kind);

	/**
	 * The part's move at time T, to be done about its pivot; the translation is in metres. For kinds that go
	 * round, T counts cycles and at 0 the part stands as modelled. For Level, Set and Shift it is the place
	 * between the two ends, 0 to 1. This is pose() of motion.py.
	 */
	ABOVEAMBIENT_API FTransform Pose(const FAAMachineMotion& Motion, double T);

	/**
	 * Where a part that goes round stood at TBefore, for a part that stands at T now. A loop that has begun
	 * again in between is followed back past its start, as if it had gone straight on: its buckets have moved
	 * on by a little and not back by a whole bucket, which is what motion blur has to know.
	 */
	ABOVEAMBIENT_API FTransform PoseBefore(const FAAMachineMotion& Motion, double TBefore, double T);

	/**
	 * How long a machine has run, in seconds at full speed: what its belts and its parts go by. The material
	 * does the same sum for the belts from the machine's numbers 2 (Run) and 3 (Phase) and the world's time.
	 */
	inline double RunSeconds(double WorldSeconds, double Run, double Phase) { return Phase + Run * WorldSeconds; }

	/**
	 * The part's move in a machine that has run for RunSeconds and runs at Run, 0 (stands) to 1 (full speed).
	 * What goes round stays where it was when the machine stops. A lever or a gate stands as modelled while
	 * the machine is off, at its working place at full run, and between the two while the machine runs up or
	 * down. Level is how full the machine is, 0 to 1.
	 */
	ABOVEAMBIENT_API FTransform PoseInMachine(const FAAMachineMotion& Motion, double RunSeconds, double Run, double Level);
}
