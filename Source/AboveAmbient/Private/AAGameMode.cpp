#include "AAGameMode.h"

#include "AAHUD.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"

AAAGameMode::AAAGameMode()
{
	DefaultPawnClass = AAAPlayerCharacter::StaticClass();
	PlayerControllerClass = AAAPlayerController::StaticClass();
	HUDClass = AAAHUD::StaticClass();
}
