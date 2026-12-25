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
	// Since spec 004. New types go at the end: saves name them by TypeId.
	BrickWall,   // like Wall, of brick
	RoofVent,    // a roof with a 2 m2 vent in its middle, which opens and shuts
	WallVent,    // a wall with a 1 m2 vent at its foot, which opens and shuts
	Kiln,        // 3 x 3 x 3 m
	Crusher,     // 2 x 3 x 2 m
	Press,       // 2 x 2 x 3 m
	Assembler,   // 3 x 3 x 2 m
	Store,       // 2 x 2 x 2 m, holds goods of any kind
	Board,       // the notice board: 1 m wide, stands in one cell
	Count,
};

/**
 * One placed piece.
 *
 * Origin is the lowest grid corner of the piece's footprint. For a wall it is the lowest end of
 * the wall's base line, and Rotation gives the side the wall faces: 0 = +X, 1 = +Y, 2 = -X, 3 = -Y.
 * A wall facing +X or -X lies in the plane x = Origin.X and runs 4 m along +Y; one facing +Y or -Y
 * lies in the plane y = Origin.Y and runs along +X.
 * A machine, a store and the board are turned by Rotation quarter turns, each a yaw of +90 degrees (+X
 * goes to +Y, +Y to -X); Origin stays the lowest corner of the turned footprint. Unturned, the front
 * looks to +Y.
 * Foundations and roofs ignore Rotation.
 */
struct FAAPiece
{
	int32 Id = 0;
	EAAPieceType Type = EAAPieceType::Foundation;
	FIntVector Origin = FIntVector::ZeroValue;
	uint8 Rotation = 0;
	bool bDoorOpen = false;  // DoorWall, RoofVent and WallVent: whether the door or vent is open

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

/**
 * A rectangle of the faces between grid cells, named as the sim names them: the faces on the low side
 * of the cells in the box, square to Axis (0 = x, 1 = y, 2 = z). The box is one cell deep along Axis.
 */
struct FAAFaceBox
{
	FAAGridBox Cells;
	uint8 Axis = 2;

	bool IsEmpty() const { return Cells.IsEmpty(); }
	/** How many faces of 1 x 1 m. */
	int32 Num() const
	{
		return IsEmpty() ? 0 : (Cells.Max.X - Cells.Min.X) * (Cells.Max.Y - Cells.Min.Y) * (Cells.Max.Z - Cells.Min.Z);
	}
	bool SharesFaceWith(const FAAFaceBox& Other) const { return Axis == Other.Axis && !IsEmpty() && !Other.IsEmpty() && Cells.Intersects(Other.Cells); }
};

enum class EAAPartMesh : uint8
{
	Cube,
	Cylinder,  // axis along Z
};

/** What a part is made of. Colours are placeholders, set in AAPieceRenderer.cpp. */
enum class EAAPartLook : uint8
{
	Foundation,  // concrete
	Wall,        // timber boards, upright
	Roof,        // timber boards, darker
	Door,        // a door leaf, a lid, the blades of a vent
	Machine,
	Brick,
	Floor,       // the boards on a foundation
	Frame,       // timber round a door or a vent, posts
	Metal,
	Paper,       // what is pinned to the notice board
	Ink,         // what is written and drawn on that
	Lamp,        // shines by itself
	Count,
};

/** One box (or cylinder inside that box) of a piece's gray-box shape, in metres on the grid. */
struct FAAPiecePart
{
	EAAPartMesh Mesh = EAAPartMesh::Cube;
	EAAPartLook Look = EAAPartLook::Wall;
	FVector Min = FVector::ZeroVector;
	FVector Max = FVector::ZeroVector;

	/**
	 * Door leaves, lids and the blades of a vent turn when they open: about the line through Hinge along
	 * HingeAxis (0 = x, 1 = y, 2 = z), by OpenDegrees, a multiple of 90. 0 for parts that never move.
	 */
	FVector Hinge = FVector::ZeroVector;
	uint8 HingeAxis = 2;
	double OpenDegrees = 0.0;

