#include "AABuildSubsystem.h"

#include "AAHeatBridgeSubsystem.h"
#include "AAMachineRenderer.h"
#include "AAPieceRenderer.h"
#include "AASaveSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"

namespace
{
	const FName PiecesSectionName(TEXT("pieces"));
	constexpr int32 PiecesSectionOrder = 10;  // before every section that speaks of pieces
	/** More entries than this in a file is taken as damage, not as a base. */
	constexpr int32 MaxSavedPieces = 20000;
	/** Grid coordinates beyond this are taken as damage. The build area is far smaller. */
	constexpr int32 MaxSavedCoordinate = 1000000;
	constexpr int32 MaxSavedId = 1000000000;

	/** Whether the sim says something about a piece that one sees on it (UAAHeatBridgeSubsystem::GetMachineLook). */
	bool HasLook(EAAPieceType Type)
	{
		return AABuild::IsMachine(Type) || Type == EAAPieceType::Store;
	}
}

bool UAABuildSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAABuildSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UAASaveSubsystem* Saves = Collection.InitializeDependency<UAASaveSubsystem>())
	{
		FAASaveSection Section;
		Section.Name = PiecesSectionName;
		Section.Order = PiecesSectionOrder;
		Section.Save = [this]() { return Save(); };
		Section.Check = [](const FJsonObject& Saved, FString& OutError, FText& OutToPlayer)
		{
			FSavedPieces NotUsed;
			return ReadSaved(Saved, NotUsed, OutError, &OutToPlayer);
		};
		Section.Load = [this](const FJsonObject& Saved)
		{
			FSavedPieces Read;
			FString NotUsed;
			if (ReadSaved(Saved, Read, NotUsed))
			{
				Load(Read);
			}
		};
		Saves->AddSection(Section);
	}
}

void UAABuildSubsystem::PostInitialize()
{
	Super::PostInitialize();
	// Not in Initialize: the heat bridge wants this subsystem to be there first.
	if (UAAHeatBridgeSubsystem* Heat = GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>())
	{
		Heat->OnSimStepped.AddUObject(this, &UAABuildSubsystem::StepMachineLooks);
	}
}

void UAABuildSubsystem::Deinitialize()
{
	if (UAASaveSubsystem* Saves = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr)
	{
		Saves->RemoveSection(PiecesSectionName);
	}
	if (UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr)
	{
		Heat->OnSimStepped.RemoveAll(this);
	}
	OnPieceChanged.Clear();
	Pieces.Reset();
	SlowLooks.Reset();
	Renderer = nullptr;
	MachineRenderer = nullptr;
	Super::Deinitialize();
}

FAAGridBox UAABuildSubsystem::GetBuildArea()
{
	// Must match the box of the heat bridge (AAHeatBridgeSubsystem): 8 x 8 x 2 chunks of 16 cells,
	// with two cell layers of ground. Foundations may use the top ground layer.
	return FAAGridBox(FIntVector(-64, -64, -1), FIntVector(64, 64, 30));
}

FText UAABuildSubsystem::GetRefusal(const FAAPiece& Piece) const
{
	return GetRefusalAmong(Piece, Pieces, /*bGivesWay*/ true);
}

const FAAPiece* UAABuildSubsystem::FindReplaced(const FAAPiece& Piece) const
{
	return Pieces.FindByPredicate([&Piece](const FAAPiece& Old) { return AABuild::TakesPlaceOf(Piece, Old); });
}

