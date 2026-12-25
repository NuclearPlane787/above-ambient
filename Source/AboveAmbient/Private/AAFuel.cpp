#include "AAFuel.h"

namespace AAFuelParts
{
	using namespace AAFuel;

	constexpr double Never = TNumericLimits<double>::Max();
	/** Kelvin. A hearth this close to a temperature has it. */
	constexpr double Same = 0.01;
	/** Seconds of full fire that a fire takes out of the store at a time (FAAProcessSystem::StoreFuelSeconds). */
	constexpr double PortionSeconds = 10.0;
	/**
	 * What a machine's body gives to the air round it, kW for a kelvin and a square metre, as the sim has it in the open.
	 * A cold machine's body gets warm in the first hour, and from then on the hearth loses less to it: 3 % less in a kiln.
	 */
	constexpr double SkinKilowatts = 0.0095;
	/** Far more changes than ten days of many fires have. */
	constexpr int32 MostChanges = 20000;

	const FAARecipeView* FindRecipe(TConstArrayView<FAARecipeView> Recipes, FName Id)
	{
		const int32 Index = Id.IsNone() ? INDEX_NONE : Recipes.IndexOfByPredicate([Id](const FAARecipeView& Recipe) { return Recipe.Id == Id; });
		return Recipes.IsValidIndex(Index) ? &Recipes[Index] : nullptr;
	}
	const FAARecipeView* FindRecipe(const FFire& Fire, FName Id) { return FindRecipe(Fire.Recipes, Id); }

	/** What a machine makes after the batch in hand. */
	const FAARecipeView* NextRecipe(const FAAMachineView& View, TConstArrayView<FAARecipeView> Recipes)
	{
		return View.Recipes.Num() > 0 ? FindRecipe(Recipes, View.Recipes[0]) : nullptr;
	}

	/** The fuels that a recipe takes as goods, one after the other. */
	template <typename FuncType>
	void ForEachFuelIn(const FAARecipeView& Recipe, const FAAFireView& Fire, FuncType&& Func)
	{
		for (const FAAGoodsLine& Line : Recipe.In.Lines)
		{
			if (Fire.Fuels.ContainsByPredicate([&Line](const FAAFireView::FFuel& Fuel) { return Fuel.Item == Line.Item; }))
			{
				Func(Line);
			}
		}
	}

	/** Seconds in which something that goes from one temperature towards another, and ever slower, passes a third. */
	double SecondsUntil(double From, double Towards, double Passes, double Seconds)
	{
		if (FMath::Abs(Passes - From) <= Same)
		{
			return 0.0;
		}
		const double Ratio = (Towards - From) / (Towards - Passes);
		return FMath::IsFinite(Ratio) && Ratio > 1.0 ? Seconds * FMath::Loge(Ratio) : Never;
	}

	/** How warm a machine's body gets round a hearth that is held at a temperature. */
	double BodyRound(EAAPieceType Type, const FAAFireView& Fire, double HearthCelsius, double AirCelsius)
	{
		const FIntVector Cells = AABuild::MachineCells(Type);
		const double Skin = SkinKilowatts * (2.0 * (Cells.X + Cells.Y) * Cells.Z + Cells.X * Cells.Y);
		return AirCelsius + (HearthCelsius - AirCelsius) * Fire.ShellKilowattsPerKelvin / (Fire.ShellKilowattsPerKelvin + Skin);
	}

	/** Kilowatts of fire that hold a hearth at a temperature, with a machine's body and a batch's heat as they are. */
	double KilowattsToHold(const FAAFireView& Fire, double HearthCelsius, double BodyCelsius, double BatchKilowatts)
	{
		return FMath::Clamp((Fire.ShellKilowattsPerKelvin * (HearthCelsius - BodyCelsius) - BatchKilowatts) / (1.0 - Fire.FlueShare), 0.0, Fire.MostKilowatts);
	}

