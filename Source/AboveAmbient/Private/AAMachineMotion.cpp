#include "AAMachineMotion.h"

namespace
{
	/** A loop at a share of its way: 0 at its start, 1 at its end, and beyond both. */
	FTransform LoopPose(const FAAMachineMotion& Motion, double Share)
	{
		return FTransform(FQuat(Motion.Axis, FMath::DegreesToRadians(Motion.Degrees) * Share), Motion.Axis * (Motion.Metres * Share));
	}
}

bool AAMachineMotion::KindFromName(const FString& Name, EAAMotionKind& OutKind)
{
	static const TPair<const TCHAR*, EAAMotionKind> Kinds[] = {
		{ TEXT("turn"), EAAMotionKind::Turn },
		{ TEXT("swing"), EAAMotionKind::Swing },
		{ TEXT("rock"), EAAMotionKind::Rock },
		{ TEXT("slide"), EAAMotionKind::Slide },
		{ TEXT("screw"), EAAMotionKind::Screw },
		{ TEXT("loop"), EAAMotionKind::Loop },
		{ TEXT("crank_slide"), EAAMotionKind::CrankSlide },
		{ TEXT("crank_rod"), EAAMotionKind::CrankRod },
		{ TEXT("level"), EAAMotionKind::Level },
		{ TEXT("set"), EAAMotionKind::Set },
		{ TEXT("shift"), EAAMotionKind::Shift },
		{ TEXT("run"), EAAMotionKind::Run },
	};
	for (const TPair<const TCHAR*, EAAMotionKind>& Kind : Kinds)
	{
		if (Name == Kind.Key)
		{
			OutKind = Kind.Value;
			return true;
		}
	}
	return false;
}

bool AAMachineMotion::GoesRound(EAAMotionKind Kind)
{
	return Kind <= EAAMotionKind::CrankRod;
}

FTransform AAMachineMotion::Pose(const FAAMachineMotion& Motion, double T)
{
	const double W = UE_DOUBLE_TWO_PI * T;
	// There and back once a cycle, softly at both ends.
	const double ThereAndBack = (1.0 - FMath::Cos(W)) * 0.5;

	FVector Go = FVector::ZeroVector;  // metres
	double Radians = 0.0;              // round the axis
	switch (Motion.Kind)
	{
	case EAAMotionKind::Turn:
		Radians = UE_DOUBLE_TWO_PI * FMath::Frac(T);
		break;

	case EAAMotionKind::Swing:
		Radians = FMath::DegreesToRadians(Motion.Degrees) * FMath::Sin(W);
		break;

	case EAAMotionKind::Rock:
		Radians = FMath::DegreesToRadians(Motion.Degrees) * ThereAndBack;
		break;

	case EAAMotionKind::Slide:
		Go = Motion.Axis * (Motion.Metres * ThereAndBack);
		break;

	case EAAMotionKind::Screw:
		Go = Motion.Axis * (Motion.Metres * ThereAndBack);
		Radians = FMath::DegreesToRadians(Motion.Degrees) * ThereAndBack;
		break;

	case EAAMotionKind::Loop:
		return LoopPose(Motion, FMath::Frac(T));

	case EAAMotionKind::CrankSlide:
	{
		const double Side = Motion.Radius * FMath::Sin(W);
		Go = Motion.Axis * (Motion.Radius * FMath::Cos(W) + FMath::Sqrt(FMath::Max(0.0, Motion.Rod * Motion.Rod - Side * Side)) - Motion.Radius - Motion.Rod);
		break;
	}

	case EAAMotionKind::CrankRod:
	{
		// The pivot is the crank pin. It goes round the crank while the rod leans to keep its far end on the piston's line.
		const double Side = Motion.Radius * FMath::Sin(W);
		Go = Motion.Along * (Motion.Radius * (FMath::Cos(W) - 1.0)) + (Motion.Axis ^ Motion.Along) * Side;
		Radians = Motion.Rod > 0.0 ? -FMath::Asin(FMath::Clamp(Side / Motion.Rod, -1.0, 1.0)) : 0.0;
		break;
	}

	case EAAMotionKind::Level:
		Go = Motion.Axis * (Motion.Metres * (FMath::Clamp(T, 0.0, 1.0) - 1.0));
		break;

	case EAAMotionKind::Set:
		Radians = FMath::DegreesToRadians(Motion.Low + (Motion.High - Motion.Low) * T);
		break;

	case EAAMotionKind::Shift:
		Go = Motion.Axis * (Motion.Low + (Motion.High - Motion.Low) * T);
		break;

	case EAAMotionKind::Run:
	default:
		break;
	}
	return FTransform(Radians == 0.0 ? FQuat::Identity : FQuat(Motion.Axis, Radians), Go);
}

FTransform AAMachineMotion::PoseBefore(const FAAMachineMotion& Motion, double TBefore, double T)
{
	return Motion.Kind == EAAMotionKind::Loop ? LoopPose(Motion, TBefore - FMath::FloorToDouble(T)) : Pose(Motion, TBefore);
}

FTransform AAMachineMotion::PoseInMachine(const FAAMachineMotion& Motion, double RunSeconds, double Run, double Level)
{
	switch (Motion.Kind)
	{
	case EAAMotionKind::Level:
		return Pose(Motion, Level);

	case EAAMotionKind::Set:
	{
		// As modelled is no turn at all, which need not lie between Low and High.
		const double Degrees = Run * (Motion.Low + (Motion.High - Motion.Low) * Motion.AtWork);
		return FTransform(FQuat(Motion.Axis, FMath::DegreesToRadians(Degrees)));
	}

	case EAAMotionKind::Shift:
		return FTransform(Motion.Axis * (Run * (Motion.Low + (Motion.High - Motion.Low) * Motion.AtWork)));

	case EAAMotionKind::Run:
		return FTransform::Identity;

	default:
		return Pose(Motion, RunSeconds * Motion.PerMinute / 60.0);
	}
}
