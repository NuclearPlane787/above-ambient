#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildTypes.h"
#include "AAMachineRenderer.h"
#include "AAPieceRenderer.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"

// How placed pieces look and what they stop, open and shut, turned every way (spec 004, B3).

namespace
{
	constexpr EAAPieceType WithOpening[] = { EAAPieceType::DoorWall, EAAPieceType::WallVent, EAAPieceType::RoofVent };

	/** A box of a wall in its own terms: along the wall, out towards the side it faces, up. */
	FBox InWallSpace(const FAAPiece& Wall, const FAAPiecePart& Part)
	{
		const FVector Along(AABuild::WallAlong(Wall.Rotation));
		const FVector Out(AABuild::WallNormal(Wall.Rotation));
		FBox Box(ForceInit);
		for (const FVector& Corner : { Part.Min, Part.Max })
		{
			const FVector Local = Corner - FVector(Wall.Origin);
			Box += FVector(Local | Along, Local | Out, Local.Z);
		}
		return Box;
	}

	/** The share of a piece's hole that one can see straight through. */
	double FreeShareOfHole(const FAAPiece& Piece)
	{
		FVector HoleMin;
		FVector HoleMax;
		if (!AABuild::GetOpeningHole(Piece, HoleMin, HoleMax))
		{
			return 0.0;
		}
		TArray<FAAPiecePart> Parts;
		TArray<FAAPiecePart> Trim;
		AABuild::GetParts(Piece, Parts);
		AABuild::GetTrim(Piece, Trim);
		Parts.Append(Trim);
		const int32 Through = AABuild::GetOpeningFaces(Piece).Axis;
		const int32 U = Through == 0 ? 1 : 0;
		const int32 V = Through == 2 ? 1 : 2;
		constexpr int32 Samples = 100;
		int32 Free = 0;
		for (int32 I = 0; I < Samples; ++I)
		{
			for (int32 J = 0; J < Samples; ++J)
			{
				const double A = FMath::Lerp(HoleMin[U], HoleMax[U], (I + 0.5) / Samples);
				const double B = FMath::Lerp(HoleMin[V], HoleMax[V], (J + 0.5) / Samples);
				Free += Parts.ContainsByPredicate([A, B, U, V](const FAAPiecePart& Part) { return A >= Part.Min[U] && A <= Part.Max[U] && B >= Part.Min[V] && B <= Part.Max[V]; }) ? 0 : 1;
			}
		}
		return static_cast<double>(Free) / (Samples * Samples);
	}

	AAAPieceRenderer* FindRenderer(UWorld* World)
	{
		for (TActorIterator<AAAPieceRenderer> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	/** Everything a renderer draws and stops, one line per instance, sorted. */
	TArray<FString> DrawnLines(const AAAPieceRenderer* Renderer)
	{
		TArray<FString> Lines;
		TInlineComponentArray<UInstancedStaticMeshComponent*> Components(Renderer);
		for (const UInstancedStaticMeshComponent* Component : Components)
		{
			FLinearColor Color(ForceInit);
			const UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0));
			if (Material)
			{
				Material->GetVectorParameterValue(TEXT("Color"), Color);
			}
			for (int32 Index = 0; Index < Component->GetInstanceCount(); ++Index)
			{
				FTransform Transform;
				Component->GetInstanceTransform(Index, Transform, true);
				const FVector P = Transform.GetLocation();
				const FVector S = Transform.GetScale3D();
				const FVector X = Transform.GetRotation().GetAxisX();
				const FVector Y = Transform.GetRotation().GetAxisY();
				Lines.Add(FString::Printf(TEXT("%s %s %d%d at %.1f %.1f %.1f size %.2f %.2f %.2f x %.0f %.0f %.0f y %.0f %.0f %.0f"), *GetNameSafe(Component->GetStaticMesh()), *Color.ToString(),
					Component->IsVisible() ? 1 : 0, Component->IsCollisionEnabled() ? 1 : 0, P.X + 0.01, P.Y + 0.01, P.Z + 0.01, S.X, S.Y, S.Z,
					FMath::Abs(X.X), FMath::Abs(X.Y), FMath::Abs(X.Z), FMath::Abs(Y.X), FMath::Abs(Y.Y), FMath::Abs(Y.Z)));
			}
		}
		Lines.Sort();
		return Lines;
	}

