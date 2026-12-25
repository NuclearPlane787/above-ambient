#include "AABuildTypes.h"

#include "AAMachineModels.h"

namespace
{
	// Gray-box shape numbers, metres. Placeholders.
	constexpr double TimberHalf = 0.06;     // half the thickness of a timber wall
	constexpr double BrickHalf = 0.10;
	constexpr double LeafHalf = 0.03;       // half the thickness of a door leaf
	constexpr double LeafHinge = 0.07;      // how far out of the middle of the wall it hangs: open, it lies before the frame
	constexpr double RoofThickness = 0.3;
	constexpr double RoofOverhang = 0.12;   // past the foundation's edge: covers the walls that stand on it
	constexpr double VentCurb = 0.08;       // how far the frame of a roof's vent stands above the roof
	constexpr double LidThickness = 0.08;
	constexpr int32 VentBlades = 5;
	constexpr double LanternAlong = 2.45;   // the middle of the lantern beside a door
	constexpr double LanternUp = 2.0;

	FVector ToVector(const FIntVector& V)
	{
		return FVector(V.X, V.Y, V.Z);
	}

	/**
	 * A box given in wall space (Along, Out, Up): Along runs from the wall's Origin along the wall, Out
	 * from the middle of the wall towards the side it faces, Up is height above the wall's base.
	 */
	FAAPiecePart WallPart(const FAAPiece& Piece, EAAPartLook Look, double Along0, double Along1, double Out0, double Out1, double Up0, double Up1)
	{
		const FVector Origin = ToVector(Piece.Origin);
		const FVector Along = ToVector(AABuild::WallAlong(Piece.Rotation));
		const FVector Out = ToVector(AABuild::WallNormal(Piece.Rotation));
		const FVector Up(0.0, 0.0, 1.0);
		const FVector A = Origin + Along * Along0 + Out * Out0 + Up * Up0;
		const FVector B = Origin + Along * Along1 + Out * Out1 + Up * Up1;
		FAAPiecePart Part;
		Part.Look = Look;
		Part.Min = A.ComponentMin(B);
		Part.Max = A.ComponentMax(B);
		return Part;
	}

