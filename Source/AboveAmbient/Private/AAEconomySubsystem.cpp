#include "AAEconomySubsystem.h"

#include "AABuildSubsystem.h"
#include "Engine/World.h"

// STUB (lead, spec 004): building is free here. The B4 agent replaces this file.

bool UAAEconomySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

FAAGoods UAAEconomySubsystem::PriceOf(EAAPieceType /*Type*/)
{
	return FAAGoods();
}

int32 UAAEconomySubsystem::GetCrates(EAAPieceType Type) const
{
	const int32* Count = Crates.Find(Type);
	return Count ? *Count : 0;
}

void UAAEconomySubsystem::AddCrates(EAAPieceType Type, int32 Count)
{
	int32& Have = Crates.FindOrAdd(Type);
	Have = FMath::Max(0, Have + Count);
}

int32 UAAEconomySubsystem::FindStore(const FVector& /*GridMetres*/) const
{
	return 0;
}

bool UAAEconomySubsystem::CanAfford(const FAAPiece& /*Piece*/, FText* /*OutWhy*/) const
{
	return true;
}

int32 UAAEconomySubsystem::Build(const FAAPiece& Piece, FText* OutWhy)
{
	UAABuildSubsystem* Pieces = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	FString Reason;
	const int32 Id = Pieces ? Pieces->PlacePiece(Piece, &Reason) : 0;
	if (Id == 0 && OutWhy)
	{
		*OutWhy = FText::FromString(Reason);
	}
	return Id;
}

bool UAAEconomySubsystem::Remove(int32 PieceId, FText* /*OutWhy*/)
{
	UAABuildSubsystem* Pieces = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	return Pieces && Pieces->RemovePiece(PieceId);
}

void UAAEconomySubsystem::GiveStartingGoods(int32 /*StorePieceId*/)
{
}

FAAGoods UAAEconomySubsystem::SledgeGoods()
{
	return FAAGoods();
}