FText UAABuildSubsystem::GetRefusalAmong(const FAAPiece& Piece, const TArray<FAAPiece>& Others, bool bGivesWay)
{
	if (Piece.Type >= EAAPieceType::Count)
	{
		return NSLOCTEXT("AboveAmbient", "Refusal_Unknown", "Unknown piece");
	}

	// Inside the build area. The origin is looked at first: with absurd numbers the boxes below would overflow.
	const FText Outside = NSLOCTEXT("AboveAmbient", "Refusal_Outside", "Outside the building area");
	const FAAGridBox Area = GetBuildArea();
	constexpr int32 Slack = 16;
	if (Piece.Origin.X < Area.Min.X - Slack || Piece.Origin.X > Area.Max.X + Slack || Piece.Origin.Y < Area.Min.Y - Slack || Piece.Origin.Y > Area.Max.Y + Slack
		|| Piece.Origin.Z > Area.Max.Z + Slack)
	{
		return Outside;
	}
	if (Piece.Origin.Z < 0)
	{
		return NSLOCTEXT("AboveAmbient", "Refusal_BelowGround", "Below the ground");
	}
	const bool bWall = AABuild::IsWall(Piece.Type);
	const bool bRoof = AABuild::IsRoof(Piece.Type);
	const FAAGridBox Box = AABuild::GetCells(Piece);
	const FAAFaceBox Faces = AABuild::GetFaces(Piece);
	FAAGridBox Needed = Box;
	if (bWall || bRoof)
	{
		// A wall parts the cells on its two sides: both must be in the area.
		Needed = Faces.Cells;
		Needed.Min[Faces.Axis] -= 1;
	}
	if (!Area.Contains(Needed))
	{
		return Outside;
	}

	// On the right level.
	if (Piece.Type == EAAPieceType::Foundation)
	{
		if (Piece.Origin.Z != 0)
		{
			return NSLOCTEXT("AboveAmbient", "Refusal_NotOnGround", "Not on the ground");
		}
	}
	else if (bRoof)
	{
		if (Piece.Origin.Z < 1)
		{
			return NSLOCTEXT("AboveAmbient", "Refusal_RoofTooLow", "Too low for a roof");
		}
	}
	else if (!bWall && Piece.Origin.Z != 0)
	{
		return NSLOCTEXT("AboveAmbient", "Refusal_NothingToStandOn", "Nothing to stand on");
	}

	// Nothing in the way.
	for (const FAAPiece& Other : Others)
	{
		if (bGivesWay && AABuild::TakesPlaceOf(Piece, Other))
		{
			continue;
		}
		if (Faces.SharesFaceWith(AABuild::GetFaces(Other)))
		{
			return bWall ? NSLOCTEXT("AboveAmbient", "Refusal_WallThere", "A wall is already there") : NSLOCTEXT("AboveAmbient", "Refusal_RoofThere", "A roof is already there");
		}
		if (bWall && AABuild::IsWall(Other.Type))
		{
			continue;  // two walls may cross
		}
		if (Box.Intersects(AABuild::GetCells(Other)))
		{
			return Piece.Type == EAAPieceType::Foundation && Other.Type == EAAPieceType::Foundation
				? NSLOCTEXT("AboveAmbient", "Refusal_FoundationThere", "A foundation is already there")
				: FText::Format(NSLOCTEXT("AboveAmbient", "Refusal_InTheWay", "In the way: {0}"), AABuild::DisplayName(Other.Type));
		}
	}
	return FText::GetEmpty();
}

bool UAABuildSubsystem::CanPlace(const FAAPiece& Piece, FString* OutReason) const
{
	const FText Refusal = GetRefusal(Piece);
	if (Refusal.IsEmpty())
	{
		return true;
	}
	if (OutReason)
	{
		*OutReason = Refusal.ToString();
	}
	return false;
}

double UAABuildSubsystem::GetStandingHeight(const FAAPiece& Piece) const
{
	const FAAGridBox Box = AABuild::GetCells(Piece);
	const int32 Footprint = (Box.Max.X - Box.Min.X) * (Box.Max.Y - Box.Min.Y);
	int32 Covered = 0;
	for (const FAAPiece& Other : Pieces)
	{
		if (Other.Type == EAAPieceType::Foundation)
		{
			// Foundations never overlap, so what each covers adds up.
			const FAAGridBox Slab = AABuild::GetCells(Other);
			Covered += FMath::Max(0, FMath::Min(Box.Max.X, Slab.Max.X) - FMath::Max(Box.Min.X, Slab.Min.X))
				* FMath::Max(0, FMath::Min(Box.Max.Y, Slab.Max.Y) - FMath::Max(Box.Min.Y, Slab.Min.Y));
		}
	}
	return Piece.Origin.Z + (Footprint > 0 && Covered == Footprint ? AABuild::FoundationLip : 0.0);
}

int32 UAABuildSubsystem::PlacePiece(const FAAPiece& Piece, FString* OutReason)
{
	if (!CanPlace(Piece, OutReason))
	{
		return 0;
	}
	FAAPiece Placed = Piece;
	Placed.Id = NextId++;
	Placed.Rotation &= 3;
	if (!AABuild::HasOpening(Placed.Type))
	{
		Placed.bDoorOpen = false;
	}
	BeginVisualsBatch();
	if (const FAAPiece* Old = FindReplaced(Piece))
	{
		// The sim takes both for one change, as long as nobody asks it about rooms or temperatures in between.
		RemovePiece(Old->Id);
	}
	Pieces.Add(Placed);
	BeginLook(Placed);
	++Revision;
	OnPieceChanged.Broadcast(Placed, EAAPieceChange::Added);
	RefreshVisuals();
	EndVisualsBatch();
	return Placed.Id;
}

