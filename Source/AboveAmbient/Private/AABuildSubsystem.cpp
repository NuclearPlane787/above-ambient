#include "AABuildSubsystem.h"

#include "AAPieceRenderer.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

bool UAABuildSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAABuildSubsystem::Deinitialize()
{
	OnPieceChanged.Clear();
	Pieces.Reset();
	Renderer = nullptr;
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
	for (const FAAPiece& Other : Pieces)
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

int32 UAABuildSubsystem::PickPiece(const FVector& RayStart, const FVector& RayDirection, double MaxDistance, double* OutDistance, bool bDoorwaysCount) const
{
	const FVector Direction = RayDirection.GetSafeNormal();
	if (Direction.IsNearlyZero() || MaxDistance <= 0.0)
	{
		return 0;
	}
	const FVector Start = AABuild::WorldToGrid(RayStart);
	const double MaxMetres = MaxDistance / AABuild::CellCm;

	int32 BestId = 0;
	double BestT = MaxMetres;
	TArray<FAAPiecePart> Parts;
	for (const FAAPiece& Piece : Pieces)
	{
		AABuild::GetParts(Piece, Parts);
		if (bDoorwaysCount && AABuild::HasOpening(Piece.Type))
		{
			// The doorway or the hole of the vent itself, as one more box.
			FAAPiecePart Doorway;
			AABuild::GetOpeningHole(Piece, Doorway.Min, Doorway.Max);
			Parts.Add(Doorway);
		}
		for (const FAAPiecePart& Part : Parts)
		{
			// Slab test of the ray against the part's box.
			double TNear = 0.0;
			double TFar = BestT;
			bool bHit = true;
			for (int32 Axis = 0; Axis < 3 && bHit; ++Axis)
			{
				const double S = Start[Axis];
				const double D = Direction[Axis];
				if (FMath::Abs(D) < 1.0e-12)
				{
					bHit = S >= Part.Min[Axis] && S <= Part.Max[Axis];
					continue;
				}
				double T0 = (Part.Min[Axis] - S) / D;
				double T1 = (Part.Max[Axis] - S) / D;
				if (T0 > T1)
				{
					Swap(T0, T1);
				}
				TNear = FMath::Max(TNear, T0);
				TFar = FMath::Min(TFar, T1);
				bHit = TNear <= TFar;
			}
			if (bHit && TNear < BestT)
			{
				BestT = TNear;
				BestId = Piece.Id;
			}
		}
	}
	if (BestId != 0 && OutDistance)
	{
		*OutDistance = BestT * AABuild::CellCm;
	}
	return BestId;
}

int32 UAABuildSubsystem::PlaceFieldStation(const FIntVector& Origin)
{
	int32 Placed = 0;
	BeginVisualsBatch();
	auto Place = [this, &Placed](EAAPieceType Type, const FIntVector& At, uint8 Rotation = 0)
	{
		Placed += PlacePiece(FAAPiece(Type, At, Rotation)) != 0 ? 1 : 0;
	};

	const int32 F = AABuild::FoundationSize;
	for (int32 Y = 0; Y < 2; ++Y)
	{
		for (int32 X = 0; X < 2; ++X)
		{
			Place(EAAPieceType::Foundation, Origin + FIntVector(X * F, Y * F, 0));
			Place(EAAPieceType::Roof, Origin + FIntVector(X * F, Y * F, AABuild::WallHeight));
		}
	}
	// -X side (the door is in the second stretch), +X side, -Y side, +Y side.
	Place(EAAPieceType::Wall, Origin + FIntVector(0, 0, 0), 2);
	Place(EAAPieceType::DoorWall, Origin + FIntVector(0, F, 0), 2);
	Place(EAAPieceType::Wall, Origin + FIntVector(2 * F, 0, 0), 0);
	Place(EAAPieceType::Wall, Origin + FIntVector(2 * F, F, 0), 0);
	Place(EAAPieceType::Wall, Origin + FIntVector(0, 0, 0), 3);
	Place(EAAPieceType::Wall, Origin + FIntVector(F, 0, 0), 3);
	Place(EAAPieceType::Wall, Origin + FIntVector(0, 2 * F, 0), 1);
	Place(EAAPieceType::Wall, Origin + FIntVector(F, 2 * F, 0), 1);
	// The stove stands towards the far corner from the door.
	Place(EAAPieceType::Stove, Origin + FIntVector(5, 2, 0));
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
		return;
	}
	if (Renderer == nullptr)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Renderer = World->SpawnActor<AAAPieceRenderer>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	}
	if (Renderer)
	{
		Renderer->Rebuild(Pieces);
	}
}

