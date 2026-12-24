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

	/** Follows the nights by itself, step by step, from what each machine is seen to do. */
	class FNights
	{
	public:
		struct FNight
		{
			int32 Steps = 0;
			int32 Iron = 0;
			double Lowest = 1.0;       // of the machines with work: the mean speed over three minutes of the clock, in whole percent
			double FramesBefore = 0.0;
			double FramesAfter = 0.0;
		};

		explicit FNights(AARandom::FGame& InGame) : Game(InGame) { Handle = Game.Heat->OnSimStepped.AddRaw(this, &FNights::HandleStep); }
		~FNights() { Game.Heat->OnSimStepped.Remove(Handle); }
		FNights(const FNights&) = delete;
		FNights& operator=(const FNights&) = delete;

		TArray<FNight> Nights;

	private:
		void HandleStep(double /*DtSeconds*/)
		{
			double Frames = 0.0;
			for (const FAAPiece& Piece : Game.Build->GetPieces())
			{
				FAAMachineView View;
				if (Piece.Type == EAAPieceType::Assembler && Game.Heat->GetMachineView(Piece.Id, View))
				{
					Frames += static_cast<double>(View.BatchesDone);  // here it makes nothing else
				}
			}
			const double FramesBefore = LastFrames;
			LastFrames = Frames;
			// The step ended now. It is of the night if it ended after 17:30 and not after 07:30.
			const double Into = FMath::Fmod(Game.Now() - AANight::FromHour + 48.0 - 1.0e-6, 24.0);
			// Every three minutes what each machine did in them is written down, also in the morning when the last ones are over.
			const int32 Slot = Into >= AANight::LengthHours ? -1 : FMath::FloorToInt32(Into * 20.0);
			if (Slot != SlotNow)
			{
				for (const TPair<int32, FVector2D>& Machine : Speeds)
				{
					Nights.Last().Lowest = FMath::Min(Nights.Last().Lowest, FMath::FloorToDouble(100.0 * Machine.Value.X / Machine.Value.Y + 0.5) / 100.0);
				}
				Speeds.Reset();
				SlotNow = Slot;
			}
			if (Into >= AANight::LengthHours)
			{
				bNight = false;
				return;
			}
			bool bIron = false;
			for (const FAAPiece& Piece : Game.Build->GetPieces())
			{
				FAAMachineView View;
				if (!AABuild::IsMachine(Piece.Type) || !Game.Heat->GetMachineView(Piece.Id, View))
				{
					continue;
				}
				if (Piece.Type == EAAPieceType::Bloomery)
				{
					// It moved on, or a bloom was finished.
					const double Done = static_cast<double>(View.BatchesDone) + View.Progress;
					const double* Before = Blooms.Find(Piece.Id);
					bIron |= Before != nullptr && Done > *Before;
					Blooms.Add(Piece.Id, Done);
				}
				if (View.bHasWork)
				{
					Speeds.FindOrAdd(Piece.Id, FVector2D::ZeroVector) += FVector2D(View.Speed, 1.0);
				}
			}
			if (!bNight)
			{
				bNight = true;
				Nights.AddDefaulted();
				Nights.Last().FramesBefore = FramesBefore;
			}
			FNight& Night = Nights.Last();
			++Night.Steps;
			Night.Iron += bIron ? 1 : 0;
			Night.FramesAfter = Frames;
		}

		AARandom::FGame& Game;
		FDelegateHandle Handle;
		bool bNight = false;
		int32 SlotNow = -1;
		TMap<int32, FVector2D> Speeds;  // of the slot under way: sum of the speeds, and steps with work
		TMap<int32, double> Blooms;
		double LastFrames = 0.0;
	};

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
 * nothing grows, sledge, orders and nights come as they should, and a game loaded after the fifth day goes on the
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
	AATenDays::FNights Watch(Game);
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
			Game.Heat->AdvanceSim(100.0, true);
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

		// The night of this day.
		const TArray<FAANightResult>& Nights = Game.Night->GetNights();
		if (TestTrue(FString::Printf(TEXT("day %d: %d nights judged, %d seen"), Day, Nights.Num(), Watch.Nights.Num()), Watch.Nights.Num() == Day && Nights.Num() == FMath::Min(Day, 40)))
		{
			const FAANightResult& Told = Nights.Last();
			const AATenDays::FNights::FNight& Seen = Watch.Nights.Last();
			const double Share = static_cast<double>(Seen.Iron) / FMath::Max(Seen.Steps, 1);
			const int32 Frames = FMath::RoundToInt32(Seen.FramesAfter - Seen.FramesBefore);
			const bool bPassed = Share >= AANight::IronShare && Frames >= AANight::LeastFrames && Seen.Lowest >= AANight::LeastSpeed;
			TestTrue(FString::Printf(TEXT("day %d: a night of %d steps"), Day, Seen.Steps), FMath::Abs(Seen.Steps - 14000) <= 1);
			TestEqual(FString::Printf(TEXT("day %d: iron for this share of the night"), Day), Told.IronShare, Share, 3.0 / 14000.0);
			TestEqual(FString::Printf(TEXT("day %d: frames in the night"), Day), Told.Frames, Frames);
			TestEqual(FString::Printf(TEXT("day %d: the slowest machine's speed"), Day), Told.SlowestSpeed, Seen.Lowest, 1.0e-6);
			TestEqual(FString::Printf(TEXT("day %d: passed or not"), Day), Told.bPassed, bPassed);
		}

		FAAGoods InStore;
		Game.Heat->GetStoreGoods(Game.Build->GetStationStore(), InStore);
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		const SIZE_T Memory = FPlatformMemory::GetStats().UsedPhysical;
		const int32 SaveLength = Game.Saves->SaveToString().Len();
		FAARoomView Room;
		Game.Heat->GetRoomView(AABuild::GridToWorld(FVector(2.0, 8.0, 1.5)), Room);
		const FAANightResult* Last = Nights.Num() > 0 ? &Nights.Last() : nullptr;
		UE_LOG(LogAboveAmbient, Display, TEXT("AATenDays: day %d: %d sledges, order %d, night %s (iron %.1f %%, %d frames, slowest %.2f), %.0f frames made so far, room %.1f C; in the store: %s; %.4f ms a step, %.1f MB, save of %d kB"),
			Day, Sledges, Goods.GetPage().Order, Last && Last->bPassed ? TEXT("passed") : TEXT("not passed"), Last ? Last->IronShare * 100.0 : 0.0, Last ? Last->Frames : 0, Last ? Last->SlowestSpeed : 0.0,
			Game.Heat->GetMadeSoFar(TEXT("frame")), Room.Celsius, *InStore.ToText().ToString(), Game.Heat->GetStats().MeanStepMs, static_cast<double>(Memory) / 1048576.0, SaveLength / 1000);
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

	TestEqual(TEXT("a sledge every morning"), Sledges, Days);
	TestEqual(TEXT("with 900 kg of timber each"), SledgeKg, 900.0 * Days);
	TestTrue(FString::Printf(TEXT("the heat's book moved by %.2e of what there is in an hour, at the most"), WorstHeat), WorstHeat < 1.0e-9);
	TestTrue(FString::Printf(TEXT("the goods' mass moved by %.2e kg in an hour, at the most"), WorstMass), WorstMass < 1.0e-6);
	TestTrue(TEXT("iron was made, and frames"), Game.Heat->GetMadeSoFar(TEXT("iron_bloom")) > 5.0 * Days && Game.Heat->GetMadeSoFar(TEXT("frame")) > 3.0 * Days);
	UE_LOG(LogAboveAmbient, Display, TEXT("AATenDays: %d days in %.1f s, %d of %d nights passed, heat's book off by %.1e of itself an hour, goods by %.1e kg; the loaded game took %.1f s, F pressed %d times"),
		Days, Seconds, Game.Night->GetNightBook().CountPassed(), Game.Night->GetNightBook().CountJudged(), WorstHeat, WorstMass, CopySeconds, Presses);
	return true;
}

#endif
