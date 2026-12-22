#include "AAFieldStation.h"

#include "AABuildSubsystem.h"
#include "AboveAmbient.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

AAAFieldStation::AAAFieldStation()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

FIntVector AAAFieldStation::GetHutOrigin() const
{
	const FVector Grid = AABuild::WorldToGrid(GetActorLocation());
	const int32 F = AABuild::FoundationSize;
	return FIntVector(FMath::RoundToInt32(Grid.X / F) * F, FMath::RoundToInt32(Grid.Y / F) * F, 0);
}

void AAAFieldStation::BeginPlay()
{
	Super::BeginPlay();
	if (UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr)
	{
		PlacedCount = Build->PlaceFieldStation(GetHutOrigin());
		UE_LOG(LogAboveAmbient, Display, TEXT("Field station: placed %d pieces at grid (%d, %d, %d)"),
			PlacedCount, GetHutOrigin().X, GetHutOrigin().Y, GetHutOrigin().Z);
	}
}