bool UAABuildSubsystem::RemovePiece(int32 Id)
{
	const int32 Index = Pieces.IndexOfByPredicate([Id](const FAAPiece& Piece) { return Piece.Id == Id; });
	if (Index == INDEX_NONE)
	{
		return false;
	}
	const FAAPiece Removed = Pieces[Index];
	Pieces.RemoveAt(Index);
	SlowLooks.Remove(Id);
	++Revision;
	OnPieceChanged.Broadcast(Removed, EAAPieceChange::Removed);
	RefreshVisuals();
	return true;
}

void UAABuildSubsystem::RemoveAllPieces()
{
	SlowLooks.Reset();
	while (Pieces.Num() > 0)
	{
		const FAAPiece Removed = Pieces.Pop();
		++Revision;
		OnPieceChanged.Broadcast(Removed, EAAPieceChange::Removed);
	}
	RefreshVisuals();
}

bool UAABuildSubsystem::SetDoorOpen(int32 Id, bool bOpen)
{
	FAAPiece* Piece = Pieces.FindByPredicate([Id](const FAAPiece& Candidate) { return Candidate.Id == Id; });
	if (Piece == nullptr || !AABuild::HasOpening(Piece->Type))
	{
		return false;
	}
	if (Piece->bDoorOpen != bOpen)
	{
		Piece->bDoorOpen = bOpen;
		++Revision;
		OnPieceChanged.Broadcast(*Piece, EAAPieceChange::DoorToggled);
		RefreshVisuals();
	}
	return true;
}

const FAAPiece* UAABuildSubsystem::FindPiece(int32 Id) const
{
	return Pieces.FindByPredicate([Id](const FAAPiece& Candidate) { return Candidate.Id == Id; });
}

int32 UAABuildSubsystem::CountPieces(EAAPieceType Type) const
{
	int32 Count = 0;
	for (const FAAPiece& Piece : Pieces)
	{
		Count += Piece.Type == Type ? 1 : 0;
	}
	return Count;
}

namespace
{
	/** Where a ray comes into a box, if it does so within MaxT: 0 for one that starts inside. */
	bool FindRayInBox(const FVector& Start, const FVector& Direction, const FVector& Min, const FVector& Max, double MaxT, double& OutT)
	{
		double TNear = 0.0;
		double TFar = MaxT;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const double S = Start[Axis];
			const double D = Direction[Axis];
			if (FMath::Abs(D) < 1.0e-12)
			{
				if (S < Min[Axis] || S > Max[Axis])
				{
					return false;
				}
				continue;
			}
			const double T0 = (Min[Axis] - S) / D;
			const double T1 = (Max[Axis] - S) / D;
			TNear = FMath::Max(TNear, FMath::Min(T0, T1));
			TFar = FMath::Min(TFar, FMath::Max(T0, T1));
			if (TNear > TFar)
			{
				return false;
			}
		}
		OutT = TNear;
		return true;
	}

	/** Whether somebody with his eye here stands in a doorway: as near to the hole as half his width and a finger's breadth. Grid metres. */
	bool StandsInHole(const FVector& Eye, const FVector& HoleMin, const FVector& HoleMax)
	{
		constexpr double HalfBody = 0.36;
		return ComputeSquaredDistanceFromBoxToPoint(HoleMin, HoleMax, Eye) < FMath::Square(HalfBody);
	}
}

