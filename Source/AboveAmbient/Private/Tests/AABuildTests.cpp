#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AASaveSubsystem.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"

namespace
{
	const FVector BuildTestUp(0.0, 0.0, 1.0);

	/** Snaps a piece for a hit on a level surface and places it. Returns the placed piece's id, or 0. */
	int32 SnapAndPlace(UAABuildSubsystem* Build, EAAPieceType Type, uint8 Rotation, const FVector& HitCm, FAAPiece& OutPiece)
	{
		if (!UAABuildToolComponent::ComputePlacement(Type, Rotation, HitCm, BuildTestUp, Build, OutPiece))
		{
			return 0;
		}
		return Build->PlacePiece(OutPiece);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABuildSnapsToHeatGridTest, "AboveAmbient.Build.SnapsToTheHeatGrid", AATests::Flags)
bool FAABuildSnapsToHeatGridTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build) || !TestNotNull(TEXT("Heat bridge"), Heat) || !TestTrue(TEXT("Heat bridge ready"), Heat->IsReady()))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);
	// A stove goes into the 1 m cell under the crosshair, wherever in that cell the crosshair is,
	// and the sim cell of the same number becomes the machine.
	struct FStoveCase
	{
		FVector HitCm;
		FIntVector Cell;
	};
	const FStoveCase StoveCases[] = {
		{ FVector(123.0, -456.0, 0.0), FIntVector(1, -5, 0) },
		{ FVector(199.9, 0.1, 0.0), FIntVector(1, 0, 0) },
		{ FVector(-0.1, -0.1, 0.0), FIntVector(-1, -1, 0) },
		{ FVector(1050.0, 2099.0, 0.0), FIntVector(10, 20, 0) },
		{ FVector(-6399.0, 6399.0, 0.0), FIntVector(-64, 63, 0) },  // the corner cell of the sim box
	};
	for (const FStoveCase& Case : StoveCases)
	{
		FAAPiece Piece;
		const int32 Id = SnapAndPlace(Build, EAAPieceType::Stove, 0, Case.HitCm, Piece);
		const FString Where = FString::Printf(TEXT("stove aimed at (%.1f, %.1f) cm"), Case.HitCm.X, Case.HitCm.Y);
		TestTrue(Where + TEXT(": placed"), Id != 0);
		TestEqual(Where + TEXT(": grid cell"), Piece.Origin, Case.Cell);
		TestTrue(Where + TEXT(": the same sim cell is the machine"), Heat->IsMachineCell(Case.Cell));
		TestTrue(Where + TEXT(": the cell above is air"), Heat->IsAirCell(Case.Cell + FIntVector(0, 0, 1)));
		// Its drawn shape lies inside that cell: grid metres times 100 are world centimetres.
		TArray<FAAPiecePart> Parts;
		AABuild::GetParts(Piece, Parts);
		const FVector BodyCenterCm = AABuild::GridToWorld((Parts[0].Min + Parts[0].Max) * 0.5);
		TestEqual(Where + TEXT(": the drawn stove is in the cell"), AABuild::WorldToCell(BodyCenterCm), Case.Cell);
		TestTrue(Where + TEXT(": the sim reads the same cell at that world position"), Heat->IsMachineCell(AABuild::WorldToCell(BodyCenterCm)));
	}

	// A foundation: corner on the 1 m grid, centred on the crosshair, filling the ground layer below.
	FAAPiece Foundation;
	TestTrue(TEXT("Foundation placed"), SnapAndPlace(Build, EAAPieceType::Foundation, 0, FVector(-2040.0, 1870.0, 0.0), Foundation) != 0);
	TestEqual(TEXT("Foundation corner"), Foundation.Origin, FIntVector(-22, 17, 0));
	TestTrue(TEXT("Foundation cell, lowest corner"), Heat->IsFoundationCell(FIntVector(-22, 17, -1)));
	TestTrue(TEXT("Foundation cell, highest corner"), Heat->IsFoundationCell(FIntVector(-19, 20, -1)));
	TestFalse(TEXT("West of it"), Heat->IsFoundationCell(FIntVector(-23, 17, -1)));
	TestFalse(TEXT("North of it"), Heat->IsFoundationCell(FIntVector(-19, 21, -1)));
	TestFalse(TEXT("Under it"), Heat->IsFoundationCell(FIntVector(-20, 18, -2)));
	TestTrue(TEXT("Air on it"), Heat->IsAirCell(FIntVector(-20, 18, 0)));

	// Moving the crosshair by one metre moves the piece by exactly one metre: 1 m snapping.
	for (int32 Step = 0; Step < 6; ++Step)
	{
		FAAPiece Moved;
		UAABuildToolComponent::ComputePlacement(EAAPieceType::Foundation, 0, FVector(3040.0 + Step * 100.0, 1870.0, 0.0), BuildTestUp, Build, Moved);
		TestEqual(TEXT("Foundation follows the crosshair in 1 m steps"), Moved.Origin, FIntVector(28 + Step, 17, 0));
		// Within a metre nothing moves.
		FAAPiece Same;
		UAABuildToolComponent::ComputePlacement(EAAPieceType::Foundation, 0, FVector(3040.0 + Step * 100.0 + 9.0, 1870.0, 0.0), BuildTestUp, Build, Same);
		TestEqual(TEXT("Foundation stays put within a metre"), Same.Origin, Moved.Origin);
	}

	// On top of the foundation (its lip is 5 cm high) pieces stand on the foundation's level, z = 0.
	FAAPiece OnFoundation;
	TestTrue(TEXT("Stove on the foundation placed"), UAABuildToolComponent::ComputePlacement(EAAPieceType::Stove, 0, FVector(-2040.0, 1870.0, 5.0), BuildTestUp, Build, OnFoundation));
	TestEqual(TEXT("Stove on the foundation"), OnFoundation.Origin, FIntVector(-21, 18, 0));

	// A bloomery: 2 x 2 cells centred on the crosshair, 3 high.
	FAAPiece Bloomery;
	TestTrue(TEXT("Bloomery placed"), SnapAndPlace(Build, EAAPieceType::Bloomery, 0, FVector(3010.0, -3010.0, 0.0), Bloomery) != 0);
	TestEqual(TEXT("Bloomery corner"), Bloomery.Origin, FIntVector(29, -31, 0));
	TestTrue(TEXT("Bloomery cell"), Heat->IsMachineCell(FIntVector(30, -30, 2)));
	TestTrue(TEXT("Beside the bloomery"), Heat->IsAirCell(FIntVector(31, -30, 0)));

	// A roof aimed at the top of a wall on a foundation covers exactly that foundation, at the wall's top.
	FAAPiece Wall;
	TestTrue(TEXT("Wall placed"), SnapAndPlace(Build, EAAPieceType::Wall, 0, FVector(-1830.0, 1900.0, 5.0), Wall) != 0);
	FAAPiece Roof;
	TestTrue(TEXT("Roof snapped"), UAABuildToolComponent::ComputePlacement(EAAPieceType::Roof, 0, FVector(-1810.0, 1905.0, 400.0), BuildTestUp, Build, Roof));
	TestEqual(TEXT("Roof over the foundation, at the top of the wall"), Roof.Origin, FIntVector(-22, 17, 4));
	TestTrue(TEXT("Roof placed"), Build->PlacePiece(Roof) != 0);
	TestEqual(TEXT("The roof lies on the faces under the cells at z = 4"), Heat->GetWallTypeName(FIntVector(-22, 17, 4), 2), FString(TEXT("timber_plank")));
	TArray<FAAPiecePart> RoofParts;
	AABuild::GetParts(Roof, RoofParts);
	TestEqual(TEXT("The drawn roof starts at 4 m"), AABuild::GridToWorld(RoofParts[0].Min).Z, 400.0, 1.0e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABuildWallsOnFacesTest, "AboveAmbient.Build.WallsSitOnCellFaces", AATests::Flags)
bool FAABuildWallsOnFacesTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build) || !TestNotNull(TEXT("Heat bridge"), Heat) || !TestTrue(TEXT("Heat bridge ready"), Heat->IsReady()))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);
	const FString None;
	const FString Timber(TEXT("timber_plank"));
	// What stands on the low face of a cell across x (0) or y (1). A wall takes no cell: those beside it stay air.
	auto Face = [Heat](int32 X, int32 Y, int32 Z, uint8 Axis) { return Heat->GetWallTypeName(FIntVector(X, Y, Z), Axis); };
	auto IsAir = [Heat](int32 X, int32 Y, int32 Z) { return Heat->IsAirCell(FIntVector(X, Y, Z)); };

	// In the open a wall lies on the nearest grid line (a cell face), across the way it faces.
	// Facing +X: the plane x = 3, which in the sim are the low faces of the cells at x = 3.
	FAAPiece Wall;
	TestTrue(TEXT("Wall facing +X placed"), SnapAndPlace(Build, EAAPieceType::Wall, 0, FVector(310.0, 120.0, 0.0), Wall) != 0);
	TestEqual(TEXT("Wall facing +X: origin"), Wall.Origin, FIntVector(3, -1, 0));
	TArray<FAAPiecePart> Parts;
	AABuild::GetParts(Wall, Parts);
	const double Half = AABuild::GetHalfThickness(EAAPieceType::Wall);
	TestTrue(TEXT("A wall is thin: machines stand 10 cm clear of it"), Half > 0.0 && Half <= 0.1);
	TestEqual(TEXT("Wall facing +X: in the middle of the plane x = 3, outer side"), Parts[0].Max.X, 3.0 + Half, 1.0e-9);
	TestEqual(TEXT("Wall facing +X: in the middle of the plane x = 3, inner side"), Parts[0].Min.X, 3.0 - Half, 1.0e-9);
	TestEqual(TEXT("Wall facing +X: 4 m wide, and half its thickness more at each end to close a corner"), Parts[0].Max.Y - Parts[0].Min.Y, 4.0 + 2.0 * Half, 1.0e-9);
	TestEqual(TEXT("Wall facing +X: 4 m high"), Parts[0].Max.Z - Parts[0].Min.Z, 4.0, 1.0e-9);
	TestEqual(TEXT("Wall facing +X: its first face"), Face(3, -1, 0, 0), Timber);
	TestEqual(TEXT("Wall facing +X: its last face"), Face(3, 2, 3, 0), Timber);
	TestTrue(TEXT("Wall facing +X: the cell in front of it is air"), IsAir(3, 0, 0));
	TestTrue(TEXT("Wall facing +X: the cell behind it is air"), IsAir(2, 0, 0));
	TestEqual(TEXT("Wall facing +X: nothing a metre behind it"), Face(2, 0, 0, 0), None);
	TestEqual(TEXT("Wall facing +X: nothing past its end"), Face(3, 3, 0, 0), None);
	TestEqual(TEXT("Wall facing +X: nothing above it"), Face(3, 0, 4, 0), None);

	// Facing -X: the plane x = -3.
	TestTrue(TEXT("Wall facing -X placed"), SnapAndPlace(Build, EAAPieceType::Wall, 2, FVector(-310.0, 120.0, 0.0), Wall) != 0);
	TestEqual(TEXT("Wall facing -X: origin"), Wall.Origin, FIntVector(-3, -1, 0));
	AABuild::GetParts(Wall, Parts);
	TestEqual(TEXT("Wall facing -X: in the middle of the plane x = -3"), (Parts[0].Min.X + Parts[0].Max.X) * 0.5, -3.0, 1.0e-9);
	TestEqual(TEXT("Wall facing -X: its faces"), Face(-3, 0, 0, 0), Timber);
	TestEqual(TEXT("Wall facing -X: none across y"), Face(-3, 0, 0, 1), None);

	// Facing +Y and -Y: planes y = 13 and y = -13.
	TestTrue(TEXT("Wall facing +Y placed"), SnapAndPlace(Build, EAAPieceType::Wall, 1, FVector(120.0, 1310.0, 0.0), Wall) != 0);
	TestEqual(TEXT("Wall facing +Y: origin"), Wall.Origin, FIntVector(-1, 13, 0));
	TestEqual(TEXT("Wall facing +Y: its faces"), Face(-1, 13, 0, 1), Timber);
	TestEqual(TEXT("Wall facing +Y: nothing before it"), Face(-1, 12, 0, 1), None);
	TestTrue(TEXT("Wall facing -Y placed"), SnapAndPlace(Build, EAAPieceType::Wall, 3, FVector(120.0, -1310.0, 0.0), Wall) != 0);
	TestEqual(TEXT("Wall facing -Y: origin"), Wall.Origin, FIntVector(-1, -13, 0));
	TestEqual(TEXT("Wall facing -Y: its faces"), Face(-1, -13, 0, 1), Timber);
	TestEqual(TEXT("Wall facing -Y: nothing before it"), Face(-1, -14, 0, 1), None);

	// At a foundation a wall takes the nearest edge and faces outwards, whatever the rotation.
	const FIntVector F(20, 20, 0);
	TestTrue(TEXT("Foundation placed"), Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, F)) != 0);
	struct FEdgeCase
	{
		const TCHAR* Name;
		FVector HitCm;         // on the foundation's top, near one edge
		FIntVector Origin;
		uint8 Rotation;
		FIntVector FaceCell;   // the wall is on the low face of this cell
		uint8 Axis;
	};
	const FEdgeCase Edges[] = {
		{ TEXT("east edge"), FVector(2370.0, 2200.0, 5.0), FIntVector(24, 20, 0), 0, FIntVector(24, 21, 1), 0 },
		{ TEXT("north edge"), FVector(2200.0, 2380.0, 5.0), FIntVector(20, 24, 0), 1, FIntVector(21, 24, 1), 1 },
		{ TEXT("west edge"), FVector(2020.0, 2200.0, 5.0), FIntVector(20, 20, 0), 2, FIntVector(20, 21, 1), 0 },
		{ TEXT("south edge"), FVector(2200.0, 2030.0, 5.0), FIntVector(20, 20, 0), 3, FIntVector(21, 20, 1), 1 },
	};
	for (const FEdgeCase& Edge : Edges)
	{
		for (uint8 Given = 0; Given < 4; ++Given)
		{
			FAAPiece Snapped;
			UAABuildToolComponent::ComputePlacement(EAAPieceType::Wall, Given, Edge.HitCm, BuildTestUp, Build, Snapped);
			TestEqual(FString::Printf(TEXT("%s: origin (rotation %d given)"), Edge.Name, Given), Snapped.Origin, Edge.Origin);
			TestEqual(FString::Printf(TEXT("%s: faces outwards (rotation %d given)"), Edge.Name, Given), static_cast<int32>(Snapped.Rotation), static_cast<int32>(Edge.Rotation));
		}
		FAAPiece Placed;
		TestTrue(FString::Printf(TEXT("%s: placed"), Edge.Name), SnapAndPlace(Build, EAAPieceType::Wall, 0, Edge.HitCm, Placed) != 0);
		TestEqual(FString::Printf(TEXT("%s: the wall is on the footprint's edge"), Edge.Name), Heat->GetWallTypeName(Edge.FaceCell, Edge.Axis), Timber);
		// The drawn wall stands over the foundation's edge.
		AABuild::GetParts(Placed, Parts);
		const FVector Normal(AABuild::WallNormal(Placed.Rotation));
		TestEqual(FString::Printf(TEXT("%s: the middle of the wall is over the edge"), Edge.Name), ((Parts[0].Min + Parts[0].Max) * 0.5) | Normal, FVector(Placed.Origin) | Normal, 1.0e-9);
	}
	// Four walls around one foundation: all 4 x 4 x 4 cells between them are air.
	int32 Solid = 0;
	for (int32 Cell = 0; Cell < 64; ++Cell)
	{
		Solid += IsAir(20 + Cell % 4, 20 + Cell / 4 % 4, Cell / 16) ? 0 : 1;
	}
	TestEqual(TEXT("Cells of the room that are not air"), Solid, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABuildBlockedPlacementTest, "AboveAmbient.Build.BlockedPlacement", AATests::Flags)
bool FAABuildBlockedPlacementTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);

	auto Fits = [Build](EAAPieceType Type, int32 X, int32 Y, int32 Z, uint8 Rotation = 0)
	{
		return Build->CanPlace(FAAPiece(Type, FIntVector(X, Y, Z), Rotation));
	};
	auto Place = [Build](EAAPieceType Type, int32 X, int32 Y, int32 Z, uint8 Rotation = 0)
	{
		return Build->PlacePiece(FAAPiece(Type, FIntVector(X, Y, Z), Rotation));
	};
	auto Reason = [Build](EAAPieceType Type, int32 X, int32 Y, int32 Z, uint8 Rotation = 0)
	{
		FString Why;
		Build->CanPlace(FAAPiece(Type, FIntVector(X, Y, Z), Rotation), &Why);
		return Why;
	};

	// Foundations may touch but not overlap.
	TestTrue(TEXT("First foundation"), Place(EAAPieceType::Foundation, 0, 0, 0) != 0);
	TestEqual(TEXT("The same foundation again is refused"), Place(EAAPieceType::Foundation, 0, 0, 0), 0);
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Foundation, 0, 0, 0), FString(TEXT("A foundation is already there")));
	TestFalse(TEXT("A foundation overlapping by a metre is blocked"), Fits(EAAPieceType::Foundation, 3, 0, 0));
	TestFalse(TEXT("A foundation overlapping at a corner is blocked"), Fits(EAAPieceType::Foundation, -3, -3, 0));
	TestTrue(TEXT("A foundation next to it fits"), Place(EAAPieceType::Foundation, 4, 0, 0) != 0);
	TestFalse(TEXT("A foundation a level up is blocked: they lie on the ground"), Fits(EAAPieceType::Foundation, 0, 0, 1));
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Foundation, 0, 0, 1), FString(TEXT("Not on the ground")));

	// Walls: one per stretch of a cell face, whichever way it faces. Corners and stacking are fine.
	TestTrue(TEXT("Wall on the face x = 4"), Place(EAAPieceType::Wall, 4, 0, 0, 0) != 0);
	TestEqual(TEXT("The same wall again is refused"), Place(EAAPieceType::Wall, 4, 0, 0, 0), 0);
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Wall, 4, 0, 0, 0), FString(TEXT("A wall is already there")));
	TestFalse(TEXT("The same face, facing the other way, is blocked"), Fits(EAAPieceType::Wall, 4, 0, 0, 2));
	TestFalse(TEXT("The same face, shifted one metre along, is blocked"), Fits(EAAPieceType::Wall, 4, 1, 0, 0));
	TestTrue(TEXT("A door wall in exactly its place fits: the plain wall gives way"), Fits(EAAPieceType::DoorWall, 4, 0, 0, 0) && Fits(EAAPieceType::BrickWall, 4, 0, 0, 2));
	TestFalse(TEXT("A door wall over a part of it is blocked"), Fits(EAAPieceType::DoorWall, 4, 1, 0, 0));
	TestFalse(TEXT("The same face, overlapping in height, is blocked"), Fits(EAAPieceType::Wall, 4, 0, 2, 0));
	TestTrue(TEXT("The next stretch of the same face fits"), Fits(EAAPieceType::Wall, 4, 4, 0, 0));
	TestTrue(TEXT("Stacked on top fits"), Fits(EAAPieceType::Wall, 4, 0, 4, 0));
	TestTrue(TEXT("A wall meeting it at the corner fits"), Place(EAAPieceType::Wall, 0, 4, 0, 1) != 0);
	TestTrue(TEXT("A wall on the next face, a metre away, fits: walls fill no cells"), Fits(EAAPieceType::Wall, 3, 0, 0, 2));

	// Machines need free cells, and a wall fills none: right against it on either side is fine. Nothing
	// may be built through a machine.
	TestTrue(TEXT("A stove right against the wall, inside, fits"), Fits(EAAPieceType::Stove, 3, 1, 0));
	TestTrue(TEXT("A stove right against the wall, outside, fits"), Fits(EAAPieceType::Stove, 4, 1, 0));
	TestTrue(TEXT("A stove in a free cell"), Place(EAAPieceType::Stove, 1, 1, 0) != 0);
	TestFalse(TEXT("A second stove in the same cell is blocked"), Fits(EAAPieceType::Stove, 1, 1, 0));
	TestFalse(TEXT("A bloomery over the stove is blocked"), Fits(EAAPieceType::Bloomery, 0, 0, 0));
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Bloomery, 0, 0, 0), FString(TEXT("In the way: Stove")));
	TestTrue(TEXT("A bloomery on the next foundation"), Place(EAAPieceType::Bloomery, 5, 1, 0) != 0);
	TestTrue(TEXT("A wall along one side of the bloomery fits"), Fits(EAAPieceType::Wall, 5, 0, 0, 0));
	TestTrue(TEXT("A wall along its other side fits"), Fits(EAAPieceType::Wall, 7, 0, 0, 0));
	TestFalse(TEXT("A wall through the bloomery is blocked"), Fits(EAAPieceType::Wall, 6, 0, 0, 0));
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Wall, 6, 0, 0, 0), FString(TEXT("In the way: Bloomery")));
	TestFalse(TEXT("A bloomery through a wall is blocked"), Fits(EAAPieceType::Bloomery, 3, 0, 0));
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Bloomery, 3, 1, 0), FString(TEXT("In the way: Timber wall")));

	// Roofs: at any height between the walls, not through a machine.
	TestTrue(TEXT("A roof at the top of the walls"), Place(EAAPieceType::Roof, 0, 0, 4) != 0);
	TestTrue(TEXT("A roof half way up between the walls fits: it only touches them"), Fits(EAAPieceType::Roof, 0, 0, 2));
	TestTrue(TEXT("A roof right above the bloomery fits"), Fits(EAAPieceType::Roof, 4, 0, 3));
	TestFalse(TEXT("A roof through the bloomery is blocked"), Fits(EAAPieceType::Roof, 4, 0, 2));
	TestFalse(TEXT("A second roof in the same place is blocked"), Fits(EAAPieceType::Roof, 0, 0, 4));
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Roof, 0, 0, 4), FString(TEXT("A roof is already there")));
	TestTrue(TEXT("A roof with a vent in exactly its place fits: the plain roof gives way"), Fits(EAAPieceType::RoofVent, 0, 0, 4));
	TestFalse(TEXT("A roof with a vent over part of it is blocked"), Fits(EAAPieceType::RoofVent, 3, 3, 4));
	TestFalse(TEXT("A roof on the ground is blocked"), Fits(EAAPieceType::Roof, 20, 20, 0));
	TestFalse(TEXT("A wall up through the middle of the roof is blocked"), Fits(EAAPieceType::Wall, 2, 0, 1, 0));
	TestFalse(TEXT("A wall over the lower half of another is blocked"), Fits(EAAPieceType::Wall, 4, 0, 1, 0));

	// The build area is the box the heat sim covers.
	TestFalse(TEXT("A foundation sticking out of the area is blocked"), Fits(EAAPieceType::Foundation, 62, 0, 0));
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Foundation, 62, 0, 0), FString(TEXT("Outside the building area")));
	TestTrue(TEXT("A foundation at the edge of the area fits"), Fits(EAAPieceType::Foundation, 60, 60, 0));
	TestFalse(TEXT("A stove above the area is blocked"), Fits(EAAPieceType::Stove, 10, 10, 30));
	TestFalse(TEXT("A stove in the air is blocked"), Fits(EAAPieceType::Stove, 10, 10, 29));
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Stove, 10, 10, 4), FString(TEXT("Nothing to stand on")));
	TestFalse(TEXT("On a roof there is nothing for a machine to stand on either"), Fits(EAAPieceType::Stove, 1, 1, 4));
	TestFalse(TEXT("A stove below the ground is blocked"), Fits(EAAPieceType::Stove, 10, 10, -1));
	TestEqual(TEXT("Reason"), Reason(EAAPieceType::Stove, 10, 10, -1), FString(TEXT("Below the ground")));
	TestFalse(TEXT("A foundation two layers down is blocked"), Fits(EAAPieceType::Foundation, 10, 10, -1));
	TestFalse(TEXT("A wall across the edge of the area is blocked"), Fits(EAAPieceType::Wall, 64, 62, 0, 2));

	// Asking does not build anything; refusals did not either.
	TestEqual(TEXT("Pieces so far"), Build->GetPieces().Num(), 7);

	// Remove the stove and the cell is free again.
	const FAAPiece* Stove = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Stove; });
	if (TestNotNull(TEXT("Stove"), Stove))
	{
		TestTrue(TEXT("Stove removed"), Build->RemovePiece(Stove->Id));
		TestTrue(TEXT("The cell is free again"), Fits(EAAPieceType::Stove, 1, 1, 0));
		TestTrue(TEXT("A bloomery fits there now"), Fits(EAAPieceType::Bloomery, 0, 0, 0));
	}
	TestFalse(TEXT("Removing something that is not there fails"), Build->RemovePiece(987654));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABuildToolTest, "AboveAmbient.Build.ToolPlacesRotatesAndRemoves", AATests::Flags)
