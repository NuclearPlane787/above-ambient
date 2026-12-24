#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "AABuildSubsystem.generated.h"

class AAAPieceRenderer;

enum class EAAPieceChange : uint8
{
	Added,
	Removed,
	DoorToggled,
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FAAOnPieceChanged, const FAAPiece& /*Piece*/, EAAPieceChange /*Change*/);

/**
 * The one manager of placed pieces. Pieces are plain data in an array; none of them is an Actor and
 * none ticks. One renderer actor draws them all as instanced meshes and gives them collision.
 *
 * The heat bridge listens to OnPieceChanged and mirrors the pieces into the sim.
 */
UCLASS()
class ABOVEAMBIENT_API UAABuildSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

	/**
	 * The part of the grid that can be built on: the box the heat sim covers, 128 x 128 m around the
	 * world origin and 30 m up, plus the top layer of the ground for foundations.
	 */
	static FAAGridBox GetBuildArea();

	/**
	 * Why a piece can't stand there, in a few words for the player; empty if it can.
	 *
	 * Walls and roofs lie on cell faces: no two of a kind on the same face, and none through the inside
	 * of a machine, a store, the board or each other (two walls may cross). A machine may stand right
	 * against a wall on either side of it. Foundations lie on the ground, at z = 0; machines, stores and
	 * the board stand on the ground or on foundations.
	 */
	FText GetRefusal(const FAAPiece& Piece) const;

	/** Whether the piece may be placed. If not, OutReason (optional) gets the words of GetRefusal. */
	bool CanPlace(const FAAPiece& Piece, FString* OutReason = nullptr) const;

	/**
	 * How high a machine, a store or the board stands, in metres: on a foundation's top if there is one
	 * under all of its footprint, else on the ground.
	 */
	double GetStandingHeight(const FAAPiece& Piece) const;

	/** Places a piece if CanPlace allows it. Returns its id (1 and up), or 0 if it was refused. */
	int32 PlacePiece(const FAAPiece& Piece, FString* OutReason = nullptr);

	bool RemovePiece(int32 Id);
	void RemoveAllPieces();

	/** Opens or shuts the door or vent of a piece. False if the piece has none. */
	bool SetDoorOpen(int32 Id, bool bOpen);

	const TArray<FAAPiece>& GetPieces() const { return Pieces; }
	const FAAPiece* FindPiece(int32 Id) const;
	int32 CountPieces(EAAPieceType Type) const;

	/**
	 * The first piece a ray hits, tested against the pieces' gray-box shapes. Start and direction
	 * are in world centimetres. Returns the piece id, or 0. OutDistance (optional) is in centimetres.
	 * With bDoorwaysCount an open doorway counts as part of its wall, so a door can be found by
	 * pointing through it.
	 */
	int32 PickPiece(const FVector& RayStart, const FVector& RayDirection, double MaxDistance, double* OutDistance = nullptr, bool bDoorwaysCount = false) const;

	/**
	 * The field station: a small hut with the store in its middle and the notice board in the corner to
	 * the left of the door. Origin is the lowest corner of its 4 x 4 m footprint. What is left free is a
	 * way of 1 m round the store: no furnace fits in, so none finds a ready-made shelter here. Returns
	 * the number of pieces placed (8 if nothing was in the way).
	 */
	int32 PlaceFieldStation(const FIntVector& Origin);

	/** The piece ids of the field station's store and notice board, 0 while there is none. A saved game knows them again. */
	int32 GetStationStore() const { return IsPieceOfType(StationStoreId, EAAPieceType::Store) ? StationStoreId : 0; }
	int32 GetStationBoard() const { return IsPieceOfType(StationBoardId, EAAPieceType::Board) ? StationBoardId : 0; }

	/** A small closed hut on one foundation: 1 foundation, 4 walls (door on -X), 1 roof. Returns pieces placed. */
	int32 PlaceSmallHut(const FIntVector& Origin, int32* OutDoorId = nullptr);

	// ---- Save and load ----

	/** Version written into save files. Load refuses anything else. */
	static constexpr int32 SaveVersion = 1;

	/**
	 * The placed pieces as JSON text: type, grid position, rotation and door state of each, in the
	 * order they were placed. Temperatures are not saved: after a load the sim starts the pieces at
	 * ambient.
	 */
	FString SavePiecesToString() const;

	/**
	 * Replaces every placed piece with the ones in the text. The text is checked as a whole first: if
	 * it is not a save of this version, or any entry is malformed, nothing changes, false is returned
	 * and OutError says why. A well-formed piece that does not fit (outside the build area, in the
	 * way of an earlier one) is left out and counted in OutSkipped.
	 */
	bool LoadPiecesFromString(const FString& Text, FString& OutError, int32* OutSkipped = nullptr);

	bool SavePiecesToFile(const FString& Path, FString& OutError) const;
	bool LoadPiecesFromFile(const FString& Path, FString& OutError, int32* OutSkipped = nullptr);

	/** Where F6 saves and F7 loads: <project>/Saved/SaveGames/pieces.json, or the path given with -AAQuickSave= (harness runs). */
	static FString GetQuickSavePath();

	/** Called after every change, with the piece as it is now (or was, when removed). */
	FAAOnPieceChanged OnPieceChanged;

	/** Counts up with every change. */
	uint32 GetRevision() const { return Revision; }

	/** Draws nothing and makes no renderer actor while off. For tests that only need the data. */
	void SetVisualsEnabled(bool bEnabled);

	/**
	 * Between Begin and End the drawn pieces are not rebuilt after every change, only once at the
	 * End: for placing or removing many pieces in one go (loading a save, the field station hut).
	 * The data, and so the heat sim, change at once as always. Calls may be nested.
	 */
	void BeginVisualsBatch();
	void EndVisualsBatch();

private:
	void RefreshVisuals();
	bool IsPieceOfType(int32 Id, EAAPieceType Type) const;

	TArray<FAAPiece> Pieces;
	int32 NextId = 1;
	int32 StationStoreId = 0;
	int32 StationBoardId = 0;
	uint32 Revision = 0;
	bool bVisualsEnabled = true;
	int32 VisualsBatchDepth = 0;
	bool bVisualsDirty = false;

	UPROPERTY(Transient)
	TObjectPtr<AAAPieceRenderer> Renderer;
};
