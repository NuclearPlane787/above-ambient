#pragma once

#include "CoreMinimal.h"

/**
 * Harness support for Tools/harness/capture.ps1.
 *
 * When the game is started with -AACapture=<absolute path to a .png>, this waits for the map to
 * render a number of warm-up frames, saves one frame of the game viewport to that file, and exits.
 * Exit code 0 means the PNG was written; 1 means it was not.
 *
 * Optional switches:
 *   -AACaptureWarmupFrames=N   frames to render before the capture (default 90)
 *   -AACaptureMaxFrames=N      give up after this many frames (default 3000)
 *   -AACaptureMaxSeconds=N     give up after this many seconds (default 120)
 *
 * Without -AACapture it does nothing at all.
 */
class FAACaptureRunner
{
public:
	static void StartIfRequested();
	static void Stop();
};