	/**
	 * Hangs a part of a door's leaf on the far side of the doorway. It turns outwards and all the way round: open, it lies
	 * flat against the wall beside the doorway, where two more metres of the wall are.
	 */
	void HangOnLeaf(const FAAPiece& Piece, FAAPiecePart& Part)
	{
		const FVector AlongAxis = ToVector(AABuild::WallAlong(Piece.Rotation));
		const FVector OutAxis = ToVector(AABuild::WallNormal(Piece.Rotation));
		Part.Hinge = ToVector(Piece.Origin) + AlongAxis * (AABuild::DoorOffset + 1.0) + OutAxis * LeafHinge;
		Part.HingeAxis = 2;
		// A turn by +90 degrees about z takes x to y. Which way round leads outwards depends on the side the wall faces.
		Part.OpenDegrees = FVector::CrossProduct(AlongAxis, OutAxis).Z > 0.0 ? -180.0 : 180.0;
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

	/**
	 * A box of a machine, a store or the board, given as it stands unturned: x from 0 to its width, y
	 * from 0 (its back) to its depth (its front). Turned with the piece about the footprint.
	 */
	FAAPiecePart TurnedPart(const FAAPiece& Piece, EAAPartLook Look, const FVector& Min, const FVector& Max, EAAPartMesh Mesh = EAAPartMesh::Cube)
	{
		const FVector A = AABuild::FromUnturned(Piece, Min);
		const FVector B = AABuild::FromUnturned(Piece, Max);
		return BoxPart(Look, A.ComponentMin(B), A.ComponentMax(B), Mesh);
	}

	/** Where a moving part of a shut piece is once it is open. */
	void SwingOpen(FAAPiecePart& Part)
	{
		const FTransform Swing = AABuild::SwingOf(Part, 1.0);
		const FVector A = Swing.TransformPosition(Part.Min);
		const FVector B = Swing.TransformPosition(Part.Max);
		// Quarter turns keep the box square to the axes; only the last digits need cleaning.
		auto Clean = [](const FVector& V) { return FVector(FMath::RoundToDouble(V.X * 1.0e9), FMath::RoundToDouble(V.Y * 1.0e9), FMath::RoundToDouble(V.Z * 1.0e9)) / 1.0e9; };
		Part.Min = Clean(A.ComponentMin(B));
		Part.Max = Clean(A.ComponentMax(B));
	}

	/**
	 * What is on the notice board's four papers. From a few steps away it looks written and drawn; there are no
	 * letters in it, no model bears text. x to the right and z up, as one stands before the board.
	 */
	void AddBoardInk(const FAAPiece& Piece, TArray<FAAPiecePart>& OutParts)
	{
		auto Mark = [&](double X0, double X1, double Z0, double Z1)
		{
			OutParts.Add(TurnedPart(Piece, EAAPartLook::Ink, FVector(X0, 0.268, Z0), FVector(X1, 0.2695, Z1)));
		};
		auto Write = [&](double X, double Z, std::initializer_list<double> Words, double Height = 0.009)
		{
			for (const double Word : Words)
			{
				Mark(X, X + Word, Z, Z + Height);
				X += Word + 0.012;
			}
		};

		// A list: a heading, a rule, and lines with a little box before each.
		Write(0.14, 1.735, { 0.09, 0.05, 0.07 }, 0.015);
		Mark(0.13, 0.43, 1.713, 1.718);
		const std::initializer_list<double> Lines[] = { { 0.05, 0.07, 0.04 }, { 0.08, 0.03, 0.06 }, { 0.04, 0.09 }, { 0.07, 0.04, 0.08 }, { 0.03, 0.06, 0.05 }, { 0.09, 0.05 } };
		double Z = 1.672;
		for (const std::initializer_list<double>& Words : Lines)
		{
			Mark(0.14, 0.154, Z - 0.0025, Z + 0.0115);
			Write(0.175, Z, Words);
			Z -= 0.046;
		}

		// A strip chart: two axes, a dashed line across, and a line that falls, stays low and rises again.
		Mark(0.595, 0.60, 1.53, 1.735);
		Mark(0.595, 0.87, 1.53, 1.535);
		for (int32 Dash = 0; Dash < 6; ++Dash)
		{
			Mark(0.615 + Dash * 0.043, 0.637 + Dash * 0.043, 1.60, 1.605);
		}
		const double Heights[] = { 1.705, 1.69, 1.665, 1.635, 1.62, 1.615, 1.62, 1.65, 1.69 };
		constexpr double Step = 0.028;
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Heights); ++Index)
		{
			const double X = 0.61 + Index * Step;
			Mark(X, X + Step, Heights[Index], Heights[Index] + 0.009);
			if (Index > 0)
			{
				Mark(X - 0.004, X + 0.004, FMath::Min(Heights[Index - 1], Heights[Index]), FMath::Max(Heights[Index - 1], Heights[Index]) + 0.009);
			}
		}

		// The plan of a hut: four walls, the doorway, something square inside; its width; and a few words.
		Mark(0.59, 0.60, 1.18, 1.38);
		Mark(0.78, 0.79, 1.18, 1.38);
		Mark(0.59, 0.79, 1.37, 1.38);
		Mark(0.59, 0.64, 1.18, 1.19);
		Mark(0.69, 0.79, 1.18, 1.19);
		Mark(0.655, 0.725, 1.255, 1.325);
		Mark(0.817, 0.822, 1.18, 1.38);
		Mark(0.81, 0.829, 1.375, 1.38);
		Mark(0.81, 0.829, 1.18, 1.185);
		Write(0.59, 1.135, { 0.06, 0.04, 0.08 });
		Write(0.59, 1.10, { 0.09, 0.07 });
		Write(0.59, 1.065, { 0.04, 0.06, 0.03 });

