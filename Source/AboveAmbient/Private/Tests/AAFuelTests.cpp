#include "AABridgeRig.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AAFuel.h"
#include "AAHudPainter.h"
#include "AAPanels.h"

// How long the fuel and a bloomery's ore last: worked out by hand, and against the sim, which is run on until they are really gone.

namespace AAFuelTests
{
	using namespace AAFuel;

	// The numbers of Data/machines.json and Data/items.json, on the game's clock.
	const FAAFireView& StoveFire()
	{
		static const FAAFireView Fire = { { { TEXT("timber"), 15.0 / 36.0 }, { TEXT("charcoal"), 30.0 / 36.0 }, { TEXT("coal"), 25.0 / 36.0 } }, 10.0, 0.0, 0.0, 0.0 };
		return Fire;
	}
	const FAAFireView& KilnFire()
	{
		static const FAAFireView Fire = { StoveFire().Fuels, 50.0, 0.3, 1.0, 0.0167 };
		return Fire;
	}
	const FAAFireView& BloomeryFire()
	{
		static const FAAFireView Fire = { { { TEXT("charcoal"), 30.0 / 36.0 } }, 70.0, 0.0, 4.0, 0.0156 };
		return Fire;
	}

	const TArray<FAARecipeView>& BloomeryMakes()
	{
		static const TArray<FAARecipeView> Recipes = { { TEXT("iron_bloom"), FText::GetEmpty(), { { TEXT("crushed_hematite"), 40.0 }, { TEXT("charcoal"), 20.0 } },
			{ { TEXT("iron_bloom"), 1.0 } }, 240.0, 460.0e3 / 36.0 / 240.0, 1100.0, 1500.0 } };
		return Recipes;
	}
	const TArray<FAARecipeView>& KilnMakes()
	{
		static const TArray<FAARecipeView> Recipes = {
			{ TEXT("charcoal"), FText::GetEmpty(), { { TEXT("timber"), 100.0 } }, { { TEXT("charcoal"), 25.0 } }, 120.0, 50.0e3 / 36.0 / 120.0, 300.0, 700.0 },
			{ TEXT("bricks"), FText::GetEmpty(), { { TEXT("clay"), 30.0 } }, { { TEXT("brick"), 9.0 } }, 300.0, -30.0e3 / 36.0 / 300.0, 900.0, 1200.0 } };
		return Recipes;
	}

	FFire Stove(double HeldTimber = 0.0)
	{
		FFire Fire;
		Fire.View.Type = EAAPieceType::Stove;
		Fire.View.Work = EAAWork::Working;
		Fire.View.bBurnsFuel = true;
		Fire.View.Inside.Add(TEXT("timber"), HeldTimber);
		Fire.Kind = &StoveFire();
		return Fire;
	}

	/** A fire with a hearth. Progress below 0: no batch in hand. */
	FFire Hearth(EAAPieceType Type, FName Recipe, double Celsius, double Progress = -1.0)
	{
		const bool bBloomery = Type == EAAPieceType::Bloomery;
		FFire Fire;
		Fire.View.Type = Type;
		Fire.View.bBurnsFuel = Fire.View.bHasHearth = true;
		Fire.View.HearthCelsius = Celsius;
		Fire.View.BodyCelsius = Fire.View.FeltCelsius = -10.0;
		Fire.View.Recipes = { Recipe };
		Fire.View.Work = Progress < 0.0 ? EAAWork::HeatingUp : EAAWork::Working;
		Fire.Kind = bBloomery ? &BloomeryFire() : &KilnFire();
		Fire.Recipes = bBloomery ? BloomeryMakes() : KilnMakes();
		if (Progress >= 0.0)
		{
			Fire.View.Recipe = Recipe;
			Fire.View.Progress = Progress;
			Fire.View.Inside = Fire.Recipes.FindByPredicate([Recipe](const FAARecipeView& Candidate) { return Candidate.Id == Recipe; })->In;
		}
		return Fire;
	}
	FFire Bloomery(double Celsius, double Progress = -1.0) { return Hearth(EAAPieceType::Bloomery, TEXT("iron_bloom"), Celsius, Progress); }

	/** A crusher with a batch in hand, or without one (below 0). */
	FMaker Crusher(double Progress = -1.0, double Speed = 1.0)
	{
		static const TArray<FAARecipeView> Recipes = { { TEXT("crushed_ore"), FText::GetEmpty(), { { TEXT("hematite_ore"), 50.0 } }, { { TEXT("crushed_hematite"), 50.0 } }, 20.0 } };
		FMaker Maker;
		Maker.View.Type = EAAPieceType::Crusher;
		Maker.View.Work = Progress < 0.0 ? EAAWork::WaitingForGoods : EAAWork::Working;
		Maker.View.Recipes = { TEXT("crushed_ore") };
		Maker.View.Recipe = Progress < 0.0 ? FName() : Maker.View.Recipes[0];
		Maker.View.Progress = FMath::Max(0.0, Progress);
		Maker.View.Speed = Speed;
		Maker.Recipes = Recipes;
		return Maker;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFuelForecastTest, "AboveAmbient.Panels.HowLongTheFuelLasts", AATests::Flags)
bool FAAFuelForecastTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AAFuelTests;
	const FAAGoods Store = { { TEXT("timber"), 100.0 }, { TEXT("charcoal"), 30.0 } };

	// A stove: 10 kW are 1.44 kg of timber in a minute of the sim.
	TArray<FFire> Fires = { Stove() };
	FForecast Lasts = Forecast(Store, Fires, 0);
	TestTrue(TEXT("a stove burns timber first, and says so"), Lasts.Fuel == TEXT("timber") && Lasts.Fires == 1);
	TestEqual(TEXT("100 kg of it"), Lasts.Seconds, 100.0 / 1.44 * 60.0, 0.5);
	Fires.Add(Stove());
	Lasts = Forecast(Store, Fires, 1);
	TestTrue(TEXT("two fires"), Lasts.Fires == 2);
	TestEqual(TEXT("half as long"), Lasts.Seconds, 50.0 / 1.44 * 60.0, 1.0);
	Fires = { Stove() };
	Lasts = Forecast({ { TEXT("charcoal"), 30.0 } }, Fires, 0);
	TestTrue(TEXT("without timber it burns charcoal"), Lasts.Fuel == TEXT("charcoal"));
	TestEqual(TEXT("that gives twice as much"), Lasts.Seconds, 30.0 / 0.72 * 60.0, 0.5);
	TestTrue(TEXT("nothing there: no fuel to speak of"), Forecast(FAAGoods(), Fires, 0).Fuel.IsNone());
	Fires = { Stove(0.12) };
	TestEqual(TEXT("what it has in it already"), Forecast(FAAGoods(), Fires, 0).Seconds, 5.0, 0.1);

	// Nobody asks for a fire that is out.
	Fires = { Stove() };
	Fires[0].View.Work = EAAWork::Off;
	TestTrue(TEXT("switched off"), Forecast(Store, Fires, 0).Fuel.IsNone());
	TestTrue(TEXT("no such fire"), Forecast(Store, Fires, 3).Fuel.IsNone());
	TestTrue(TEXT("and no text"), AAPanels::LastsText(FForecast(), 12.0).IsEmpty());

	// A bloomery at work takes 20 kg whole at the start of every batch, and burns nothing besides.
	const FAAGoods Charcoal = { { TEXT("timber"), 500.0 }, { TEXT("charcoal"), 45.0 } };
	Fires = { Bloomery(1300.0, 0.5) };
	Lasts = Forecast(Charcoal, Fires, 0);
	TestTrue(TEXT("a bloomery lives on charcoal"), Lasts.Fuel == TEXT("charcoal"));
	TestEqual(TEXT("45 kg: the rest of this batch and two more, 5 kg are of no use to it"), Lasts.Seconds, 120.0 + 480.0, 0.5);
	TestEqual(TEXT("39.9 kg: one more"), Forecast({ { TEXT("charcoal"), 39.9 } }, Fires, 0).Seconds, 120.0 + 240.0, 0.5);
	TestEqual(TEXT("exactly 40 kg: two more"), Forecast({ { TEXT("charcoal"), 40.0 } }, Fires, 0).Seconds, 120.0 + 480.0, 0.5);

	// Heating up counts once. By hand: 4 kJ/K, 15.6 W/K, 70 kW: 72.9 s and 6.1 kg from -10 to 1,100 C; then, with the
	// batch's own 53 kW, 7.7 s and 0.6 kg more to the 1,300 C that it holds.
	const FAAGoods Arrival = { { TEXT("charcoal"), 150.0 } };
	Fires = { Bloomery(-10.0) };
	TestEqual(TEXT("time to get hot"), SecondsToHeat(BloomeryFire(), 1100.0, -10.0, -10.0), 72.9, 0.1);
	const double Cold = Forecast(Arrival, Fires, 0).Seconds;
	TestEqual(TEXT("a cold bloomery with 150 kg: heating up and seven batches"), Cold, 72.9 + 7.0 * 240.0, 0.5);
	// The same evening, asked again while it heats up and just when the first batch has begun: the same end.
	Fires = { Bloomery(640.0) };
	const double Half = SecondsToHeat(BloomeryFire(), 1100.0, -10.0, -10.0) - SecondsToHeat(BloomeryFire(), 1100.0, 640.0, -10.0);
	TestEqual(TEXT("half way up: the same end"), Half + Forecast({ { TEXT("charcoal"), 150.0 - Half * 0.084 } }, Fires, 0).Seconds, Cold, 1.0);
	Fires = { Bloomery(1101.0, 0.004) };
	TestEqual(TEXT("in the first batch, with full fire besides: the same end"), 73.9 + Forecast({ { TEXT("charcoal"), 150.0 - 6.1 - 20.0 } }, Fires, 0).Seconds, Cold, 1.0);
	Fires[0].View.HearthCelsius = 1300.0;
	TestTrue(TEXT("not enough for a batch while it heats up: out"), Forecast({ { TEXT("charcoal"), 21.0 } }, MakeArrayView({ Bloomery(-10.0) }), 0).Seconds < 25.0);

