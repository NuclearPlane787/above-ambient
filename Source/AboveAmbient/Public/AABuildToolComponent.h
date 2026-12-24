#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "AAEconomySubsystem.h"
#include "Components/ActorComponent.h"
#include "AABuildToolComponent.generated.h"

class UAABuildSubsystem;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UStaticMeshComponent;
struct FAASight;

/**
 * The player's build tool. It lives on the player controller and holds no pieces: placed pieces are
 * data in UAABuildSubsystem, and UAAEconomySubsystem takes and gives back what they cost.
 *
 * In the hand is a piece, the remover, or nothing. The build menu (B) chooses any piece; seven have a
 * number key as well, their slot: 1 foundation, 2 wall, 3 wall with a door, 4 roof, 5 stove, 6 bloomery,
 * 7 remove. While a piece is in the hand the tool follows the crosshair, snaps the piece to its place on
 * the 1 m grid, and shows a ghost: green if it fits and can be paid, red if not.
 *
 * Foundations, walls and roofs can be laid in rows: the first piece is placed when the button goes down,
 * and while it is held the others are shown as ghosts in a straight line to the crosshair. They are built
 * when the button is let go, each paid for.
 */
UCLASS()
class ABOVEAMBIENT_API UAABuildToolComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAABuildToolComponent();

	static constexpr int32 NumSlots = 7;
	static constexpr int32 RemoveSlot = 7;
	/** What GetSlot() says while a piece without a number key is in the hand. */
	static constexpr int32 MenuSlot = 8;

	/** Name of a slot ("Foundation", ..., "Remove"). */
	static const TCHAR* SlotName(int32 Slot);
	/** The piece a slot places. False for 0, the remove slot and anything out of range. */
	static bool SlotPieceType(int32 Slot, EAAPieceType& OutType);

	/** Whether holding the button lays a row of such pieces: foundations, and walls and roofs without a door or vent. */
	static bool GoesInRows(EAAPieceType Type);

	/** A number key: selects a slot (1 to 7). Selecting the current slot again, or 0, puts the tool away. */
	void SelectSlot(int32 Slot);
	/** 0 if the hand is empty. */
	int32 GetSlot() const;

	/**
	 * Takes a piece into the hand, also if it is there already: a machine with its front to the player, a
	 * wall across his view. For a type that can't be built the hand is empty afterwards.
	 */
	void SelectPiece(EAAPieceType Type);
	/** What the key of a piece does: takes it into the hand, or puts it away if it is there already. */
	void TogglePiece(EAAPieceType Type);
	/** Takes the remover into the hand. */
	void SelectRemove();
	void PutAway();
	bool IsAway() const { return !bRemoving && Selected == EAAPieceType::Count; }
	bool IsRemoving() const { return bRemoving; }
	/** The piece in the hand; EAAPieceType::Count if there is none. */
	EAAPieceType GetSelected() const { return Selected; }

	/** Turns the piece a quarter turn. See FAAPiece for what that means for a wall and for a machine. */
	void Rotate();
	uint8 GetRotation() const { return Rotation; }
	/** Whether R would change anything where the tool points now. A wall at a foundation's edge faces outwards by itself. */
	bool CanTurn() const { return bCanTurn; }

	/**
	 * Works out what the tool points at, from a ray in world centimetres: the snapped piece and whether it
	 * fits and can be paid, or the piece to remove and what comes back. TickComponent calls it every frame
	 * with the player's view.
	 */
	void UpdateAim(const FVector& Start, const FVector& Direction);

	/** Places the candidate piece, or removes the targeted one. True if something changed. Placing starts a row. */
	bool PrimaryAction();

	/**
	 * Works out the rest of the row that PrimaryAction began, up to where the ray points: every place in the
	 * line that is free, as far as the goods go. If the first piece took the place of a wall, the row takes
	 * that of the others of its kind too, but of no other: no door goes by the way. TickComponent calls it
	 * while the button stays down. If the ray points nowhere useful, the row stays as it was.
	 */
	void ContinueRow(const FVector& Start, const FVector& Direction);
	/** Builds the row as it was shown last. Returns the number of pieces. */
	int32 FinishRow();
	/** Forgets the row; its first piece stays. */
	void EndRow();
	bool IsLayingRow() const { return bRow; }
	/** The pieces that letting go of the button would build. */
	const TArray<FAAPiece>& GetRow() const { return Row; }

	/** Opens or closes the door the ray points at (any slot, also with the tool put away). True if a door was toggled. */
	bool Interact(const FVector& Start, const FVector& Direction);

	bool HasCandidate() const { return bHasCandidate; }
	bool IsCandidateValid() const { return bHasCandidate && bCandidateValid; }
	const FAAPiece& GetCandidate() const { return Candidate; }
	/** Why there is no place, why the candidate is blocked, or what is missing to pay for it. Empty if it can be placed. */
	const FString& GetBlockedReason() const { return BlockedReason; }
	/** True while the aim rests on the piece that was placed last and no other fits there: that its place is taken is no news. */
	bool IsOnLastPlaced() const { return bOnLastPlaced && !bCandidateValid; }
	/** How the piece in the hand is paid for: where it would stand, or if there is no place, where the player is. */
	const FAAPayment& GetPayment() const { return Payment; }
	/** What the row costs all together, or without a row the piece in the hand. */
	const FAAPayment& GetCost() const { return Row.Num() > 0 ? RowCost : Payment; }
	/**
	 * What is worth knowing though it stops nobody. Of a place: "in place of the timber wall", "on the snow". Of a
	 * piece that would be removed: "Opens the room (45 °C) to the outside". Empty if there is nothing.
	 */
	const FText& GetRemark() const { return Remark; }
	/** True if the remark is a mere fact, no warning: a machine on the snow works as one on a floor does. */
	bool IsRemarkIdle() const { return bRemarkIdle; }

	/** Id of the piece the remover points at, or 0. */
	int32 GetRemoveTargetId() const { return RemoveTargetId; }
	/** What removing that piece would give back. */
	const FAARefund& GetRefund() const { return Refund; }

	/**
	 * What the tool shows in the world: in green the piece in the hand where it fits, or the row that is
	 * being laid; in red the piece in the hand where it doesn't, or the one that would be removed.
	 */
	void GetGhost(TArray<FAAPiece>& OutGreen, TArray<FAAPiece>& OutRed) const;
	/** Ghost parts shown right now. */
	int32 GetVisibleGhostParts() const;
	/** True if the ghost is shown in the "fits" colour. */
	bool IsGhostGreen() const { return bGhostGreen; }
	/** The place in front of the arrow that marks a machine's front, in world centimetres. False if there is none. */
	bool GetFrontMark(FVector& OutAt) const;

	/**
	 * Snapping: where a piece of this type goes when the crosshair hits a surface at HitPointCm with the
	 * given normal. Everything lands on the 1 m grid. Returns false if no placement makes sense.
	 *  - A foundation is centred on the crosshair; near another one it goes on in its rows, and so it does up to
	 *    1.5 m past the place where it joins.
	 *  - A wall aimed at a foundation takes its nearest edge and faces outwards, and so it does up to 1.5 m before
	 *    an edge without a wall; aimed at a wall it takes that one's place; elsewhere it lies on the nearest grid
	 *    line across the direction given by Rotation.
	 *  - A roof goes over the foundation that is aimed at, at the top of the walls around it.
	 *  - A machine or store stands with its middle under the crosshair, or right against the wall or
	 *    machine that is aimed at.
	 * HitId is the piece that was hit, if that is known already.
	 */
	static bool ComputePlacement(EAAPieceType Type, uint8 Rotation, const FVector& HitPointCm, const FVector& HitNormal,
		const UAABuildSubsystem* Build, FAAPiece& OutPiece, int32 HitId = 0);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** The player's view ray; false if there is no pawn. */
	bool GetViewRay(FVector& OutStart, FVector& OutDirection) const;
	/** What one sees along the ray within reach; of a machine, the side of its cells that one looks at. */
	bool TraceAim(const FVector& Start, const FVector& Direction, FAASight& OutSight) const;
	/** ComputePlacement for a ray, which also finds places where there is nothing to hit yet: walls and roofs in the air. */
	bool FindPlacement(EAAPieceType Type, uint8 InRotation, const FVector& Start, const FVector& Direction, const FAASight* Hit, FAAPiece& OutPiece) const;
	/** Whether the candidate can be placed and paid, and if not, why. Promised as for UAAEconomySubsystem::PlanPayment. */
	void JudgeCandidate(const TMap<int32, FAAGoods>* Promised = nullptr);
	/** Adds to the remark that the candidate's place can't be seen: a roof goes far above the wall or the floor one aims at. */
	void RemarkIfOutOfView();
	/** Builds the candidate. */
	bool PlaceCandidate();
	/** Where the ray points, counted in pieces from the first of the row. */
	bool FindRowOffset(const FVector& Start, const FVector& Direction, FIntVector& OutPieces) const;

	/** True if the piece's shape overlaps the player's capsule. */
	bool OverlapsPlayer(const FAAPiece& Piece) const;
	bool IsButtonDown() const;
	void ClearAim();
	void UpdateGhost();
	void HideGhost();
	/** The Index-th of a list of ghost components, made when it is first needed. */
	UStaticMeshComponent* GetGhostComponent(TArray<TObjectPtr<UStaticMeshComponent>>& List, int32 Index);

	/** What is in the hand. */
	EAAPieceType Selected = EAAPieceType::Count;
	bool bRemoving = false;
	uint8 Rotation = 0;
	bool bCanTurn = false;

	bool bHasCandidate = false;
	bool bCandidateValid = false;
	FAAPiece Candidate;
	FString BlockedReason;
	FText Remark;
	bool bRemarkIdle = false;
	FAAPayment Payment;
	/** The player's view when his aim was looked at last. */
	FRay View;
	/** The piece placed last, until the aim leaves it. Its id is 0 if there is none. */
	FAAPiece LastPlaced;
	/** The view with which it was placed. */
	FRay LastPlacedView;
	/** The aim, as it was looked at last, rests on it. */
	bool bOnLastPlaced = false;
	int32 RemoveTargetId = 0;
	FAARefund Refund;
	/** The world's time from which on a click removes the next piece. */
	double NextRemovalAt = 0.0;
	/** And from which on it places the next one, if the view has not moved since the last. */
	double NextPlacingAt = 0.0;

	/** The row being laid: its first piece, which stands already, and the others. */
	bool bRow = false;
	FAAPiece RowFirst;
	TArray<FAAPiece> Row;
	FAAPayment RowCost;
	/** The first piece stands at a foundation: so must the others. */
	bool bRowOnFoundation = false;
	/** The kind of wall or roof whose place the first piece took: the others may too. Count if its place was free. */
	EAAPieceType RowReplaces = EAAPieceType::Count;
	/** How long the button has been down. */
	double RowSeconds = 0.0;

	bool bGhostGreen = false;

	UPROPERTY(Transient)
	TObjectPtr<AActor> GhostActor;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> GhostParts;

	/** The arrow on the floor before a machine's front. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> FrontParts;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GreenMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RedMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FrontMaterial;
};
