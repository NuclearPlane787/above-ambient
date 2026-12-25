#include "AARandomPlayer.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAEconomySubsystem.h"
#include "AAFastTime.h"
#include "AAHeatBridgeSubsystem.h"
#include "AANightSubsystem.h"
#include "AAPlayerController.h"
#include "AASaveSubsystem.h"
#include "AASimWorld.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UObjectGlobals.h"

namespace AATenDays
{
	/** All the heat there is, in the base and in its goods and hearths, less what came in and plus what left: the same for ever. */
	double HeatBook(const FAASimWorld& Sim)
	{
		const FAAProcessSystem& P = Sim.Processes;
		return Sim.Heat.GetTotalEnergy() + Sim.Heat.GetEnergyLostToAmbient() - Sim.Heat.GetBooks().FromBuilding + P.GetEnergyInStores() + P.GetEnergyInBuffers() + P.GetHearthJoules() + P.GetEnergyVented()
			+ P.GetFlueJoules() - P.GetFuelJoules() - P.GetRecipeJoules();
	}

	double MassBook(const FAASimWorld& Sim)
	{
		const FAAProcessSystem& P = Sim.Processes;
		return P.GetMassInStores() + P.GetMassInBuffers() + P.GetMassVented() + P.GetMassBurnt();
	}

