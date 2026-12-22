#include "AABuildToolComponent.h"

#include "AABuildSubsystem.h"
#include "AAGameSettings.h"
#include "AAPieceRenderer.h"
#include "AAPlayerCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	/** How close to a foundation's footprint (metres) the crosshair must be for a wall to take one of its edges. */
	constexpr double EdgeSnapReach = 0.5;

	/** Distance in the ground plane from a point to a foundation's footprint; 0 inside it. */
	double DistanceToFootprint(const FAAPiece& Foundation, const FVector& P)
	{
		const double DX = FMath::Max3(Foundation.Origin.X - P.X, 0.0, P.X - (Foundation.Origin.X + AABuild::FoundationSize));
		const double DY = FMath::Max3(Foundation.Origin.Y - P.Y, 0.0, P.Y - (Foundation.Origin.Y + AABuild::FoundationSize));
		return FMath::Sqrt(DX * DX + DY * DY);
	}
}

UAABuildToolComponent::UAABuildToolComponent()
{
	// Ticks only to follow the crosshair and move the ghost: drawing, not simulation.
	PrimaryComponentTick.bCanEverTick = true;
}

const TCHAR* UAABuildToolComponent::SlotName(int32 InSlot)
{
	EAAPieceType Type;
	if (SlotPieceType(InSlot, Type))
	{
		return AABuild::TypeName(Type);
	}
	return InSlot == RemoveSlot ? TEXT("Remove") : TEXT("");
}

bool UAABuildToolComponent::SlotPieceType(int32 InSlot, EAAPieceType& OutType)
{
	switch (InSlot)
	{
	case 1: OutType = EAAPieceType::Foundation; return true;
	case 2: OutType = EAAPieceType::Wall; return true;
	case 3: OutType = EAAPieceType::DoorWall; return true;
	case 4: OutType = EAAPieceType::Roof; return true;
	case 5: OutType = EAAPieceType::Stove; return true;
	case 6: OutType = EAAPieceType::Bloomery; return true;
	default: return false;
	}
}

void UAABuildToolComponent::SelectSlot(int32 InSlot)
{
	Slot = (InSlot < 1 || InSlot > NumSlots || InSlot == Slot) ? 0 : InSlot;
	bHasCandidate = false;
	bCandidateValid = false;
	RemoveTargetId = 0;
	BlockedReason.Reset();
	if (Slot == 0)
	{
		HideGhost();
	}
}

void UAABuildToolComponent::Rotate()
{
	Rotation = (Rotation + 1) & 3;
}

