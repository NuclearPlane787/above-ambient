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

void FAAPieceYard::Apply(UWorld* World)
{
	int32 Value = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("AAYard="), Value) && Value != 0)
	{
		UE_LOG(LogAboveAmbient, Display, TEXT("AAScenario: the yard has %d pieces"), Build(World));
	}
}
