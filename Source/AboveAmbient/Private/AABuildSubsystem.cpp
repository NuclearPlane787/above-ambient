#include "AABuildSubsystem.h"

#include "AAHeatBridgeSubsystem.h"
#include "AAMachineRenderer.h"
#include "AAPieceRenderer.h"
#include "AASaveSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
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
		Section.Check = [](const FJsonObject& Saved, FString& OutError)
		{
			FSavedPieces NotUsed;
			return ReadSaved(Saved, NotUsed, OutError);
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

void UAABuildSubsystem::Deinitialize()
{
	if (UAASaveSubsystem* Saves = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr)
	{
		Saves->RemoveSection(PiecesSectionName);
	}
	OnPieceChanged.Clear();
	Pieces.Reset();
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
	return GetRefusalAmong(Piece, Pieces);
}

FText UAABuildSubsystem::GetRefusalAmong(const FAAPiece& Piece, const TArray<FAAPiece>& Others)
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
	Pieces.Add(Placed);
	++Revision;
	OnPieceChanged.Broadcast(Placed, EAAPieceChange::Added);
	RefreshVisuals();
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
	++Revision;
	OnPieceChanged.Broadcast(Removed, EAAPieceChange::Removed);
	RefreshVisuals();
	return true;
}

void UAABuildSubsystem::RemoveAllPieces()
{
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
}

int32 UAABuildSubsystem::PickPiece(const FVector& RayStart, const FVector& RayDirection, double MaxDistance, double* OutDistance, bool bDoorwaysCount) const
{
	const FVector Direction = RayDirection.GetSafeNormal();
	if (Direction.IsNearlyZero() || MaxDistance <= 0.0)
	{
		return 0;
	}
	const FVector Start = AABuild::WorldToGrid(RayStart);
	const double MaxMetres = MaxDistance / AABuild::CellCm;

	// What one sees, by the shapes.
	int32 SeenId = 0;
	double SeenT = MaxMetres;
	bool bSeenIsThing = false;  // a machine, a store, the board, a door or a vent: not a bare wall, roof or floor
	// And the first machine, store or board through whose cells the ray goes.
	int32 CellsId = 0;
	double CellsT = MaxMetres;

	TArray<FAAPiecePart> Parts;
	for (const FAAPiece& Piece : Pieces)
	{
		// This runs in every frame, and nearly every piece is nowhere near the ray: no need to work out its shape.
		const FAAGridBox Cells = AABuild::GetCells(Piece);
		const FVector CellsMin(Cells.Min);
		const FVector CellsMax(Cells.Max);
		double T = 0.0;
		if (!FindRayInBox(Start, Direction, CellsMin - FVector(AABuild::ShapeReach), CellsMax + FVector(AABuild::ShapeReach), SeenT, T))
		{
			continue;
		}

		const bool bHasCells = AABuild::MachineCells(Piece.Type) != FIntVector::ZeroValue;
		AABuild::GetParts(Piece, Parts);
		FAAPiecePart Opening;
		Opening.Look = EAAPartLook::Door;
		if ((bDoorwaysCount && AABuild::GetOpeningHole(Piece, Opening.Min, Opening.Max)) || AABuild::GetGap(Piece, Opening.Min, Opening.Max))
		{
			Parts.Add(Opening);
		}
		for (const FAAPiecePart& Part : Parts)
		{
			if (FindRayInBox(Start, Direction, Part.Min, Part.Max, SeenT, T) && T < SeenT)
			{
				SeenT = T;
				SeenId = Piece.Id;
				bSeenIsThing = bHasCells || Part.Look == EAAPartLook::Door;
			}
		}
		// Not from within its cells, as somebody stands who reads the board: it would be wherever he looks.
		if (bHasCells && FindRayInBox(Start, Direction, CellsMin, CellsMax, CellsT, T) && T > 0.0 && T < CellsT)
		{
			CellsT = T;
			CellsId = Piece.Id;
		}
	}

	const bool bByCells = CellsId != 0 && CellsT < SeenT && !bSeenIsThing;
	const int32 Id = bByCells ? CellsId : SeenId;
	if (Id != 0 && OutDistance)
	{
		*OutDistance = (bByCells ? CellsT : SeenT) * AABuild::CellCm;
	}
	return Id;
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
		if (UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>())
		{
			Heat->OnSimStepped.AddUObject(this, &UAABuildSubsystem::StepMachineLooks);
		}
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

void UAABuildSubsystem::StepMachineLooks(double SimSeconds)
{
	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (Heat == nullptr || MachineRenderer == nullptr)
	{
		return;
	}
	const double Seconds = bSettleMachineLooks ? AAAMachineRenderer::SettledSeconds : SimSeconds;
	bSettleMachineLooks = false;
	for (const FAAPiece& Piece : Pieces)
	{
		FAAMachineLook Look;
		if (MachineRenderer->HasMachine(Piece.Id) && Heat->GetMachineLook(Piece.Id, Look))
		{
			MachineRenderer->StepMachine(Piece.Id, Look, Seconds);
		}
	}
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
		List.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Out->SetArrayField(TEXT("list"), List);
	return Out;
}

bool UAABuildSubsystem::ReadSaved(const FJsonObject& Saved, FSavedPieces& Out, FString& OutError)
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
		const FText Refusal = GetRefusalAmong(Piece, Out.Pieces);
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
	bSettleMachineLooks = true;
	bLoading = false;
	EndVisualsBatch();
}