bool UAABuildToolComponent::ComputePlacement(EAAPieceType Type, uint8 InRotation, const FVector& HitPointCm, const FVector& HitNormal,
	const UAABuildSubsystem* Build, FAAPiece& OutPiece)
{
	const FVector Normal = HitNormal.GetSafeNormal();
	if (Normal.IsNearlyZero() || Type >= EAAPieceType::Count)
	{
		return false;
	}
	const FVector Surface = AABuild::WorldToGrid(HitPointCm);
	// One centimetre out of the surface, so a point on a face falls into the cell in front of it.
	const FVector P = AABuild::WorldToGrid(HitPointCm + Normal);
	const bool bOnTop = Normal.Z > 0.7;

	// The placed piece under the crosshair, if any.
	const FAAPiece* Under = nullptr;
	if (Build)
	{
		TArray<FAAPiecePart> Parts;
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			AABuild::GetParts(Piece, Parts);
			for (const FAAPiecePart& Part : Parts)
			{
				if (FBox(Part.Min, Part.Max).ExpandBy(0.03).IsInsideOrOn(Surface))
				{
					Under = &Piece;
					break;
				}
			}
			if (Under)
			{
				break;
			}
		}
	}

	// The level the new piece stands on. On top of a piece: the top of that piece's cells. Against the
	// side of a piece: the level that piece stands on. On bare terrain: the nearest metre.
	int32 Level;
	if (bOnTop)
	{
		Level = Under ? AABuild::GetCells(*Under).Max.Z : FMath::RoundToInt32(P.Z);
	}
	else if (Under)
	{
		Level = Under->Type == EAAPieceType::Foundation ? Under->Origin.Z : AABuild::GetCells(*Under).Min.Z;
	}
	else
	{
		Level = FMath::FloorToInt32(P.Z);
	}
	Level = FMath::Max(Level, 0);

	OutPiece = FAAPiece(Type, FIntVector(0, 0, Level), InRotation);
	const int32 F = AABuild::FoundationSize;

	switch (Type)
	{
	case EAAPieceType::Foundation:
		// Centred on the crosshair, corner on the 1 m grid.
		OutPiece.Origin.X = FMath::RoundToInt32(P.X - F * 0.5);
		OutPiece.Origin.Y = FMath::RoundToInt32(P.Y - F * 0.5);
		return true;

	case EAAPieceType::Roof:
	{
		OutPiece.Origin.X = FMath::RoundToInt32(P.X - F * 0.5);
		OutPiece.Origin.Y = FMath::RoundToInt32(P.Y - F * 0.5);
		// Over a foundation: cover exactly that foundation.
		if (Build)
		{
			const FAAPiece* Below = nullptr;
			for (const FAAPiece& Piece : Build->GetPieces())
			{
				if (Piece.Type == EAAPieceType::Foundation && Piece.Origin.Z <= Level && DistanceToFootprint(Piece, P) <= 0.0
					&& (Below == nullptr || Piece.Origin.Z > Below->Origin.Z))
				{
					Below = &Piece;
				}
			}
			if (Below)
			{
				OutPiece.Origin.X = Below->Origin.X;
				OutPiece.Origin.Y = Below->Origin.Y;
			}
		}
		return true;
	}

	case EAAPieceType::Stove:
		OutPiece.Origin.X = FMath::FloorToInt32(P.X);
		OutPiece.Origin.Y = FMath::FloorToInt32(P.Y);
		return true;

	case EAAPieceType::Bloomery:
		OutPiece.Origin.X = FMath::RoundToInt32(P.X - 1.0);
		OutPiece.Origin.Y = FMath::RoundToInt32(P.Y - 1.0);
		return true;

	case EAAPieceType::Wall:
	case EAAPieceType::DoorWall:
	{
		// On top of a wall: stack exactly on it.
		if (bOnTop && Under && AABuild::IsWall(Under->Type))
		{
			OutPiece.Origin = FIntVector(Under->Origin.X, Under->Origin.Y, Level);
			OutPiece.Rotation = Under->Rotation;
			return true;
		}

		// At a foundation of this level: its nearest edge, facing outwards.
		const FAAPiece* Foundation = nullptr;
		double BestDistance = EdgeSnapReach;
		if (Build)
		{
			for (const FAAPiece& Piece : Build->GetPieces())
			{
				if (Piece.Type != EAAPieceType::Foundation || Piece.Origin.Z != Level)
				{
					continue;
				}
				const double Distance = DistanceToFootprint(Piece, P);
				if (Distance < BestDistance || (Distance <= BestDistance && Foundation == nullptr))
				{
					BestDistance = Distance;
					Foundation = &Piece;
				}
			}
		}
		if (Foundation)
		{
			const FIntVector& O = Foundation->Origin;
			const double West = FMath::Abs(P.X - O.X);
			const double East = FMath::Abs(P.X - (O.X + F));
			const double South = FMath::Abs(P.Y - O.Y);
			const double North = FMath::Abs(P.Y - (O.Y + F));
			const double Nearest = FMath::Min(FMath::Min(West, East), FMath::Min(South, North));
			if (Nearest == East)
			{
				OutPiece.Origin = FIntVector(O.X + F, O.Y, Level);
				OutPiece.Rotation = 0;
			}
			else if (Nearest == North)
			{
				OutPiece.Origin = FIntVector(O.X, O.Y + F, Level);
				OutPiece.Rotation = 1;
			}
			else if (Nearest == West)
			{
				OutPiece.Origin = FIntVector(O.X, O.Y, Level);
				OutPiece.Rotation = 2;
			}
			else
			{
				OutPiece.Origin = FIntVector(O.X, O.Y, Level);
				OutPiece.Rotation = 3;
			}
			return true;
		}

		// Anywhere else: on the nearest grid line (a cell face), centred on the crosshair.
		if ((InRotation & 1) == 0)
		{
			OutPiece.Origin.X = FMath::RoundToInt32(P.X);
			OutPiece.Origin.Y = FMath::RoundToInt32(P.Y - AABuild::WallWidth * 0.5);
		}
		else
		{
			OutPiece.Origin.X = FMath::RoundToInt32(P.X - AABuild::WallWidth * 0.5);
			OutPiece.Origin.Y = FMath::RoundToInt32(P.Y);
		}
		return true;
	}

	default:
		return false;
	}
}