	/** One fire that is played on. */
	struct FRun
	{
		const FFire* Of = nullptr;
		const FAARecipeView* InHand = nullptr;   // the batch in hand
		const FAARecipeView* Next = nullptr;     // what comes after it; none for a stove
		double Left = 0.0;                       // seconds the batch in hand still takes
		double Hearth = 0.0;
		TArray<double, TInlineAllocator<4>> Box; // kg of each of its fuels that it has taken out of the store and not burnt yet
		FAAGoods Made;                           // what its batches have put into the store
		bool bOut = false;                       // it found too little: from then on it takes nothing

		// What it does until the next change.
		int32 Burns = INDEX_NONE;                // one of its fuels
		double KgPerSecond = 0.0;
		double Towards = 0.0;                    // where its hearth goes, if it were to go on for ever
		double Until = Never;                    // seconds until it changes by itself

		const FAAFireView& Fire() const { return *Of->Kind; }
		bool HasHearth() const { return Fire().HearthKilojoulesPerKelvin > 0.0; }
		double Tau() const { return Fire().HearthKilojoulesPerKelvin / Fire().ShellKilowattsPerKelvin; }
		/** How warm its body gets round a hearth that is held at a temperature. */
		double BodyAround(double Celsius) const
		{
			return FMath::Max(Of->View.BodyCelsius, BodyRound(Of->View.Type, Fire(), Celsius, Of->View.FeltCelsius));
		}
		const FAARecipeView* Recipe() const { return InHand ? InHand : Next; }

		FRun(const FFire& InOf, const FAAGoods& Store) : Of(&InOf)
		{
			const FAAMachineView& View = InOf.View;
			InHand = FindRecipe(InOf, View.Recipe);
			Next = NextRecipe(View, InOf.Recipes);
			Left = InHand ? InHand->BatchSeconds * (1.0 - FMath::Clamp(View.Progress, 0.0, 1.0)) : 0.0;
			Hearth = View.HearthCelsius;
			for (const FAAFireView::FFuel& Fuel : Fire().Fuels)
			{
				// What it holds of a fuel is its batch's and its fire's.
				Box.Add(FMath::Max(0.0, View.Inside.Count(Fuel.Item) - (InHand ? InHand->In.Count(Fuel.Item) : 0.0)));
			}
		}

		/** Ends and begins batches, and sees what the fire does from here on. False if it finds too little of a fuel, and which. */
		bool Settle(FAAGoods& Store, FName& OutLacks)
		{
			Burns = INDEX_NONE;
			KgPerSecond = 0.0;
			Until = Never;
			double Kilowatts = Fire().MostKilowatts;
			if (HasHearth())
			{
				if (InHand && Left <= 1.0e-6)
				{
					for (const FAAGoodsLine& Line : InHand->Out.Lines)
					{
						Store.Add(Line.Item, Line.Quantity);  // the charcoal of a kiln goes to the others
						Made.Add(Line.Item, Line.Quantity);
					}
					InHand = nullptr;
				}
				if (Recipe() == nullptr)
				{
					bOut = true;  // told to make nothing more
					return true;
				}
				const double Low = Recipe()->LowCelsius;
				const double High = Recipe()->HighCelsius;
				const double Aim = (Low + High) * 0.5;
				bool bWorks = Hearth >= Low - Same && Hearth <= High + Same;
				if (InHand == nullptr)
				{
					// The fire burns only while the goods for a batch are there, and the batch takes them when the hearth is right.
					ForEachFuelIn(*Next, Fire(), [&](const FAAGoodsLine& Line)
					{
						OutLacks = Store.Count(Line.Item) < Line.Quantity - AAGoods::Tolerance ? Line.Item : OutLacks;
					});
					if (!OutLacks.IsNone())
					{
						bOut = true;
						return false;
					}
					if (bWorks)
					{
						ForEachFuelIn(*Next, Fire(), [&Store](const FAAGoodsLine& Line) { Store.Add(Line.Item, -Line.Quantity); });
						InHand = Next;
						Left = Next->BatchSeconds;
					}
				}
				const double Given = InHand && bWorks ? InHand->HeatKilowatts : 0.0;
				const double Shell = Fire().ShellKilowattsPerKelvin;
				const double Body = Of->View.BodyCelsius;
				const double Fired = 1.0 - Fire().FlueShare;
				if (Hearth > Aim + Same)
				{
					// Too hot: the fire is out, and what the batch gives goes up the flue.
					Kilowatts = 0.0;
					Towards = Body + FMath::Min(Given, 0.0) / Shell;
					Until = SecondsUntil(Hearth, Towards, bWorks ? Aim : High, Tau());
				}
				else if (Hearth < Aim - Same)
				{
					Towards = Body + (Kilowatts * Fired + Given) / Shell;
					Until = SecondsUntil(Hearth, Towards, bWorks ? Aim : Low, Tau());
				}
				else
				{
					Kilowatts = KilowattsToHold(Fire(), Aim, BodyAround(Aim), Given);
					Towards = Aim;
				}
				if (InHand && bWorks)
				{
					Until = FMath::Min(Until, Left);
				}
			}
			if (Kilowatts > 0.0)
			{
				for (int32 Fuel = 0; Fuel < Fire().Fuels.Num() && Burns == INDEX_NONE; ++Fuel)
				{
					Burns = Store.Count(Fire().Fuels[Fuel].Item) > AAGoods::Tolerance || Box[Fuel] > AAGoods::Tolerance ? Fuel : INDEX_NONE;
				}
				if (Burns == INDEX_NONE)
				{
					OutLacks = Fire().Fuels[0].Item;
					bOut = true;
					return false;
				}
				KgPerSecond = Kilowatts / (1000.0 * Fire().Fuels[Burns].MegajoulesPerKg);
			}
			return true;
		}

