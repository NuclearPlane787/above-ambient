#include "AABuildTypes.h"

namespace
{
	// Gray-box shape numbers, metres. Placeholders.
	constexpr double WallThickness = 0.2;
	constexpr double DoorLeafThickness = 0.08;
	constexpr double RoofThickness = 0.3;

	FVector ToVector(const FIntVector& V)
	{
		return FVector(V.X, V.Y, V.Z);
	}

	/**
	 * A box given in wall space (Along, Depth, Up): Along runs from the wall's Origin along the wall,
	 * Depth runs from the wall's plane into the inside, Up is height above the wall's base.
	 */
	FAAPiecePart WallPart(const FAAPiece& Piece, EAAPartLook Look, double Along0, double Along1, double Depth0, double Depth1, double Up0, double Up1)
	{
		const FVector Origin = ToVector(Piece.Origin);
		const FVector Along = ToVector(AABuild::WallAlong(Piece.Rotation));
		const FVector Inward = -ToVector(AABuild::WallNormal(Piece.Rotation));
		const FVector Up(0.0, 0.0, 1.0);
		const FVector A = Origin + Along * Along0 + Inward * Depth0 + Up * Up0;
		const FVector B = Origin + Along * Along1 + Inward * Depth1 + Up * Up1;
		FAAPiecePart Part;
		Part.Look = Look;
		Part.Min = A.ComponentMin(B);
		Part.Max = A.ComponentMax(B);
		return Part;
	}

	FAAPiecePart BoxPart(EAAPartLook Look, const FVector& Min, const FVector& Max, EAAPartMesh Mesh = EAAPartMesh::Cube)
	{
		FAAPiecePart Part;
		Part.Mesh = Mesh;
		Part.Look = Look;
		Part.Min = Min;
		Part.Max = Max;
		return Part;
	}
}

const TCHAR* AABuild::TypeName(EAAPieceType Type)
{
	switch (Type)
	{
	case EAAPieceType::Foundation: return TEXT("Foundation");
	case EAAPieceType::Wall: return TEXT("Wall");
	case EAAPieceType::DoorWall: return TEXT("Wall with door");
	case EAAPieceType::Roof: return TEXT("Roof");
	case EAAPieceType::Stove: return TEXT("Stove");
	case EAAPieceType::Bloomery: return TEXT("Bloomery");
	case EAAPieceType::BrickWall: return TEXT("Brick wall");
	case EAAPieceType::RoofVent: return TEXT("Roof with vent");
	case EAAPieceType::WallVent: return TEXT("Wall with vent");
	case EAAPieceType::Kiln: return TEXT("Kiln");
	case EAAPieceType::Crusher: return TEXT("Crusher");
	case EAAPieceType::Press: return TEXT("Press");
	case EAAPieceType::Assembler: return TEXT("Assembler");
	case EAAPieceType::Store: return TEXT("Store");
	case EAAPieceType::Board: return TEXT("Board");
	default: return TEXT("?");
	}
}

FText AABuild::DisplayName(EAAPieceType Type)
{
	switch (Type)
	{
	case EAAPieceType::Foundation: return NSLOCTEXT("AboveAmbient", "Piece_Foundation", "Foundation");
	case EAAPieceType::Wall: return NSLOCTEXT("AboveAmbient", "Piece_Wall", "Timber wall");
	case EAAPieceType::DoorWall: return NSLOCTEXT("AboveAmbient", "Piece_DoorWall", "Timber wall with door");
	case EAAPieceType::Roof: return NSLOCTEXT("AboveAmbient", "Piece_Roof", "Timber roof");
	case EAAPieceType::Stove: return NSLOCTEXT("AboveAmbient", "Piece_Stove", "Stove");
	case EAAPieceType::Bloomery: return NSLOCTEXT("AboveAmbient", "Piece_Bloomery", "Bloomery");
	case EAAPieceType::BrickWall: return NSLOCTEXT("AboveAmbient", "Piece_BrickWall", "Brick wall");
	case EAAPieceType::RoofVent: return NSLOCTEXT("AboveAmbient", "Piece_RoofVent", "Roof with vent");
	case EAAPieceType::WallVent: return NSLOCTEXT("AboveAmbient", "Piece_WallVent", "Timber wall with vent");
	case EAAPieceType::Kiln: return NSLOCTEXT("AboveAmbient", "Piece_Kiln", "Kiln");
	case EAAPieceType::Crusher: return NSLOCTEXT("AboveAmbient", "Piece_Crusher", "Crusher");
	case EAAPieceType::Press: return NSLOCTEXT("AboveAmbient", "Piece_Press", "Press");
	case EAAPieceType::Assembler: return NSLOCTEXT("AboveAmbient", "Piece_Assembler", "Assembler");
	case EAAPieceType::Store: return NSLOCTEXT("AboveAmbient", "Piece_Store", "Store");
	case EAAPieceType::Board: return NSLOCTEXT("AboveAmbient", "Piece_Board", "Notice board");
	default: return FText::GetEmpty();
	}
}

