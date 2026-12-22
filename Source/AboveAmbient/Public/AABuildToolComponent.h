#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "Components/ActorComponent.h"
#include "AABuildToolComponent.generated.h"

class UAABuildSubsystem;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * The player's build tool. It lives on the player controller and holds no pieces: placed pieces are
 * data in UAABuildSubsystem.
 *
 * Slots (the number keys): 1 foundation, 2 wall, 3 wall with a door, 4 roof, 5 stove, 6 bloomery,
 * 7 remove. 0 means the tool is put away. While a slot is selected the tool follows the crosshair,
 * snaps the piece to the 1 m grid, and shows a ghost: green if it fits, red if it is blocked.
 * No cost and no inventory yet.
 */
UCLASS()
class ABOVEAMBIENT_API UAABuildToolComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAABuildToolComponent();

	static constexpr int32 NumSlots = 7;
	static constexpr int32 RemoveSlot = 7;

	/** Name of a slot for the menu ("Foundation", ..., "Remove"). */
	static const TCHAR* SlotName(int32 Slot);
	/** The piece a slot places. False for 0, the remove slot and anything out of range. */
	static bool SlotPieceType(int32 Slot, EAAPieceType& OutType);

	/** Selects a slot (1 to 7). Selecting the current slot again, or 0, puts the tool away. */
	void SelectSlot(int32 Slot);
	int32 GetSlot() const { return Slot; }

	/** Turns walls a quarter turn. Rotation 0 faces +X, 1 +Y, 2 -X, 3 -Y. */
	void Rotate();
	uint8 GetRotation() const { return Rotation; }

	/**
	 * Works out what the tool points at, from a ray in world centimetres: the snapped piece and
	 * whether it fits, or for the remove slot the piece to remove. TickComponent calls it every
	 * frame with the player's view.
	 */
	void UpdateAim(const FVector& Start, const FVector& Direction);

	/** Places the candidate piece, or removes the targeted one. True if something changed. */
	bool PrimaryAction();

	/** Opens or closes the door the ray points at (any slot, also with the tool put away). True if a door was toggled. */
	bool Interact(const FVector& Start, const FVector& Direction);

	bool HasCandidate() const { return bHasCandidate; }
	bool IsCandidateValid() const { return bHasCandidate && bCandidateValid; }
	const FAAPiece& GetCandidate() const { return Candidate; }
	/** Why the candidate is blocked, in a few words; empty if it fits. */
	const FString& GetBlockedReason() const { return BlockedReason; }
	/** Id of the piece the remove slot points at, or 0. */
	int32 GetRemoveTargetId() const { return RemoveTargetId; }

	/** Ghost parts shown right now. */
	int32 GetVisibleGhostParts() const;
	/** True if the ghost is shown in the "fits" colour. */
	bool IsGhostGreen() const { return bGhostGreen; }

	/**
	 * Snapping: where a piece of this type goes when the crosshair hits a surface at HitPointCm with
	 * the given normal. Everything lands on the 1 m grid. A wall aimed at a foundation takes the
	 * nearest edge of that foundation and faces outwards; elsewhere it lies on the nearest grid line
	 * across the direction given by Rotation. Returns false if no placement makes sense.
	 */
	static bool ComputePlacement(EAAPieceType Type, uint8 Rotation, const FVector& HitPointCm, const FVector& HitNormal,
		const UAABuildSubsystem* Build, FAAPiece& OutPiece);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** The player's view ray; false if there is no pawn. */
	bool GetViewRay(FVector& OutStart, FVector& OutDirection) const;
	/** True if the piece's shape overlaps the player's capsule. */
	bool OverlapsPlayer(const FAAPiece& Piece) const;
	void UpdateGhost();
	void HideGhost();

	int32 Slot = 0;
	uint8 Rotation = 0;

	bool bHasCandidate = false;
	bool bCandidateValid = false;
	FAAPiece Candidate;
	FString BlockedReason;
	int32 RemoveTargetId = 0;
	bool bGhostGreen = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> GhostActor;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> GhostParts;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GhostMaterial;
};
