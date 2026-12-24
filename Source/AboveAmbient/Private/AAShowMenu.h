#pragma once

#include "CoreMinimal.h"

class AAAPlayerController;

/**
 * Scenes for pictures of the build menu, the ghost and the tool line, set up by switches of a packaged or
 * harness run:
 *   -AAShowStore=start|poor|none   a store four metres to the player's left with the goods of the first day and
 *                                  a crate of each machine; with few goods and no crates; or no store at all
 *   -AAShowHand=Crusher            this piece in the hand (a name of AABuild::TypeId, or Remove)
 *   -AAShowTurns=1                 turned by so many quarters
 *   -AAShowSweep=pitch,yaw         the button goes down here, and the view then turns there: a row
 */
namespace AAShowMenu
{
	void Apply(AAAPlayerController* Player);
}
