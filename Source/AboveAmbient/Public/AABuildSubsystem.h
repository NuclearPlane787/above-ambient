#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "AAGameViews.h"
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

/** The surface one sees along a ray, in world centimetres. */
struct FAASight
{
	FVector Point = FVector::ZeroVector;
	/** Out of the surface. A machine's surface faces every way. */
	FVector Normal = FVector::UpVector;
	double DistanceCm = 0.0;
	/** The machine or store it belongs to, if that is drawn by a model; 0 for the land and every other piece. */
	int32 MachineId = 0;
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
	virtual void PostInitialize() override;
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
	 *
	 * A wall or roof of another kind in exactly the same place is not in the way: it gives way (FindReplaced).
	 */
	FText GetRefusal(const FAAPiece& Piece) const;
	/** The wall or roof in whose place this piece would go, or null if the place is free or taken for good. */
	const FAAPiece* FindReplaced(const FAAPiece& Piece) const;

	/** Whether the piece may be placed. If not, OutReason (optional) gets the words of GetRefusal. */
	bool CanPlace(const FAAPiece& Piece, FString* OutReason = nullptr) const;

	/**
	 * How high a machine, a store or the board stands, in metres: on a foundation's top if there is one
	 * under all of its footprint, else on the ground.
	 */
	double GetStandingHeight(const FAAPiece& Piece) const;

	/**
	 * Places a piece if CanPlace allows it. Returns its id (1 and up), or 0 if it was refused. A wall or roof
	 * that gives way to it goes in the same move: the sim never sees a hole, and a warm room stays warm.
	 */
	int32 PlacePiece(const FAAPiece& Piece, FString* OutReason = nullptr);

	bool RemovePiece(int32 Id);
	void RemoveAllPieces();

	/** Opens or shuts the door or vent of a piece. False if the piece has none. */
	bool SetDoorOpen(int32 Id, bool bOpen);

	const TArray<FAAPiece>& GetPieces() const { return Pieces; }
	const FAAPiece* FindPiece(int32 Id) const;
	int32 CountPieces(EAAPieceType Type) const;

	// ---- What one looks at. The crosshair, E, the tools and the visor all ask here, and all by the same rule: what the
	// ---- eye sees counts. Of a machine that is the model's own triangles, not the boxes that stop a player.

	/** The surface that is seen along a ray, of the land or of a piece as it is drawn. False if there is none within MaxCm. */
	bool See(const FVector& RayStart, const FVector& RayDirection, double MaxCm, FAASight& Out, const AActor* Ignored = nullptr) const;

	/**
	 * The piece one sees there: the first along the ray, if the land doesn't hide it. Where one sees none, a
	 * machine through whose open middle one looks. Of a machine that is drawn as gray boxes its cells count too,
	 * also where one sees a bare wall or a floor behind them. Returns the piece id, or 0. OutDistance
	 * (optional) is in centimetres.
	 */
	int32 PickPiece(const FVector& RayStart, const FVector& RayDirection, double MaxDistance, double* OutDistance = nullptr) const;

	/**
	 * What E would use there: a machine, a store, the board, or a wall or roof with a door or vent; 0 for none.
	 * First comes what one sees under the crosshair, of a wall only its door or vent. Where that is a bare wall,
	 * a floor, the land or nothing, what the crosshair is in or at counts: an open door or vent (but not the
	 * doorway one stands in), a machine's open middle, what is at most FrameMetres beside a door or vent, and
	 * a machine that is only a hand's breadth beside the crosshair.
	 */
	int32 PickForUse(const FVector& RayStart, const FVector& RayDirection, double MaxDistance) const;
	static constexpr double FrameMetres = 0.3;
	/** The open door in whose doorway somebody stands who has his eye here; 0 if there is none. Its leaf can't shut without going through him. */
	int32 FindDoorwayAround(const FVector& Eye) const;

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
		/** By piece id. A save from before they were in it has none. */
		TMap<int32, FAASlowLook> SlowLooks;
	};
	/** Reads the section. False, with the reason (as in FAASaveSection::Check), if anything in it is malformed or two pieces are in each other's way. */
	static bool ReadSaved(const FJsonObject& Saved, FSavedPieces& Out, FString& OutError, FText* OutToPlayer = nullptr);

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
	/** What a ray meets, each with its distance in metres. */
	struct FMeeting
	{
		/** What is seen: the first surface. A thing is what E can use: a machine, a store, the board, the leaf of a door. */
		int32 SeenId = 0;
		double SeenT = 0.0;
		bool bThing = false;
		/** The cells of a machine that is drawn as gray boxes. */
		int32 CellsId = 0;
		double CellsT = 0.0;
		/** The machines drawn by models through whose cells it goes; the seen one is not among them. */
		TArray<TPair<double, int32>, TInlineAllocator<8>> Through;
		/** The hole of a door or vent. */
		int32 HoleId = 0;
		double HoleT = 0.0;
		/** The wall around a door or vent. */
		int32 FrameId = 0;
		double FrameT = 0.0;
	};
	FMeeting Meet(const FVector& RayStart, const FVector& Direction, double MaxDistance) const;
	/** The first machine through whose open middle the ray goes, before what is seen; 0 if there is none. */
	int32 FindAround(const FVector& RayStart, const FVector& Direction, const FMeeting& Met, double& OutT) const;

	void RefreshVisuals();
	/** After each step of the sim: what it says about each machine becomes its frost, glow, speed and filling. */
	void StepMachineLooks(double SimSeconds);
	/** Frost and fire of a machine or store that is put up now. */
	void BeginLook(const FAAPiece& Piece);
	bool IsPieceOfType(int32 Id, EAAPieceType Type) const;
	/** Without bGivesWay a wall is in the way of every other one, as in a saved game. */
	static FText GetRefusalAmong(const FAAPiece& Piece, const TArray<FAAPiece>& Others, bool bGivesWay);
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
	/**
	 * Frost and fire of the machines and stores, by piece id, whether they are drawn or not: a save holds them. One that
	 * has no entry has stood there for long, and with the next step has at once all that its temperature calls for.
	 */
	TMap<int32, FAASlowLook> SlowLooks;
	/** What stands there at the first step of the sim, or comes from a save, runs at its speed and is filled from the first moment. */
	bool bShowLooksAtOnce = true;
};
