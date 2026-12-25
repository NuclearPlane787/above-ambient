#include "AAFastTime.h"

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AANightRules.h"
#include "AANightSubsystem.h"
#include "AAPanels.h"
#include "AAPlayerController.h"
#include "AATimeOfDaySubsystem.h"
#include "Engine/World.h"

namespace AAFastTimeParts
{
	bool IsBusy(const FAAMachineView& View)
	{
		return View.Work == EAAWork::Working || View.Work == EAAWork::HeatingUp;
	}

	/** Slower than this share of its full speed, by the whole percent that the player reads (AAPanels::Percent). */
	bool IsBelow(double Speed, double Share)
	{
		return FMath::FloorToInt32(Speed * 100.0 + 1.0e-6) < FMath::RoundToInt32(Share * 100.0);
	}

	/** What comes into a store: what is being made by the machines that work from it, and what they can make from that. */
	TSet<FName> WhatIsComing(int32 Store, TConstArrayView<FAAMachineView> Machines, FAARunWatch::FRecipesOf RecipesOf)
	{
		auto AddGoods = [](TSet<FName>& Coming, const FAAGoods& Goods)
		{
			const int32 Before = Coming.Num();
			for (const FAAGoodsLine& Line : Goods.Lines)
			{
				Coming.Add(Line.Item);
			}
			return Coming.Num() != Before;
		};

		// What the batches in hand will give.
		TSet<FName> Coming;
		for (const FAAMachineView& Machine : Machines)
		{
			if (Machine.StorePieceId == Store && IsBusy(Machine))
			{
				const FName Batch = !Machine.Recipe.IsNone() ? Machine.Recipe : Machine.Recipes.Num() > 0 ? Machine.Recipes[0] : FName();
				for (const FAARecipeView& Recipe : RecipesOf(Machine.Type))
				{
					if (Recipe.Id == Batch)
					{
						AddGoods(Coming, Recipe.Out);
					}
				}
			}
		}
		// And what the others make of that, step by step: bloom, bar, plate.
		bool bMore = Coming.Num() > 0;
		for (int32 Step = 0; bMore && Step < 8; ++Step)
		{
			bMore = false;
			for (const FAAMachineView& Machine : Machines)
			{
				if (Machine.StorePieceId != Store || !(IsBusy(Machine) || Machine.Work == EAAWork::WaitingForGoods))
				{
					continue;
				}
				for (const FAARecipeView& Recipe : RecipesOf(Machine.Type))
				{
					if (Machine.Recipes.Contains(Recipe.Id) && Recipe.In.Lines.ContainsByPredicate([&Coming](const FAAGoodsLine& Line) { return Coming.Contains(Line.Item); }))
					{
						bMore |= AddGoods(Coming, Recipe.Out);
					}
				}
			}
		}
		return Coming;
	}
}

void FAARunWatch::Begin(TConstArrayView<FAAMachineView> Machines, FRecipesOf RecipesOf)
{
	Running.Reset();
	Look(Machines, RecipesOf);
}

TArray<int32> FAARunWatch::Look(TConstArrayView<FAAMachineView> Machines, FRecipesOf RecipesOf)
{
	using namespace AAFastTimeParts;
	// By store, and worked out once in a look, however many machines wait there.
	TMap<int32, TSet<FName>> Coming;
	auto Runs = [&](const FAAMachineView& View)
	{
		if (View.Work != EAAWork::WaitingForGoods || View.Missing.IsEmpty() || View.StorePieceId == 0)
		{
			return IsBusy(View);
		}
		const TSet<FName>* Goods = Coming.Find(View.StorePieceId);
		Goods = Goods ? Goods : &Coming.Add(View.StorePieceId, WhatIsComing(View.StorePieceId, Machines, RecipesOf));
		return !View.Missing.Lines.ContainsByPredicate([Goods](const FAAGoodsLine& Line) { return !Goods->Contains(Line.Item); });
	};
	TArray<int32> Stopped;
	TSet<int32> Now;
	for (int32 Index = 0; Index < Machines.Num(); ++Index)
	{
		const FAAMachineView& View = Machines[Index];
		if (Runs(View))
		{
			Now.Add(View.PieceId);
		}
		else if (Running.Contains(View.PieceId) && View.Work != EAAWork::Off && View.Work != EAAWork::NoRecipe)
		{
			Stopped.Add(Index);
		}
	}
	Running = MoveTemp(Now);
	return Stopped;
}