	/** Whether a person (the player's capsule) can go in a straight line from one place to the other; feet in grid metres. */
	bool CanPass(UWorld* World, const FVector& FromFeet, const FVector& ToFeet)
	{
		const FVector ToMiddle(0.0, 0.0, 91.0);
		FHitResult Hit;
		return !World->SweepSingleByChannel(Hit, AABuild::GridToWorld(FromFeet) + ToMiddle, AABuild::GridToWorld(ToFeet) + ToMiddle, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(35.0f, 90.0f));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPieceOpeningShapesTest, "AboveAmbient.Build.DoorsAndVentsInEveryTurn", AATests::Flags)
bool FAAPieceOpeningShapesTest::RunTest(const FString& Parameters)
{
	TArray<FAAPiecePart> Parts;
	TArray<FAAPiecePart> Trim;
	for (const EAAPieceType Type : WithOpening)
	{
		for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
		{
			FAAPiece Shut(Type, FIntVector(-3, 11, AABuild::IsRoof(Type) ? 4 : 0), Rotation);
			FAAPiece Open = Shut;
			Open.bDoorOpen = true;
			const FString Name = FString::Printf(TEXT("%s turned %d"), AABuild::TypeId(Type), Rotation);

			// Plain to see: next to nothing of the hole is free when it is shut, most of it when it is open.
			const double FreeShut = FreeShareOfHole(Shut);
			const double FreeOpen = FreeShareOfHole(Open);
			TestTrue(FString::Printf(TEXT("%s: shut (%.0f %% free)"), *Name, FreeShut * 100.0), FreeShut < 0.10);
			TestTrue(FString::Printf(TEXT("%s: open (%.0f %% free)"), *Name, FreeOpen * 100.0), FreeOpen > 0.75);

			// Something moves, about a line that it lies on, and what GetParts gives for the open piece is where the turn ends.
			AABuild::GetParts(Shut, Parts);
			TArray<FAAPiecePart> OpenParts;
			AABuild::GetParts(Open, OpenParts);
			int32 Moving = 0;
			TestEqual(Name + TEXT(": as many parts open as shut"), OpenParts.Num(), Parts.Num());
			for (int32 Index = 0; Index < FMath::Min(Parts.Num(), OpenParts.Num()); ++Index)
			{
				const FAAPiecePart& Part = Parts[Index];
				if (!Part.Moves())
				{
					TestTrue(Name + TEXT(": the rest stands still"), Part.Min == OpenParts[Index].Min && Part.Max == OpenParts[Index].Max);
					continue;
				}
				++Moving;
				TestTrue(Name + TEXT(": shut is no turn at all"), AABuild::SwingOf(Part, 0.0).Equals(FTransform::Identity, 1.0e-9));
				FBox Turned(ForceInit);
				const FTransform Swing = AABuild::SwingOf(Part, 1.0);
				Turned += Swing.TransformPosition(Part.Min);
				Turned += Swing.TransformPosition(Part.Max);
				TestTrue(Name + TEXT(": the turn ends where the open part is"), Turned.Min.Equals(OpenParts[Index].Min, 1.0e-6) && Turned.Max.Equals(OpenParts[Index].Max, 1.0e-6));
				TestFalse(Name + TEXT(": it isn't where it was"), Turned.Min.Equals(Part.Min, 0.01) && Turned.Max.Equals(Part.Max, 0.01));
			}
			TestTrue(Name + TEXT(": something moves"), Moving > 0);

			// It never takes room from inside: on its way a wall's door or vent keeps to the wall and to the metre before it
			// on the outside. At its end nobody finds it in his way: a door lies flat against the wall beside the doorway.
			if (AABuild::IsWall(Type))
			{
				AABuild::GetTrim(Shut, Trim);
				TArray<FAAPiecePart> All = Parts;
				All.Append(Trim);
				const double Hole0 = Type == EAAPieceType::DoorWall ? AABuild::DoorOffset : AABuild::WallVentOffset;
				for (const FAAPiecePart& Part : All)
				{
					if (!Part.Moves())
					{
						continue;
					}
					for (int32 Step = 0; Step <= 8; ++Step)
					{
						const FTransform Swing = AABuild::SwingOf(Part, Step / 8.0);
						for (int32 Corner = 0; Corner < 8; ++Corner)
						{
							FAAPiecePart Point;
							Point.Min = Point.Max = Swing.TransformPosition(FVector((Corner & 1) ? Part.Max.X : Part.Min.X, (Corner & 2) ? Part.Max.Y : Part.Min.Y, (Corner & 4) ? Part.Max.Z : Part.Min.Z));
							const FVector At = InWallSpace(Shut, Point).Min;
							const double Hole1 = Type == EAAPieceType::DoorWall ? AABuild::WallWidth - 0.9 : Hole0 + 1.1;
							if (At.X < Hole0 - 0.1 || At.X > Hole1 || At.Y < -0.12 || At.Y > 1.12)
							{
								AddError(FString::Printf(TEXT("%s: open by %d/8 a corner is at %.2f along, %.2f out"), *Name, Step, At.X, At.Y));
							}
							if (Step == 8 && Type == EAAPieceType::DoorWall && (At.X < Hole0 + 0.95 || At.Y < 0.0 || At.Y > 0.25))
							{
								AddError(FString::Printf(TEXT("%s: open a corner is at %.2f along, %.2f out, in somebody's way"), *Name, At.X, At.Y));
							}
						}
					}
				}
			}
		}
	}

	// Seen from its outside, a wall is the same whichever side it faces: door and vent in the same place along it.
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		for (int32 Case = 0; AABuild::IsWall(Type) && Case < 8; ++Case)
		{
			FAAPiece First(Type, FIntVector(0, 0, 0), 0);
			FAAPiece Other(Type, FIntVector(7, -9, 0), static_cast<uint8>(Case & 3));
			First.bDoorOpen = Other.bDoorOpen = Case >= 4;
			for (const bool bTrim : { false, true })
			{
				TArray<FAAPiecePart> A;
				TArray<FAAPiecePart> B;
				bTrim ? AABuild::GetTrim(First, A) : AABuild::GetParts(First, A);
				bTrim ? AABuild::GetTrim(Other, B) : AABuild::GetParts(Other, B);
				bool bSame = A.Num() == B.Num();
				for (int32 Part = 0; bSame && Part < A.Num(); ++Part)
				{
					const FBox BoxA = InWallSpace(First, A[Part]);
					const FBox BoxB = InWallSpace(Other, B[Part]);
					bSame = A[Part].Look == B[Part].Look && BoxA.Min.Equals(BoxB.Min, 1.0e-6) && BoxA.Max.Equals(BoxB.Max, 1.0e-6);
				}
				TestTrue(FString::Printf(TEXT("%s facing %d is like the one facing +X"), AABuild::TypeId(Type), Case & 3), bSame);
			}
		}
	}

