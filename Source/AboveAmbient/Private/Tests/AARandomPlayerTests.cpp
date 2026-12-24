#include "AARandomPlayer.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AboveAmbient.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UObjectGlobals.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAARandomPlayers, "AboveAmbient.Random.Players", AATests::Flags)

/**
 * Players who do whatever comes into their heads. In the normal suite one of each kind, for a short while.
 * Tools/harness/random-players.ps1 lets forty do 500 things each: -AARandomFirst=<seed> -AARandomPlayers=<how
 * many> -AARandomActions=<each> -AARandomSeconds=<real time for each at the most>. A player that finds a
 * fault does the same again with his seed. -AARandomCareful compares a loaded copy after every single thing.
 */
bool FAARandomPlayers::RunTest(const FString& /*Parameters*/)
{
	int32 First = 1;
	int32 Players = 4;
	int32 Actions = 50;
	int32 Seconds = 60;
	FParse::Value(FCommandLine::Get(), TEXT("-AARandomFirst="), First);
	FParse::Value(FCommandLine::Get(), TEXT("-AARandomPlayers="), Players);
	FParse::Value(FCommandLine::Get(), TEXT("-AARandomActions="), Actions);
	FParse::Value(FCommandLine::Get(), TEXT("-AARandomSeconds="), Seconds);
	const bool bCareful = FParse::Param(FCommandLine::Get(), TEXT("AARandomCareful"));
	Players = FMath::Clamp(Players, 1, 1000);

	for (int32 Seed = First; Seed < First + Players; ++Seed)
	{
		const AARandom::FRun Run = AARandom::Play(Seed, FMath::Clamp(Actions, 1, 100000), FMath::Clamp(Seconds, 1, 3600), bCareful);
		UE_LOG(LogAboveAmbient, Display, TEXT("AARandom: %s"), *Run.ToString());
		if (!Run.Fault.IsEmpty())
		{
			for (const FString& Line : Run.Last)
			{
				UE_LOG(LogAboveAmbient, Display, TEXT("AARandom:     %s"), *Line);
			}
			UE_LOG(LogAboveAmbient, Display, TEXT("AARandom: FAULT: %s"), *Run.Fault);
			AddError(Run.Fault);
		}
		// Two worlds for every save: they go now and not at the end.
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}
	return !HasAnyErrors();
}

#endif