bool UAABuildSubsystem::See(const FVector& RayStart, const FVector& RayDirection, double MaxCm, FAASight& Out, const AActor* Ignored) const
{
	const UWorld* World = GetWorld();
	const FVector Direction = RayDirection.GetSafeNormal();
	if (World == nullptr || Direction.IsNearlyZero() || MaxCm <= 0.0)
	{
		return false;
	}
	// The land and the walls are what they are drawn as. The machines' boxes only stand in the way.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AASee), /*bTraceComplex*/ false, Ignored);
	const bool bTriangles = MachineRenderer && MachineRenderer->HasAllTriangles();
	if (bTriangles)
	{
		Params.AddIgnoredComponent(MachineRenderer->GetBoxes());
	}
	FHitResult Hit;
	bool bSeen = World->LineTraceSingleByChannel(Hit, RayStart, RayStart + Direction * MaxCm, ECC_Visibility, Params);
	Out = FAASight();
	Out.DistanceCm = MaxCm;
	if (bSeen)
	{
		Out.Point = Hit.ImpactPoint;
		Out.Normal = Hit.ImpactNormal;
		Out.DistanceCm = Hit.Distance;
		Out.MachineId = MachineRenderer ? MachineRenderer->GetPieceFromHit(Hit) : 0;
	}
	FAAMachineSeen Machine;
	if (bTriangles && MachineRenderer->LookAt(RayStart, Direction, Out.DistanceCm, Machine))
	{
		bSeen = true;
		Out.Point = RayStart + Direction * Machine.DistanceCm;
		Out.Normal = Machine.Normal;
		Out.DistanceCm = Machine.DistanceCm;
		Out.MachineId = Machine.PieceId;
	}
	return bSeen;
}

UAABuildSubsystem::FMeeting UAABuildSubsystem::Meet(const FVector& RayStart, const FVector& Direction, double MaxDistance) const
{
	// The land hides what is behind it. (So do the walls, which are looked at below once more: by which piece they are.)
	FAASight Sight;
	if (See(RayStart, Direction, MaxDistance, Sight))
	{
		constexpr double Near = 2.0;
		MaxDistance = FMath::Min(MaxDistance, Sight.DistanceCm + Near);
	}
	const FVector Start = AABuild::WorldToGrid(RayStart);
	const double Far = MaxDistance / AABuild::CellCm;
	FMeeting Met;
	Met.SeenT = Met.CellsT = Met.HoleT = Met.FrameT = Far;
	// Of the machines, what is drawn: found already.
	if (Sight.MachineId != 0 && MachineRenderer->HasTriangles(Sight.MachineId))
	{
		Met.SeenId = Sight.MachineId;
		Met.SeenT = Sight.DistanceCm / AABuild::CellCm;
		Met.bThing = true;
	}

	TArray<FAAPiecePart> Parts;
	for (const FAAPiece& Piece : Pieces)
	{
		// This runs in every frame, and nearly every piece is nowhere near the ray: no need to work out its shape.
		const FAAGridBox Cells = AABuild::GetCells(Piece);
		const FVector CellsMin(Cells.Min);
		const FVector CellsMax(Cells.Max);
		double T = 0.0;
		if (!FindRayInBox(Start, Direction, CellsMin - FVector(AABuild::ShapeReach), CellsMax + FVector(AABuild::ShapeReach), Met.SeenT, T))
		{
			continue;
		}
		if (MachineRenderer && MachineRenderer->HasTriangles(Piece.Id))
		{
			if (Piece.Id != Sight.MachineId && FindRayInBox(Start, Direction, CellsMin, CellsMax, Far, T) && T > 0.0)
			{
				Met.Through.Emplace(T, Piece.Id);
			}
			continue;
		}
		FVector Min;
		FVector Max;

		const bool bHasCells = AABuild::MachineCells(Piece.Type) != FIntVector::ZeroValue;
		const bool bHasFrame = AABuild::HasOpening(Piece.Type);  // it goes with the door or vent it is round
		AABuild::GetParts(Piece, Parts);
		if (AABuild::GetGap(Piece, Min, Max))
		{
			FAAPiecePart& Gap = Parts.AddDefaulted_GetRef();
			Gap.Min = Min;
			Gap.Max = Max;
		}
		for (const FAAPiecePart& Part : Parts)
		{
			if (FindRayInBox(Start, Direction, Part.Min, Part.Max, Met.SeenT, T) && T < Met.SeenT)
			{
				Met.SeenT = T;
				Met.SeenId = Piece.Id;
				Met.bThing = bHasCells || Part.Look == EAAPartLook::Door || (bHasFrame && Part.Look == EAAPartLook::Frame);
			}
		}
		// Not from within its cells, as somebody stands who reads the board: it would be wherever he looks.
		if (bHasCells && FindRayInBox(Start, Direction, CellsMin, CellsMax, Met.CellsT, T) && T > 0.0 && T < Met.CellsT)
		{
			Met.CellsT = T;
			Met.CellsId = Piece.Id;
		}
		if (AABuild::GetOpeningHole(Piece, Min, Max))
		{
			FVector Around(FrameMetres);
			Around[AABuild::GetFaces(Piece).Axis] = 0.0;
			if (FindRayInBox(Start, Direction, Min, Max, Far, T))
			{
				// Who stands in a doorway looks through it at everything.
				if (!StandsInHole(Start, Min, Max))
				{
					if (T < Met.HoleT)
					{
						Met.HoleT = T;
						Met.HoleId = Piece.Id;
					}
					// While the leaf swings it is the leaf that one sees there, not what stands behind it.
					if (T < Met.SeenT && Renderer && Renderer->IsSwinging(Piece.Id))
					{
						Met.SeenT = T;
						Met.SeenId = Piece.Id;
						Met.bThing = true;
					}
				}
			}
			else if (FindRayInBox(Start, Direction, Min - Around, Max + Around, Met.FrameT, T) && T > 0.0 && T < Met.FrameT)
			{
				Met.FrameT = T;
				Met.FrameId = Piece.Id;
			}
		}
	}
	return Met;
}

