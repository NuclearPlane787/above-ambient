#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AANightRules.h"
#include "AAOrders.h"
#include "AATimeOfDaySubsystem.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

/** Whole made-up nights through the plain books of the night's test and the orders: no world, no sim. */
namespace AANightRuleTests
{
	/** A step of the sim is so many hours of the clock. */
	constexpr double StepHours = 0.001;

	FAANightMachineSample MadeUpMachine(int32 PieceId, const TCHAR* Name, double Speed = 1.0, double Celsius = 18.0)
	{
		FAANightMachineSample Machine;
		Machine.PieceId = PieceId;
		Machine.Name = FText::FromString(Name);
		Machine.bHasWork = true;
		Machine.Speed = Speed;
		Machine.bCold = Celsius < 30.0;
		Machine.FeltCelsius = Celsius;
		return Machine;
	}

	/** A workshop where all is well: iron all the time, a frame every two hours, a bloomery and a press at full speed. */
	FAANightSample GoodSample(double Hours)
	{
		FAANightSample Sample;
		Sample.Hours = Hours;
		Sample.bIron = true;
		Sample.Frames = FMath::FloorToDouble(Hours / 2.0);
		Sample.Machines.Add(MadeUpMachine(1, TEXT("Bloomery"), 1.0, 24.0));
		Sample.Machines.Add(MadeUpMachine(2, TEXT("Press")));
		return Sample;
	}

	void Idle(FAANightMachineSample& Machine)
	{
		Machine.bHasWork = false;
	}

	void NoIron(FAANightSample& Sample, EAANoIron Why, FName Missing = NAME_None)
	{
		Sample.bIron = false;
		Sample.NoIron = Why;
		Sample.Missing = Missing;
	}

	/** The time of the night, since the start: At(22, 10) is 22:10 on the first evening, At(3, 12) is 03:12 the next morning. */
	double At(int32 Hour, int32 Minute, int32 Day = 1)
	{
		return (Day - 1) * 24.0 + Hour + Minute / 60.0 + (Hour < 12 ? 24.0 : 0.0);
	}

	/** Whether the step that ends at this time began in a stretch of the night. */
	bool IsIn(const FAANightSample& Sample, double From, double To)
	{
		const double Began = Sample.Hours - StepHours;
		return Began >= From - 1.0e-7 && Began < To - 1.0e-7;
	}

	/** Plays from one time to another as the sim does, step by step; Change may spoil a step. Returns how many nights ended. */
	int32 Play(FAANightBook& Book, double From, double To, TFunctionRef<void(FAANightSample&)> Change)
	{
		int32 Ended = 0;
		const int32 Steps = FMath::RoundToInt32((To - From) / StepHours);
		double Hours = From;
		for (int32 Step = 0; Step < Steps && Step < 400000; ++Step)
		{
			Hours += StepHours;  // adding up as the clock does, with its small errors
			FAANightSample Sample = GoodSample(Hours);
			Change(Sample);
			Ended += Book.Step(Sample) == FAANightBook::EEvent::Ended ? 1 : 0;
		}
		return Ended;
	}

	/** One night from 17:00 to 08:00 that ends as Change has it. */
	FAANightResult PlayNight(TFunctionRef<void(FAANightSample&)> Change)
	{
		FAANightBook Book;
		Play(Book, 17.0, 32.0, Change);
		return Book.GetNights().Num() == 1 ? Book.GetNights()[0] : FAANightResult();
	}

	FString LinesOf(const FAANightResult& Night)
	{
		TArray<FString> Lines;
		for (const FText& Line : Night.Lines)
		{
			Lines.Add(Line.ToString());
		}
		return FString::Join(Lines, TEXT(" | "));
	}

