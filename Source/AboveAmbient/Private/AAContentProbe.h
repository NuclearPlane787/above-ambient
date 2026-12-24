#pragma once

#include "CoreMinimal.h"

/**
 * Harness support for Tools/harness/package.ps1: is everything in the game that it may ever ask for?
 *
 *   -AAContentList=<path to a text file>   turns it on
 *
 * Each line of the file names one thing, which is then fetched the way the game does it:
 *   load /Game/Materials/M_AA_Flat.M_AA_Flat   loads the asset
 *   has /Game/Maps/Sandbox                     the package exists (maps are not loaded)
 *   file Data/materials.json                   a plain file under the project folder, not empty
 *
 * What is missing goes into the log as an error, and capture.ps1 -Exe makes a failure of every error in
 * the log. The log of a normal run would not tell: the game loads some assets quietly, and most machines
 * are not in the scene. The capture runner calls it once, just before it takes the picture.
 */
class FAAContentProbe
{
public:
	static void RunIfRequested();
};