	// What stands on a footprint turns with it: every box stays over the turned cells, and the front goes round by quarter turns.
	const FVector Fronts[] = { FVector(0, 1, 0), FVector(-1, 0, 0), FVector(0, -1, 0), FVector(1, 0, 0) };
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		if (AABuild::MachineCells(Type) == FIntVector::ZeroValue)
		{
			continue;
		}
		for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
		{
			const FAAPiece Piece(Type, FIntVector(-5, 6, 0), Rotation);
			const FString Name = FString::Printf(TEXT("%s turned %d"), AABuild::TypeId(Type), Rotation);
			const FAAGridBox Cells = AABuild::GetCells(Piece);
			AABuild::GetParts(Piece, Parts);
			AABuild::GetTrim(Piece, Trim);
			TestTrue(Name + TEXT(": has a shape"), Parts.Num() > 0);
			Parts.Append(Trim);
			for (const FAAPiecePart& Part : Parts)
			{
				TestTrue(Name + TEXT(": over its cells"), Part.Min.X >= Cells.Min.X - 1.0e-6 && Part.Max.X <= Cells.Max.X + 1.0e-6 && Part.Min.Y >= Cells.Min.Y - 1.0e-6 && Part.Max.Y <= Cells.Max.Y + 1.0e-6 && Part.Min.Z >= 0.0);
			}
			const FIntVector Size = AABuild::MachineCells(Type);
			const FVector Middle = AABuild::FromUnturned(Piece, FVector(Size.X * 0.5, Size.Y * 0.5, 0.0));
			TestTrue(Name + TEXT(": the middle stays the middle"), Middle.Equals(AABuild::GetFootprintMiddle(Piece), 1.0e-9));
			const FVector Front = AABuild::FromUnturned(Piece, FVector(Size.X * 0.5, Size.Y, 0.0)) - Middle;
			TestTrue(Name + TEXT(": the front looks where it should"), Front.GetSafeNormal().Equals(Fronts[Rotation], 1.0e-9));
			if (Type == EAAPieceType::Board)
			{
				for (const FAAPiecePart& Part : Trim)
				{
					if (Part.Look == EAAPartLook::Paper || Part.Look == EAAPartLook::Ink)
					{
						// The papers are on the front of the panel (0.26 m from the back of its cell), what is written on them before those.
						TestTrue(Name + TEXT(": the papers look to its front"), (((Part.Min + Part.Max) * 0.5 - Middle) | Fronts[Rotation]) > (Part.Look == EAAPartLook::Ink ? -0.232 : -0.24));
					}
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPieceWaysThroughTest, "AboveAmbient.Build.OnlyAnOpenDoorLetsOneThrough", AATests::Flags)
bool FAAPieceWaysThroughTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}
	// One of each kind of wall for each side it can face, all in the open, well apart.
	TArray<int32> Walls;
	for (int32 Index = 0; Index < static_cast<int32>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		for (uint8 Rotation = 0; AABuild::IsWall(Type) && Rotation < 4; ++Rotation)
		{
			const int32 Row = Walls.Num() / 4;
			Walls.Add(Build->PlacePiece(FAAPiece(Type, FIntVector(-22 + 10 * Rotation, -20 + 10 * Row, 0), Rotation)));
		}
	}
	const int32 RoofId = Build->PlacePiece(FAAPiece(EAAPieceType::RoofVent, FIntVector(20, 20, 4)));
	TestTrue(TEXT("all placed"), Walls.Num() == 16 && !Walls.Contains(0) && RoofId != 0);

	for (const bool bOpen : { false, true, false })
	{
		for (const int32 Id : Walls)
		{
			Build->SetDoorOpen(Id, bOpen);
			const FAAPiece Wall = *Build->FindPiece(Id);
			const FVector Along(AABuild::WallAlong(Wall.Rotation));
			const FVector Out(AABuild::WallNormal(Wall.Rotation));
			for (int32 Metre = 0; Metre < AABuild::WallWidth; ++Metre)
			{
				// Through the middle of each metre of the wall, from inside to outside and back.
				const FVector Middle = FVector(Wall.Origin) + Along * (Metre + 0.5);
				const bool bWayThrough = bOpen && Wall.Type == EAAPieceType::DoorWall && Metre == AABuild::DoorOffset;
				const FString Name = FString::Printf(TEXT("%s facing %d, %s, metre %d"), AABuild::TypeId(Wall.Type), Wall.Rotation, bOpen ? TEXT("open") : TEXT("shut"), Metre);
				TestEqual(Name + TEXT(": outwards"), CanPass(World.Get(), Middle - Out * 1.5, Middle + Out * 1.5), bWayThrough);
				TestEqual(Name + TEXT(": inwards"), CanPass(World.Get(), Middle + Out * 1.5, Middle - Out * 1.5), bWayThrough);
			}
		}
		// Along the outside of a wall one goes past its door, open or shut, as near as one can.
		for (const int32 Id : Walls)
		{
			const FAAPiece Wall = *Build->FindPiece(Id);
			const FVector Along(AABuild::WallAlong(Wall.Rotation));
			const FVector Before = FVector(Wall.Origin) + FVector(AABuild::WallNormal(Wall.Rotation)) * 0.47;
			TestTrue(FString::Printf(TEXT("%s facing %d, %s: past it along the wall"), AABuild::TypeId(Wall.Type), Wall.Rotation, bOpen ? TEXT("open") : TEXT("shut")),
				CanPass(World.Get(), Before - Along, Before + Along * 5.0) && CanPass(World.Get(), Before + Along * 5.0, Before - Along));
		}
		// Nobody falls through a roof's vent.
		Build->SetDoorOpen(RoofId, bOpen);
		TestFalse(TEXT("down through the vent of a roof"), CanPass(World.Get(), FVector(22.0, 21.5, 6.0), FVector(22.0, 21.5, 1.0)));
		TestFalse(TEXT("up through the vent of a roof"), CanPass(World.Get(), FVector(22.0, 21.5, 0.5), FVector(22.0, 21.5, 6.0)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPiecePointingTest, "AboveAmbient.Build.OneGetsWhatOnePointsAt", AATests::Flags)
bool FAAPiecePointingTest::RunTest(const FString& Parameters)
{
	// Pieces far from a ray are passed over by their cells: no shape may reach further past those than is taken for granted.
	TArray<FAAPiecePart> Parts;
	for (int32 Index = 0; Index < static_cast<int32>(EAAPieceType::Count) * 8; ++Index)
	{
		FAAPiece Piece(static_cast<EAAPieceType>(Index / 8), FIntVector(3, -5, 0), static_cast<uint8>(Index & 3));
		Piece.bDoorOpen = (Index & 4) != 0;
		const FAAGridBox Cells = AABuild::GetCells(Piece);
		AABuild::GetParts(Piece, Parts);
		double Reaches = 0.0;
		for (const FAAPiecePart& Part : Parts)
		{
			Reaches = FMath::Max3(Reaches, (FVector(Cells.Min) - Part.Min).GetMax(), (Part.Max - FVector(Cells.Max)).GetMax());
		}
		TestTrue(FString::Printf(TEXT("%s turned %d, %s, reaches %.2f m past its cells"), AABuild::TypeId(Piece.Type), Piece.Rotation, Piece.bDoorOpen ? TEXT("open") : TEXT("shut"), Reaches),
			Reaches <= AABuild::ShapeReach);
	}

	AATests::FTestWorld World(/*bWithFloor*/ false);  // only the shapes: no ground that hides something
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);
	constexpr double Reach = 1200.0;
	auto PointsAt = [Build](const FVector& Eye, const FVector& At)
	{
		return Build->PickForUse(AABuild::GridToWorld(Eye), At - Eye, Reach);
	};
	auto Sees = [Build](const FVector& Eye, const FVector& At)
	{
		return Build->PickPiece(AABuild::GridToWorld(Eye), At - Eye, Reach);
	};
	// The share of the way From..To after which it meets a box from outside, side by side; 2 if it doesn't. The engine's own
	// functions take a tenth of a unit too much for a hit, and a unit here is a metre.
	auto ShareTo = [](const FVector& Min, const FVector& Max, const FVector& From, const FVector& To)
	{
		double Share = 2.0;
		const FVector Way = To - From;
		for (int32 Side = 0; Side < 6; ++Side)
		{
			const int32 Axis = Side / 2;
			const int32 A = (Axis + 1) % 3;
			const int32 B = (Axis + 2) % 3;
			const double At = Way[Axis] != 0.0 ? (((Side & 1) ? Max : Min)[Axis] - From[Axis]) / Way[Axis] : -1.0;
			const FVector Place = From + Way * At;
			if (At >= 0.0 && At <= 1.0 && Place[A] >= Min[A] && Place[A] <= Max[A] && Place[B] >= Min[B] && Place[B] <= Max[B])
			{
				Share = FMath::Min(Share, At);
			}
		}
		return Share;
	};
	// Whether a way meets the shape of a piece. The shapes depend on whether the models are built.
	auto Meets = [Build, &Parts, &ShareTo](int32 Id, const FVector& From, const FVector& To)
	{
		AABuild::GetParts(*Build->FindPiece(Id), Parts);
		return Parts.ContainsByPredicate([&](const FAAPiecePart& Part) { return ShareTo(Part.Min, Part.Max, From, To) <= 1.0; });
	};

	// In the station, the board behind the store, from one side of the way in to the other: whichever one sees.
	Build->PlaceFieldStation(FIntVector(0, 0, 0));
	const FVector OnTheBoard(0.7, 3.77, 1.4);
	for (double X = 0.3; X < 3.0; X += 0.05)
	{
		const FVector Eye(X, 0.5, 1.65);
		const bool bStoreIsBefore = Meets(Build->GetStationStore(), Eye, OnTheBoard);
		TestEqual(FString::Printf(TEXT("from x = %.2f the %s"), X, bStoreIsBefore ? TEXT("store") : TEXT("board")), PointsAt(Eye, OnTheBoard), bStoreIsBefore ? Build->GetStationStore() : Build->GetStationBoard());
	}
	TestEqual(TEXT("between the posts of the board"), PointsAt(FVector(0.5, 2.5, 1.65), FVector(0.5, 3.85, 0.5)), Build->GetStationBoard());
	const FAAPiece* Behind = Build->FindPiece(Sees(FVector(0.5, 3.4, 1.65), FVector(0.5, 0.0, 1.65)));
	TestTrue(TEXT("with one's back to the board: the wall that is there"), Behind && AABuild::IsWall(Behind->Type));
	TestEqual(TEXT("which is nothing to use"), PointsAt(FVector(0.5, 3.4, 1.65), FVector(0.5, 0.0, 1.65)), 0);

	// Through the middle of a press, with a wall behind it and then a crusher before that wall.
	const int32 PressId = Build->PlacePiece(FAAPiece(EAAPieceType::Press, FIntVector(10, 10, 0)));
	const int32 WallId = Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(9, 16, 0), 1));
	const FVector BeforePress(10.55, 7.0, 1.15);
	TestEqual(TEXT("through the press"), PointsAt(BeforePress, BeforePress + FVector(0.0, 1.0, 0.0)), PressId);
	TestTrue(TEXT("A crusher behind it"), Build->PlacePiece(FAAPiece(EAAPieceType::Crusher, FIntVector(10, 12, 0))) != 0);
	TestEqual(TEXT("still the press"), PointsAt(BeforePress, BeforePress + FVector(0.0, 1.0, 0.0)), PressId);
	TestEqual(TEXT("the wall above it all"), Sees(FVector(10.55, 7.0, 3.5), FVector(10.55, 16.0, 3.5)), WallId);

	// Past the edge of a kiln, but through its cells: a bare wall behind it is not what one means, but a door is, and so is another machine.
	const FIntVector KilnAt(-12, 10, 0);
	const int32 KilnId = Build->PlacePiece(FAAPiece(EAAPieceType::Kiln, KilnAt));
	FVector BeforeKiln = FVector::ZeroVector;
	for (double Z = AABuild::DoorHeight - 0.05; Z > 1.0 && BeforeKiln.IsZero(); Z -= 0.05)
	{
		for (double X = 0.15; X < 2.9 && BeforeKiln.IsZero(); X += 0.1)
		{
			const FVector Eye(KilnAt.X + X, KilnAt.Y - 2.0, Z);
			if (!Meets(KilnId, Eye, Eye + FVector(0.0, 8.0, 0.0)))
			{
				BeforeKiln = Eye;
			}
		}
	}
	if (BeforeKiln.IsZero())
	{
		AddInfo(TEXT("The kiln fills its cells: nobody sees past its edge"));
	}
	else
	{
		const FVector PastKiln = BeforeKiln + FVector(0.0, 6.0, 0.0);
		// So that the door's hole is straight behind.
		const FIntVector WallAt(FMath::FloorToInt32(BeforeKiln.X) - AABuild::DoorOffset, KilnAt.Y + 4, 0);
		const int32 PlainId = Build->PlacePiece(FAAPiece(EAAPieceType::Wall, WallAt, 1));
		TestEqual(TEXT("past the kiln at a wall"), PointsAt(BeforeKiln, PastKiln), KilnId);
		Build->RemovePiece(PlainId);
		const int32 DoorId = Build->PlacePiece(FAAPiece(EAAPieceType::DoorWall, WallAt, 1));
		TestEqual(TEXT("past the kiln at a door"), PointsAt(BeforeKiln, PastKiln), DoorId);
		Build->SetDoorOpen(DoorId, true);
		TestEqual(TEXT("past the kiln through an open door"), PointsAt(BeforeKiln, PastKiln), DoorId);
		Build->RemovePiece(DoorId);
		const int32 CrusherId = Build->PlacePiece(FAAPiece(EAAPieceType::Crusher, FIntVector(FMath::FloorToInt32(BeforeKiln.X), KilnAt.Y + 4, 0)));
		TestEqual(TEXT("past the kiln at a crusher"), PointsAt(BeforeKiln - FVector(0.0, 0.0, 0.4), PastKiln - FVector(0.0, 0.0, 0.8)),
			Meets(KilnId, BeforeKiln - FVector(0.0, 0.0, 0.4), PastKiln - FVector(0.0, 0.0, 0.8)) ? KilnId : CrusherId);
	}

	// And among all kinds of pieces, from anywhere: what the nearest shape says, worked out here from every piece.
	Build->RemoveAllPieces();
	FRandomStream Random(4711);
	for (int32 Try = 0; Try < 400; ++Try)
	{
		FAAPiece Piece(static_cast<EAAPieceType>(Random.RandRange(0, static_cast<int32>(EAAPieceType::Count) - 1)), FIntVector(Random.RandRange(-14, 14), Random.RandRange(-14, 14), 0), static_cast<uint8>(Random.RandRange(0, 3)));
		Piece.Origin.Z = AABuild::IsRoof(Piece.Type) ? 4 : 0;
		Piece.bDoorOpen = Random.RandRange(0, 1) == 1;
		Build->PlacePiece(Piece);
	}
	int32 Things = 0;
	int32 ByCells = 0;
	int32 Nothing = 0;
	int32 ByHole = 0;
	int32 ByFrame = 0;
	for (int32 Ray = 0; Ray < 9000; ++Ray)
	{
		const FVector Eye(Random.FRandRange(-14.0, 14.0), Random.FRandRange(-14.0, 14.0), Random.FRandRange(0.3, 2.5));
		const FVector Along = FRotator(Random.FRandRange(-50.0, 40.0), Random.FRandRange(-180.0, 180.0), 0.0).Vector();
		const FVector End = Eye + Along * Reach / AABuild::CellCm;
		int32 Seen = 0;
		double Nearest = 1.0;
		bool bThing = false;
		int32 CellsId = 0;
		double CellsNearest = 1.0;
		int32 HoleId = 0;
		double HoleNearest = 1.0;
		int32 FrameId = 0;
		double FrameNearest = 1.0;
		bool bInside = false;
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			const bool bHasCells = AABuild::MachineCells(Piece.Type) != FIntVector::ZeroValue;
			AABuild::GetParts(Piece, Parts);
			FAAPiecePart More;
			if (AABuild::GetGap(Piece, More.Min, More.Max))
			{
				Parts.Add(More);
			}
			for (const FAAPiecePart& Part : Parts)
			{
				bInside |= FBox(Part.Min, Part.Max).IsInsideOrOn(Eye);
				const double Share = ShareTo(Part.Min, Part.Max, Eye, End);
				if (Share < Nearest)
				{
					Nearest = Share;
					Seen = Piece.Id;
					bThing = bHasCells || Part.Look == EAAPartLook::Door || (AABuild::HasOpening(Piece.Type) && Part.Look == EAAPartLook::Frame);
				}
			}
			if (AABuild::GetOpeningHole(Piece, More.Min, More.Max))
			{
				// 0.3 m around the hole, in the plane of the wall or roof.
				FBox Around(More.Min - FVector(0.3), More.Max + FVector(0.3));
				const uint8 Axis = AABuild::GetFaces(Piece).Axis;
				Around.Min[Axis] = More.Min[Axis];
				Around.Max[Axis] = More.Max[Axis];
				bInside |= Around.IsInsideOrOn(Eye);
				const double Share = ShareTo(More.Min, More.Max, Eye, End);
				const double AroundShare = Share <= 1.0 ? 2.0 : ShareTo(Around.Min, Around.Max, Eye, End);
				// Not the doorway one stands in: a body is 0.7 m wide.
				if (Share < HoleNearest && FBox(More.Min, More.Max).ComputeSquaredDistanceToPoint(Eye) > FMath::Square(0.36))
				{
					HoleNearest = Share;
					HoleId = Piece.Id;
				}
				if (AroundShare < FrameNearest)
				{
					FrameNearest = AroundShare;
					FrameId = Piece.Id;
				}
			}
			const FAAGridBox Cells = AABuild::GetCells(Piece);
			if (bHasCells && !FBox(FVector(Cells.Min), FVector(Cells.Max)).IsInsideOrOn(Eye))
			{
				const double Share = ShareTo(FVector(Cells.Min), FVector(Cells.Max), Eye, End);
				if (Share < CellsNearest)
				{
					CellsNearest = Share;
					CellsId = Piece.Id;
				}
			}
		}
		if (bInside)
		{
			continue;  // nobody's eye is in a wall
		}
		// What one sees; and a machine of gray boxes also by its cells, before a bare wall.
		const bool bByCells = CellsId != 0 && CellsNearest < Nearest && !bThing;
		const int32 Expected = bByCells ? CellsId : Seen;
		// What E means there.
		const bool bByHole = !bThing && HoleNearest < Nearest;
		const double Surface = Nearest + 2.0 / Reach;
		const bool bByFrame = !bThing && !bByHole && FrameNearest < Surface && FrameNearest < CellsNearest;
		const int32 ForUse = bThing ? Seen : bByHole ? HoleId : bByFrame ? FrameId : CellsNearest < Surface ? CellsId : 0;
		Things += bThing ? 1 : 0;
		ByCells += bByCells ? 1 : 0;
		ByHole += bByHole ? 1 : 0;
		ByFrame += bByFrame ? 1 : 0;
		Nothing += Expected == 0 ? 1 : 0;
		const FString Name = FString::Printf(TEXT("ray %d from %s along %s"), Ray, *Eye.ToString(), *Along.ToString());
		if (!TestEqual(Name, Build->PickPiece(AABuild::GridToWorld(Eye), Along, Reach), Expected)
			|| !TestEqual(Name + TEXT(", for use"), Build->PickForUse(AABuild::GridToWorld(Eye), Along, Reach), ForUse))
		{
			break;
		}
	}
	AddInfo(FString::Printf(TEXT("%d pieces; of 9000 rays %d met a thing, %d only its cells, %d an open door or vent, %d the wall around one, %d nothing"), Build->GetPieces().Num(), Things, ByCells, ByHole, ByFrame, Nothing));
	TestTrue(TEXT("enough of each"), Things > 300 && ByCells > 30 && Nothing > 30 && ByHole > 10 && ByFrame > 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPieceSwingTest, "AboveAmbient.Build.DoorsSwingInThePicture", AATests::Flags)
bool FAAPieceSwingTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}
	const int32 Door = Build->PlacePiece(FAAPiece(EAAPieceType::DoorWall, FIntVector(0, 0, 0), 0));
	const int32 Vent = Build->PlacePiece(FAAPiece(EAAPieceType::WallVent, FIntVector(10, 0, 0), 2));
	const int32 Plain = Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(20, 0, 0), 1));
	FAAPiece OpenOne(EAAPieceType::RoofVent, FIntVector(0, 10, 4));
	OpenOne.bDoorOpen = true;
	const int32 Roof = Build->PlacePiece(OpenOne);
	const AAAPieceRenderer* Renderer = FindRenderer(World.Get());
	if (!TestNotNull(TEXT("Renderer"), Renderer))
	{
		return false;
	}
	TestTrue(TEXT("new pieces stand as they are"), Renderer->GetDrawnOpening(Door) == 0.0 && Renderer->GetDrawnOpening(Vent) == 0.0 && Renderer->GetDrawnOpening(Roof) == 1.0);
	TestEqual(TEXT("a plain wall has nothing to open"), Renderer->GetDrawnOpening(Plain), -1.0);
	TestFalse(TEXT("nothing moves, nothing ticks"), Renderer->IsActorTickEnabled());

	const TArray<FString> AllShut = DrawnLines(Renderer);
	const int32 Instances = Renderer->GetInstanceCount();
	Build->SetDoorOpen(Door, true);
	TestTrue(TEXT("the leaf starts from where it was"), Renderer->GetDrawnOpening(Door) == 0.0 && Renderer->IsActorTickEnabled());
	TestTrue(TEXT("and lets one through at once"), CanPass(World.Get(), FVector(-1.5, 1.5, 0.0), FVector(1.5, 1.5, 0.0)));
	World.Tick(15);
	TestEqual(TEXT("half way after half the time"), Renderer->GetDrawnOpening(Door), 0.5 * 0.5 / AAAPieceRenderer::SwingSeconds, 0.02);
	TestEqual(TEXT("the others stand still"), Renderer->GetDrawnOpening(Vent), 0.0);
	// Something is built meanwhile: the leaf goes on from where it is.
	Build->PlacePiece(FAAPiece(EAAPieceType::Stove, FIntVector(-10, -10, 0)));
	TestEqual(TEXT("building doesn't jerk it"), Renderer->GetDrawnOpening(Door), 0.5 * 0.5 / AAAPieceRenderer::SwingSeconds, 0.02);
	// Shut again half way: it turns back from there.
	Build->SetDoorOpen(Door, false);
	TestFalse(TEXT("shut: nobody gets through at once"), CanPass(World.Get(), FVector(-1.5, 1.5, 0.0), FVector(1.5, 1.5, 0.0)));
	World.Tick(6);
	TestTrue(TEXT("it goes back from half way"), Renderer->GetDrawnOpening(Door) > 0.2 && Renderer->GetDrawnOpening(Door) < 0.45);
	World.Tick(30);
	TestEqual(TEXT("shut"), Renderer->GetDrawnOpening(Door), 0.0);
	TestFalse(TEXT("at rest nothing ticks"), Renderer->IsActorTickEnabled());
	Build->RemovePiece(Build->GetPieces().Last().Id);
	TestTrue(TEXT("shut again, all is drawn as before"), DrawnLines(Renderer) == AllShut);
	TestEqual(TEXT("as many shapes as before"), Renderer->GetInstanceCount(), Instances);

	// Taken away while it moves.
	Build->SetDoorOpen(Vent, true);
	World.Tick(5);
	Build->RemovePiece(Vent);
	World.Tick(5);
	TestEqual(TEXT("a removed vent is forgotten"), Renderer->GetDrawnOpening(Vent), -1.0);
	TestFalse(TEXT("and nothing ticks for it"), Renderer->IsActorTickEnabled());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPieceBoardPapersTest, "AboveAmbient.Build.TheBoardsPapersAreWrittenOn", AATests::Flags)