	/** A save without where the player stands, and without the part of a step that the frames still owe. */
	FString Comparable(const AARandom::FGame& Game)
	{
		FString Text = Game.Saves->SaveToString();
		const int32 Player = Text.Find(TEXT("\"player\":"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		Text = Player == INDEX_NONE ? Text : Text.Left(Player);
		const int32 Owed = Text.Find(TEXT("\"seconds_owed\":"), ESearchCase::CaseSensitive);
		const int32 End = Owed == INDEX_NONE ? INDEX_NONE : Text.Find(TEXT("\n"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Owed);
		if (End != INDEX_NONE)
		{
			Text.RemoveAt(Owed, End - Owed);
		}
		return Text;
	}

	/** An hour of the game is measured in so many stretches: each short enough to fall between two things that a busy PC does besides. */
	constexpr int32 StretchesPerHour = 4;

	/**
	 * How long a step takes on these days, milliseconds: for each hour of the day the quickest of its stretches, and the
	 * mean of that over the hours. What else the PC does makes a stretch slower and never quicker.
	 */
	double BestStepMs(const TArray<double>& Stretches, int32 FirstDay, int32 LastDay)
	{
		double Sum = 0.0;
		for (int32 Hour = 0; Hour < 24; ++Hour)
		{
			double Best = TNumericLimits<double>::Max();
			for (int32 Day = FirstDay; Day <= LastDay; ++Day)
			{
				for (int32 Stretch = 0; Stretch < StretchesPerHour; ++Stretch)
				{
					Best = FMath::Min(Best, Stretches[((Day - 1) * 24 + Hour) * StretchesPerHour + Stretch]);
				}
			}
			Sum += Best;
		}
		return Sum / 24.0;
	}

	/** Holds F until the sim has taken so many steps in all. Frames of any length; the last steps are taken without F, so that none is too many. */
	void HoldF(AARandom::FGame& Game, uint64 UntilSteps, int32& OutPresses)
	{
		const AATests::FSimBudget Budget(1000.0f);  // no step is lost to a busy PC
		UAAFastTimeComponent* Fast = Game.Player->GetFastTime();
		FRandomStream Random(5);
		for (int32 Frame = 0; Frame < 400000 && Game.Heat->GetStepCount() + 8 < UntilSteps; ++Frame)
		{
			if (!Fast->IsFast())
			{
				// A machine has stopped, and time has let go: he lets go of F and presses it again.
				Fast->SetHeld(false);
				Fast->SetHeld(true);
				++OutPresses;
			}
			Game.World.Tick(1, Random.FRandRange(0.01f, 0.08f));
		}
		Fast->SetHeld(false);
		Game.Heat->AdvanceSim(static_cast<double>(UntilSteps - Game.Heat->GetStepCount()) * Game.Heat->GetStepSeconds(), true);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAATenDays, "AboveAmbient.TenDays.ASmallBaseWorksOn", AATests::Flags)

/**
 * The second evening's base, left to itself for ten days with nothing but the sledge's goods: the books stay right,
 * nothing grows or slows down, sledge, orders and nights come as they should, and a game loaded after the fifth day goes on the
 * same, also when F is held. -AADays=<n> for more or fewer.
 */
bool FAATenDays::RunTest(const FString& /*Parameters*/)
{
	using namespace AARandom;
	int32 Days = 10;
	FParse::Value(FCommandLine::Get(), TEXT("-AADays="), Days);
	Days = FMath::Clamp(Days, 2, 1000);
	const int32 SaveAfter = Days / 2;

	FGame Game;
	if (!TestTrue(TEXT("a game with the station"), Game.IsReady() && PlaceStation(Game)))
	{
		return false;
	}
	FBooks Goods(Game);
	int32 Sledges = 0;
	double SledgeKg = 0.0;
	const FDelegateHandle SledgeHandle = Game.Economy->OnSledge.AddLambda([&](const FAAGoods& Brought) { ++Sledges; SledgeKg += Brought.Count(TEXT("timber")); });
	TestTrue(TEXT("the hut of the second evening stands"), BuildEveningHut(Game));
	Goods.Settle();
	TUniquePtr<FGame> Loaded;
	int32 Presses = 0;

	const FAASimWorld& Sim = Game.Sim();
	const double HeatScale = [&Sim] { return FMath::Max(Sim.Heat.GetTotalEnergy() + Sim.Processes.GetEnergyInStores(), 1.0); }();
	double HeatBefore = AATenDays::HeatBook(Sim);
	double MassBefore = AATenDays::MassBook(Sim);
	double WorstHeat = 0.0;
	double WorstMass = 0.0;
	SIZE_T MemoryEarly = 0;
	int32 SaveEarly = 0;
	double Began = FPlatformTime::Seconds();
	double Seconds = 0.0;
	double CopySeconds = 0.0;
	TArray<double> Stretches;  // milliseconds a step, with all that follows a step: orders, sledge, the machines' looks

	// From one 16:30 to the next.
	for (int32 Day = 1; Day <= Days && !HasAnyErrors(); ++Day)
	{
		Began = FPlatformTime::Seconds();
		for (int32 Hour = 0; Hour < 24; ++Hour)
		{
			// What comes with the sledge and goes with the survey comes and goes between two looks: only hours without either are weighed.
			const int32 SledgesBefore = Sledges;
			const FBooks::FPage Page = Goods.GetPage();
			HeatBefore = AATenDays::HeatBook(Sim);
			MassBefore = AATenDays::MassBook(Sim);
			for (int32 Stretch = 0; Stretch < AATenDays::StretchesPerHour; ++Stretch)
			{
				const double StretchBegan = FPlatformTime::Seconds();
				const int32 Steps = Game.Heat->AdvanceSim(100.0 / AATenDays::StretchesPerHour, true);
				Stretches.Add((FPlatformTime::Seconds() - StretchBegan) * 1000.0 / FMath::Max(Steps, 1));
			}
			Goods.Settle();
			if (Sledges == SledgesBefore && Goods.GetPage().Order == Page.Order)
			{
				WorstHeat = FMath::Max(WorstHeat, FMath::Abs(AATenDays::HeatBook(Sim) - HeatBefore) / HeatScale);
				WorstMass = FMath::Max(WorstMass, FMath::Abs(AATenDays::MassBook(Sim) - MassBefore));
			}
			const FString Wrong = Goods.Check();
			if (!Wrong.IsEmpty())
			{
				AddError(FString::Printf(TEXT("day %d: %s"), Day, *Wrong));
				break;
			}
		}
		Seconds += FPlatformTime::Seconds() - Began;
		for (const FString& Wrong : { CheckPieces(Game), CheckCells(Game), CheckTemperatures(Game) })
		{
			if (!Wrong.IsEmpty())
			{
				AddError(FString::Printf(TEXT("after day %d: %s"), Day, *Wrong));
			}
		}

		// The night of this day was judged; what it was the books have checked.
		const TArray<FAANightResult>& Nights = Game.Night->GetNights();
		const TArray<FBooks::FNight>& Seen = Goods.GetPage().Nights;
		TestTrue(FString::Printf(TEXT("day %d: %d nights judged, %d seen"), Day, Nights.Num(), Seen.Num()), Seen.Num() == Day && Nights.Num() == FMath::Min(Day, 40));
		TestTrue(FString::Printf(TEXT("day %d: a night of %d steps"), Day, Seen.Num() > 0 ? Seen.Last().Steps : 0), Seen.Num() > 0 && FMath::Abs(Seen.Last().Steps - 14000) <= 1);

		FAAGoods InStore;
		Game.Heat->GetStoreGoods(Game.Build->GetStationStore(), InStore);
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		const SIZE_T Memory = FPlatformMemory::GetStats().UsedPhysical;
		const int32 SaveLength = Game.Saves->SaveToString().Len();
		FAARoomView Room;
		Game.Heat->GetRoomView(AABuild::GridToWorld(FVector(2.0, 8.0, 1.5)), Room);
		const FAANightResult* Last = Nights.Num() > 0 ? &Nights.Last() : nullptr;
		UE_LOG(LogAboveAmbient, Display, TEXT("AATenDays: day %d: %d sledges, order %d, night %s (iron %.1f %%, %d frames, slowest %.2f), %.0f frames made so far, room %.1f C; in the store: %s; %.4f ms a step at best, %.1f MB, save of %d kB"),
			Day, Sledges, Goods.GetPage().Order, Last && Last->bPassed ? TEXT("passed") : TEXT("not passed"), Last ? Last->IronShare * 100.0 : 0.0, Last ? Last->Frames : 0, Last ? Last->SlowestSpeed : 0.0,
			Game.Heat->GetMadeSoFar(TEXT("frame")), Room.Celsius, *InStore.ToText().ToString(), Stretches.Num() == Day * 24 * AATenDays::StretchesPerHour ? AATenDays::BestStepMs(Stretches, Day, Day) : 0.0, static_cast<double>(Memory) / 1048576.0, SaveLength / 1000);
		if (Day == 2)
		{
			MemoryEarly = Memory;
			SaveEarly = SaveLength;
		}
		else if (Day == Days && Day > 2)
		{
			TestTrue(FString::Printf(TEXT("the program holds %.1f MB after day 2 and %.1f MB at the end"), static_cast<double>(MemoryEarly) / 1048576.0, static_cast<double>(Memory) / 1048576.0), Memory < MemoryEarly + (64u << 20));
			TestTrue(FString::Printf(TEXT("a save has %d characters after day 2 and %d at the end"), SaveEarly, SaveLength), SaveLength < SaveEarly * 2);
		}

		// The other game: loaded after the fifth day, and then it does without the first one.
		if (Loaded)
		{
			Began = FPlatformTime::Seconds();
			if (Day == SaveAfter + 1)
			{
				AATenDays::HoldF(*Loaded, Game.Heat->GetStepCount(), Presses);
			}
			else
			{
				Loaded->Heat->AdvanceSim(static_cast<double>(Game.Heat->GetStepCount() - Loaded->Heat->GetStepCount()) * Game.Heat->GetStepSeconds(), true);
			}
			CopySeconds += FPlatformTime::Seconds() - Began;
			if (AATenDays::Comparable(Game) != AATenDays::Comparable(*Loaded))
			{
				AddError(FString::Printf(TEXT("after day %d the game loaded after day %d: %s"), Day, SaveAfter, *CompareGames(Game, *Loaded)));
			}
		}
		if (Day == SaveAfter)
		{
			Loaded = MakeUnique<FGame>();
			FString Error;
			if (!TestTrue(TEXT("a second game"), Loaded->IsReady()) || !TestTrue(FString::Printf(TEXT("the save loads: %s"), *Error), Loaded->Saves->LoadFromString(Game.Saves->SaveToString(), Error)))
			{
				return false;
			}
		}
	}
	Game.Economy->OnSledge.Remove(SledgeHandle);

	if (Stretches.Num() == Days * 24 * AATenDays::StretchesPerHour)
	{
		// The first and the last three days. Other programs on this PC may slow a step by half or more, but not at all hours of three days.
		constexpr double MostTimes = 2.0;
		constexpr double MostMoreMs = 0.005;
		const int32 Some = FMath::Clamp(Days / 3, 1, 3);
		const double Early = AATenDays::BestStepMs(Stretches, 1, Some);
		const double Late = AATenDays::BestStepMs(Stretches, Days - Some + 1, Days);
		const FString Says = FString::Printf(TEXT("a step takes %.4f ms on the first %d days and %.4f ms on the last"), Early, Some, Late);
		TestTrue(Says, Late <= Early * MostTimes + MostMoreMs);
		UE_LOG(LogAboveAmbient, Display, TEXT("AATenDays: %s (%.2f times as long)"), *Says, Late / Early);
	}
	TestEqual(TEXT("a sledge every morning"), Sledges, Days);
	TestEqual(TEXT("with 900 kg of timber each"), SledgeKg, 900.0 * Days);
	TestTrue(FString::Printf(TEXT("the heat's book moved by %.2e of what there is in an hour, at the most"), WorstHeat), WorstHeat < 1.0e-9);
	TestTrue(FString::Printf(TEXT("the goods' mass moved by %.2e kg in an hour, at the most"), WorstMass), WorstMass < 1.0e-6);
	TestTrue(TEXT("iron was made, and frames"), Game.Heat->GetMadeSoFar(TEXT("iron_bloom")) > 5.0 * Days && Game.Heat->GetMadeSoFar(TEXT("frame")) > 3.0 * Days);
	if (Days >= 6)
	{
		// One bloomery, and nobody who looks after it: the twenty frames are there in time all the same.
		TestTrue(TEXT("every order is met: ") + Game.Night->GetOrders().LastOrderText().ToString(), Game.Night->GetOrders().IsDone() && Game.Night->GetOrders().GetLastAnswer().ToString().Contains(TEXT("received")));
	}
	UE_LOG(LogAboveAmbient, Display, TEXT("AATenDays: %d days in %.1f s, %d of %d nights passed, heat's book off by %.1e of itself an hour, goods by %.1e kg; the loaded game took %.1f s, F pressed %d times"),
		Days, Seconds, Game.Night->GetNightBook().CountPassed(), Game.Night->GetNightBook().CountJudged(), WorstHeat, WorstMass, CopySeconds, Presses);
	return true;
}

#endif
