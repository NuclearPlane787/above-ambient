#include "AAPieceRenderer.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

AAAPieceRenderer::AAAPieceRenderer()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

UStaticMesh* AAAPieceRenderer::LoadPartMesh(EAAPartMesh Mesh)
{
	// Engine basic shapes: 1 m across, centred on their origin.
	return Mesh == EAAPartMesh::Cylinder
		? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))
		: LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
}

FTransform AAAPieceRenderer::PartTransform(const FAAPiecePart& Part)
{
	const FVector Center = AABuild::GridToWorld((Part.Min + Part.Max) * 0.5);
	const FVector SizeMetres = Part.Max - Part.Min;  // the basic shapes are 1 m, so metres are the scale
	return FTransform(FQuat::Identity, Center, SizeMetres);
}

FLinearColor AAAPieceRenderer::LookColor(EAAPartLook Look)
{
	// PLACEHOLDER gray-box colours.
	switch (Look)
	{
	case EAAPartLook::Foundation: return FLinearColor(0.30f, 0.30f, 0.31f);
	case EAAPartLook::Wall: return FLinearColor(0.48f, 0.49f, 0.50f);
	case EAAPartLook::Roof: return FLinearColor(0.20f, 0.21f, 0.23f);
	case EAAPartLook::Door: return FLinearColor(0.36f, 0.30f, 0.24f);
	case EAAPartLook::Machine: return FLinearColor(0.06f, 0.06f, 0.07f);
	case EAAPartLook::Brick: return FLinearColor(0.32f, 0.14f, 0.10f);
	default: return FLinearColor::Gray;
	}
}

UMaterialInterface* AAAPieceRenderer::LoadFlatMaterial()
{
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_AA_Flat.M_AA_Flat"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Material == nullptr)
	{
		Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	return Material;
}

UInstancedStaticMeshComponent* AAAPieceRenderer::GetOrCreateComponent(EAAPartMesh Mesh, EAAPartLook Look)
{
	const int32 Key = static_cast<int32>(Mesh) * 256 + static_cast<int32>(Look);
	if (TObjectPtr<UInstancedStaticMeshComponent>* Found = Components.Find(Key))
	{
		return *Found;
	}

	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(LoadPartMesh(Mesh));
	Component->SetCollisionProfileName(TEXT("BlockAll"));
	Component->SetCanEverAffectNavigation(false);
	Component->SetupAttachment(RootComponent);

	if (UMaterialInterface* Base = LoadFlatMaterial())
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), LookColor(Look));
		Material->SetScalarParameterValue(TEXT("Roughness"), Look == EAAPartLook::Machine ? 0.55f : 0.9f);
		Materials.Add(Material);
		Component->SetMaterial(0, Material);
	}

	Component->RegisterComponent();
	Components.Add(Key, Component);
	return Component;
}

void AAAPieceRenderer::Rebuild(const TArray<FAAPiece>& Pieces)
{
	// Gather the transforms per component first, then replace each component's instances in one go.
	TMap<int32, TArray<FTransform>> Transforms;
	TArray<FAAPiecePart> Parts;
	for (const FAAPiece& Piece : Pieces)
	{
		AABuild::GetParts(Piece, Parts);
		for (const FAAPiecePart& Part : Parts)
		{
			const int32 Key = static_cast<int32>(Part.Mesh) * 256 + static_cast<int32>(Part.Look);
			Transforms.FindOrAdd(Key).Add(PartTransform(Part));
			GetOrCreateComponent(Part.Mesh, Part.Look);
		}
	}

	// The fire's glow: one light per machine, above its body. PLACEHOLDER strengths.
	int32 LightIndex = 0;
	for (const FAAPiece& Piece : Pieces)
	{
		if (!AABuild::IsMachine(Piece.Type))
		{
			continue;
		}
		if (!GlowLights.IsValidIndex(LightIndex))
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetupAttachment(RootComponent);
			Light->IntensityUnits = ELightUnits::Candelas;
			Light->SetLightColor(FLinearColor(1.0f, 0.55f, 0.22f));
			Light->SetAttenuationRadius(1500.0f);
			Light->SetSourceRadius(12.0f);
			Light->SetCastShadows(true);
			Light->RegisterComponent();
			GlowLights.Add(Light);
		}
		UPointLightComponent* Light = GlowLights[LightIndex++];
		const bool bStove = Piece.Type == EAAPieceType::Stove;
		// Beside the stove's flue, just above its body; above the bloomery's throat.
		const FVector At = FVector(Piece.Origin) + (bStove ? FVector(0.25, 0.25, 1.05) : FVector(1.0, 1.0, 3.25));
		Light->SetWorldLocation(AABuild::GridToWorld(At));
		Light->SetIntensity(bStove ? 8.0f : 30.0f);
		Light->SetVisibility(true);
	}
	for (int32 Index = LightIndex; Index < GlowLights.Num(); ++Index)
	{
		GlowLights[Index]->SetVisibility(false);
	}

	for (TPair<int32, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Components)
	{
		UInstancedStaticMeshComponent* Component = Pair.Value;
		Component->ClearInstances();
		if (const TArray<FTransform>* List = Transforms.Find(Pair.Key))
		{
			Component->AddInstances(*List, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
		}
	}
}

int32 AAAPieceRenderer::GetGlowLightCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<UPointLightComponent>& Light : GlowLights)
	{
		Count += Light && Light->IsVisible() ? 1 : 0;
	}
	return Count;
}

int32 AAAPieceRenderer::GetInstanceCount() const
{
	int32 Count = 0;
	for (const TPair<int32, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Components)
	{
		Count += Pair.Value ? Pair.Value->GetInstanceCount() : 0;
	}
	return Count;
}
