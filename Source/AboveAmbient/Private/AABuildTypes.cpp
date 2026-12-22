#include "AABuildTypes.h"

namespace
{
	// Gray-box shape numbers, metres. Placeholders.
	constexpr double WallThickness = 0.2;
	constexpr double DoorLeafThickness = 0.08;
	constexpr double FoundationLip = 0.05;  // how far a foundation stands above its grid level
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
	default: return TEXT("?");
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
		return FAAGridBox(O, FIntVector(O.X + FoundationSize, O.Y + FoundationSize, O.Z + 1));
	case EAAPieceType::Stove:
		return FAAGridBox(O, O + FIntVector(1, 1, 1));
	case EAAPieceType::Bloomery:
		return FAAGridBox(O, O + FIntVector(2, 2, 3));
	case EAAPieceType::Wall:
	case EAAPieceType::DoorWall:
	{
		const FIntVector Normal = WallNormal(Piece.Rotation);
		const FIntVector Along = WallAlong(Piece.Rotation);
		// The row of cells just inside the wall's plane: one cell back from the plane if the wall
		// faces a positive direction, the cell at the plane if it faces a negative one.
		const FIntVector Inside = (Normal.X + Normal.Y > 0) ? O - Normal : O;
		const FIntVector Min = Inside;
		const FIntVector Max = Inside + Along * WallWidth + FIntVector(Along.Y, Along.X, 0) + FIntVector(0, 0, WallHeight);
		return FAAGridBox(Min, Max);
	}
	default:
		return FAAGridBox();
	}
}

FAAGridBox AABuild::GetDoorCells(const FAAPiece& Piece)
{
	if (Piece.Type != EAAPieceType::DoorWall)
	{
		return FAAGridBox();
	}
	const FAAGridBox Cells = GetCells(Piece);
	const FIntVector Along = WallAlong(Piece.Rotation);
	const FIntVector Min = Cells.Min + Along * DoorOffset;
	const FIntVector Max = Min + FIntVector(1, 1, DoorHeight);
	return FAAGridBox(Min, Max);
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