int32 UAABuildSubsystem::FindAround(const FVector& RayStart, const FVector& Direction, const FMeeting& Met, double& OutT) const
{
	TArray<TPair<double, int32>, TInlineAllocator<8>> Through = Met.Through;
	Through.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
	for (const TPair<double, int32>& One : Through)
	{
		if (One.Key < Met.SeenT && MachineRenderer->IsAround(One.Value, RayStart, Direction, Met.SeenT * AABuild::CellCm))
		{
			OutT = One.Key;
			return One.Value;
		}
	}
	return 0;
}

int32 UAABuildSubsystem::PickPiece(const FVector& RayStart, const FVector& RayDirection, double MaxDistance, double* OutDistance) const
{
	const FVector Direction = RayDirection.GetSafeNormal();
	if (Direction.IsNearlyZero() || MaxDistance <= 0.0)
	{
		return 0;
	}
	const FMeeting Met = Meet(RayStart, Direction, MaxDistance);
	int32 Id = Met.SeenId;
	double T = Met.SeenT;
	if (Met.CellsId != 0 && Met.CellsT < Met.SeenT && !Met.bThing)
	{
		Id = Met.CellsId;
		T = Met.CellsT;
	}
	else if (Id == 0)
	{
		Id = FindAround(RayStart, Direction, Met, T);
	}
	if (Id != 0 && OutDistance)
	{
		*OutDistance = T * AABuild::CellCm;
	}
	return Id;
}

int32 UAABuildSubsystem::PickForUse(const FVector& RayStart, const FVector& RayDirection, double MaxDistance) const
{
	const FVector Direction = RayDirection.GetSafeNormal();
	if (Direction.IsNearlyZero() || MaxDistance <= 0.0)
	{
		return 0;
	}
	const FMeeting Met = Meet(RayStart, Direction, MaxDistance);
	if (Met.bThing)
	{
		return Met.SeenId;
	}
	double AroundT = Met.SeenT;
	const int32 AroundId = FindAround(RayStart, Direction, Met, AroundT);
	if (Met.HoleId != 0 && Met.HoleT < AroundT)
	{
		return Met.HoleId;
	}
	if (AroundId != 0)
	{
		return AroundId;
	}
	// Beside the crosshair: whatever comes first, but nothing behind what one sees.
	constexpr double Surface = 0.02;
	double Nearest = Met.SeenT + Surface;
	int32 Id = 0;
	if (Met.CellsId != 0 && Met.CellsT < Nearest)
	{
		Nearest = Met.CellsT;
		Id = Met.CellsId;
	}
	if (Met.FrameId != 0 && Met.FrameT < Nearest)
	{
		Nearest = Met.FrameT;
		Id = Met.FrameId;
	}
	// Not as far as the surface itself: a machine may stand right behind the wall one looks at.
	constexpr double HandCm = 15.0;
	FAAMachineSeen Beside;
	if (MachineRenderer && MachineRenderer->LookAt(RayStart, Direction, Nearest * AABuild::CellCm - HandCm, Beside, HandCm))
	{
		Id = Beside.PieceId;
	}
	return Id;
}

int32 UAABuildSubsystem::FindDoorwayAround(const FVector& Eye) const
{
	const FVector At = AABuild::WorldToGrid(Eye);
	FVector Min;
	FVector Max;
	const FAAPiece* Door = Pieces.FindByPredicate([&](const FAAPiece& Piece)
	{
		return Piece.Type == EAAPieceType::DoorWall && Piece.bDoorOpen && AABuild::GetOpeningHole(Piece, Min, Max) && StandsInHole(At, Min, Max);
	});
	return Door ? Door->Id : 0;
}