	bool Moves() const { return OpenDegrees != 0.0; }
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
	/** The vent of a wall is the third metre along the wall, at its foot, 1 m high. */
	constexpr int32 WallVentOffset = 2;
	/** The vent of a roof is 2 x 1 m: the cells from (1, 1) to (3, 2) of its 4 x 4. */
	constexpr int32 RoofVentOffset = 1;
	constexpr int32 RoofVentWidth = 2;
	/** How far a foundation stands above the ground, metres. */
	constexpr double FoundationLip = 0.05;
	/** No shape reaches further past its piece's cells than this, metres. The lid of a roof's vent, when it stands open, reaches furthest. */
	constexpr double ShapeReach = 1.6;

	ABOVEAMBIENT_API const TCHAR* TypeName(EAAPieceType Type);
	/** A name that stays the same between versions, for save files ("Foundation", "DoorWall", ...). */
	ABOVEAMBIENT_API const TCHAR* TypeId(EAAPieceType Type);
	/** The piece type of a save-file name; false if there is no such type. */
	ABOVEAMBIENT_API bool TypeFromId(const FString& Id, EAAPieceType& OutType);
	inline bool IsWall(EAAPieceType Type)
	{
		return Type == EAAPieceType::Wall || Type == EAAPieceType::DoorWall || Type == EAAPieceType::BrickWall || Type == EAAPieceType::WallVent;
	}
	inline bool IsRoof(EAAPieceType Type) { return Type == EAAPieceType::Roof || Type == EAAPieceType::RoofVent; }
	/** Has a door or a vent that E opens and shuts. */
	inline bool HasOpening(EAAPieceType Type)
	{
		return Type == EAAPieceType::DoorWall || Type == EAAPieceType::RoofVent || Type == EAAPieceType::WallVent;
	}
	/** A machine that the sim runs: it makes heat, has recipes or burns fuel. A store is not one. */
	inline bool IsMachine(EAAPieceType Type)
	{
		return Type == EAAPieceType::Stove || Type == EAAPieceType::Bloomery || (Type >= EAAPieceType::Kiln && Type <= EAAPieceType::Assembler);
	}
	/** The model in Content/Machines that draws a piece ("bloomery", "bin" for the store); none for pieces that are boxes. */
	ABOVEAMBIENT_API FName ModelName(EAAPieceType Type);
	/** Cells of an unturned machine or store: width (x), depth (y), height. Zero for other pieces. */
	ABOVEAMBIENT_API FIntVector MachineCells(EAAPieceType Type);
	/** The piece's name as the player reads it. */
	ABOVEAMBIENT_API FText DisplayName(EAAPieceType Type);

	/** Unit vector of the side a wall faces (its outside). */
	ABOVEAMBIENT_API FIntVector WallNormal(uint8 Rotation);
	/** Unit vector along which a wall runs from its Origin. */
	ABOVEAMBIENT_API FIntVector WallAlong(uint8 Rotation);

	/**
	 * Where a piece lies on the grid. For a foundation, a machine, a store and the board: the cells it
	 * fills. A wall and a roof lie on cell faces and fill no cell: their box is flat, so IsEmpty() is
	 * true, but Min and Max still tell where they lie. With a machine's box such a flat one
	 * Intersects() exactly if the wall runs through the machine's inside, not if it only touches it.
	 */
	ABOVEAMBIENT_API FAAGridBox GetCells(const FAAPiece& Piece);

	/** All faces of a wall or a roof, those of its door or vent too; empty for every other piece. */
	ABOVEAMBIENT_API FAAFaceBox GetFaces(const FAAPiece& Piece);
	/** Those of them that its door or vent takes up; empty for a piece without one. */
	ABOVEAMBIENT_API FAAFaceBox GetOpeningFaces(const FAAPiece& Piece);
	/** Those that are never open: all without the door's or vent's, as one to four rectangles. */
	ABOVEAMBIENT_API void GetClosedFaces(const FAAPiece& Piece, TArray<FAAFaceBox>& Out);