		/** Goes on as settled. Fuel comes out of the store in portions, as the sim's fires take it. */
		void Advance(double Seconds, FAAGoods& Store)
		{
			if (KgPerSecond > 0.0)
			{
				double& Held = Box[Burns];
				const FName Fuel = Fire().Fuels[Burns].Item;
				const double Burnt = KgPerSecond * Seconds;
				if (Burnt > Held)
				{
					const double Portion = Fire().MostKilowatts * PortionSeconds / (1000.0 * Fire().Fuels[Burns].MegajoulesPerKg);
					const double Taken = FMath::Min(Store.Count(Fuel), Portion * FMath::CeilToDouble((Burnt - Held) / Portion - 1.0e-9));
					Store.Add(Fuel, -Taken);
					Held += Taken;
				}
				Held = FMath::Max(0.0, Held - Burnt);
			}
			if (HasHearth())
			{
				Hearth = Towards + (Hearth - Towards) * FMath::Exp(-Seconds / Tau());
				const FAARecipeView* Now = Recipe();
				Left -= InHand && Now && Hearth >= Now->LowCelsius - Same && Hearth <= Now->HighCelsius + Same ? Seconds : 0.0;
			}
		}
	};
}

bool AAFuel::IsLit(const FAAMachineView& View)
{
	return View.bBurnsFuel && (View.Work == EAAWork::Working || View.Work == EAAWork::HeatingUp);
}

FName AAFuel::FuelOf(const FFire& Fire, const FAAGoods& Store)
{
	FName Fuel;
	if (Fire.Kind == nullptr)
	{
		return Fuel;
	}
	const FAARecipeView* Recipe = AAFuelParts::FindRecipe(Fire, Fire.View.Recipe);
	if (Recipe == nullptr && Fire.View.Recipes.Num() > 0)
	{
		Recipe = AAFuelParts::FindRecipe(Fire, Fire.View.Recipes[0]);
	}
	if (Recipe)
	{
		AAFuelParts::ForEachFuelIn(*Recipe, *Fire.Kind, [&Fuel](const FAAGoodsLine& Line) { Fuel = Fuel.IsNone() ? Line.Item : Fuel; });
	}
	for (const FAAFireView::FFuel& Candidate : Fire.Kind->Fuels)
	{
		Fuel = Fuel.IsNone() && (Store.Count(Candidate.Item) > 0.0 || Fire.View.Inside.Count(Candidate.Item) > 0.0) ? Candidate.Item : Fuel;
	}
	return Fuel;
}

