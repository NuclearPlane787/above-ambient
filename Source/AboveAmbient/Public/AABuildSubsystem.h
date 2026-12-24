#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "AABuildSubsystem.generated.h"

class AAAMachineRenderer;
class AAAPieceRenderer;
class FJsonObject;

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
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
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
	 * The piece one points at: the first whose gray-box shape the ray hits. Machines, stores and the board
	 * are a little smaller than their cells. Pointing past the edge of one of them, but through its cells,
	 * still means it, unless one sees another of them there, a door or a vent. Start and direction are in
	 * world centimetres. Returns the piece id, or 0. OutDistance (optional) is in centimetres.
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

	// ---- Save and load: the section "pieces" of a saved game ----

	/** What the section holds. Piece ids are kept, because other sections speak of them, and new ids go on after them. */
	struct FSavedPieces
	{
		TArray<FAAPiece> Pieces;
		int32 NextId = 1;
		int32 StationStoreId = 0;
		int32 StationBoardId = 0;
	};
	/** Reads the section. False, with the reason, if anything in it is malformed or two pieces are in each other's way. */
	static bool ReadSaved(const FJsonObject& Saved, FSavedPieces& Out, FString& OutError);

	/**
	 * True while a saved game's pieces take the place of the present ones. OnPieceChanged tells of each as
	 * always; who has a section of his own in the saved game (the sim) may wait for that instead.
	 */
	bool IsLoading() const { return bLoading; }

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

	/** Draws the machines and stores with their models. Null without Content/Machines, and before the first piece is drawn. */
	AAAMachineRenderer* GetMachineRenderer() const { return MachineRenderer; }

private:
	void RefreshVisuals();
	/** After each step of the sim: what it says about each machine becomes its frost, glow, speed and filling. */
	void StepMachineLooks(double SimSeconds);
	bool IsPieceOfType(int32 Id, EAAPieceType Type) const;
	static FText GetRefusalAmong(const FAAPiece& Piece, const TArray<FAAPiece>& Others);
	TSharedRef<FJsonObject> Save() const;
	void Load(const FSavedPieces& Saved);

	TArray<FAAPiece> Pieces;
	int32 NextId = 1;
	int32 StationStoreId = 0;
	int32 StationBoardId = 0;
	uint32 Revision = 0;
	bool bVisualsEnabled = true;
	int32 VisualsBatchDepth = 0;
	bool bVisualsDirty = false;
	bool bLoading = false;

	UPROPERTY(Transient)
	TObjectPtr<AAAPieceRenderer> Renderer;
	UPROPERTY(Transient)
	TObjectPtr<AAAMachineRenderer> MachineRenderer;
	/** What stands there at the first step of the sim, or comes from a save, has stood there for long: no frost has to grow on it first. */
	bool bSettleMachineLooks = true;
};