FName AABuild::ModelName(EAAPieceType Type)
{
	switch (Type)
	{
	case EAAPieceType::Stove: return TEXT("stove");
	case EAAPieceType::Bloomery: return TEXT("bloomery");
	case EAAPieceType::Kiln: return TEXT("kiln");
	case EAAPieceType::Crusher: return TEXT("crusher");
	case EAAPieceType::Press: return TEXT("press");
	case EAAPieceType::Assembler: return TEXT("assembler");
	case EAAPieceType::Store: return TEXT("bin");
	default: return NAME_None;
	}
}

FIntVector AABuild::MachineCells(EAAPieceType Type)
{
	switch (Type)
	{
	case EAAPieceType::Stove: return FIntVector(1, 1, 1);
	case EAAPieceType::Bloomery: return FIntVector(2, 2, 3);
	case EAAPieceType::Kiln: return FIntVector(3, 3, 3);
	case EAAPieceType::Crusher: return FIntVector(2, 3, 2);
	case EAAPieceType::Press: return FIntVector(2, 2, 3);
	case EAAPieceType::Assembler: return FIntVector(3, 3, 2);
	case EAAPieceType::Store: return FIntVector(2, 2, 2);
	case EAAPieceType::Board: return FIntVector(1, 1, 2);
	default: return FIntVector::ZeroValue;
	}
}

const TCHAR* AABuild::TypeId(EAAPieceType Type)
{
	// Written into save files: never rename one of these.
	switch (Type)
	{
	case EAAPieceType::Foundation: return TEXT("Foundation");
	case EAAPieceType::Wall: return TEXT("Wall");
	case EAAPieceType::DoorWall: return TEXT("DoorWall");
	case EAAPieceType::Roof: return TEXT("Roof");
	case EAAPieceType::Stove: return TEXT("Stove");
	case EAAPieceType::Bloomery: return TEXT("Bloomery");
	case EAAPieceType::BrickWall: return TEXT("BrickWall");
	case EAAPieceType::RoofVent: return TEXT("RoofVent");
	case EAAPieceType::WallVent: return TEXT("WallVent");
	case EAAPieceType::Kiln: return TEXT("Kiln");
	case EAAPieceType::Crusher: return TEXT("Crusher");
	case EAAPieceType::Press: return TEXT("Press");
	case EAAPieceType::Assembler: return TEXT("Assembler");
	case EAAPieceType::Store: return TEXT("Store");
	case EAAPieceType::Board: return TEXT("Board");
	default: return TEXT("");
	}
}

bool AABuild::TypeFromId(const FString& Id, EAAPieceType& OutType)
{
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		if (Id.Equals(TypeId(Type), ESearchCase::CaseSensitive))
		{
			OutType = Type;
			return true;
		}
	}
	return false;
}

FIntVector AABuild::WallNormal(uint8 Rotation)
{
	switch (Rotation & 3)
	{
	case 0: return FIntVector(1, 0, 0);
	case 1: return FIntVector(0, 1, 0);
	case 2: return FIntVector(-1, 0, 0);
	default: return FIntVector(0, -1, 0);
	}
}

FIntVector AABuild::WallAlong(uint8 Rotation)
{
	// Walls facing +X or -X run along +Y; walls facing +Y or -Y run along +X.
	return (Rotation & 1) == 0 ? FIntVector(0, 1, 0) : FIntVector(1, 0, 0);
}