bool UAABuildSubsystem::IsPieceOfType(int32 Id, EAAPieceType Type) const
{
	const FAAPiece* Piece = Id != 0 ? FindPiece(Id) : nullptr;
	return Piece && Piece->Type == Type;
}

int32 UAABuildSubsystem::PlaceFieldStation(const FIntVector& Origin)
{
	BeginVisualsBatch();
	int32 Placed = PlaceSmallHut(Origin);
	// The store leaves a way of 1 m along all four walls, its chute towards the door. Moved to a side it
	// would leave a strip 2 m wide, and room for a furnace.
	const int32 StoreId = PlacePiece(FAAPiece(EAAPieceType::Store, Origin + FIntVector(1, 1, 0), 1));
	// Left of the door as one comes in, looking back along the wall.
	const int32 BoardId = PlacePiece(FAAPiece(EAAPieceType::Board, Origin + FIntVector(0, 3, 0), 2));
	Placed += (StoreId != 0 ? 1 : 0) + (BoardId != 0 ? 1 : 0);
	// Were there ever two stations, the first one stays the one the sledge comes to.
	StationStoreId = GetStationStore() != 0 ? StationStoreId : StoreId;
	StationBoardId = GetStationBoard() != 0 ? StationBoardId : BoardId;
	EndVisualsBatch();
	return Placed;
}

int32 UAABuildSubsystem::PlaceSmallHut(const FIntVector& Origin, int32* OutDoorId)
{
	int32 Placed = 0;
	BeginVisualsBatch();
	const int32 F = AABuild::FoundationSize;
	Placed += PlacePiece(FAAPiece(EAAPieceType::Foundation, Origin)) != 0 ? 1 : 0;
	Placed += PlacePiece(FAAPiece(EAAPieceType::Roof, Origin + FIntVector(0, 0, AABuild::WallHeight))) != 0 ? 1 : 0;
	const int32 DoorId = PlacePiece(FAAPiece(EAAPieceType::DoorWall, Origin, 2));
	Placed += DoorId != 0 ? 1 : 0;
	Placed += PlacePiece(FAAPiece(EAAPieceType::Wall, Origin + FIntVector(F, 0, 0), 0)) != 0 ? 1 : 0;
	Placed += PlacePiece(FAAPiece(EAAPieceType::Wall, Origin, 3)) != 0 ? 1 : 0;
	Placed += PlacePiece(FAAPiece(EAAPieceType::Wall, Origin + FIntVector(0, F, 0), 1)) != 0 ? 1 : 0;
	if (OutDoorId)
	{
		*OutDoorId = DoorId;
	}
	EndVisualsBatch();
	return Placed;
}

void UAABuildSubsystem::SetVisualsEnabled(bool bEnabled)
{
	bVisualsEnabled = bEnabled;
	RefreshVisuals();
}

void UAABuildSubsystem::BeginVisualsBatch()
{
	++VisualsBatchDepth;
}

void UAABuildSubsystem::EndVisualsBatch()
{
	VisualsBatchDepth = FMath::Max(0, VisualsBatchDepth - 1);
	if (VisualsBatchDepth == 0 && bVisualsDirty)
	{
		bVisualsDirty = false;
		RefreshVisuals();
	}
}

void UAABuildSubsystem::RefreshVisuals()
{
	if (VisualsBatchDepth > 0)
	{
		bVisualsDirty = true;
		return;
	}
	UWorld* World = GetWorld();
	if (World == nullptr || World->bIsTearingDown)
	{
		return;
	}
	if (!bVisualsEnabled)
	{
		if (Renderer)
		{
			Renderer->Rebuild(TArray<FAAPiece>());
		}
		if (MachineRenderer)
		{
			MachineRenderer->RemoveAllMachines();
		}
		return;
	}
	if (Renderer == nullptr)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Renderer = World->SpawnActor<AAAPieceRenderer>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	}
	if (MachineRenderer == nullptr && AAAMachineRenderer::IsAvailable())
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		MachineRenderer = World->SpawnActor<AAAMachineRenderer>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	}

	// What has a model is drawn by the machine renderer, the rest as boxes.
	TSet<int32> DrawnAsModels;
	if (MachineRenderer)
	{
		TArray<FAAPlacedMachine> Machines;
		for (const FAAPiece& Piece : Pieces)
		{
			if (const FName Model = AABuild::ModelName(Piece.Type); !Model.IsNone())
			{
				Machines.Add({ Piece.Id, Model, Piece.Origin, Piece.Rotation, GetStandingHeight(Piece) - Piece.Origin.Z });
			}
		}
		MachineRenderer->ShowMachines(Machines);
		for (const FAAPlacedMachine& Machine : Machines)
		{
			if (MachineRenderer->HasMachine(Machine.PieceId))
			{
				DrawnAsModels.Add(Machine.PieceId);
			}
		}
	}
	if (Renderer)
	{
		Renderer->Rebuild(Pieces, DrawnAsModels);
	}
}

