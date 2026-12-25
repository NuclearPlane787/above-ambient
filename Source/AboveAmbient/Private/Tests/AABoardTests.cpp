#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AAEconomySubsystem.h"
#include "AAGameSettings.h"
#include "AAGameWindows.h"
#include "AAHUD.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AANightPanel.h"
#include "AANightScenes.h"
#include "AANightSubsystem.h"
#include "AAPlayerController.h"
#include "AATimeOfDaySubsystem.h"
#include "Dom/JsonObject.h"

/**
 * The notice board and the status panel, drawn with the made-up nights of -AAShowNight by a painter
 * that has no canvas and writes down what it is asked to draw.
 */
namespace AABoardTests
{
	using FDrawn = FAAHudPainter::FMark;

	/** What is drawn on a screen of this size. */
	TArray<FDrawn> DrawBlind(const FIntPoint& Screen, TFunctionRef<void(FAAHudPainter&)> Draw)
	{
		FAAHudPainter Painter(static_cast<double>(Screen.X), static_cast<double>(Screen.Y));
		Draw(Painter);
		return Painter.GetMarks();
	}

	const FIntPoint Screens[] = { { 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 3440, 1440 }, { 1280, 1024 } };

	/** What is wrong with a drawing: outside the screen or its panel, too small to read, one text over another, or a line where nothing is. Empty if all is well. */
	FString FaultsOf(const TArray<FDrawn>& Drawn, const FIntPoint& Screen)
	{
		const double Wide = 1080.0 * Screen.X / Screen.Y;
		TArray<FString> Faults;
		for (int32 Index = 0; Index < Drawn.Num(); ++Index)
		{
			const FDrawn& One = Drawn[Index];
			if (One.Area.Min.X < -0.5 || One.Area.Min.Y < -0.5 || One.Area.Max.X > Wide + 0.5 || One.Area.Max.Y > 1080.5)
			{
				Faults.Add(FString::Printf(TEXT("outside the screen: '%s' at %s"), *One.Text, *One.Area.ToString()));
			}
			if (One.Text.IsEmpty())
			{
				// The painter makes at least a pixel of anything that isn't quite nothing.
				if (One.Area.GetSize().GetMin() < 0.05)
				{
					Faults.Add(FString::Printf(TEXT("a line where nothing is: %s"), *One.Area.ToString()));
				}
				continue;
			}
			if (One.TextSize < 15.0)
			{
				Faults.Add(FString::Printf(TEXT("too small: '%s' at %.1f"), *One.Text, One.TextSize));
			}
			const bool bOnPanel = Drawn.ContainsByPredicate([&One](const FDrawn& Box) { return Box.Text.IsEmpty() && Box.Area.ExpandBy(1.0).IsInside(One.Area); });
			if (!bOnPanel)
			{
				Faults.Add(FString::Printf(TEXT("sticks out of its panel: '%s' at %s"), *One.Text, *One.Area.ToString()));
			}
			for (int32 Other = Index + 1; Other < Drawn.Num(); ++Other)
			{
				const FBox2D& Second = Drawn[Other].Area;
				// Lines of text may touch, but not run into each other.
				const double Across = FMath::Min(One.Area.Max.X, Second.Max.X) - FMath::Max(One.Area.Min.X, Second.Min.X);
				const double Down = FMath::Min(One.Area.Max.Y, Second.Max.Y) - FMath::Max(One.Area.Min.Y, Second.Min.Y);
				if (!Drawn[Other].Text.IsEmpty() && Across > 1.0 && Down > 5.0)
				{
					Faults.Add(FString::Printf(TEXT("'%s' and '%s' overlap by %.0f x %.0f"), *One.Text, *Drawn[Other].Text, Across, Down));
				}
			}
		}
		return FString::Join(Faults, TEXT("; "));
	}

	bool Says(const TArray<FDrawn>& Drawn, const FString& Text)
	{
		return Drawn.ContainsByPredicate([&Text](const FDrawn& One) { return One.Text.Contains(Text); });
	}

	/** A world with a player, and the night of a scene. */
	struct FBoardWorld
	{
		AATests::FTestWorld World{ true };
		AAAPlayerController* Player = nullptr;
		UAANightSubsystem* Night = World->GetSubsystem<UAANightSubsystem>();