FAAGridBox AABuild::GetCells(const FAAPiece& Piece)
{
	const FIntVector& O = Piece.Origin;
	switch (Piece.Type)
	{
	case EAAPieceType::Foundation:
		return FAAGridBox(FIntVector(O.X, O.Y, O.Z - 1), FIntVector(O.X + FoundationSize, O.Y + FoundationSize, O.Z));
	case EAAPieceType::Roof:
	case EAAPieceType::RoofVent:
		// Flat: the faces at z = Origin.Z.
		return FAAGridBox(O, FIntVector(O.X + FoundationSize, O.Y + FoundationSize, O.Z));
	case EAAPieceType::Stove:
	case EAAPieceType::Bloomery:
	case EAAPieceType::Kiln:
	case EAAPieceType::Crusher:
	case EAAPieceType::Press:
	case EAAPieceType::Assembler:
	case EAAPieceType::Store:
	case EAAPieceType::Board:
	{
		// Turned by a quarter, a machine's width and depth change places.
		const FIntVector Size = MachineCells(Piece.Type);
		return FAAGridBox(O, O + ((Piece.Rotation & 1) == 0 ? Size : FIntVector(Size.Y, Size.X, Size.Z)));
	}
	case EAAPieceType::Wall:
	case EAAPieceType::DoorWall:
	case EAAPieceType::BrickWall:
	case EAAPieceType::WallVent:
		// Flat: the faces in the wall's plane.
		return FAAGridBox(O, O + WallAlong(Piece.Rotation) * WallWidth + FIntVector(0, 0, WallHeight));
	default:
		return FAAGridBox();
	}
}

FAAFaceBox AABuild::GetFaces(const FAAPiece& Piece)
{
	FAAFaceBox Faces;
	const FIntVector& O = Piece.Origin;
	if (IsRoof(Piece.Type))
	{
		Faces.Axis = 2;
		Faces.Cells = FAAGridBox(O, O + FIntVector(FoundationSize, FoundationSize, 1));
	}
	else if (IsWall(Piece.Type))
	{
		const FIntVector Along = WallAlong(Piece.Rotation);
		Faces.Axis = Along.X != 0 ? 1 : 0;
		Faces.Cells = FAAGridBox(O, O + Along * WallWidth + FIntVector(Along.Y, Along.X, WallHeight));
	}
	return Faces;
}

FAAFaceBox AABuild::GetOpeningFaces(const FAAPiece& Piece)
{
	FAAFaceBox Faces;
	const FIntVector Along = WallAlong(Piece.Rotation);
	switch (Piece.Type)
	{
	case EAAPieceType::DoorWall:
		Faces = GetFaces(Piece);
		Faces.Cells.Min = Piece.Origin + Along * DoorOffset;
		Faces.Cells.Max = Faces.Cells.Min + FIntVector(1, 1, DoorHeight);
		break;
	case EAAPieceType::WallVent:
		Faces = GetFaces(Piece);
		Faces.Cells.Min = Piece.Origin + Along * WallVentOffset;
		Faces.Cells.Max = Faces.Cells.Min + FIntVector(1, 1, 1);
		break;
	case EAAPieceType::RoofVent:
		Faces = GetFaces(Piece);
		Faces.Cells.Min = Piece.Origin + FIntVector(RoofVentOffset, RoofVentOffset, 0);
		Faces.Cells.Max = Faces.Cells.Min + FIntVector(RoofVentWidth, 1, 1);
		break;
	default:
		break;
	}
	return Faces;
}

void AABuild::GetClosedFaces(const FAAPiece& Piece, TArray<FAAFaceBox>& Out)
{
	Out.Reset();
	FAAFaceBox Rest = GetFaces(Piece);
	const FAAFaceBox Opening = GetOpeningFaces(Piece);
	if (Rest.IsEmpty() || Opening.IsEmpty())
	{
		if (!Rest.IsEmpty())
		{
			Out.Add(Rest);
		}
		return;
	}
	// In each of the two directions of the plane: cut off what lies before and behind the opening. What
	// is left after both is the opening itself.
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		if (Axis == Rest.Axis)
		{
			continue;
		}
		FAAFaceBox Before = Rest;
		FAAFaceBox Behind = Rest;
		Before.Cells.Max[Axis] = Opening.Cells.Min[Axis];
		Behind.Cells.Min[Axis] = Opening.Cells.Max[Axis];
		for (const FAAFaceBox& Strip : { Before, Behind })
		{
			if (!Strip.IsEmpty())
			{
				Out.Add(Strip);
			}
		}
		Rest.Cells.Min[Axis] = Opening.Cells.Min[Axis];
		Rest.Cells.Max[Axis] = Opening.Cells.Max[Axis];
	}
}