void UAABuildSubsystem::BeginLook(const FAAPiece& Piece)
{
	// The count of steps goes on over saves: a loaded game answers as the one that was saved.
	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (HasLook(Piece.Type) && Heat && Heat->GetStepCount() > 0)
	{
		SlowLooks.Add(Piece.Id);  // no frost yet, and its fire is out
	}
}

void UAABuildSubsystem::StepMachineLooks(double SimSeconds)
{
	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (Heat == nullptr)
	{
		return;
	}
	for (const FAAPiece& Piece : Pieces)
	{
		FAAMachineLook Look;
		if (!HasLook(Piece.Type) || !Heat->GetMachineLook(Piece.Id, Look))
		{
			continue;
		}
		FAASlowLook* Slow = SlowLooks.Find(Piece.Id);
		const double Seconds = Slow ? SimSeconds : AAAMachineRenderer::SettledSeconds;
		Slow = Slow ? Slow : &SlowLooks.Add(Piece.Id);
		AAFrost::StepLook(*Slow, Look, Seconds);
		if (MachineRenderer)
		{
			MachineRenderer->ShowLook(Piece.Id, Look, *Slow, bShowLooksAtOnce);
		}
	}
	bShowLooksAtOnce = false;
}

// ---------------------------------------------------------------------------------------------
// Save and load
// ---------------------------------------------------------------------------------------------

TSharedRef<FJsonObject> UAABuildSubsystem::Save() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetNumberField(TEXT("next_id"), NextId);
	Out->SetNumberField(TEXT("station_store"), GetStationStore());
	Out->SetNumberField(TEXT("station_board"), GetStationBoard());
	TArray<TSharedPtr<FJsonValue>> List;
	List.Reserve(Pieces.Num());
	for (const FAAPiece& Piece : Pieces)
	{
		const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("id"), Piece.Id);
		Entry->SetStringField(TEXT("type"), AABuild::TypeId(Piece.Type));
		Entry->SetNumberField(TEXT("x"), Piece.Origin.X);
		Entry->SetNumberField(TEXT("y"), Piece.Origin.Y);
		Entry->SetNumberField(TEXT("z"), Piece.Origin.Z);
		Entry->SetNumberField(TEXT("turn"), Piece.Rotation);
		if (AABuild::HasOpening(Piece.Type))
		{
			Entry->SetBoolField(TEXT("open"), Piece.bDoorOpen);
		}
		if (const FAASlowLook* Slow = SlowLooks.Find(Piece.Id))
		{
			Entry->SetNumberField(TEXT("frost"), Slow->Frost);
			Entry->SetNumberField(TEXT("fire"), Slow->Fire);
		}
		List.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Out->SetArrayField(TEXT("list"), List);
	return Out;
}

