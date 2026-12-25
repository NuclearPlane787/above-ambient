#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "GameFramework/Actor.h"
#include "AAPieceRenderer.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;

/**
 * Draws every placed piece and gives it collision: one instanced mesh component per shape and
 * look, using the engine's basic cube and cylinder. The build subsystem owns the data and calls
 * Rebuild after each change; only what differs from what is drawn is touched.
 *
 * It ticks only while a door or a vent is on its way. What one walks into is where the leaf will be
 * from the moment it starts to move, so an opened door lets one through at once. The leaf of an open door lies
 * flat against the wall outside and is in nobody's way: it has no collision there.
 */
UCLASS(NotPlaceable)
class ABOVEAMBIENT_API AAAPieceRenderer : public AActor
{
	GENERATED_BODY()

public:
	AAAPieceRenderer();

	/** How long a door or a vent takes to open or shut. */
	static constexpr double SwingSeconds = 0.5;

	virtual void Tick(float DeltaSeconds) override;

	/** Replaces everything drawn with the given pieces, but for those that the machine renderer draws and lights. */
	void Rebuild(const TArray<FAAPiece>& Pieces, const TSet<int32>& DrawnAsModels = TSet<int32>());

	/** Drawn shapes, not counting the invisible ones that only stop things. */
	int32 GetInstanceCount() const;
	/** Glow lights shown right now: one per stove, bloomery and kiln, and one per door (its lantern). */
	int32 GetGlowLightCount() const;
	/** How far a piece's door or vent stands open in the picture, 0 to 1. -1 if the piece has none. */
	double GetDrawnOpening(int32 PieceId) const;
	/** While a piece's door or vent is on its way to where it belongs. */
	bool IsSwinging(int32 PieceId) const;

	/** The engine's basic shape for a part mesh, and the transform that fits it to a part's box. */
	static UStaticMesh* LoadPartMesh(EAAPartMesh Mesh);
	static FTransform PartTransform(const FAAPiecePart& Part);
	/** The colour of a look. Placeholder colours. */
	static FLinearColor LookColor(EAAPartLook Look);
	/** The project's flat material (Content/Materials/M_AA_Flat), or the engine's basic material if it is missing. */
	static UMaterialInterface* LoadFlatMaterial();
	/** The material a look is drawn in: boards, bricks, or the flat one. */
	static UMaterialInterface* LoadLookMaterial(EAAPartLook Look);

private:
	/** What a component is there for. */
	enum class EUse : uint8
	{
		Solid,    // seen, and in the way
		Trim,     // only seen
		Moving,   // only seen: parts of doors and vents, placed one by one while they turn
		Blocker,  // only in the way: the same parts, where they are going to be
	};
	static int32 MakeKey(EAAPartMesh Mesh, EAAPartLook Look, EUse Use) { return static_cast<int32>(Use) * 65536 + static_cast<int32>(Mesh) * 256 + static_cast<int32>(Look); }
	UInstancedStaticMeshComponent* GetOrCreateComponent(int32 Key);

	/** Transform of a moving part of a shut piece while the piece stands open by this share. */
	static FTransform SwungTransform(const FAAPiecePart& ShutPart, double Open);

	void PlaceGlowLights(const TArray<FAAPiece>& Pieces, const TSet<int32>& DrawnAsModels);

	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<UInstancedStaticMeshComponent>> Components;
	/** What each component draws now, in the order of its instances. */
	TMap<int32, TArray<FTransform>> Drawn;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

	/** One warm light per piece with a fire or a lantern, so a closed hut is not pitch dark. Reused between rebuilds. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> GlowLights;

	/** A door or vent: how far open it is drawn, and where it is going. */
	struct FSwing
	{
		double Now = 0.0;
		double Goal = 0.0;
	};
	TMap<int32, FSwing> Swings;  // by piece id
	struct FMover
	{
		int32 PieceId = 0;
		int32 Key = 0;
		int32 Instance = 0;
		FAAPiecePart ShutPart;
	};
	TArray<FMover> Movers;
};