	// Two fires with two fuels: each window speaks of its own, and only of the fires that use it.
	Fires = { Bloomery(1300.0, 0.5), Stove(), Stove() };
	Lasts = Forecast(Charcoal, Fires, 0);
	TestTrue(TEXT("the stoves don't touch the charcoal"), Lasts.Fires == 1 && FMath::IsNearlyEqual(Lasts.Seconds, 600.0, 0.5));
	const FForecast First = Forecast(Charcoal, Fires, 1);
	const FForecast Second = Forecast(Charcoal, Fires, 2);
	TestTrue(TEXT("both stoves say the same"), First.Fuel == TEXT("timber") && Second.Fuel == TEXT("timber") && First.Fires == 2 && Second.Fires == 2 && First.Seconds == Second.Seconds);
	// Once the timber is gone the stoves eat the bloomery's charcoal: that counts, although they don't use any yet.
	const FForecast Eaten = Forecast({ { TEXT("timber"), 5.0 }, { TEXT("charcoal"), 45.0 } }, Fires, 0);
	TestEqual(TEXT("less for the bloomery"), Eaten.Seconds, 120.0 + 240.0, 0.5);

	// A kiln that makes charcoal eats timber by the batch, burns none once it is hot, and hands on what it makes.
	Fires = { Hearth(EAAPieceType::Kiln, TEXT("charcoal"), 500.0, 0.25), Bloomery(1300.0, 0.5) };
	Lasts = Forecast(Charcoal, Fires, 0);
	TestTrue(TEXT("its fuel is the timber it takes"), Lasts.Fuel == TEXT("timber") && Lasts.Fires == 1);
	TestEqual(TEXT("500 kg: this batch and five more"), Lasts.Seconds, 90.0 + 5.0 * 120.0, 0.5);
	TestEqual(TEXT("the bloomery: 45 kg and six times 25: nine batches more"), Forecast(Charcoal, Fires, 1).Seconds, 120.0 + 9.0 * 240.0, 0.5);
	TestTrue(TEXT("the timber is all from the store, the charcoal is not"), Lasts.Makers == 0 && Forecast(Charcoal, Fires, 1).Makers == 1);
	// What a kiln makes is named only if it is needed: not if the charcoal is gone before the first of it is there, nor beside a mountain.
	const TArray<FFire> Late = { Hearth(EAAPieceType::Kiln, TEXT("charcoal"), 500.0, 0.0), Bloomery(1300.0, 0.6) };
	TestTrue(TEXT("5 kg: the bloomery finds too little before the kiln's batch is done"), Forecast({ { TEXT("timber"), 500.0 }, { TEXT("charcoal"), 5.0 } }, Late, 1).Makers == 0);
	const FForecast Mountain = Forecast({ { TEXT("timber"), 100.0 }, { TEXT("charcoal"), 1.0e5 } }, Late, 1);
	TestTrue(TEXT("a mountain of charcoal"), Mountain.bLonger && Mountain.Makers == 0);
	TestTrue(TEXT("two kilns"), Forecast(Charcoal, MakeArrayView({ Bloomery(1300.0, 0.5), Late[0], Late[0] }), 0).Makers == 2);

	// Bricks: held at 1,050 C, with 0.7 of the fire in the hearth. The kiln itself has 50 C: 1,000 K x 16.7 W/K + 2.8 kW
	// are 19.5 kW, so 27.8 from the fire.
	Fires = { Hearth(EAAPieceType::Kiln, TEXT("bricks"), 1050.0, 0.5) };
	Fires[0].View.BodyCelsius = 50.0;
	const double KgPerSecond = (1000.0 * 0.0167 + 30.0e3 / 36.0 / 300.0) / 0.7 / 1000.0 / (15.0 / 36.0);
	TestEqual(TEXT("bricks: the fire makes up what the shell and the clay take"), Forecast(Store, Fires, 0).Seconds, 100.0 / KgPerSecond, 1.0);
	const double Later = Forecast(Store, Fires, 0).Seconds;
	Fires[0].View.BodyCelsius = -10.0;
	TestTrue(TEXT("a kiln that is still cold outside will be warm soon: a little less for it"), Forecast(Store, Fires, 0).Seconds < Later && Forecast(Store, Fires, 0).Seconds > Later * 0.98);
	// After bricks a kiln is far too hot for charcoal: it cools down with its fire out, 60 s at a time.
	Fires = { Hearth(EAAPieceType::Kiln, TEXT("charcoal"), 1050.0) };
	TestEqual(TEXT("cools down, then one batch"), Forecast(Store, Fires, 0).Seconds, 59.88 * FMath::Loge(1060.0 / 710.0) + 120.0, 0.5);

	// For ever is nothing to work out.
	Lasts = Forecast({ { TEXT("timber"), 1.0e7 } }, MakeArrayView({ Stove() }), 0);
	TestTrue(TEXT("a mountain of timber"), Lasts.bLonger && Lasts.Seconds >= MostSeconds);

	// A window asks in every frame: what the most a base may have costs. Told, not judged: the PC may be busy.
	{
		TArray<FFire> Many;
		for (int32 Number = 0; Number < 5; ++Number)
		{
			Many.Append({ Bloomery(1300.0, 0.1 * Number), Stove(), Hearth(EAAPieceType::Kiln, TEXT("charcoal"), 500.0, 0.17 * Number), Hearth(EAAPieceType::Kiln, TEXT("bricks"), 1050.0, 0.19 * Number) });
		}
		double Best = 1.0;
		FForecast Told;
		for (int32 Try = 0; Try < 20; ++Try)
		{
			const double Began = FPlatformTime::Seconds();
			Told = Forecast({ { TEXT("timber"), 3.0e5 }, { TEXT("charcoal"), 3.0e4 } }, Many, 0);
			Best = FMath::Min(Best, FPlatformTime::Seconds() - Began);
		}
		AddInfo(FString::Printf(TEXT("twenty fires for %.0f s of the sim: %.3f ms"), Told.Seconds, Best * 1000.0));
	}

	// The words.
	auto Text = [](const TCHAR* Fuel, int32 Number, double Seconds, double Now, bool bLonger = false)
	{
		FForecast Made;
		Made.Fuel = Fuel;
		Made.Fires = Number;
		Made.Seconds = Seconds;
		Made.bLonger = bLonger;
		return AAPanels::LastsText(Made, Now).ToString();
	};
	TestEqual(TEXT("the clock's hours, and when"), Text(TEXT("charcoal"), 1, 1680.0, 17.4), FString(TEXT("Charcoal lasts 17 h, until 10:12.")));
	TestEqual(TEXT("two fires are both fires"), Text(TEXT("timber"), 2, 240.0, 23.0), FString(TEXT("Timber for both fires lasts 2 h 24 min, until 01:24.")));
	TestEqual(TEXT("more than two"), Text(TEXT("coal"), 3, 20.0, 12.0), FString(TEXT("Coal for all 3 fires lasts 12 min, until 12:12.")));
	TestEqual(TEXT("days"), Text(TEXT("timber"), 1, 6000.0, 12.0), FString(TEXT("Timber lasts 2.5 days.")));
	TestEqual(TEXT("farther than anybody looks"), Text(TEXT("timber"), 1, MostSeconds, 12.0, true), FString(TEXT("Timber lasts more than 10.0 days.")));
	// 123 kg in the store, 8.3 kg an hour, and "1.2 days" beside them: the kiln's charcoal is in it, and it says so.
	auto With = [](int32 Makers, double Seconds, bool bLonger = false)
	{
		FForecast Made;
		Made.Fuel = TEXT("charcoal");
		Made.Fires = 1;
		Made.Seconds = Seconds;
		Made.bLonger = bLonger;
		Made.Makers = Makers;
		return AAPanels::LastsText(Made, 17.4).ToString();
	};
	TestEqual(TEXT("with a kiln's"), With(1, 2900.0), FString(TEXT("Charcoal lasts 1.2 days, with what the kiln makes.")));
	TestEqual(TEXT("and until when"), With(1, 1680.0), FString(TEXT("Charcoal lasts 17 h, until 10:12, with what the kiln makes.")));
	TestEqual(TEXT("with that of several"), With(3, MostSeconds, true), FString(TEXT("Charcoal lasts more than 10.0 days, with what the kilns make.")));

