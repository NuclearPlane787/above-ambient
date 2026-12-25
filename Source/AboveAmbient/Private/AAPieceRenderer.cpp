#include "AAPieceRenderer.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

AAAPieceRenderer::AAAPieceRenderer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;  // Rebuild switches it on when a door starts to move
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

FTransform AAAPieceRenderer::SwungTransform(const FAAPiecePart& ShutPart, double Open)
{
	// Slow at both ends of the way.
	FTransform Swing = AABuild::SwingOf(ShutPart, FMath::SmoothStep(0.0, 1.0, Open));
	Swing.SetTranslation(AABuild::GridToWorld(Swing.GetTranslation()));
	return PartTransform(ShutPart) * Swing;
}

FLinearColor AAAPieceRenderer::LookColor(EAAPartLook Look)
{
	// PLACEHOLDER colours.
	switch (Look)
	{
	case EAAPartLook::Foundation: return FLinearColor(0.30f, 0.30f, 0.31f);
	case EAAPartLook::Wall: return FLinearColor(0.24f, 0.17f, 0.115f);
	case EAAPartLook::Roof: return FLinearColor(0.12f, 0.10f, 0.085f);
	case EAAPartLook::Door: return FLinearColor(0.12f, 0.055f, 0.032f);
	case EAAPartLook::Machine: return FLinearColor(0.06f, 0.06f, 0.07f);
	case EAAPartLook::Brick: return FLinearColor(0.25f, 0.085f, 0.055f);
	case EAAPartLook::Floor: return FLinearColor(0.19f, 0.155f, 0.12f);
	case EAAPartLook::Frame: return FLinearColor(0.09f, 0.062f, 0.043f);
	case EAAPartLook::Metal: return FLinearColor(0.10f, 0.10f, 0.11f);
	case EAAPartLook::Paper: return FLinearColor(0.75f, 0.71f, 0.60f);
	case EAAPartLook::Ink: return FLinearColor(0.025f, 0.028f, 0.045f);
	case EAAPartLook::Lamp: return FLinearColor(4.0f, 2.3f, 0.9f);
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

UMaterialInterface* AAAPieceRenderer::LoadLookMaterial(EAAPartLook Look)
{
	const TCHAR* Path = nullptr;
	switch (Look)
	{
	case EAAPartLook::Wall:
	case EAAPartLook::Roof:
	case EAAPartLook::Floor:
		Path = TEXT("/Game/Materials/M_AA_Timber.M_AA_Timber");
		break;
	case EAAPartLook::Brick:
		Path = TEXT("/Game/Materials/M_AA_Brick.M_AA_Brick");
		break;
	case EAAPartLook::Lamp:
		Path = TEXT("/Game/Materials/M_AA_Glow.M_AA_Glow");
		break;
	default:
		break;
	}
	UMaterialInterface* Material = Path ? LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
	return Material ? Material : LoadFlatMaterial();
}

UInstancedStaticMeshComponent* AAAPieceRenderer::GetOrCreateComponent(int32 Key)
{
	if (TObjectPtr<UInstancedStaticMeshComponent>* Found = Components.Find(Key))
	{
		return *Found;
	}
	const EUse Use = static_cast<EUse>(Key / 65536);
	const EAAPartMesh Mesh = static_cast<EAAPartMesh>((Key / 256) & 255);
	const EAAPartLook Look = static_cast<EAAPartLook>(Key & 255);

	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(LoadPartMesh(Mesh));
	Component->SetCollisionProfileName(Use == EUse::Solid || Use == EUse::Blocker ? TEXT("BlockAll") : TEXT("NoCollision"));
	Component->SetCanEverAffectNavigation(false);
	Component->SetupAttachment(RootComponent);

	// Frames and handles cast no shadows: they lie on what does, and the lantern's own would cut its light up.
	Component->SetCastShadow(Use == EUse::Solid || Use == EUse::Moving);
	if (Use == EUse::Blocker)
	{
		Component->SetVisibility(false);
	}
	else if (UMaterialInterface* Base = LoadLookMaterial(Look))
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetVectorParameterValue(TEXT("Color"), LookColor(Look));
		Material->SetScalarParameterValue(TEXT("Roughness"), Look == EAAPartLook::Machine || Look == EAAPartLook::Metal ? 0.55f : 0.9f);
		// The floor shows the metre grid that machines stand on.
		Material->SetScalarParameterValue(TEXT("CellLines"), Look == EAAPartLook::Floor ? 1.0f : 0.0f);
		Materials.Add(Material);
		Component->SetMaterial(0, Material);
	}

	Component->RegisterComponent();
	Components.Add(Key, Component);
	return Component;
}

void AAAPieceRenderer::Rebuild(const TArray<FAAPiece>& Pieces, const TSet<int32>& DrawnAsModels)
{
	// Gather what each component should draw, then change only the components that differ.
	TMap<int32, TArray<FTransform>> Wanted;
	Movers.Reset();
	TMap<int32, FSwing> Before = MoveTemp(Swings);
	Swings.Reset();
	bool bAnyOnItsWay = false;

	TArray<FAAPiecePart> Parts;
	for (const FAAPiece& Piece : Pieces)
	{
		if (DrawnAsModels.Contains(Piece.Id))
		{
			continue;
		}
		FSwing Swing;
		if (AABuild::HasOpening(Piece.Type))
		{
			// A piece that is new here stands as it is; one that was here before moves to where it should be.
			const FSwing* Was = Before.Find(Piece.Id);
			Swing.Goal = Piece.bDoorOpen ? 1.0 : 0.0;
			Swing.Now = Was ? Was->Now : Swing.Goal;
			bAnyOnItsWay |= Swing.Now != Swing.Goal;
			Swings.Add(Piece.Id, Swing);
		}

		FAAPiece Shut = Piece;
		Shut.bDoorOpen = false;
		for (const bool bTrim : { false, true })
		{
			if (bTrim)
			{
				AABuild::GetTrim(Shut, Parts);
			}
			else
			{
				AABuild::GetParts(Shut, Parts);
			}
			for (const FAAPiecePart& Part : Parts)
			{
				if (!Part.Moves())
				{
					Wanted.FindOrAdd(MakeKey(Part.Mesh, Part.Look, bTrim ? EUse::Trim : EUse::Solid)).Add(PartTransform(Part));
					continue;
				}
				FMover Mover;
				Mover.PieceId = Piece.Id;
				Mover.Key = MakeKey(Part.Mesh, Part.Look, EUse::Moving);
				Mover.ShutPart = Part;
				TArray<FTransform>& List = Wanted.FindOrAdd(Mover.Key);
				Mover.Instance = List.Add(SwungTransform(Part, Swing.Now));
				Movers.Add(Mover);
				// The open leaf of a door stops nobody: whoever stands at the wall where it comes to lie is not pushed away by it.
				if (!bTrim && !(Piece.Type == EAAPieceType::DoorWall && Swing.Goal > 0.0))
				{
					Wanted.FindOrAdd(MakeKey(Part.Mesh, EAAPartLook::Door, EUse::Blocker)).Add(SwungTransform(Part, Swing.Goal));
				}
			}
		}
	}

	for (const TPair<int32, TArray<FTransform>>& Pair : Wanted)
	{
		GetOrCreateComponent(Pair.Key);
	}
	static const TArray<FTransform> Nothing;
	for (TPair<int32, TObjectPtr<UInstancedStaticMeshComponent>>& Pair : Components)
	{
		UInstancedStaticMeshComponent* Component = Pair.Value;
		const TArray<FTransform>* Found = Wanted.Find(Pair.Key);
		const TArray<FTransform>& New = Found ? *Found : Nothing;
		TArray<FTransform>& Old = Drawn.FindOrAdd(Pair.Key);
		// New pieces come at the end of the list: then what is there already stays untouched.
		int32 Same = 0;
		while (Same < Old.Num() && Same < New.Num() && Old[Same].Equals(New[Same], 0.0))
		{
			++Same;
		}
		if (Same < Old.Num())
		{
			Component->ClearInstances();
			Same = 0;
		}
		if (Same < New.Num())
		{
			Component->AddInstances(TArray<FTransform>(New.GetData() + Same, New.Num() - Same), /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
		}
		Old = New;
	}

	PlaceGlowLights(Pieces, DrawnAsModels);
	SetActorTickEnabled(bAnyOnItsWay);
}

void AAAPieceRenderer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TSet<int32> Moved;
	bool bAnyOnItsWay = false;
	for (TPair<int32, FSwing>& Pair : Swings)
	{
		FSwing& Swing = Pair.Value;
		if (Swing.Now != Swing.Goal)
		{
			Swing.Now = FMath::FInterpConstantTo(Swing.Now, Swing.Goal, static_cast<double>(DeltaSeconds), 1.0 / SwingSeconds);
			Moved.Add(Pair.Key);
			bAnyOnItsWay |= Swing.Now != Swing.Goal;
		}
	}
	for (const FMover& Mover : Movers)
	{
		if (Moved.Contains(Mover.PieceId))
		{
			const FTransform Transform = SwungTransform(Mover.ShutPart, Swings[Mover.PieceId].Now);
			Components[Mover.Key]->UpdateInstanceTransform(Mover.Instance, Transform, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
			Drawn[Mover.Key][Mover.Instance] = Transform;
		}
	}
	SetActorTickEnabled(bAnyOnItsWay);
}

void AAAPieceRenderer::PlaceGlowLights(const TArray<FAAPiece>& Pieces, const TSet<int32>& DrawnAsModels)
{
	// The glow of each fire, and the lantern beside each door. PLACEHOLDER strengths, in candelas.
	// The lantern is the only light of a room by night, and its light doesn't fall off as a real one's does: that one
	// burned a white blot into the boards behind it, bleached what stood beside it and left the corners black. This
	// one is as strong at the wall as in the middle of the room, and spent at LanternReach.
	constexpr float LanternStrength = 0.08f;  // the engine's own measure for such a light: chosen by eye
	constexpr float LanternReach = 1200.0f;
	int32 LightIndex = 0;
	for (const FAAPiece& Piece : Pieces)
	{
		if (DrawnAsModels.Contains(Piece.Id))
		{
			continue;
		}
		FVector Place;
		float Strength = 0.0f;
		const bool bLantern = Piece.Type == EAAPieceType::DoorWall;
		const FLinearColor Color = bLantern ? FLinearColor(1.0f, 0.74f, 0.46f) : FLinearColor(1.0f, 0.55f, 0.22f);
		switch (Piece.Type)
		{
		case EAAPieceType::Stove: Place = AABuild::FromUnturned(Piece, FVector(0.25, 0.25, 1.05)); Strength = 8.0f; break;     // beside its flue
		case EAAPieceType::Bloomery: Place = AABuild::FromUnturned(Piece, FVector(1.0, 1.0, 3.25)); Strength = 30.0f; break;   // over its throat
		case EAAPieceType::Kiln: Place = AABuild::FromUnturned(Piece, FVector(1.5, 2.95, 1.0)); Strength = 12.0f; break;       // before its fire mouths
		case EAAPieceType::DoorWall:
			// Its light comes from a little before the lantern, so that it falls on the boards behind it too.
			Place = AABuild::GetLanternPlace(Piece) - FVector(AABuild::WallNormal(Piece.Rotation)) * 0.6;
			Strength = LanternStrength;
			break;
		default: continue;
		}
		if (!GlowLights.IsValidIndex(LightIndex))
		{
			UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetupAttachment(RootComponent);
			Light->SetLightFalloffExponent(2.0f);  // of a lantern
			Light->SetSourceRadius(12.0f);
			Light->SetCastShadows(true);
			// PLACEHOLDER: from so far away one sees the lantern, but not what it lights. There is one for every door.
			Light->MaxDrawDistance = 9000.0f;
			Light->MaxDistanceFadeRange = 2000.0f;
			Light->RegisterComponent();
			GlowLights.Add(Light);
		}
		UPointLightComponent* Light = GlowLights[LightIndex++];
		Light->SetWorldLocation(AABuild::GridToWorld(Place));
		Light->SetIntensityUnits(bLantern ? ELightUnits::Unitless : ELightUnits::Candelas);
		Light->SetUseInverseSquaredFalloff(!bLantern);
		Light->SetAttenuationRadius(bLantern ? LanternReach : 1500.0f);
		Light->SetLightColor(Color);
		Light->SetIntensity(Strength);
		Light->SetVisibility(true);
	}
	for (int32 Index = LightIndex; Index < GlowLights.Num(); ++Index)
	{
		GlowLights[Index]->SetVisibility(false);
	}
}

double AAAPieceRenderer::GetDrawnOpening(int32 PieceId) const
{
	const FSwing* Swing = Swings.Find(PieceId);
	return Swing ? Swing->Now : -1.0;
}

bool AAAPieceRenderer::IsSwinging(int32 PieceId) const
{
	const FSwing* Swing = Swings.Find(PieceId);
	return Swing && Swing->Now != Swing->Goal;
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
		Count += Pair.Value && static_cast<EUse>(Pair.Key / 65536) != EUse::Blocker ? Pair.Value->GetInstanceCount() : 0;
	}
	return Count;
}