		// A table of three columns.
		for (int32 Row = 0; Row < 5; ++Row)
		{
			Mark(0.17, 0.41, 1.03 + Row * 0.05, 1.035 + Row * 0.05);
		}
		Mark(0.262, 0.267, 1.03, 1.235);
		Mark(0.335, 0.34, 1.03, 1.235);
		const double Cells[][3] = { { 0.06, 0.03, 0.04 }, { 0.05, 0.04, 0.02 }, { 0.07, 0.02, 0.04 }, { 0.04, 0.04, 0.03 } };
		for (int32 Row = 0; Row < UE_ARRAY_COUNT(Cells); ++Row)
		{
			Write(0.18, 1.052 + Row * 0.05, { Cells[Row][0] });
			Write(0.28, 1.052 + Row * 0.05, { Cells[Row][1] });
			Write(0.353, 1.052 + Row * 0.05, { Cells[Row][2] });
		}
	}

	/** The five blades of a wall's vent, shut: they turn in place, so nothing swings into a cell. */
	void AddVentBlades(const FAAPiece& Piece, TArray<FAAPiecePart>& OutParts)
	{
		const double Foot = AABuild::FoundationLip;
		const double Pitch = (1.0 - Foot) / VentBlades;
		const FVector Along = ToVector(AABuild::WallAlong(Piece.Rotation));
		for (int32 Index = 0; Index < VentBlades; ++Index)
		{
			const double Low = Foot + Pitch * Index;
			FAAPiecePart Blade = WallPart(Piece, EAAPartLook::Door, AABuild::WallVentOffset, AABuild::WallVentOffset + 1.0, -0.015, 0.015, Low + 0.004, Low + Pitch - 0.004);
			Blade.Hinge = (Blade.Min + Blade.Max) * 0.5;
			Blade.HingeAxis = Along.X != 0.0 ? 0 : 1;
			Blade.OpenDegrees = 90.0;
			OutParts.Add(Blade);
		}
	}
}

FTransform AABuild::SwingOf(const FAAPiecePart& Part, double Open)
{
	const FVector Axis(Part.HingeAxis == 0 ? 1.0 : 0.0, Part.HingeAxis == 1 ? 1.0 : 0.0, Part.HingeAxis == 2 ? 1.0 : 0.0);
	const FQuat Turn(Axis, FMath::DegreesToRadians(Part.OpenDegrees * Open));
	return FTransform(Turn, Part.Hinge - Turn.RotateVector(Part.Hinge));
}