	// With the clock on the screen it adds up to the minute: now, how long, until when.
	auto MinutesOf = [](const FString& Clock) { return FCString::Atoi(*Clock.Left(2)) * 60 + FCString::Atoi(*Clock.Right(2)); };
	int32 Looked = 0;
	for (double Now = 16.5; Now < 26.0; Now += 0.0371)
	{
		for (const double Seconds : { 12.3, 35.2, 111.1, 240.0, 993.4 })
		{
			const FString Said = Text(TEXT("charcoal"), 1, Seconds, Now);
			FString Rest;
			FString Until;
			Said.Split(TEXT(" lasts "), nullptr, &Rest);
			Rest.Split(TEXT(", until "), &Rest, &Until);
			FString Hours;
			FString Minutes = Rest;
			Rest.Split(TEXT(" h"), &Hours, &Minutes);
			const int32 Span = FCString::Atoi(*Hours) * 60 + FCString::Atoi(*Minutes.TrimStart());
			const int32 Between = (MinutesOf(Until.LeftChop(1)) - MinutesOf(AAPanels::ClockText(Now).ToString()) + 24 * 60) % (24 * 60);
			TestEqual(FString::Printf(TEXT("%s: %s"), *AAPanels::ClockText(Now).ToString(), *Said), Span, Between);
			++Looked;
		}
	}
	TestTrue(TEXT("many of them"), Looked > 1000);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAOreForecastTest, "AboveAmbient.Panels.HowLongTheOreLasts", AATests::Flags)
bool FAAOreForecastTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AAFuelTests;
	const FName Ore = TEXT("crushed_hematite");
	auto Crushed = [Ore](double Kg, double Whole = 0.0) { return FAAGoods{ { Ore, Kg }, { TEXT("hematite_ore"), Whole } }; };

	// Player 8 at 14:57: a batch at 99 % and 270 kg. Six batches more, and the last 30 kg are of no use.
	TArray<FFire> Fires = { Bloomery(1300.0, 0.99) };
	FForecast Lasts = ForecastGoods(Crushed(270.0), Fires, 0, {});
	TestTrue(TEXT("a bloomery lives on crushed ore too, and it is no fuel"), Lasts.Fuel == Ore && Lasts.Fires == 1 && Lasts.bGoods && Lasts.Makers == 0 && !Lasts.bLonger);
	TestEqual(TEXT("270 kg: the rest of this batch and six more"), Lasts.Seconds, 2.4 + 6.0 * 240.0, 0.01);
	TestEqual(TEXT("279.9 kg: no more"), ForecastGoods(Crushed(279.9), Fires, 0, {}).Seconds, 2.4 + 6.0 * 240.0, 0.01);
	TestEqual(TEXT("exactly 280 kg: seven"), ForecastGoods(Crushed(280.0), Fires, 0, {}).Seconds, 2.4 + 7.0 * 240.0, 0.01);
	TestEqual(TEXT("nothing: this batch"), ForecastGoods(FAAGoods(), Fires, 0, {}).Seconds, 2.4, 0.01);
	TestEqual(TEXT("the charcoal is another question"), Forecast({ { Ore, 270.0 }, { TEXT("charcoal"), 110.0 } }, Fires, 0).Seconds, 2.4 + 5.0 * 240.0, 0.5);

	// A hearth that heats up: 72.9 s from -10 to 1,100 C, as above, and then the batches. A batch in hand waits for it as well.
	TestEqual(TEXT("a cold bloomery with 80 kg"), ForecastGoods(Crushed(80.0), MakeArrayView({ Bloomery(-10.0) }), 0, {}).Seconds, 72.9 + 2.0 * 240.0, 0.1);
	Fires = { Bloomery(640.0, 0.5) };
	Fires[0].View.Work = EAAWork::HeatingUp;
	TestEqual(TEXT("switched off in the middle of a batch, and on again"), ForecastGoods(Crushed(40.0), Fires, 0, {}).Seconds, SecondsToHeat(BloomeryFire(), 1100.0, 640.0, -10.0) + 120.0 + 240.0, 0.1);

	// Two of them: the first that has to wait ends it for both, and one that heats up waits as soon as there is no batch left for it.
	Fires = { Bloomery(1300.0, 0.5), Bloomery(1300.0, 0.25) };
	Lasts = ForecastGoods(Crushed(130.0), Fires, 0, {});
	TestTrue(TEXT("both windows say the same"), Lasts.Fires == 2 && Lasts.Seconds == ForecastGoods(Crushed(130.0), Fires, 1, {}).Seconds);
	TestEqual(TEXT("130 kg: at 120, 180 and 360 s one takes 40, and at 420 s there are 10"), Lasts.Seconds, 420.0, 0.01);
	Fires = { Bloomery(1300.0, 0.9), Bloomery(-10.0) };
	TestEqual(TEXT("60 kg: the first takes the second one's"), ForecastGoods(Crushed(60.0), Fires, 1, {}).Seconds, 24.0, 0.01);

	// The ore in the store counts as far as a crusher gets it there in time.
	Fires = { Bloomery(1300.0, 0.5) };
	Lasts = ForecastGoods(Crushed(30.0, 260.0), Fires, 0, MakeArrayView({ Crusher(0.0) }));
	TestTrue(TEXT("with what the crusher makes"), Lasts.Makers == 1);
	TestEqual(TEXT("30 kg, 50 in the crusher and five batches of ore: 330 kg, eight more"), Lasts.Seconds, 120.0 + 8.0 * 240.0, 0.01);
	TestEqual(TEXT("too slow: 10 % of the batch in 2 s, the next one after 200"), ForecastGoods(Crushed(0.0, 260.0), Fires, 0, MakeArrayView({ Crusher(0.0, 0.1) })).Seconds, 120.0, 0.01);
	Lasts = ForecastGoods(Crushed(85.0, 50.0), Fires, 0, MakeArrayView({ Crusher(0.0, 0.1) }));
	TestEqual(TEXT("slow, but in time for the second: 100 kg come after 200 and 400 s"), Lasts.Seconds, 120.0 + 4.0 * 240.0, 0.01);
	TestTrue(TEXT("a crusher that is not needed is not named"), ForecastGoods(Crushed(85.0, 10.0), Fires, 0, MakeArrayView({ Crusher() })).Makers == 0
		&& ForecastGoods(Crushed(1.0e6, 500.0), Fires, 0, MakeArrayView({ Crusher(0.5) })).Makers == 0);
	TestTrue(TEXT("two crushers"), ForecastGoods(Crushed(0.0, 500.0), Fires, 0, MakeArrayView({ Crusher(0.5), Crusher(0.2) })).Makers == 2);
	for (const EAAWork Work : { EAAWork::Off, EAAWork::TooCold, EAAWork::TooHot })
	{
		FMaker Stopped = Crusher(0.5);
		Stopped.View.Work = Work;
		Lasts = ForecastGoods(Crushed(30.0, 260.0), Fires, 0, MakeArrayView({ Stopped }));
		TestTrue(TEXT("one that stands still makes nothing"), Lasts.Makers == 0 && FMath::IsNearlyEqual(Lasts.Seconds, 120.0, 0.01));
	}

	// No word on it: out, off, a fire that takes nothing beside its fuel, no such fire. And a mountain.
	FFire Off = Bloomery(1300.0, 0.5);
	Off.View.Work = EAAWork::Off;
	FFire Waits = Bloomery(600.0);
	Waits.View.Work = EAAWork::WaitingForGoods;
	Fires = { Off, Waits, Stove(), Hearth(EAAPieceType::Kiln, TEXT("charcoal"), 500.0, 0.5) };
	for (int32 Which = 0; Which <= Fires.Num(); ++Which)
	{
		TestTrue(FString::Printf(TEXT("nothing to say of fire %d"), Which), ForecastGoods(Crushed(270.0), Fires, Which, {}).Fuel.IsNone() && AAPanels::LastsText(ForecastGoods(Crushed(270.0), Fires, Which, {}), 12.0).IsEmpty());
	}
	Lasts = ForecastGoods(Crushed(1.0e6), MakeArrayView({ Bloomery(1300.0, 0.5) }), 0, {});
	TestTrue(TEXT("a mountain of ore"), Lasts.bLonger && Lasts.Seconds >= MostSeconds);

	// What it costs with far more than a base has. Told, not judged: the PC may be busy.
	{
		TArray<FFire> Many;
		TArray<FMaker> Crushers;
		for (int32 Number = 0; Number < 10; ++Number)
		{
			Many.Add(Bloomery(1300.0, 0.1 * Number));
			Crushers.Add(Crusher(0.09 * Number));
		}
		double Best = 1.0;
		for (int32 Try = 0; Try < 20; ++Try)
		{
			const double Began = FPlatformTime::Seconds();
			Lasts = ForecastGoods(Crushed(100.0, 1.0e6), Many, 0, Crushers);
			Best = FMath::Min(Best, FPlatformTime::Seconds() - Began);
		}
		AddInfo(FString::Printf(TEXT("ten bloomeries and ten crushers for %.0f s of the sim: %.3f ms"), Lasts.Seconds, Best * 1000.0));
	}

	// The words are the charcoal's.
	auto Text = [Ore](int32 Number, double Seconds, double Now, int32 Makers = 0, bool bLonger = false)
	{
		FForecast Made;
		Made.Fuel = Ore;
		Made.Fires = Number;
		Made.Seconds = Seconds;
		Made.bLonger = bLonger;
		Made.Makers = Makers;
		Made.bGoods = true;
		return AAPanels::LastsText(Made, Now).ToString();
	};
	TestEqual(TEXT("player 8"), Text(1, 1442.4, 14.0 + 57.0 / 60.0), FString(TEXT("Crushed ore lasts 14 h, until 05:22.")));
	TestEqual(TEXT("two"), Text(2, 520.0, 17.5), FString(TEXT("Crushed ore for both bloomeries lasts 5 h 12 min, until 22:42.")));
	TestEqual(TEXT("more"), Text(3, 520.0, 17.5, 1), FString(TEXT("Crushed ore for all 3 bloomeries lasts 5 h 12 min, until 22:42, with what the crusher makes.")));
	TestEqual(TEXT("days"), Text(1, 2900.0, 17.5, 2), FString(TEXT("Crushed ore lasts 1.2 days, with what the crushers make.")));
	return true;
}

