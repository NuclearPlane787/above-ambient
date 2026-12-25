#include "AAMachineModels.h"

#include "AAGameViews.h"
#include "AboveAmbient.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// ---------------------------------------------------------------------------------------------------
// Turning
// ---------------------------------------------------------------------------------------------------

FIntVector AAMachine::TurnedCells(const FIntVector& Cells, uint8 QuarterTurns)
{
	return (QuarterTurns & 1) == 0 ? Cells : FIntVector(Cells.Y, Cells.X, Cells.Z);
}

FVector AAMachine::TurnPoint(const FVector& Point, const FIntVector& Cells, uint8 QuarterTurns)
{
	const double W = Cells.X;
	const double D = Cells.Y;
	switch (QuarterTurns & 3)
	{
	case 1: return FVector(D - Point.Y, Point.X, Point.Z);
	case 2: return FVector(W - Point.X, D - Point.Y, Point.Z);
	case 3: return FVector(Point.Y, W - Point.X, Point.Z);
	default: return Point;
	}
}

FVector AAMachine::TurnDirection(const FVector& Direction, uint8 QuarterTurns)
{
	switch (QuarterTurns & 3)
	{
	case 1: return FVector(-Direction.Y, Direction.X, Direction.Z);
	case 2: return FVector(-Direction.X, -Direction.Y, Direction.Z);
	case 3: return FVector(Direction.Y, -Direction.X, Direction.Z);
	default: return Direction;
	}
}

FIntVector AAMachine::TurnDirection(const FIntVector& Direction, uint8 QuarterTurns)
{
	switch (QuarterTurns & 3)
	{
	case 1: return FIntVector(-Direction.Y, Direction.X, Direction.Z);
	case 2: return FIntVector(-Direction.X, -Direction.Y, Direction.Z);
	case 3: return FIntVector(Direction.Y, -Direction.X, Direction.Z);
	default: return Direction;
	}
}

FIntVector AAMachine::TurnCell(const FIntVector& Cell, const FIntVector& Cells, uint8 QuarterTurns)
{
	// The corner that is lowest after the turn is another one than before.
	switch (QuarterTurns & 3)
	{
	case 1: return FIntVector(Cells.Y - 1 - Cell.Y, Cell.X, Cell.Z);
	case 2: return FIntVector(Cells.X - 1 - Cell.X, Cells.Y - 1 - Cell.Y, Cell.Z);
	case 3: return FIntVector(Cell.Y, Cells.X - 1 - Cell.X, Cell.Z);
	default: return Cell;
	}
}

FBox AAMachine::TurnBox(const FBox& Box, const FIntVector& Cells, uint8 QuarterTurns)
{
	const FVector A = TurnPoint(Box.Min, Cells, QuarterTurns);
	const FVector B = TurnPoint(Box.Max, Cells, QuarterTurns);
	return FBox(A.ComponentMin(B), A.ComponentMax(B));
}

FAAMachinePort AAMachine::TurnPort(const FAAMachinePort& Port, const FIntVector& Cells, uint8 QuarterTurns)
{
	FAAMachinePort Turned = Port;
	Turned.At = TurnPoint(Port.At, Cells, QuarterTurns);
	Turned.Facing = TurnDirection(Port.Facing, QuarterTurns);
	return Turned;
}

FTransform AAMachine::MachineTransform(const FIntVector& Origin, const FIntVector& Cells, uint8 QuarterTurns, double Lift)
{
	// The quarter turns written out, so that a turned machine stands on the grid to the last digit.
	static const FQuat Turns[4] = {
		FQuat::Identity,
		FQuat(0.0, 0.0, UE_DOUBLE_HALF_SQRT_2, UE_DOUBLE_HALF_SQRT_2),
		FQuat(0.0, 0.0, 1.0, 0.0),
		FQuat(0.0, 0.0, UE_DOUBLE_HALF_SQRT_2, -UE_DOUBLE_HALF_SQRT_2),
	};
	return FTransform(Turns[QuarterTurns & 3], (FVector(Origin) + TurnPoint(FVector(0.0, 0.0, Lift), Cells, QuarterTurns)) * CellCm);
}