AAFuel::FForecast AAFuel::Forecast(const FAAGoods& InStore, TConstArrayView<FFire> Fires, int32 Which)
{
	using namespace AAFuelParts;
	FForecast Result;
	if (!Fires.IsValidIndex(Which) || !IsLit(Fires[Which].View))
	{
		return Result;
	}
	Result.Fuel = FuelOf(Fires[Which], InStore);
	if (Result.Fuel.IsNone())
	{
		return Result;
	}

	FAAGoods Store = InStore;
	TArray<FRun, TInlineAllocator<8>> Runs;
	TArray<bool, TInlineAllocator<8>> Counts;
	for (const FFire& Fire : Fires)
	{
		if (IsLit(Fire.View) && Fire.Kind && Fire.Kind->Fuels.Num() > 0)
		{
			Runs.Emplace(Fire, InStore);
			Counts.Add(FuelOf(Fire, InStore) == Result.Fuel);
			Result.Fires += Counts.Last() ? 1 : 0;
		}
	}
	// If more of the fuel was taken by now than lay there at the start, some of it was what the kilns have made.
	auto Told = [&]()
	{
		double Made = 0.0;
		int32 Makers = 0;
		for (const FRun& Run : Runs)
		{
			Made += Run.Made.Count(Result.Fuel);
			Makers += Run.Made.Count(Result.Fuel) > 0.0 ? 1 : 0;
		}
		Result.Makers = Store.Count(Result.Fuel) < Made - AAGoods::Tolerance ? Makers : 0;
		return Result;
	};

	for (int32 Change = 0; Change < MostChanges && Result.Seconds < MostSeconds; ++Change)
	{
		bool bAny = false;
		for (int32 Index = 0; Index < Runs.Num(); ++Index)
		{
			FRun& Run = Runs[Index];
			FName Lacks;
			const bool bGoesOn = !Run.bOut && Run.Settle(Store, Lacks);
			// Out, or with another fuel from now on: either way this one is gone.
			if (Counts[Index] && (!bGoesOn || (Run.Burns != INDEX_NONE && Run.Fire().Fuels[Run.Burns].Item != Result.Fuel)))
			{
				return Told();
			}
			bAny |= !Run.bOut;
		}
		if (!bAny)
		{
			return Told();
		}

		// How long until something changes: a hearth, a batch, or a fuel that is gone.
		struct FBurning
		{
			FName Fuel;
			double Rate = 0.0;
			double Held = 0.0;  // in the fires
			double Kept = 0.0;  // what a hearth that heats up without a batch needs to see in the store
		};
		TArray<FBurning, TInlineAllocator<4>> Burning;
		double Step = MostSeconds - Result.Seconds;
		for (const FRun& Run : Runs)
		{
			if (Run.bOut)
			{
				continue;
			}
			Step = FMath::Min(Step, Run.Until);
			if (Run.KgPerSecond > 0.0)
			{
				const FName Fuel = Run.Fire().Fuels[Run.Burns].Item;
				FBurning* Of = Burning.FindByPredicate([Fuel](const FBurning& One) { return One.Fuel == Fuel; });
				Of = Of ? Of : &Burning.Add_GetRef({ Fuel });
				Of->Rate += Run.KgPerSecond;
				Of->Held += Run.Box[Run.Burns];
				Of->Kept = FMath::Max(Of->Kept, Run.InHand == nullptr && Run.Next ? Run.Next->In.Count(Fuel) : 0.0);
			}
		}
		for (const FBurning& Of : Burning)
		{
			const double There = Store.Count(Of.Fuel);
			Step = FMath::Min(Step, ((There > Of.Kept + AAGoods::Tolerance ? There - Of.Kept : 0.0) + Of.Held) / Of.Rate);
		}
		Step = FMath::Max(Step, 1.0e-3);  // so that rounding never holds it where it is
		for (FRun& Run : Runs)
		{
			if (!Run.bOut)
			{
				Run.Advance(Step, Store);
			}
		}
		Result.Seconds += Step;
	}
	Result.bLonger = true;
	return Told();
}