namespace AAFuelTests
{
	/** Asks a machine's window every minute of the clock how long its fuel lasts, or its ore, and remembers what it was told. */
	struct FAsked
	{
		int32 PieceId = 0;
		FName Fuel;
		struct FAnswer { double Now; double End; int32 Fires; };
		TArray<FAnswer> Answers;

		void Ask(const UWorld& World, double Now)
		{
			AAPanels::FMachineScene Scene;
			const bool bThere = AAPanels::GatherMachine(World, PieceId, Scene);
			const FForecast& Lasts = Scene.OreLasts.Fuel == Fuel ? Scene.OreLasts : Scene.Lasts;
			if (bThere && Lasts.Fuel == Fuel)
			{
				Answers.Add({ Now, Now + AAPanels::ClockHours(Lasts.Seconds), Lasts.Fires });
			}
		}

		/** All answers from a time on named the hour in which it really ended, to a quarter of an hour. */
		void Check(FAutomationTestBase& Test, const TCHAR* What, double Really, double From = 0.0) const
		{
			double Worst = 0.0;
			double WorstAt = 0.0;
			double Jump = 0.0;
			int32 Number = 0;
			for (int32 Index = 0; Index < Answers.Num(); ++Index)
			{
				if (Answers[Index].Now < From || Answers[Index].Now > Really)
				{
					continue;
				}
				++Number;
				if (FMath::Abs(Answers[Index].End - Really) > FMath::Abs(Worst))
				{
					Worst = Answers[Index].End - Really;
					WorstAt = Answers[Index].Now;
				}
				Jump = FMath::Max(Jump, Index > 0 ? FMath::Abs(Answers[Index].End - Answers[Index - 1].End) : 0.0);
			}
			Test.TestTrue(FString::Printf(TEXT("%s: asked every minute (%d times)"), What, Number), Number > 30);
			const FString Told = FString::Printf(TEXT("%s: really %s; at worst %.0f min off, told at %s; it never moved by more than %.0f min at once"), What,
				*AAPanels::ClockText(Really).ToString(), Worst * 60.0, *AAPanels::ClockText(WorstAt).ToString(), Jump * 60.0);
			Test.AddInfo(Told);
			Test.TestTrue(Told, FMath::Abs(Worst) <= 0.25 && Jump <= 0.25);
		}
	};

	/** A world with a store, whose clock runs with the sim. Hours go on past midnight. */
	struct FEvening
	{
		AATests::FBridgeRig Rig;
		int32 Store = 0;

		FEvening(double Hours, const FAAGoods& Goods) : Rig(Hours)
		{
			Store = Rig.Place(EAAPieceType::Store, 20, 0);
			Rig.Heat->PutGoods(Store, Goods);
		}
		double Now() const { return Rig.Clock->GetHours() + 24.0 * Rig.Clock->GetDay(); }
		/** A shut hut of 8 x 4 m on its floor, with its corner at the origin. */
		void PlaceHut()
		{
			for (int32 X = 0; X < 8; X += AABuild::FoundationSize)
			{
				Rig.Place(EAAPieceType::Foundation, X, 0);
				Rig.Place(EAAPieceType::Wall, X, 0, 1);
				Rig.Place(EAAPieceType::Wall, X, 4, 1);
				Rig.Place(EAAPieceType::Roof, X, 0, 0, AABuild::WallHeight);
				Rig.Place(EAAPieceType::Wall, 2 * X, 0, 0);
			}
		}
		/** Goes on minute by minute until the machine stops working, at most so many hours. Returns when that was. */
		double RunUntilItStops(int32 Machine, TArrayView<FAsked> Asked, double MostHours, TFunctionRef<bool(const FAAMachineView&)> bStopped)
		{
			const double Step = 60.0 / UAATimeOfDaySubsystem::ClockSecondsPerSimSecond();
			const int32 Most = FMath::CeilToInt32(MostHours * 60.0);
			for (int32 Minute = 0; Minute < Most; ++Minute)
			{
				for (FAsked& One : Asked)
				{
					One.Ask(*Rig.World.Get(), Now());
				}
				Rig.Heat->AdvanceSim(Step, true);
				if (bStopped(Rig.See(Machine)))
				{
					return Now();
				}
			}
			return -1.0;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFuelMeetsSimTest, "AboveAmbient.Panels.TheFuelIsGoneWhenTheWindowSaidSo", AATests::Flags)
bool FAAFuelMeetsSimTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AAFuelTests;
	const auto WaitsForCharcoal = [](const FAAMachineView& View) { return View.Work == EAAWork::WaitingForGoods && View.Missing.Count(TEXT("charcoal")) > 0.0; };

	// The first evening as the players had it: the charcoal of the arrival, a bloomery lit at 16:41, a stove, ore without end.
	{
		FEvening Evening(16.68, { { TEXT("timber"), 1000.0 }, { TEXT("charcoal"), 150.0 }, { TEXT("crushed_hematite"), 900.0 } });
		if (!TestTrue(TEXT("The bridge is ready"), Evening.Rig.Heat->IsReady()))
		{
			return false;
		}
		FAsked Asked[2];
		Asked[0] = { Evening.Rig.Place(EAAPieceType::Bloomery, 0, 0), TEXT("charcoal") };
		Asked[1] = { Evening.Rig.Place(EAAPieceType::Stove, 6, 0), TEXT("timber") };
		Evening.Rig.Heat->SetMachineOn(Asked[1].PieceId, true);
		const double Gone = Evening.RunUntilItStops(Asked[0].PieceId, Asked, 24.0, WaitsForCharcoal);
		TestTrue(TEXT("the bloomery comes to its end"), Gone > 30.0);
		Asked[0].Check(*this, TEXT("a bloomery through the first night"), Gone);
		// The times at which the players asked.
		for (const double Time : { 17.2, 17.0 + 25.0 / 60.0, 18.0 + 5.0 / 60.0, 27.0 })
		{
			const FAsked::FAnswer* Answer = Asked[0].Answers.FindByPredicate([Time](const FAsked::FAnswer& Candidate) { return Candidate.Now >= Time - 1.0 / 60.0; });
			if (TestTrue(TEXT("an answer"), Answer != nullptr))
			{
				TestTrue(FString::Printf(TEXT("At %s it said %s, for %d fire; the charcoal was gone at %s"), *AAPanels::ClockText(Time).ToString(), *AAPanels::ClockText(Answer->End).ToString(),
					Answer->Fires, *AAPanels::ClockText(Gone).ToString()), FMath::Abs(Answer->End - Gone) <= 0.25 && Answer->Fires == 1);
			}
		}
	}

	// Two fires on the same timber: a stove, and a kiln that fires bricks. Both windows say the same, and the kiln goes on
	// with the charcoal after that.
	{
		FEvening Evening(18.0, { { TEXT("timber"), 120.0 }, { TEXT("charcoal"), 40.0 }, { TEXT("clay"), 900.0 } });
		FAsked Asked[2];
		Asked[0] = { Evening.Rig.Place(EAAPieceType::Kiln, 0, 0), TEXT("timber") };
		Asked[1] = { Evening.Rig.Place(EAAPieceType::Stove, 6, 0), TEXT("timber") };
		Evening.Rig.Heat->SetRecipes(Asked[0].PieceId, { TEXT("bricks") });
		Evening.Rig.Heat->SetMachineOn(Asked[1].PieceId, true);
		Evening.Rig.Heat->AdvanceSim(0.1, true);
		const double Gone = Evening.RunUntilItStops(Asked[0].PieceId, Asked, 30.0, [&Evening](const FAAMachineView& View)
		{
			return Evening.Rig.Heat->CountGoods(Evening.Store, TEXT("timber")) <= 0.0 && View.Inside.Count(TEXT("timber")) <= 0.0;
		});
		Asked[0].Check(*this, TEXT("bricks and a stove, by the kiln's window"), Gone);
		Asked[1].Check(*this, TEXT("and by the stove's"), Gone);
		TestTrue(TEXT("each counts both fires"), Asked[0].Answers.Num() > 0 && Asked[1].Answers.Num() > 0 && Asked[0].Answers[0].Fires == 2 && Asked[1].Answers[0].Fires == 2);
		TestTrue(TEXT("and both name the same time"), Asked[0].Answers.Num() > 0 && FMath::IsNearlyEqual(Asked[0].Answers[0].End, Asked[1].Answers[0].End, 1.0e-9));
	}

	// The same in a hut, which gets warm with the two: then the kiln burns less than it did at the start. The window can't
	// know that beforehand; two hours later it has seen most of it.
	{
		FEvening Evening(18.0, { { TEXT("timber"), 120.0 }, { TEXT("clay"), 900.0 } });
		Evening.PlaceHut();
		FAsked Asked[1];
		Asked[0] = { Evening.Rig.Place(EAAPieceType::Kiln, 0, 0), TEXT("timber") };
		const int32 Stove = Evening.Rig.Place(EAAPieceType::Stove, 6, 1);
		Evening.Rig.Heat->SetRecipes(Asked[0].PieceId, { TEXT("bricks") });
		Evening.Rig.Heat->SetMachineOn(Stove, true);
		const double Gone = Evening.RunUntilItStops(Asked[0].PieceId, Asked, 30.0, [&Evening](const FAAMachineView& View)
		{
			return Evening.Rig.Heat->CountGoods(Evening.Store, TEXT("timber")) <= 0.0 && View.Inside.Count(TEXT("timber")) <= 0.0;
		});
		Asked[0].Check(*this, TEXT("bricks and a stove in a hut"), Gone, 20.0);
	}