FTransform AAMachine::PartTransform(const FAAMachinePart& Part, double RunSeconds, double Run, double Level)
{
	const FTransform Move = AAMachineMotion::PoseInMachine(Part.Motion, RunSeconds, Run, Level);
	return FTransform(Move.GetRotation(), (Part.Pivot + Move.GetTranslation()) * CellCm);
}

FTransform AAMachine::PartTransformBefore(const FAAMachinePart& Part, double RunSecondsBefore, double RunSeconds)
{
	const double CyclesPerSecond = Part.Motion.PerMinute / 60.0;
	const FTransform Move = AAMachineMotion::PoseBefore(Part.Motion, RunSecondsBefore * CyclesPerSecond, RunSeconds * CyclesPerSecond);
	return FTransform(Move.GetRotation(), (Part.Pivot + Move.GetTranslation()) * CellCm);
}

void AAMachine::GetBoxes(const FAAMachineModel& Model, const FIntVector& Origin, uint8 QuarterTurns, TArray<FBox>& OutBoxes, double Lift)
{
	OutBoxes.Reset(Model.Collision.Num());
	for (const FBox& Box : Model.Collision)
	{
		OutBoxes.Add(TurnBox(Box, Model.Cells, QuarterTurns).ShiftBy(FVector(Origin) + FVector(0.0, 0.0, Lift)));
	}
}

void AAMachine::GetPorts(const FAAMachineModel& Model, const FIntVector& Origin, uint8 QuarterTurns, TArray<FAAMachinePort>& OutPorts, double Lift)
{
	OutPorts.Reset(Model.Ports.Num());
	for (const FAAMachinePort& Port : Model.Ports)
	{
		FAAMachinePort& Turned = OutPorts.Add_GetRef(TurnPort(Port, Model.Cells, QuarterTurns));
		Turned.At += FVector(Origin) + FVector(0.0, 0.0, Lift);
	}
}

void AAMachine::GetMeshes(const FAAMachineModel& Model, const FIntVector& Origin, uint8 QuarterTurns, TArray<FAAMachineMesh>& OutMeshes, double Lift)
{
	const FTransform Whole = MachineTransform(Origin, Model.Cells, QuarterTurns, Lift);
	OutMeshes.Reset(1 + Model.Parts.Num());
	OutMeshes.Add({ Model.Body, Whole });
	for (const FAAMachinePart& Part : Model.Parts)
	{
		OutMeshes.Add({ Part.Mesh, PartTransform(Part, 0.0, 0.0, 1.0) * Whole });
	}
}

// ---------------------------------------------------------------------------------------------------
// Frost, glow and running
// ---------------------------------------------------------------------------------------------------

double AAFrost::Target(double BodyCelsius)
{
	return FMath::Clamp((BeginsCelsius - BodyCelsius) / (BeginsCelsius - FullCelsius), 0.0, 1.0);
}

double AAFrost::Step(double Frost, double BodyCelsius, double SimSeconds)
{
	const double Change = Target(BodyCelsius) - Frost;
	return Frost + FMath::Clamp(Change, -SimSeconds / SecondsToThaw, SimSeconds / SecondsToFreeze);
}

double AAFrost::Glow(double HearthCelsius)
{
	return FMath::Clamp((HearthCelsius - GlowBeginsCelsius) / (GlowFullCelsius - GlowBeginsCelsius), 0.0, 1.0);
}

double AAFrost::Flame(double Share)
{
	return Share > 0.0 ? FMath::Lerp(SmallestFlame, 1.0, FMath::Min(Share, 1.0)) : 0.0;
}

double AAFrost::StepFire(double Fire, double Target, double SimSeconds)
{
	return Fire + FMath::Clamp(Target - Fire, -SimSeconds / SecondsToDieDown, SimSeconds / SecondsToLight);
}

void AAFrost::StepLook(FAASlowLook& Slow, const FAAMachineLook& Look, double SimSeconds)
{
	Slow.Frost = Step(Slow.Frost, Look.BodyCelsius, SimSeconds);
	Slow.Fire = StepFire(Slow.Fire, Flame(Look.Fire), SimSeconds);
}

double AAFrost::FireGlow(double Fire)
{
	// It begins where the glow does: so one sees it from the first moment, and it never jumps.
	return Fire > 0.0 ? FMath::Lerp(GlowShowsFrom, FullFireGlow, FMath::Min(Fire, 1.0)) : 0.0;
}

