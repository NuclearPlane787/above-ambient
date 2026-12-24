#pragma once

#include "CoreMinimal.h"

class AAAPlayerController;
class FAAHudPainter;
class FAAHudWindow;

/**
 * Where the parts of the game's screen are made, each in a file of its own. The controller opens the
 * windows, the HUD calls the draw functions every frame.
 */
namespace AAGameWindows
{
	/** B: every piece, machine and price. AABuildMenu.cpp */
	ABOVEAMBIENT_API TSharedRef<FAAHudWindow> MakeBuildMenu(AAAPlayerController& Player);
	/** E at a machine or a store. AAMachineWindow.cpp */
	ABOVEAMBIENT_API TSharedRef<FAAHudWindow> MakeMachineWindow(AAAPlayerController& Player, int32 PieceId);
	/** E at the notice board. AABoardWindow.cpp */
	ABOVEAMBIENT_API TSharedRef<FAAHudWindow> MakeBoardWindow(AAAPlayerController& Player);

	/** The room the player stands in, top right. AARoomPanel.cpp */
	ABOVEAMBIENT_API void DrawRoomPanel(AAAPlayerController& Player, FAAHudPainter& Painter);
	/** The tool in hand and what it costs, bottom middle. AABuildMenu.cpp */
	ABOVEAMBIENT_API void DrawToolLine(AAAPlayerController& Player, FAAHudPainter& Painter);
	/** Clock, order, tonight's test and messages, top left. AAStatusPanel.cpp */
	ABOVEAMBIENT_API void DrawStatusPanel(AAAPlayerController& Player, FAAHudPainter& Painter);
}