	template <typename TBook>
	FString TextOf(const TBook& Book)
	{
		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Book.Save(*Object);
		FString Text;
		FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Text));
		return Text;
	}

	template <typename TBook>
	bool FromText(const FString& Text, TBook& Out, FString& OutError)
	{
		TSharedPtr<FJsonObject> Object;
		return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Object) && Object.IsValid() && TBook::Load(*Object, Out, OutError);
	}

	int32 CountSlots(const FAANightStrip& Strip, TFunctionRef<bool(float)> Which)
	{
		int32 Count = 0;
		for (const float Speed : Strip.Speed)
		{
			Count += Which(Speed) ? 1 : 0;
		}
		return Count;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightPerfectTest, "AboveAmbient.Night.Rules.PerfectNight", AATests::Flags)
	bool FAANightPerfectTest::RunTest(const FString& /*Parameters*/)
	{
		FAANightBook Book;
		auto Nothing = [](FAANightSample&) {};
		Play(Book, 16.5, 17.49, Nothing);
		TestTrue(TEXT("No night before 17:30"), Book.GetTonight() == nullptr);
		Play(Book, 17.49, 23.0, Nothing);
		if (TestNotNull(TEXT("A night is under way at 23:00"), Book.GetTonight()))
		{
			TestEqual(TEXT("It began on day 1"), Book.GetTonight()->Day, 1);
			TestFalse(TEXT("It is not over"), Book.GetTonight()->bOver);
			TestNearlyEqual(TEXT("Hours so far"), Book.GetTonight()->SoFarHours, 5.5, 1.0e-6);
			TestEqual(TEXT("Slots so far"), Book.GetTonight()->Strips[0].Speed.Num(), 110);
			TestEqual(TEXT("Frames so far"), Book.GetTonight()->Frames, 3);
		}
		TestEqual(TEXT("One night ends"), Play(Book, 23.0, 32.0, Nothing), 1);
		TestTrue(TEXT("None is under way after 07:30"), Book.GetTonight() == nullptr);
		if (!TestEqual(TEXT("Nights that are over"), Book.GetNights().Num(), 1))
		{
			return false;
		}
		const FAANightResult& Night = Book.GetNights()[0];
		TestTrue(TEXT("Over"), Night.bOver);
		TestTrue(TEXT("Passed"), Night.bPassed);
		TestNearlyEqual(TEXT("Iron"), Night.IronShare, 1.0, 1.0e-9);
		TestEqual(TEXT("Frames"), Night.Frames, 7);
		TestEqual(TEXT("Slowest"), Night.SlowestSpeed, 1.0);
		TestEqual(TEXT("Gaps"), Night.Gaps.Num(), 0);
		TestEqual(TEXT("Strips"), Night.Strips.Num(), 2);
		for (const FAANightStrip& Strip : Night.Strips)
		{
			TestEqual(TEXT("Slots, all at full speed"), CountSlots(Strip, [](float Speed) { return Speed == 1.0f; }), AANight::Slots);
		}
		TestEqual(TEXT("What the board says"), LinesOf(Night), TEXT("Iron all night, 7 frames, and no machine below 80 %."));

		// The next two nights are nights of their own.
		TestEqual(TEXT("Two more nights end"), Play(Book, 32.0, 80.0, Nothing), 2);
		TestEqual(TEXT("The last began on day 3"), Book.GetNights().Last().Day, 3);
		TestEqual(TEXT("Frames of the last night alone"), Book.GetNights().Last().Frames, 7);
		TestTrue(TEXT("Three of three passed"), Book.CountPassed() == 3 && Book.CountJudged() == 3);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightIronTest, "AboveAmbient.Night.Rules.IronShare", AATests::Flags)
	bool FAANightIronTest::RunTest(const FString& /*Parameters*/)
	{
		auto WithGap = [](double From, int32 Steps)
		{
			return PlayNight([From, Steps](FAANightSample& Sample)
			{
				if (IsIn(Sample, From, From + Steps * StepHours))
				{
					NoIron(Sample, EAANoIron::NoGoods, TEXT("charcoal"));
				}
			});
		};
		const FAANightResult Small = WithGap(At(22, 10), 280);  // 2 % of 14,000 steps
		TestTrue(TEXT("A gap of 2 % passes"), Small.bPassed);
		TestNearlyEqual(TEXT("98 %"), Small.IronShare, 0.98, 1.0e-6);
		TestEqual(TEXT("The board doesn't say it was all night"), LinesOf(Small), TEXT("Iron for 98 % of the night, 7 frames, and no machine below 80 %."));

		// Nor when it is only three minutes: the numbers beside the line say 99 %.
		const FAANightResult Least = WithGap(At(22, 10), 50);
		TestEqual(TEXT("The number on the board"), AANight::PercentText(Least.IronShare).ToString(), TEXT("99 %"));
		TestEqual(TEXT("And what it says"), LinesOf(Least), TEXT("Iron for 99 % of the night, 7 frames, and no machine below 80 %."));

		const FAANightResult Large = WithGap(At(22, 10), 560);
		TestFalse(TEXT("A gap of 4 % fails"), Large.bPassed);
		TestNearlyEqual(TEXT("96 %"), Large.IronShare, 0.96, 1.0e-6);
		TestEqual(TEXT("When and why"), LinesOf(Large), TEXT("No iron from 22:10 to 22:43: the bloomery had no charcoal."));

		TestTrue(TEXT("97 % to the step passes"), WithGap(At(1, 0), 420).bPassed);
		const FAANightResult Just = WithGap(At(1, 0), 421);
		TestFalse(TEXT("One step less fails"), Just.bPassed);
		TestEqual(TEXT("And doesn't read as 97 %"), AANight::PercentText(Just.IronShare).ToString(), TEXT("96 %"));

		// Several gaps: the longest is told, with what held it up the longest; the others are counted.
		const FAANightResult Many = PlayNight([](FAANightSample& Sample)
		{
			if (IsIn(Sample, At(19, 0), At(19, 30)))
			{
				NoIron(Sample, EAANoIron::SwitchedOff);
			}
			if (IsIn(Sample, At(22, 10), At(23, 40)))
			{
				NoIron(Sample, Sample.Hours < At(22, 40) ? EAANoIron::HeatingUp : EAANoIron::NoGoods, Sample.Hours < At(22, 40) ? NAME_None : FName(TEXT("crushed_hematite")));
			}
			if (IsIn(Sample, At(5, 0), At(5, 10)))
			{
				NoIron(Sample, EAANoIron::NoStore);
			}
		});
		TestEqual(TEXT("Three gaps"), Many.Gaps.Num(), 3);
		TestEqual(TEXT("Longest gap and the others"), LinesOf(Many), TEXT("No iron from 22:10 to 23:40: the bloomery had no crushed ore. 2 shorter gaps besides."));

		// A stop of a few seconds between two blooms costs its share, but isn't worth a word.
		const FAANightResult Flicker = PlayNight([](FAANightSample& Sample)
		{
			Sample.bIron = FMath::RoundToInt32(Sample.Hours * 1000.0) % 20 != 0;
			Sample.NoIron = EAANoIron::NotSaid;
		});
		TestFalse(TEXT("95 % fails"), Flicker.bPassed);
		TestEqual(TEXT("No gap worth a word"), Flicker.Gaps.Num(), 0);
		TestEqual(TEXT("Many short stops"), LinesOf(Flicker), TEXT("Iron for only 95 % of the night, with many short stops."));

		// The first evening: the bloomery stands at 18:15 only.
		const FAANightResult Late = PlayNight([](FAANightSample& Sample)
		{
			if (IsIn(Sample, 0.0, At(18, 15)))
			{
				NoIron(Sample, EAANoIron::NoBloomery);
				Sample.Machines.RemoveAt(0);
			}
		});
		TestEqual(TEXT("Before the bloomery"), LinesOf(Late), TEXT("No iron from 17:30 to 18:15: no bloomery was set up."));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightFramesTest, "AboveAmbient.Night.Rules.Frames", AATests::Flags)
	bool FAANightFramesTest::RunTest(const FString& /*Parameters*/)
	{
		auto WithFramesAt = [](std::initializer_list<double> Times)
		{
			const TArray<double> Done(Times);
			return PlayNight([&Done](FAANightSample& Sample)
			{
				Sample.Frames = 5.0;  // made on the days before
				for (const double Time : Done)
				{
					Sample.Frames += Sample.Hours > Time - StepHours * 0.5 ? 1.0 : 0.0;
				}
			});
		};
		TestEqual(TEXT("Two frames"), LinesOf(WithFramesAt({ At(20, 0), At(2, 0) })), TEXT("Two frames of three."));
		TestEqual(TEXT("One frame"), LinesOf(WithFramesAt({ At(20, 0) })), TEXT("One frame of three."));
		TestEqual(TEXT("None"), LinesOf(WithFramesAt({})), TEXT("Not one frame of three."));
		TestTrue(TEXT("Three frames pass"), WithFramesAt({ At(20, 0), At(2, 0), At(4, 0) }).bPassed);
		TestEqual(TEXT("A frame finished before 17:30 doesn't count"), WithFramesAt({ At(17, 29), At(20, 0), At(2, 0) }).Frames, 2);
		TestEqual(TEXT("One finished in the last step does, one after it doesn't"), WithFramesAt({ At(20, 0), At(2, 0), At(7, 30), At(7, 31) }).Frames, 3);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightSpeedTest, "AboveAmbient.Night.Rules.SlowMachines", AATests::Flags)
	bool FAANightSpeedTest::RunTest(const FString& /*Parameters*/)
	{
		auto PressAtTwo = [](double Speed, double Celsius)
		{
			return PlayNight([Speed, Celsius](FAANightSample& Sample)
			{
				if (IsIn(Sample, At(2, 0), At(2, 3)))
				{
					Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), Speed, Celsius);
				}
			});
		};
		const FAANightResult Slow = PressAtTwo(0.79, -8.2);
		TestFalse(TEXT("79 % for one slot fails"), Slow.bPassed);
		TestEqual(TEXT("Slowest"), Slow.SlowestSpeed, 0.79);
		TestEqual(TEXT("One slot shows it"), CountSlots(Slow.Strips[1], [](float Speed) { return Speed < 1.0f; }), 1);
		TestEqual(TEXT("The board: the middle of the slot"), LinesOf(Slow), FString(TEXT("Press: down to 79 % at 02:01, too cold at -8 \u00B0C.")));
		TestTrue(TEXT("80 % passes"), PressAtTwo(0.8, -8.0).bPassed);
		// What the board shows is what is judged: whole percent, as in the mockup.
		const FAANightResult Just = PressAtTwo(0.796, -8.0);
		TestTrue(TEXT("79.6 % is 80 % and passes"), Just.bPassed && Just.Strips[1].LowestSpeed == 0.8);
		const FAANightResult NotQuite = PressAtTwo(0.794, -8.0);
		TestTrue(TEXT("79.4 % is 79 % and doesn't"), !NotQuite.bPassed && LinesOf(NotQuite).Contains(TEXT("79 %")));

		// Stopped by the cold: when it stood still first, and since when it was slow. It loses 1.5625 % from slot to
		// slot: the 14th, from 00:39, is the first below 79.5 %, the 65th, from 03:12, the first with nothing at all.
		const FAANightResult Cold = PlayNight([](FAANightSample& Sample)
		{
			if (IsIn(Sample, At(0, 0), At(6, 0)))
			{
				// From full speed at midnight to nothing at 03:12, as the air goes from -5 to -20 degrees.
				const double Share = FMath::Clamp((Sample.Hours - At(0, 0)) / 3.2, 0.0, 1.0);
				Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), Share >= 1.0 - 1.0e-9 ? 0.0 : 1.0 - Share, -5.0 - 15.0 * Share);
			}
		});
		TestEqual(TEXT("Stopped by the cold"), LinesOf(Cold), FString(TEXT("Press: stood still at 03:13, too cold at -20 \u00B0C. Slow from 00:39.")));
		TestTrue(TEXT("By the cold"), Cold.Strips[1].bCold);
		TestEqual(TEXT("Slots at a standstill: from 03:12 to 06:00"), CountSlots(Cold.Strips[1], [](float Speed) { return Speed == 0.0f; }), 56);

		const FAANightResult Hot = PlayNight([](FAANightSample& Sample)
		{
			if (Sample.Hours > At(23, 15))
			{
				Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), Sample.Hours > At(0, 40) ? 0.0 : 0.6, Sample.Hours > At(0, 40) ? 90.4 : 80.0);
			}
		});
		TestEqual(TEXT("Stopped by the heat"), LinesOf(Hot), FString(TEXT("Press: stood still at 00:43, too hot at 90 \u00B0C. Slow from 23:15.")));
		TestFalse(TEXT("Not by the cold"), Hot.Strips[1].bCold);
		TestTrue(TEXT("The slots know that it was the heat"), Hot.Strips[1].Hot.Last());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightMeanTest, "AboveAmbient.Night.Rules.EachSlotByItsMean", AATests::Flags)
	bool FAANightMeanTest::RunTest(const FString& /*Parameters*/)
	{
		// The press from 02:00 on: What says how fast and at what temperature in each of the slot's 50 steps; a speed below 0 is no work.
		using FStep = TPair<double, double>;
		auto WithSlot = [](TFunctionRef<FStep(int32)> What)
		{
			return PlayNight([&What](FAANightSample& Sample)
			{
				if (IsIn(Sample, At(2, 0), At(2, 3)))
				{
					const FStep Step = What(FMath::RoundToInt32((Sample.Hours - At(2, 0)) / StepHours) - 1);
					Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), FMath::Max(0.0, Step.Key), Step.Value);
					Sample.Machines[1].bHasWork = Step.Key >= 0.0;
				}
			});
		};
		constexpr int32 SlotAtTwo = 170;  // 8 and a half hours into the night
		auto ValueAtTwo = [](const FAANightResult& Night) { return Night.Strips.Num() == 2 ? FMath::RoundToInt32(Night.Strips[1].Speed[SlotAtTwo] * 100.0f) : -100; };

		FAANightResult Night = WithSlot([](int32 Step) { return FStep(Step == 20 ? 0.0 : 1.0, 0.0); });
		TestTrue(TEXT("One step at a standstill fails nothing"), Night.bPassed);
		TestEqual(TEXT("It is one step of fifty"), ValueAtTwo(Night), 98);
		TestEqual(TEXT("and the lowest value of the night"), Night.SlowestSpeed, 0.98);
		TestNearlyEqual(TEXT("in the middle of its slot"), Night.Strips[1].LowestHours, 2.025, 1.0e-6);

		Night = WithSlot([](int32 Step) { return FStep(Step < 10 ? 0.0 : 1.0, 0.0); });
		TestTrue(TEXT("Ten steps of fifty: 80 % just passes"), Night.bPassed && ValueAtTwo(Night) == 80);
		Night = WithSlot([](int32 Step) { return FStep(Step < 11 ? 0.0 : 1.0, 0.0); });
		TestTrue(TEXT("Eleven don't"), !Night.bPassed && ValueAtTwo(Night) == 78);

		// It worked in a part of the slot only: that part counts.
		Night = WithSlot([](int32 Step) { return FStep(Step >= 30 && Step < 35 ? 0.5 : -1.0, -12.5); });
		TestTrue(TEXT("Half speed for five steps, else nothing to do: half speed"), !Night.bPassed && ValueAtTwo(Night) == 50);
		Night = WithSlot([](int32) { return FStep(-1.0, -12.5); });
		TestTrue(TEXT("Nothing to do in the whole slot: no value"), Night.bPassed && ValueAtTwo(Night) == -100);

		// The temperature is that at which it was slowed, the cause what cost it more.
		Night = WithSlot([](int32 Step) { return FStep(Step < 25 ? 0.4 : Step < 45 ? 0.2 : -1.0, Step < 25 ? -14.0 : Step < 45 ? -17.0 : 500.0); });
		TestEqual(TEXT("Its mean"), ValueAtTwo(Night), 31);  // 25 x 40 % and 20 x 20 % over 45 steps
		TestNearlyEqual(TEXT("What it felt, by what each step lost: 60 % and 80 %"), Night.Strips[1].LowestCelsius, (25.0 * 0.6 * -14.0 + 20.0 * 0.8 * -17.0) / (25.0 * 0.6 + 20.0 * 0.8), 1.0e-6);
		Night = WithSlot([](int32 Step) { return FStep(Step < 25 ? 1.0 : 0.2, Step < 25 ? 30.0 : -17.0); });
		TestTrue(TEXT("The door opens in the middle of the slot: too cold at -17, not at the mean of 30 and -17"), ValueAtTwo(Night) == 60 && FMath::IsNearlyEqual(Night.Strips[1].LowestCelsius, -17.0, 1.0e-6));
		Night = WithSlot([](int32 Step) { return FStep(Step < 30 ? 0.7 : 0.3, Step < 30 ? -9.5 : 84.0); });
		TestTrue(TEXT("The heat cost it 14 of 50 steps, the cold 9"), Night.Strips[1].Hot[SlotAtTwo] && !Night.Strips[1].bCold && FMath::IsNearlyEqual(Night.Strips[1].LowestCelsius, 84.0, 1.0e-6));
		Night = WithSlot([](int32 Step) { return FStep(Step < 30 ? 0.3 : 0.7, Step < 30 ? -15.5 : 76.0); });
		TestTrue(TEXT("The cold 21, the heat 6"), !Night.Strips[1].Hot[SlotAtTwo] && Night.Strips[1].bCold && FMath::IsNearlyEqual(Night.Strips[1].LowestCelsius, -15.5, 1.0e-6));

		// A slot counts when it is over, also the last one, and also for a machine that was taken down in it.
		{
			FAANightBook Book;
			auto Still = [](FAANightSample& Sample) { Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), Sample.Hours > 26.0001 ? 0.0 : 1.0, -20.0); };
			Play(Book, 17.0, 26.049, Still);
			TestTrue(TEXT("One step before the end of the slot"), Book.GetTonight()->SlowestSpeed == 1.0 && !Book.GetTonight()->IsLost() && Book.GetTonight()->Strips[1].Speed.Num() == SlotAtTwo);
			Play(Book, 26.049, 26.05, Still);
			TestTrue(TEXT("At its end"), Book.GetTonight()->SlowestSpeed == 0.0 && Book.GetTonight()->IsLost() && Book.GetTonight()->Strips[1].Speed.Num() == SlotAtTwo + 1);
		}
		const FAANightResult Late = PlayNight([](FAANightSample& Sample)
		{
			if (Sample.Hours > At(7, 27) + StepHours * 0.5)
			{
				Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), 0.7, -9.4);
			}
		});
		TestEqual(TEXT("The last slot counts"), LinesOf(Late), FString(TEXT("Press: down to 70 % at 07:28, too cold at -9 \u00B0C.")));
		const FAANightResult Gone = PlayNight([](FAANightSample& Sample)
		{
			if (Sample.Hours > At(2, 1))
			{
				Sample.Machines.RemoveAt(1);
			}
			else if (Sample.Hours > At(2, 0) + StepHours * 0.5)
			{
				Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), 0.6, -11.0);
			}
		});
		TestEqual(TEXT("Taken down after a minute of the slot"), LinesOf(Gone), FString(TEXT("Press: down to 60 % at 02:01, too cold at -11 \u00B0C.")));
		TestEqual(TEXT("Its strip ends with that slot"), Gone.Strips[1].Speed.Num(), SlotAtTwo + 1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightLostTest, "AboveAmbient.Night.Rules.SaysWhenItCantBePassedAnyMore", AATests::Flags)
	bool FAANightLostTest::RunTest(const FString& /*Parameters*/)
	{
		/** Plays and notes when the book says that the night is lost, and in which words. */
		struct FSaid
		{
			TArray<double> Hours;
			TArray<FString> Words;
		};
		auto PlayOn = [](FAANightBook& Book, double From, double To, TFunctionRef<void(FAANightSample&)> Change)
		{
			FSaid Said;
			const int32 Steps = FMath::RoundToInt32((To - From) / StepHours);
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				FAANightSample Sample = GoodSample(From + Step * StepHours);
				Change(Sample);
				if (Book.Step(Sample) == FAANightBook::EEvent::Lost)
				{
					Said.Hours.Add(Sample.Hours);
					Said.Words.Add(AANight::LostText(*Book.GetTonight()).ToString());
				}
			}
			return Said;
		};
		{
			// Two evenings with a press that is too cold from 23:04 on, step by step colder.
			auto Cold = [](FAANightSample& Sample)
			{
				const double Since = FMath::Fmod(Sample.Hours, 24.0) - 23.0 - 4.0 / 60.0;
				if (Since > 0.0)
				{
					Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), FMath::Max(0.0, 0.35 - Since * 0.1), -14.75 - Since * 1.5);
				}
			};
			FAANightBook Book;
			const FSaid Said = PlayOn(Book, 17.0, 60.0, Cold);
			if (TestEqual(TEXT("Once a night"), Said.Hours.Num(), 2))
			{
				TestNearlyEqual(TEXT("At the end of the slot"), Said.Hours[0], 23.1, 1.0e-6);
				TestNearlyEqual(TEXT("The next night too"), Said.Hours[1], 47.1, 1.0e-6);
				// The first of the slot's three minutes was at full speed: (16 x 100 % + 34 x 34.8 %) / 50.
				TestEqual(TEXT("Which demand, why, when, and that the night goes on"), Said.Words[0],
					FString(TEXT("Press: down to 56 % at 23:04, too cold at -15 \u00B0C. That is below 80 %: tonight's test can't be passed any more. The night goes on until 07:30.")));
			}
			TestTrue(TEXT("It went on"), Book.GetNights().Num() == 2 && !Book.GetNights()[0].bPassed && Book.GetNights()[0].SoFarHours > 13.999);

			// Saved before and after it, in the middle of a slot: said once in all.
			for (const double SaveAt : { 23.09, 23.12 })
			{
				FAANightBook Before;
				FAANightBook After;
				FString Error;
				const FSaid First = PlayOn(Before, 17.0, SaveAt, Cold);
				TestTrue(TEXT("Loads"), FromText(TextOf(Before), After, Error));
				const FSaid Second = PlayOn(After, SaveAt, 32.0, Cold);
				TestEqual(TEXT("Once, whenever it was saved"), First.Hours.Num() + Second.Hours.Num(), 1);
				TestEqual(TEXT("With the same words"), (First.Words.Num() > 0 ? First : Second).Words[0], Said.Words.Num() > 0 ? Said.Words[0] : FString());
			}
		}
		{
			// Iron: 3 % of the night are 25 minutes and 12 seconds. They are over in the slot that ends at 17:57.
			FAANightBook Book;
			auto Late = [](FAANightSample& Sample)
			{
				if (Sample.Hours <= 18.3)
				{
					NoIron(Sample, EAANoIron::HeatingUp);
				}
			};
			TArray<FText> Wrong;
			PlayOn(Book, 17.0, 17.9, Late);
			TestTrue(TEXT("At 17:54 it can still be passed"), !Book.GetTonight()->IsLost() && AANight::WhatWentWrong(*Book.GetTonight()).Num() == 0);
			const FSaid Said = PlayOn(Book, 17.9, 32.0, Late);
			if (TestEqual(TEXT("Once"), Said.Hours.Num(), 1))
			{
				TestNearlyEqual(TEXT("At 17:57"), Said.Hours[0], 17.95, 1.0e-6);
				TestEqual(TEXT("In words"), Said.Words[0], TEXT("No iron from 17:30 to 17:57: the bloomery was heating up. That is more than 3 % of the night: tonight's test can't be passed any more. The night goes on until 07:30."));
			}
		}
		{
			// 420 of 14,000 steps are just allowed.
			FAANightBook Book;
			const FSaid Said = PlayOn(Book, 17.0, 32.0, [](FAANightSample& Sample)
			{
				if (IsIn(Sample, At(17, 30), At(17, 30) + 420 * StepHours))
				{
					NoIron(Sample, EAANoIron::HeatingUp);
				}
			});
			TestTrue(TEXT("Not a word about a night that passes"), Said.Hours.Num() == 0 && Book.GetNights()[0].bPassed);
		}
		{
			// Both, and what the board shows of a night under way: the first thing first.
			FAANightBook Book;
			PlayOn(Book, 17.0, 22.0, [](FAANightSample& Sample)
			{
				if (IsIn(Sample, At(19, 0), At(19, 30)))
				{
					NoIron(Sample, EAANoIron::NoGoods, TEXT("charcoal"));
				}
				if (IsIn(Sample, At(18, 0), At(18, 30)))
				{
					Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), 0.5, -12.5);
				}
			});
			const TArray<FText> Wrong = AANight::WhatWentWrong(*Book.GetTonight());
			TestTrue(TEXT("Two lines"), Wrong.Num() == 2 && Wrong[0].ToString().StartsWith(TEXT("Press: down to 50 % at 18:01")) && Wrong[1].ToString() == TEXT("No iron from 19:00 to 19:30: the bloomery had no charcoal."));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightIdleTest, "AboveAmbient.Night.Rules.NothingToDo", AATests::Flags)
	bool FAANightIdleTest::RunTest(const FString& /*Parameters*/)
	{
		// A machine without work isn't judged, however cold it is.
		const FAANightResult Idling = PlayNight([](FAANightSample& Sample)
		{
			Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), 0.0, -20.0);
			Idle(Sample.Machines[1]);
		});
		TestTrue(TEXT("Idle all night passes"), Idling.bPassed);
		TestFalse(TEXT("It never worked"), Idling.Strips[1].bWorked);
		TestEqual(TEXT("All gaps"), CountSlots(Idling.Strips[1], [](float Speed) { return Speed < 0.0f; }), AANight::Slots);
		TestTrue(TEXT("The slowest is the other"), Idling.FindSlowest() == &Idling.Strips[0]);

		// Nothing at all: a night that the player only watched.
		const FAANightResult Empty = PlayNight([](FAANightSample& Sample)
		{
			Sample.Machines.Reset();
			Sample.Frames = 0.0;
			NoIron(Sample, EAANoIron::NoBloomery);
		});
		TestFalse(TEXT("Nothing there fails"), Empty.bPassed);
		TestEqual(TEXT("The board"), LinesOf(Empty), TEXT("No iron all night: no bloomery was set up. | Not one frame of three."));
		TestEqual(TEXT("No strips"), Empty.Strips.Num(), 0);
		TestTrue(TEXT("No slowest"), Empty.FindSlowest() == nullptr);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightOrderOfLinesTest, "AboveAmbient.Night.Rules.FirstThingFirst", AATests::Flags)
	bool FAANightOrderOfLinesTest::RunTest(const FString& /*Parameters*/)
	{
		const FAANightResult Night = PlayNight([](FAANightSample& Sample)
		{
			const double Hours = Sample.Hours;
			Sample.Frames = Hours > At(20, 0) ? 2.0 : 0.0;
			if (IsIn(Sample, At(22, 10), At(23, 40)))
			{
				NoIron(Sample, EAANoIron::NoGoods, TEXT("charcoal"));
			}
			Sample.Machines.Add(MadeUpMachine(3, TEXT("Crusher"), Hours > At(20, 30) && Hours < At(20, 45) ? 0.5 : 1.0, Hours > At(20, 30) && Hours < At(20, 45) ? 80.0 : 40.0));
			Sample.Machines.Add(MadeUpMachine(4, TEXT("Press 2"), Hours > At(1, 50) ? 0.62 : 1.0, Hours > At(1, 50) ? -10.7 : 0.0));
			Sample.Machines.Add(MadeUpMachine(5, TEXT("Assembler"), Hours > At(5, 0) ? 0.7 : 1.0, Hours > At(5, 0) ? -9.4 : 0.0));
			Sample.Machines.Add(MadeUpMachine(6, TEXT("Crusher 2"), Hours > At(5, 30) ? 0.7 : 1.0, Hours > At(5, 30) ? -9.5 : 0.0));
		});
		// 01:50 lies in the slot that began at 01:48: its mean is 87 %, and the next one's is the first below 80 %.
		const FString Expected = FString(TEXT("Crusher: down to 50 % at 20:31, too hot at 80 \u00B0C."))
			+ TEXT(" | No iron from 22:10 to 23:40: the bloomery had no charcoal.")
			+ TEXT(" | Press 2: down to 62 % at 01:52, too cold at -11 \u00B0C.")
			+ TEXT(" | Assembler: down to 70 % at 05:01, too cold at -9 \u00B0C.")
			+ TEXT(" | One more machine fell below 80 %.")
			+ TEXT(" | Two frames of three.");
		TestEqual(TEXT("The first thing first, frames last"), LinesOf(Night), Expected);
		TestTrue(TEXT("The slowest"), Night.FindSlowest() != nullptr && Night.FindSlowest()->PieceId == 3);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightPlacedTest, "AboveAmbient.Night.Rules.PlacedAndRemoved", AATests::Flags)
	bool FAANightPlacedTest::RunTest(const FString& /*Parameters*/)
	{
		const FAANightResult Night = PlayNight([](FAANightSample& Sample)
		{
			if (IsIn(Sample, At(20, 0), At(8, 0)))
			{
				Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), 0.5, -12.5);
			}
			if (IsIn(Sample, At(21, 0), At(8, 0)))
			{
				Sample.Machines.RemoveAt(1);
			}
			if (IsIn(Sample, At(2, 0), At(8, 0)))
			{
				Sample.Machines.Add(MadeUpMachine(7, TEXT("Press")));
			}
		});
		if (!TestEqual(TEXT("Strips: the bloomery, the press that went, the one that came"), Night.Strips.Num(), 3))
		{
			return false;
		}
		TestFalse(TEXT("What happened counts, though the machine is gone"), Night.bPassed);
		const FAANightStrip& Gone = Night.Strips[1];
		TestNearlyEqual(TEXT("Gone at 21:00"), Gone.GoneHours, 21.0, 0.0021);
		TestEqual(TEXT("Its strip ends there"), Gone.Speed.Num(), 70);
		const FAANightStrip& Came = Night.Strips[2];
		TestEqual(TEXT("The new one begins at 02:00"), Came.FirstSlot, 170);
		TestEqual(TEXT("With gaps before"), CountSlots(Came, [](float Speed) { return Speed < 0.0f; }), 170);
		TestFalse(TEXT("It was never slow"), Came.bWasSlow);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightClockTest, "AboveAmbient.Night.Rules.OddClocks", AATests::Flags)
	bool FAANightClockTest::RunTest(const FString& /*Parameters*/)
	{
		auto Nothing = [](FAANightSample&) {};
		{
			FAANightBook Book;
			TestEqual(TEXT("A game that begins at 22:00 has no test that night"), Play(Book, 22.0, 41.0, Nothing), 0);
			TestTrue(TEXT("None under way at 17:00 on day 2"), Book.GetTonight() == nullptr);
			TestEqual(TEXT("The next one counts"), Play(Book, 41.0, 56.0, Nothing), 1);
			TestEqual(TEXT("It is that of day 2"), Book.GetNights()[0].Day, 2);
		}
		{
			// The clock stands: steps of the sim add nothing.
			FAANightBook Book;
			Play(Book, 17.0, 20.0, Nothing);
			FAANightSample Still = GoodSample(20.0);
			NoIron(Still, EAANoIron::NoBloomery);
			for (int32 Step = 0; Step < 100; ++Step)
			{
				Book.Step(Still);
			}
			TestNearlyEqual(TEXT("Still all iron"), Book.GetTonight()->IronShare, 1.0, 1.0e-6);
		}
		{
			// Set back in the middle of the night: that night can't be judged any more, and another evening begins one of its own.
			FAANightBook Book;
			Play(Book, 17.0, 20.0, Nothing);
			TestEqual(TEXT("Set back to 12:00, then a whole night"), Play(Book, 12.0, 32.0, Nothing), 1);
			TestTrue(TEXT("Passed"), Book.GetNights()[0].bPassed);
		}
		{
			// Set forward over the morning: the night ends, and what nobody saw doesn't count as iron.
			FAANightBook Book;
			Play(Book, 17.0, 20.0, Nothing);
			TestEqual(TEXT("Set forward to 09:00"), Play(Book, 33.0, 33.1, Nothing), 1);
			TestFalse(TEXT("Not passed"), Book.GetNights()[0].bPassed);
			TestTrue(TEXT("The iron that was seen: 2.5 hours and a slot of 14"), FMath::IsNearlyEqual(Book.GetNights()[0].IronShare, 2.55 / 14.0, 1.0e-3));
			TestTrue(TEXT("By day nothing is under way"), Book.GetTonight() == nullptr);
		}
		{
			// Nonsense is ignored.
			FAANightBook Book;
			TestTrue(TEXT("Not a number"), Book.Step(GoodSample(std::numeric_limits<double>::quiet_NaN())) == FAANightBook::EEvent::None);
			TestTrue(TEXT("Below zero"), Book.Step(GoodSample(-5.0)) == FAANightBook::EEvent::None);
		}
		{
			// A workshop with 60 machines, and a year of nights: the book stays small.
			FAANightBook Book;
			FAANightSample Sample = GoodSample(0.0);
			for (int32 Machine = 3; Machine <= 60; ++Machine)
			{
				Sample.Machines.Add(MadeUpMachine(Machine, TEXT("Press")));
			}
			// The first two nights pass, the other 48 go without iron.
			for (int32 Slot = 0; Slot < 50 * 480; ++Slot)
			{
				Sample.Hours = 17.0 + Slot * AANight::SlotHours;
				Sample.Frames = Slot / 50;
				Sample.bIron = Slot < 2 * 480;
				Book.Step(Sample);
			}
			if (!TestEqual(TEXT("The last 40 nights are kept"), Book.GetNights().Num(), 40))
			{
				return false;
			}
			TestEqual(TEXT("The oldest of them without strips"), Book.GetNights()[0].Strips.Num(), 0);
			TestEqual(TEXT("The last one with all"), Book.GetNights().Last().Strips.Num(), 60);
			TestEqual(TEXT("It is that of day 50"), Book.GetNights().Last().Day, 50);
			TestTrue(TEXT("The save stays below 1 MB"), TextOf(Book).Len() < 1000000);
			TestTrue(TEXT("Those that left the list still count"), Book.CountJudged() == 50 && Book.CountPassed() == 2);
			FAANightBook Loaded;
			FString Error;
			TestTrue(TEXT("Also after a load"), FromText(TextOf(Book), Loaded, Error) && Loaded.CountJudged() == 50 && Loaded.CountPassed() == 2);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightSavedTest, "AboveAmbient.Night.Rules.SavedInTheMiddle", AATests::Flags)
	bool FAANightSavedTest::RunTest(const FString& /*Parameters*/)
	{
		// A bad night, so that the save holds gaps, slow machines and one that is gone.
		auto Bad = [](FAANightSample& Sample)
		{
			const double Hours = FMath::Fmod(Sample.Hours, 24.0);
			if (Hours > 22.5005 || Hours < 0.4005)
			{
				NoIron(Sample, EAANoIron::NoGoods, TEXT("charcoal"));
				Sample.Bloomery = TEXT("Bloomery 2");
			}
			Sample.Machines.Add(MadeUpMachine(3, TEXT("Crusher"), FMath::Clamp(1.0 - (Sample.Hours - 20.0) / 12.7, 0.0, 1.0), 70.0 + Sample.Hours / 3.0));
			if (Sample.Hours > 22.2 && Sample.Hours < 30.0)
			{
				Sample.Machines.RemoveAt(1);
			}
		};
		// 23.02: in the middle of a slot, whose sums must go with it.
		FAANightBook Whole;
		Play(Whole, 16.5, 23.02, Bad);
		const FString Saved = TextOf(Whole);
		FAANightBook Loaded;
		FString Error;
		if (!TestTrue(TEXT("Loads"), FromText(Saved, Loaded, Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("Saved again it is the same text"), TextOf(Loaded), Saved);
		Play(Whole, 23.02, 56.0, Bad);
		Play(Loaded, 23.02, 56.0, Bad);
		TestEqual(TEXT("Two nights on, the board is the same to the last digit"), TextOf(Loaded), TextOf(Whole));
		TestEqual(TEXT("What went wrong"), LinesOf(Loaded.GetNights()[0]), LinesOf(Whole.GetNights()[0]));
		TestTrue(TEXT("With the bloomery's name"), LinesOf(Loaded.GetNights()[0]).Contains(TEXT("No iron from 22:30 to 00:24: Bloomery 2 had no charcoal.")));
		TestTrue(TEXT("Loaded nights are over"), Loaded.GetNights()[0].bOver);

		// Damaged saves are refused: every part missing, and nonsense in every part.
		TSharedPtr<FJsonObject> Object;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Saved), Object);
		const TSharedPtr<FJsonObject> Tonight = Object->GetObjectField(TEXT("tonight"));
		int32 Refused = 0;
		int32 Tried = 0;
		for (const TSharedPtr<FJsonObject>& Part : { Object, Tonight, Tonight->GetArrayField(TEXT("strips"))[0]->AsObject(), Tonight->GetArrayField(TEXT("gaps"))[0]->AsObject() })
		{
			TArray<FString> Fields;
			for (const auto& Entry : Part->Values)
			{
				Fields.Add(FString(Entry.Key));
			}
			for (const FString& Field : Fields)
			{
				const TSharedPtr<FJsonValue> Before = Part->TryGetField(Field);
				FAANightBook NotUsed;
				Part->SetField(Field, MakeShared<FJsonValueString>(TEXT("nonsense")));
				++Tried;
				const bool bRefused = !FAANightBook::Load(*Object, NotUsed, Error);
				Refused += bRefused ? 1 : 0;
				// Any text will do for a name.
				TestTrue(FString::Printf(TEXT("Nonsense in %s"), *Field), bRefused || Field == TEXT("name"));
				Part->SetField(Field, Before);
			}
		}
		AddInfo(FString::Printf(TEXT("Refused %d of %d saves with nonsense in one part; the save has %d characters"), Refused, Tried, Saved.Len()));
		FAANightBook NotUsed;
		TestTrue(TEXT("Put back together it loads"), FAANightBook::Load(*Object, NotUsed, Error));

		// Sums that no slot can have.
		const TSharedPtr<FJsonObject> Bloomery = Tonight->GetArrayField(TEXT("strips"))[0]->AsObject();
		TestTrue(TEXT("The slot under way is in the save"), Bloomery->HasTypedField<EJson::Array>(TEXT("now")) && Bloomery->GetArrayField(TEXT("now")).Num() == 5);
		for (const TArray<double>& Sums : TArray<TArray<double>>{ {}, { 0.02 }, { 0.02, 0.01, 0.0, 0.4 }, { 0.2, 0.0, 0.0, 0.0, 0.0 }, { -0.02, 0.0, 0.0, 0.0, 0.0 }, { 0.02, 0.03, 0.0, 0.0, 0.0 },
			{ 0.02, 0.0, 0.03, 0.0, 0.0 }, { 0.02, 0.015, 0.015, 0.0, 0.0 }, { 0.02, 0.0, 0.0, 5.0, 0.0 }, { 0.02, 0.0, 0.0, 0.0, 5.0 }, { 0.02, 0.0, 0.0, 0.0, 0.0, 0.0 } })
		{
			TArray<TSharedPtr<FJsonValue>> Values;
			for (const double Sum : Sums)
			{
				Values.Add(MakeShared<FJsonValueNumber>(Sum));
			}
			const TSharedPtr<FJsonValue> Before = Bloomery->TryGetField(TEXT("now"));
			Bloomery->SetArrayField(TEXT("now"), Values);
			TestFalse(FString::Printf(TEXT("%d sums that make no sense"), Sums.Num()), FAANightBook::Load(*Object, NotUsed, Error));
			Bloomery->SetField(TEXT("now"), Before);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightOldSaveTest, "AboveAmbient.Night.Rules.ASaveFromBeforeTheMeans", AATests::Flags)
	bool FAANightOldSaveTest::RunTest(const FString& /*Parameters*/)
	{
		// The game that three players had: no sums, no slot, no "lost", and the slot under way already in the strip with its lowest step.
		auto Warm = [](FAANightSample&) {};
		FAANightBook Book;
		Play(Book, 17.0, 23.02, Warm);
		TSharedPtr<FJsonObject> Object;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TextOf(Book)), Object);
		const TSharedPtr<FJsonObject> Tonight = Object->GetObjectField(TEXT("tonight"));
		Tonight->RemoveField(TEXT("slot"));
		Tonight->RemoveField(TEXT("lost"));
		for (const TSharedPtr<FJsonValue>& Strip : Tonight->GetArrayField(TEXT("strips")))
		{
			TestTrue(TEXT("There was something to take away"), Strip->AsObject()->HasField(TEXT("now")));
			Strip->AsObject()->RemoveField(TEXT("now"));
			TArray<TSharedPtr<FJsonValue>> Runs = Strip->AsObject()->GetArrayField(TEXT("speed"));
			Runs.Append({ MakeShared<FJsonValueNumber>(90.0), MakeShared<FJsonValueNumber>(1.0) });  // 90 % in one slot
			Strip->AsObject()->SetArrayField(TEXT("speed"), Runs);
		}
		FAANightBook Old;
		FString Error;
		if (!TestTrue(TEXT("It loads"), FAANightBook::Load(*Object, Old, Error)))
		{
			AddError(Error);
			return false;
		}
		constexpr int32 SlotThen = 110;  // from 23:00 to 23:03
		TestEqual(TEXT("With the slot under way"), Old.GetTonight()->Strips[0].Speed.Num(), SlotThen + 1);
		Play(Old, 23.02, 23.04, Warm);
		TestEqual(TEXT("It isn't written down twice"), Old.GetTonight()->Strips[0].Speed.Num(), SlotThen + 1);
		Play(Old, 23.04, 32.0, Warm);
		if (TestEqual(TEXT("The night ends"), Old.GetNights().Num(), 1))
		{
			const FAANightResult& Night = Old.GetNights()[0];
			TestTrue(TEXT("Passed"), Night.bPassed);
			TestTrue(TEXT("Every slot once, that one by the part that was seen"), Night.Strips[0].Speed.Num() == AANight::Slots && Night.Strips[0].Speed[SlotThen] == 1.0f && Night.Strips[1].Speed.Num() == AANight::Slots);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightLookTest, "AboveAmbient.Night.Rules.LookingAtMachines", AATests::Flags)
	bool FAANightLookTest::RunTest(const FString& /*Parameters*/)
	{
		FAAMachineView Press;
		Press.PieceId = 4;
		Press.Type = EAAPieceType::Press;
		Press.Work = EAAWork::Working;
		Press.bHasWork = true;
		Press.bHasLimits = true;
		Press.Speed = 0.6;
		Press.FeltCelsius = -11.0;
		Press.SlowColdCelsius = -5.0;
		Press.SlowHotCelsius = 70.0;
		FAANightMachineSample Seen = AANight::LookAt(Press);
		TestTrue(TEXT("A press at work is judged"), Seen.bHasWork && Seen.Speed == 0.6 && Seen.bCold && Seen.PieceId == 4);
		Press.FeltCelsius = 76.0;
		TestFalse(TEXT("Slow by heat"), AANight::LookAt(Press).bCold);
		Press.Work = EAAWork::TooCold;
		Press.FeltCelsius = -16.0;
		Seen = AANight::LookAt(Press);
		TestTrue(TEXT("Stopped by the cold with work: speed nothing"), Seen.bHasWork && Seen.Speed == 0.0 && Seen.bCold);
		Press.bHasWork = false;
		TestFalse(TEXT("Stopped with nothing to do: not judged"), AANight::LookAt(Press).bHasWork);
		Press.bHasWork = true;
		for (const EAAWork Work : { EAAWork::WaitingForGoods, EAAWork::NoFuel, EAAWork::NoStore, EAAWork::NoRecipe, EAAWork::Off })
		{
			Press.Work = Work;
			TestFalse(TEXT("Waiting for something else than warmth: not judged"), AANight::LookAt(Press).bHasWork);
		}
		Press.Work = EAAWork::Working;
		Press.bOn = false;
		TestFalse(TEXT("Switched off: not judged"), AANight::LookAt(Press).bHasWork);

		FAAMachineView Bloomery;
		Bloomery.Type = EAAPieceType::Bloomery;
		Bloomery.Work = EAAWork::HeatingUp;
		Bloomery.bHasWork = true;
		Bloomery.Speed = 0.1;
		TestTrue(TEXT("A fire never counts as slow"), AANight::LookAt(Bloomery).bHasWork && AANight::LookAt(Bloomery).Speed == 1.0);
		FAAMachineView Stove;
		Stove.Type = EAAPieceType::Stove;
		Stove.Work = EAAWork::Working;
		TestTrue(TEXT("A stove that burns is at work"), AANight::LookAt(Stove).bHasWork);
		Stove.Work = EAAWork::NoFuel;
		TestFalse(TEXT("One that is out isn't"), AANight::LookAt(Stove).bHasWork);

		// Why there is no iron, for every state a bloomery can be in.
		FName Missing;
		TestTrue(TEXT("Heating up"), AANight::WhyNoIron(Bloomery, Missing) == EAANoIron::HeatingUp);
		Bloomery.Work = EAAWork::NoFuel;
		TestTrue(TEXT("No fuel"), AANight::WhyNoIron(Bloomery, Missing) == EAANoIron::NoGoods && Missing == TEXT("charcoal"));
		Bloomery.Work = EAAWork::WaitingForGoods;
		Bloomery.Missing = { { TEXT("crushed_hematite"), 8.0 }, { TEXT("charcoal"), 4.0 } };
		TestTrue(TEXT("No crushed ore"), AANight::WhyNoIron(Bloomery, Missing) == EAANoIron::NoGoods && Missing == TEXT("crushed_hematite"));
		Bloomery.Work = EAAWork::Off;
		TestTrue(TEXT("Off"), AANight::WhyNoIron(Bloomery, Missing) == EAANoIron::SwitchedOff && Missing.IsNone());
		Bloomery.Work = EAAWork::NoStore;
		TestTrue(TEXT("No store"), AANight::WhyNoIron(Bloomery, Missing) == EAANoIron::NoStore);
		Bloomery.Work = EAAWork::NoRecipe;
		TestTrue(TEXT("Nothing chosen"), AANight::WhyNoIron(Bloomery, Missing) == EAANoIron::NothingToMake);
		return true;
	}

	// ---------------------------------------------------------------------------------------------
	// Orders
	// ---------------------------------------------------------------------------------------------

	/** A survey, a workshop and its stores as three numbers each. */
	struct FMadeUpTrade
	{
		FAAOrderBook Orders;
		double Hours = 16.5;
		double Blooms = 0.0;
		double FramesMade = 0.0;
		double FramesInStores = 0.0;
		bool bStoresLocked = false;
		TArray<FString> Said;
		TArray<FString> Besides;
		FAAGoods Got;
		TMap<EAAPieceType, int32> Crates;

		void Step()
		{
			Hours += StepHours;
			FAAOrderNews News;
			if (Orders.Step(Hours,
				[this](FName Item) { return Item == TEXT("frame") ? FramesMade : Item == TEXT("iron_bloom") ? Blooms : 0.0; },
				[this](FName Item) { return Item == TEXT("frame") ? FramesInStores : 0.0; },
				[this](const FAAGoods& Goods)
				{
					if (bStoresLocked || Goods.Count(TEXT("frame")) > FramesInStores)
					{
						return false;
					}
					FramesInStores -= Goods.Count(TEXT("frame"));
					return true;
				}, News))
			{
				Said.Add(News.Text.ToString());
				if (!News.Besides.IsEmpty())
				{
					Besides.Add(News.Besides.ToString());
				}
				Got.Add(News.Goods);
				for (const TPair<EAAPieceType, int32>& Crate : News.Crates)
				{
					Crates.FindOrAdd(Crate.Key) += Crate.Value;
				}
			}
		}
		void MakeFrames(double Count)
		{
			FramesMade += Count;
			FramesInStores += Count;
		}
		FString Standing() const { return Orders.GetOrder() ? Orders.GetOrder()->Id.ToString() : TEXT("none"); }
		double Have() const { return Orders.GetOrder() ? Orders.GetOrder()->Have.Count(TEXT("frame")) : -1.0; }
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAOrdersTest, "AboveAmbient.Night.Orders.OneAfterTheOther", AATests::Flags)
	bool FAAOrdersTest::RunTest(const FString& /*Parameters*/)
	{
		FMadeUpTrade Trade;
		TestTrue(TEXT("Nothing stands before the first step"), Trade.Orders.GetOrder() == nullptr && !Trade.Orders.IsDone());
		Trade.MakeFrames(4.0);  // long before anybody asked
		Trade.Step();
		TestEqual(TEXT("The first order"), Trade.Standing(), TEXT("iron"));
		TestEqual(TEXT("What the survey says"), Trade.Said.Last(), TEXT("Make iron. You have one of each machine, ready to place (B). Ore, charcoal and timber are in the store."));
		TestEqual(TEXT("What stays on the board"), Trade.Orders.GetOrder()->Text.ToString(), TEXT("The survey asks for a first bloom of iron. It stays here."));
		if (TestEqual(TEXT("And at once what the night asks for"), Trade.Besides.Num(), 1))
		{
			TestEqual(TEXT("in one breath"), Trade.Besides[0],
				TEXT("Tonight from 17:30 to 07:30 the survey tests the workshop: iron without a break, 3 frames, no working machine below 80 % speed. The notice board in the hut, on the right as you come in, keeps count."));
		}
		Trade.Step();
		TestEqual(TEXT("Said once"), Trade.Said.Num(), 1);
		for (const double Hours : { 17.5, 23.0, 26.0, 31.4 })
		{
			// Only tools begin a game at night: that night isn't judged, so nothing is said of "tonight".
			FMadeUpTrade AtNight;
			AtNight.Hours = Hours;
			AtNight.Step();
			TestTrue(TEXT("A game that begins at night"), AtNight.Said.Num() == 1 && AtNight.Besides.Num() == 0);
		}
		Trade.Blooms = 1.0;
		Trade.Step();
		TestEqual(TEXT("The second order"), Trade.Standing(), TEXT("ten_frames"));
		TestEqual(TEXT("Its words"), Trade.Said.Last(), TEXT("That is iron. The survey asks for ten frames, for its relay masts. It takes them from the store when all ten are there."));
		TestEqual(TEXT("The answer to the last one"), Trade.Orders.GetLastAnswer().ToString(), TEXT("That is iron."));
		TestEqual(TEXT("and what the board says of it"), Trade.Orders.LastOrderText().ToString(), TEXT("The order before: the first iron, done."));

		Trade.Step();
		TestEqual(TEXT("Frames made before the order don't count"), Trade.Have(), 0.0);
		Trade.MakeFrames(6.0);
		Trade.Step();
		TestEqual(TEXT("Six of ten"), Trade.Have(), 6.0);
		Trade.FramesInStores = 5.0;  // some went into a machine
		Trade.Step();
		TestEqual(TEXT("Only what lies in the stores can be handed over"), Trade.Have(), 5.0);
		Trade.MakeFrames(4.0);
		Trade.FramesInStores = 9.0;
		Trade.Step();
		TestEqual(TEXT("Nine: made ten, but one is gone"), Trade.Have(), 9.0);
		TestEqual(TEXT("It still stands"), Trade.Standing(), TEXT("ten_frames"));
		Trade.MakeFrames(3.0);
		Trade.bStoresLocked = true;
		Trade.Step();
		TestEqual(TEXT("Not met while nothing can be taken"), Trade.Standing(), TEXT("ten_frames"));
		TestTrue(TEXT("And no thanks"), Trade.Got.IsEmpty() && Trade.Crates.Num() == 0);
		Trade.bStoresLocked = false;
		Trade.Step();
		TestEqual(TEXT("The third order"), Trade.Standing(), TEXT("twenty_frames"));
		TestEqual(TEXT("The board says what becomes of the frames, here too"), Trade.Orders.GetOrder()->Text.ToString(), TEXT("The survey asks for twenty more frames before its party leaves. It takes all twenty from the store, or leaves with none."));
		TestEqual(TEXT("Exactly ten were taken"), Trade.FramesInStores, 2.0);
		TestEqual(TEXT("Thanks: timber"), Trade.Got.Count(TEXT("timber")), 600.0);
		TestEqual(TEXT("Thanks: a bloomery"), Trade.Crates.FindRef(EAAPieceType::Bloomery), 1);
		TestEqual(TEXT("Thanks: a press"), Trade.Crates.FindRef(EAAPieceType::Press), 1);
		TestEqual(TEXT("Its words"), Trade.Said.Last(), TEXT("Ten frames received. Sent with thanks: a bloomery and a press, ready to place (B), and 600 kg timber in the station's store. The survey asks for twenty more frames before its party leaves."));
		Trade.Step();
		TestEqual(TEXT("The two left over were made before this order"), Trade.Have(), 0.0);
		TestTrue(TEXT("At least 72 hours are left"), Trade.Orders.GetOrder()->DueHours >= 72.0 - 0.01 && Trade.Orders.GetOrder()->DueHours < 86.0);
		Trade.MakeFrames(25.0);
		Trade.Step();
		TestTrue(TEXT("That was the last"), Trade.Orders.IsDone() && Trade.Orders.GetOrder() == nullptr);
		TestEqual(TEXT("Its words"), Trade.Said.Last(), TEXT("Twenty more frames received. Sent with thanks: 600 kg timber and 40 rods in the station's store. That is as far as the orders go for now. The nights go on, and the board keeps count of them."));
		TestEqual(TEXT("Timber of both"), Trade.Got.Count(TEXT("timber")), 1200.0);
		const int32 Said = Trade.Said.Num();
		Trade.MakeFrames(100.0);
		for (int32 Step = 0; Step < 1000; ++Step)
		{
			Trade.Step();
		}
		TestEqual(TEXT("Nothing more is said"), Trade.Said.Num(), Said);
		TestEqual(TEXT("And of the night nothing after the first time"), Trade.Besides.Num(), 1);
		TestEqual(TEXT("Or given"), Trade.Got.Count(TEXT("timber")), 1200.0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAOrdersMissedTest, "AboveAmbient.Night.Orders.TimeRunsOut", AATests::Flags)
	bool FAAOrdersMissedTest::RunTest(const FString& /*Parameters*/)
	{
		// The first 07:30 or 17:30 that is at least so many hours away.
		TestEqual(TEXT("From 09:00: 17:30 three days later"), FAAOrderBook::DueAfter(33.0, 72.0), 113.5);
		TestEqual(TEXT("From 22:23: 07:30 on the fourth day after"), FAAOrderBook::DueAfter(46.4, 72.0), 127.5);
		TestEqual(TEXT("72 hours to the step"), FAAOrderBook::DueAfter(17.5, 72.0), 89.5);
		TestEqual(TEXT("A little less than 72 hours"), FAAOrderBook::DueAfter(17.6, 72.0), 103.5);
		TestEqual(TEXT("From 17:30, 30 hours: 07:30 on the day after the next"), FAAOrderBook::DueAfter(17.5, 30.0), 55.5);
		TestEqual(TEXT("Late in the evening"), FAAOrderBook::DueAfter(20.0, 2.0), 31.5);
		TestEqual(TEXT("Hours left"), FAAOrderBook::TimeLeftText(26.9).ToString(), TEXT("26 h left"));
		TestEqual(TEXT("More than three days, in hours too"), FAAOrderBook::TimeLeftText(81.1).ToString(), TEXT("81 h left"));
		TestEqual(TEXT("Minutes left"), FAAOrderBook::TimeLeftText(0.5).ToString(), TEXT("30 min left"));
		TestEqual(TEXT("None left"), FAAOrderBook::TimeLeftText(0.0).ToString(), TEXT("0 min left"));

		auto ToThird = [](FMadeUpTrade& Trade)
		{
			Trade.Step();
			Trade.Blooms = 1.0;
			Trade.Step();
			Trade.MakeFrames(10.0);
			Trade.Step();
		};
		{
			FMadeUpTrade Trade;
			ToThird(Trade);
			Trade.MakeFrames(12.0);
			Trade.Step();
			Trade.Hours += Trade.Orders.GetOrder()->DueHours - 2.5 * StepHours;
			Trade.Step();
			TestEqual(TEXT("It stands until its time is up"), Trade.Standing(), TEXT("twenty_frames"));
			TestEqual(TEXT("One minute left"), FAAOrderBook::TimeLeftText(Trade.Orders.GetOrder()->DueHours).ToString(), TEXT("1 min left"));
			Trade.Step();
			Trade.Step();
			TestTrue(TEXT("Missed"), Trade.Orders.IsDone());
			TestEqual(TEXT("The survey's words"), Trade.Orders.GetLastAnswer().ToString(), TEXT("The survey party has left. 12 of 20 frames were ready."));
			TestEqual(TEXT("and on the board"), Trade.Orders.LastOrderText().ToString(), TEXT("The order before: twenty more frames. The survey party has left. 12 of 20 frames were ready."));
			TestEqual(TEXT("The frames stay"), Trade.FramesInStores, 12.0);
			TestEqual(TEXT("No thanks but those of the second order"), Trade.Got.Count(TEXT("iron_rod")), 0.0);
		}
		for (const auto& [Frames, Words] : TMap<int32, FString>{ { 0, TEXT("0 of 20 frames were ready.") }, { 1, TEXT("1 of 20 frames was ready.") }, { 2, TEXT("2 of 20 frames were ready.") } })
		{
			FMadeUpTrade Trade;
			ToThird(Trade);
			Trade.MakeFrames(Frames);
			Trade.Hours += Trade.Orders.GetOrder()->DueHours;
			Trade.Step();
			TestEqual(TEXT("So many were ready"), Trade.Orders.GetLastAnswer().ToString(), TEXT("The survey party has left. ") + Words);
		}
		{
			// The last frame in the very step in which the time is up is still in time.
			FMadeUpTrade Trade;
			ToThird(Trade);
			Trade.Hours += Trade.Orders.GetOrder()->DueHours - StepHours;
			Trade.MakeFrames(20.0);
			Trade.Step();
			TestEqual(TEXT("Met at the last moment"), Trade.Got.Count(TEXT("iron_rod")), 40.0);
			TestEqual(TEXT("The last order, on the board"), Trade.Orders.LastOrderText().ToString(),
				TEXT("The order before: twenty more frames, done. Sent with thanks: 600 kg timber and 40 rods in the station's store."));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAOrdersSavedTest, "AboveAmbient.Night.Orders.ThanksOnceAlsoAfterALoad", AATests::Flags)
	bool FAAOrdersSavedTest::RunTest(const FString& /*Parameters*/)
	{
		auto Reload = [this](FMadeUpTrade& Trade)
		{
			const FString Saved = TextOf(Trade.Orders);
			FAAOrderBook Loaded;
			FString Error;
			TestTrue(TEXT("Loads"), FromText(Saved, Loaded, Error));
			TestEqual(TEXT("Saved again it is the same text"), TextOf(Loaded), Saved);
			const FAAOrder* Before = Trade.Orders.GetOrder();
			const FAAOrder* After = Loaded.GetOrder();
			TestEqual(TEXT("An order stands, or none"), Before != nullptr, After != nullptr);
			if (Before && After)
			{
				TestEqual(TEXT("The same order"), After->Id, Before->Id);
				TestEqual(TEXT("The same count"), After->Have.ToText().ToString(), Before->Have.ToText().ToString());
				TestEqual(TEXT("As long to go"), After->DueHours, Before->DueHours);
			}
			TestEqual(TEXT("The same answer to the last"), Loaded.GetLastAnswer().ToString(), Trade.Orders.GetLastAnswer().ToString());
			TestEqual(TEXT("The same on the board"), Loaded.LastOrderText().ToString(), Trade.Orders.LastOrderText().ToString());
			Trade.Orders = Loaded;
		};
		// The same trade, reloaded before and after every single step.
		FMadeUpTrade Trade;
		Reload(Trade);
		for (int32 Step = 0; Step < 60; ++Step)
		{
			Trade.Blooms = Step >= 5 ? 1.0 : 0.0;
			if (Step >= 10 && Step < 50)
			{
				Trade.MakeFrames(1.0);
			}
			Trade.Step();
			Reload(Trade);
		}
		TestTrue(TEXT("All orders met"), Trade.Orders.IsDone());
		TestEqual(TEXT("Said once each"), Trade.Said.Num(), 4);
		TestEqual(TEXT("One bloomery"), Trade.Crates.FindRef(EAAPieceType::Bloomery), 1);
		TestEqual(TEXT("One press"), Trade.Crates.FindRef(EAAPieceType::Press), 1);
		TestEqual(TEXT("Timber twice 600 kg"), Trade.Got.Count(TEXT("timber")), 1200.0);
		TestEqual(TEXT("30 of 40 frames went"), Trade.FramesInStores, 10.0);

		// Damaged saves are refused.
		FMadeUpTrade Other;
		Other.Step();
		TSharedPtr<FJsonObject> Object;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(TextOf(Other.Orders)), Object);
		TArray<FString> Fields;
		for (const auto& Entry : Object->Values)
		{
			Fields.Add(FString(Entry.Key));
		}
		for (const FString& Field : Fields)
		{
			const TSharedPtr<FJsonValue> Before = Object->TryGetField(Field);
			Object->RemoveField(Field);
			FAAOrderBook NotUsed;
			FString Error;
			TestFalse(FString::Printf(TEXT("Without %s"), *Field), FAAOrderBook::Load(*Object, NotUsed, Error));
			TestFalse(TEXT("With a reason"), Error.IsEmpty());
			Object->SetField(Field, Before);
		}
		Object->SetNumberField(TEXT("order"), 7.0);
		FAAOrderBook NotUsed;
		FString Error;
		TestFalse(TEXT("An order that there isn't"), FAAOrderBook::Load(*Object, NotUsed, Error));
		return true;
	}
}

#endif