double AAFrost::Shine(double Heat)
{
	return FMath::Clamp((Heat - GlowShowsFrom) / (1.0 - GlowShowsFrom), 0.0, 1.0);
}

double AAFrost::StepRun(double Run, double Target, double Seconds)
{
	return Run + FMath::Clamp(Target - Run, -Seconds / SecondsToRunDown, Seconds / SecondsToRunUp);
}

double AAFrost::StartRunSeconds(int32 PieceId)
{
	// Steps of the golden ratio never fall into a pattern. A minute is longer than any part's cycle.
	return 60.0 * FMath::Frac(0.6180339887498949 * PieceId);
}

// ---------------------------------------------------------------------------------------------------
// Reading descriptions
// ---------------------------------------------------------------------------------------------------

namespace
{
	/** Reads values out of a description and keeps the first thing that was wrong. */
	struct FAAMachineDescriptionReader
	{
		FString Error;

		bool Fail(const FString& What)
		{
			if (Error.IsEmpty())
			{
				Error = What;
			}
			return false;
		}

		bool Number(const FJsonObject& Object, const TCHAR* Key, const FString& Where, double& Out)
		{
			return Object.TryGetNumberField(Key, Out) && FMath::IsFinite(Out)
				? true : Fail(FString::Printf(TEXT("%s has no number \"%s\""), *Where, Key));
		}

		bool Text(const FJsonObject& Object, const TCHAR* Key, const FString& Where, FString& Out)
		{
			return Object.TryGetStringField(Key, Out) && !Out.IsEmpty()
				? true : Fail(FString::Printf(TEXT("%s has no text \"%s\""), *Where, Key));
		}

		bool List(const FJsonObject& Object, const TCHAR* Key, const FString& Where, const TArray<TSharedPtr<FJsonValue>>*& Out)
		{
			return Object.TryGetArrayField(Key, Out)
				? true : Fail(FString::Printf(TEXT("%s has no list \"%s\""), *Where, Key));
		}

		bool Vector(const TArray<TSharedPtr<FJsonValue>>& Values, const FString& Where, FVector& Out)
		{
			double Numbers[3] = { 0.0, 0.0, 0.0 };
			for (int32 Index = 0; Index < 3; ++Index)
			{
				if (Values.Num() != 3 || !Values[Index].IsValid() || !Values[Index]->TryGetNumber(Numbers[Index]) || !FMath::IsFinite(Numbers[Index]))
				{
					return Fail(FString::Printf(TEXT("%s is not three numbers"), *Where));
				}
			}
			Out = FVector(Numbers[0], Numbers[1], Numbers[2]);
			return true;
		}

		bool Vector(const FJsonObject& Object, const TCHAR* Key, const FString& Where, FVector& Out)
		{
			const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
			return List(Object, Key, Where, Values) && Vector(*Values, FString::Printf(TEXT("\"%s\" of %s"), Key, *Where), Out);
		}

		bool Direction(const FJsonObject& Object, const TCHAR* Key, const FString& Where, FVector& Out)
		{
			if (!Vector(Object, Key, Where, Out))
			{
				return false;
			}
			return Out.Normalize(1.0e-6) ? true : Fail(FString::Printf(TEXT("\"%s\" of %s has no length"), Key, *Where));
		}
	};

