#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "AAGoods.h"
#include "Subsystems/WorldSubsystem.h"
#include "AAEconomySubsystem.generated.h"

class FJsonObject;

/** The morning sledge has come. Its goods lie in the station's store already. */
DECLARE_MULTICAST_DELEGATE_OneParam(FAAOnSledge, const FAAGoods& /*Goods*/);

/** How a piece would be paid for at a place. */
struct FAAPayment
{
	bool bPossible = false;
	/** The machine waits in its crate: nothing is taken from a store. */
	bool bFromCrate = false;
	/** What is to be paid. Where a wall or roof gives way, what that one gives back is taken off. */
	FAAGoods Price;
	/** The wall or roof in whose place it goes; 0 if the place is free. */
	int32 ReplacedId = 0;
	/** What is left over of what that one gives back. */
	FAAGoods GivenBack;
	/** Sets both from one list, in which negative quantities are given back. */
	void SetBalance(const FAAGoods& Rest);
	/** The store that pays. If none can, the one that lacks least; 0 if none is within reach. */
	int32 StoreId = 0;
	/** What that store lacks. */
	FAAGoods Missing;
	/** Why it can't be paid ("27 bricks missing"); empty if it can. */
	FText Why;
};

/** What comes back when a piece is removed. */
struct FAARefund
{
	bool bPossible = false;
	/** The machine goes back into its crate. */
	bool bToCrate = false;
	/** What was paid for it. Nothing for the station's own pieces, which nobody paid for. */
	FAAGoods Paid;
	/** What lies in it: the goods of a store, or a machine's batch and fuel. */
	FAAGoods Inside;
	/** The store that takes both; 0 if none is within reach. */
	int32 StoreId = 0;
	/** Why it can't be removed; empty if it can. */
	FText Why;
};

/**
 * What building costs (spec 004, B4). Every piece the player places or removes goes through here:
 * UAABuildSubsystem only knows where pieces stand, not what they cost.
 *
 * Goods lie in stores. A price is paid from the nearest store within reach of the piece that has all of
 * it, never from two, or, for a machine that came in a crate, with the crate. Removing gives back exactly
 * what was paid, and everything that was inside.
 *
 * The morning sledge is here too: it comes at 07:30 by the clock, looked at after every sim step.
 */
UCLASS()
class ABOVEAMBIENT_API UAAEconomySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Metres from a store within which it serves: prices, machines' goods and fuel. Middle to middle, on the ground. */
	static constexpr double StoreReachMetres = 40.0;
	/** The sledge comes every morning at this hour of the clock. */
	static constexpr double SledgeHour = 7.5;

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** What a piece costs, for the whole piece (a timber wall is 16 m2). Nothing for what can't be built. */
	static FAAGoods PriceOf(EAAPieceType Type);
	/** False for the notice board: there is one, in the station. */
	static bool CanBeBuilt(EAAPieceType Type) { return !PriceOf(Type).IsEmpty(); }

	/** Machines waiting in their crates. */
	int32 GetCrates(EAAPieceType Type) const;
	/** Adds crates, or with a negative number takes them away. Only machines come in crates. */
	void AddCrates(EAAPieceType Type, int32 Count);

	/** The middle of a piece's footprint in grid metres: what distances to stores are measured from. */
	static FVector FootprintMiddle(const FAAPiece& Piece);
	/** The piece id of the nearest store within reach of a place (grid metres), or 0. */
	int32 FindStore(const FVector& GridMetres) const;
	/** The stores within reach of a place, nearest first. */
	TArray<int32> StoresNear(const FVector& GridMetres, int32 ExceptId = 0) const;
	/** The store of the field station, to which the sledge comes and which can't be removed; 0 if there is none. */
	int32 GetStationStore() const;

	/**
	 * How a piece would be paid for if the middle of its footprint were here (grid metres). Changes nothing.
	 * Promised: goods that are meant for something else already, by store; what the pieces of a row take
	 * that come before this one.
	 */
	FAAPayment PlanPayment(EAAPieceType Type, const FVector& GridMetres, const TMap<int32, FAAGoods>* Promised = nullptr) const;
	/** The same for a piece in its place. If a wall or roof gives way to it there, the price is the difference. */
	FAAPayment PlanPayment(const FAAPiece& Piece, const TMap<int32, FAAGoods>* Promised = nullptr) const;
	/** What removing a piece would give back. Changes nothing. */
	FAARefund PlanRefund(int32 PieceId) const;

	/** Whether the piece could be paid for where it stands. If not, OutWhy says what is missing. */
	bool CanAfford(const FAAPiece& Piece, FText* OutWhy = nullptr) const;
	/**
	 * Pays for a piece and places it. Returns its id, or 0 (nothing paid) with the reason. A wall or roof that
	 * gives way to it goes in the same move, and what it gives back counts towards the price.
	 */
	int32 Build(const FAAPiece& Piece, FText* OutWhy = nullptr);
	/** Removes a piece and gives back what was paid and everything that was in it. False, with the reason, if that can't be done. */
	bool Remove(int32 PieceId, FText* OutWhy = nullptr);

	/**
	 * What the player arrives with: one of each machine in a crate, and the goods in the station's store.
	 * For the start of a new game. Only the first call counts, and none after a saved game was loaded.
	 */
	void GiveStartingGoods(int32 StorePieceId);
	static FAAGoods StartingGoods();
	/** The morning sledge: its goods, brought to the station's store at 07:30. */
	static FAAGoods SledgeGoods();
	/** Called when the sledge has come, with what it brought. */
	FAAOnSledge OnSledge;

private:
	/** Finds the store that pays the plan's price, or says what is missing. */
	void FindPayer(FAAPayment& Plan, const FVector& GridMetres, const TMap<int32, FAAGoods>* Promised) const;
	/** What lies inside a machine and must come back when it is removed. */
	FAAGoods GoodsInside(int32 PieceId) const;

	void HandleSimStepped(double DtSeconds);
	/** The clock in hours since midnight before the first day. */
	double GetClock() const;

	TSharedRef<FJsonObject> Save() const;
	static bool CheckSaved(const FJsonObject& Saved, FString& OutError);
	void Load(const FJsonObject& Saved);

	TMap<EAAPieceType, int32> Crates;
	/** How each placed piece was paid for, by id: with goods, or from a crate. The station's pieces are in neither. */
	TMap<int32, FAAGoods> PaidGoods;
	TSet<int32> FromCrates;
	bool bArrived = false;

	/** Up to when the sledge has been looked after: every 07:30 before this has been served. */
	double SledgeClock = 0.0;
	FDelegateHandle SimSteppedHandle;
};
