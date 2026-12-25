#pragma once

#include "CoreMinimal.h"
#include "AAGameViews.h"

/**
 * How long the fuel in a store lasts, and when a hearth is hot, worked out from plain views.
 *
 * Every fire that lives off the store is played on from where it stands, by the same rules as the sim's
 * (AASimProcessSystem.cpp, StepHearth): full fire until the hearth has reached the middle of its recipe's window, then
 * only what the shell loses and the batch does not give, and whole batches of goods at a time. So a hearth that heats
 * up counts once, and not as if it did so all night. It goes from one change to the next, not step by step: some
 * hundred changes for ten days.
 *
 * What it takes for granted: every machine goes on with what it does now, and has the goods for it that are no fuel.
 */
namespace AAFuel
{
	/** One fire that works from the store. */
	struct FFire
	{
		FAAMachineView View;
		const FAAFireView* Kind = nullptr;          // what this kind of fire is like
		TConstArrayView<FAARecipeView> Recipes;     // all this kind of machine can make
	};

	/** A machine without a fire that works from the same store: what it makes may be what the fires take. A crusher. */
	struct FMaker
	{
		FAAMachineView View;
		TConstArrayView<FAARecipeView> Recipes;     // all this kind of machine can make
	};

	/** What the fires do to the fuel that one of them goes through, or to the goods (bGoods). */
	struct FForecast
	{
		FName Fuel;                // none: the fire that was asked about uses none now
		int32 Fires = 0;           // how many go through this fuel now, the one that was asked about included
		double Seconds = 0.0;      // at normal speed, until the first of them finds too little of it in the store
		bool bLonger = false;      // it is more than that: nobody looks farther ahead than MostSeconds
		int32 Makers = 0;          // the kilns that make some of it until then, if it lasts longer for that; else 0
		bool bGoods = false;       // Fuel is no fuel, but what the fire's recipe takes beside it: a bloomery's ore. Then the makers are crushers
	};
	/** Ten days of the clock. */
	constexpr double MostSeconds = 24000.0;

	/** Whether a fire takes part: it burns, or it does as soon as its hearth has come down to its recipe. */
	bool IsLit(const FAAMachineView& View);
	/** The fuel a fire goes through: what its recipe takes of it as goods, else the first it can burn that is there. None for no fire. */
	FName FuelOf(const FFire& Fire, const FAAGoods& Store);

	/** For the fire at place Which of the list. Fires that are not lit count for nothing. */
	FForecast Forecast(const FAAGoods& Store, TConstArrayView<FFire> Fires, int32 Which);

	/**
	 * The same for what the recipe of that fire takes beside its fuel, and the fuel is what it takes for granted: seconds until the
	 * first of the fires that live off it has to wait for it, with the batch in hand played to its end. What the makers hand on
	 * until then counts, if they can work now: one that is switched off, too cold or too hot makes nothing.
	 */
	FForecast ForecastGoods(const FAAGoods& Store, TConstArrayView<FFire> Fires, int32 Which, TConstArrayView<FMaker> Makers);

	/** Where a hearth is held for a recipe, and what that takes. */
	struct FHeld
	{
		double Celsius = 0.0;
		double Kilowatts = 0.0;    // of fire, with what goes up the flue, while it works on a batch there
		double Seconds = 0.0;      // at full fire until it is there; 0 if it is
	};
	FHeld HeldFor(const FAAFireView& Fire, const FAAMachineView& View, const FAARecipeView& Recipe);

	/** Seconds at normal speed until a hearth at full fire has reached the window of a recipe: 0 if it has. -1 if it never will. */
	double SecondsToHeat(const FAAFireView& Fire, double WindowLowCelsius, double HearthCelsius, double BodyCelsius);

	/**
	 * Kilowatts that a kind of machine gives to the air round it with its fire: all but the flue's share without a hearth,
	 * else what comes through the shell while the hearth is held for a recipe.
	 */
	double KilowattsGiven(const FAAFireView& Fire, EAAPieceType Type, const FAARecipeView* Recipe, double AirCelsius);
}