AAFuel::FForecast AAFuel::ForecastGoods(const FAAGoods& InStore, TConstArrayView<FFire> Fires, int32 Which, TConstArrayView<FMaker> Makers)
{
	using namespace AAFuelParts;
	FForecast Result;
	Result.bGoods = true;
	const FAARecipeView* Asked = Fires.IsValidIndex(Which) && Fires[Which].Kind && IsLit(Fires[Which].View) ? NextRecipe(Fires[Which].View, Fires[Which].Recipes) : nullptr;
	if (Asked == nullptr)
	{
		return Result;
	}
	for (const FAAGoodsLine& Line : Asked->In.Lines)
	{
		// Beside its fuel a recipe takes one thing only.
		const bool bFuel = Fires[Which].Kind->Fuels.ContainsByPredicate([&Line](const FAAFireView::FFuel& Fuel) { return Fuel.Item == Line.Item; });
		Result.Fuel = Result.Fuel.IsNone() && !bFuel ? Line.Item : Result.Fuel;
	}
	if (Result.Fuel.IsNone())
	{
		return Result;
	}

	// The fires that take it. Left: seconds until it needs the next batch's; a hearth that is not hot yet has to get so first.
	struct FTaker
	{
		double Takes = 0.0;
		double BatchSeconds = 0.0;
		double Left = 0.0;
		bool bInHand = false;
	};
	TArray<FTaker, TInlineAllocator<8>> Takers;
	for (const FFire& Fire : Fires)
	{
		const FAARecipeView* Next = NextRecipe(Fire.View, Fire.Recipes);
		if (Next && Fire.Kind && IsLit(Fire.View) && Next->In.Count(Result.Fuel) > 0.0)
		{
			const FAARecipeView* InHand = FindRecipe(Fire, Fire.View.Recipe);
			FTaker& Taker = Takers.Add_GetRef({ Next->In.Count(Result.Fuel), Next->BatchSeconds });
			Taker.bInHand = InHand != nullptr;
			Taker.Left = FMath::Max(0.0, SecondsToHeat(*Fire.Kind, (InHand ? InHand : Next)->LowCelsius, Fire.View.HearthCelsius, Fire.View.BodyCelsius))
				+ (InHand ? InHand->BatchSeconds * (1.0 - FMath::Clamp(Fire.View.Progress, 0.0, 1.0)) : 0.0);
		}
	}
	Result.Fires = Takers.Num();

	// The machines that make it, as fast as they are now.
	struct FMaking
	{
		const FAARecipeView* Recipe = nullptr;
		double Speed = 1.0;
		double Left = 0.0;
		bool bInHand = false;
		double Made = 0.0;
	};
	TArray<FMaking, TInlineAllocator<4>> Making;
	for (const FMaker& Maker : Makers)
	{
		const FAAMachineView& View = Maker.View;
		const FAARecipeView* InHand = FindRecipe(Maker.Recipes, View.Recipe);
		const FAARecipeView* Recipe = InHand ? InHand : NextRecipe(View, Maker.Recipes);
		if (Recipe && Recipe->Out.Count(Result.Fuel) > 0.0 && View.Speed > 0.0 && (View.Work == EAAWork::Working || View.Work == EAAWork::WaitingForGoods))
		{
			Making.Add({ Recipe, View.Speed, InHand ? InHand->BatchSeconds * (1.0 - FMath::Clamp(View.Progress, 0.0, 1.0)) / View.Speed : 0.0, InHand != nullptr });
		}
	}

	FAAGoods Store = InStore;
	double MadeByAll = 0.0;
	auto IsShort = [&](const FTaker& Taker) { return Store.Count(Result.Fuel) < Taker.Takes - AAGoods::Tolerance; };
	bool bGone = false;
	for (int32 Change = 0; Change < MostChanges && Result.Seconds < MostSeconds; ++Change)
	{
		// Whoever is done hands on what he has made and takes the goods for the next batch, if they are there.
		double Step = MostSeconds - Result.Seconds;
		for (FMaking& One : Making)
		{
			if (One.bInHand && One.Left <= 1.0e-6)
			{
				Store.Add(One.Recipe->Out);
				One.Made += One.Recipe->Out.Count(Result.Fuel);
				MadeByAll += One.Recipe->Out.Count(Result.Fuel);
				One.bInHand = false;
			}
			if (!One.bInHand && Store.Lacks(One.Recipe->In).IsEmpty())
			{
				Store.Add(One.Recipe->In, -1.0);
				One.bInHand = true;
				One.Left = One.Recipe->BatchSeconds / One.Speed;
			}
			Step = One.bInHand ? FMath::Min(Step, One.Left) : Step;
		}
		for (FTaker& Taker : Takers)
		{
			if (Taker.Left <= 1.0e-6)
			{
				if (IsShort(Taker))
				{
					bGone = true;
					break;
				}
				Store.Add(Result.Fuel, -Taker.Takes);
				Taker.bInHand = true;
				Taker.Left = Taker.BatchSeconds;
			}
			Step = FMath::Min(Step, Taker.Left);
		}
		// One that heats up goes out as soon as the goods for its first batch are no longer there.
		if (bGone || Takers.ContainsByPredicate([&](const FTaker& Taker) { return !Taker.bInHand && IsShort(Taker); }))
		{
			bGone = true;
			break;
		}
		for (FMaking& One : Making)
		{
			One.Left -= Step;
		}
		for (FTaker& Taker : Takers)
		{
			Taker.Left -= Step;
		}
		Result.Seconds += Step;
	}
	Result.bLonger = !bGone;
	// If more of it was taken by now than lay there at the start, some of it was what the others have made.
	if (Store.Count(Result.Fuel) < MadeByAll - AAGoods::Tolerance)
	{
		for (const FMaking& One : Making)
		{
			Result.Makers += One.Made > 0.0 ? 1 : 0;
		}
	}
	return Result;
}

