#include "AAPieceYard.h"

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AboveAmbient.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

int32 FAAPieceYard::Build(UWorld* World)
{
	UAABuildSubsystem* Pieces = World ? World->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Pieces == nullptr)
	{
		return 0;
	}
	int32 Placed = 0;
	Pieces->BeginVisualsBatch();
	auto Place = [Pieces, &Placed](EAAPieceType Type, const FIntVector& At, uint8 Rotation, bool bOpen)
	{
		FAAPiece Piece(Type, At, Rotation);
		Piece.bDoorOpen = bOpen;
		const int32 Id = Pieces->PlacePiece(Piece);
		Placed += Id != 0 ? 1 : 0;
	};

	constexpr EAAPieceType Sides[] = { EAAPieceType::DoorWall, EAAPieceType::BrickWall, EAAPieceType::WallVent, EAAPieceType::Wall };
	const int32 F = AABuild::FoundationSize;
	for (int32 Row = 0; Row < 2; ++Row)
	{
		for (int32 Turn = 0; Turn < 4; ++Turn)
		{
			const FIntVector O(14 + 10 * Turn, -24 + 10 * Row, 0);
			Place(EAAPieceType::Foundation, O, 0, false);
			// The wall that faces +X, +Y, -X and -Y.
			const FIntVector Corners[] = { FIntVector(F, 0, 0), FIntVector(0, F, 0), FIntVector(0, 0, 0), FIntVector(0, 0, 0) };
			for (int32 Side = 0; Side < 4; ++Side)
			{
				Place(Sides[(Side + Turn) & 3], O + Corners[Side], static_cast<uint8>(Side), Row == 1);
			}
			Place(EAAPieceType::RoofVent, O + FIntVector(0, 0, AABuild::WallHeight), 0, Row == 1);
		}
	}
	constexpr EAAPieceType Things[] = { EAAPieceType::Stove, EAAPieceType::Bloomery, EAAPieceType::Kiln, EAAPieceType::Crusher,
		EAAPieceType::Press, EAAPieceType::Assembler, EAAPieceType::Store, EAAPieceType::Board };
	for (int32 Turn = 0; Turn < 4; ++Turn)
	{
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(Things)); ++Index)
		{
			Place(Things[Index], FIntVector(12 + 5 * Index, 6 * Turn, 0), static_cast<uint8>(Turn), false);
		}
	}
	Pieces->EndVisualsBatch();
	return Placed;
}

int32 FAAPieceYard::PlaceStoveHut(UAABuildSubsystem& Build, const FIntVector& Origin)
{
	int32 Placed = 0;
	Build.BeginVisualsBatch();
	auto Place = [&Build, &Placed](EAAPieceType Type, const FIntVector& At, uint8 Rotation = 0)
	{
		Placed += Build.PlacePiece(FAAPiece(Type, At, Rotation)) != 0 ? 1 : 0;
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
	// The stove stands towards the far corner from the door. It burns what lies in the nearest store.
	const int32 Stove = Build.PlacePiece(FAAPiece(EAAPieceType::Stove, Origin + FIntVector(5, 2, 0)));
	const int32 Store = Build.PlacePiece(FAAPiece(EAAPieceType::Store, Origin + FIntVector(2, -4, 0)));
	Placed += (Stove != 0 ? 1 : 0) + (Store != 0 ? 1 : 0);
	Build.EndVisualsBatch();
	if (UAAHeatBridgeSubsystem* Heat = Build.GetWorld() ? Build.GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr)
	{
		Heat->PutGoods(Store, { { TEXT("timber"), StoveHutTimber } });
		Heat->SetMachineOn(Stove, true);
	}
	return Placed;
}

TArray<FAAPiece> FAAPieceYard::GetWorkshop(const FIntVector& Origin)
{
	TArray<FAAPiece> Pieces;
	auto Add = [&Pieces, &Origin](EAAPieceType Type, int32 X, int32 Y, int32 Z, uint8 Rotation = 0)
	{
		Pieces.Add(FAAPiece(Type, Origin + FIntVector(X, Y, Z), Rotation));
	};
	const int32 F = AABuild::FoundationSize;
	const int32 Width = 2 * F;
	const int32 Depth = 3 * F;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		Add(EAAPieceType::Foundation, Index % 2 * F, Index / 2 * F, 0);
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Add(Index == 1 ? EAAPieceType::DoorWall : EAAPieceType::Wall, 0, Index * F, 0, 2);
		Add(EAAPieceType::Wall, Width, Index * F, 0, 0);
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Add(EAAPieceType::Wall, Index * F, 0, 0, 3);
		Add(EAAPieceType::Wall, Index * F, Depth, 0, 1);
	}
	for (int32 Index = 0; Index < 6; ++Index)
	{
		Add(Index == 3 ? EAAPieceType::RoofVent : EAAPieceType::Roof, Index % 2 * F, Index / 2 * F, AABuild::WallHeight);
	}
	Add(EAAPieceType::Store, Width - 2, 5, 0);
	Add(EAAPieceType::Bloomery, 0, 0, 0);
	Add(EAAPieceType::Crusher, Width - 2, 0, 0);
	Add(EAAPieceType::Press, 0, Depth - 3, 0);
	Add(EAAPieceType::Assembler, Width - 3, Depth - 3, 0);
	return Pieces;
}