bool AABuild::GetOpeningHole(const FAAPiece& Piece, FVector& OutMin, FVector& OutMax)
{
	FAAPiecePart Hole;
	switch (Piece.Type)
	{
	case EAAPieceType::DoorWall:
		Hole = WallPart(Piece, EAAPartLook::Door, DoorOffset, DoorOffset + 1.0, 0.0, WallThickness, 0.0, DoorHeight);
		break;
	case EAAPieceType::WallVent:
		Hole = WallPart(Piece, EAAPartLook::Door, WallVentOffset, WallVentOffset + 1.0, 0.0, WallThickness, 0.0, 1.0);
		break;
	case EAAPieceType::RoofVent:
		Hole.Min = ToVector(Piece.Origin) + FVector(RoofVentOffset, RoofVentOffset, 0.0);
		Hole.Max = Hole.Min + FVector(RoofVentWidth, 1.0, RoofThickness);
		break;
	default:
		OutMin = OutMax = FVector::ZeroVector;
		return false;
	}
	OutMin = Hole.Min;
	OutMax = Hole.Max;
	return true;
}

FVector AABuild::GetFootprintMiddle(const FAAPiece& Piece)
{
	const FAAGridBox Box = GetCells(Piece);
	return FVector((Box.Min.X + Box.Max.X) * 0.5, (Box.Min.Y + Box.Max.Y) * 0.5, Piece.Origin.Z);
}