	/** The object inside a JSON value, or null. */
	const FJsonObject* MachineJsonObject(const TSharedPtr<FJsonValue>& Value)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		return Value.IsValid() && Value->TryGetObject(Object) && Object != nullptr ? Object->Get() : nullptr;
	}

	/** An asset path of a mesh in a model's folder. The names go into paths, so only plain characters are allowed. */
	bool MachineMeshPath(FAAMachineDescriptionReader& Reader, FName Model, const FString& Mesh, FSoftObjectPath& Out)
	{
		for (const TCHAR Character : Mesh)
		{
			if (!FChar::IsAlnum(Character) && Character != TEXT('_'))
			{
				return Reader.Fail(FString::Printf(TEXT("\"%s\" is no name for a mesh"), *Mesh));
			}
		}
		Out = FSoftObjectPath(FString::Printf(TEXT("/Game/Machines/%s/%s.%s"), *Model.ToString(), *Mesh, *Mesh));
		return true;
	}

	bool MachineMeshExists(const FSoftObjectPath& Path)
	{
		return FPackageName::DoesPackageExist(Path.GetLongPackageName());
	}

	bool ReadMachinePort(FAAMachineDescriptionReader& Reader, const FJsonObject& Object, const FString& Where, FAAMachinePort& Out)
	{
		FString Kind;
		FString Facing;
		if (!Reader.Text(Object, TEXT("kind"), Where, Kind) || !Reader.Text(Object, TEXT("name"), Where, Out.Name)
			|| !Reader.Vector(Object, TEXT("at"), Where, Out.At) || !Reader.Text(Object, TEXT("facing"), Where, Facing))
		{
			return false;
		}
		if (Kind == TEXT("item")) { Out.Kind = EAAMachinePortKind::Item; }
		else if (Kind == TEXT("pipe")) { Out.Kind = EAAMachinePortKind::Pipe; }
		else if (Kind == TEXT("wire")) { Out.Kind = EAAMachinePortKind::Wire; }
		else if (Kind == TEXT("hand")) { Out.Kind = EAAMachinePortKind::Hand; }
		else if (Kind == TEXT("rope")) { Out.Kind = EAAMachinePortKind::Rope; }
		else
		{
			return Reader.Fail(FString::Printf(TEXT("%s is of an unknown kind, \"%s\""), *Where, *Kind));
		}

		if (Facing == TEXT("+x")) { Out.Facing = FIntVector(1, 0, 0); }
		else if (Facing == TEXT("-x")) { Out.Facing = FIntVector(-1, 0, 0); }
		else if (Facing == TEXT("+y")) { Out.Facing = FIntVector(0, 1, 0); }
		else if (Facing == TEXT("-y")) { Out.Facing = FIntVector(0, -1, 0); }
		else if (Facing == TEXT("+z")) { Out.Facing = FIntVector(0, 0, 1); }
		else if (Facing == TEXT("-z")) { Out.Facing = FIntVector(0, 0, -1); }
		else
		{
			return Reader.Fail(FString::Printf(TEXT("%s looks to \"%s\", which is no direction"), *Where, *Facing));
		}

		// Only a hand has no way in or out.
		FString Way;
		Object.TryGetStringField(TEXT("way"), Way);
		if (Way == TEXT("in")) { Out.Way = EAAMachinePortWay::In; }
		else if (Way == TEXT("out")) { Out.Way = EAAMachinePortWay::Out; }
		else if (Way == TEXT("both")) { Out.Way = EAAMachinePortWay::Both; }
		else if (Out.Kind == EAAMachinePortKind::Hand && Way.IsEmpty()) { Out.Way = EAAMachinePortWay::None; }
		else
		{
			return Reader.Fail(FString::Printf(TEXT("%s goes neither in nor out"), *Where));
		}
		return true;
	}

	bool ReadMachineMotion(FAAMachineDescriptionReader& Reader, const FJsonObject& Object, const FString& Where, FAAMachineMotion& Out)
	{
		FString Kind;
		if (!Reader.Text(Object, TEXT("kind"), Where, Kind))
		{
			return false;
		}
		if (!AAMachineMotion::KindFromName(Kind, Out.Kind))
		{
			return Reader.Fail(FString::Printf(TEXT("%s moves in an unknown way, \"%s\""), *Where, *Kind));
		}
		if (AAMachineMotion::GoesRound(Out.Kind) && !Reader.Number(Object, TEXT("per_minute"), Where, Out.PerMinute))
		{
			return false;
		}
		switch (Out.Kind)
		{
		case EAAMotionKind::Swing:
		case EAAMotionKind::Rock:
			return Reader.Number(Object, TEXT("degrees"), Where, Out.Degrees);

		case EAAMotionKind::Slide:
		case EAAMotionKind::Level:
			return Reader.Number(Object, TEXT("metres"), Where, Out.Metres);

		case EAAMotionKind::Screw:
			return Reader.Number(Object, TEXT("metres"), Where, Out.Metres) && Reader.Number(Object, TEXT("degrees"), Where, Out.Degrees);

		case EAAMotionKind::Loop:
			// Most loops only travel; slats in a curve also turn.
			Object.TryGetNumberField(TEXT("degrees"), Out.Degrees);
			return Reader.Number(Object, TEXT("metres"), Where, Out.Metres);

		case EAAMotionKind::CrankSlide:
		case EAAMotionKind::CrankRod:
			if (!Reader.Number(Object, TEXT("radius"), Where, Out.Radius) || !Reader.Number(Object, TEXT("rod"), Where, Out.Rod)
				|| (Out.Kind == EAAMotionKind::CrankRod && !Reader.Direction(Object, TEXT("along"), Where, Out.Along)))
			{
				return false;
			}
			return Out.Radius > 0.0 && Out.Rod > Out.Radius
				? true : Reader.Fail(FString::Printf(TEXT("%s has a rod that is no longer than its crank"), *Where));

		case EAAMotionKind::Set:
		case EAAMotionKind::Shift:
			return Reader.Number(Object, TEXT("low"), Where, Out.Low) && Reader.Number(Object, TEXT("high"), Where, Out.High)
				&& Reader.Number(Object, TEXT("run"), Where, Out.AtWork);

		default:
			return true;
		}
	}

	/** Finds out where a machine's fire shines out, from its ports. */
	void FindMachineFire(FAAMachineModel& Model)
	{
		// The doors a fire shines through, by the names that Art/machines gives them.
		static const TCHAR* const Doors[] = { TEXT("door"), TEXT("hearth"), TEXT("left fire mouth"), TEXT("right fire mouth") };
		// So close that nothing of the machine stands in the light. It shines away from the machine: the stones
		// round a door would be brighter than the fire in it.
		constexpr double Before = 0.1;
		int32 Count = 0;
		for (const FAAMachinePort& Port : Model.Ports)
		{
			for (const TCHAR* Door : Doors)
			{
				if (Port.Kind == EAAMachinePortKind::Hand && Port.Name == Door)
				{
					const FVector Way(Port.Facing);
					const double Front = (Way | Model.Size.GetCenter()) + (Way.GetAbs() | Model.Size.GetExtent());
					Model.Fire += Port.At + Way * (Front + Before - (Way | Port.At));
					Model.FireWay += Way;
					++Count;
				}
			}
		}
		Model.bHasFire = Count > 0;
		Model.Fire /= FMath::Max(Count, 1);
		Model.FireWay.Normalize();
	}

	bool ReadMachineModel(FAAMachineDescriptionReader& Reader, const FJsonObject& Object, FName Name, FAAMachineModel& Out)
	{
		const FString Whole(TEXT("the description"));
		Out.Name = Name;

		FString Id;
		FString Body;
		FVector Cells;
		if (!Reader.Text(Object, TEXT("id"), Whole, Id) || !Reader.Vector(Object, TEXT("cells"), Whole, Cells) || !Reader.Text(Object, TEXT("body"), Whole, Body))
		{
			return false;
		}
		if (Id != Name.ToString())
		{
			return Reader.Fail(FString::Printf(TEXT("it describes \"%s\""), *Id));
		}
		Out.Cells = FIntVector(FMath::RoundToInt32(Cells.X), FMath::RoundToInt32(Cells.Y), FMath::RoundToInt32(Cells.Z));
		if (FVector(Out.Cells) != Cells || Out.Cells.GetMin() < 1 || Out.Cells.GetMax() > 64)
		{
			return Reader.Fail(TEXT("\"cells\" are not three whole numbers from 1 to 64"));
		}
		if (!MachineMeshPath(Reader, Name, Body, Out.Body))
		{
			return false;
		}

		// The size is a pair for each axis.
		const TArray<TSharedPtr<FJsonValue>>* Sizes = nullptr;
		if (!Reader.List(Object, TEXT("size"), Whole, Sizes))
		{
			return false;
		}
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const TArray<TSharedPtr<FJsonValue>>* Ends = nullptr;
			double Low = 0.0;
			double High = 0.0;
			if (Sizes->Num() != 3 || !(*Sizes)[Axis].IsValid() || !(*Sizes)[Axis]->TryGetArray(Ends) || Ends->Num() != 2
				|| !(*Ends)[0].IsValid() || !(*Ends)[0]->TryGetNumber(Low) || !(*Ends)[1].IsValid() || !(*Ends)[1]->TryGetNumber(High) || Low >= High)
			{
				return Reader.Fail(TEXT("\"size\" is not three pairs of numbers"));
			}
			Out.Size.Min[Axis] = Low;
			Out.Size.Max[Axis] = High;
		}
		Out.Size.IsValid = 1;

		const TArray<TSharedPtr<FJsonValue>>* Boxes = nullptr;
		if (!Reader.List(Object, TEXT("collision"), Whole, Boxes))
		{
			return false;
		}
		for (int32 Index = 0; Index < Boxes->Num(); ++Index)
		{
			const FString Where = FString::Printf(TEXT("collision box %d"), Index);
			const TArray<TSharedPtr<FJsonValue>>* Corners = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Low = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* High = nullptr;
			FBox Box(ForceInit);
			if (!(*Boxes)[Index].IsValid() || !(*Boxes)[Index]->TryGetArray(Corners) || Corners->Num() != 2
				|| !(*Corners)[0].IsValid() || !(*Corners)[0]->TryGetArray(Low) || !(*Corners)[1].IsValid() || !(*Corners)[1]->TryGetArray(High))
			{
				return Reader.Fail(FString::Printf(TEXT("%s is not two corners"), *Where));
			}
			if (!Reader.Vector(*Low, Where, Box.Min) || !Reader.Vector(*High, Where, Box.Max))
			{
				return false;
			}
			if (Box.Min.X >= Box.Max.X || Box.Min.Y >= Box.Max.Y || Box.Min.Z >= Box.Max.Z)
			{
				return Reader.Fail(FString::Printf(TEXT("%s is empty"), *Where));
			}
			Box.IsValid = 1;
			Out.Collision.Add(Box);
		}
		if (Out.Collision.Num() == 0)
		{
			return Reader.Fail(TEXT("it has no collision boxes"));
		}

		const TArray<TSharedPtr<FJsonValue>>* Ports = nullptr;
		if (!Reader.List(Object, TEXT("ports"), Whole, Ports))
		{
			return false;
		}
		for (int32 Index = 0; Index < Ports->Num(); ++Index)
		{
			const FString Where = FString::Printf(TEXT("port %d"), Index);
			const FJsonObject* Port = MachineJsonObject((*Ports)[Index]);
			if (Port == nullptr)
			{
				return Reader.Fail(FString::Printf(TEXT("%s is no object"), *Where));
			}
			if (!ReadMachinePort(Reader, *Port, Where, Out.Ports.AddDefaulted_GetRef()))
			{
				return false;
			}
		}
		FindMachineFire(Out);

		// Icicles are a mesh of their own. A crate has none.
		const TSharedPtr<FJsonObject>* Ice = nullptr;
		if (Object.HasField(TEXT("ice")))
		{
			const FString Where(TEXT("\"ice\""));
			FString Mesh;
			if (!Object.TryGetObjectField(TEXT("ice"), Ice) || !Ice->IsValid())
			{
				return Reader.Fail(FString::Printf(TEXT("%s is no object"), *Where));
			}
			if (!Reader.Text(**Ice, TEXT("mesh"), Where, Mesh) || !MachineMeshPath(Reader, Name, Mesh, Out.Ice) || !Reader.Number(**Ice, TEXT("from"), Where, Out.IceAbove))
			{
				return false;
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
		if (!Reader.List(Object, TEXT("moving"), Whole, Parts))
		{
			return false;
		}
		for (int32 Index = 0; Index < Parts->Num(); ++Index)
		{
			FString Where = FString::Printf(TEXT("moving part %d"), Index);
			const FJsonObject* Part = MachineJsonObject((*Parts)[Index]);
			if (Part == nullptr)
			{
				return Reader.Fail(FString::Printf(TEXT("%s is no object"), *Where));
			}
			FString PartName;
			FString Mesh;
			if (!Reader.Text(*Part, TEXT("name"), Where, PartName))
			{
				return false;
			}
			Where = FString::Printf(TEXT("moving part \"%s\""), *PartName);
			FAAMachinePart& New = Out.Parts.AddDefaulted_GetRef();
			New.Name = FName(*PartName);
			const TSharedPtr<FJsonObject>* Motion = nullptr;
			if (!Reader.Text(*Part, TEXT("mesh"), Where, Mesh) || !MachineMeshPath(Reader, Name, Mesh, New.Mesh)
				|| !Reader.Vector(*Part, TEXT("pivot"), Where, New.Pivot) || !Reader.Direction(*Part, TEXT("axis"), Where, New.Motion.Axis))
			{
				return false;
			}
			if (!Part->TryGetObjectField(TEXT("motion"), Motion) || !Motion->IsValid())
			{
				return Reader.Fail(FString::Printf(TEXT("%s has no \"motion\""), *Where));
			}
			if (!ReadMachineMotion(Reader, **Motion, Where, New.Motion))
			{
				return false;
			}
		}
		return true;
	}
}