	// A kiln that makes charcoal of timber, and burns timber to get hot: both count. The bloomery lives on what it makes.
	// From the morning on: at 07:30 the sledge brings more timber.
	{
		FEvening Evening(8.0, { { TEXT("timber"), 420.0 }, { TEXT("charcoal"), 50.0 }, { TEXT("crushed_hematite"), 900.0 } });
		FAsked Asked[2];
		Asked[0] = { Evening.Rig.Place(EAAPieceType::Kiln, 0, 0), TEXT("timber") };
		Asked[1] = { Evening.Rig.Place(EAAPieceType::Bloomery, 6, 0), TEXT("charcoal") };
		Evening.Rig.Heat->SetRecipes(Asked[0].PieceId, { TEXT("charcoal") });
		const double Timber = Evening.RunUntilItStops(Asked[0].PieceId, Asked, 30.0, [](const FAAMachineView& View) { return View.Work == EAAWork::WaitingForGoods; });
		Asked[0].Check(*this, TEXT("timber for a kiln that makes charcoal"), Timber);
		AAPanels::FMachineScene Scene;
		TestTrue(TEXT("its window says that the kiln's charcoal is in it no more: the kiln waits"), AAPanels::GatherMachine(*Evening.Rig.World.Get(), Asked[1].PieceId, Scene) && Scene.Lasts.Makers == 0);
		const double Charcoal = Evening.RunUntilItStops(Asked[1].PieceId, Asked, 18.0, WaitsForCharcoal);
		Asked[1].Check(*this, TEXT("charcoal for a bloomery beside it"), Charcoal);
	}

	// Two bloomeries, the second lit when the first has worked for hours: the first that finds too little ends it for both.
	{
		FEvening Evening(17.0, { { TEXT("charcoal"), 210.0 }, { TEXT("crushed_hematite"), 900.0 } });
		FAsked Asked[2];
		Asked[0] = { Evening.Rig.Place(EAAPieceType::Bloomery, 0, 0), TEXT("charcoal") };
		Evening.Rig.Heat->AdvanceSim(300.0, true);
		Asked[1] = { Evening.Rig.Place(EAAPieceType::Bloomery, 6, 0), TEXT("charcoal") };
		const double Lit = Evening.Now();
		const int32 Both[] = { Asked[0].PieceId, Asked[1].PieceId };
		const double Gone = Evening.RunUntilItStops(Asked[0].PieceId, Asked, 30.0, [&](const FAAMachineView&)
		{
			return WaitsForCharcoal(Evening.Rig.See(Both[0])) || WaitsForCharcoal(Evening.Rig.See(Both[1]));
		});
		Asked[0].Check(*this, TEXT("two bloomeries, by the first"), Gone, Lit + 0.02);
		Asked[1].Check(*this, TEXT("and by the second"), Gone, Lit + 0.02);
	}
	return true;
}

namespace AAFuelTests
{
	const auto WaitsForOre = [](const FAAMachineView& View) { return View.Work == EAAWork::WaitingForGoods && View.Missing.Count(TEXT("crushed_hematite")) > 0.0; };

	/** The lines of a machine's window that say how long something lasts, from the top down. */
	TArray<FString> LastsLines(const UWorld& World, int32 PieceId)
	{
		AAPanels::FMachineScene Scene;
		AAPanels::GatherMachine(World, PieceId, Scene);
		FAAHudPainter Painter(1920.0, 1080.0);
		TArray<AAPanels::FButton> Buttons;
		AAPanels::DrawMachine(Painter, Scene, FVector2D::ZeroVector, Buttons);
		TArray<FString> Lines;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			if (Lines.Num() > 0 && !Lines.Last().EndsWith(TEXT(".")))
			{
				Lines.Last() += TEXT(" ") + Mark.Text;  // a long one goes on in the next line
			}
			else if (Mark.Text.Contains(TEXT(" lasts ")))
			{
				Lines.Add(Mark.Text);
			}
		}
		return Lines;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAOreMeetsSimTest, "AboveAmbient.Panels.TheOreIsGoneWhenTheWindowSaidSo", AATests::Flags)
bool FAAOreMeetsSimTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AAFuelTests;
	const FName Ore = TEXT("crushed_hematite");

	// Player 8 on the second day: 14:57, a batch at 99 %, 270 kg of ore in the store and 110 of charcoal, with a kiln that makes more. "Charcoal
	// lasts 1.2 days" was all the window said, and by his own sum the iron would have ended at about 05:20.
	{
		FEvening Evening(12.0, { { TEXT("charcoal"), 150.0 }, { TEXT("timber"), 700.0 }, { Ore, 40.0 } });
		if (!TestTrue(TEXT("The bridge is ready"), Evening.Rig.Heat->IsReady()))
		{
			return false;
		}
		UAAHeatBridgeSubsystem& Heat = *Evening.Rig.Heat;
		const int32 Id = Evening.Rig.Place(EAAPieceType::Bloomery, 0, 0);
		const int32 Kiln = Evening.Rig.Place(EAAPieceType::Kiln, 6, 0);
		Heat.SetRecipes(Kiln, { TEXT("charcoal") });
		// His window said "99 %" and "1 min left".
		for (int32 Step = 0; Step < 4000 && Evening.Rig.See(Id).Progress < 0.994; ++Step)
		{
			Heat.AdvanceSim(0.1, true);
		}
		Evening.Rig.SetHours(14.0 + 57.0 / 60.0);
		Heat.PutGoods(Evening.Store, { { Ore, 270.0 }, { TEXT("hematite_ore"), 10.0 } });
		TArray<FString> Lines = LastsLines(*Evening.Rig.World.Get(), Id);
		TestEqual(TEXT("270 kg lie there"), Heat.CountGoods(Evening.Store, Ore), 270.0, 1.0e-6);
		TestTrue(TEXT("The ore stands first: ") + FString::Join(Lines, TEXT(" | ")), Lines.Num() == 2 && Lines[0] == TEXT("Crushed ore lasts 14 h, until 05:21.") && Lines[1].StartsWith(TEXT("Charcoal lasts ")));
		FAsked Asked[1] = { { Id, Ore } };
		const double Gone = Evening.RunUntilItStops(Id, Asked, 15.0, WaitsForOre);
		Asked[0].Check(*this, TEXT("player 8's second night"), Gone);
		TestEqual(TEXT("It waits for ore from 05:21 on, give or take a minute"), Gone, 24.0 + 5.0 + 21.5 / 60.0, 1.5 / 60.0);
	}

	// The first evening: a cold bloomery, and a crusher beside it with the ore of the arrival. That is crushed long before it is needed.
	{
		FEvening Evening(16.68, { { TEXT("charcoal"), 400.0 }, { Ore, 40.0 }, { TEXT("hematite_ore"), 110.0 } });
		FAsked Asked[1] = { { Evening.Rig.Place(EAAPieceType::Bloomery, 0, 0), Ore } };
		const int32 Crusher = Evening.Rig.Place(EAAPieceType::Crusher, 6, 0);
		Evening.Rig.Heat->AdvanceSim(20.0, true);
		TArray<FString> Lines = LastsLines(*Evening.Rig.World.Get(), Asked[0].PieceId);
		TestTrue(TEXT("With the crusher's: ") + FString::Join(Lines, TEXT(" | ")), Lines.Num() > 0 && Lines[0].StartsWith(TEXT("Crushed ore lasts ")) && Lines[0].EndsWith(TEXT(", with what the crusher makes.")));
		const double Gone = Evening.RunUntilItStops(Asked[0].PieceId, Asked, 14.0, WaitsForOre);
		Asked[0].Check(*this, TEXT("a bloomery and a crusher"), Gone);
		TestEqual(TEXT("40 kg and two batches of 50: three blooms, and 20 kg are left"), Evening.Rig.See(Asked[0].PieceId).BatchesDone, static_cast<int64>(3));
		TestTrue(TEXT("and the crusher has no more ore for a batch"), Evening.Rig.See(Crusher).Work == EAAWork::WaitingForGoods);
	}

	// A crusher that is switched off makes nothing, whatever lies there. Switched on, it counts at once.
	{
		FEvening Evening(12.0, { { TEXT("charcoal"), 400.0 }, { Ore, 100.0 }, { TEXT("hematite_ore"), 300.0 } });
		FAsked Asked[1] = { { Evening.Rig.Place(EAAPieceType::Bloomery, 0, 0), Ore } };
		const int32 Crusher = Evening.Rig.Place(EAAPieceType::Crusher, 6, 0);
		Evening.Rig.Heat->SetMachineOn(Crusher, false);
		Evening.Rig.Heat->AdvanceSim(1.0, true);
		const TArray<FString> Off = LastsLines(*Evening.Rig.World.Get(), Asked[0].PieceId);
		Evening.Rig.Heat->SetMachineOn(Crusher, true);
		const TArray<FString> On = LastsLines(*Evening.Rig.World.Get(), Asked[0].PieceId);
		Evening.Rig.Heat->SetMachineOn(Crusher, false);
		TestTrue(TEXT("Off: ") + FString::Join(Off, TEXT(" | ")), Off.Num() == 2 && !Off[0].Contains(TEXT("crusher")) && !Off[1].Contains(TEXT("crusher")));
		TestTrue(TEXT("On: ") + FString::Join(On, TEXT(" | ")), On.Num() == 2 && (On[0] + On[1]).Contains(TEXT(", with what the crusher makes.")));
		Asked[0].Check(*this, TEXT("a crusher that is off"), Evening.RunUntilItStops(Asked[0].PieceId, Asked, 14.0, WaitsForOre));
	}