void AABuild::GetParts(const FAAPiece& Piece, TArray<FAAPiecePart>& OutParts)
{
	OutParts.Reset();
	const FVector O = ToVector(Piece.Origin);
	switch (Piece.Type)
	{
	case EAAPieceType::Foundation:
		OutParts.Add(BoxPart(EAAPartLook::Foundation, O + FVector(0.0, 0.0, -1.0), O + FVector(FoundationSize, FoundationSize, FoundationLip)));
		break;

	case EAAPieceType::Roof:
		OutParts.Add(BoxPart(EAAPartLook::Roof, O, O + FVector(FoundationSize, FoundationSize, RoofThickness)));
		break;

	case EAAPieceType::Wall:
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, 0.0, WallWidth, 0.0, WallThickness, 0.0, WallHeight));
		break;

	case EAAPieceType::BrickWall:
		OutParts.Add(WallPart(Piece, EAAPartLook::Brick, 0.0, WallWidth, 0.0, WallThickness, 0.0, WallHeight));
		break;

	case EAAPieceType::WallVent:
	{
		// A hole of 1 x 1 m at the wall's foot, with a flap: down when shut, swung up and in when open.
		const double Vent0 = WallVentOffset;
		const double Vent1 = Vent0 + 1.0;
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, 0.0, Vent0, 0.0, WallThickness, 0.0, WallHeight));
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, Vent1, WallWidth, 0.0, WallThickness, 0.0, WallHeight));
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, Vent0, Vent1, 0.0, WallThickness, 1.0, WallHeight));
		OutParts.Add(Piece.bDoorOpen
			? WallPart(Piece, EAAPartLook::Door, Vent0, Vent1, WallThickness, WallThickness + 0.9, 1.0 - DoorLeafThickness, 1.0)
			: WallPart(Piece, EAAPartLook::Door, Vent0, Vent1, 0.06, 0.06 + DoorLeafThickness, 0.0, 1.0));
		break;
	}

	case EAAPieceType::RoofVent:
	{
		// Four strips round a hole of 2 x 1 m, with a lid: flat when shut, standing up when open.
		const double F = FoundationSize;
		OutParts.Add(BoxPart(EAAPartLook::Roof, O, O + FVector(F, 1.0, RoofThickness)));
		OutParts.Add(BoxPart(EAAPartLook::Roof, O + FVector(0.0, 2.0, 0.0), O + FVector(F, F, RoofThickness)));
		OutParts.Add(BoxPart(EAAPartLook::Roof, O + FVector(0.0, 1.0, 0.0), O + FVector(1.0, 2.0, RoofThickness)));
		OutParts.Add(BoxPart(EAAPartLook::Roof, O + FVector(3.0, 1.0, 0.0), O + FVector(F, 2.0, RoofThickness)));
		OutParts.Add(Piece.bDoorOpen
			? BoxPart(EAAPartLook::Door, O + FVector(1.0, 2.0, RoofThickness), O + FVector(3.0, 2.0 + DoorLeafThickness, RoofThickness + 1.0))
			: BoxPart(EAAPartLook::Door, O + FVector(1.0, 1.0, RoofThickness - DoorLeafThickness), O + FVector(3.0, 2.0, RoofThickness)));
		break;
	}

	case EAAPieceType::Kiln:
	case EAAPieceType::Crusher:
	case EAAPieceType::Press:
	case EAAPieceType::Assembler:
	case EAAPieceType::Store:
	{
		// Gray boxes, used only while Content/Machines is missing.
		const FAAGridBox Cells = GetCells(Piece);
		OutParts.Add(BoxPart(EAAPartLook::Machine, ToVector(Cells.Min) + FVector(0.05, 0.05, 0.0), ToVector(Cells.Max) - FVector(0.05, 0.05, 0.05)));
		break;
	}

	case EAAPieceType::Board:
	{
		// Two posts and a panel, facing +Y before it is turned.
		const bool bAlongX = (Piece.Rotation & 1) == 0;
		auto Turned = [&O, bAlongX](double A0, double A1, double D0, double D1, double Z0, double Z1, EAAPartLook Look)
		{
			return bAlongX
				? BoxPart(Look, O + FVector(A0, D0, Z0), O + FVector(A1, D1, Z1))
				: BoxPart(Look, O + FVector(D0, A0, Z0), O + FVector(D1, A1, Z1));
		};
		OutParts.Add(Turned(0.06, 0.14, 0.46, 0.54, 0.0, 2.0, EAAPartLook::Door));
		OutParts.Add(Turned(0.86, 0.94, 0.46, 0.54, 0.0, 2.0, EAAPartLook::Door));
		OutParts.Add(Turned(0.0, 1.0, 0.44, 0.56, 0.9, 1.9, EAAPartLook::Wall));
		break;
	}

	case EAAPieceType::DoorWall:
	{
		const double Door0 = DoorOffset;
		const double Door1 = DoorOffset + 1.0;
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, 0.0, Door0, 0.0, WallThickness, 0.0, WallHeight));
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, Door1, WallWidth, 0.0, WallThickness, 0.0, WallHeight));
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, Door0, Door1, 0.0, WallThickness, DoorHeight, WallHeight));
		if (Piece.bDoorOpen)
		{
			// Swung inwards, hinged at the low end of the doorway.
			OutParts.Add(WallPart(Piece, EAAPartLook::Door, Door0, Door0 + DoorLeafThickness, WallThickness, WallThickness + 1.0, 0.0, DoorHeight));
		}
		else
		{
			const double Mid = (WallThickness - DoorLeafThickness) * 0.5;
			OutParts.Add(WallPart(Piece, EAAPartLook::Door, Door0, Door1, Mid, Mid + DoorLeafThickness, 0.0, DoorHeight));
		}
		break;
	}

	case EAAPieceType::Stove:
		// A box with a short flue.
		OutParts.Add(BoxPart(EAAPartLook::Machine, O + FVector(0.1, 0.1, 0.0), O + FVector(0.9, 0.9, 0.85)));
		OutParts.Add(BoxPart(EAAPartLook::Machine, O + FVector(0.4, 0.4, 0.85), O + FVector(0.6, 0.6, 1.9), EAAPartMesh::Cylinder));
		break;

	case EAAPieceType::Bloomery:
		// A shaft furnace: a square base, a round shaft, a narrower throat.
		OutParts.Add(BoxPart(EAAPartLook::Machine, O + FVector(0.0, 0.0, 0.0), O + FVector(2.0, 2.0, 0.8)));
		OutParts.Add(BoxPart(EAAPartLook::Machine, O + FVector(0.2, 0.2, 0.8), O + FVector(1.8, 1.8, 2.5), EAAPartMesh::Cylinder));
		OutParts.Add(BoxPart(EAAPartLook::Machine, O + FVector(0.5, 0.5, 2.5), O + FVector(1.5, 1.5, 3.0), EAAPartMesh::Cylinder));
		break;

	default:
		break;
	}
}