bool FAAMachineModels::Parse(FName Name, const FString& Text, bool bMeshesMustExist, FAAMachineModel& OutModel, FString& OutError)
{
	OutModel = FAAMachineModel();
	OutError.Reset();

	TSharedPtr<FJsonObject> Object;
	const TSharedRef<TJsonReader<>> Json = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Json, Object) || !Object.IsValid())
	{
		OutError = FString::Printf(TEXT("it is not JSON (%s)"), Json->GetErrorMessage().IsEmpty() ? TEXT("empty") : *Json->GetErrorMessage());
		return false;
	}

	FAAMachineDescriptionReader Reader;
	if (!ReadMachineModel(Reader, *Object, Name, OutModel))
	{
		OutError = Reader.Error;
		return false;
	}
	if (!bMeshesMustExist)
	{
		return true;
	}

	// The meshes: a model without one of them would come out in pieces.
	TArray<FSoftObjectPath> Meshes = { OutModel.Body };
	for (const FAAMachinePart& Part : OutModel.Parts)
	{
		Meshes.Add(Part.Mesh);
	}
	if (OutModel.HasIce())
	{
		Meshes.Add(OutModel.Ice);
	}
	for (const FSoftObjectPath& Mesh : Meshes)
	{
		if (!MachineMeshExists(Mesh))
		{
			OutError = FString::Printf(TEXT("its mesh %s is missing"), *Mesh.GetLongPackageName());
			return false;
		}
	}
	return true;
}