double AABuild::GetHalfThickness(EAAPieceType Wall)
{
	return Wall == EAAPieceType::BrickWall ? BrickHalf : TimberHalf;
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

bool AABuild::TakesPlaceOf(const FAAPiece& New, const FAAPiece& Old)
{
	// A wall's origin is the low end of its foot, whichever way it looks.
	return New.Type != Old.Type && New.Origin == Old.Origin
		&& ((IsRoof(New.Type) && IsRoof(Old.Type)) || (IsWall(New.Type) && IsWall(Old.Type) && ((New.Rotation ^ Old.Rotation) & 1) == 0));
}

FText AABuild::InPlaceOfText(EAAPieceType Old, int32 Count)
{
	// Two texts each, and not one with |plural(): that goes by the locale of the PC, which need not be the text's.
	const bool bOne = Count == 1;
	switch (Old)
	{
	case EAAPieceType::Wall: return bOne ? NSLOCTEXT("AboveAmbient", "InPlaceOf_Wall", "in place of the timber wall") : NSLOCTEXT("AboveAmbient", "InPlaceOf_Walls", "in place of the timber walls");
	case EAAPieceType::DoorWall: return bOne ? NSLOCTEXT("AboveAmbient", "InPlaceOf_DoorWall", "in place of the timber wall with door") : NSLOCTEXT("AboveAmbient", "InPlaceOf_DoorWalls", "in place of the timber walls with doors");
	case EAAPieceType::WallVent: return bOne ? NSLOCTEXT("AboveAmbient", "InPlaceOf_WallVent", "in place of the timber wall with vent") : NSLOCTEXT("AboveAmbient", "InPlaceOf_WallVents", "in place of the timber walls with vents");
	case EAAPieceType::BrickWall: return bOne ? NSLOCTEXT("AboveAmbient", "InPlaceOf_BrickWall", "in place of the brick wall") : NSLOCTEXT("AboveAmbient", "InPlaceOf_BrickWalls", "in place of the brick walls");
	case EAAPieceType::Roof: return bOne ? NSLOCTEXT("AboveAmbient", "InPlaceOf_Roof", "in place of the timber roof") : NSLOCTEXT("AboveAmbient", "InPlaceOf_Roofs", "in place of the timber roofs");
	case EAAPieceType::RoofVent: return bOne ? NSLOCTEXT("AboveAmbient", "InPlaceOf_RoofVent", "in place of the roof with vent") : NSLOCTEXT("AboveAmbient", "InPlaceOf_RoofVents", "in place of the roofs with vents");
	default: return FText::GetEmpty();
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
		Hole = WallPart(Piece, EAAPartLook::Door, DoorOffset, DoorOffset + 1.0, -TimberHalf, TimberHalf, 0.0, DoorHeight);
		break;
	case EAAPieceType::WallVent:
		Hole = WallPart(Piece, EAAPartLook::Door, WallVentOffset, WallVentOffset + 1.0, -TimberHalf, TimberHalf, 0.0, 1.0);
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

bool AABuild::GetGap(const FAAPiece& Piece, FVector& OutMin, FVector& OutMax)
{
	FAAPiecePart Gap;
	switch (Piece.Type)
	{
	case EAAPieceType::Press:
		Gap = TurnedPart(Piece, EAAPartLook::Machine, FVector(0.4, 0.5, 0.9), FVector(1.6, 1.5, 2.4));
		break;
	case EAAPieceType::Board:
		Gap = TurnedPart(Piece, EAAPartLook::Wall, FVector(0.14, 0.10, 0.0), FVector(0.86, 0.20, 0.85));
		break;
	default:
		OutMin = OutMax = FVector::ZeroVector;
		return false;
	}
	OutMin = Gap.Min;
	OutMax = Gap.Max;
	return true;
}

FVector AABuild::GetLanternPlace(const FAAPiece& DoorWall)
{
	const FAAPiecePart Lantern = WallPart(DoorWall, EAAPartLook::Lamp, LanternAlong, LanternAlong, -TimberHalf - 0.14, -TimberHalf - 0.14, LanternUp, LanternUp);
	return Lantern.Min;
}

FVector AABuild::FromUnturned(const FAAPiece& Piece, const FVector& Local)
{
	const FIntVector Size = MachineCells(Piece.Type);
	const FVector Origin = ToVector(Piece.Origin);
	switch (Piece.Rotation & 3)
	{
	case 0: return Origin + Local;
	case 1: return Origin + FVector(Size.Y - Local.Y, Local.X, Local.Z);
	case 2: return Origin + FVector(Size.X - Local.X, Size.Y - Local.Y, Local.Z);
	default: return Origin + FVector(Local.Y, Size.X - Local.X, Local.Z);
	}
}

FVector AABuild::GetFootprintMiddle(const FAAPiece& Piece)
{
	const FAAGridBox Box = GetCells(Piece);
	return FVector((Box.Min.X + Box.Max.X) * 0.5, (Box.Min.Y + Box.Max.Y) * 0.5, Piece.Origin.Z);
}

TArray<int32> AABuild::StoresWithin(const TArray<FAAPiece>& Pieces, const FVector& GridMetres, double Metres, int32 ExceptId)
{
	struct FNear
	{
		double SquareDistance;
		int32 Id;
	};
	TArray<FNear> Near;
	for (const FAAPiece& Piece : Pieces)
	{
		if (Piece.Type == EAAPieceType::Store && Piece.Id != ExceptId)
		{
			const double SquareDistance = FVector::DistSquared2D(GetFootprintMiddle(Piece), GridMetres);
			if (SquareDistance <= FMath::Square(Metres) + 1.0e-6)
			{
				Near.Add({ SquareDistance, Piece.Id });
			}
		}
	}
	// Of two at the same distance the older one: the answer must not depend on anything else.
	Near.Sort([](const FNear& A, const FNear& B) { return A.SquareDistance != B.SquareDistance ? A.SquareDistance < B.SquareDistance : A.Id < B.Id; });
	TArray<int32> Ids;
	for (const FNear& Store : Near)
	{
		Ids.Add(Store.Id);
	}
	return Ids;
}

void AABuild::GetParts(const FAAPiece& Piece, TArray<FAAPiecePart>& OutParts)
{
	OutParts.Reset();

	// A machine that is drawn as a model has the shape of the model's collision boxes.
	const FAAMachineModels& Models = FAAMachineModels::Get();
	if (const FAAMachineModel* Model = Models.IsAvailable() ? Models.Find(ModelName(Piece.Type)) : nullptr)
	{
		TArray<FBox> Boxes;
		AAMachine::GetBoxes(*Model, Piece.Origin, Piece.Rotation, Boxes);
		for (const FBox& Box : Boxes)
		{
			OutParts.Add(BoxPart(EAAPartLook::Machine, Box.Min, Box.Max));
		}
		return;
	}

	const FVector O = ToVector(Piece.Origin);
	const double F = FoundationSize;
	// A wall reaches half its thickness past both ends, so that walls close where they meet at a corner.
	const double Half = GetHalfThickness(Piece.Type);
	const double End0 = -Half;
	const double End1 = WallWidth + Half;
	switch (Piece.Type)
	{
	case EAAPieceType::Foundation:
		OutParts.Add(BoxPart(EAAPartLook::Foundation, O + FVector(0.0, 0.0, -1.0), O + FVector(F, F, FoundationLip)));
		break;

	case EAAPieceType::Roof:
		OutParts.Add(BoxPart(EAAPartLook::Roof, O - FVector(RoofOverhang, RoofOverhang, 0.0), O + FVector(F + RoofOverhang, F + RoofOverhang, RoofThickness)));
		break;

	case EAAPieceType::Wall:
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, End0, End1, -Half, Half, 0.0, WallHeight));
		break;

	case EAAPieceType::BrickWall:
		OutParts.Add(WallPart(Piece, EAAPartLook::Brick, End0, End1, -Half, Half, 0.0, WallHeight));
		break;

	case EAAPieceType::DoorWall:
	{
		const double Door0 = DoorOffset;
		const double Door1 = Door0 + 1.0;
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, End0, Door0, -Half, Half, 0.0, WallHeight));
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, Door1, End1, -Half, Half, 0.0, WallHeight));
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, Door0, Door1, -Half, Half, DoorHeight, WallHeight));
		// The leaf swings outwards: it takes no room from what stands inside. Open it is in nobody's way, neither his
		// who opens it from out there nor his who comes along the wall. Shut it reaches a finger's breadth into the
		// wall on three sides, or light shines through the cracks.
		FAAPiecePart Leaf = WallPart(Piece, EAAPartLook::Door, Door0 - 0.01, Door1 + 0.01, -LeafHalf, LeafHalf, FoundationLip, DoorHeight + 0.01);
		HangOnLeaf(Piece, Leaf);
		OutParts.Add(Leaf);
		break;
	}

	case EAAPieceType::WallVent:
	{
		// A hole of 1 x 1 m at the wall's foot, with blades that turn in it.
		const double Vent0 = WallVentOffset;
		const double Vent1 = Vent0 + 1.0;
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, End0, Vent0, -Half, Half, 0.0, WallHeight));
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, Vent1, End1, -Half, Half, 0.0, WallHeight));
		OutParts.Add(WallPart(Piece, EAAPartLook::Wall, Vent0, Vent1, -Half, Half, 1.0, WallHeight));
		AddVentBlades(Piece, OutParts);
		break;
	}

	case EAAPieceType::RoofVent:
	{
		// Four strips round a hole of 2 x 1 m, with a lid on a low frame: flat when shut, upright when open.
		const double X0 = RoofVentOffset;
		const double X1 = X0 + RoofVentWidth;
		const double Y0 = RoofVentOffset;
		const double Y1 = Y0 + 1.0;
		const double E = RoofOverhang;
		OutParts.Add(BoxPart(EAAPartLook::Roof, O + FVector(-E, -E, 0.0), O + FVector(F + E, Y0, RoofThickness)));
		OutParts.Add(BoxPart(EAAPartLook::Roof, O + FVector(-E, Y1, 0.0), O + FVector(F + E, F + E, RoofThickness)));
		OutParts.Add(BoxPart(EAAPartLook::Roof, O + FVector(-E, Y0, 0.0), O + FVector(X0, Y1, RoofThickness)));
		OutParts.Add(BoxPart(EAAPartLook::Roof, O + FVector(X1, Y0, 0.0), O + FVector(F + E, Y1, RoofThickness)));
		// The frame the lid lies on.
		const double Top = RoofThickness + VentCurb;
		OutParts.Add(BoxPart(EAAPartLook::Frame, O + FVector(X0 - 0.08, Y0 - 0.08, -0.02), O + FVector(X1 + 0.08, Y0, Top)));
		OutParts.Add(BoxPart(EAAPartLook::Frame, O + FVector(X0 - 0.08, Y1, -0.02), O + FVector(X1 + 0.08, Y1 + 0.08, Top)));
		OutParts.Add(BoxPart(EAAPartLook::Frame, O + FVector(X0 - 0.08, Y0, -0.02), O + FVector(X0, Y1, Top)));
		OutParts.Add(BoxPart(EAAPartLook::Frame, O + FVector(X1, Y0, -0.02), O + FVector(X1 + 0.08, Y1, Top)));
		FAAPiecePart Lid = BoxPart(EAAPartLook::Door, O + FVector(X0 - 0.08, Y0 - 0.08, Top), O + FVector(X1 + 0.08, Y1 + 0.08, Top + LidThickness));
		Lid.Hinge = O + FVector(0.0, Y1 + 0.08, Top);
		Lid.HingeAxis = 0;
		Lid.OpenDegrees = -90.0;  // its edge on the low side of y goes up
		OutParts.Add(Lid);
		// Bars, so that nobody on the roof falls through.
		for (int32 Index = 1; Index < 6; ++Index)
		{
			const double X = X0 + RoofVentWidth * Index / 6.0;
			OutParts.Add(BoxPart(EAAPartLook::Metal, O + FVector(X - 0.015, Y0, 0.24), O + FVector(X + 0.015, Y1, 0.28)));
		}
		break;
	}

	case EAAPieceType::Board:
		// Two posts and a panel at the back of its cell, facing +Y before it is turned.
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Frame, FVector(0.04, 0.10, 0.0), FVector(0.14, 0.20, 2.0)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Frame, FVector(0.86, 0.10, 0.0), FVector(0.96, 0.20, 2.0)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Wall, FVector(0.02, 0.20, 0.85), FVector(0.98, 0.26, 1.85)));
		break;

	// The machines and the store: drawn like this only while Content/Machines is missing. Front at the
	// high end of y.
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

	case EAAPieceType::Kiln:
		// A block of brick with a rounded top and a chimney at the back.
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Brick, FVector(0.1, 0.1, 0.0), FVector(2.9, 2.9, 1.7)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Brick, FVector(0.5, 0.5, 1.7), FVector(2.5, 2.5, 2.2), EAAPartMesh::Cylinder));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Brick, FVector(0.15, 0.15, 1.7), FVector(0.75, 0.75, 3.0)));
		break;

	case EAAPieceType::Crusher:
		// A hopper at the back, the jaws' housing, a chute to the front.
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(0.1, 0.1, 0.0), FVector(1.9, 2.1, 1.3)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Metal, FVector(0.3, 0.2, 1.3), FVector(1.7, 1.4, 2.0)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(0.5, 2.1, 0.0), FVector(1.5, 2.95, 0.6)));
		break;

	case EAAPieceType::Press:
		// A bed, two columns, a crown and the ram between them.
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(0.1, 0.2, 0.0), FVector(1.9, 1.9, 0.9)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(0.1, 0.5, 0.9), FVector(0.4, 1.5, 2.4)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(1.6, 0.5, 0.9), FVector(1.9, 1.5, 2.4)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(0.1, 0.4, 2.4), FVector(1.9, 1.6, 2.95)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Metal, FVector(0.7, 0.7, 1.3), FVector(1.3, 1.3, 2.4), EAAPartMesh::Cylinder));
		break;

	case EAAPieceType::Assembler:
		// A bench round a turntable, with a post and an arm.
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(0.1, 0.1, 0.0), FVector(2.9, 2.9, 0.8)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Metal, FVector(0.8, 1.0, 0.8), FVector(2.4, 2.6, 0.95), EAAPartMesh::Cylinder));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(0.2, 0.2, 0.8), FVector(0.6, 0.6, 1.95)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(0.6, 0.25, 1.65), FVector(1.9, 0.55, 1.95)));
		break;

	case EAAPieceType::Store:
		// A bin of boards on posts, with a chute at the front.
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Wall, FVector(0.1, 0.1, 0.0), FVector(1.9, 1.75, 1.8)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Metal, FVector(0.65, 1.75, 0.3), FVector(1.35, 1.95, 0.8)));
		break;

	default:
		break;
	}

	if (Piece.bDoorOpen)
	{
		for (FAAPiecePart& Part : OutParts)
		{
			if (Part.Moves())
			{
				SwingOpen(Part);
			}
		}
	}
}