	// Two bloomeries, the second lit when the first has worked for a while: without a crusher, and with one that has ore. The first
	// that has to wait ends it for both.
	for (const bool bCrusher : { false, true })
	{
		FEvening Evening(16.0, { { TEXT("charcoal"), 900.0 }, { Ore, bCrusher ? 90.0 : 330.0 }, { TEXT("hematite_ore"), bCrusher ? 260.0 : 0.0 } });
		FAsked Asked[2];
		Asked[0] = { Evening.Rig.Place(EAAPieceType::Bloomery, 0, 0), Ore };
		Evening.Rig.Heat->AdvanceSim(170.0, true);
		Asked[1] = { Evening.Rig.Place(EAAPieceType::Bloomery, 6, 0), Ore };
		if (bCrusher)
		{
			Evening.Rig.Place(EAAPieceType::Crusher, 12, 0);
		}
		Evening.Rig.Heat->AdvanceSim(0.1, true);
		const double Lit = Evening.Now();
		const FString Line = FString::Join(LastsLines(*Evening.Rig.World.Get(), Asked[1].PieceId), TEXT(" | "));
		TestTrue(TEXT("For both: ") + Line, Line.Contains(TEXT("Crushed ore for both bloomeries lasts ")) && Line.Contains(TEXT("crusher")) == bCrusher);
		const double Gone = Evening.RunUntilItStops(Asked[0].PieceId, Asked, 14.0, [&](const FAAMachineView&)
		{
			return WaitsForOre(Evening.Rig.See(Asked[0].PieceId)) || WaitsForOre(Evening.Rig.See(Asked[1].PieceId));
		});
		Asked[0].Check(*this, bCrusher ? TEXT("two bloomeries and a crusher, by the first") : TEXT("two bloomeries, by the first"), Gone, Lit);
		Asked[1].Check(*this, TEXT("and by the second"), Gone, Lit);
		TestTrue(TEXT("each counts both"), Asked[0].Answers.Num() > 0 && Asked[1].Answers.Num() > 0 && Asked[0].Answers.Last().Fires == 2 && Asked[1].Answers[0].Fires == 2);
	}

	// No line where it would be of no use: switched off, without a store, for a machine that takes no ore.
	{
		FEvening Evening(12.0, { { TEXT("charcoal"), 400.0 }, { Ore, 100.0 }, { TEXT("hematite_ore"), 300.0 }, { TEXT("timber"), 300.0 } });
		const int32 Far = Evening.Rig.Place(EAAPieceType::Bloomery, 100, 0);
		const int32 Id = Evening.Rig.Place(EAAPieceType::Bloomery, 0, 0);
		const int32 Crusher = Evening.Rig.Place(EAAPieceType::Crusher, 6, 0);
		const int32 Kiln = Evening.Rig.Place(EAAPieceType::Kiln, 10, 0);
		Evening.Rig.Heat->SetRecipes(Kiln, { TEXT("charcoal") });
		Evening.Rig.Heat->AdvanceSim(5.0, true);
		TestTrue(TEXT("one that heats up has it"), LastsLines(*Evening.Rig.World.Get(), Id).Num() == 2);
		Evening.Rig.Heat->SetMachineOn(Id, false);
		TestTrue(TEXT("off, no store, a crusher"), LastsLines(*Evening.Rig.World.Get(), Id).Num() == 0 && LastsLines(*Evening.Rig.World.Get(), Far).Num() == 0 && LastsLines(*Evening.Rig.World.Get(), Crusher).Num() == 0);
		TestTrue(TEXT("a kiln speaks of its timber only"), LastsLines(*Evening.Rig.World.Get(), Kiln).Num() == 1);
	}
	return true;
}

namespace AAFuelTests
{
	/** Every text in a machine's window, line by line. */
	TArray<FString> Written(const AAPanels::FMachineScene& Scene)
	{
		FAAHudPainter Painter(1920.0, 1080.0);
		TArray<AAPanels::FButton> Buttons;
		AAPanels::DrawMachine(Painter, Scene, FVector2D::ZeroVector, Buttons);
		TArray<FString> Lines;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			Lines.Add(Mark.Text);
		}
		return Lines;
	}
	/** What its window says of the fire. */
	FString BurnsLine(const AAPanels::FMachineScene& Scene)
	{
		const TArray<FString> Lines = Written(Scene);
		const FString* Line = Lines.FindByPredicate([](const FString& Text) { return Text.StartsWith(TEXT("Burns ")) || Text == TEXT("The batch keeps itself hot.") || Text == TEXT("The fire is out."); });
		return Line ? *Line : FString();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABurnsUntilTest, "AboveAmbient.Panels.TheFireSaysUntilWhenItBurnsMore", AATests::Flags)
bool FAABurnsUntilTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AAFuelTests;
	const FAAGoods Plenty = { { TEXT("timber"), 900.0 }, { TEXT("charcoal"), 150.0 }, { TEXT("crushed_hematite"), 400.0 }, { TEXT("clay"), 300.0 } };
	/** All that a machine's window says of its fire over some hours of the sim, one after the other. */
	auto Lines = [&](EAAPieceType Type, FName Makes, double Seconds, AAPanels::FMachineScene& OutLast)
	{
		FEvening Evening(16.68, Plenty);
		const int32 Id = Evening.Rig.Place(Type, 0, 0);
		Evening.Rig.Heat->SetRecipes(Id, { Makes });
		TArray<FString> Said;
		for (double Passed = 0.0; Passed < Seconds; Passed += 0.1)
		{
			Evening.Rig.Heat->AdvanceSim(0.1, true);
			if (AAPanels::GatherMachine(*Evening.Rig.World.Get(), Id, OutLast) && (Said.Num() == 0 || Said.Last() != BurnsLine(OutLast)))
			{
				Said.Add(BurnsLine(OutLast));
			}
		}
		return Said;
	};

	// "Burns 8.4 kg charcoal an hour besides the batch's own" was read as twice the charcoal for the whole night. And the first
	// batch is not the only one: the next ones come in cold, and don't bring the words back.
	AAPanels::FMachineScene Scene;
	const TArray<FString> Bloomery = Lines(EAAPieceType::Bloomery, TEXT("iron_bloom"), 600.0, Scene);
	const TArray<FString> Expected = { TEXT("Burns 8.4 kg charcoal an hour."), TEXT("Burns 17 kg charcoal an hour until 1,300 °C, then 8.3 kg."), TEXT("Burns the batch's 20 kg charcoal, 8.3 kg an hour.") };
	TestEqual(TEXT("A bloomery over two batches"), FString::Join(Bloomery, TEXT(" | ")), FString::Join(Expected, TEXT(" | ")));
	TestEqual(TEXT("It is held where the words say"), Scene.View.HearthCelsius, Scene.Held.Celsius, 20.0);

	// A kiln that makes charcoal burns timber only to get hot.
	const TArray<FString> Charcoal = Lines(EAAPieceType::Kiln, TEXT("charcoal"), 200.0, Scene);
	TestTrue(TEXT("Charcoal: ") + FString::Join(Charcoal, TEXT(" | ")), Charcoal.Num() > 1 && Charcoal[0] == TEXT("Burns 12 kg timber an hour until 500 °C.") && Charcoal.Last() == TEXT("The batch keeps itself hot."));

	// One that fires bricks goes on burning, but less: the number after "then" is what it burns in the end.
	const TArray<FString> Bricks = Lines(EAAPieceType::Kiln, TEXT("bricks"), 900.0, Scene);
	FString Then;
	TestTrue(TEXT("Bricks: ") + Bricks[0], Bricks[0].StartsWith(TEXT("Burns 12 kg timber an hour until 1,050 °C, then ")) && Bricks[0].Split(TEXT("then "), nullptr, &Then));
	const double Really = FCString::Atod(*Bricks.Last().RightChop(FString(TEXT("Burns ")).Len()));
	TestTrue(FString::Printf(TEXT("It said %s, and it is '%s'"), *Then, *Bricks.Last()), Bricks.Last().EndsWith(TEXT(" kg timber an hour.")) && Really > 4.0 && FMath::Abs(FCString::Atod(*Then) / Really - 1.0) < 0.05);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWaitingKilnTest, "AboveAmbient.Panels.AWaitingKilnEatsNoCharcoal", AATests::Flags)
