#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AAFieldStation.generated.h"

/**
 * Marks where a map's field station hut stands. When play begins it asks the build subsystem to
 * place the hut, so the hut is made of the same pieces as anything the player builds, and the heat
 * sim sees it the same way. The actor itself draws nothing in the game.
 *
 * The hut's lowest corner is the actor's position snapped to the 4 m foundation grid, at ground
 * level (z = 0).
 */
UCLASS()
class ABOVEAMBIENT_API AAAFieldStation : public AActor
{
	GENERATED_BODY()

public:
	AAAFieldStation();

	virtual void BeginPlay() override;

	/** The grid corner the hut is placed at. */
	FIntVector GetHutOrigin() const;

	/** Pieces placed when play began. */
	int32 GetPlacedCount() const { return PlacedCount; }

private:
	int32 PlacedCount = 0;
};
