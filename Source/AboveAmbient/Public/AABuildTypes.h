#pragma once

#include "CoreMinimal.h"

/**
 * The build grid and the pieces that go on it. Plain data and geometry: no Actors and no sim types.
 *
 * The build grid is the heat grid: 1 m cells, grid point (x, y, z) at world (x, y, z) metres, and
 * z = 0 is the valley floor. A grid cell is named by its lowest corner.
 */

enum class EAAPieceType : uint8
{
	Foundation,  // 4 x 4 m slab, 1 m deep, its top at Origin.Z
	Wall,        // 4 m wide, 4 m high, on a cell face
	DoorWall,    // a wall with a 1 x 2 m doorway and a door leaf
	Roof,        // 4 x 4 m slab, its underside at Origin.Z
	Stove,       // 1 x 1 x 1 m machine
	Bloomery,    // 2 x 2 x 3 m shaft furnace
	Count,
};

/**
 * One placed piece.
 *
 * Origin is the lowest grid corner of the piece's footprint. For a wall it is the lowest end of
 * the wall's base line, and Rotation gives the side the wall faces: 0 = +X, 1 = +Y, 2 = -X, 3 = -Y.
 * A wall facing +X or -X lies in the plane x = Origin.X and runs 4 m along +Y; one facing +Y or -Y
 * lies in the plane y = Origin.Y and runs along +X. The other pieces ignore Rotation.
 */
struct FAAPiece
{
	int32 Id = 0;
	EAAPieceType Type = EAAPieceType::Foundation;
	FIntVector Origin = FIntVector::ZeroValue;
	uint8 Rotation = 0;
	bool bDoorOpen = false;  // DoorWall only

	FAAPiece() = default;
	FAAPiece(EAAPieceType InType, const FIntVector& InOrigin, uint8 InRotation = 0)
		: Type(InType), Origin(InOrigin), Rotation(InRotation & 3) {}
};

/** A box of grid cells, half-open: Min is inside, Max is one past the end. */
struct FAAGridBox
{
	FIntVector Min = FIntVector::ZeroValue;
	FIntVector Max = FIntVector::ZeroValue;

	FAAGridBox() = default;
	FAAGridBox(const FIntVector& InMin, const FIntVector& InMax) : Min(InMin), Max(InMax) {}

	bool IsEmpty() const { return Max.X <= Min.X || Max.Y <= Min.Y || Max.Z <= Min.Z; }
	bool Intersects(const FAAGridBox& Other) const
	{
		return Min.X < Other.Max.X && Other.Min.X < Max.X
			&& Min.Y < Other.Max.Y && Other.Min.Y < Max.Y
			&& Min.Z < Other.Max.Z && Other.Min.Z < Max.Z;
	}
	bool Contains(const FAAGridBox& Other) const
	{
		return Other.Min.X >= Min.X && Other.Max.X <= Max.X
			&& Other.Min.Y >= Min.Y && Other.Max.Y <= Max.Y
			&& Other.Min.Z >= Min.Z && Other.Max.Z <= Max.Z;
	}
	bool ContainsCell(const FIntVector& Cell) const
	{
		return Cell.X >= Min.X && Cell.X < Max.X && Cell.Y >= Min.Y && Cell.Y < Max.Y && Cell.Z >= Min.Z && Cell.Z < Max.Z;
	}
};

enum class EAAPartMesh : uint8
{
	Cube,
	Cylinder,  // axis along Z
};

/** Which flat colour a part is drawn in. Colours are placeholders, set in AAPieceRenderer.cpp. */
enum class EAAPartLook : uint8
{
	Foundation,
	Wall,
	Roof,
	Door,
	Machine,
	Count,
};

/** One box (or cylinder inside that box) of a piece's gray-box shape, in metres on the grid. */
struct FAAPiecePart
{
	EAAPartMesh Mesh = EAAPartMesh::Cube;
	EAAPartLook Look = EAAPartLook::Wall;
	FVector Min = FVector::ZeroVector;
	FVector Max = FVector::ZeroVector;
};

namespace AABuild
{
	/** Centimetres per grid cell. */
	constexpr double CellCm = 100.0;

	constexpr int32 FoundationSize = 4;
	constexpr int32 WallWidth = 4;
	constexpr int32 WallHeight = 4;
	/** The doorway is the second metre along the wall, 2 m high. */
	constexpr int32 DoorOffset = 1;
	constexpr int32 DoorHeight = 2;

	ABOVEAMBIENT_API const TCHAR* TypeName(EAAPieceType Type);
	/** A name that stays the same between versions, for save files ("Foundation", "DoorWall", ...). */
	ABOVEAMBIENT_API const TCHAR* TypeId(EAAPieceType Type);
	/** The piece type of a save-file name; false if there is no such type. */
	ABOVEAMBIENT_API bool TypeFromId(const FString& Id, EAAPieceType& OutType);
	inline bool IsWall(EAAPieceType Type) { return Type == EAAPieceType::Wall || Type == EAAPieceType::DoorWall; }
	inline bool IsMachine(EAAPieceType Type) { return Type == EAAPieceType::Stove || Type == EAAPieceType::Bloomery; }

	/** Unit vector of the side a wall faces (its outside). */
	ABOVEAMBIENT_API FIntVector WallNormal(uint8 Rotation);
	/** Unit vector along which a wall runs from its Origin. */
	ABOVEAMBIENT_API FIntVector WallAlong(uint8 Rotation);

	/**
	 * The grid cells a piece fills in the heat sim. For a wall these are the cells along its inside
	 * face (the side away from its normal): a stand-in until walls sit on cell faces in the sim
	 * (spec 003a). The doorway cells of a DoorWall are part of this box.
	 */
	ABOVEAMBIENT_API FAAGridBox GetCells(const FAAPiece& Piece);

	/** The doorway cells of a DoorWall; an empty box for every other piece. */
	ABOVEAMBIENT_API FAAGridBox GetDoorCells(const FAAPiece& Piece);

	/** The gray-box shape of a piece: boxes and cylinders, in metres. */
	ABOVEAMBIENT_API void GetParts(const FAAPiece& Piece, TArray<FAAPiecePart>& OutParts);

	/** Grid metres to world centimetres. */
	inline FVector GridToWorld(const FVector& GridMetres) { return GridMetres * CellCm; }
	inline FVector WorldToGrid(const FVector& WorldCm) { return WorldCm / CellCm; }

	/** The grid cell that holds a world position. */
	inline FIntVector WorldToCell(const FVector& WorldCm)
	{
		return FIntVector(FMath::FloorToInt32(WorldCm.X / CellCm), FMath::FloorToInt32(WorldCm.Y / CellCm), FMath::FloorToInt32(WorldCm.Z / CellCm));
	}
}