		explicit FBoardWorld(FAutomationTestBase& Test)
		{
			FString Error;
			Player = Cast<AAAPlayerController>(World.LogInPlayer(Error));
			Test.TestNotNull(TEXT("A player"), Player);
		}
		bool Show(const FString& Name)
		{
			AANightScenes::FScene Scene;
			if (!AANightScenes::Make(Name, Scene))
			{
				return false;
			}
			for (FAAMessage& Message : Scene.News)
			{
				Message.SaidAt = Night->GetNewsSeconds();
			}
			Night->ShowMadeUp(Scene.Nights, Scene.Orders, Scene.News);
			return true;
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardLayoutTest, "AboveAmbient.Night.Board.EveryNightOnEveryScreen", AATests::Flags)
	bool FAABoardLayoutTest::RunTest(const FString& /*Parameters*/)
	{
		FBoardWorld Game(*this);
		if (Game.Player == nullptr)
		{
			return false;
		}
		for (const FString& Name : AANightScenes::Names())
		{
			TestTrue(TEXT("The scene can be made"), Game.Show(Name));
			for (const FIntPoint& Screen : Screens)
			{
				const FString Where = FString::Printf(TEXT("%s at %d x %d"), *Name, Screen.X, Screen.Y);
				const TSharedRef<FAAHudWindow> Board = AAGameWindows::MakeBoardWindow(*Game.Player);
				TArray<FDrawn> Drawn = DrawBlind(Screen, [&Board](FAAHudPainter& Painter) { Board->Draw(Painter, FVector2D(900.0, 300.0)); });
				TestEqual(TEXT("Board, ") + Where, FaultsOf(Drawn, Screen), FString());
				TestTrue(TEXT("It has the order"), Says(Drawn, TEXT("The survey's order")));
				TestTrue(TEXT("It says how to close it"), Says(Drawn, TEXT("Close")));
				TestEqual(TEXT("By day it says of the night to come how cold it will be, ") + Where, Says(Drawn, TEXT("the same tonight")), Game.Night->GetNights().Num() > 0 && Game.Night->GetTonight() == nullptr);
				TestTrue(TEXT("It says when the sledge comes, and with what"), Says(Drawn, TEXT("Every morning at 07:30 the sledge brings 900 kg timber, 300 kg ore,"))
					&& Says(Drawn, UAAEconomySubsystem::SledgeGoods().ToText().ToString()));
				Drawn = DrawBlind(Screen, [&Game](FAAHudPainter& Painter) { AAGameWindows::DrawStatusPanel(*Game.Player, Painter); });
				TestEqual(TEXT("Status panel, ") + Where, FaultsOf(Drawn, Screen), FString());
				TestTrue(TEXT("It has the time and the day"), Says(Drawn, *AANight::ClockText(Game.World->GetSubsystem<UAATimeOfDaySubsystem>()->GetHours()).ToString()) && Says(Drawn, TEXT("Day 1")));
			}
		}
		TestFalse(TEXT("No scene of another name"), Game.Show(TEXT("nonsense")));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardClickTest, "AboveAmbient.Night.Board.ClicksChooseANight", AATests::Flags)
	bool FAABoardClickTest::RunTest(const FString& /*Parameters*/)
	{
		FBoardWorld Game(*this);
		if (Game.Player == nullptr || !Game.Show(TEXT("tonight")))
		{
			return false;
		}
		const FIntPoint Screen(1920, 1080);
		TArray<FDrawn> Drawn;
		FAAWindows& Windows = Game.Player->GetWindows();
		auto Draw = [&]() { Drawn = DrawBlind(Screen, [&Windows](FAAHudPainter& Painter) { Windows.Draw(Painter); }); };
		auto DrawStatus = [&]() { Drawn = DrawBlind(Screen, [&Game](FAAHudPainter& Painter) { AAGameWindows::DrawStatusPanel(*Game.Player, Painter); }); };
		auto ClickOn = [&](const FString& Text)
		{
			const FDrawn* Found = Drawn.FindByPredicate([&Text](const FDrawn& One) { return One.Text == Text; });
			if (Found == nullptr)
			{
				return false;
			}
			Windows.SetCursor(Found->Area.GetCenter());
			Windows.Click();
			Draw();
			return true;
		};
		Windows.Open(AAGameWindows::MakeBoardWindow(*Game.Player));
		Draw();
		TestTrue(TEXT("It opens with the last night that is over"), Says(Drawn, TEXT("Last night (Night 2)")) && Says(Drawn, TEXT("Not passed")));
		TestTrue(TEXT("It counts the nights"), Says(Drawn, TEXT("1 of 2 passed")));
		TestTrue(TEXT("A click on the first night"), ClickOn(TEXT("Night 1")));
		TestTrue(TEXT("shows that"), Says(Drawn, TEXT("Night 1, from 17:30 to 07:30")) && Says(Drawn, TEXT("Iron for 98 % of the night, 4 frames, and no machine below 80 %.")));
		TestTrue(TEXT("A click on tonight"), ClickOn(TEXT("Tonight")));
		TestTrue(TEXT("shows how it stands"), Says(Drawn, TEXT("Under way")) && Says(Drawn, TEXT("It is 01:12: 6 h 18 min to go.")));

		DrawStatus();
		TestEqual(TEXT("The status panel makes room while the board is open"), Drawn.Num(), 0);
		Windows.SetCursor(FVector2D(960.0, 1070.0));
		Windows.Click();
		TestFalse(TEXT("A click beside it closes it"), Windows.IsOpen());
		DrawStatus();
		TestTrue(TEXT("The status panel is back, with tonight's test"), Says(Drawn, TEXT("Slowest: Press")) && Says(Drawn, TEXT("1 of 3")));
		for (const int32 Frames : { 3, 4, 12 })
		{
			// More frames than were asked for: "4 of 3" reads like a mistake.
			FBoardWorld Other(*this);
			for (const double Hours : { 17.49, 17.501, 17.6 })
			{
				FAANightSample Sample;
				Sample.Hours = Hours;
				Sample.Frames = Hours > 17.55 ? Frames : 0.0;
				Other.Night->StepNight(Sample);
			}
			for (const FIntPoint& Size : Screens)
			{
				const TArray<FDrawn> Panel = DrawBlind(Size, [&Other](FAAHudPainter& Painter) { AAGameWindows::DrawStatusPanel(*Other.Player, Painter); });
				TestEqual(FString::Printf(TEXT("%d frames: so many of 3"), Frames), Says(Panel, TEXT("of 3")), Frames == 3);
				TestEqual(FString::Printf(TEXT("%d frames: how many were asked for"), Frames), Says(Panel, TEXT("asked: 3")), Frames > 3);
				TestEqual(FString::Printf(TEXT("%d frames on %d x %d: all of it can be read"), Frames, Size.X, Size.Y), FaultsOf(Panel, Size), FString());
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardNoIronTest, "AboveAmbient.Night.Board.NoIronAtAll", AATests::Flags)
	bool FAABoardNoIronTest::RunTest(const FString& /*Parameters*/)
	{
		const FIntPoint Screen(1920, 1080);
		// The clock adds up small steps: the first one of a night ends at 17:30, or a hair before or after it.
		for (const double Hair : { 0.0, 1.0e-12, -1.0e-12 })
		{
			FBoardWorld Game(*this);
			if (Game.Player == nullptr)
			{
				return false;
			}
			const TSharedRef<FAAHudWindow> Board = AAGameWindows::MakeBoardWindow(*Game.Player);
			auto PlayTo = [&Game, Hair, Step = 0](int32 LastStep) mutable
			{
				for (; Step <= LastStep; ++Step)
				{
					FAANightSample Nothing;
					Nothing.Hours = AANight::FromHour + Hair + Step * AANight::SlotHours;
					Game.Night->StepNight(Nothing);
				}
			};
			auto Draw = [&Board, &Screen]() { return DrawBlind(Screen, [&Board](FAAHudPainter& Painter) { Board->Draw(Painter, FVector2D::ZeroVector); }); };
			PlayTo(270);
			TArray<FDrawn> Drawn = Draw();
			TestEqual(TEXT("Half an hour before the end"), FaultsOf(Drawn, Screen), FString());
			TestTrue(TEXT("It says how long is left"), Says(Drawn, TEXT("It is 07:00: 30 min to go.")));
			PlayTo(281);
			Drawn = Draw();
			TestEqual(TEXT("In the morning"), FaultsOf(Drawn, Screen), FString());
			TestTrue(TEXT("It says why"), Says(Drawn, TEXT("0 % of the night")) && Says(Drawn, TEXT("No iron all night: no bloomery was set up.")));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardForecastTest, "AboveAmbient.Night.Board.HowColdTheNightWillBeFromTheArrivalOn", AATests::Flags)
	bool FAABoardForecastTest::RunTest(const FString& /*Parameters*/)
	{
		FBoardWorld Game(*this);
		if (Game.Player == nullptr)
		{
			return false;
		}
		const TSharedRef<FAAHudWindow> Board = AAGameWindows::MakeBoardWindow(*Game.Player);
		auto Check = [&](const TCHAR* When, const TCHAR* Name, bool bSame)
		{
			for (const FIntPoint& Screen : Screens)
			{
				const FString Where = FString::Printf(TEXT("%s, %d x %d"), When, Screen.X, Screen.Y);
				const TArray<FDrawn> Drawn = DrawBlind(Screen, [&Board](FAAHudPainter& Painter) { Board->Draw(Painter, FVector2D::ZeroVector); });
				TestEqual(Where, FaultsOf(Drawn, Screen), FString());
				TestTrue(Where + TEXT(": its name"), Drawn.ContainsByPredicate([Name](const FDrawn& One) { return One.Text == Name; }));
				for (const int32 Hour : { 18, 20, 22, 0, 2, 4, 6 })
				{
					// The degrees stand right below their hour.
					const FDrawn* Time = Drawn.FindByPredicate([Hour](const FDrawn& One) { return One.Text == FString::Printf(TEXT("%02d:00"), Hour); });
					const FString Degrees = AANight::CelsiusText(UAATimeOfDaySubsystem::AmbientCelsiusAt(Hour)).ToString();
					TestTrue(FString::Printf(TEXT("%s: %s at %02d:00"), *Where, *Degrees, Hour), Time && Drawn.ContainsByPredicate([&](const FDrawn& One)
					{
						return One.Text == Degrees && FMath::Abs(One.Area.GetCenter().X - Time->Area.GetCenter().X) < 1.0 && One.Area.Min.Y > Time->Area.Min.Y && One.Area.Min.Y < Time->Area.Max.Y + 10.0;
					}));
				}
				// By day, with the strips of last night above: at the end of the same row, behind the last degrees.
				const FDrawn* Row = Drawn.FindByPredicate([Name](const FDrawn& One) { return One.Text == Name; });
				const FDrawn* Same = Drawn.FindByPredicate([](const FDrawn& One) { return One.Text == TEXT("the same tonight"); });
				const FDrawn* Last = Drawn.FindByPredicate([](const FDrawn& One) { return One.Text == TEXT("06:00"); });
				TestEqual(Where + TEXT(": says that the night to come is the same"), Same != nullptr, bSame);
				TestTrue(Where + TEXT(": in that row"), Same == nullptr || (Row && Last && FMath::Abs(Same->Area.Min.Y - Row->Area.Min.Y) < 1.0 && Same->Area.Min.X > Last->Area.Max.X + 10.0));
			}
		};
		TestTrue(TEXT("The arrival: no night yet"), Game.Night->GetTonight() == nullptr && Game.Night->GetNights().Num() == 0);
		Check(TEXT("On arrival"), TEXT("Outdoors tonight"), false);
		TestEqual(TEXT("The coldest hour of the night is on it"), AANight::CelsiusText(UAATimeOfDaySubsystem::AmbientCelsiusAt(6.0)).ToString(), AANight::CelsiusText(UAAGameSettings::Get().AmbientLowCelsius).ToString());
		for (const double Hours : { 17.499, 17.501, 17.56, 17.62 })
		{
			FAANightSample Sample;
			Sample.Hours = Hours;
			Game.Night->StepNight(Sample);
		}
		TestTrue(TEXT("The night has begun"), Game.Night->GetTonight() != nullptr);
		Check(TEXT("Under way"), TEXT("Outdoors"), false);

		// The next day, and the next night with the last one on the board. Nobody has to wait for the evening to know.
		auto StepOn = [&Game](double From, double To)
		{
			for (double Hours = From; Hours < To; Hours += 0.05)
			{
				FAANightSample Sample;
				Sample.Hours = Hours;
				Game.Night->StepNight(Sample);
			}
		};
		StepOn(17.65, 31.6);
		TestTrue(TEXT("The morning"), Game.Night->GetTonight() == nullptr && Game.Night->GetNights().Num() == 1);
		Check(TEXT("In the morning"), TEXT("Outdoors"), true);
		StepOn(31.6, 41.49);
		Check(TEXT("Just before the second night"), TEXT("Outdoors"), true);
		StepOn(41.49, 41.7);
		TestTrue(TEXT("The second night has begun"), Game.Night->GetTonight() != nullptr);
		Check(TEXT("The second night under way"), TEXT("Outdoors"), false);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardTakenDownTest, "AboveAmbient.Night.Board.SaysWhenAMachineWasTakenDown", AATests::Flags)
	bool FAABoardTakenDownTest::RunTest(const FString& /*Parameters*/)
	{
		FBoardWorld Game(*this);
		if (Game.Player == nullptr || !Game.Show(TEXT("moved")))
		{
			return false;
		}
		const TSharedRef<FAAHudWindow> Board = AAGameWindows::MakeBoardWindow(*Game.Player);
		TArray<FDrawn> Drawn;
		auto Draw = [&](const FIntPoint& Screen) { Drawn = DrawBlind(Screen, [&Board](FAAHudPainter& Painter) { Board->Draw(Painter, FVector2D::ZeroVector); }); };
		auto AllThatSay = [&Drawn](const FString& Text) { return Drawn.FilterByPredicate([&Text](const FDrawn& One) { return One.Text == Text; }); };
		for (const FIntPoint& Screen : Screens)
		{
			Draw(Screen);
			const TArray<FDrawn> Rows = AllThatSay(TEXT("Press"));
			const TArray<FDrawn> Gone = AllThatSay(TEXT("taken down at 17:59"));
			if (TestTrue(TEXT("Two rows for the press, and a word on one of them"), Rows.Num() == 2 && Gone.Num() == 1))
			{
				TestTrue(TEXT("It is the first one that was taken down"), FMath::Abs(Rows[0].Area.GetCenter().Y - Gone[0].Area.GetCenter().Y) < 2.0 && Rows[1].Area.Min.Y > Gone[0].Area.Max.Y);
			}
			TestTrue(TEXT("What had no work before it was taken down has no row, and isn't counted as faster"), !Says(Drawn, TEXT("Kiln 2")) && Says(Drawn, TEXT("Kiln")) && !Says(Drawn, TEXT("not shown")));
		}

		// Whenever it is taken down, and wherever its lowest point lies: the word finds room, also on a night under way.
		for (const double GoneAt : { 17.61, 18.4, 26.0, 30.9, 31.45 })
		{
			for (const double LowAt : { 17.56, 24.0, 30.7, 31.4 })
			{
				for (const double Until : { GoneAt + 0.06, GoneAt + 1.0, 31.6 })
				{
					FBoardWorld Other(*this);
					for (double Hours = 17.499; Hours <= Until; Hours += 0.05)
					{
						FAANightSample Sample;
						Sample.Hours = Hours;
						Sample.bIron = true;
						if (Hours <= GoneAt)
						{
							FAANightMachineSample& Press = Sample.Machines.AddDefaulted_GetRef();
							Press.PieceId = 5;
							Press.Name = FText::FromString(TEXT("Press"));
							Press.bHasWork = true;
							Press.Speed = FMath::Abs(Hours - LowAt) < 0.06 ? 0.4 : 0.9;
							Press.FeltCelsius = -12.0;
							Press.bCold = true;
						}
						Other.Night->StepNight(Sample);
					}
					const TSharedRef<FAAHudWindow> Again = AAGameWindows::MakeBoardWindow(*Other.Player);
					for (const FIntPoint& Screen : Screens)
					{
						const FString Where = FString::Printf(TEXT("gone at %.2f, lowest at %.2f, seen at %.2f, %d x %d"), GoneAt, LowAt, Until, Screen.X, Screen.Y);
						Drawn = DrawBlind(Screen, [&Again](FAAHudPainter& Painter) { Again->Draw(Painter, FVector2D::ZeroVector); });
						TestEqual(Where, FaultsOf(Drawn, Screen), FString());
						const FDrawn* Gone = Drawn.FindByPredicate([](const FDrawn& One) { return One.Text.StartsWith(TEXT("taken down at ")); });
						const FDrawn* Name = Drawn.FindByPredicate([](const FDrawn& One) { return One.Text == TEXT("Press"); });
						const FDrawn* Low = Drawn.FindByPredicate([](const FDrawn& One) { return One.Text.StartsWith(TEXT("40 % at ")); });
						if (TestTrue(Where + TEXT(": it says so"), Gone != nullptr && Name != nullptr))
						{
							TestTrue(Where + TEXT(": beside the strip, not over the names or the numbers"), Gone->Area.Min.X >= Name->Area.Min.X + 140.0 && (Low == nullptr || Gone->Area.Max.X < Low->Area.Min.X));
							for (const FDrawn& Line : Drawn)
							{
								// The line of the time now, two units wide and as tall as all strips.
								TestFalse(Where + TEXT(": the line of the time goes through it"), Line.Text.IsEmpty() && FMath::IsNearlyEqual(Line.Area.GetSize().X, 2.0, 0.01) && Line.Area.GetSize().Y > 60.0
									&& Line.Area.Max.X > Gone->Area.Min.X && Line.Area.Min.X < Gone->Area.Max.X && Line.Area.Max.Y > Gone->Area.Min.Y && Line.Area.Min.Y < Gone->Area.Max.Y);
							}
						}
					}
				}
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardOldNightTest, "AboveAmbient.Night.Board.AnOldNightKeepsItsNumbers", AATests::Flags)
	bool FAABoardOldNightTest::RunTest(const FString& /*Parameters*/)
	{
		// Ten nights, all well but the second, in which nobody has work, and the third, without iron and with a machine at half
		// its speed. The strips of these three are gone in the end.
		auto NumbersOf = [](const FAANightResult& Night)
		{
			FString All;
			for (const AANightPanel::FScore& Score : AANightPanel::ScoresOf(Night))
			{
				All += FString::Printf(TEXT("%s: %s, "), *Score.Name.ToString(), *Score.Value.ToString());
			}
			return All;
		};
		FAANightBook Book;
		TArray<FString> InTheMorning;
		for (int32 Step = 0; Step < 10 * 480 && InTheMorning.Num() < 10; ++Step)
		{
			FAANightSample Sample;
			Sample.Hours = 17.0 + Step * AANight::SlotHours;
			const int32 Day = AANight::DayOf(Sample.Hours - 12.0);
			Sample.bIron = Day != 2 && Day != 3;
			FAANightMachineSample& Machine = Sample.Machines.AddDefaulted_GetRef();
			Machine.PieceId = 1;
			Machine.Name = FText::FromString(TEXT("Bloomery"));
			Machine.bHasWork = Day != 2;
			Machine.Speed = Day == 3 ? 0.5 : 1.0;
			Machine.bCold = true;
			if (Book.Step(Sample) == FAANightBook::EEvent::Ended)
			{
				InTheMorning.Add(NumbersOf(Book.GetNights().Last()));
			}
		}
		if (!TestTrue(TEXT("Ten nights, and the first three without strips"), Book.GetNights().Num() == 10 && Book.GetNights()[2].Strips.Num() == 0 && Book.GetNights()[3].Strips.Num() == 1))
		{
			return false;
		}
		TestTrue(TEXT("The first morning: all at full speed"), InTheMorning[0].Contains(TEXT("Slowest machine: 100 %")));
		TestTrue(TEXT("The second: no machine had work"), InTheMorning[1].Contains(TEXT("Slowest machine: none")));
		TestTrue(TEXT("The third: half speed"), InTheMorning[2].Contains(TEXT("Slowest machine: 50 %")));
		auto Check = [&](const TCHAR* When, const FAANightBook& Of)
		{
			for (int32 Index = 0; Index < InTheMorning.Num() && Index < Of.GetNights().Num(); ++Index)
			{
				TestEqual(FString::Printf(TEXT("%s, night %d"), When, Index + 1), NumbersOf(Of.GetNights()[Index]), InTheMorning[Index]);
			}
		};
		Check(TEXT("A week later"), Book);
		const TSharedRef<FJsonObject> Saved = MakeShared<FJsonObject>();
		Book.Save(*Saved);
		FAANightBook Loaded;
		FString Error;
		TestTrue(TEXT("It loads"), FAANightBook::Load(*Saved, Loaded, Error));
		Check(TEXT("Loaded"), Loaded);
		// A game from before it was written down whether a machine had work: the other numbers tell.
		for (const TSharedPtr<FJsonValue>& Night : Saved->GetArrayField(TEXT("nights")))
		{
			Night->AsObject()->RemoveField(TEXT("worked"));
		}
		TestTrue(TEXT("An older one loads"), FAANightBook::Load(*Saved, Loaded, Error));
		Check(TEXT("From an older game"), Loaded);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardLeftOutTest, "AboveAmbient.Night.Board.CountsTheMachinesItLeavesOut", AATests::Flags)
	bool FAABoardLeftOutTest::RunTest(const FString& /*Parameters*/)
	{
		for (int32 Machines = 11; Machines <= 15; ++Machines)
		{
			FBoardWorld Game(*this);
			for (const double Hours : { 17.499, 17.501, 17.56, 17.62 })
			{
				FAANightSample Sample;
				Sample.Hours = Hours;
				for (int32 Number = 1; Number <= Machines; ++Number)
				{
					FAANightMachineSample& Machine = Sample.Machines.AddDefaulted_GetRef();
					Machine.PieceId = Number;
					Machine.Name = FText::FromString(FString::Printf(TEXT("Press %d"), Number));
					Machine.bHasWork = true;
				}
				Game.Night->StepNight(Sample);
			}
			const TSharedRef<FAAHudWindow> Board = AAGameWindows::MakeBoardWindow(*Game.Player);
			const FIntPoint Screen(1920, 1080);
			const TArray<FDrawn> Drawn = DrawBlind(Screen, [&Board](FAAHudPainter& Painter) { Board->Draw(Painter, FVector2D::ZeroVector); });
			TestEqual(FString::Printf(TEXT("%d machines"), Machines), FaultsOf(Drawn, Screen), FString());
			int32 Rows = 0;
			for (const FDrawn& One : Drawn)
			{
				Rows += One.Text.StartsWith(TEXT("Press ")) ? 1 : 0;
			}
			const int32 LeftOut = Machines - Rows;
			TestTrue(FString::Printf(TEXT("%d machines: %d rows, and a word on the rest"), Machines, Rows), Says(Drawn, TEXT("not shown")) == (LeftOut > 0)
				&& (LeftOut != 1 || Says(Drawn, TEXT("1 faster machine not shown"))) && (LeftOut < 2 || Says(Drawn, FString::Printf(TEXT("%d faster machines not shown"), LeftOut))));
			TestTrue(TEXT("Twelve have a row"), Rows == FMath::Min(Machines, 12));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardMessagesTest, "AboveAmbient.Night.Board.MessagesGoAfterAWhile", AATests::Flags)
	bool FAABoardMessagesTest::RunTest(const FString& /*Parameters*/)
	{
		FBoardWorld Game(*this);
		if (Game.Player == nullptr)
		{
			return false;
		}
		Game.Night->ShowMadeUp(FAANightBook(), FAAOrderBook(), {});
		const FIntPoint Screen(1280, 720);
		TArray<FDrawn> Drawn;
		auto Draw = [&]() { Drawn = DrawBlind(Screen, [&Game](FAAHudPainter& Painter) { AAGameWindows::DrawStatusPanel(*Game.Player, Painter); }); };
		for (const TCHAR* Word : { TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four") })
		{
			Game.Night->Say(FText::FromString(Word));
		}
		Draw();
		TestTrue(TEXT("The last three show"), !Says(Drawn, TEXT("One")) && Says(Drawn, TEXT("Two")) && Says(Drawn, TEXT("Three")) && Says(Drawn, TEXT("Four")));
		TestTrue(TEXT("Without an order there is no line for one"), !Says(Drawn, TEXT(" of ")));
		Game.World.Tick(60 * 12, 1.0f / 60.0f);
		Draw();
		TestFalse(TEXT("After twelve seconds they are gone"), Says(Drawn, TEXT("Four")));
		TestEqual(TEXT("But they are kept"), Game.Night->GetMessages().Num(), 4);

		// The build menu lies over them: their time stands still, for one said before and for one said meanwhile.
		AAAHUD* Hud = Cast<AAAHUD>(Game.Player->GetHUD());
		if (!TestNotNull(TEXT("The HUD"), Hud))
		{
			return false;
		}
		auto DrawScreen = [&]() { Drawn = DrawBlind(Screen, [Hud](FAAHudPainter& Painter) { Hud->DrawAll(Painter); }); };
		Game.Night->Say(FText::FromString(TEXT("Before the menu")));
		Game.World.Tick(60 * 5, 1.0f / 60.0f);
		DrawScreen();
		TestTrue(TEXT("It shows"), Says(Drawn, TEXT("Before the menu")));
		Game.Player->GetWindows().Open(AAGameWindows::MakeBuildMenu(*Game.Player));
		DrawScreen();
		TestFalse(TEXT("Not beside the build menu"), Says(Drawn, TEXT("Before the menu")));
		Game.Night->Say(FText::FromString(TEXT("During the menu")));
		Game.World.Tick(60 * 30, 1.0f / 60.0f);
		DrawScreen();
		Game.Player->GetWindows().Close();
		DrawScreen();
		TestTrue(TEXT("Half a minute later both are there"), Says(Drawn, TEXT("Before the menu")) && Says(Drawn, TEXT("During the menu")));
		Game.World.Tick(60 * 6, 1.0f / 60.0f);
		DrawScreen();
		TestTrue(TEXT("The first one has had its time"), !Says(Drawn, TEXT("Before the menu")) && Says(Drawn, TEXT("During the menu")));
		Game.World.Tick(60 * 6, 1.0f / 60.0f);
		DrawScreen();
		TestFalse(TEXT("And then the second"), Says(Drawn, TEXT("During the menu")));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardArrivalTest, "AboveAmbient.Night.Board.TwoMessagesAtOnceAreReadInTurn", AATests::Flags)
	bool FAABoardArrivalTest::RunTest(const FString& /*Parameters*/)
	{
		// The arrival brings two at once. The second has to stay until both can have been read.
		FBoardWorld Game(*this);
		if (Game.Player == nullptr)
		{
			return false;
		}
		Game.Night->ShowMadeUp(FAANightBook(), FAAOrderBook(), {});
		for (const FIntPoint& Screen : Screens)
		{
			TArray<FDrawn> Drawn;
			auto Draw = [&]() { Drawn = DrawBlind(Screen, [&Game](FAAHudPainter& Painter) { AAGameWindows::DrawStatusPanel(*Game.Player, Painter); }); };
			const FString First = FString::ChrN(20, TEXT('m')) + TEXT(" ") + FString::ChrN(109, TEXT('i'));   // 130 letters: 10 seconds to read
			const FString Second = FString::ChrN(20, TEXT('n')) + TEXT(" ") + FString::ChrN(174, TEXT('l'));  // 195: 15 seconds
			Game.Night->Say(FText::FromString(First));
			Game.Night->Say(FText::FromString(Second));
			Draw();
			TestTrue(TEXT("Both show"), Says(Drawn, TEXT("mmm")) && Says(Drawn, TEXT("nnn")));
			Game.World.Tick(60 * 17, 1.0f / 60.0f);
			Draw();
			TestTrue(TEXT("After 17 seconds"), Says(Drawn, TEXT("mmm")) && Says(Drawn, TEXT("nnn")));
			Game.World.Tick(60 * 15, 1.0f / 60.0f);
			Draw();
			TestTrue(TEXT("After 32 only the second"), !Says(Drawn, TEXT("mmm")) && Says(Drawn, TEXT("nnn")));
			Game.World.Tick(60 * 2, 1.0f / 60.0f);
			Draw();
			TestFalse(TEXT("After 34 none"), Says(Drawn, TEXT("nnn")));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAABoardWordsTest, "AboveAmbient.Night.Board.Words", AATests::Flags)
	bool FAABoardWordsTest::RunTest(const FString& /*Parameters*/)
	{
		const FAAHudPainter Painter(1920.0, 1080.0);
		const FText Text = FText::FromString(TEXT("Press: down to 62 % at 01:50, too cold at -21 \u00B0C, with 600 kg timber, 1,200 kg ore and 3 frames"));
		for (double Wide = 60.0; Wide < 900.0; Wide += 7.0)
		{
			TArray<FString> Lines;
			for (const FText& Line : AANightPanel::BreakLines(Painter, Text, 20.0, Wide))
			{
				Lines.Add(Line.ToString());
				if (Line.ToString().StartsWith(TEXT("%")) || Line.ToString().StartsWith(TEXT("\u00B0C")) || Line.ToString().StartsWith(TEXT("kg")) || Line.ToString().StartsWith(TEXT("frames")))
				{
					AddError(FString::Printf(TEXT("A unit alone at the start of a line, %.0f wide"), Wide));
				}
			}
			TestEqual(TEXT("Nothing is lost"), FString::Join(Lines, TEXT(" ")), Text.ToString());
		}
		TestEqual(TEXT("No text, no lines"), AANightPanel::BreakLines(Painter, FText::GetEmpty(), 20.0, 100.0).Num(), 0);
		TestEqual(TEXT("A number at the very end"), AANightPanel::BreakLines(Painter, FText::FromString(TEXT("Night 3")), 20.0, 500.0).Num(), 1);

		// The three numbers: red only when it can't be made good any more.
		FAANightResult Night;
		Night.SoFarHours = 1.0;
		Night.IronShare = 0.7;
		TArray<AANightPanel::FScore> Scores = AANightPanel::ScoresOf(Night);
		TestTrue(TEXT("18 minutes without iron can still pass"), Scores[0].Color == FAAHudPainter::Ink());
		Night.IronShare = 0.5;
		TestTrue(TEXT("30 minutes can't"), AANightPanel::ScoresOf(Night)[0].Color == FAAHudPainter::Hot());
		Night.Frames = 3;
		Scores = AANightPanel::ScoresOf(Night);
		TestTrue(TEXT("Three frames are three frames"), Scores[1].Color == FAAHudPainter::Good());
		TestEqual(TEXT("No machine, no slowest"), Scores[2].Value.ToString(), TEXT("none"));

		FAAOrder Order;
		TestTrue(TEXT("An order for nothing has no count"), AANightPanel::CountOf(Order).IsEmpty() && AANightPanel::ShareOf(Order) == 0.0);
		Order.Want = { { TEXT("iron_bloom"), 1.0 } };
		TestEqual(TEXT("One thing by its name"), AANightPanel::CountOf(Order).ToString(), TEXT("0 of 1 bloom"));
		Order.Want = { { TEXT("frame"), 10.0 } };
		Order.Have = { { TEXT("frame"), 6.0 } };
		TestEqual(TEXT("Several"), AANightPanel::CountOf(Order).ToString(), TEXT("6 of 10"));
		TestEqual(TEXT("The share"), AANightPanel::ShareOf(Order), 0.6);
		return true;
	}
}

#endif