bool UAABuildToolComponent::GetViewRay(FVector& OutStart, FVector& OutDirection) const
{
	const AController* Controller = Cast<AController>(GetOwner());
	const APawn* Pawn = Controller ? Controller->GetPawn<APawn>() : Cast<APawn>(GetOwner());
	if (const AAAPlayerCharacter* Player = Cast<AAAPlayerCharacter>(Pawn))
	{
		Player->GetAim(OutStart, OutDirection);
		return true;
	}
	return false;
}

bool UAABuildToolComponent::OverlapsPlayer(const FAAPiece& Piece) const
{
	const AController* Controller = Cast<AController>(GetOwner());
	const ACharacter* Player = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	if (Player == nullptr || Piece.Type == EAAPieceType::Foundation)
	{
		return false;  // a foundation goes under the player's feet
	}
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	const FVector Center = AABuild::WorldToGrid(Player->GetActorLocation());
	const double Radius = Capsule->GetScaledCapsuleRadius() / AABuild::CellCm;
	const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight() / AABuild::CellCm;
	const FBox Body(Center - FVector(Radius, Radius, HalfHeight - 0.06), Center + FVector(Radius, Radius, HalfHeight));

	TArray<FAAPiecePart> Parts;
	AABuild::GetParts(Piece, Parts);
	for (const FAAPiecePart& Part : Parts)
	{
		if (FBox(Part.Min, Part.Max).Intersect(Body))
		{
			return true;
		}
	}
	return false;
}

void UAABuildToolComponent::UpdateAim(const FVector& Start, const FVector& Direction)
{
	bHasCandidate = false;
	bCandidateValid = false;
	RemoveTargetId = 0;
	BlockedReason.Reset();

	UWorld* World = GetWorld();
	const UAABuildSubsystem* Build = World ? World->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Slot == 0 || Build == nullptr)
	{
		return;
	}
	const double Reach = UAAGameSettings::Get().ReachDistance;

	if (Slot == RemoveSlot)
	{
		RemoveTargetId = Build->PickPiece(Start, Direction, Reach);
		return;
	}

	EAAPieceType Type;
	if (!SlotPieceType(Slot, Type))
	{
		return;
	}
	const AController* Controller = Cast<AController>(GetOwner());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AABuildAim), false, Controller ? Controller->GetPawn<AActor>() : nullptr);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Start, Start + Direction.GetSafeNormal() * Reach, ECC_Visibility, Params))
	{
		return;
	}
	if (!ComputePlacement(Type, Rotation, Hit.ImpactPoint, Hit.ImpactNormal, Build, Candidate))
	{
		return;
	}
	bHasCandidate = true;
	bCandidateValid = Build->CanPlace(Candidate, &BlockedReason);
	if (bCandidateValid && OverlapsPlayer(Candidate))
	{
		bCandidateValid = false;
		BlockedReason = TEXT("you are standing there");
	}
}

bool UAABuildToolComponent::PrimaryAction()
{
	UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Build == nullptr || Slot == 0)
	{
		return false;
	}
	if (Slot == RemoveSlot)
	{
		const bool bRemoved = RemoveTargetId != 0 && Build->RemovePiece(RemoveTargetId);
		RemoveTargetId = 0;
		return bRemoved;
	}
	if (!IsCandidateValid())
	{
		return false;
	}
	const bool bPlaced = Build->PlacePiece(Candidate, &BlockedReason) != 0;
	// The spot is now taken: the same candidate no longer fits.
	bCandidateValid = false;
	return bPlaced;
}

bool UAABuildToolComponent::Interact(const FVector& Start, const FVector& Direction)
{
	UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Build == nullptr)
	{
		return false;
	}
	const int32 Id = Build->PickPiece(Start, Direction, UAAGameSettings::Get().ReachDistance * 0.5, nullptr, /*bDoorwaysCount*/ true);
	const FAAPiece* Piece = Id != 0 ? Build->FindPiece(Id) : nullptr;
	if (Piece == nullptr || Piece->Type != EAAPieceType::DoorWall)
	{
		return false;
	}
	return Build->SetDoorOpen(Id, !Piece->bDoorOpen);
}

void UAABuildToolComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Slot == 0)
	{
		return;
	}
	FVector Start;
	FVector Direction;
	if (GetViewRay(Start, Direction))
	{
		UpdateAim(Start, Direction);
	}
	UpdateGhost();
}

void UAABuildToolComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GhostActor)
	{
		GhostActor->Destroy();
		GhostActor = nullptr;
	}
	GhostParts.Reset();
	Super::EndPlay(EndPlayReason);
}

int32 UAABuildToolComponent::GetVisibleGhostParts() const
{
	int32 Count = 0;
	for (const TObjectPtr<UStaticMeshComponent>& Part : GhostParts)
	{
		Count += Part && Part->IsVisible() ? 1 : 0;
	}
	return Count;
}

void UAABuildToolComponent::HideGhost()
{
	for (const TObjectPtr<UStaticMeshComponent>& Part : GhostParts)
	{
		if (Part)
		{
			Part->SetVisibility(false);
		}
	}
}

void UAABuildToolComponent::UpdateGhost()
{
	// What to show: the candidate piece, or the piece the remove slot points at (always red).
	FAAPiece Shown;
	bool bShow = false;
	bool bGreen = false;
	if (Slot == RemoveSlot)
	{
		const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
		const FAAPiece* Target = Build && RemoveTargetId != 0 ? Build->FindPiece(RemoveTargetId) : nullptr;
		if (Target)
		{
			Shown = *Target;
			bShow = true;
		}
	}
	else if (bHasCandidate)
	{
		Shown = Candidate;
		bShow = true;
		bGreen = bCandidateValid;
	}
	if (!bShow)
	{
		HideGhost();
		return;
	}
	bGhostGreen = bGreen;

	UWorld* World = GetWorld();
	if (GhostActor == nullptr && World)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		GhostActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (GhostActor)
		{
			USceneComponent* Root = NewObject<USceneComponent>(GhostActor, TEXT("Root"));
			Root->SetMobility(EComponentMobility::Movable);
			GhostActor->SetRootComponent(Root);
			Root->RegisterComponent();
		}
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_AA_Ghost.M_AA_Ghost"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			GhostMaterial = UMaterialInstanceDynamic::Create(Base, this);
		}
	}
	if (GhostActor == nullptr)
	{
		return;
	}
	if (GhostMaterial)
	{
		// Green fits, red is blocked (or will be removed).
		GhostMaterial->SetVectorParameterValue(TEXT("Color"), bGreen ? FLinearColor(0.04f, 0.55f, 0.12f) : FLinearColor(0.75f, 0.06f, 0.04f));
		GhostMaterial->SetScalarParameterValue(TEXT("Opacity"), 0.45f);
	}

	TArray<FAAPiecePart> Parts;
	AABuild::GetParts(Shown, Parts);
	for (int32 Index = 0; Index < Parts.Num(); ++Index)
	{
		if (!GhostParts.IsValidIndex(Index))
		{
			UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(GhostActor);
			Component->SetMobility(EComponentMobility::Movable);
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetCastShadow(false);
			Component->SetupAttachment(GhostActor->GetRootComponent());
			Component->RegisterComponent();
			GhostParts.Add(Component);
		}
		UStaticMeshComponent* Component = GhostParts[Index];
		Component->SetStaticMesh(AAAPieceRenderer::LoadPartMesh(Parts[Index].Mesh));
		if (GhostMaterial)
		{
			Component->SetMaterial(0, GhostMaterial);
		}
		// A touch larger than the real part, so the ghost does not flicker against a piece it covers.
		FTransform Transform = AAAPieceRenderer::PartTransform(Parts[Index]);
		Transform.SetScale3D(Transform.GetScale3D() + FVector(0.02));
		Component->SetWorldTransform(Transform);
		Component->SetVisibility(true);
	}
	for (int32 Index = Parts.Num(); Index < GhostParts.Num(); ++Index)
	{
		GhostParts[Index]->SetVisibility(false);
	}
}