bool FAAWaitingKilnTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AAFuelTests;
	// Three players asked whether the kiln that waits for timber eats the bloomery's charcoal meanwhile. It doesn't: its fire is out, and
	// both say so, the line that every window has of it and the list of what lies in its store.
	{
		FEvening Evening(17.0, { { TEXT("timber"), 180.0 }, { TEXT("charcoal"), 146.0 } });
		const int32 Kiln = Evening.Rig.Place(EAAPieceType::Kiln, 0, 0);
		Evening.Rig.Heat->SetRecipes(Kiln, { TEXT("charcoal") });
		const double Waits = Evening.RunUntilItStops(Kiln, {}, 6.0, [](const FAAMachineView& View) { return View.Work == EAAWork::WaitingForGoods; });
		TestTrue(TEXT("One batch, and then it waits for timber"), Waits > 0.0 && Evening.Rig.See(Kiln).BatchesDone == 1);
		const double Timber = Evening.Rig.Heat->CountGoods(Evening.Store, TEXT("timber"));
		const double Charcoal = Evening.Rig.Heat->CountGoods(Evening.Store, TEXT("charcoal"));
		TestTrue(FString::Printf(TEXT("It burnt timber and no charcoal: 146 kg of that, and what it made, are %.1f kg"), Charcoal), Charcoal > 146.0 + 24.0 && Timber < 80.0);
		bool bOut = true;
		for (int32 Hour = 0; Hour < 10; ++Hour)
		{
			for (int32 Part = 0; Part < 10; ++Part)
			{
				Evening.Rig.Heat->AdvanceSim(10.0, true);
				const FAAMachineView View = Evening.Rig.See(Kiln);
				bOut &= View.Work == EAAWork::WaitingForGoods && View.FireKilowatts == 0.0;
			}
		}
		TestTrue(TEXT("Ten hours without a fire"), bOut);
		TestEqual(TEXT("All the charcoal is still there"), Evening.Rig.Heat->CountGoods(Evening.Store, TEXT("charcoal")), Charcoal, 1.0e-6);
		TestEqual(TEXT("And the timber"), Evening.Rig.Heat->CountGoods(Evening.Store, TEXT("timber")), Timber, 1.0e-6);
		AAPanels::FMachineScene Scene;
		AAPanels::GatherMachine(*Evening.Rig.World.Get(), Kiln, Scene);
		const TArray<FString> Lines = Written(Scene);
		TestTrue(TEXT("Its line: ") + AAPanels::WorkLine(Scene.View).ToString(), AAPanels::WorkLine(Scene.View).ToString().EndsWith(TEXT(" kg timber. Its fire is out.")) && Lines.Contains(AAPanels::WorkLine(Scene.View).ToString()));
		// The recipe is called "Charcoal", and == doesn't tell the two apart.
		auto Has = [&Lines](const TCHAR* Text) { return Lines.ContainsByPredicate([Text](const FString& Line) { return Line.Equals(Text, ESearchCase::CaseSensitive); }); };
		TestTrue(TEXT("Its list has the timber it waits for, and no word of charcoal as fuel"), Has(TEXT("timber")) && !Has(TEXT("charcoal")) && !Has(TEXT("to burn")));
	}

	// Bricks take no fuel as goods, so the list names what it burns: timber as long as there is some. When that is gone in the
	// middle of a batch it goes on with charcoal, and only then the list says so.
	{
		FEvening Evening(17.0, { { TEXT("timber"), 14.0 }, { TEXT("charcoal"), 40.0 }, { TEXT("clay"), 90.0 } });
		const int32 Kiln = Evening.Rig.Place(EAAPieceType::Kiln, 0, 0);
		Evening.Rig.Heat->SetRecipes(Kiln, { TEXT("bricks") });
		TArray<FString> Listed;
		double Eaten = 0.0;
		bool bWorked = false;
		bool bEverStopped = false;
		for (int32 Step = 0; Step < 600; ++Step)
		{
			Evening.Rig.Heat->AdvanceSim(1.0, true);
			AAPanels::FMachineScene Scene;
			AAPanels::GatherMachine(*Evening.Rig.World.Get(), Kiln, Scene);
			bWorked |= Scene.View.Work == EAAWork::Working;
			bEverStopped |= bWorked && Scene.View.Work != EAAWork::Working;
			const bool bTimber = Scene.Store.Count(TEXT("timber")) > 0.0;
			Eaten = bTimber ? Eaten : 40.0 - Scene.Store.Count(TEXT("charcoal"));
			const TArray<FString> Lines = Written(Scene);
			const int32 At = Lines.Find(TEXT("to burn"));
			const FString Row = At > 0 ? Lines[At - 1] : FString();
			if (Listed.Num() == 0 || Listed.Last() != Row)
			{
				Listed.Add(Row);
			}
			if (Row != (bTimber ? TEXT("timber") : TEXT("charcoal")))
			{
				AddError(FString::Printf(TEXT("After %d s it lists '%s' to burn, with %.2f kg timber in the store"), Step + 1, *Row, Scene.Store.Count(TEXT("timber"))));
				break;
			}
		}
		TestEqual(TEXT("What it burns, in turn"), FString::Join(Listed, TEXT(" | ")), FString(TEXT("timber | charcoal")));
		TestTrue(FString::Printf(TEXT("It worked on without a stop, on %.1f kg charcoal"), Eaten), bWorked && !bEverStopped && Eaten > 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWindowWatchTest, "AboveAmbient.Panels.TheForecastIsNotWorkedOutInEveryPicture", AATests::Flags)
bool FAAWindowWatchTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AAFuelTests;
	// Seven fires, lit one after the other. The window of the last one stays open for a minute of play, at normal speed and at eight times
	// that, and in every picture it is held against the whole truth. Meanwhile its hearth gets hot, and more goods come.
	FEvening Evening(17.0, { { TEXT("charcoal"), 400.0 }, { TEXT("crushed_hematite"), 900.0 }, { TEXT("timber"), 300.0 }, { TEXT("clay"), 300.0 } });
	const UWorld& World = *Evening.Rig.World.Get();
	UAAHeatBridgeSubsystem* Heat = Evening.Rig.Heat;
	int32 Id = 0;
	for (int32 Number = 0; Number < 7; ++Number)
	{
		const EAAPieceType Types[] = { EAAPieceType::Bloomery, EAAPieceType::Stove, EAAPieceType::Kiln };
		Id = Evening.Rig.Place(Types[Number % 3], 5 * Number, 10);
		Heat->SetRecipes(Id, Number % 3 == 2 ? TArray<FName>{ TEXT("bricks") } : AAPanels::OwnHabit(Types[Number % 3]));
		Heat->SetMachineOn(Id, true);
		Heat->AdvanceSim(3.7, true);
	}
	AAPanels::FMachineWatch Watch;
	AAPanels::FMachineScene Shown;
	AAPanels::FMachineScene Truth;
	auto Picture = [&](double Seconds)
	{
		const bool bThere = Watch.Look(World, Id, Seconds, Shown) && AAPanels::GatherMachine(World, Id, Truth);
		return bThere && Shown.View.Work == Truth.View.Work && Shown.Lasts.Fuel == Truth.Lasts.Fuel && Shown.Lasts.Fires == Truth.Lasts.Fires && Shown.Lasts.bLonger == Truth.Lasts.bLonger && Shown.Held.Celsius == Truth.Held.Celsius
			&& Shown.OreLasts.Fuel == Truth.OreLasts.Fuel && Shown.OreLasts.Fires == Truth.OreLasts.Fires && Shown.OreLasts.bLonger == Truth.OreLasts.bLonger && FMath::Abs(Shown.OreLasts.Seconds - Truth.OreLasts.Seconds) < 5.0
			&& (Shown.HotSeconds < 0.0) == (Truth.HotSeconds < 0.0) && FMath::Abs(Shown.HotSeconds - Truth.HotSeconds) < 0.5;
	};
	double Seconds = 100.0;
	double Farthest = 0.0;
	int32 Changes = 1;
	int32 Hot = 0;
	int32 Wrong = 0;
	EAAWork Work = EAAWork::Off;
	for (const int32 Speed : { 1, 8 })
	{
		const int32 Before = Watch.GetTimesForetold();
		Changes = 1;
		for (int32 Frame = 0; Frame < 1800; ++Frame, Seconds += 1.0 / 60.0)
		{
			// Ten steps of the sim in a second, or eighty.
			if (Frame % 6 == 0)
			{
				Heat->AdvanceSim(0.1 * Speed, true);
			}
			Wrong += Picture(Seconds) ? 0 : 1;
			Farthest = FMath::Max(Farthest, FMath::Abs(Shown.Lasts.Seconds - Truth.Lasts.Seconds));
			Changes += Shown.View.Work != Work ? 1 : 0;
			Work = Shown.View.Work;
			Hot += Shown.HotSeconds >= 0.0 ? 1 : 0;
		}
		const int32 Times = Watch.GetTimesForetold() - Before;
		TestTrue(FString::Printf(TEXT("At speed %d it was worked out %d times in 30 s and 1800 pictures"), Speed, Times), Times >= 100 && Times <= 120 + 4 * Changes);
	}
	TestEqual(TEXT("Pictures that said something else"), Wrong, 0);
	TestTrue(FString::Printf(TEXT("The end of the fuel was off by at most %.2f s of the sim"), Farthest), Farthest < 5.0);
	TestTrue(FString::Printf(TEXT("It heated up in %d pictures and then worked"), Hot), Hot > 300 && Work == EAAWork::Working);

	// What is done in the window shows in the next picture, however soon that is.
	Heat->SetMachineOn(Id, false);
	TestTrue(TEXT("Switched off: no word on its fuel"), Picture(Seconds) && Shown.Lasts.Fuel.IsNone());
	Heat->SetMachineOn(Id, true);
	TestTrue(TEXT("And on again"), Picture(Seconds) && !Shown.Lasts.Fuel.IsNone());
	const int32 Fires = Shown.Lasts.Fires;
	Evening.Rig.Build->RemovePiece(Evening.Rig.Find(EAAPieceType::Bloomery));
	TestTrue(TEXT("One fire less is seen at once"), Picture(Seconds) && Shown.Lasts.Fires == Fires - 1);
	Evening.Rig.Build->RemovePiece(Id);
	TestFalse(TEXT("And that it is gone itself"), Watch.Look(World, Id, Seconds, Shown));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAShortGoodsTest, "AboveAmbient.Panels.WhatFallsShortNeverReadsAsEnough", AATests::Flags)
