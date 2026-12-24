#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Harness support: sets a scene up from command-line switches before capture.ps1 takes its frame,
 * so captures and measurements can be repeated from the command line. Without any of the switches
 * it does nothing. They are passed with capture.ps1 -GameArgs and listed in Tools/harness/README.md:
 *
 *   -AAShowNight=cold         made-up nights on the notice board and the status panel: see AANightScenes.h
 *   -AAEvening=3 -AAEveningUntil=4.5   a scripted player builds and plays evening 3 until 04:30: see AAEvenings.h
 *   -AAView=x,y,z,pitch,yaw   puts the player's feet at x,y,z (metres) and turns the view (degrees)
 *   -AAMachineRow=run         rows of the machine models in the open, for pictures: see AAMachineScenario.h
 *   -AAMachines=N             N running machine models close together (for frame-time numbers)
 *   -AABuildSlot=N            selects build slot N (1 to 7), so the ghost and the menu show
 *   -AADoorOpen=1             opens every door
 *   -AAStove=0                removes every stove (a hut without heat)
 *   -AAExtraPieces=N          places N more pieces in rows east of the hut (for frame-time numbers)
 *   -AASimAdvance=S           runs the heat sim S seconds ahead at once (caps: 100,000 steps, 120 s)
 *   -AANumbers=1              writes what the sim says then into the log, unrounded: the room and every machine
 *   -AAVisor=1                switches the thermal visor on
 *   -AAHud=0                  hides the HUD
 *   -AAWindow=Build           opens a window: Build, Board, or Machine (the machine or store under the crosshair)
 *   -AACursor=x,y             puts the window's cursor there (a screen 1,080 units high)
 *   -AAShowView=<name>        shows a made-up state of a window, the room panel or fast time: see AAShowView.h
 *
 * (-AAHour and -AAGameSpeed are read by the clock itself, -AADevHud by the HUD.)
 */
class FAAHarnessScenario
{
public:
	/** True if any scenario switch is on the command line. */
	static bool IsRequested();

	/** Applies the switches to a world that has begun play and has its player. Call once. */
	static void Apply(UWorld* World);
};