void AABuild::GetTrim(const FAAPiece& Piece, TArray<FAAPiecePart>& OutParts)
{
	OutParts.Reset();
	const FVector O = ToVector(Piece.Origin);
	const double F = FoundationSize;
	const double Face = TimberHalf + 0.02;  // stands a little out of the wall on both sides
	switch (Piece.Type)
	{
	case EAAPieceType::Foundation:
		// The boards of the floor, a finger's breadth above the concrete.
		OutParts.Add(BoxPart(EAAPartLook::Floor, O + FVector(0.0, 0.0, FoundationLip - 0.03), O + FVector(F, F, FoundationLip + 0.004)));
		break;

	case EAAPieceType::DoorWall:
	{
		const double D0 = DoorOffset;
		const double D1 = D0 + 1.0;
		const double H = DoorHeight;
		OutParts.Add(WallPart(Piece, EAAPartLook::Frame, D0 - 0.10, D0, -Face, Face, 0.0, H + 0.10));
		OutParts.Add(WallPart(Piece, EAAPartLook::Frame, D1, D1 + 0.10, -Face, Face, 0.0, H + 0.10));
		OutParts.Add(WallPart(Piece, EAAPartLook::Frame, D0, D1, -Face, Face, H, H + 0.10));
		// On the leaf: three ledges on each side and a handle at its free end. They turn with it.
		auto OnLeaf = [&Piece, &OutParts](EAAPartLook Look, double Along0, double Along1, double Out0, double Out1, double Up0, double Up1)
		{
			FAAPiecePart Part = WallPart(Piece, Look, Along0, Along1, Out0, Out1, Up0, Up1);
			HangOnLeaf(Piece, Part);
			OutParts.Add(Part);
		};
		for (const double Up : { 0.25, 1.02, 1.78 })
		{
			OnLeaf(EAAPartLook::Frame, D0 + 0.05, D1 - 0.05, -LeafHalf - 0.015, LeafHalf + 0.015, Up, Up + 0.12);
		}
		OnLeaf(EAAPartLook::Metal, D0 + 0.12, D0 + 0.16, -LeafHalf - 0.06, LeafHalf + 0.06, 0.95, 1.21);
		// The lantern: a light between two plates, on an arm.
		const double L = LanternAlong;
		const double In = -TimberHalf - 0.14;
		OutParts.Add(WallPart(Piece, EAAPartLook::Metal, L - 0.015, L + 0.015, In, -TimberHalf, LanternUp + 0.13, LanternUp + 0.16));
		OutParts.Add(WallPart(Piece, EAAPartLook::Metal, L - 0.07, L + 0.07, In - 0.07, In + 0.07, LanternUp + 0.09, LanternUp + 0.12));
		OutParts.Add(WallPart(Piece, EAAPartLook::Metal, L - 0.07, L + 0.07, In - 0.07, In + 0.07, LanternUp - 0.12, LanternUp - 0.09));
		OutParts.Add(WallPart(Piece, EAAPartLook::Lamp, L - 0.045, L + 0.045, In - 0.045, In + 0.045, LanternUp - 0.09, LanternUp + 0.09));
		break;
	}

	case EAAPieceType::WallVent:
	{
		const double V0 = WallVentOffset;
		const double V1 = V0 + 1.0;
		OutParts.Add(WallPart(Piece, EAAPartLook::Frame, V0 - 0.10, V0, -Face, Face, 0.0, 1.10));
		OutParts.Add(WallPart(Piece, EAAPartLook::Frame, V1, V1 + 0.10, -Face, Face, 0.0, 1.10));
		OutParts.Add(WallPart(Piece, EAAPartLook::Frame, V0, V1, -Face, Face, 1.0, 1.10));
		break;
	}

	case EAAPieceType::Board:
	{
		// A small roof, a frame round the panel, and papers.
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Roof, FVector(0.0, 0.07, 2.0), FVector(1.0, 0.45, 2.05)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Frame, FVector(0.0, 0.18, 1.85), FVector(1.0, 0.29, 1.93)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Frame, FVector(0.0, 0.18, 0.77), FVector(1.0, 0.29, 0.85)));
		const double Papers[][4] = { { 0.10, 0.46, 1.38, 1.78 }, { 0.56, 0.90, 1.50, 1.76 }, { 0.54, 0.86, 1.02, 1.42 }, { 0.14, 0.44, 0.98, 1.28 } };  // x and z from and to
		for (const double (&Sheet)[4] : Papers)
		{
			OutParts.Add(TurnedPart(Piece, EAAPartLook::Paper, FVector(Sheet[0], 0.26, Sheet[2]), FVector(Sheet[1], 0.268, Sheet[3])));
		}
		AddBoardInk(Piece, OutParts);
		break;
	}

	case EAAPieceType::Kiln:
		// Two fire mouths in front.
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(0.45, 2.88, 0.2), FVector(1.05, 2.93, 0.9)));
		OutParts.Add(TurnedPart(Piece, EAAPartLook::Machine, FVector(1.95, 2.88, 0.2), FVector(2.55, 2.93, 0.9)));
		break;

	default:
		break;
	}
}
