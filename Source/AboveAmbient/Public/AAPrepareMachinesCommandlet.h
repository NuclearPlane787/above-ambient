#pragma once

#include "Commandlets/Commandlet.h"

#include "AAPrepareMachinesCommandlet.generated.h"

/**
 * Makes the machines' meshes in Content/Machines ready to be cooked: Tools/harness/prepare-machines.ps1, which
 * package.ps1 calls.
 *
 * The crosshair is on a machine if it is on one of its triangles (AAAMachineRenderer::LookAt). The import says of
 * every mesh that its boxes are enough, and then the cooker leaves the triangles out. The editor makes them on
 * the spot; a packaged game can't, and would go by the boxes. This changes the one setting and saves the mesh.
 * A mesh that has it already is left alone, so it costs a few seconds to be sure.
 *
 *   UnrealEditor-Cmd <project> -run=AAPrepareMachines
 *
 * Returns 0 if every mesh of every machine of the game has its triangles, 1 otherwise.
 */
UCLASS()
class ABOVEAMBIENT_API UAAPrepareMachinesCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UAAPrepareMachinesCommandlet();

	virtual int32 Main(const FString& Params) override;
};