AAFuel::FHeld AAFuel::HeldFor(const FAAFireView& Fire, const FAAMachineView& View, const FAARecipeView& Recipe)
{
	FHeld Held;
	Held.Celsius = (Recipe.LowCelsius + Recipe.HighCelsius) * 0.5;
	const double Body = FMath::Max(View.BodyCelsius, AAFuelParts::BodyRound(View.Type, Fire, Held.Celsius, View.FeltCelsius));
	Held.Kilowatts = AAFuelParts::KilowattsToHold(Fire, Held.Celsius, Body, Recipe.HeatKilowatts);
	Held.Seconds = FMath::Max(0.0, SecondsToHeat(Fire, Held.Celsius, View.HearthCelsius, View.BodyCelsius));
	return Held;
}

double AAFuel::SecondsToHeat(const FAAFireView& Fire, double WindowLowCelsius, double HearthCelsius, double BodyCelsius)
{
	if (HearthCelsius >= WindowLowCelsius)
	{
		return 0.0;
	}
	if (Fire.HearthKilojoulesPerKelvin <= 0.0 || Fire.ShellKilowattsPerKelvin <= 0.0)
	{
		return -1.0;
	}
	const double Seconds = AAFuelParts::SecondsUntil(HearthCelsius, BodyCelsius + Fire.MostKilowatts * (1.0 - Fire.FlueShare) / Fire.ShellKilowattsPerKelvin,
		WindowLowCelsius, Fire.HearthKilojoulesPerKelvin / Fire.ShellKilowattsPerKelvin);
	return Seconds < AAFuelParts::Never ? Seconds : -1.0;
}

double AAFuel::KilowattsGiven(const FAAFireView& Fire, EAAPieceType Type, const FAARecipeView* Recipe, double AirCelsius)
{
	if (Fire.HearthKilojoulesPerKelvin <= 0.0 || Recipe == nullptr)
	{
		return Fire.MostKilowatts * (1.0 - Fire.FlueShare);
	}
	const double Held = (Recipe->LowCelsius + Recipe->HighCelsius) * 0.5;
	return Fire.ShellKilowattsPerKelvin * (Held - AAFuelParts::BodyRound(Type, Fire, Held, AirCelsius));
}
