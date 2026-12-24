#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "AAGoods.h"
#include "Subsystems/WorldSubsystem.h"
#include "AAEconomySubsystem.generated.h"

/**
 * What building costs (spec 004, B4). Every piece the player places or removes goes through here:
 * UAABuildSubsystem only knows where pieces stand, not what they cost.
 *
 * Goods lie in stores. A price is paid from the nearest store within reach of the piece, or, for a
 * machine that came in a crate, with the crate. Removing gives back exactly what was paid.
 */
UCLASS()
class ABOVEAMBIENT_API UAAEconomySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Metres from a store within which it serves: prices, machines' goods and fuel. */
	static constexpr double StoreReachMetres = 40.0;

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/** What a piece costs, for the whole piece (a timber wall is 16 m2). */
	static FAAGoods PriceOf(EAAPieceType Type);

	/** Machines waiting in their crates. */
	int32 GetCrates(EAAPieceType Type) const;
	void AddCrates(EAAPieceType Type, int32 Count);

	/** The piece id of the nearest store within reach of a place (grid metres), or 0. */
	int32 FindStore(const FVector& GridMetres) const;

	/** Whether the piece could be paid for where it stands. If not, OutWhy says what is missing. */
	bool CanAfford(const FAAPiece& Piece, FText* OutWhy = nullptr) const;
	/** Pays for a piece and places it. Returns its id, or 0 (nothing paid) with the reason. */
	int32 Build(const FAAPiece& Piece, FText* OutWhy = nullptr);
	/** Removes a piece and gives back what was paid and everything that was in it. False, with the reason, if that can't be done. */
	bool Remove(int32 PieceId, FText* OutWhy = nullptr);

	/** What the player arrives with: one of each machine in a crate, and the goods in the station's store. */
	void GiveStartingGoods(int32 StorePieceId);
	/** The morning sledge: its goods, brought to the station's store at 07:30. */
	static FAAGoods SledgeGoods();

private:
	TMap<EAAPieceType, int32> Crates;
};
