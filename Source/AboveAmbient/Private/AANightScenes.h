#pragma once

#include "CoreMinimal.h"
#include "AANightSubsystem.h"

class UWorld;

/**
 * Harness support: made-up nights for pictures and tests of the notice board and the status panel. The
 * rules that judge them are the real ones, only the workshop is invented. In the game:
 *
 *   -AAShowNight=<name>
 *
 *   first     before the first night, the first order stands
 *   underway  the first night at 01:12
 *   late      the first night at 06:12 in a closed hut: nothing went wrong, and more frames than were asked for
 *   passed    a night in a closed hut that passed
 *   cold      everything outdoors: slow, then stopped by the cold, and no charcoal for a while
 *   hot       a small hut with two bloomeries: stopped by the heat
 *   moved     the closed hut; the press stood outside first, was taken down at 17:59 and set up again at 18:03
 *   tonight   the same time of the third night
 *   many      twenty machines, nine nights, every order behind us
 *
 * With -AAWindow=Board the board is open. The clock is set to the time of the picture unless -AAHour is given.
 */
namespace AANightScenes
{
	/** What the night subsystem shows, and the time by the clock (since the start). */
	struct FScene
	{
		double Hours = 0.0;
		FAANightBook Nights;
		FAAOrderBook Orders;
		TArray<FAAMessage> News;
	};
	const TArray<FString>& Names();
	/** False if there is no scene of this name. */
	bool Make(const FString& Name, FScene& Out);

	/** Shows the scene the command line asks for, if any. */
	void Apply(UWorld* World);
}