	/**
	 * Whether a piece goes in the place of another in one move: a wall of another kind for a wall that lies on
	 * exactly the same faces, whichever way the two look, and a roof of another kind for a roof.
	 */
	ABOVEAMBIENT_API bool TakesPlaceOf(const FAAPiece& New, const FAAPiece& Old);
	/** "in place of the timber wall", "in place of the timber walls". Empty for what never gives way. */
	ABOVEAMBIENT_API FText InPlaceOfText(EAAPieceType Old, int32 Count = 1);

	/** The hole for a door or vent, as a box in metres as thick as its wall or roof. False for a piece without one. */
	ABOVEAMBIENT_API bool GetOpeningHole(const FAAPiece& Piece, FVector& OutMin, FVector& OutMax);
	/**
	 * The room in the middle of a thing that is open there: between the columns of a press, and under the
	 * panel of the notice board. Whoever points through it means the thing. False for every other piece.
	 */
	ABOVEAMBIENT_API bool GetGap(const FAAPiece& Piece, FVector& OutMin, FVector& OutMax);

	/**
	 * A place on a machine, a store or the board, in grid metres. Given as it lies unturned: x from 0 to
	 * the width, y from 0 (its back) to the depth (its front), z above the ground.
	 */
	ABOVEAMBIENT_API FVector FromUnturned(const FAAPiece& Piece, const FVector& Local);

	/** The middle of a piece's footprint in grid metres, at its Origin's height: what distances to a store are measured from. */
	ABOVEAMBIENT_API FVector GetFootprintMiddle(const FAAPiece& Piece);
	/**
	 * The stores whose middle is at most so many metres from a place, measured on the ground: the nearest
	 * first, and of two at the same distance the one with the lower id. Which store pays for a piece and
	 * which one a machine works from both go by this.
	 */
	ABOVEAMBIENT_API TArray<int32> StoresWithin(const TArray<FAAPiece>& Pieces, const FVector& GridMetres, double Metres, int32 ExceptId = 0);

	/**
	 * The gray-box shape of a piece as it is now, open or shut: boxes and cylinders, in metres. This is
	 * what one points at and walks into, and what the ghost of the build tool shows.
	 */
	ABOVEAMBIENT_API void GetParts(const FAAPiece& Piece, TArray<FAAPiecePart>& OutParts);
	/** What is only there to look at: frames, handles, the lantern beside a door, the papers on the board. */
	ABOVEAMBIENT_API void GetTrim(const FAAPiece& Piece, TArray<FAAPiecePart>& OutParts);
	/** Where the lantern of a wall with a door hangs, in grid metres: on the inside, beside the doorway. Without it a hut with nothing burning in it is pitch dark. */
	ABOVEAMBIENT_API FVector GetLanternPlace(const FAAPiece& DoorWall);
	/** The turn of a moving part of a shut piece that is open by this share, 0 to 1; around its hinge, in metres. */
	ABOVEAMBIENT_API FTransform SwingOf(const FAAPiecePart& Part, double Open);
	/** Half the thickness of a wall as it is drawn. It stands in the middle of its cell faces and takes this much of the cells on either side. */
	ABOVEAMBIENT_API double GetHalfThickness(EAAPieceType Wall);

	/** Grid metres to world centimetres. */
	inline FVector GridToWorld(const FVector& GridMetres) { return GridMetres * CellCm; }
	inline FVector WorldToGrid(const FVector& WorldCm) { return WorldCm / CellCm; }

	/** The grid cell that holds a world position. */
	inline FIntVector WorldToCell(const FVector& WorldCm)
	{
		return FIntVector(FMath::FloorToInt32(WorldCm.X / CellCm), FMath::FloorToInt32(WorldCm.Y / CellCm), FMath::FloorToInt32(WorldCm.Z / CellCm));
	}
}
