#pragma once

#include "CoreMinimal.h"
#include "AAPanels.h"

/**
 * Made-up states for pictures and tests: -AAShowView=<name> opens a window or a panel with numbers from
 * here, whatever the game itself is doing. So every state can be looked at, also one that is hard to
 * bring about. AAHarnessScenario calls ApplySwitch; Names() has the list.
 */
namespace AAShowView
{
	/** Every name the switch knows. */
	const TArray<FString>& Names();

	/** The made-up scene of that name. False if it is not one of a machine (a store, a room). */
	bool MakeMachine(const UWorld& World, const FString& Name, AAPanels::FMachineScene& Out);
	bool MakeStore(const UWorld& World, const FString& Name, AAPanels::FStoreScene& Out);
	/** A made-up room round the grid cell the player stands in; for UnderRoof the way out starts there. */
	bool MakeRoom(const FString& Name, const FIntVector& Cell, FAARoomView& Out);

	/** Shows the view of that name to this player. False if there is none. */
	bool Show(AAAPlayerController& Player, const FString& Name);
	/** Does what -AAShowView on the command line says, if it is there. */
	void ApplySwitch(AAAPlayerController* Player);
}
