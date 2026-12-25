#include "AANightScenes.h"

#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	/** The present limits of crusher, press and assembler: full speed from -5 to 70 degrees, none at -20 and 90. */
	double MadeUpSpeed(double Celsius)
	{
		return FMath::Clamp(FMath::Min((Celsius + 20.0) / 15.0, (90.0 - Celsius) / 20.0), 0.0, 1.0);
	}

	/** A workshop that is played through nights and orders step by step, as the sim would. */
	class FMadeUpWorkshop
	{
	public:
		explicit FMadeUpWorkshop(AANightScenes::FScene& InScene) : Scene(InScene) { Scene.Hours = 16.5; }

		FAANightSample Now;       // the step at hand; a scene fills in iron, frames and machines
		double FramesPerNight = 4.0;

		/** Plays until a time since the start; What fills in every step. */
		void PlayUntil(double Hours, TFunctionRef<void(FMadeUpWorkshop&)> What)
		{
			const int32 Steps = FMath::Min(FMath::RoundToInt32((Hours - Scene.Hours) * 1000.0), 24 * 1000 * 60);
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				Scene.Hours += 0.001;
				Made += FramesPerNight / 14000.0;
				Now = FAANightSample();
				Now.Hours = Scene.Hours;
				Now.bIron = true;
				Now.Frames = FMath::FloorToDouble(Made);
				What(*this);
				const bool bPassedBefore = Scene.Nights.CountPassed() > 0;
				const bool bHadItsFrames = Scene.Nights.HasItsFrames();
				const FAANightBook::EEvent Event = Scene.Nights.Step(Now);
				if (!bHadItsFrames && Scene.Nights.HasItsFrames())
				{
					Say(AANight::FramesText());
				}
				if (Event == FAANightBook::EEvent::Lost)
				{
					Say(AANight::LostText(*Scene.Nights.GetTonight()));
				}
				if (Event == FAANightBook::EEvent::Ended)
				{
					Say(AANight::VerdictText(Scene.Nights.GetNights().Last(), !bPassedBefore));
				}
				FAAOrderNews News;
				if (Scene.Orders.Step(Scene.Hours,
					[this](FName Item) { return Item == TEXT("frame") ? FMath::FloorToDouble(Made) : Scene.Hours > 17.2 ? 1.0 : 0.0; },
					[this](FName) { return FMath::FloorToDouble(Made) - Taken; },
					[this](const FAAGoods& Goods) { Taken += Goods.Count(TEXT("frame")); return true; }, News))
				{
					Say(News.Text);
					Say(News.Besides);
				}
			}
		}

		void Say(const FText& Text)
		{
			if (Text.IsEmpty())
			{
				return;
			}
			FAAMessage Message;
			Message.Text = Text;
			Message.Hours = Scene.Hours;
			Scene.News.Add(Message);
		}

		/** Whether it is between two times of the clock now; the second may lie after midnight. */
		bool IsBetween(double From, double To) const
		{
			const double Time = FMath::Fmod(Scene.Hours, 24.0);
			return From <= To ? Time >= From && Time < To : Time >= From || Time < To;
		}
		double Outdoors() const { return UAATimeOfDaySubsystem::AmbientCelsiusAt(FMath::Fmod(Scene.Hours, 24.0)); }

		/** A fire: at work, or not. */
		void AddFire(const TCHAR* Name, bool bWorks)
		{
			FAANightMachineSample& Machine = Now.Machines.AddDefaulted_GetRef();
			Machine.PieceId = Now.Machines.Num();
			Machine.Name = FText::FromString(Name);
			Machine.bHasWork = bWorks;
		}
		/** A machine that feels this temperature, and works so long in every stretch of Cycle hours. */
		void AddMachine(const TCHAR* Name, double Celsius, double Works, double Cycle, bool bStopped = false)
		{
			FAANightMachineSample& Machine = Now.Machines.AddDefaulted_GetRef();
			Machine.PieceId = Now.Machines.Num();
			Machine.Name = FText::FromString(Name);
			Machine.Speed = bStopped ? 0.0 : MadeUpSpeed(Celsius);
			Machine.bHasWork = bStopped || Machine.Speed < 0.3 || FMath::Fmod(Scene.Hours + Now.Machines.Num() * 0.37, Cycle) < Works;
			Machine.bCold = Celsius < 30.0;
			Machine.FeltCelsius = Celsius;
		}

	private:
		AANightScenes::FScene& Scene;
		double Made = 0.2;
		double Taken = 0.0;
	};

	/** A closed hut: warm enough for all, a little less towards morning by the door. */
	void PlayWarmHut(FMadeUpWorkshop& Shop)
	{
		const double Dusk = Shop.IsBetween(17.5, 17.72) ? 1.0 : 0.0;
		Shop.Now.bIron = Dusk == 0.0;
		Shop.Now.NoIron = EAANoIron::HeatingUp;
		Shop.AddFire(TEXT("Stove"), Shop.IsBetween(17.0, 23.6));
		Shop.AddFire(TEXT("Kiln"), Shop.IsBetween(18.0, 20.2) || Shop.IsBetween(21.0, 23.4));
		Shop.AddFire(TEXT("Bloomery"), true);
		Shop.AddMachine(TEXT("Crusher"), 31.0 + Shop.Outdoors(), 0.15, 1.0);
		Shop.AddMachine(TEXT("Press"), 13.5 + Shop.Outdoors(), 0.6, 1.0);
		Shop.AddMachine(TEXT("Assembler"), 24.0 + Shop.Outdoors(), 0.95, 1.55);
	}

	/** The warm hut, but the press was set up outside first and carried in at 17:59, and a second kiln went back into its crate unused. */
	void PlayMoved(FMadeUpWorkshop& Shop)
	{
		PlayWarmHut(Shop);
		FAANightMachineSample& Press = Shop.Now.Machines[4];
		if (Shop.IsBetween(12.0, 17.99))
		{
			Press.Speed = 0.66;
			Press.bHasWork = true;
			Press.FeltCelsius = Shop.Outdoors();
			Shop.AddFire(TEXT("Kiln 2"), false);
		}
		else if (Shop.IsBetween(17.99, 18.05))
		{
			Shop.Now.Machines.RemoveAt(4);
		}
		else
		{
			Press.PieceId = 20;
		}
	}

	/** Everything under the open sky. */
	void PlayOutdoors(FMadeUpWorkshop& Shop)
	{
		if (Shop.IsBetween(22.168, 23.668))
		{
			Shop.Now.bIron = false;
			Shop.Now.NoIron = EAANoIron::NoGoods;
			Shop.Now.Missing = TEXT("charcoal");
		}
		Shop.AddFire(TEXT("Kiln"), Shop.IsBetween(17.8, 21.4) || Shop.IsBetween(22.4, 0.6));
		Shop.AddFire(TEXT("Bloomery"), Shop.Now.bIron);
		Shop.AddMachine(TEXT("Crusher"), 6.0 + Shop.Outdoors(), 0.15, 1.0);
		Shop.AddMachine(TEXT("Press"), Shop.Outdoors(), 0.6, 1.0, Shop.IsBetween(5.0, 7.6));
		Shop.AddMachine(TEXT("Assembler"), 1.6 + Shop.Outdoors(), 0.95, 1.55);
	}

	/** A small shut hut with two bloomeries: hotter by the hour. */
	void PlayHotHut(FMadeUpWorkshop& Shop)
	{
		const double Since = FMath::Fmod(Shop.Now.Hours - 17.5 + 24.0, 24.0);
		const double Hut = 96.0 - 78.0 * FMath::Exp(-Since / 4.2);
		Shop.AddFire(TEXT("Stove"), Shop.IsBetween(17.0, 18.3));
		Shop.AddFire(TEXT("Kiln"), Shop.IsBetween(18.0, 20.2));
		Shop.AddFire(TEXT("Bloomery"), true);
		Shop.AddFire(TEXT("Bloomery 2"), !Shop.IsBetween(3.0, 4.1));
		Shop.AddMachine(TEXT("Crusher"), FMath::Min(90.0, Hut + 11.0), 0.15, 1.0, Shop.IsBetween(0.7, 7.6));
		Shop.AddMachine(TEXT("Press"), FMath::Min(90.0, Hut + 1.5), 0.6, 1.0, Shop.IsBetween(5.35, 7.6));
		Shop.AddMachine(TEXT("Assembler"), Hut - 8.0, 0.95, 1.55);
	}
}