bool FAAPieceBoardPapersTest::RunTest(const FString& Parameters)
{
	TArray<FAAPiecePart> Trim;
	AABuild::GetTrim(FAAPiece(EAAPieceType::Board, FIntVector::ZeroValue, 0), Trim);
	TArray<FBox> Marks;
	TArray<FBox> Sheets;
	for (const FAAPiecePart& Part : Trim)
	{
		if (Part.Look == EAAPartLook::Paper || Part.Look == EAAPartLook::Ink)
		{
			(Part.Look == EAAPartLook::Paper ? Sheets : Marks).Add(FBox(Part.Min, Part.Max));
		}
	}
	TestEqual(TEXT("papers"), Sheets.Num(), 4);
	TArray<TArray<FBox>> OnSheet;
	OnSheet.SetNum(Sheets.Num());
	for (const FBox& Mark : Marks)
	{
		const FString Name = FString::Printf(TEXT("the mark at %.3f, %.3f"), Mark.Min.X, Mark.Min.Z);
		const int32 Sheet = Sheets.IndexOfByPredicate([&](const FBox& Paper) { return Mark.Min.X > Paper.Min.X + 0.01 && Mark.Max.X < Paper.Max.X - 0.01 && Mark.Min.Z > Paper.Min.Z + 0.01 && Mark.Max.Z < Paper.Max.Z - 0.01; });
		if (!TestTrue(Name + TEXT(" is on a paper, not over its edge"), Sheet != INDEX_NONE))
		{
			continue;
		}
		TestTrue(Name + TEXT(" lies on the paper"), FMath::IsNearlyEqual(Mark.Min.Y, Sheets[Sheet].Max.Y, 1.0e-9) && Mark.Max.Y > Mark.Min.Y + 0.001 && Mark.Max.Y < Mark.Min.Y + 0.003);
		// On a screen of 1920 across, 2 m from it, a pixel is 2.1 mm.
		TestTrue(Name + TEXT(" is seen from 2 m"), Mark.GetSize().X > 0.0045 && Mark.GetSize().Z > 0.0045);
		OnSheet[Sheet].Add(Mark.ShiftBy(-Sheets[Sheet].Min));
	}
	for (int32 Sheet = 0; Sheet < Sheets.Num(); ++Sheet)
	{
		double Covered = 0.0;
		for (const FBox& Mark : OnSheet[Sheet])
		{
			Covered += Mark.GetSize().X * Mark.GetSize().Z;
		}
		const FVector Size = Sheets[Sheet].GetSize();
		Covered /= Size.X * Size.Z;
		TestTrue(FString::Printf(TEXT("paper %d has something on it: %d marks, %.0f %% of it"), Sheet, OnSheet[Sheet].Num(), Covered * 100.0), OnSheet[Sheet].Num() >= 10 && Covered > 0.05 && Covered < 0.35);
		for (int32 Other = 0; Other < Sheet; ++Other)
		{
			TestTrue(TEXT("no two papers are alike"), OnSheet[Sheet].Num() != OnSheet[Other].Num() || OnSheet[Sheet] != OnSheet[Other]);
		}
	}
	TestTrue(TEXT("dark on light"), AAAPieceRenderer::LookColor(EAAPartLook::Ink).GetLuminance() < 0.1f * AAAPieceRenderer::LookColor(EAAPartLook::Paper).GetLuminance());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPieceLanternTest, "AboveAmbient.Build.ALanternLightsItsRoomEvenly", AATests::Flags)
