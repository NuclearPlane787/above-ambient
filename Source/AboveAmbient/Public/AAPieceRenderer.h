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
 * colour, using the engine's basic cube and cylinder. It never ticks. The build subsystem owns the
 * data and calls Rebuild after each change.
 */
UCLASS(NotPlaceable)
class ABOVEAMBIENT_API AAAPieceRenderer : public AActor
{
	GENERATED_BODY()

public:
	AAAPieceRenderer();

	/** Replaces everything drawn with the given pieces. */
	void Rebuild(const TArray<FAAPiece>& Pieces);

	int32 GetInstanceCount() const;
	/** Glow lights shown right now: one per stove and bloomery. */
	int32 GetGlowLightCount() const;

	/** The engine's basic shape for a part mesh, and the transform that fits it to a part's box. */
	static UStaticMesh* LoadPartMesh(EAAPartMesh Mesh);
	static FTransform PartTransform(const FAAPiecePart& Part);
	/** The flat colour of a look. Placeholder colours. */
	static FLinearColor LookColor(EAAPartLook Look);
	/** The project's flat material (Content/Materials/M_AA_Flat), or the engine's basic material if it is missing. */
	static UMaterialInterface* LoadFlatMaterial();

private:
	UInstancedStaticMeshComponent* GetOrCreateComponent(EAAPartMesh Mesh, EAAPartLook Look);

	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<UInstancedStaticMeshComponent>> Components;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

	/** One warm light per stove and bloomery, so a closed hut is not pitch dark. Reused between rebuilds. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> GlowLights;
};