int32 FAAPieceYard::PlaceWorkshop(UAABuildSubsystem& Build, const FIntVector& Origin)
{
	int32 Placed = 0;
	int32 Store = 0;
	Build.BeginVisualsBatch();
	for (const FAAPiece& Piece : GetWorkshop(Origin))
	{
		const int32 Id = Build.PlacePiece(Piece);
		Placed += Id != 0 ? 1 : 0;
		Store = Piece.Type == EAAPieceType::Store ? Id : Store;
	}
	Build.EndVisualsBatch();
	if (UAAHeatBridgeSubsystem* Heat = Build.GetWorld() ? Build.GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr)
	{
		Heat->PutGoods(Store, { { TEXT("hematite_ore"), 900.0 }, { TEXT("crushed_hematite"), 80.0 }, { TEXT("charcoal"), 700.0 }, { TEXT("timber"), 300.0 } });
	}
	return Placed;
}

void FAAPieceYard::Apply(UWorld* World)
{
	int32 Value = 0;
	if (UAABuildSubsystem* Pieces = World ? World->GetSubsystem<UAABuildSubsystem>() : nullptr;
		Pieces && FParse::Value(FCommandLine::Get(), TEXT("AAWorkshop="), Value) && Value > 0)
	{
		UE_LOG(LogAboveAmbient, Display, TEXT("AAScenario: the workshop has %d pieces"), PlaceWorkshop(*Pieces, WorkshopOrigin));
		TArray<int32> ToOpen;
		TArray<int32> ToRemove;
		for (const FAAPiece& Piece : Pieces->GetPieces())
		{
			const FIntVector Place = Piece.Origin - WorkshopOrigin;
			if (Place.X >= 0 && ((Piece.Type == EAAPieceType::DoorWall && (Value == 2 || Value == 3)) || (Piece.Type == EAAPieceType::RoofVent && Value == 3)))
			{
				ToOpen.Add(Piece.Id);
			}
			if ((Value == 4 && Piece.Type == EAAPieceType::Wall && Place == FIntVector(2 * AABuild::FoundationSize, AABuild::FoundationSize, 0))
				|| (Value == 5 && Place.X >= 0 && Place.Z == AABuild::WallHeight))
			{
				ToRemove.Add(Piece.Id);
			}
		}
		for (const int32 Id : ToOpen)
		{
			Pieces->SetDoorOpen(Id, true);
		}
		for (const int32 Id : ToRemove)
		{
			Pieces->RemovePiece(Id);
		}
	}
	FString Text;
	if (UAABuildSubsystem* Pieces = World ? World->GetSubsystem<UAABuildSubsystem>() : nullptr;
		Pieces && FParse::Value(FCommandLine::Get(), TEXT("AAPlace="), Text, false))
	{
		TArray<FString> Asked;
		Text.ParseIntoArray(Asked, TEXT("/"));
		for (const FString& One : Asked)
		{
			TArray<FString> Fields;
			One.ParseIntoArray(Fields, TEXT(","));
			EAAPieceType Type;
			if (Fields.Num() != 5 || !AABuild::TypeFromId(Fields[0], Type)
				|| Pieces->PlacePiece(FAAPiece(Type, FIntVector(FCString::Atoi(*Fields[1]), FCString::Atoi(*Fields[2]), FCString::Atoi(*Fields[3])), static_cast<uint8>(FCString::Atoi(*Fields[4]) & 3))) == 0)
			{
				UE_LOG(LogAboveAmbient, Warning, TEXT("AAScenario: -AAPlace: \"%s\" can't be placed (type,x,y,z,turns)"), *One);
			}
		}
	}
	if (FParse::Value(FCommandLine::Get(), TEXT("AAYard="), Value) && Value != 0)
	{
		UE_LOG(LogAboveAmbient, Display, TEXT("AAScenario: the yard has %d pieces"), Build(World));
	}
}
