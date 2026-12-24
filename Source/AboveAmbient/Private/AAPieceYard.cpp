#include "AAPieceYard.h"

#include "AABuildSubsystem.h"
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

void FAAPieceYard::Apply(UWorld* World)
{
	int32 Value = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("AAYard="), Value) && Value != 0)
	{
		UE_LOG(LogAboveAmbient, Display, TEXT("AAScenario: the yard has %d pieces"), Build(World));
	}
}