// ---------------------------------------------------------------------------------------------
// Save and load
// ---------------------------------------------------------------------------------------------

namespace
{
	const TCHAR* PieceSaveFormatName = TEXT("AboveAmbient pieces");
	/** More entries than this in a file is taken as damage, not as a base. */
	constexpr int32 MaxSavedPieces = 100000;
	/** Grid coordinates beyond this are taken as damage. The build area is far smaller. */
	constexpr double MaxSavedCoordinate = 1.0e6;

	/** Reads a whole number from a JSON object; false if it is missing, not a number, not whole or out of range. */
	bool ReadWholeNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Min, double Max, int32& OutValue)
	{
		double Value = 0.0;
		if (!Object->TryGetNumberField(Field, Value) || !FMath::IsFinite(Value) || Value < Min || Value > Max || FMath::Floor(Value) != Value)
		{
			return false;
		}
		OutValue = static_cast<int32>(Value);
		return true;
	}
}

FString UAABuildSubsystem::GetQuickSavePath()
{
	// Harness runs keep away from the player's own file: -AAQuickSave=<path>.
	FString Override;
	if (FParse::Value(FCommandLine::Get(), TEXT("AAQuickSave="), Override) && !Override.IsEmpty())
	{
		return FPaths::ConvertRelativePathToFull(Override);
	}
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), TEXT("pieces.json"));
}

FString UAABuildSubsystem::SavePiecesToString() const
{
	FString Text;
	Text += TEXT("{\n");
	Text += FString::Printf(TEXT("  \"format\": \"%s\",\n"), PieceSaveFormatName);
	Text += FString::Printf(TEXT("  \"version\": %d,\n"), SaveVersion);
	Text += TEXT("  \"pieces\": [");
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		const FAAPiece& Piece = Pieces[Index];
		Text += FString::Printf(TEXT("%s\n    { \"type\": \"%s\", \"x\": %d, \"y\": %d, \"z\": %d, \"rotation\": %d, \"doorOpen\": %s }"),
			Index == 0 ? TEXT("") : TEXT(","), AABuild::TypeId(Piece.Type), Piece.Origin.X, Piece.Origin.Y, Piece.Origin.Z,
			static_cast<int32>(Piece.Rotation), Piece.bDoorOpen ? TEXT("true") : TEXT("false"));
	}
	Text += Pieces.Num() > 0 ? TEXT("\n  ]\n}\n") : TEXT("]\n}\n");
	return Text;
}