bool FAAShortGoodsTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AAFuelTests;
	// The charcoal runs out while a bloomery heats up: its fire stops as soon as the store has less than a batch takes, by a
	// few hundred grams or by some grams. "Waits for 0 kg charcoal", beside 20 kg that a batch takes and 20 kg in the store?
	int32 Close = 0;
	for (int32 Case = 0; Case < 8; ++Case)
	{
		FEvening Evening(17.0, { { TEXT("charcoal"), 23.0 + 0.3 * Case }, { TEXT("crushed_hematite"), 900.0 } });
		const int32 Id = Evening.Rig.Place(EAAPieceType::Bloomery, 0, 0);
		AAPanels::FMachineScene Scene;
		for (int32 Step = 0; Step < 1200 && AAPanels::GatherMachine(*Evening.Rig.World.Get(), Id, Scene) && Scene.View.Missing.Count(TEXT("charcoal")) <= 0.0; ++Step)
		{
			Evening.Rig.Heat->AdvanceSim(0.1, true);
		}
		const double There = Evening.Rig.Heat->CountGoods(Evening.Store, TEXT("charcoal"));
		FAAHudPainter Painter(1920.0, 1080.0);
		TArray<AAPanels::FButton> Buttons;
		AAPanels::DrawMachine(Painter, Scene, FVector2D::ZeroVector, Buttons);
		// The row of the charcoal: its name, what a batch takes, what the store has.
		const FAAHudPainter::FMark* Name = Painter.GetMarks().FindByPredicate([](const FAAHudPainter::FMark& Mark) { return Mark.Text == TEXT("charcoal"); });
		TArray<FString> Row;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			if (Name && !Mark.Text.IsEmpty() && FMath::IsNearlyEqual(Mark.Area.Min.Y, Name->Area.Min.Y, 0.5) && Mark.Area.Min.X > Name->Area.Max.X)
			{
				Row.Add(Mark.Text);
			}
		}
		const FString Line = AAPanels::WorkLine(Scene.View).ToString();
		const FString What = FString::Printf(TEXT("%.4f kg in the store: '%s', the row says '%s'"), There, *Line, *FString::Join(Row, TEXT(" / ")));
		if (TestTrue(What, There < 20.0 && There > 19.0 && Scene.View.Work == EAAWork::WaitingForGoods && Row.Num() == 2))
		{
			const double Reads = FCString::Atod(*Row[1]);
			TestTrue(What + TEXT(": less than a batch takes"), Row[0] == TEXT("20 kg") && Reads < 20.0 && FMath::Abs(Reads - There) <= 0.5);
			const double Waits = FCString::Atod(*Line.RightChop(FString(TEXT("Waits for ")).Len()));
			TestTrue(What + TEXT(": it waits for something"), Line.StartsWith(TEXT("Waits for ")) && Waits > 0.0 && FMath::Abs(Waits - (20.0 - There)) <= 0.1);
			Close += There >= 19.5 ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("%d times it was less than half a kilogram"), Close), Close >= 3);

	// A little is not nothing, and nothing is nothing.
	TestEqual(TEXT("30 g"), AAGoods::AmountText(TEXT("charcoal"), 0.03).ToString(), FString(TEXT("0.1 kg charcoal")));
	TestEqual(TEXT("60 g"), AAGoods::AmountText(TEXT("charcoal"), 0.06).ToString(), FString(TEXT("0.1 kg charcoal")));
	TestEqual(TEXT("140 g"), AAGoods::AmountText(TEXT("charcoal"), 0.14).ToString(), FString(TEXT("0.1 kg charcoal")));
	TestEqual(TEXT("nothing"), AAGoods::AmountText(TEXT("charcoal"), 0.0).ToString(), FString(TEXT("0 kg charcoal")));

	// So it is in the tables, where a stove burns the last of the timber: that takes ten seconds of play, and the window says until when.
	AAPanels::FStoreScene Store;
	Store.Goods = { { TEXT("timber"), 0.03 } };
	AAPanels::FMachineScene Stove;
	Stove.View.Type = EAAPieceType::Stove;
	Stove.View.StorePieceId = 1;
	Stove.Store = Store.Goods;
	for (const bool bStore : { true, false })
	{
		FAAHudPainter Painter(1920.0, 1080.0);
		TArray<AAPanels::FButton> Buttons;
		bStore ? AAPanels::DrawStore(Painter, Store) : AAPanels::DrawMachine(Painter, Stove, FVector2D::ZeroVector, Buttons);
		auto Shows = [&Painter](const TCHAR* Text) { return Painter.GetMarks().ContainsByPredicate([Text](const FAAHudPainter::FMark& Mark) { return Mark.Text == Text; }); };
		TestTrue(bStore ? TEXT("In the store's window") : TEXT("In the stove's"), Shows(TEXT("0.1 kg")) && !Shows(TEXT("0 kg")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHearthMeetsSimTest, "AboveAmbient.Panels.TheHearthIsHotWhenTheWindowSaidSo", AATests::Flags)
bool FAAHearthMeetsSimTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AAFuelTests;
	auto Written = [](const AAPanels::FMachineScene& Scene)
	{
		FAAHudPainter Painter(1920.0, 1080.0);
		TArray<AAPanels::FButton> Buttons;
		AAPanels::DrawMachine(Painter, Scene, FVector2D::ZeroVector, Buttons);
		FString All;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			All += Mark.Text + TEXT("\n");
		}
		return All;
	};
	const FAAGoods Plenty = { { TEXT("timber"), 900.0 }, { TEXT("charcoal"), 150.0 }, { TEXT("crushed_hematite"), 80.0 }, { TEXT("clay"), 100.0 }, { TEXT("limestone"), 60.0 }, { TEXT("native_copper"), 40.0 } };
	const TPair<EAAPieceType, FName> Cases[] = { { EAAPieceType::Bloomery, TEXT("iron_bloom") }, { EAAPieceType::Kiln, TEXT("charcoal") }, { EAAPieceType::Kiln, TEXT("bricks") },
		{ EAAPieceType::Kiln, TEXT("quicklime") }, { EAAPieceType::Kiln, TEXT("annealed_copper") } };
	for (const TPair<EAAPieceType, FName>& Case : Cases)
	{
		// Set up cold on the evening of the arrival. From the first moment on the window names the minute.
		const FString What = FString::Printf(TEXT("%s, %s"), AABuild::TypeId(Case.Key), *Case.Value.ToString());
		FEvening Evening(16.68, Plenty);
		const int32 Id = Evening.Rig.Place(Case.Key, 0, 0);
		TestTrue(What + TEXT(": told what to make"), Evening.Rig.Heat->SetRecipes(Id, { Case.Value }));
		Evening.Rig.Heat->AdvanceSim(0.1, true);
		AAPanels::FMachineScene Scene;
		TArray<double> Said;
		bool bWritten = true;
		for (int32 Look = 0; Look < 1000 && AAPanels::GatherMachine(*Evening.Rig.World.Get(), Id, Scene) && Scene.View.Work == EAAWork::HeatingUp; ++Look)
		{
			Said.Add(Scene.ClockHours + AAPanels::ClockHours(Scene.HotSeconds));
			bWritten &= Written(Scene).Contains(FString::Printf(TEXT("°C. Hot at %s."), *AAPanels::ClockText(Said.Last()).ToString()));
			Evening.Rig.Heat->AdvanceSim(0.5, true);
		}
		const double Hot = Evening.Now();
		if (TestTrue(What + TEXT(": it heats up, and then it works"), Said.Num() >= 10 && Scene.View.Work == EAAWork::Working))
		{
			double Worst = 0.0;
			for (const double Hours : Said)
			{
				Worst = FMath::Max(Worst, FMath::Abs(Hours - Hot) * 60.0);
			}
			TestTrue(FString::Printf(TEXT("%s: first it said %s, it was hot at %s; at worst %.1f minutes off"), *What, *AAPanels::ClockText(Said[0]).ToString(), *AAPanels::ClockText(Hot).ToString(), Worst), Worst <= 1.5);
			AddInfo(FString::Printf(TEXT("%s: lit at 16:41, first it said %s, hot at %s, at worst %.1f minutes off"), *What, *AAPanels::ClockText(Said[0]).ToString(), *AAPanels::ClockText(Hot).ToString(), Worst));
		}
		TestTrue(What + TEXT(": the window wrote it, every time"), bWritten);
		TestFalse(What + TEXT(": not a word of it once it works"), Written(Scene).Contains(TEXT("Hot at")));
	}

	// The fuel is gone before the hearth is hot: then the window doesn't name a time at which it won't be.
	FEvening Poor(16.68, { { TEXT("timber"), 3.0 }, { TEXT("clay"), 100.0 } });  // burns for 25 seconds, and hot after 34
	const int32 Kiln = Poor.Rig.Place(EAAPieceType::Kiln, 0, 0);
	Poor.Rig.Heat->SetRecipes(Kiln, { TEXT("bricks") });
	Poor.Rig.Heat->AdvanceSim(2.0, true);
	AAPanels::FMachineScene Scene;
	TestTrue(TEXT("a kiln with too little timber heats up"), AAPanels::GatherMachine(*Poor.Rig.World.Get(), Kiln, Scene) && Scene.View.Work == EAAWork::HeatingUp);
	TestTrue(TEXT("its window names no time"), Scene.HotSeconds < 0.0 && !Written(Scene).Contains(TEXT("Hot at")) && Written(Scene).Contains(TEXT("Heats up:")));
	Poor.Rig.Heat->AdvanceSim(60.0, true);
	TestTrue(TEXT("and it never gets hot"), Poor.Rig.See(Kiln).Work == EAAWork::NoFuel);
	return true;
}

#endif