bool UAABuildSubsystem::ReadSaved(const FJsonObject& Saved, FSavedPieces& Out, FString& OutError, FText* OutToPlayer)
{
	Out = FSavedPieces();
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Saved.TryGetArrayField(TEXT("list"), List) || List == nullptr)
	{
		OutError = TEXT("there is no list of pieces");
		return false;
	}
	if (List->Num() > MaxSavedPieces)
	{
		OutError = FString::Printf(TEXT("%d pieces, more than the %d a save may hold"), List->Num(), MaxSavedPieces);
		return false;
	}
	if (!AASaved::ReadWhole(Saved, TEXT("next_id"), 1, MaxSavedId, Out.NextId))
	{
		OutError = TEXT("the next piece has no usable number");
		return false;
	}
	TSet<int32> Ids;
	Out.Pieces.Reserve(List->Num());
	for (int32 Index = 0; Index < List->Num(); ++Index)
	{
		const TSharedPtr<FJsonObject>* Entry = nullptr;
		if (!(*List)[Index].IsValid() || !(*List)[Index]->TryGetObject(Entry) || Entry == nullptr || !Entry->IsValid())
		{
			OutError = FString::Printf(TEXT("piece %d is not an object"), Index + 1);
			return false;
		}
		const FJsonObject& From = **Entry;
		FAAPiece Piece;
		FString TypeName;
		int32 Turn = 0;
		if (!From.TryGetStringField(TEXT("type"), TypeName) || !AABuild::TypeFromId(TypeName, Piece.Type))
		{
			OutError = FString::Printf(TEXT("piece %d has an unknown type"), Index + 1);
			if (OutToPlayer && !TypeName.IsEmpty())
			{
				*OutToPlayer = NSLOCTEXT("AboveAmbient", "Save_UnknownPiece", "the save has a piece that this game does not know");
			}
			return false;
		}
		bool bTwice = false;
		if (!AASaved::ReadWhole(From, TEXT("id"), 1, Out.NextId - 1, Piece.Id) || (Ids.Add(Piece.Id, &bTwice), bTwice))
		{
			OutError = FString::Printf(TEXT("piece %d has no number of its own"), Index + 1);
			return false;
		}
		if (!AASaved::ReadWhole(From, TEXT("x"), -MaxSavedCoordinate, MaxSavedCoordinate, Piece.Origin.X)
			|| !AASaved::ReadWhole(From, TEXT("y"), -MaxSavedCoordinate, MaxSavedCoordinate, Piece.Origin.Y)
			|| !AASaved::ReadWhole(From, TEXT("z"), -MaxSavedCoordinate, MaxSavedCoordinate, Piece.Origin.Z))
		{
			OutError = FString::Printf(TEXT("piece %d has no usable position"), Index + 1);
			return false;
		}
		if (!AASaved::ReadWhole(From, TEXT("turn"), 0, 3, Turn))
		{
			OutError = FString::Printf(TEXT("piece %d has no usable turn"), Index + 1);
			return false;
		}
		Piece.Rotation = static_cast<uint8>(Turn);
		if (AABuild::HasOpening(Piece.Type) && !From.TryGetBoolField(TEXT("open"), Piece.bDoorOpen))
		{
			OutError = FString::Printf(TEXT("piece %d does not say whether it is open"), Index + 1);
			return false;
		}
		// Neither of the two: a save from before they were in it, or one from before the first step of the sim.
		if (HasLook(Piece.Type) && (From.HasField(TEXT("frost")) || From.HasField(TEXT("fire"))))
		{
			FAASlowLook Slow;
			if (!AASaved::ReadNumber(From, TEXT("frost"), 0.0, 1.0, Slow.Frost) || !AASaved::ReadNumber(From, TEXT("fire"), 0.0, 1.0, Slow.Fire))
			{
				OutError = FString::Printf(TEXT("piece %d has no usable frost and fire"), Index + 1);
				return false;
			}
			Out.SlowLooks.Add(Piece.Id, Slow);
		}
		const FText Refusal = GetRefusalAmong(Piece, Out.Pieces, /*bGivesWay*/ false);
		if (!Refusal.IsEmpty())
		{
			OutError = FString::Printf(TEXT("piece %d does not fit (%s)"), Index + 1, *Refusal.ToString());
			return false;
		}
		Out.Pieces.Add(Piece);
	}
	auto ReadStation = [&Saved, &Out](const TCHAR* Field, EAAPieceType Type, int32& OutId)
	{
		return AASaved::ReadWhole(Saved, Field, 0, MaxSavedId, OutId)
			&& (OutId == 0 || Out.Pieces.ContainsByPredicate([OutId, Type](const FAAPiece& Piece) { return Piece.Id == OutId && Piece.Type == Type; }));
	};
	if (!ReadStation(TEXT("station_store"), EAAPieceType::Store, Out.StationStoreId) || !ReadStation(TEXT("station_board"), EAAPieceType::Board, Out.StationBoardId))
	{
		OutError = TEXT("the station's store or board is not among the pieces");
		return false;
	}
	return true;
}

void UAABuildSubsystem::Load(const FSavedPieces& Saved)
{
	BeginVisualsBatch();
	bLoading = true;
	RemoveAllPieces();
	for (const FAAPiece& Piece : Saved.Pieces)
	{
		Pieces.Add(Piece);
		++Revision;
		OnPieceChanged.Broadcast(Piece, EAAPieceChange::Added);
	}
	NextId = Saved.NextId;
	StationStoreId = Saved.StationStoreId;
	StationBoardId = Saved.StationBoardId;
	SlowLooks = Saved.SlowLooks;
	bShowLooksAtOnce = true;
	bLoading = false;
	EndVisualsBatch();
}