bool UAABuildSubsystem::LoadPiecesFromString(const FString& Text, FString& OutError, int32* OutSkipped)
{
	if (OutSkipped)
	{
		*OutSkipped = 0;
	}

	// Check the whole text before touching anything.
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("not a save file: the text is not JSON");
		return false;
	}
	FString Format;
	if (!Root->TryGetStringField(TEXT("format"), Format) || Format != PieceSaveFormatName)
	{
		OutError = TEXT("not a save file of placed pieces");
		return false;
	}
	int32 Version = 0;
	if (!ReadWholeNumber(Root, TEXT("version"), 0.0, 2.0e9, Version))
	{
		OutError = TEXT("the save has no version");
		return false;
	}
	if (Version != SaveVersion)
	{
		OutError = FString::Printf(TEXT("the save is version %d; this build reads version %d"), Version, SaveVersion);
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
	if (!Root->TryGetArrayField(TEXT("pieces"), Entries) || Entries == nullptr)
	{
		OutError = TEXT("the save has no list of pieces");
		return false;
	}
	if (Entries->Num() > MaxSavedPieces)
	{
		OutError = FString::Printf(TEXT("the save lists %d pieces, more than the %d a save may hold"), Entries->Num(), MaxSavedPieces);
		return false;
	}

	TArray<FAAPiece> Loaded;
	Loaded.Reserve(Entries->Num());
	for (int32 Index = 0; Index < Entries->Num(); ++Index)
	{
		const TSharedPtr<FJsonObject>* Entry = nullptr;
		if (!(*Entries)[Index].IsValid() || !(*Entries)[Index]->TryGetObject(Entry) || Entry == nullptr || !Entry->IsValid())
		{
			OutError = FString::Printf(TEXT("piece %d is not an object"), Index + 1);
			return false;
		}
		FString TypeName;
		FAAPiece Piece;
		int32 Rotation = 0;
		bool bDoorOpen = false;
		if (!(*Entry)->TryGetStringField(TEXT("type"), TypeName) || !AABuild::TypeFromId(TypeName, Piece.Type))
		{
			OutError = FString::Printf(TEXT("piece %d has an unknown type"), Index + 1);
			return false;
		}
		if (!ReadWholeNumber(*Entry, TEXT("x"), -MaxSavedCoordinate, MaxSavedCoordinate, Piece.Origin.X)
			|| !ReadWholeNumber(*Entry, TEXT("y"), -MaxSavedCoordinate, MaxSavedCoordinate, Piece.Origin.Y)
			|| !ReadWholeNumber(*Entry, TEXT("z"), -MaxSavedCoordinate, MaxSavedCoordinate, Piece.Origin.Z))
		{
			OutError = FString::Printf(TEXT("piece %d has no usable position"), Index + 1);
			return false;
		}
		if (!ReadWholeNumber(*Entry, TEXT("rotation"), 0.0, 3.0, Rotation))
		{
			OutError = FString::Printf(TEXT("piece %d has no usable rotation"), Index + 1);
			return false;
		}
		if (!(*Entry)->TryGetBoolField(TEXT("doorOpen"), bDoorOpen))
		{
			OutError = FString::Printf(TEXT("piece %d does not say whether its door is open"), Index + 1);
			return false;
		}
		Piece.Rotation = static_cast<uint8>(Rotation);
		Piece.bDoorOpen = bDoorOpen && AABuild::HasOpening(Piece.Type);
		Loaded.Add(Piece);
	}

	// The text is sound: replace what is placed.
	BeginVisualsBatch();
	RemoveAllPieces();
	int32 Skipped = 0;
	for (const FAAPiece& Piece : Loaded)
	{
		const int32 Id = PlacePiece(Piece);
		if (Id == 0)
		{
			++Skipped;
		}
		else if (Piece.bDoorOpen)
		{
			SetDoorOpen(Id, true);
		}
	}
	EndVisualsBatch();
	if (OutSkipped)
	{
		*OutSkipped = Skipped;
	}
	OutError.Reset();
	return true;
}

bool UAABuildSubsystem::SavePiecesToFile(const FString& Path, FString& OutError) const
{
	if (!FFileHelper::SaveStringToFile(SavePiecesToString(), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("could not write %s"), *Path);
		return false;
	}
	OutError.Reset();
	return true;
}

bool UAABuildSubsystem::LoadPiecesFromFile(const FString& Path, FString& OutError, int32* OutSkipped)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("could not read %s"), *Path);
		return false;
	}
	return LoadPiecesFromString(Text, OutError, OutSkipped);
}