bool FAAPieceLanternTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(/*bWithFloor*/ false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	for (uint8 Edge = 0; Edge < 4; ++Edge)
	{
		const FAAPiece Door(EAAPieceType::DoorWall, FIntVector(0, 0, 0), Edge);
		const int32 Id = Build->PlacePiece(Door);
		World.Tick(1);
		TArray<UPointLightComponent*> Lights;
		if (const AAAPieceRenderer* Renderer = FindRenderer(World.Get()))
		{
			Renderer->GetComponents(Lights);
		}
		Lights.RemoveAll([](const UPointLightComponent* Light) { return !Light->IsVisible(); });
		if (!TestEqual(TEXT("one light"), Lights.Num(), 1))
		{
			return false;
		}
		// As the engine reckons it. 1 is what falls on something a metre away.
		const UPointLightComponent* Light = Lights[0];
		const FVector From = AABuild::WorldToGrid(Light->GetComponentLocation());
		auto FallsOn = [&](const FVector& Place)
		{
			const double Metres = FVector::Dist(Place, From);
			const double Share = Metres * 100.0 / Light->AttenuationRadius;
			return Share >= 1.0 ? 0.0 : Light->bUseInverseSquaredFalloff ? FMath::Square(1.0 - FMath::Pow(Share, 4.0)) / FMath::Square(Metres) : FMath::Pow(1.0 - Share * Share, Light->LightFalloffExponent);
		};
		const FVector Out(AABuild::WallNormal(Edge));
		const FVector Lantern = AABuild::GetLanternPlace(Door);
		TestTrue(TEXT("It comes from the lantern, and from the room"), FVector::Dist(From, Lantern) < 1.01 && ((From - Lantern) | Out) < 0.0);
		const double OnTheBoards = FallsOn(Lantern + Out * 0.14);
		const double AcrossTheHut = FallsOn(Lantern - Out * 3.7);
		const double AcrossAHall = FallsOn(Lantern - Out * 7.5);
		TestTrue(FString::Printf(TEXT("edge %d: no white blot on the boards (%.2f), light on the far wall of a hut (%.2f) and of a hall (%.2f)"), Edge, OnTheBoards, AcrossTheHut, AcrossAHall),
			OnTheBoards < 2.0 * AcrossTheHut && OnTheBoards < 6.0 * AcrossAHall);
		Build->RemovePiece(Id);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPieceDrawnFollowsTest, "AboveAmbient.Build.ThePictureFollowsEveryChange", AATests::Flags)
bool FAAPieceDrawnFollowsTest::RunTest(const FString& Parameters)
{
	// Only what changed is drawn anew. After any number of changes that must look like all of it drawn afresh.
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}
	FRandomStream Random(20261225);
	int32 Placed = 0;
	int32 Removed = 0;
	int32 Toggled = 0;
	for (int32 Round = 0; Round < 12; ++Round)
	{
		for (int32 Change = 0; Change < 25; ++Change)
		{
			const TArray<FAAPiece>& Pieces = Build->GetPieces();
			const int32 Kind = Random.RandRange(0, 9);
			if (Kind < 6 || Pieces.Num() == 0)
			{
				FAAPiece Piece(static_cast<EAAPieceType>(Random.RandRange(0, static_cast<int32>(EAAPieceType::Count) - 1)), FIntVector(Random.RandRange(-20, 20), Random.RandRange(-20, 20), 0), static_cast<uint8>(Random.RandRange(0, 3)));
				Piece.Origin.Z = AABuild::IsRoof(Piece.Type) ? 4 : 0;
				Piece.bDoorOpen = Random.RandRange(0, 1) == 1;
				Placed += Build->PlacePiece(Piece) != 0 ? 1 : 0;
			}
			else if (Kind < 8)
			{
				Removed += Build->RemovePiece(Pieces[Random.RandRange(0, Pieces.Num() - 1)].Id) ? 1 : 0;
			}
			else
			{
				const FAAPiece Piece = Pieces[Random.RandRange(0, Pieces.Num() - 1)];
				Toggled += Build->SetDoorOpen(Piece.Id, !Piece.bDoorOpen) ? 1 : 0;
			}
			if (Random.RandRange(0, 3) == 0)
			{
				World.Tick(Random.RandRange(1, 20));
			}
		}
		World.Tick(40);  // all doors and vents come to rest
		AAAPieceRenderer* Drawn = FindRenderer(World.Get());
		AAAPieceRenderer* Fresh = World->SpawnActor<AAAPieceRenderer>();
		if (!TestTrue(TEXT("Renderers"), Drawn != nullptr && Fresh != nullptr && Drawn != Fresh))
		{
			return false;
		}
		// Machines are drawn as models by another actor, if Content/Machines is there.
		TSet<int32> DrawnAsModels;
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			if (Build->GetMachineRenderer() && Build->GetMachineRenderer()->HasMachine(Piece.Id))
			{
				DrawnAsModels.Add(Piece.Id);
			}
		}
		Fresh->Rebuild(Build->GetPieces(), DrawnAsModels);
		const TArray<FString> A = DrawnLines(Drawn);
		const TArray<FString> B = DrawnLines(Fresh);
		if (!TestTrue(FString::Printf(TEXT("round %d: %d shapes drawn as %d drawn afresh"), Round, A.Num(), B.Num()), A == B))
		{
			for (int32 Index = 0; Index < FMath::Min(A.Num(), B.Num()); ++Index)
			{
				if (A[Index] != B[Index])
				{
					AddError(FString::Printf(TEXT("first difference: %s / %s"), *A[Index], *B[Index]));
					break;
				}
			}
			return false;
		}
		TestEqual(TEXT("as many lights"), Drawn->GetGlowLightCount(), Fresh->GetGlowLightCount());
		TestFalse(TEXT("at rest nothing ticks"), Drawn->IsActorTickEnabled());
		Fresh->Destroy();
	}
	TestTrue(FString::Printf(TEXT("enough of each happened: %d placed, %d removed, %d opened or shut"), Placed, Removed, Toggled), Placed > 80 && Removed > 20 && Toggled > 10);
	return true;
}

#endif
