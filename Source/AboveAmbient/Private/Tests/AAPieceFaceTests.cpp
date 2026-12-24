#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildTypes.h"
#include "AAHeatBridgeSubsystem.h"
#include "Math/RandomStream.h"

// Walls and roofs lie on cell faces and fill no cells (spec 004, B3).

namespace
{
	/** One face: the cell on its high side and the axis it is square to. */
	using FFace = TPair<FIntVector, int32>;

	TSet<FFace> FaceSet(const FAAFaceBox& Box)
	{
		TSet<FFace> Out;
		for (int32 Z = Box.Cells.Min.Z; Z < Box.Cells.Max.Z; ++Z)
		{
			for (int32 Y = Box.Cells.Min.Y; Y < Box.Cells.Max.Y; ++Y)
			{
				for (int32 X = Box.Cells.Min.X; X < Box.Cells.Max.X; ++X)
				{
					Out.Add(FFace(FIntVector(X, Y, Z), Box.Axis));
				}
			}
		}
		return Out;
	}

	FIntVector AxisUnit(int32 Axis)
	{
		return FIntVector(Axis == 0 ? 1 : 0, Axis == 1 ? 1 : 0, Axis == 2 ? 1 : 0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPieceFacesTest, "AboveAmbient.Build.FacesOfWallsAndRoofs", AATests::Flags)
bool FAAPieceFacesTest::RunTest(const FString& Parameters)
{
	// By hand: a wall with a door on the plane x = 5, from y = 7 on, on the ground.
	{
		const FAAPiece Door(EAAPieceType::DoorWall, FIntVector(5, 7, 0), 0);
		const FAAFaceBox Faces = AABuild::GetFaces(Door);
		TestEqual(TEXT("the plane is square to x"), static_cast<int32>(Faces.Axis), 0);
		TestEqual(TEXT("first cell on its high side"), Faces.Cells.Min, FIntVector(5, 7, 0));
		TestEqual(TEXT("one past the last"), Faces.Cells.Max, FIntVector(6, 11, 4));
		const TSet<FFace> Doorway = FaceSet(AABuild::GetOpeningFaces(Door));
		TestTrue(TEXT("the doorway is the second metre, 2 m high"), Doorway.Num() == 2 && Doorway.Contains(FFace(FIntVector(5, 8, 0), 0)) && Doorway.Contains(FFace(FIntVector(5, 8, 1), 0)));
	}
	// A roof with a vent: 4 x 4 faces square to z, two of them the vent.
	{
		const FAAPiece Roof(EAAPieceType::RoofVent, FIntVector(0, 0, 4));
		const TSet<FFace> Vent = FaceSet(AABuild::GetOpeningFaces(Roof));
		TestEqual(TEXT("a roof is square to z"), static_cast<int32>(AABuild::GetFaces(Roof).Axis), 2);
		TestTrue(TEXT("its vent: 2 x 1 m"), Vent.Num() == 2 && Vent.Contains(FFace(FIntVector(1, 1, 4), 2)) && Vent.Contains(FFace(FIntVector(2, 1, 4), 2)));
	}

	// Every type, turned all ways: the opening and the rest are all the faces, none of them twice.
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
		{
			const FAAPiece Piece(Type, FIntVector(-3, 11, 0), Rotation);
			const FString Name = FString::Printf(TEXT("%s turned %d"), AABuild::TypeId(Type), Rotation);
			const TSet<FFace> All = FaceSet(AABuild::GetFaces(Piece));
			TSet<FFace> Together = FaceSet(AABuild::GetOpeningFaces(Piece));
			int32 Count = Together.Num();
			TArray<FAAFaceBox> Closed;
			AABuild::GetClosedFaces(Piece, Closed);
			for (const FAAFaceBox& Strip : Closed)
			{
				TestFalse(Name + TEXT(": no empty strip"), Strip.IsEmpty());
				Count += Strip.Num();
				Together.Append(FaceSet(Strip));
			}
			TestTrue(Name + TEXT(": opening and closed faces are all its faces, each once"), Count == All.Num() && Together.Num() == All.Num() && All.Includes(Together));
			// The faces lie in the piece's flat box, and the plane of the box is their plane.
			if (All.Num() > 0)
			{
				const FAAGridBox Flat = AABuild::GetCells(Piece);
				const int32 Axis = AABuild::GetFaces(Piece).Axis;
				TestEqual(Name + TEXT(": flat across its plane"), Flat.Min[Axis], Flat.Max[Axis]);
				TestTrue(Name + TEXT(": the faces start and end where the box does"), AABuild::GetFaces(Piece).Cells.Min == Flat.Min && AABuild::GetFaces(Piece).Cells.Max == Flat.Max + AxisUnit(Axis));
			}
			// The hole drawn for it is where its faces are.
			FVector HoleMin;
			FVector HoleMax;
			const bool bHole = AABuild::GetOpeningHole(Piece, HoleMin, HoleMax);
			TestEqual(Name + TEXT(": a hole if it has a door or vent"), bHole, AABuild::HasOpening(Type));
			if (bHole)
			{
				const FAAFaceBox Opening = AABuild::GetOpeningFaces(Piece);
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					if (Axis == Opening.Axis)
					{
						TestTrue(Name + TEXT(": the hole goes through the plane"), HoleMin[Axis] <= Opening.Cells.Min[Axis] && HoleMax[Axis] >= Opening.Cells.Min[Axis] && HoleMax[Axis] > HoleMin[Axis]);
					}
					else
					{
						TestTrue(Name + TEXT(": the hole is as large as its faces"), HoleMin[Axis] == Opening.Cells.Min[Axis] && HoleMax[Axis] == Opening.Cells.Max[Axis]);
					}
				}
			}
		}
	}
	TestEqual(TEXT("the middle of a crusher turned a quarter"), AABuild::GetFootprintMiddle(FAAPiece(EAAPieceType::Crusher, FIntVector(10, 20, 0), 1)), FVector(11.5, 21.0, 0.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPiecePlacingRulesTest, "AboveAmbient.Build.PlacingRulesAgainstBruteForce", AATests::Flags)
bool FAAPiecePlacingRulesTest::RunTest(const FString& Parameters)
{
	// The rules once more, face by face and cell by cell, against GetRefusal for many random pieces in a small yard.
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);

	auto CellsOf = [](const FAAPiece& Piece)
	{
		TSet<FIntVector> Out;
		const FAAGridBox Box = AABuild::GetCells(Piece);
		for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
		{
			for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
			{
				for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
				{
					Out.Add(FIntVector(X, Y, Z));
				}
			}
		}
		return Out;
	};
	/** A face runs through a solid if the cells on both its sides belong to that solid. */
	auto FaceThrough = [](const TSet<FFace>& Faces, const TSet<FIntVector>& Cells)
	{
		for (const FFace& Face : Faces)
		{
			if (Cells.Contains(Face.Key) && Cells.Contains(Face.Key - AxisUnit(Face.Value)))
			{
				return true;
			}
		}
		return false;
	};
	/** A wall and a roof pass through each other if they share an edge of the grid that has faces of both on both sides. */
	auto CrossEachOther = [](const FAAPiece& Wall, const FAAPiece& Roof)
	{
		const TSet<FFace> WallFaces = FaceSet(AABuild::GetFaces(Wall));
		const TSet<FFace> RoofFaces = FaceSet(AABuild::GetFaces(Roof));
		for (const FFace& Face : RoofFaces)
		{
			for (int32 Axis = 0; Axis < 2; ++Axis)
			{
				// The edge between this roof cell and the one before it on Axis; the wall above and below it.
				const FIntVector Before = Face.Key - AxisUnit(Axis);
				if (RoofFaces.Contains(FFace(Before, 2)) && WallFaces.Contains(FFace(Face.Key, Axis)) && WallFaces.Contains(FFace(Face.Key - FIntVector(0, 0, 1), Axis)))
				{
					return true;
				}
			}
		}
		return false;
	};

	FRandomStream Random(4004);
	int32 Asked = 0;
	int32 Refused = 0;
	int32 GaveWay = 0;
	int32 Wrong = 0;
	for (int32 Round = 0; Round < 12; ++Round)
	{
		Build->RemoveAllPieces();
		for (int32 Try = 0; Try < 160; ++Try)
		{
			FAAPiece Piece;
			Piece.Type = static_cast<EAAPieceType>(Random.RandRange(0, static_cast<int32>(EAAPieceType::Count) - 1));
			Piece.Origin = FIntVector(Random.RandRange(-6, 6), Random.RandRange(-6, 6), Random.FRand() < 0.6f ? 0 : Random.RandRange(0, 5));
			Piece.Rotation = static_cast<uint8>(Random.RandRange(0, 3));

			const bool bOnFaces = AABuild::IsWall(Piece.Type) || AABuild::IsRoof(Piece.Type);
			bool bExpected = AABuild::IsWall(Piece.Type) || (AABuild::IsRoof(Piece.Type) ? Piece.Origin.Z >= 1 : Piece.Origin.Z == 0);
			const TSet<FFace> Faces = FaceSet(AABuild::GetFaces(Piece));
			const TSet<FIntVector> Cells = CellsOf(Piece);
			for (const FAAPiece& Other : Build->GetPieces())
			{
				const bool bOtherOnFaces = AABuild::IsWall(Other.Type) || AABuild::IsRoof(Other.Type);
				if (bOnFaces && bOtherOnFaces)
				{
					const TSet<FFace> OtherFaces = FaceSet(AABuild::GetFaces(Other));
					if (Piece.Type != Other.Type && Faces.Num() == OtherFaces.Num() && Faces.Includes(OtherFaces))
					{
						++GaveWay;
						continue;  // one of another kind in exactly the same place gives way
					}
					bExpected &= Faces.Intersect(FaceSet(AABuild::GetFaces(Other))).Num() == 0;
					if (AABuild::IsRoof(Piece.Type) != AABuild::IsRoof(Other.Type))
					{
						bExpected &= !CrossEachOther(AABuild::IsRoof(Piece.Type) ? Other : Piece, AABuild::IsRoof(Piece.Type) ? Piece : Other);
					}
				}
				else if (bOnFaces)
				{
					bExpected &= !FaceThrough(Faces, CellsOf(Other));
				}
				else if (bOtherOnFaces)
				{
					bExpected &= !FaceThrough(FaceSet(AABuild::GetFaces(Other)), Cells);
				}
				else
				{
					bExpected &= Cells.Intersect(CellsOf(Other)).Num() == 0;
				}
			}
			++Asked;
			const FText Refusal = Build->GetRefusal(Piece);
			FString Reason;
			const bool bFits = Build->CanPlace(Piece, &Reason);
			Refused += bFits ? 0 : 1;
			if (bFits != bExpected || bFits != Refusal.IsEmpty() || Reason != Refusal.ToString())
			{
				++Wrong;
				if (Wrong <= 5)
				{
					AddError(FString::Printf(TEXT("round %d: %s at (%d, %d, %d) turned %d: expected %s, got '%s'"), Round, AABuild::TypeId(Piece.Type),
						Piece.Origin.X, Piece.Origin.Y, Piece.Origin.Z, Piece.Rotation, bExpected ? TEXT("a fit") : TEXT("a refusal"), *Refusal.ToString()));
				}
			}
			const int32 Id = Build->PlacePiece(Piece);
			if ((Id != 0) != bFits)
			{
				++Wrong;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d random pieces asked for, %d refused, %d in the place of another"), Asked, Refused, GaveWay));
	TestEqual(TEXT("answers that differ from the rules written out"), Wrong, 0);
	TestTrue(TEXT("both answers came often"), Refused > 200 && Asked - Refused > 200 && GaveWay > 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPiecePlacingOddCasesTest, "AboveAmbient.Build.PlacingOddCases", AATests::Flags)
bool FAAPiecePlacingOddCasesTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);
	auto Refusal = [Build](EAAPieceType Type, int32 X, int32 Y, int32 Z, uint8 Rotation = 0)
	{
		return Build->GetRefusal(FAAPiece(Type, FIntVector(X, Y, Z), Rotation)).ToString();
	};

	// Every type at absurd places is refused with a reason, and nothing overflows.
	const int32 Absurd[] = { MIN_int32, MIN_int32 + 1, -1000000, 1000000, MAX_int32 - 1, MAX_int32 };
	for (uint8 Index = 0; Index <= static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		for (const int32 Far : Absurd)
		{
			for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
			{
				TestTrue(TEXT("far out in x, y or z is refused"), !Refusal(Type, Far, 0, 0, Rotation).IsEmpty() && !Refusal(Type, 0, Far, 0, Rotation).IsEmpty() && !Refusal(Type, 0, 0, Far, Rotation).IsEmpty());
			}
		}
	}
	TestEqual(TEXT("no such type"), Refusal(EAAPieceType::Count, 0, 0, 0), FString(TEXT("Unknown piece")));

	// A wall parts two cells: on the outermost faces of the area there is nothing beyond.
	TestEqual(TEXT("a wall on the edge of the area"), Refusal(EAAPieceType::Wall, 64, 0, 0, 0), FString(TEXT("Outside the building area")));
	TestEqual(TEXT("a wall one metre inside the edge"), Refusal(EAAPieceType::Wall, 63, 0, 0, 0), FString());
	TestEqual(TEXT("the other edge"), Refusal(EAAPieceType::Wall, -64, 0, 0, 2), FString(TEXT("Outside the building area")));
	TestEqual(TEXT("one metre inside that"), Refusal(EAAPieceType::Wall, -63, 0, 0, 2), FString());
	TestEqual(TEXT("the highest wall"), Refusal(EAAPieceType::Wall, 0, 0, 26), FString());
	TestEqual(TEXT("one higher"), Refusal(EAAPieceType::Wall, 0, 0, 27), FString(TEXT("Outside the building area")));
	TestEqual(TEXT("the highest roof"), Refusal(EAAPieceType::Roof, 0, 0, 29), FString());
	TestEqual(TEXT("one higher"), Refusal(EAAPieceType::Roof, 0, 0, 30), FString(TEXT("Outside the building area")));
	TestEqual(TEXT("a roof on the ground"), Refusal(EAAPieceType::Roof, 0, 0, 0), FString(TEXT("Too low for a roof")));

	// How high things stand: on a floor only if all of their footprint is on one.
	const FAAPiece OnBoth(EAAPieceType::Kiln, FIntVector(3, 0, 0));
	TestEqual(TEXT("on bare ground"), Build->GetStandingHeight(OnBoth), 0.0);
	TestTrue(TEXT("first foundation"), Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(0, 0, 0))) != 0);
	TestEqual(TEXT("half on a foundation: at the ground's height, so that nothing hangs"), Build->GetStandingHeight(OnBoth), 0.0);
	TestTrue(TEXT("second foundation"), Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(4, 0, 0))) != 0);
	TestEqual(TEXT("across two foundations: on their top"), Build->GetStandingHeight(OnBoth), AABuild::FoundationLip);
	TestEqual(TEXT("a machine may stand half on a foundation"), Refusal(EAAPieceType::Kiln, -1, 1, 0), FString());

	// A foundation may be laid under what already stands there.
	TestTrue(TEXT("a crusher on bare ground"), Build->PlacePiece(FAAPiece(EAAPieceType::Crusher, FIntVector(20, 20, 0), 1)) != 0);
	TestEqual(TEXT("a foundation under it"), Refusal(EAAPieceType::Foundation, 20, 20, 0), FString());

	// Taken away and put back: the same faces are free again.
	const int32 Wall = Build->PlacePiece(FAAPiece(EAAPieceType::BrickWall, FIntVector(4, 0, 0), 0));
	TestTrue(TEXT("a brick wall"), Wall != 0);
	TestEqual(TEXT("a timber wall on its faces"), Refusal(EAAPieceType::Wall, 4, 2, 0, 2), FString(TEXT("A wall is already there")));
	TestEqual(TEXT("a kiln through it"), Refusal(EAAPieceType::Kiln, 3, 0, 0), FString(TEXT("In the way: Brick wall")));
	Build->RemovePiece(Wall);
	TestEqual(TEXT("without it the kiln fits"), Refusal(EAAPieceType::Kiln, 3, 0, 0), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWallAlongMachineTest, "AboveAmbient.Build.WallAlongAMachineInTheSim", AATests::Flags)