bool FAABuildToolTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	FString Error;
	AAAPlayerController* Controller = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(50.0, 0.0, 200.0)));
	AAAPlayerCharacter* Player = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr;
	UAABuildToolComponent* Tool = Controller ? Controller->GetBuildTool() : nullptr;
	if (!TestNotNull(TEXT("Build subsystem"), Build) || !TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Build tool"), Tool))
	{
		return false;
	}
	World.Tick(90);  // land

	// Building costs something: a store out of the way pays for what follows. It is not counted below.
	const int32 StoreId = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(-20, -20, 0)));
	World->GetSubsystem<UAAHeatBridgeSubsystem>()->PutGoods(StoreId, UAAEconomySubsystem::StartingGoods());
	auto CountPlaced = [Build]() { return Build->GetPieces().Num() - 1; };

	// The menu: seven slots.
	const TCHAR* Names[] = { TEXT("Foundation"), TEXT("Wall"), TEXT("Wall with door"), TEXT("Roof"), TEXT("Stove"), TEXT("Bloomery"), TEXT("Remove") };
	for (int32 Slot = 1; Slot <= UAABuildToolComponent::NumSlots; ++Slot)
	{
		TestEqual(FString::Printf(TEXT("Slot %d"), Slot), FString(UAABuildToolComponent::SlotName(Slot)), FString(Names[Slot - 1]));
	}
	TestEqual(TEXT("Nothing selected at the start"), Tool->GetSlot(), 0);
	Tool->SelectSlot(9);
	TestEqual(TEXT("An unknown slot selects nothing"), Tool->GetSlot(), 0);

	// R turns the piece a quarter at a time.
	for (int32 Turn = 1; Turn <= 4; ++Turn)
	{
		Tool->Rotate();
		TestEqual(TEXT("Rotation after a turn"), static_cast<int32>(Tool->GetRotation()), Turn & 3);
	}

	// Slot 1, looking down at the floor ahead: a green ghost of a foundation.
	Tool->SelectSlot(1);
	Controller->SetControlRotation(FRotator(-45.0, 0.0, 0.0));
	World.Tick(2);
	TestTrue(TEXT("Foundation: there is a candidate"), Tool->HasCandidate());
	TestTrue(TEXT("Foundation: it fits"), Tool->IsCandidateValid());
	TestTrue(TEXT("Foundation: the ghost is shown"), Tool->GetVisibleGhostParts() == 1);
	TestTrue(TEXT("Foundation: the ghost is green"), Tool->IsGhostGreen());
	TestEqual(TEXT("Foundation: at ground level"), Tool->GetCandidate().Origin.Z, 0);
	const FIntVector FoundationOrigin = Tool->GetCandidate().Origin;
	AddInfo(FString::Printf(TEXT("Foundation candidate at grid (%d, %d, %d)"), FoundationOrigin.X, FoundationOrigin.Y, FoundationOrigin.Z));

	// Left mouse places it. Then the same spot is blocked and the ghost turns red.
	TestTrue(TEXT("Foundation: placed"), Tool->PrimaryAction());
	TestEqual(TEXT("One piece"), CountPlaced(), 1);
	World.Tick(2);
	TestTrue(TEXT("The same spot: still a candidate"), Tool->HasCandidate());
	TestFalse(TEXT("The same spot: blocked"), Tool->IsCandidateValid());
	TestFalse(TEXT("The same spot: the ghost is red"), Tool->IsGhostGreen());
	TestFalse(TEXT("The same spot: the reason is given"), Tool->GetBlockedReason().IsEmpty());
	TestFalse(TEXT("The same spot: left mouse places nothing"), Tool->PrimaryAction());
	TestEqual(TEXT("Still one piece"), CountPlaced(), 1);

	// Stand in the middle of the foundation.
	const FVector Middle = AABuild::GridToWorld(FVector(FoundationOrigin) + FVector(2.0, 2.0, 0.0)) + FVector(0.0, 0.0, 100.0);
	Player->SetActorLocation(Middle);
	World.Tick(30);

	// Slot 2, looking down towards the east edge: a wall on that edge, facing out.
	Tool->SelectSlot(2);
	Controller->SetControlRotation(FRotator(-45.0, 0.0, 0.0));
	World.Tick(2);
	TestTrue(TEXT("Wall: it fits"), Tool->IsCandidateValid());
	TestEqual(TEXT("Wall: on the east edge"), Tool->GetCandidate().Origin, FoundationOrigin + FIntVector(4, 0, 0));
	TestEqual(TEXT("Wall: faces east"), static_cast<int32>(Tool->GetCandidate().Rotation), 0);
	TestTrue(TEXT("Wall: placed"), Tool->PrimaryAction());
	const FAAPiece* EastWall = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Wall; });
	const int32 EastWallId = EastWall ? EastWall->Id : 0;

	// A piece that would stand where the player stands is blocked.
	Tool->SelectSlot(5);
	Controller->SetControlRotation(FRotator(-89.0, 0.0, 0.0));  // straight down at the player's own feet
	World.Tick(2);
	TestTrue(TEXT("Stove at the player's feet: a candidate"), Tool->HasCandidate());
	TestFalse(TEXT("Stove at the player's feet: blocked"), Tool->IsCandidateValid());
	TestEqual(TEXT("Stove at the player's feet: reason"), Tool->GetBlockedReason(), FString(TEXT("You are standing there")));

	// Slot 3, looking north: a wall with a door on the north edge.
	Tool->SelectSlot(3);
	Controller->SetControlRotation(FRotator(-45.0, 90.0, 0.0));
	World.Tick(2);
	TestTrue(TEXT("Door wall: it fits"), Tool->IsCandidateValid());
	TestEqual(TEXT("Door wall: on the north edge"), Tool->GetCandidate().Origin, FoundationOrigin + FIntVector(0, 4, 0));
	TestEqual(TEXT("Door wall: faces north"), static_cast<int32>(Tool->GetCandidate().Rotation), 1);
	TestTrue(TEXT("Door wall: placed"), Tool->PrimaryAction());
	TestEqual(TEXT("Three pieces"), CountPlaced(), 3);
	const FAAPiece* Door = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; });

	// E opens and closes the door under the crosshair. The doorway is the second metre of the wall,
	// just left of straight ahead.
	if (TestNotNull(TEXT("Door piece"), Door))
	{
		const int32 DoorId = Door->Id;
		FVector Start;
		FVector Direction;
		Controller->SetControlRotation(FRotator(-10.0, 100.0, 0.0));
		Player->GetAim(Start, Direction);
		TestTrue(TEXT("E on the door toggles it"), Tool->Interact(Start, Direction));
		TestTrue(TEXT("The door is open"), Build->FindPiece(DoorId)->bDoorOpen);
		TestTrue(TEXT("E again toggles it"), Tool->Interact(Start, Direction));
		TestFalse(TEXT("The door is closed"), Build->FindPiece(DoorId)->bDoorOpen);
		// E on a plain wall does nothing.
		Controller->SetControlRotation(FRotator(0.0, 0.0, 0.0));
		Player->GetAim(Start, Direction);
		TestFalse(TEXT("E on a plain wall does nothing"), Tool->Interact(Start, Direction));
	}

	// Slot 7, looking at the east wall: it is marked in red, and left mouse removes it.
	Tool->SelectSlot(UAABuildToolComponent::RemoveSlot);
	Controller->SetControlRotation(FRotator(0.0, 0.0, 0.0));
	World.Tick(2);
	if (TestTrue(TEXT("East wall piece"), EastWallId != 0))
	{
		TestEqual(TEXT("Remove: points at the east wall"), Tool->GetRemoveTargetId(), EastWallId);
	}
	TestTrue(TEXT("Remove: the target is marked"), Tool->GetVisibleGhostParts() >= 1);
	TestFalse(TEXT("Remove: the mark is red"), Tool->IsGhostGreen());
	TestTrue(TEXT("Remove: left mouse removes it"), Tool->PrimaryAction());
	TestEqual(TEXT("Two pieces left"), CountPlaced(), 2);
	TestEqual(TEXT("No plain wall left"), Build->CountPieces(EAAPieceType::Wall), 0);

	// Selecting the current slot again puts the tool away and hides the ghost.
	Tool->SelectSlot(UAABuildToolComponent::RemoveSlot);
	World.Tick(2);
	TestEqual(TEXT("Put away"), Tool->GetSlot(), 0);
	TestEqual(TEXT("No ghost"), Tool->GetVisibleGhostParts(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABuildGivesWayTest, "AboveAmbient.Build.AWallGivesWayToAnotherKind", AATests::Flags)
bool FAABuildGivesWayTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAASaveSubsystem* Saves = World->GetSubsystem<UAASaveSubsystem>();
	if (!TestTrue(TEXT("Subsystems"), Build && Saves))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);
	TArray<FString> Changes;
	Build->OnPieceChanged.AddLambda([&Changes](const FAAPiece& Piece, EAAPieceChange Change)
	{
		Changes.Add(FString::Printf(TEXT("%s %d"), Change == EAAPieceChange::Added ? TEXT("added") : Change == EAAPieceChange::Removed ? TEXT("removed") : TEXT("turned"), Piece.Id));
	});

	const EAAPieceType Walls[] = { EAAPieceType::Wall, EAAPieceType::DoorWall, EAAPieceType::BrickWall, EAAPieceType::WallVent };
	const EAAPieceType Roofs[] = { EAAPieceType::Roof, EAAPieceType::RoofVent };
	int32 Swaps = 0;
	auto TryAll = [&](TConstArrayView<EAAPieceType> Types, const FIntVector& Origin, const FString& Refused)
	{
		for (const EAAPieceType Old : Types)
		{
			for (const EAAPieceType New : Types)
			{
				for (uint8 Turn = 0; Turn < 4; ++Turn)
				{
					const FString What = FString::Printf(TEXT("%s turned %d for %s: "), AABuild::TypeId(New), Turn, AABuild::TypeId(Old));
					Build->RemoveAllPieces();
					const int32 OldId = Build->PlacePiece(FAAPiece(Old, Origin, 0));
					Build->SetDoorOpen(OldId, true);
					const FAAPiece Piece(New, Origin, Turn);
					const bool bWall = AABuild::IsWall(New);
					const bool bAcross = bWall && (Turn & 1) != 0;  // another wall altogether: it meets the old one at its foot's end
					const FAAPiece* Replaced = Build->FindReplaced(Piece);
					Changes.Reset();
					FString Why;
					const int32 Id = Build->PlacePiece(Piece, &Why);
					if (Old == New && !bAcross)
					{
						TestTrue(What + TEXT("the same kind is there already"), Id == 0 && Replaced == nullptr && Why == Refused && Changes.IsEmpty() && Build->FindPiece(OldId) != nullptr);
						continue;
					}
					if (bAcross)
					{
						TestTrue(What + TEXT("stands beside it"), Id != 0 && Replaced == nullptr && Build->GetPieces().Num() == 2);
						continue;
					}
					++Swaps;
					const FAAPiece* Placed = Build->FindPiece(Id);
					TestTrue(What + TEXT("it stands there alone, and shut"), Placed && Placed->Type == New && Placed->Origin == Origin && !Placed->bDoorOpen && Build->GetPieces().Num() == 1 && Id != OldId);
					TestTrue(What + TEXT("in one move"), Changes == TArray<FString>({ FString::Printf(TEXT("removed %d"), OldId), FString::Printf(TEXT("added %d"), Id) }));
					// A save holds the new one and nothing of the old.
					FString Error;
					TestTrue(What + TEXT("saved and loaded ") + Error, Saves->LoadFromString(Saves->SaveToString(), Error) && Build->GetPieces().Num() == 1 && Build->GetPieces()[0].Type == New);
				}
			}
		}
	};
	TryAll(Walls, FIntVector(3, -2, 0), TEXT("A wall is already there"));
	TryAll(Roofs, FIntVector(3, -2, 4), TEXT("A roof is already there"));
	TestEqual(TEXT("Every pair, looking both ways"), Swaps, 4 * 3 * 2 + 2 * 4);

	// Only what lies on exactly the same faces gives way, and nothing gives way to a piece that something else stops.
	Build->RemoveAllPieces();
	const int32 Wall = Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(0, 0, 0), 0));
	Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(8, 0, 0), 0));
	Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(8, 4, 0), 0));
	for (const FIntVector& Off : { FIntVector(0, 1, 0), FIntVector(0, -3, 0), FIntVector(0, 0, 1), FIntVector(8, 2, 0) })
	{
		FString Why;
		TestTrue(FString::Printf(TEXT("%s over a part of a wall"), *Off.ToString()), Build->PlacePiece(FAAPiece(EAAPieceType::BrickWall, Off, 0), &Why) == 0 && Why == TEXT("A wall is already there"));
	}
	TestTrue(TEXT("A door for a roof, a roof for a wall, a press for a wall: no"), Build->FindReplaced(FAAPiece(EAAPieceType::Roof, FIntVector(0, 0, 0))) == nullptr
		&& Build->FindReplaced(FAAPiece(EAAPieceType::Press, FIntVector(0, 0, 0))) == nullptr && Build->FindReplaced(FAAPiece(EAAPieceType::Count, FIntVector(0, 0, 0))) == nullptr);
	TestTrue(TEXT("The wall still stands"), Build->FindPiece(Wall) != nullptr && Build->GetPieces().Num() == 3);

	// Two walls in one place are a damaged save, whatever their kinds.
	Build->RemoveAllPieces();
	Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(0, 0, 0), 0));
	Build->PlacePiece(FAAPiece(EAAPieceType::BrickWall, FIntVector(0, 4, 0), 0));
	const FString Good = Saves->SaveToString();
	FString Error;
	TSharedPtr<FJsonObject> Root;
	FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Good), Root);
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	const TSharedPtr<FJsonObject>* Section = nullptr;
	if (TestTrue(TEXT("The list of pieces"), Root.IsValid() && Root->TryGetObjectField(TEXT("pieces"), Section) && (*Section)->TryGetArrayField(TEXT("list"), List) && List->Num() == 2))
	{
		const TSharedPtr<FJsonObject> First = (*List)[0]->AsObject();
		const TSharedPtr<FJsonObject> Second = (*List)[1]->AsObject();
		for (const auto& Field : First->Values)
		{
			if (FString(Field.Key) != TEXT("id") && FString(Field.Key) != TEXT("type"))
			{
				Second->SetField(FString(Field.Key), Field.Value);
			}
		}
		FString Text;
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Text));
		TestTrue(TEXT("Two in one place don't load: ") + Error, !Saves->LoadFromString(Text, Error) && Error.Contains(TEXT("A wall is already there")));
		TestTrue(TEXT("Side by side they do"), Saves->LoadFromString(Good, Error) && Build->GetPieces().Num() == 2);
	}
	return true;
}

#endif