TConstArrayView<FName> FAAMachineModels::Names()
{
	static const FName All[] = {
		FName(TEXT("stove")), FName(TEXT("bloomery")), FName(TEXT("crusher")), FName(TEXT("kiln")),
		FName(TEXT("press")), FName(TEXT("assembler")), FName(TEXT("bin")), FName(TEXT("crate")),
	};
	return MakeArrayView(All);
}

FString FAAMachineModels::DefaultFolder()
{
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Machines"), TEXT("Json"));
}

const FAAMachineModels& FAAMachineModels::Get()
{
	static FAAMachineModels Models;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		Models.Load(DefaultFolder(), /*bMeshesMustExist*/ true);
		if (Models.IsAvailable())
		{
			UE_LOG(LogAboveAmbient, Log, TEXT("AAMachines: %d models read"), Models.Models.Num());
		}
		else
		{
			// Not an error of the game: a fresh copy of the project has no Content/Machines.
			for (const FString& Problem : Models.Problems)
			{
				UE_LOG(LogAboveAmbient, Warning, TEXT("AAMachines: %s"), *Problem);
			}
		}
	}
	return Models;
}

void FAAMachineModels::Load(const FString& Folder, bool bMeshesMustExist)
{
	Models.Reset();
	Problems.Reset();
	if (!FPaths::DirectoryExists(Folder))
	{
		Problems.Add(FString::Printf(TEXT("there is no folder %s; Art/machines/build.ps1 -Unreal builds it"), *Folder));
		return;
	}
	for (const FName Name : Names())
	{
		const FString Path = FPaths::Combine(Folder, Name.ToString() + TEXT(".json"));
		FString Text;
		if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToString(Text, *Path))
		{
			Problems.Add(FString::Printf(TEXT("%s: the file is missing"), *Path));
			continue;
		}
		FAAMachineModel Model;
		FString Error;
		if (Parse(Name, Text, bMeshesMustExist, Model, Error))
		{
			Models.Add(Name, MoveTemp(Model));
		}
		else
		{
			Problems.Add(FString::Printf(TEXT("%s: %s"), *Path, *Error));
		}
	}
}

const FAAMachineModel* FAAMachineModels::Find(FName Name) const
{
	return Models.Find(Name);
}

FText FAAMachineModels::GetMissingText() const
{
	return IsAvailable() ? FText::GetEmpty() : NSLOCTEXT("AboveAmbient", "MachineModelsMissing",
		"The machine models are not built, so machines are gray boxes. To build them: Art\\machines\\build.ps1 -Unreal");
}