TArray<int32> FAARunWatch::LookForSlow(TConstArrayView<FAAMachineView> Machines)
{
	using namespace AAFastTimeParts;
	SeeWhoIsWell(Machines);
	TArray<int32> Fallen;
	for (int32 Index = 0; Index < Machines.Num(); ++Index)
	{
		const FAAMachineView& View = Machines[Index];
		const bool bStopped = View.Work == EAAWork::TooCold || View.Work == EAAWork::TooHot;
		if (!View.bHasLimits || !(bStopped || View.Work == EAAWork::Working))
		{
			continue;  // what waits for goods is slow only once it has them
		}
		const int32 Below = bStopped || IsBelow(View.Speed, AANight::LeastSpeed) ? 2 : IsBelow(View.Speed, SlowSpeed) ? 1 : 0;
		if (Below > Slow.FindRef(View.PieceId))
		{
			Slow.Add(View.PieceId, Below);
			if (!bStopped)
			{
				Fallen.Add(Index);
			}
		}
	}
	Fallen.StableSort([&Machines](int32 A, int32 B) { return Machines[A].Speed < Machines[B].Speed; });
	return Fallen;
}

void FAARunWatch::SeeWhoIsWell(TConstArrayView<FAAMachineView> Machines)
{
	for (auto Known = Slow.CreateIterator(); Known; ++Known)
	{
		const FAAMachineView* View = Machines.FindByPredicate([&Known](const FAAMachineView& One) { return One.PieceId == Known.Key(); });
		if (View == nullptr || !AAFastTimeParts::IsBelow(View->Speed, WellSpeed))
		{
			Known.RemoveCurrent();
		}
	}
}

FText FAARunWatch::SlowText(const FText& Name, const FAAMachineView& View)
{
	return FText::Format(AAPanels::HeldBack(View) == AAPanels::EHeldBack::Cold
		? NSLOCTEXT("AboveAmbient", "Fast_SlowCold", "{0}: too cold at {1}, speed {2}.")
		: NSLOCTEXT("AboveAmbient", "Fast_SlowHot", "{0}: too hot at {1}, speed {2}."), Name, AAPanels::FeltText(View), AAPanels::Percent(View.Speed));
}

UAAFastTimeComponent::UAAFastTimeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Also in a pause: a key let go then must not be missed.
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

void UAAFastTimeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	SetHeld(false);
	Super::EndPlay(Reason);
}

void UAAFastTimeComponent::SetHeld(bool bInHeld)
{
	if (bHeld == bInHeld)
	{
		return;
	}
	bHeld = bInHeld;
	bKeySeen = false;
	StopText = FText::GetEmpty();
	if (bHeld)
	{
		Begin();
	}
	else
	{
		End();
	}
}

void UAAFastTimeComponent::StartOver(const TMap<int32, int32>& ToldSlow)
{
	Watch.SetToldSlow(ToldSlow);
	if (bHeld)
	{
		SetHeld(false);
		SetHeld(true);
	}
}

void UAAFastTimeComponent::Begin()
{
	const UWorld* World = GetWorld();
	const UAATimeOfDaySubsystem* Clock = World ? World->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr;
	if (Clock == nullptr || Clock->GetGameSpeed() <= 0.0 || World->IsPaused())
	{
		return;  // time stands still: there is nothing to make faster
	}
	bFast = true;
	BaseSpeed = SetSpeed = Clock->GetGameSpeed();
	HeldSeconds = 0.0;
	Asked = 1.0;
	Real = FastSpeed;
	SampleSeconds = 0.0;
	SampleSim = GetSimSeconds();
	TArray<FAAMachineView> Machines;
	GatherMachines(Machines);
	Watch.Begin(Machines, [World](EAAPieceType Type) -> const TArray<FAARecipeView>& { return AAPanels::RecipesOf(*World, Type); });
	const UAANightSubsystem* Night = World->GetSubsystem<UAANightSubsystem>();
	SeenMoments = Night ? Night->CountMoments() : 0;
}

void UAAFastTimeComponent::End()
{
	if (!bFast)
	{
		return;
	}
	bFast = false;
	UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr;
	// If somebody else has set the speed meanwhile, that stands.
	if (Clock && FMath::IsNearlyEqual(Clock->GetGameSpeed(), SetSpeed, 1.0e-6))
	{
		Clock->SetGameSpeed(BaseSpeed);
	}
}

void UAAFastTimeComponent::LetGo(const FText& Why)
{
	End();
	StopText = Why;
	if (AAAPlayerController* Controller = Cast<AAAPlayerController>(GetOwner()))
	{
		Controller->SetNotice(StopText.ToString());
	}
}

void UAAFastTimeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const UWorld* World = GetWorld();
	if (!bHeld || World == nullptr)
	{
		SeeWhoIsWell();
		return;
	}

	// The key's release can get lost (in a pause, or when the window loses the focus). So once the key itself
	// has been seen down, it is asked every frame.
	const APlayerController* Player = Cast<APlayerController>(GetOwner());
	const bool bKeyDown = Player && Player->IsInputKeyDown(EKeys::F);
	bKeySeen |= bKeyDown;
	if (World->IsPaused() || (bKeySeen && !bKeyDown))
	{
		SetHeld(false);
		return;
	}
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (!bFast || Clock == nullptr)
	{
		SeeWhoIsWell();
		return;  // it has let go by itself: the key must come up first
	}
	if (!FMath::IsNearlyEqual(Clock->GetGameSpeed(), SetSpeed, 1.0e-6))
	{
		End();  // somebody else has taken the clock
		return;
	}

	TArray<FAAMachineView> Machines;
	GatherMachines(Machines);
	auto TellOf = [this, World, &Machines](const TArray<int32>& Told, bool bStopped)
	{
		const FAAMachineView& First = Machines[Told[0]];
		FText Name = AAPanels::MachineName(*World, First.PieceId);
		if (Name.IsEmpty())
		{
			Name = AABuild::DisplayName(First.Type);
		}
		const FText Why = bStopped ? FText::Format(NSLOCTEXT("AboveAmbient", "Fast_Stopped", "{0}: {1}"), Name, AAPanels::WorkLine(First)) : FAARunWatch::SlowText(Name, First);
		LetGo(Told.Num() == 1 ? Why : FText::Format(NSLOCTEXT("AboveAmbient", "Fast_StoppedMore", "{0} And {1} more."), Why, FText::AsNumber(Told.Num() - 1)));
	};

	// Has a machine stopped since the last frame? Those that got slow just then are counted with it.
	TArray<int32> Stopped = Watch.Look(Machines, [World](EAAPieceType Type) -> const TArray<FAARecipeView>& { return AAPanels::RecipesOf(*World, Type); });
	if (Stopped.Num() > 0)
	{
		Stopped.Append(Watch.LookForSlow(Machines));
		TellOf(Stopped, /*bStopped*/ true);
		return;
	}

	// Has something come that nobody should run past?
	const UAANightSubsystem* Night = World->GetSubsystem<UAANightSubsystem>();
	if (Night && Night->CountMoments() != SeenMoments)
	{
		LetGo(Night->GetLastMoment());
		return;
	}

	// Is a machine slow of which nobody was told? After the night's verdict: the sledge that comes with it sets machines
	// to work that waited in the heat. They are told of when the key is pressed again.
	const TArray<int32> Slow = Watch.LookForSlow(Machines);
	if (Slow.Num() > 0)
	{
		TellOf(Slow, /*bStopped*/ false);
		return;
	}

	HeldSeconds += DeltaTime;
	Asked = FMath::Lerp(1.0, FastSpeed, FMath::Clamp(HeldSeconds / RiseSeconds, 0.0, 1.0));
	Clock->SetGameSpeed(BaseSpeed * Asked);
	SetSpeed = Clock->GetGameSpeed();

	// How fast it really goes, twice a second, by the steps the sim has taken. The clock follows them. While the
	// speed still rises there is nothing to compare with.
	SampleSeconds += DeltaTime;
	if (HeldSeconds <= RiseSeconds + DeltaTime)
	{
		SampleSeconds = 0.0;
		SampleSim = GetSimSeconds();
	}
	else if (SampleSeconds >= 0.5)
	{
		const double Now = GetSimSeconds();
		Real = FMath::Clamp((Now - SampleSim) / SampleSeconds / BaseSpeed, 0.0, FastSpeed);
		SampleSeconds = 0.0;
		SampleSim = Now;
	}
}

void UAAFastTimeComponent::SeeWhoIsWell()
{
	// In every frame: a look now and then would come at other moments in a loaded game than in the one that was saved.
	if (Watch.GetToldSlow().Num() > 0)
	{
		TArray<FAAMachineView> Machines;
		GatherMachines(Machines);
		Watch.SeeWhoIsWell(Machines);
	}
}

double UAAFastTimeComponent::GetSimSeconds() const
{
	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (Heat && Heat->IsReady())
	{
		return static_cast<double>(Heat->GetStepCount()) * Heat->GetStepSeconds();
	}
	const UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr;
	return Clock ? (Clock->GetDay() * 24.0 + Clock->GetHours()) * 3600.0 / UAATimeOfDaySubsystem::ClockSecondsPerSimSecond() : 0.0;
}

void UAAFastTimeComponent::GatherMachines(TArray<FAAMachineView>& Out) const
{
	if (MachineSource)
	{
		MachineSource(Out);
		return;
	}
	const UWorld* World = GetWorld();
	const UAABuildSubsystem* Build = World ? World->GetSubsystem<UAABuildSubsystem>() : nullptr;
	const UAAHeatBridgeSubsystem* Heat = World ? World->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (Build == nullptr || Heat == nullptr)
	{
		return;
	}
	for (const FAAPiece& Piece : Build->GetPieces())
	{
		FAAMachineView View;
		if (AABuild::IsMachine(Piece.Type) && Heat->GetMachineView(Piece.Id, View))
		{
			View.PieceId = Piece.Id;
			View.Type = Piece.Type;
			Out.Add(MoveTemp(View));
		}
	}
}
