#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AAGameMode.generated.h"

/** The one game mode: first-person player, its controller and the HUD. Single-player only. */
UCLASS()
class ABOVEAMBIENT_API AAAGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAAGameMode();
};
