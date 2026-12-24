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
		TestEqual(TEXT("What the board says"), LinesOf(Night), TEXT("Iron all night, and no machine below 80 %."));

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
		TestEqual(TEXT("The board doesn't say it was all night"), LinesOf(Small), TEXT("Iron for 98 % of the night, and no machine below 80 %."));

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
				if (FMath::Abs(Sample.Hours - At(2, 0)) < StepHours * 0.5)
				{
					Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), Speed, Celsius);
				}
			});
		};
		const FAANightResult Slow = PressAtTwo(0.79, -8.2);
		TestFalse(TEXT("79 % for one step fails"), Slow.bPassed);
		TestEqual(TEXT("Slowest"), Slow.SlowestSpeed, 0.79);
		TestEqual(TEXT("One slot shows it"), CountSlots(Slow.Strips[1], [](float Speed) { return Speed < 1.0f; }), 1);
		TestEqual(TEXT("The board"), LinesOf(Slow), FString(TEXT("Press: down to 79 % at 02:00, too cold at -8 \u00B0C.")));
		TestTrue(TEXT("80 % passes"), PressAtTwo(0.8, -8.0).bPassed);
		const FAANightResult Just = PressAtTwo(0.7999, -8.0);
		TestFalse(TEXT("79.99 % fails"), Just.bPassed);
		TestTrue(TEXT("And doesn't read as 80 %"), LinesOf(Just).Contains(TEXT("79 %")));

		// Stopped by the cold: when it stood still first, and since when it was slow.
		const FAANightResult Cold = PlayNight([](FAANightSample& Sample)
		{
			if (IsIn(Sample, At(0, 0), At(6, 0)))
			{
				// From full speed at midnight to nothing at 03:12, as the air goes from -5 to -20 degrees.
				const double Share = FMath::Clamp((Sample.Hours - At(0, 0)) / 3.2, 0.0, 1.0);
				Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), Share >= 1.0 - 1.0e-9 ? 0.0 : 1.0 - Share, -5.0 - 15.0 * Share);
			}
		});
		TestEqual(TEXT("Stopped by the cold"), LinesOf(Cold), FString(TEXT("Press: stood still at 03:12, too cold at -20 \u00B0C. Slow from 00:38.")));
		TestTrue(TEXT("By the cold"), Cold.Strips[1].bCold);
		// 56 slots from 03:12 to 06:00, and the one in which it came to a stop.
		TestEqual(TEXT("Slots at a standstill"), CountSlots(Cold.Strips[1], [](float Speed) { return Speed == 0.0f; }), 57);

		const FAANightResult Hot = PlayNight([](FAANightSample& Sample)
		{
			if (Sample.Hours > At(23, 15))
			{
				Sample.Machines[1] = MadeUpMachine(2, TEXT("Press"), Sample.Hours > At(0, 40) ? 0.0 : 0.6, Sample.Hours > At(0, 40) ? 90.4 : 80.0);
			}
		});
		TestEqual(TEXT("Stopped by the heat"), LinesOf(Hot), FString(TEXT("Press: stood still at 00:40, too hot at 90 \u00B0C. Slow from 23:15.")));
		TestFalse(TEXT("Not by the cold"), Hot.Strips[1].bCold);
		TestTrue(TEXT("The slots know that it was the heat"), Hot.Strips[1].Hot.Last());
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
			Sample.Machines.Add(MadeUpMachine(5, TEXT("Assembler"), Hours > At(5, 0) ? 0.7 : 1.0, Hours > At(5, 0) ? -9.5 : 0.0));
			Sample.Machines.Add(MadeUpMachine(6, TEXT("Crusher 2"), Hours > At(5, 30) ? 0.7 : 1.0, Hours > At(5, 30) ? -9.5 : 0.0));
		});
		const FString Expected = FString(TEXT("Crusher: down to 50 % at 20:30, too hot at 80 \u00B0C."))
			+ TEXT(" | No iron from 22:10 to 23:40: the bloomery had no charcoal.")
			+ TEXT(" | Press 2: down to 62 % at 01:50, too cold at -11 \u00B0C.")
			+ TEXT(" | Assembler: down to 70 % at 05:00, too cold at -9 \u00B0C.")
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
		FAANightBook Whole;
		Play(Whole, 16.5, 23.0, Bad);
		const FString Saved = TextOf(Whole);
		FAANightBook Loaded;
		FString Error;
		if (!TestTrue(TEXT("Loads"), FromText(Saved, Loaded, Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("Saved again it is the same text"), TextOf(Loaded), Saved);
		Play(Whole, 23.0, 56.0, Bad);
		Play(Loaded, 23.0, 56.0, Bad);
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
				TEXT("Tonight from 17:30 to 07:30 the survey tests the workshop: iron without a break, 3 frames, no working machine below 80 % speed. The notice board in the hut keeps count."));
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
		TestEqual(TEXT("Its words"), Trade.Said.Last(), TEXT("That is iron. The survey asks for ten frames, for its relay masts."));
		TestEqual(TEXT("The answer to the last one"), Trade.Orders.GetLastAnswer().ToString(), TEXT("That is iron."));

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
		TestEqual(TEXT("Exactly ten were taken"), Trade.FramesInStores, 2.0);
		TestEqual(TEXT("Thanks: timber"), Trade.Got.Count(TEXT("timber")), 600.0);
		TestEqual(TEXT("Thanks: a bloomery"), Trade.Crates.FindRef(EAAPieceType::Bloomery), 1);
		TestEqual(TEXT("Thanks: a press"), Trade.Crates.FindRef(EAAPieceType::Press), 1);
		TestEqual(TEXT("Its words"), Trade.Said.Last(), TEXT("Ten frames received. Sent with thanks: a bloomery and a press, ready to place (B), and 600 kg timber in the station's store. The survey asks for twenty more frames before its party leaves."));
		Trade.Step();
		TestEqual(TEXT("The two left over were made before this order"), Trade.Have(), 0.0);
		TestTrue(TEXT("At least 30 hours are left"), Trade.Orders.GetOrder()->DueHours >= 30.0 - 0.01 && Trade.Orders.GetOrder()->DueHours < 44.0);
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
		TestEqual(TEXT("From 09:00: 17:30 the next day"), FAAOrderBook::DueAfter(33.0, 30.0), 65.5);
		TestEqual(TEXT("From 17:30: 07:30 on the day after the next"), FAAOrderBook::DueAfter(17.5, 30.0), 55.5);
		TestEqual(TEXT("30 hours to the step"), FAAOrderBook::DueAfter(1.5, 30.0), 31.5);
		TestEqual(TEXT("A little less than 30 hours"), FAAOrderBook::DueAfter(1.6, 30.0), 41.5);
		TestEqual(TEXT("Late in the evening"), FAAOrderBook::DueAfter(20.0, 2.0), 31.5);
		TestEqual(TEXT("Hours left"), FAAOrderBook::TimeLeftText(26.9).ToString(), TEXT("26 h left"));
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
			TestEqual(TEXT("The frames stay"), Trade.FramesInStores, 12.0);
			TestEqual(TEXT("No thanks but those of the second order"), Trade.Got.Count(TEXT("iron_rod")), 0.0);
		}
		{
			// The last frame in the very step in which the time is up is still in time.
			FMadeUpTrade Trade;
			ToThird(Trade);
			Trade.Hours += Trade.Orders.GetOrder()->DueHours - StepHours;
			Trade.MakeFrames(20.0);
			Trade.Step();
			TestEqual(TEXT("Met at the last moment"), Trade.Got.Count(TEXT("iron_rod")), 40.0);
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