bool FAAWallAlongMachineTest::RunTest(const FString& Parameters)
{
	// A machine stands in cells, a wall on the faces between them: a machine right behind a wall keeps its
	// cells, whichever came first, and each leaves the other whole when it goes.
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build) || !TestNotNull(TEXT("Heat bridge"), Heat) || !TestTrue(TEXT("Ready"), Heat->IsReady()))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);
	const FString None;
	const FString Timber(TEXT("timber_plank"));
	const FIntVector MachineCell(3, 1, 0);

	for (int32 Order = 0; Order < 2; ++Order)
	{
		Build->RemoveAllPieces();
		const FAAPiece WallPiece(EAAPieceType::Wall, FIntVector(4, 0, 0), 0);  // the plane x = 4
		const FAAPiece MachinePiece(EAAPieceType::Bloomery, FIntVector(2, 1, 0));
		int32 Machine = Order == 0 ? Build->PlacePiece(MachinePiece) : 0;
		const int32 Wall = Build->PlacePiece(WallPiece);
		if (Order == 1)
		{
			Machine = Build->PlacePiece(MachinePiece);
		}
		const FString Name = Order == 0 ? TEXT("machine first: ") : TEXT("wall first: ");
		TestTrue(Name + TEXT("both placed"), Machine != 0 && Wall != 0);
		TestTrue(Name + TEXT("the machine has its cells"), Heat->IsMachineCell(MachineCell));
		TestTrue(Name + TEXT("up to its top"), Heat->IsMachineCell(FIntVector(3, 2, 2)));
		TestTrue(Name + TEXT("above it is air"), Heat->IsAirCell(FIntVector(3, 1, 3)));
		TestEqual(Name + TEXT("the wall is behind it"), Heat->GetWallTypeName(FIntVector(4, 1, 0), 0), Timber);
		TestEqual(Name + TEXT("and beside it"), Heat->GetWallTypeName(FIntVector(4, 0, 0), 0), Timber);
		if (Order == 0)
		{
			Build->RemovePiece(Machine);
			TestEqual(Name + TEXT("without the machine the wall is whole"), Heat->GetWallTypeName(FIntVector(4, 1, 0), 0), Timber);
			TestTrue(Name + TEXT("and the machine's cells are air"), Heat->IsAirCell(MachineCell) && Heat->IsAirCell(FIntVector(2, 1, 0)));
		}
		else
		{
			Build->RemovePiece(Wall);
			TestTrue(Name + TEXT("without the wall the machine is whole"), Heat->IsMachineCell(MachineCell));
			TestEqual(Name + TEXT("and the wall is gone"), Heat->GetWallTypeName(FIntVector(4, 1, 0), 0), None);
		}
	}

	// A warm machine stays warm when a wall goes up along it.
	Build->RemoveAllPieces();
	const int32 Bloomery = Build->PlacePiece(FAAPiece(EAAPieceType::Bloomery, FIntVector(2, 1, 0)));
	TestTrue(TEXT("a bloomery, heated as a test heats it"), Bloomery != 0 && Heat->SetSteadyHeat(Bloomery, 18000.0));
	Heat->AdvanceSim(60.0, false, 600, 60.0);
	const double Before = Heat->GetCellCelsius(MachineCell);
	TestTrue(TEXT("a wall along it"), Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(4, 0, 0), 0)) != 0);
	TestEqual(TEXT("its temperature"), Heat->GetCellCelsius(MachineCell), Before, 1.0e-3);
	TestTrue(FString::Printf(TEXT("which is well above the outdoors (%.1f C)"), Before), Before > Heat->GetAmbientCelsius() + 10.0);

	// The vents: a roof with one is a roof, a wall with one a wall, and their holes open and shut.
	Build->RemoveAllPieces();
	const int32 Roof = Build->PlacePiece(FAAPiece(EAAPieceType::RoofVent, FIntVector(0, 0, 4)));
	const int32 Vented = Build->PlacePiece(FAAPiece(EAAPieceType::WallVent, FIntVector(0, 0, 0), 2));
	TestTrue(TEXT("both vents placed"), Roof != 0 && Vented != 0);
	int32 RoofFaces = 0;
	int32 WallFaces = 0;
	for (int32 Index = 0; Index < 16; ++Index)
	{
		RoofFaces += Heat->GetWallTypeName(FIntVector(Index % 4, Index / 4, 4), 2) == Timber ? 1 : 0;
		WallFaces += Heat->GetWallTypeName(FIntVector(0, Index % 4, Index / 4), 0) == Timber ? 1 : 0;
	}
	TestTrue(TEXT("each closes its sixteen faces, the hole's included"), RoofFaces == 16 && WallFaces == 16);
	bool bRoofOpen = true;
	bool bWallOpen = true;
	TestTrue(TEXT("shut at first"), Heat->GetOpeningState(Roof, bRoofOpen) && Heat->GetOpeningState(Vented, bWallOpen) && !bRoofOpen && !bWallOpen);
	Build->SetDoorOpen(Roof, true);
	TestTrue(TEXT("the roof vent opens, the other stays shut"), Heat->GetOpeningState(Roof, bRoofOpen) && Heat->GetOpeningState(Vented, bWallOpen) && bRoofOpen && !bWallOpen);
	Build->SetDoorOpen(Vented, true);
	TestTrue(TEXT("then the wall vent"), Heat->GetOpeningState(Vented, bWallOpen) && bWallOpen);
	Heat->AdvanceSim(1.0, false, 10, 10.0);
	Build->RemovePiece(Roof);
	TestFalse(TEXT("the open roof is gone, with its vent"), Heat->GetOpeningState(Roof, bRoofOpen));
	TestTrue(TEXT("and with all its faces"), Heat->GetWallTypeName(FIntVector(1, 1, 4), 2) == None && Heat->GetWallTypeName(FIntVector(3, 1, 4), 2) == None);
	Build->SetDoorOpen(Vented, false);
	TestTrue(TEXT("the wall vent shuts again"), Heat->GetOpeningState(Vented, bWallOpen) && !bWallOpen);
	return true;
}

#endif