const TArray<FString>& AANightScenes::Names()
{
	static const TArray<FString> All = { TEXT("first"), TEXT("underway"), TEXT("late"), TEXT("passed"), TEXT("order"), TEXT("cold"), TEXT("hot"), TEXT("moved"), TEXT("tonight"), TEXT("many") };
	return All;
}

bool AANightScenes::Make(const FString& Name, FScene& Out)
{
	Out = FScene();
	FMadeUpWorkshop Shop(Out);
	const double Morning = 24.0 + 7.8;
	if (Name == TEXT("first"))
	{
		Shop.PlayUntil(16.7, &PlayWarmHut);
	}
	else if (Name == TEXT("underway"))
	{
		Shop.FramesPerNight = 2.4;
		Shop.PlayUntil(25.2, &PlayOutdoors);
	}
	else if (Name == TEXT("late"))
	{
		Shop.FramesPerNight = 6.0;
		Shop.PlayUntil(30.2, &PlayWarmHut);
	}
	else if (Name == TEXT("passed"))
	{
		Shop.FramesPerNight = 2.4;
		Shop.PlayUntil(Morning, &PlayOutdoors);
		Shop.FramesPerNight = 6.0;
		Shop.PlayUntil(Morning + 24.0, &PlayWarmHut);
	}
	else if (Name == TEXT("order"))
	{
		// The third order stands, with the time it has left, and what came for the second one: the most the board says of orders.
		Shop.FramesPerNight = 6.0;
		Shop.PlayUntil(Morning + 24.0, &PlayWarmHut);
	}
	else if (Name == TEXT("cold"))
	{
		Shop.FramesPerNight = 2.4;
		Shop.PlayUntil(Morning, &PlayOutdoors);
	}
	else if (Name == TEXT("hot"))
	{
		Shop.PlayUntil(Morning, &PlayWarmHut);
		Shop.PlayUntil(Morning + 24.0, &PlayHotHut);
	}
	else if (Name == TEXT("moved"))
	{
		Shop.PlayUntil(Morning, &PlayMoved);
	}
	else if (Name == TEXT("tonight"))
	{
		Shop.PlayUntil(Morning, &PlayWarmHut);
		Shop.PlayUntil(Morning + 24.0, &PlayHotHut);
		Shop.FramesPerNight = 2.4;
		Shop.PlayUntil(73.2, &PlayOutdoors);
	}
	else if (Name == TEXT("many"))
	{
		Shop.FramesPerNight = 9.0;
		Shop.PlayUntil(Morning + 7 * 24.0, &PlayWarmHut);
		Shop.PlayUntil(Morning + 8 * 24.0, [](FMadeUpWorkshop& Each)
		{
			PlayHotHut(Each);
			for (int32 Number = 2; Number <= 14; ++Number)
			{
				Each.AddMachine(*FString::Printf(TEXT("Press %d"), Number), Number * 3.0 + Each.Outdoors(), 0.6, 1.0);
			}
		});
	}
	else
	{
		return false;
	}
	return true;
}

void AANightScenes::Apply(UWorld* World)
{
	FString Name;
	if (World == nullptr || !FParse::Value(FCommandLine::Get(), TEXT("AAShowNight="), Name))
	{
		return;
	}
	FScene Scene;
	UAANightSubsystem* Night = World->GetSubsystem<UAANightSubsystem>();
	if (Night == nullptr || !Make(Name, Scene))
	{
		UE_LOG(LogAboveAmbient, Warning, TEXT("AAScenario: -AAShowNight=%s: there are only %s"), *Name, *FString::Join(Names(), TEXT(", ")));
		return;
	}
	// The last one as if it had just been said, so that the status panel shows it.
	if (Scene.News.Num() > 0)
	{
		Scene.News.Last().SaidAt = Night->GetNewsSeconds();
	}
	Night->ShowMadeUp(Scene.Nights, Scene.Orders, Scene.News);
	float Asked = 0.0f;
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (Clock && !FParse::Value(FCommandLine::Get(), TEXT("AAHour="), Asked))
	{
		Clock->SetHours(FMath::Fmod(Scene.Hours, 24.0));
	}
}
