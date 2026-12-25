#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAFastTime.h"
#include "AAGameSettings.h"
#include "AAGameWindows.h"
#include "AAHUD.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AAMachineModels.h"
#include "AANightPanel.h"
#include "AANightRules.h"
#include "AANightScenes.h"
#include "AANightSubsystem.h"
#include "AAOrders.h"
#include "AAPanels.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AASaveSubsystem.h"
#include "AAShowView.h"
#include "AAThermalVisorComponent.h"
#include "AATimeOfDaySubsystem.h"
#include "Algo/AnyOf.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputMappingContext.h"

#include <limits>

// The machine and store windows, the room panel, fast time and the HUD as a whole. What a panel says is tested
// as text; how it is laid out with a painter that writes down what it is asked to draw, on every common shape of screen.

namespace AAPanelTests
{
	using namespace AAPanels;

	const FIntPoint Screens[] = { FIntPoint(1280, 720), FIntPoint(1280, 800), FIntPoint(1728, 1080), FIntPoint(1920, 1080), FIntPoint(2560, 1440), FIntPoint(3440, 1440), FIntPoint(3840, 2160),
		FIntPoint(7680, 2160), FIntPoint(1280, 1024), FIntPoint(1024, 768) };

	/** A machine with the temperatures of Data/machines.json. */
	FAAMachineView View(EAAPieceType Type, EAAWork Work, double Felt = 10.0, double Speed = 1.0)
	{
		FAAMachineView Result;
		Result.Type = Type;
		Result.Work = Work;
		Result.FeltCelsius = Felt;
		Result.Speed = Speed;
		Result.bHasLimits = FuelsOf(Type).Num() == 0;
		if (Result.bHasLimits)
		{
			Result.SlowColdCelsius = -5.0;
			Result.StopColdCelsius = -20.0;
			Result.RestartColdCelsius = -15.0;
			Result.SlowHotCelsius = 70.0;
			Result.StopHotCelsius = 90.0;
			Result.RestartHotCelsius = 50.0;
		}
		// What the bridge says once its fuel is gone; a test may take that away later.
		Result.WouldBurn = FuelsOf(Type).FilterByPredicate([](FName Fuel) { return Fuel != TEXT("coal"); });
		return Result;
	}

	/** Checks what a painter was asked to draw: all of it on the screen, no text too small, no text over another. */
	void CheckMarks(FAutomationTestBase& Test, const FAAHudPainter& Painter, const FString& What)
	{
		const TArray<FAAHudPainter::FMark>& Marks = Painter.GetMarks();
		const FBox2D Screen(FVector2D(0.0, 0.0), FVector2D(Painter.Width(), Painter.Height()));
		TArray<const FAAHudPainter::FMark*> Texts;
		int32 Wrong = 0;
		for (const FAAHudPainter::FMark& Mark : Marks)
		{
			const bool bInside = Mark.Area.Min.X >= -0.51 && Mark.Area.Min.Y >= -0.51 && Mark.Area.Max.X <= Screen.Max.X + 0.51 && Mark.Area.Max.Y <= Screen.Max.Y + 0.51;
			if (!bInside && ++Wrong < 5)
			{
				Test.AddError(FString::Printf(TEXT("%s: outside the screen: '%s' at %s"), *What, *Mark.Text, *Mark.Area.ToString()));
			}
			if (Mark.Text.IsEmpty())
			{
				continue;
			}
			if (Mark.TextSize < 15.0 && ++Wrong < 5)
			{
				Test.AddError(FString::Printf(TEXT("%s: text below 15: '%s' is %.1f"), *What, *Mark.Text, Mark.TextSize));
			}
			for (const FAAHudPainter::FMark* Other : Texts)
			{
				// A line of text reaches a little above and below its letters: only the middles must keep apart.
				const FBox2D A(Mark.Area.Min + FVector2D(1.0, Mark.Area.GetSize().Y * 0.22), Mark.Area.Max - FVector2D(1.0, Mark.Area.GetSize().Y * 0.22));
				const FBox2D B(Other->Area.Min + FVector2D(1.0, Other->Area.GetSize().Y * 0.22), Other->Area.Max - FVector2D(1.0, Other->Area.GetSize().Y * 0.22));
				if (A.Intersect(B) && ++Wrong < 5)
				{
					Test.AddError(FString::Printf(TEXT("%s: '%s' lies over '%s'"), *What, *Mark.Text, *Other->Text));
				}
			}
			Texts.Add(&Mark);
		}
		Test.TestEqual(What + TEXT(": nothing outside, too small or over another"), Wrong, 0);
	}

	/** Where a text was drawn; the middle of its area. */
	bool FindText(const FAAHudPainter& Painter, const FString& Text, FVector2D& OutMiddle)
	{
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			if (Mark.Text == Text)
			{
				OutMiddle = Mark.Area.GetCenter();
				return true;
			}
		}
		return false;
	}

	bool Shows(const FAAHudPainter& Painter, const FString& Text)
	{
		return Painter.GetMarks().ContainsByPredicate([&Text](const FAAHudPainter::FMark& Mark) { return Mark.Text.Contains(Text); });
	}

	/** A world with a floor and a player who stands at the origin and looks along +X. */
	struct FStage
	{
		AATests::FTestWorld World;
		AAAPlayerController* Player = nullptr;
		AAAPlayerCharacter* Avatar = nullptr;
		UAABuildSubsystem* Build = nullptr;
		UAAHeatBridgeSubsystem* Heat = nullptr;

		bool Begin(FAutomationTestBase& Test)
		{
			FString Error;
			Player = Cast<AAAPlayerController>(World.LogInPlayer(Error));
			Avatar = Player ? Cast<AAAPlayerCharacter>(Player->GetPawn()) : nullptr;
			Build = World->GetSubsystem<UAABuildSubsystem>();
			Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
			if (!Test.TestTrue(TEXT("a player, the build system and the bridge ") + Error, Player && Avatar && Build && Heat))
			{
				return false;
			}
			Avatar->SetActorLocation(FVector(0.0, 0.0, 95.0));
			Player->SetControlRotation(FRotator::ZeroRotator);
			World.Tick(30);
			return true;
		}

		int32 Place(EAAPieceType Type, const FIntVector& At) { return Build->PlacePiece(FAAPiece(Type, At)); }
		/** Turns the player's eyes to a place, in grid metres. */
		void LookAt(const FVector& Place)
		{
			FVector Eye;
			FVector Unused;
			Avatar->GetAim(Eye, Unused);
			Player->SetControlRotation((AABuild::GridToWorld(Place) - Eye).Rotation());
			World.Tick(3);
		}
		void Press(const FKey& Key)
		{
			Player->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f));
			World.Tick(2);
			Player->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.0f));
			World.Tick(2);
		}
		/** Draws the open window, as the HUD does every frame. */
		FAAHudPainter Draw()
		{
			FAAHudPainter Painter(1920.0, 1080.0);
			Player->GetWindows().Draw(Painter);
			return Painter;
		}
		TArray<FName> RecipesOfMachine(int32 Id) const
		{
			FAAMachineView Seen;
			Heat->GetMachineView(Id, Seen);
			return Seen.Recipes;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelNumbersTest, "AboveAmbient.Panels.NumbersRead", AATests::Flags)
bool FAAPanelNumbersTest::RunTest(const FString& Parameters)
{
	using namespace AAPanels;
	TestEqual(TEXT("cold"), Degrees(-14.4).ToString(), FString(TEXT("-14 °C")));
	TestEqual(TEXT("thousands"), Degrees(1150.0).ToString(), FString(TEXT("1,150 °C")));
	TestEqual(TEXT("never -0"), Degrees(-0.3).ToString(), FString(TEXT("0 °C")));
	TestEqual(TEXT("far from the limit: whole degrees"), DegreesShortOf(-14.4, -20.0).ToString(), FString(TEXT("-14 °C")));
	TestEqual(TEXT("not there yet, and it says so"), DegreesShortOf(-19.7, -20.0).ToString(), FString(TEXT("-19.7 °C")));
	TestEqual(TEXT("a hair short is still short"), DegreesShortOf(-19.998, -20.0).ToString(), FString(TEXT("-19.9 °C")));
	TestEqual(TEXT("the same from below"), DegreesShortOf(89.996, 90.0).ToString(), FString(TEXT("89.9 °C")));
	TestEqual(TEXT("at the limit"), DegreesShortOf(90.0, 90.0).ToString(), FString(TEXT("90 °C")));
	TestEqual(TEXT("rounded down"), Percent(0.799).ToString(), FString(TEXT("79 %")));
	TestEqual(TEXT("all of it"), Percent(1.0).ToString(), FString(TEXT("100 %")));
	TestEqual(TEXT("0.58 is 58 and not 57"), Percent(0.58).ToString(), FString(TEXT("58 %")));
	TestEqual(TEXT("a little is not nothing"), Percent(0.002).ToString(), FString(TEXT("1 %")));
	TestEqual(TEXT("nothing"), Percent(0.0).ToString(), FString(TEXT("0 %")));
	TestEqual(TEXT("no number"), Percent(std::numeric_limits<double>::quiet_NaN()).ToString(), FString(TEXT("0 %")));
	TestEqual(TEXT("small power"), Kilowatts(0.84).ToString(), FString(TEXT("0.8 kW")));
	TestEqual(TEXT("power"), Kilowatts(34.4).ToString(), FString(TEXT("34 kW")));
	TestEqual(TEXT("just under ten"), Kilowatts(9.96).ToString(), FString(TEXT("10 kW")));
	TestEqual(TEXT("in"), Kilowatts(3.0, true).ToString(), FString(TEXT("+3.0 kW")));
	TestEqual(TEXT("out"), Kilowatts(-12.6, true).ToString(), FString(TEXT("-13 kW")));
	TestEqual(TEXT("neither"), Kilowatts(-0.01, true).ToString(), FString(TEXT("0.0 kW")));
	TestEqual(TEXT("clock over midnight"), ClockText(25.5).ToString(), FString(TEXT("01:30")));
	TestEqual(TEXT("a second of the sim is 36 of the clock"), ClockHours(100.0), 1.0, 1.0e-9);
	TestEqual(TEXT("5 kg in its minute are 8.3 in an hour of the clock"), PerClockHour(5.0), 25.0 / 3.0, 1.0e-9);
	TestEqual(TEXT("minutes"), ClockSpan(0.2).ToString(), FString(TEXT("12 min")));
	TestEqual(TEXT("never none"), ClockSpan(0.001).ToString(), FString(TEXT("1 min")));
	TestEqual(TEXT("hours and minutes"), ClockSpan(2.4).ToString(), FString(TEXT("2 h 24 min")));
	TestEqual(TEXT("whole hours"), ClockSpan(3.0).ToString(), FString(TEXT("3 h")));
	TestEqual(TEXT("59.6 minutes are an hour"), ClockSpan(59.6 / 60.0).ToString(), FString(TEXT("1 h")));
	TestEqual(TEXT("many hours: no minutes"), ClockSpan(16.7).ToString(), FString(TEXT("17 h")));
	TestEqual(TEXT("days"), ClockSpan(60.0).ToString(), FString(TEXT("2.5 days")));
	TestEqual(TEXT("no number"), ClockSpan(std::numeric_limits<double>::quiet_NaN()).ToString(), FString(TEXT("1 min")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelBatchesTest, "AboveAmbient.Panels.OneBatchTwoBatches", AATests::Flags)
bool FAAPanelBatchesTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	AATests::FTestWorld World;
	FMachineScene Scene;
	if (!TestTrue(TEXT("a press"), AAShowView::MakeMachine(*World.Get(), TEXT("Press"), Scene)))
	{
		return false;
	}
	// Whatever language the PC speaks: Korean has no plural, and there the window once said "1 batches".
	FInternationalization::FCultureStateSnapshot Before;
	FInternationalization::Get().BackupCultureState(Before);
	for (const TCHAR* Culture : { TEXT("ko-KR"), TEXT("en-US"), TEXT("de-DE") })
	{
		TestTrue(FString(Culture) + TEXT(" can be set"), FInternationalization::Get().SetCurrentLanguageAndLocale(Culture));
		for (const TPair<int64, const TCHAR*>& Case : { TPair<int64, const TCHAR*>(0, TEXT("0 batches done")), TPair<int64, const TCHAR*>(1, TEXT("1 batch done")), TPair<int64, const TCHAR*>(2, TEXT("2 batches done")) })
		{
			Scene.View.BatchesDone = Case.Key;
			Scene.View.Inside = FAAGoods();
			FAAHudPainter Painter(1920.0, 1080.0);
			TArray<FButton> Buttons;
			DrawMachine(Painter, Scene, FVector2D::ZeroVector, Buttons);
			TestTrue(FString::Printf(TEXT("%s: '%s'"), Culture, Case.Value), Painter.GetMarks().ContainsByPredicate([&Case](const FAAHudPainter::FMark& Mark) { return Mark.Text == Case.Value; }));
		}
	}
	FInternationalization::Get().RestoreCultureState(Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelReasonsTest, "AboveAmbient.Panels.ReasonLineNamesTheNumber", AATests::Flags)
bool FAAPanelReasonsTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	auto Says = [this](const FAAMachineView& View, const TCHAR* Line)
	{
		TestEqual(Line, WorkLine(View).ToString(), FString(Line));
	};
	Says(View(EAAPieceType::Press, EAAWork::Working), TEXT("Works at full speed."));
	Says(View(EAAPieceType::Press, EAAWork::Working, -14.0, 0.4), TEXT("Too cold: -14 °C. Stops at -20 °C."));
	Says(View(EAAPieceType::Press, EAAWork::Working, -19.8, 0.013), TEXT("Too cold: -19.8 °C. Stops at -20 °C."));
	// Just past the limit of full speed: "Too cold: -5 °C" beside a scale that says full speed from -5 °C reads like a fault.
	Says(View(EAAPieceType::Crusher, EAAWork::Working, -5.3, 0.98), TEXT("Too cold: -5.3 °C. Stops at -20 °C."));
	Says(View(EAAPieceType::Crusher, EAAWork::Working, -5.08, 0.99), TEXT("Too cold: -5.1 °C. Stops at -20 °C."));
	Says(View(EAAPieceType::Crusher, EAAWork::Working, 70.4, 0.98), TEXT("Too hot: 70.4 °C. Stops at 90 °C."));
	for (const double Felt : { -21.0, -20.2, -19.9, -14.0, -5.4, -5.04, -5.0, -4.96, -4.5, 20.0, 69.96, 70.0, 70.02, 89.98, 90.3 })
	{
		// The marker of the scale: the number says on which side of every limit it stands, as the marker does.
		const FAAMachineView Near = View(EAAPieceType::Press, EAAWork::Working, Felt, 0.9);
		const double Read = FCString::Atod(*FeltText(Near).ToString());
		for (const double Limit : { Near.StopColdCelsius, Near.SlowColdCelsius, Near.SlowHotCelsius, Near.StopHotCelsius })
		{
			TestEqual(FString::Printf(TEXT("%.2f is written %s: on its side of %.0f"), Felt, *FeltText(Near).ToString(), Limit), FMath::Sign(Read - Limit), FMath::Sign(Felt - Limit));
		}
		TestTrue(TEXT("and not far from what it is"), FMath::Abs(Read - Felt) <= 0.5);
	}
	// The state and the number beside it speak of the same speed: "full speed" is 100 %, and nothing else is.
	for (int32 Hundredths = -1999; Hundredths < 9000; ++Hundredths)
	{
		FAAMachineView Near = View(EAAPieceType::Press, EAAWork::Working, Hundredths * 0.01);
		Near.Speed = FMath::Clamp(FMath::Min((Near.FeltCelsius - Near.StopColdCelsius) / (Near.SlowColdCelsius - Near.StopColdCelsius), (Near.StopHotCelsius - Near.FeltCelsius) / (Near.StopHotCelsius - Near.SlowHotCelsius)), 0.0, 1.0);
		const bool bFull = Percent(Near.Speed).ToString() == TEXT("100 %");
		if ((WorkLine(Near).ToString() == TEXT("Works at full speed.")) != bFull || (HeldBack(Near) == EHeldBack::No) != bFull)
		{
			AddError(FString::Printf(TEXT("At %.2f °C it says '%s' beside %s speed"), Near.FeltCelsius, *WorkLine(Near).ToString(), *Percent(Near.Speed).ToString()));
		}
	}

	Says(View(EAAPieceType::Assembler, EAAWork::Working, 78.0, 0.6), TEXT("Too hot: 78 °C. Stops at 90 °C."));
	Says(View(EAAPieceType::Press, EAAWork::TooCold, -21.0, 0.0), TEXT("Stopped by the cold at -21 °C. Runs again at -15 °C."));
	Says(View(EAAPieceType::Press, EAAWork::TooCold, -15.2, 0.0), TEXT("Stopped by the cold at -15.2 °C. Runs again at -15 °C."));
	Says(View(EAAPieceType::Press, EAAWork::TooHot, 92.0, 0.0), TEXT("Stopped by the heat at 92 °C. Runs again at 50 °C."));
	Says(View(EAAPieceType::Bloomery, EAAWork::NoFuel), TEXT("No charcoal."));
	Says(View(EAAPieceType::Kiln, EAAWork::NoFuel), TEXT("No timber or charcoal."));
	FAAMachineView Cold = View(EAAPieceType::Stove, EAAWork::NoFuel);
	Says(Cold, TEXT("No timber or charcoal."));
	Cold.WouldBurn = { TEXT("timber"), TEXT("charcoal"), TEXT("coal") };
	Says(Cold, TEXT("No timber, charcoal or coal."));
	Cold.WouldBurn.Reset();
	Says(Cold, TEXT("No fuel."));
	Says(View(EAAPieceType::Crusher, EAAWork::NoStore), TEXT("No store within 40 m."));
	Says(View(EAAPieceType::Kiln, EAAWork::NoRecipe), TEXT("Nothing chosen to make."));
	Says(View(EAAPieceType::Stove, EAAWork::NoRecipe), TEXT("Not burning."));
	Says(View(EAAPieceType::Stove, EAAWork::Off), TEXT("Switched off."));

	FAAMachineView Waits = View(EAAPieceType::Bloomery, EAAWork::WaitingForGoods);
	Waits.Missing = { { TEXT("crushed_hematite"), 4.0 } };
	Says(Waits, TEXT("Waits for 4 kg crushed ore. Its fire is out."));
	Waits.Missing.Add(TEXT("charcoal"), 12.0);
	Says(Waits, TEXT("Waits for 4 kg crushed ore, 12 kg charcoal. Its fire is out."));
	Waits.Missing = FAAGoods();
	Says(Waits, TEXT("Waits for goods. Its fire is out."));
	Waits = View(EAAPieceType::Press, EAAWork::WaitingForGoods);  // it has no fire
	Waits.Recipes = { TEXT("plate_from_bar"), TEXT("bar_from_bloom") };
	Waits.Missing = { { TEXT("wrought_iron_bar"), 2.0 } };
	Says(Waits, TEXT("Waits for 2 iron bars, or other goods."));

	FAAMachineView Heats = View(EAAPieceType::Bloomery, EAAWork::HeatingUp);
	Heats.HearthCelsius = 640.0;
	Heats.WindowLowCelsius = 1150.0;
	Heats.WindowHighCelsius = 1500.0;
	Says(Heats, TEXT("Heats up: 640 °C of 1,150 °C."));
	Heats.HearthCelsius = 1149.9;
	Says(Heats, TEXT("Heats up: 1,149.9 °C of 1,150 °C."));
	Heats.HearthCelsius = 1600.0;
	Says(Heats, TEXT("Cools down: 1,600 °C. Works below 1,500 °C."));

	FAAMachineView Stove = View(EAAPieceType::Stove, EAAWork::Working);
	Stove.FireKilowatts = 10.0;
	Says(Stove, TEXT("Burns at 10 kW."));

	// Every state has a line of its own and none is empty, whatever the machine.
	for (uint8 Type = 0; Type < static_cast<uint8>(EAAPieceType::Count); ++Type)
	{
		if (AABuild::IsMachine(static_cast<EAAPieceType>(Type)))
		{
			TSet<FString> Lines;
			for (uint8 Work = 0; Work <= static_cast<uint8>(EAAWork::Off); ++Work)
			{
				Lines.Add(WorkLine(View(static_cast<EAAPieceType>(Type), static_cast<EAAWork>(Work))).ToString());
			}
			TestEqual(FString(AABuild::TypeId(static_cast<EAAPieceType>(Type))) + TEXT(": nine states, nine lines"), Lines.Num(), 9);
			TestFalse(TEXT("a purpose"), Purpose(static_cast<EAAPieceType>(Type)).IsEmpty());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelLayoutTest, "AboveAmbient.Panels.EveryViewFitsEveryScreen", AATests::Flags)
bool FAAPanelLayoutTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	AATests::FTestWorld World(false);
	for (const FString& Name : AAShowView::Names())
	{
		for (const FIntPoint& Screen : Screens)
		{
			FAAHudPainter Painter(Screen.X, Screen.Y);
			FMachineScene Machine;
			FStoreScene Store;
			TArray<FButton> Buttons;
			FBox2D Area(ForceInit);
			if (AAShowView::MakeMachine(*World.Get(), Name, Machine))
			{
				Area = DrawMachine(Painter, Machine, FVector2D(960.0, 600.0), Buttons);
				TestEqual(Name + TEXT(": a button for each choice and one for the switch"), Buttons.Num(), ChoicesOf(Machine).Num() + 1);
				TestTrue(Name + TEXT(": says what it does"), Shows(Painter, WorkLine(Machine.View).ToString()));
			}
			else if (AAShowView::MakeStore(*World.Get(), Name, Store))
			{
				Area = DrawStore(Painter, Store);
			}
			else
			{
				continue;  // a room: see RoomShowsWhereTheHeatGoes
			}
			const FString What = FString::Printf(TEXT("%s at %d x %d"), *Name, Screen.X, Screen.Y);
			TestTrue(What + TEXT(": something is drawn"), Painter.GetMarks().Num() > 10);
			CheckMarks(*this, Painter, What);
			for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
			{
				if (!Area.ExpandBy(0.76).IsInside(Mark.Area))
				{
					AddError(FString::Printf(TEXT("%s: '%s' sticks out of the window"), *What, *Mark.Text));
				}
			}
			// The night's panel is top left, the room top right, the tools at the bottom.
			TestTrue(What + TEXT(": leaves room above and below"), Area.Min.Y >= 40.0 && Area.Max.Y <= 960.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelTimeTest, "AboveAmbient.Panels.OnlyTheClocksTime", AATests::Flags)
bool FAAPanelTimeTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	AATests::FTestWorld World(false);
	// "4:00" for four minutes of play, "5 kg a minute": the clock beside it runs 36 times as fast.
	auto CheckTimes = [this](const FAAHudPainter& Painter, const FString& What)
	{
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			for (int32 At = 1; At + 2 < Mark.Text.Len(); ++At)
			{
				if (Mark.Text[At] == TEXT(':') && FChar::IsDigit(Mark.Text[At - 1]) && FChar::IsDigit(Mark.Text[At + 1]))
				{
					TestTrue(What + TEXT(": a time with a colon is one of the clock: ") + Mark.Text, At >= 2 && FChar::IsDigit(Mark.Text[At - 2]) && FChar::IsDigit(Mark.Text[At + 2]));
				}
			}
			TestFalse(What + TEXT(": by the hour, not by the minute: ") + Mark.Text, Mark.Text.Contains(TEXT("a minute")) || Mark.Text.Contains(TEXT("a second")) || Mark.Text.Contains(TEXT("seconds")));
		}
	};
	int32 Left = 0;
	for (const FString& Name : AAShowView::Names())
	{
		for (const FIntPoint& Screen : Screens)
		{
			FAAHudPainter Painter(Screen.X, Screen.Y);
			FMachineScene Machine;
			FStoreScene Store;
			TArray<FButton> Buttons;
			if (AAShowView::MakeStore(*World.Get(), Name, Store))
			{
				DrawStore(Painter, Store);
			}
			else if (AAShowView::MakeMachine(*World.Get(), Name, Machine))
			{
				DrawMachine(Painter, Machine, FVector2D(-1.0, -1.0), Buttons);
				for (const FChoice& Choice : ChoicesOf(Machine))
				{
					FVector2D Where;
					TestTrue(Name + TEXT(": how long a batch of this takes, in full: ") + Choice.Name.ToString(), Choice.BatchSeconds <= 0.0 || FindText(Painter, ClockSpan(ClockHours(Choice.BatchSeconds)).ToString(), Where));
				}
				const FAARecipeView* InHand = Machine.Recipes.FindByPredicate([&Machine](const FAARecipeView& Recipe) { return Recipe.Id == Machine.View.Recipe; });
				if (InHand && Machine.View.Work == EAAWork::Working && Machine.View.Speed > 0.0)
				{
					FVector2D Where;
					const FString Still = ClockSpan(ClockHours(InHand->BatchSeconds * (1.0 - Machine.View.Progress) / Machine.View.Speed)).ToString() + TEXT(" left");
					TestTrue(Name + TEXT(": how long this one still takes, in full: ") + Still, FindText(Painter, Still, Where));
					++Left;
				}
			}
			CheckTimes(Painter, Name);
		}
	}
	TestTrue(FString::Printf(TEXT("Windows with a batch in hand were looked at: %d"), Left), Left >= 20);

	// By hand: the bloomery's batch is 240 s of play, 2 h 24 min of the clock.
	FMachineScene Bloomery;
	if (TestTrue(TEXT("A bloomery at work"), AAShowView::MakeMachine(*World.Get(), TEXT("Bloomery"), Bloomery)))
	{
		FAAHudPainter Painter(1920.0, 1080.0);
		TArray<FButton> Buttons;
		DrawMachine(Painter, Bloomery, FVector2D(-1.0, -1.0), Buttons);
		TestTrue(TEXT("A bloom in 2 h 24 min"), Shows(Painter, TEXT("2 h 24 min")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelHeatTest, "AboveAmbient.Panels.HeatGoesIntoARoomOrTheOpenAir", AATests::Flags)
bool FAAPanelHeatTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	AATests::FTestWorld World(false);
	for (const bool bInRoom : { true, false })
	{
		FMachineScene Kiln;
		if (TestTrue(TEXT("A kiln"), AAShowView::MakeMachine(*World.Get(), TEXT("Kiln"), Kiln)))
		{
			Kiln.View.bInRoom = bInRoom;
			FAAHudPainter Painter(1280.0, 720.0);
			TArray<FButton> Buttons;
			DrawMachine(Painter, Kiln, FVector2D(-1.0, -1.0), Buttons);
			TestTrue(TEXT("With a fire: into the room or the open air, and up the flue"), Shows(Painter, bInRoom ? TEXT("17 kW into the room, 8.5 kW lost up the flue.") : TEXT("17 kW into the open air, 8.5 kW lost up the flue.")));
			Kiln.View.RoomKilowatts = Kiln.View.FlueKilowatts = 0.0;
			FAAHudPainter Cold(1280.0, 720.0);
			DrawMachine(Cold, Kiln, FVector2D(-1.0, -1.0), Buttons);
			TestTrue(TEXT("Without one"), Shows(Cold, bInRoom ? TEXT("0.0 kW into the room.") : TEXT("0.0 kW into the open air.")));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelChoiceTest, "AboveAmbient.Panels.ClicksAndKeysChooseRecipes", AATests::Flags)
bool FAAPanelChoiceTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	const int32 Press = Stage.Place(EAAPieceType::Press, FIntVector(3, -1, 0));
	if (!TestTrue(TEXT("a press in front of the player"), Press != 0))
	{
		return false;
	}
	const TArray<FName> Itself = OwnHabit(EAAPieceType::Press);
	Stage.Heat->SetRecipes(Press, Itself);

	Stage.Press(EKeys::E);
	FAAWindows& Windows = Stage.Player->GetWindows();
	if (!TestTrue(TEXT("E opens its window"), Windows.IsOpen(TEXT("Machine"))))
	{
		return false;
	}
	FAAHudPainter Painter = Stage.Draw();
	TestTrue(TEXT("its name"), Shows(Painter, TEXT("Press")));

	// The rows: by itself, then the three recipes in the order of the data.
	auto Expect = [&](const TCHAR* What, const TArray<FName>& List) { TestTrue(What, Stage.RecipesOfMachine(Press) == List); };
	Stage.Press(EKeys::Two);
	Expect(TEXT("2: iron bars and nothing else"), { TEXT("wrought_iron") });
	TestEqual(TEXT("the number did not reach the build tool"), Stage.Player->GetBuildTool() != nullptr, true);
	Stage.Press(EKeys::NumPadFour);
	Expect(TEXT("4 on the number pad: copper wire"), { TEXT("copper_wire") });
	Stage.Press(EKeys::Nine);
	Expect(TEXT("9: there is no such row"), { TEXT("copper_wire") });
	Stage.Press(EKeys::One);
	Expect(TEXT("1: by itself again, plates before bars before wire"), Itself);

	// The same with the mouse.
	FVector2D At;
	Painter = Stage.Draw();
	if (TestTrue(TEXT("a row for the bars"), FindText(Painter, TEXT("Iron bars"), At)))
	{
		Windows.SetCursor(At);
		Stage.Press(EKeys::LeftMouseButton);
		Expect(TEXT("a click on the bars"), { TEXT("wrought_iron") });
		TestTrue(TEXT("and the window stays"), Windows.IsOpen(TEXT("Machine")));
	}

	// The switch, by key and by mouse.
	auto IsOn = [&]() { FAAMachineView View; Stage.Heat->GetMachineView(Press, View); return View.bOn; };
	TestTrue(TEXT("on at first"), IsOn());
	Stage.Press(EKeys::X);
	TestFalse(TEXT("X switches it off"), IsOn());
	Painter = Stage.Draw();
	if (TestTrue(TEXT("the switch says so"), FindText(Painter, TEXT("Off"), At)))
	{
		Windows.SetCursor(At);
		Stage.Press(EKeys::LeftMouseButton);
		TestTrue(TEXT("a click switches it on"), IsOn());
	}

	// A click on the window beside the buttons does nothing; one beside the window closes it.
	Painter = Stage.Draw();
	FindText(Painter, TEXT("What it makes"), At);
	Windows.SetCursor(At);
	Stage.Press(EKeys::LeftMouseButton);
	TestTrue(TEXT("a click between the buttons"), Windows.IsOpen(TEXT("Machine")));
	Expect(TEXT("changes nothing"), { TEXT("wrought_iron") });
	Windows.SetCursor(FVector2D(30.0, 500.0));
	Stage.Press(EKeys::LeftMouseButton);
	TestFalse(TEXT("a click beside the window closes it"), Windows.IsOpen());

	// Closed: the numbers go to the build tool again and the machine keeps what it was told.
	Stage.Press(EKeys::One);
	Expect(TEXT("nothing reaches a closed window"), { TEXT("wrought_iron") });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelAsksTest, "AboveAmbient.Panels.OnePressThrowsNoBatchAway", AATests::Flags)
bool FAAPanelAsksTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	const AATests::FSimBudget Budget(1000.0f);
	const FName Charcoal(TEXT("charcoal"));
	const FName Bricks(TEXT("bricks"));
	const FName Copper(TEXT("annealed_copper"));
	// By the keys and with the mouse: the same rows, the same questions but for a word, the same rules.
	for (const bool bMouse : { false, true })
	{
		const FString By = bMouse ? TEXT("by a click, ") : TEXT("by a key, ");
		FStage Stage;
		if (!Stage.Begin(*this))
		{
			return false;
		}
		const int32 Store = Stage.Place(EAAPieceType::Store, FIntVector(3, -6, 0));
		const int32 Kiln = Stage.Place(EAAPieceType::Kiln, FIntVector(3, -1, 0));
		FAAWindows& Windows = Stage.Player->GetWindows();
		Stage.Heat->PutGoods(Store, { { TEXT("timber"), 2000.0 }, { TEXT("clay"), 300.0 }, { TEXT("native_copper"), 200.0 } });
		Stage.Heat->SetRecipes(Kiln, { Charcoal });
		auto Seen = [&]() { FAAMachineView View; Stage.Heat->GetMachineView(Kiln, View); return View; };
		auto Makes = [&]() { return Stage.RecipesOfMachine(Kiln); };
		auto Timber = [&]() { return Stage.Heat->CountGoods(Store, TEXT("timber")); };
		/** Goes on until the batch in hand has got so far. Then a frame, as the HUD draws it. */
		auto RunTo = [&](FName Recipe, double Progress)
		{
			int32 Step = 0;
			for (; Step < 6000 && !(Seen().Recipe == Recipe && Seen().Progress >= Progress); ++Step)
			{
				Stage.Heat->AdvanceSim(0.1, true);
			}
			Stage.Draw();
			return TestTrue(FString::Printf(TEXT("%s%s got to %.0f %%"), *By, *Recipe.ToString(), Progress * 100.0), Step < 6000);
		};
		/** Frames in which the window is drawn, as in the game. */
		auto Wait = [&](double Seconds)
		{
			for (int32 Frame = 0; Frame < FMath::CeilToInt32(Seconds * 60.0); ++Frame)
			{
				Stage.World.Tick(1);
				Stage.Draw();
			}
		};
		/** A row, by its number or by a click on its name. */
		auto Pick = [&](int32 Row)
		{
			const FKey Digits[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four };
			const TCHAR* Names[] = { TEXT("Charcoal"), TEXT("Bricks"), TEXT("Quicklime"), TEXT("Soft copper") };
			if (!bMouse)
			{
				Stage.Press(Digits[Row]);
			}
			else
			{
				// The name stands above as well, as the batch in hand: the row is the last that has it.
				const FAAHudPainter Painter = Stage.Draw();
				for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
				{
					if (Mark.Text == Names[Row])
					{
						Windows.SetCursor(Mark.Area.GetCenter());
					}
				}
				Stage.Press(EKeys::LeftMouseButton);
			}
			Stage.Draw();
		};
		/** The question that stands in the window, empty for none. */
		auto Question = [&]()
		{
			const FAAHudPainter Painter = Stage.Draw();
			const FAAHudPainter::FMark* Mark = Painter.GetMarks().FindByPredicate([](const FAAHudPainter::FMark& One) { return One.Text.Contains(TEXT(" and gives back ")); });
			return Mark ? Mark->Text : FString();
		};
		auto Asks = [&](const TCHAR* Number, const TCHAR* Rest)
		{
			return (bMouse ? FString(TEXT("Another click")) : FString(Number) + TEXT(" again")) + Rest;
		};

		// Player 8: charcoal at 90 %, and 4 for soft copper. Nothing happens yet but that the row says what would.
		RunTo(Charcoal, 0.9);
		Stage.Press(EKeys::E);
		if (!TestTrue(By + TEXT("E opens its window"), Windows.IsOpen(TEXT("Machine"))))
		{
			return false;
		}
		TestTrue(By + TEXT("no question before one chooses"), Question().IsEmpty());
		double Before = Timber();
		int64 Done = Seen().BatchesDone;
		Pick(3);
		TestTrue(By + TEXT("the batch goes on"), Makes() == TArray<FName>{ Charcoal } && Seen().Recipe == Charcoal && Seen().Progress >= 0.9 && Seen().BatchesDone == Done && Timber() <= Before);
		TestEqual(By + TEXT("the row says it"), Question(), Asks(TEXT("4"), TEXT(" stops the charcoal at 90 % and gives back 100 kg timber.")));
		TestTrue(By + TEXT("the window is still open, and no tool in the hand"), Windows.IsOpen(TEXT("Machine")) && Stage.Player->GetBuildTool()->GetSlot() == 0);
		// The other half of a double click: nobody has read it yet.
		Pick(3);
		TestTrue(By + TEXT("twice in a tenth of a second is one press"), Makes() == TArray<FName>{ Charcoal } && Seen().Recipe == Charcoal && !Question().IsEmpty());
		Wait(0.4);
		Before = Timber();
		Pick(3);
		TestTrue(By + TEXT("the second one does it"), Makes() == TArray<FName>{ Copper } && Seen().Recipe != Charcoal && Seen().BatchesDone == Done && Question().IsEmpty());
		TestEqual(By + TEXT("and the timber is back"), Timber(), Before + 100.0, 0.5);

		// It waits for eight seconds, and then forgets.
		RunTo(Copper, 0.5);
		Pick(1);
		TestEqual(By + TEXT("another batch, another row"), Question(), Asks(TEXT("2"), TEXT(" stops the soft copper at 50 % and gives back 20 kg copper.")));
		Wait(6.5);
		TestTrue(By + TEXT("after seven seconds it still stands there, with what is done by now"), Question().Contains(TEXT(" stops the soft copper at 5")) && Makes() == TArray<FName>{ Copper });
		Wait(2.0);
		TestTrue(By + TEXT("after nine it is gone, and nothing has happened"), Question().IsEmpty() && Makes() == TArray<FName>{ Copper } && Seen().Recipe == Copper);
		Pick(1);
		TestTrue(By + TEXT("a press after that is a first one again"), !Question().IsEmpty() && Makes() == TArray<FName>{ Copper });

		// Another row takes it away: one that would lose the batch too asks for itself, the one that is chosen asks nothing.
		Wait(0.4);
		Pick(0);
		TestTrue(By + TEXT("now it is the first row's: ") + Question(), Question().StartsWith(Asks(TEXT("1"), TEXT(" stops the soft copper at "))) && Makes() == TArray<FName>{ Copper });
		Wait(0.4);
		Pick(1);
		TestTrue(By + TEXT("and back: a first press again"), Question().StartsWith(Asks(TEXT("2"), TEXT(" stops"))) && Makes() == TArray<FName>{ Copper });
		Wait(0.4);
		Pick(3);
		TestTrue(By + TEXT("the row that is chosen: all stays as it is"), Question().IsEmpty() && Makes() == TArray<FName>{ Copper } && Seen().Recipe == Copper);

		// So does the switch, and shutting the window.
		Pick(1);
		TestFalse(By + TEXT("asked"), Question().IsEmpty());
		Stage.Press(EKeys::X);
		TestTrue(By + TEXT("the switch takes it away, and the batch stays in it"), Question().IsEmpty() && !Seen().bOn && Seen().Recipe == Copper);
		Stage.Press(EKeys::X);
		Pick(1);
		TestFalse(By + TEXT("asked again"), Question().IsEmpty());
		Stage.Press(EKeys::E);
		TestFalse(By + TEXT("shut"), Windows.IsOpen());
		Stage.Press(EKeys::E);
		TestTrue(By + TEXT("and opened: no question left"), Windows.IsOpen(TEXT("Machine")) && Question().IsEmpty());
		Wait(0.4);
		Pick(1);
		TestTrue(By + TEXT("so one press is a first press"), !Question().IsEmpty() && Makes() == TArray<FName>{ Copper });
		Stage.Press(EKeys::X);
		Stage.Press(EKeys::X);

		// Player 7: soft copper at 98 %. The batch is done while the question stands there: nothing is lost any more, and the bricks begin.
		RunTo(Copper, 0.98);
		Done = Seen().BatchesDone;
		const double Bars = Stage.Heat->CountGoods(Store, TEXT("soft_copper"));
		const double Ore = Stage.Heat->CountGoods(Store, TEXT("native_copper"));
		Pick(1);
		TestTrue(By + TEXT("at 98 %: ") + Question(), Question().Contains(TEXT(" stops the soft copper at 98 % and gives back 20 kg copper.")) && Makes() == TArray<FName>{ Copper });
		Wait(2.5);
		TestTrue(By + TEXT("one batch more, and then what was chosen"), Seen().BatchesDone == Done + 1 && Makes() == TArray<FName>{ Bricks } && Question().IsEmpty());
		TestEqual(By + TEXT("its four bars are in the store"), Stage.Heat->CountGoods(Store, TEXT("soft_copper")), Bars + 4.0, 1.0e-3);
		TestEqual(By + TEXT("and no copper was taken for another"), Stage.Heat->CountGoods(Store, TEXT("native_copper")), Ore, 1.0e-3);

		// A batch that has hardly begun: at once, as ever.
		RunTo(Bricks, 0.01);
		TestTrue(By + TEXT("hardly begun"), Seen().Progress < 0.04);
		Pick(3);
		TestTrue(By + TEXT("nothing to ask"), Question().IsEmpty() && Makes() == TArray<FName>{ Copper });
		// Without a batch in hand too: the hearth, still hot from the bricks, cools down first.
		Pick(1);
		RunTo(Bricks, 0.0);
		Pick(3);
		Wait(0.1);
		TestTrue(By + TEXT("too hot for copper: no batch in hand"), Seen().Recipe.IsNone());
		Pick(0);
		TestTrue(By + TEXT("nothing in hand, nothing to ask"), Question().IsEmpty() && Makes() == TArray<FName>{ Charcoal });
	}

	// A press that makes bars and nothing else, told to do as it likes: bars are on that list, so its batch goes on.
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	const int32 Store = Stage.Place(EAAPieceType::Store, FIntVector(3, -6, 0));
	const int32 Press = Stage.Place(EAAPieceType::Press, FIntVector(3, -1, 0));
	Stage.Heat->PutGoods(Store, { { TEXT("iron_bloom"), 9.0 } });
	Stage.Heat->SetRecipes(Press, { TEXT("wrought_iron") });
	FAAMachineView View;
	for (int32 Step = 0; Step < 3000 && !(Stage.Heat->GetMachineView(Press, View) && View.Progress >= 0.5); ++Step)
	{
		Stage.Heat->AdvanceSim(0.1, true);
	}
	Stage.Press(EKeys::E);
	Stage.Draw();
	Stage.Press(EKeys::One);
	Stage.Heat->GetMachineView(Press, View);
	TestTrue(TEXT("By itself: at once, and the bars go on"), View.Recipes == OwnHabit(EAAPieceType::Press) && View.Recipe == TEXT("wrought_iron") && View.Progress >= 0.5);
	Stage.Press(EKeys::Three);
	Stage.Heat->GetMachineView(Press, View);
	TestTrue(TEXT("Plates and rods would lose them: asked"), View.Recipes == OwnHabit(EAAPieceType::Press) && Shows(Stage.Draw(), TEXT("3 again stops the iron bars at 5")) && Shows(Stage.Draw(), TEXT(" % and gives back 1 bloom.")));

	// Whatever is in hand, and whichever way it was asked: the line stands there in full.
	int32 Lines = 0;
	for (const EAAPieceType Type : { EAAPieceType::Kiln, EAAPieceType::Press, EAAPieceType::Assembler })
	{
		FMachineScene Scene;
		Scene.View.Type = Type;
		Scene.View.bOn = true;
		Scene.View.Work = EAAWork::Working;
		Scene.View.Progress = 0.9;
		Scene.Recipes = Stage.Heat->GetRecipesFor(Type);
		for (const FAARecipeView& InHand : Scene.Recipes)
		{
			Scene.View.Recipe = InHand.Id;
			Scene.View.Recipes = { InHand.Id };
			const TArray<FChoice> Choices = ChoicesOf(Scene);
			for (Scene.AskedRow = 0; Scene.AskedRow < Choices.Num(); ++Scene.AskedRow)
			{
				if (!GivesBatchBack(Scene, Choices[Scene.AskedRow]))
				{
					continue;
				}
				for (const bool bClick : { false, true })
				{
					Scene.bAskedByClick = bClick;
					const FString Line = AskedText(Scene, Scene.AskedRow).ToString();
					for (const FVector2D& Screen : { FVector2D(1920.0, 1080.0), FVector2D(1280.0, 720.0), FVector2D(1024.0, 768.0) })
					{
						FAAHudPainter Painter(Screen.X, Screen.Y);
						TArray<FButton> Buttons;
						DrawMachine(Painter, Scene, FVector2D(-1.0, -1.0), Buttons);
						FVector2D Where;
						TestTrue(FString::Printf(TEXT("in full at %.0f: %s"), Screen.X, *Line), FindText(Painter, Line, Where));
					}
					++Lines;
				}
			}
		}
	}
	TestTrue(TEXT("lines looked at"), Lines >= 2 * (12 + 6 + 2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelClosesTest, "AboveAmbient.Panels.WindowClosesWhenItsMachineIsGone", AATests::Flags)
bool FAAPanelClosesTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	FAAWindows& Windows = Stage.Player->GetWindows();
	const int32 Crusher = Stage.Place(EAAPieceType::Crusher, FIntVector(3, -1, 0));
	Stage.Press(EKeys::E);
	Stage.Draw();
	TestTrue(TEXT("open"), Windows.IsOpen(TEXT("Machine")));
	Stage.Build->RemovePiece(Crusher);
	// Between the removal and the next frame a key and a click still arrive.
	Stage.Press(EKeys::One);
	Windows.Click();
	Stage.Draw();
	TestFalse(TEXT("closed with its machine"), Windows.IsOpen());

	// Walking away: open at 5 m, closed past 6 m.
	const int32 Press = Stage.Place(EAAPieceType::Press, FIntVector(4, -1, 0));
	Stage.Press(EKeys::E);
	Stage.Draw();
	TestTrue(TEXT("open from 4 m"), Windows.IsOpen(TEXT("Machine")));
	Stage.Avatar->SetActorLocation(FVector(-150.0, 0.0, 95.0));
	Stage.Draw();
	TestTrue(TEXT("still open from 5.5 m"), Windows.IsOpen(TEXT("Machine")));
	Stage.Avatar->SetActorLocation(FVector(-260.0, 0.0, 95.0));
	Stage.Draw();
	TestFalse(TEXT("closed from 6.6 m"), Windows.IsOpen());

	// Several of a kind: the second one says so.
	const int32 Second = Stage.Place(EAAPieceType::Press, FIntVector(4, 5, 0));
	TestEqual(TEXT("the first"), MachineName(*Stage.World.Get(), Press).ToString(), FString(TEXT("Press")));
	TestEqual(TEXT("the second"), MachineName(*Stage.World.Get(), Second).ToString(), FString(TEXT("Press 2")));
	TestTrue(TEXT("one that never was"), MachineName(*Stage.World.Get(), 9999).IsEmpty());
	FMachineScene Scene;
	TestFalse(TEXT("and it has no window to show"), GatherMachine(*Stage.World.Get(), 9999, Scene));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelFuelNamesTest, "AboveAmbient.Panels.NamesOnlyFuelsOneCanHave", AATests::Flags)
bool FAAPanelFuelNamesTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	// What one can come by at all: what one arrives with, what the sledge brings, what a machine makes.
	FAAGoods ToBeHad = UAAEconomySubsystem::StartingGoods();
	ToBeHad.Add(UAAEconomySubsystem::SledgeGoods());
	for (int32 Index = 0; Index < static_cast<int32>(EAAPieceType::Count); ++Index)
	{
		for (const FAARecipeView& Recipe : Stage.Heat->GetRecipesFor(static_cast<EAAPieceType>(Index)))
		{
			ToBeHad.Add(Recipe.Out);
		}
	}
	for (const FName Item : AAGoods::AllItems())
	{
		TestEqual(TEXT("can be had: ") + Item.ToString(), Stage.Heat->CanBeHad(Item), ToBeHad.Count(Item) > 0.0);
	}
	TestFalse(TEXT("there is no coal in the game yet"), Stage.Heat->CanBeHad(TEXT("coal")));

	// A stove and a kiln with clay, and nothing to burn.
	const int32 Store = Stage.Place(EAAPieceType::Store, FIntVector(6, -4, 0));
	const int32 Stove = Stage.Place(EAAPieceType::Stove, FIntVector(3, 0, 0));
	const int32 Kiln = Stage.Place(EAAPieceType::Kiln, FIntVector(3, 4, 0));
	Stage.Heat->PutGoods(Store, { { TEXT("clay"), 100.0 } });
	Stage.Heat->SetMachineOn(Stove, true);
	Stage.Heat->SetRecipes(Kiln, { TEXT("bricks") });
	Stage.Heat->AdvanceSim(1.0, true);
	for (const int32 Id : { Stove, Kiln })
	{
		FAAMachineView Seen;
		Stage.Heat->GetMachineView(Id, Seen);
		TestEqual(TEXT("without fuel it names what one can have"), WorkLine(Seen).ToString(), FString(TEXT("No timber or charcoal.")));
	}
	// Coal burns all the same if there is some, and has its line then.
	Stage.Heat->PutGoods(Store, { { TEXT("coal"), 50.0 } });
	Stage.Heat->AdvanceSim(1.0, true);
	FMachineScene Scene;
	TestTrue(TEXT("the stove's window"), GatherMachine(*Stage.World.Get(), Stove, Scene));
	TestTrue(TEXT("it burns"), Scene.View.Work == EAAWork::Working);
	TArray<FButton> Buttons;
	FAAHudPainter Painter(1920.0, 1080.0);
	DrawMachine(Painter, Scene, FVector2D(-1.0, -1.0), Buttons);
	FVector2D Where;
	TestTrue(TEXT("coal is in the list"), FindText(Painter, TEXT("coal"), Where));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelStoreTest, "AboveAmbient.Panels.StoreShowsItsGoods", AATests::Flags)
bool FAAPanelStoreTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	const int32 Store = Stage.Place(EAAPieceType::Store, FIntVector(3, -1, 0));
	Stage.Press(EKeys::E);
	FAAHudPainter Painter = Stage.Draw();
	TestTrue(TEXT("E opens a store"), Stage.Player->GetWindows().IsOpen(TEXT("Machine")));
	TestTrue(TEXT("empty: none of each kind"), Shows(Painter, TEXT("none")));
	TestTrue(TEXT("a store may hold goods"), Stage.Heat->PutGoods(Store, { { TEXT("clay"), 400.0 }, { TEXT("brick"), 27.0 }, { TEXT("coal"), 0.5 } }));
	Painter = Stage.Draw();
	TestTrue(TEXT("400 kg clay"), Shows(Painter, TEXT("400 kg")) && Shows(Painter, TEXT("clay")));
	TestTrue(TEXT("27 bricks"), Shows(Painter, TEXT("27")) && Shows(Painter, TEXT("bricks")));
	TestTrue(TEXT("half a kilogram of coal"), Shows(Painter, TEXT("0.5 kg")));
	TestFalse(TEXT("all of that is good for something"), Shows(Painter, TEXT("nothing uses it")));
	// Slag is left over with every bloom, and lies there. What of all goods nothing takes: no recipe, no fire, no price, no order.
	FAAGoods Everything;
	FAAGoods Takes;
	for (const FName Item : AAGoods::AllItems())
	{
		Everything.Add(Item, 5.0);
	}
	for (int32 Index = 0; Index < static_cast<int32>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		Takes.Add(UAAEconomySubsystem::PriceOf(Type));
		for (const FAARecipeView& Recipe : Stage.Heat->GetRecipesFor(Type))
		{
			Takes.Add(Recipe.In);
		}
		for (const FAAFireView::FFuel& Fuel : Stage.Heat->GetFireOf(Type).Fuels)
		{
			Takes.Add(Fuel.Item, 1.0);
		}
	}
	const TArray<FName> NoUse = NoUseOf(*Stage.World.Get(), Everything);
	for (const FName Item : AAGoods::AllItems())
	{
		TestEqual(TEXT("nothing uses ") + Item.ToString(), NoUse.Contains(Item), Takes.Count(Item) == 0.0 && !FAAOrderBook::AsksFor(Item));
	}
	TestTrue(TEXT("frames are asked for, slag isn't"), FAAOrderBook::AsksFor(TEXT("frame")) && !FAAOrderBook::AsksFor(TEXT("slag")) && NoUse.Contains(TEXT("slag")));
	Stage.Heat->PutGoods(Store, { { TEXT("slag"), 95.0 } });
	Painter = Stage.Draw();
	FVector2D Slag;
	FVector2D Note;
	if (TestTrue(TEXT("95 kg slag, and what it is for"), Shows(Painter, TEXT("95 kg")) && FindText(Painter, TEXT("slag"), Slag) && FindText(Painter, TEXT("nothing uses it yet"), Note)))
	{
		TestTrue(TEXT("right under it"), Note.Y > Slag.Y + 15.0 && Note.Y < Slag.Y + 30.0 && FMath::Abs(Note.X - Slag.X) < 100.0);
	}
	// The sledge comes to one store: the station's, or without a station the first that was placed.
	TestTrue(TEXT("the sledge comes here"), Shows(Painter, *AANightPanel::SledgeText(false).ToString()) && Shows(Painter, TEXT("Every morning at 07:30 the sledge brings 900 kg timber")));
	const int32 Shed = Stage.Place(EAAPieceType::Store, FIntVector(24, 20, 0));
	FStoreScene Other;
	TestTrue(TEXT("another store"), GatherStore(*Stage.World.Get(), Shed, Other));
	FAAHudPainter OtherPainter(1920.0, 1080.0);
	DrawStore(OtherPainter, Other);
	TestTrue(TEXT("doesn't say so"), Shows(OtherPainter, TEXT("Machines that work from it")) && !Shows(OtherPainter, TEXT("sledge")));
	FStoreScene Full;
	AAShowView::MakeStore(*Stage.World.Get(), TEXT("StoreFull"), Full);
	FAAHudPainter Heavy(1920.0, 1080.0);
	DrawStore(Heavy, Full);
	TestTrue(TEXT("very much of everything: in tonnes, and no number cut off"), Shows(Heavy, TEXT("1,235 t")) && Shows(Heavy, TEXT("12,345")) && !Shows(Heavy, TEXT("...")));
	// Pieces are whole things; the part of one that a machine left there is no line in the list.
	FStoreScene Parts;
	Parts.Goods = { { TEXT("iron_bloom"), 0.4 }, { TEXT("wrought_iron_bar"), 3.02 }, { TEXT("frame"), 0.9999999 } };
	FAAHudPainter PartsPainter(1920.0, 1080.0);
	DrawStore(PartsPainter, Parts);
	FVector2D Where;
	TestTrue(TEXT("three bars and a frame, no bloom"), FindText(PartsPainter, TEXT("3"), Where) && FindText(PartsPainter, TEXT("1"), Where) && Shows(PartsPainter, TEXT("iron bars")) && !Shows(PartsPainter, TEXT("bloom")));
	FMachineScene Press;
	if (TestTrue(TEXT("a press"), AAShowView::MakeMachine(*Stage.World.Get(), TEXT("Press"), Press)))
	{
		TArray<FButton> Buttons;
		Press.View.Inside = { { TEXT("wrought_iron_bar"), 1.03 }, { TEXT("iron_bloom"), 0.01 } };
		FAAHudPainter Holds(1920.0, 1080.0);
		DrawMachine(Holds, Press, FVector2D(-1.0, -1.0), Buttons);
		TestTrue(TEXT("in it: one bar"), Shows(Holds, TEXT("38 batches done.  In it: 1 iron bar.")));
		Press.View.Inside = { { TEXT("wrought_iron_bar"), 0.03 } };
		FAAHudPainter Empty(1920.0, 1080.0);
		DrawMachine(Empty, Press, FVector2D(-1.0, -1.0), Buttons);
		TestTrue(TEXT("nothing in it that one could name"), Shows(Empty, TEXT("38 batches done")) && !Shows(Empty, TEXT("In it")));
	}
	FStoreScene Scene;
	TestFalse(TEXT("a machine is no store"), GatherStore(*Stage.World.Get(), Stage.Place(EAAPieceType::Stove, FIntVector(8, 8, 0)), Scene));
	Stage.Build->RemovePiece(Store);
	Stage.Draw();
	TestFalse(TEXT("removed: closed"), Stage.Player->GetWindows().IsOpen());
	return true;
}

namespace AAPanelTests
{
	/** A camera at this place (grid metres) that looks along +X, or back along -X; 90 degrees wide. */
	void SetCamera(FAAHudPainter& Painter, const FVector& Eye, bool bBack = false)
	{
		const double Half = Painter.Width() * 0.5;
		const double Focus = FMath::Min(Half, 960.0);  // a wide screen shows more to the sides, not less above and below
		Painter.SetProjection([Eye, bBack, Half, Focus](const FVector& WorldCm, FVector2D& Out)
		{
			FVector Local = AABuild::WorldToGrid(WorldCm) - Eye;
			if (bBack)
			{
				Local.X = -Local.X;
				Local.Y = -Local.Y;
			}
			if (Local.X < 0.01)
			{
				return false;
			}
			Out = FVector2D(Half + Focus * Local.Y / Local.X, 540.0 - Focus * Local.Z / Local.X);
			return true;
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelRoomTest, "AboveAmbient.Panels.RoomShowsWhereTheHeatGoes", AATests::Flags)
bool FAAPanelRoomTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	for (const FIntPoint& Screen : Screens)
	{
		for (const TCHAR* Name : { TEXT("Room"), TEXT("RoomCold"), TEXT("RoomHall"), TEXT("RoomVent"), TEXT("Outdoors"), TEXT("OutdoorsOpen"), TEXT("OutdoorsOpenFar"), TEXT("UnderRoof"), TEXT("UnderRoofOpen"), TEXT("UnderRoofAhead") })
		{
			FAARoomView View;
			TestTrue(TEXT("a view of that name"), AAShowView::MakeRoom(Name, FIntVector(0, 0, 0), View));
			FAAHudPainter Painter(Screen.X, Screen.Y);
			const FBox2D Area = DrawRoom(Painter, View, 3.4);
			const FString What = FString::Printf(TEXT("%s at %d x %d"), Name, Screen.X, Screen.Y);
			CheckMarks(*this, Painter, What);
			for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
			{
				TestTrue(What + TEXT(": inside its panel: ") + Mark.Text, Area.ExpandBy(0.76).IsInside(Mark.Area));
			}
			// 440 on either side is what the messages in the top middle leave free.
			TestTrue(What + TEXT(": at the right edge and clear of the visor's scale"), Area.Max.X <= Painter.Width() && Area.Min.X >= Painter.Width() - 440.0 && Area.Max.Y <= 320.0);
			TestTrue(What + TEXT(": the temperature"), Shows(Painter, Degrees(View.Celsius).ToString()));
			TestFalse(What + TEXT(": the line about an open room is whole"), View.OpenRoom.Room >= 0 && Shows(Painter, TEXT("...")));
		}
	}

	FAARoomView View;
	AAShowView::MakeRoom(TEXT("Room"), FIntVector::ZeroValue, View);
	FAAHudPainter Painter(1920.0, 1080.0);
	DrawRoom(Painter, View, 0.0);
	TestTrue(TEXT("the air"), Shows(Painter, TEXT("average of 128 m³ of air")));
	TestTrue(TEXT("the numbers"), Shows(Painter, TEXT("+12 kW")) && Shows(Painter, TEXT("-6.1 kW")) && Shows(Painter, TEXT("-1.2 kW")) && Shows(Painter, TEXT("-3.0 kW")));
	TestTrue(TEXT("the openings"), Shows(Painter, TEXT("1 of 2 open")) && !Shows(Painter, TEXT("draught")));
	FAARoomView Vent;
	AAShowView::MakeRoom(TEXT("RoomVent"), FIntVector::ZeroValue, Vent);
	FAAHudPainter Still(1920.0, 1080.0);
	DrawRoom(Still, Vent, 0.0);
	TestTrue(TEXT("a vent in the roof alone: open, and why nothing goes through"), Shows(Still, TEXT("1 of 3 open")) && Shows(Still, TEXT("0.0 kW")) && Shows(Still, TEXT("No draught: nothing is open lower down.")));
	// The bars: one to the right for the machines, three to the left, as long as their numbers.
	TArray<FBox2D> Bars;
	for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
	{
		if (Mark.Text.IsEmpty() && FMath::IsNearlyEqual(Mark.Area.GetSize().Y, 13.0, 0.01))
		{
			Bars.Add(Mark.Area);
		}
	}
	if (TestEqual(TEXT("four bars"), Bars.Num(), 4))
	{
		TestTrue(TEXT("gain to the right, losses to the left of it"), Bars[0].Min.X > Bars[1].Max.X && Bars[0].Min.X > Bars[2].Max.X && Bars[0].Min.X > Bars[3].Max.X);
		TestEqual(TEXT("half the number, half the bar"), Bars[1].GetSize().X / Bars[0].GetSize().X, 6.1 / 12.4, 0.01);
	}

	// Outdoors there is nothing to lose, and under an open roof it says so.
	AAShowView::MakeRoom(TEXT("Outdoors"), FIntVector::ZeroValue, View);
	FAAHudPainter Outside(1920.0, 1080.0);
	DrawRoom(Outside, View, 0.0);
	TestTrue(TEXT("Outdoors"), Shows(Outside, TEXT("Outdoors")) && !Shows(Outside, TEXT("kW")));
	AAShowView::MakeRoom(TEXT("UnderRoof"), FIntVector::ZeroValue, View);
	FAAHudPainter Under(1920.0, 1080.0);
	DrawRoom(Under, View, 3.4);
	TestTrue(TEXT("Not closed in"), Shows(Under, TEXT("Not closed in")) && Shows(Under, TEXT("gap 3 m away")));

	// A room with an open door, seen from outside: one line, and a second one for the others.
	auto Outdoors = [](const TCHAR* Name)
	{
		FAARoomView Open;
		AAShowView::MakeRoom(Name, FIntVector::ZeroValue, Open);
		FAAHudPainter Card(1920.0, 1080.0);
		DrawRoom(Card, Open, 3.4);
		return Card;
	};
	const FAAHudPainter One = Outdoors(TEXT("OutdoorsOpen"));
	TestTrue(TEXT("One room"), Shows(One, TEXT("Outdoors")) && Shows(One, TEXT("A room 12 m away, door open: 47 °C")) && !Shows(One, TEXT("other")));
	const FAAHudPainter Many = Outdoors(TEXT("OutdoorsOpenFar"));
	TestTrue(TEXT("Twelve"), Shows(Many, TEXT("A room 188 m away, door open: 144 °C")) && Shows(Many, TEXT("11 others stand open too")));
	const FAAHudPainter Two = Outdoors(TEXT("UnderRoofOpen"));
	TestTrue(TEXT("Two, from under a roof"), Shows(Two, TEXT("gap 3 m away")) && Shows(Two, TEXT("A room 6 m away, door open: 21 °C")) && Shows(Two, TEXT("1 other stands open too")));
	TestFalse(TEXT("None: no word of it"), Shows(Outside, TEXT("open")) || Shows(Under, TEXT("open")));
	AAShowView::MakeRoom(TEXT("OutdoorsOpen"), FIntVector::ZeroValue, View);
	View.OpenRoom.Metres = 0.1;
	FAAHudPainter Close(1920.0, 1080.0);
	DrawRoom(Close, View, 0.0);
	TestTrue(TEXT("At its wall: a metre, not none"), Shows(Close, TEXT("A room 1 m away, door open")));

	// Numbers a broken sim might give draw something, and nothing outside.
	AAShowView::MakeRoom(TEXT("Room"), FIntVector::ZeroValue, View);
	View.ThroughWalls = -std::numeric_limits<double>::infinity();
	View.ThroughFloor = std::numeric_limits<double>::quiet_NaN();
	FAAHudPainter Broken(1920.0, 1080.0);
	DrawRoom(Broken, View, 0.0);
	CheckMarks(*this, Broken, TEXT("no numbers at all"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelRoomScaleTest, "AboveAmbient.Panels.ALongerBarIsMoreHeat", AATests::Flags)
bool FAAPanelRoomScaleTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	// A shut hut round the player with four stoves in it, lit one after the other. The bar of the machines, held against the
	// number beside it: as long as the scale stays, both grow alike. Before, +14 kW was drawn as long as +26 kW.
	Stage.Heat->SetPaused(true);
	Stage.Build->PlaceSmallHut(FIntVector(0, 0, 0));
	Stage.Build->PlaceSmallHut(FIntVector(0, 16, 0));
	const int32 Store = Stage.Place(EAAPieceType::Store, FIntVector(8, 0, 0));
	Stage.Heat->PutGoods(Store, { { TEXT("timber"), 5000.0 } });
	TArray<int32> Stoves;
	for (const FIntVector& At : { FIntVector(0, 0, 0), FIntVector(3, 0, 0), FIntVector(0, 3, 0), FIntVector(3, 3, 0) })
	{
		Stoves.Add(Stage.Place(EAAPieceType::Stove, At));
	}
	Stage.Heat->SetMachineOn(Stage.Place(EAAPieceType::Stove, FIntVector(0, 16, 0)), true);  // in the other hut
	const FVector Inside(200.0, 200.0, 95.0);
	Stage.Avatar->SetActorLocation(Inside);
	struct FSeen { double Kilowatts = 0.0; double Bar = 0.0; };
	auto Look = [&Stage]()
	{
		Stage.World.Tick(20);  // a third of a second: it is asked for again
		FAAHudPainter Painter(1920.0, 1080.0);
		AAGameWindows::DrawRoomPanel(*Stage.Player, Painter);
		FSeen Seen;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			Seen.Kilowatts = Seen.Kilowatts == 0.0 && Mark.Text.StartsWith(TEXT("+")) ? FCString::Atod(*Mark.Text) : Seen.Kilowatts;
			Seen.Bar = Seen.Bar == 0.0 && Mark.Text.IsEmpty() && FMath::IsNearlyEqual(Mark.Area.GetSize().Y, 13.0, 0.01) ? Mark.Area.GetSize().X : Seen.Bar;
		}
		return Seen;
	};
	TArray<FSeen> Seen;
	for (const int32 Stove : Stoves)
	{
		Stage.Heat->SetMachineOn(Stove, true);
		Stage.Heat->AdvanceSim(120.0, true);
		Seen.Add(Look());
	}
	auto Says = [](const FSeen& One) { return FString::Printf(TEXT("+%g kW as a bar of %.1f"), One.Kilowatts, One.Bar); };
	auto Same = [](const FSeen& A, const FSeen& B) { return A.Bar > 0.0 && B.Bar > 0.0 && FMath::IsNearlyEqual(A.Kilowatts / A.Bar, B.Kilowatts / B.Bar, 0.06 * A.Kilowatts / A.Bar); };
	TestTrue(TEXT("One stove and two: ") + Says(Seen[0]) + TEXT(", ") + Says(Seen[1]), Seen[1].Kilowatts > Seen[0].Kilowatts * 1.5 && Same(Seen[0], Seen[1]));
	TestTrue(TEXT("Four need another scale: ") + Says(Seen[3]), Seen[3].Kilowatts > 30.0 && !Same(Seen[0], Seen[3]) && Seen[3].Bar > 40.0);
	for (int32 Index = 1; Index < Stoves.Num(); ++Index)
	{
		Stage.Heat->SetMachineOn(Stoves[Index], false);
	}
	Stage.Heat->AdvanceSim(600.0, true);
	const FSeen Less = Look();
	TestTrue(TEXT("It keeps that when the heat grows less: ") + Says(Less), Less.Kilowatts < 25.0 && Same(Seen[3], Less));
	Stage.Place(EAAPieceType::Foundation, FIntVector(0, 12, 0));
	const FSeen After = Look();
	TestTrue(TEXT("And when a piece was placed somewhere: ") + Says(After), Same(Seen[3], After));
	Stage.Avatar->SetActorLocation(FVector(-600.0, 200.0, 95.0));
	TestEqual(TEXT("Outdoors there are no bars"), Look().Bar, 0.0);
	Stage.Avatar->SetActorLocation(Inside);
	const FSeen Again = Look();
	TestTrue(TEXT("Who comes in again finds the scale as it was: ") + Says(Again), Same(Seen[3], Again));
	// Eight seconds after the last time it was needed it comes down, once, to what this heat needs.
	FSeen Later = Again;
	int32 Looks = 0;
	for (; Looks < 60 && Same(Seen[3], Later); ++Looks)
	{
		Later = Look();
	}
	TestTrue(FString::Printf(TEXT("After %.1f s with less a smaller scale: "), Looks / 3.0) + Says(Later), Looks >= 19 && Looks <= 25 && Later.Kilowatts < 25.0 && Same(Seen[0], Later));
	for (int32 More = 0; More < 40; ++More)
	{
		Later = Look();
	}
	TestTrue(TEXT("And there it stays: ") + Says(Later), Same(Seen[0], Later));
	Stage.Avatar->SetActorLocation(Inside + FVector(0.0, 1600.0, 0.0));
	const FSeen Other = Look();
	TestTrue(TEXT("Another room has a scale of its own: ") + Says(Other), Other.Kilowatts < 15.0 && Same(Seen[0], Other));

	// The steps are far apart: a scale is no use that changes with every stove.
	FAARoomView View;
	View.Kind = FAARoomView::EKind::Room;
	TArray<double> Steps;
	for (double Kilowatts = 0.1; Kilowatts < 5000.0; Kilowatts *= 1.02)
	{
		View.FromMachines = Kilowatts;
		TestTrue(TEXT("Room for the largest"), FullBarFor(View) >= Kilowatts);
		Steps.AddUnique(FullBarFor(View));
	}
	TestTrue(TEXT("From 30 kW up"), Steps[0] == 30.0 && Steps.Num() == 8);
	for (int32 Index = 1; Index < Steps.Num(); ++Index)
	{
		TestTrue(FString::Printf(TEXT("%g kW after %g"), Steps[Index], Steps[Index - 1]), Steps[Index] >= 2.0 * Steps[Index - 1]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelBarScaleTest, "AboveAmbient.Panels.AnOpenDoorLeavesNoStubsBehind", AATests::Flags)
bool FAAPanelBarScaleTest::RunTest(const FString& Parameters)
{
	using namespace AAPanels;
	/** A card that is looked at: asked four times a second, by made-up flows. */
	struct FCard
	{
		FBarScale Bars;
		double Now = 1000.0;
		double Full = 0.0;
		double ChangedAt = 0.0;
		int32 Changes = 0;
		TArray<TPair<double, double>> Flows;  // when, and how much
		int32 Wrong = 0;

		void Watch(double Seconds, TFunctionRef<double(double)> KilowattsAt)
		{
			for (const double Begin = Now; Now < Begin + Seconds - 1.0e-6; Now += 0.25)
			{
				const double Before = Full;
				const double Kilowatts = KilowattsAt(Now - Begin);
				Full = Bars.Look(Kilowatts, Now);
				Changes += Before != 0.0 && Before != Full ? 1 : 0;
				ChangedAt = Before != Full ? Now : ChangedAt;
				Flows.Add({ Now, Kilowatts });
				// Whatever was before: room for every flow of the last eight seconds, and for no more than those with a tenth to spare.
				double Least = 0.0;
				double Most = 0.0;
				for (int32 Index = Flows.Num() - 1; Index >= 0 && Now - Flows[Index].Key < FBarScale::SecondsKept; --Index)
				{
					Least = FMath::Max(Least, FullBarFor(FMath::Abs(Flows[Index].Value)));
					Most = FMath::Max(Most, FullBarFor(FMath::Abs(Flows[Index].Value) * 1.1));
				}
				Wrong += Full >= Least && Full <= Most ? 0 : 1;
			}
		}
		void Watch(double Seconds, double Kilowatts) { Watch(Seconds, [Kilowatts](double) { return Kilowatts; }); }
	};

	// The second night of a player: 42 kW from the machines, and the door open for two seconds.
	FCard Night;
	Night.Watch(60.0, 42.0);
	TestTrue(TEXT("42 kW: a whole bar is 60 kW"), Night.Full == 60.0 && Night.Changes == 0);
	Night.Watch(0.25, 260.0);
	TestEqual(TEXT("The door opens: at once there is room for its 260 kW"), Night.Full, 300.0);
	Night.Watch(1.75, 260.0);
	const double Shut = Night.Now - 0.25;
	Night.Watch(7.5, 42.0);
	TestEqual(TEXT("Shut: for a while nothing moves"), Night.Full, 300.0);
	Night.Watch(600.0, 42.0);
	TestTrue(FString::Printf(TEXT("%.2f s after it shut 42 kW are no stub any more, and nothing else happens: %d changes"), Night.ChangedAt - Shut, Night.Changes),
		Night.Full == 60.0 && Night.Changes == 2 && FMath::IsNearlyEqual(Night.ChangedAt - Shut, 8.0, 0.26));

	// In and out through the door every six seconds: no break of eight, so nothing moves but once at the end.
	FCard Busy;
	Busy.Watch(10.0, 42.0);
	Busy.Watch(120.0, [](double Seconds) { return FMath::Fmod(Seconds, 6.0) < 1.0 ? 260.0 : 42.0; });
	TestTrue(FString::Printf(TEXT("In and out: %d changes"), Busy.Changes), Busy.Full == 300.0 && Busy.Changes == 1);
	Busy.Watch(20.0, 42.0);
	TestTrue(TEXT("and then it comes down"), Busy.Full == 60.0 && Busy.Changes == 2);

	// It goes to what was needed in the meantime, not to what is needed at the end of it.
	FCard Fades;
	Fades.Watch(1.0, 900.0);
	Fades.Watch(4.0, 100.0);
	Fades.Watch(4.0, 10.0);
	TestEqual(TEXT("900 kW, then 100, then 10: room for the 100"), Fades.Full, 120.0);
	Fades.Watch(4.0, 10.0);
	TestEqual(TEXT("and eight seconds after those for the 10"), Fades.Full, 30.0);

	// Flows that hover about a step, fast and slowly: no flicker.
	for (const double Step : { 30.0, 60.0, 120.0, 300.0 })
	{
		for (const double Period : { 0.5, 3.0, 15.0, 16.0, 20.0, 40.0, 300.0 })
		{
			FCard Hovers;
			Hovers.Watch(900.0, [Step, Period](double Seconds) { return Step * (1.0 + 0.04 * FMath::Sin(Seconds * 2.0 * UE_DOUBLE_PI / Period)); });
			TestTrue(FString::Printf(TEXT("About %.0f kW, up and down in %.1f s: %d changes in a quarter of an hour"), Step, Period, Hovers.Changes), Hovers.Changes <= 1 && Hovers.Wrong == 0);
		}
	}

	// Anything at all.
	FRandomStream Random(4004);
	FCard Any;
	double Kilowatts = 40.0;
	for (int32 Turn = 0; Turn < 4000; ++Turn)
	{
		Kilowatts = Random.FRand() < 0.02 ? FMath::Pow(10.0, Random.FRandRange(0.0f, 3.3f)) : Kilowatts * Random.FRandRange(0.97f, 1.03f);
		Any.Watch(0.25, Kilowatts);
	}
	TestTrue(FString::Printf(TEXT("A thousand seconds of anything: %d changes, %d scales too small or too large"), Any.Changes, Any.Wrong), Any.Changes > 5 && Any.Wrong == 0 && Night.Wrong + Busy.Wrong + Fades.Wrong == 0);

	// After a while in which nobody looked, as behind a window, it is as large as now needed. No number and a clock set back do no harm.
	FCard Away;
	Away.Watch(5.0, 260.0);
	Away.Now += 30.0;
	Away.Flows.Reset();
	Away.Watch(0.25, 42.0);
	TestEqual(TEXT("Looked at again after half a minute"), Away.Full, 60.0);
	TestEqual(TEXT("An hour earlier"), Away.Bars.Look(20.0, Away.Now - 3600.0), 30.0);
	Away.Bars.Reset();
	TestEqual(TEXT("Another room: nothing is left"), Away.Bars.Get(), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelGapTest, "AboveAmbient.Panels.GapIsMarkedInTheWorld", AATests::Flags)
bool FAAPanelGapTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FAARoomView View;
	AAShowView::MakeRoom(TEXT("UnderRoof"), FIntVector::ZeroValue, View);
	const FVector Eye(0.2, 0.5, 1.6);
	for (const FIntPoint& Screen : Screens)
	{
		const FString What = FString::Printf(TEXT("%d x %d"), Screen.X, Screen.Y);
		// Ahead of the player: dots, and four edges with their shadow.
		FAAHudPainter Ahead(Screen.X, Screen.Y);
		SetCamera(Ahead, Eye);
		DrawWayOut(Ahead, View, AABuild::GridToWorld(Eye), FRotator::ZeroRotator);
		TestTrue(What + TEXT(": the way and the gap"), Ahead.GetMarks().Num() > 12);
		CheckMarks(*this, Ahead, What + TEXT(" ahead"));
		// Behind the player: a pointer and nothing else.
		FAAHudPainter Behind(Screen.X, Screen.Y);
		SetCamera(Behind, Eye, /*bBack*/ true);
		DrawWayOut(Behind, View, AABuild::GridToWorld(Eye), FRotator(0.0, 180.0, 0.0));
		TestEqual(What + TEXT(": a pointer to what is behind"), Behind.GetMarks().Num(), 2);
		CheckMarks(*this, Behind, What + TEXT(" behind"));
		if (Behind.GetMarks().Num() == 2)
		{
			// The gap is at +Y, which is to the left when looking back.
			TestTrue(What + TEXT(": to the left"), Behind.GetMarks()[1].Area.GetCenter().X < Behind.Width() * 0.5);
		}
	}
	// Right in the gap, cut by the camera's plane: still nothing outside the screen.
	FAAHudPainter Inside(1920.0, 1080.0);
	const FVector InGap(3.4, 2.9, 0.6);
	SetCamera(Inside, InGap);
	DrawWayOut(Inside, View, AABuild::GridToWorld(InGap), FRotator::ZeroRotator);
	CheckMarks(*this, Inside, TEXT("in the gap"));

	// No way known, a room, outdoors: nothing is marked.
	View.WayOut.Reset();
	FAAHudPainter Nothing(1920.0, 1080.0);
	SetCamera(Nothing, Eye);
	DrawWayOut(Nothing, View, AABuild::GridToWorld(Eye), FRotator::ZeroRotator);
	AAShowView::MakeRoom(TEXT("Room"), FIntVector::ZeroValue, View);
	DrawWayOut(Nothing, View, AABuild::GridToWorld(Eye), FRotator::ZeroRotator);
	TestEqual(TEXT("nothing to mark"), Nothing.GetMarks().Num(), 0);
	return true;
}

namespace AAPanelTests
{
	/** A camera that looks anywhere, as wide as the game's. Eye in grid metres. */
	void SetCamera(FAAHudPainter& Painter, const FVector& Eye, const FRotator& Looking)
	{
		const double Half = Painter.Width() * 0.5;
		const double Focus = FMath::Min(Half, 960.0);
		Painter.SetProjection([Eye, Looking, Half, Focus](const FVector& WorldCm, FVector2D& Out)
		{
			const FVector Local = Looking.UnrotateVector(AABuild::WorldToGrid(WorldCm) - Eye);
			if (Local.X < 0.01)
			{
				return false;
			}
			Out = FVector2D(Half + Focus * Local.Y / Local.X, 540.0 - Focus * Local.Z / Local.X);
			return true;
		});
	}

	/** The word on the outline of the gap with its plate; not valid if there is none. */
	FBox2D WordOnGap(const FAAHudPainter& Painter)
	{
		const TArray<FAAHudPainter::FMark>& Marks = Painter.GetMarks();
		const int32 Index = Marks.IndexOfByPredicate([](const FAAHudPainter::FMark& Mark) { return Mark.Text == TEXT("gap"); });
		return Index > 0 ? Marks[Index - 1].Area + Marks[Index].Area : FBox2D(ForceInit);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelGapWordTest, "AboveAmbient.Panels.TheOutlineOfTheGapSaysWhatItIs", AATests::Flags)
bool FAAPanelGapWordTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FAARoomView Wall;
	AAShowView::MakeRoom(TEXT("UnderRoofAhead"), FIntVector::ZeroValue, Wall);
	FAARoomView Roof = Wall;  // the same over one's head: a roof is missing
	Roof.WayOut = { FIntVector(0, 0, 0), FIntVector(1, 0, 0), FIntVector(2, 0, 0), FIntVector(2, 0, 1), FIntVector(2, 0, 2), FIntVector(2, 0, 3), FIntVector(2, 0, 4) };
	Roof.Gap = FVector(2.5, 0.5, 4.0);
	auto Draw = [](const FAARoomView& View, const FIntPoint& Screen, const FVector& Eye, const FRotator& Looking, bool bWithWord = true)
	{
		FAAHudPainter Painter(Screen.X, Screen.Y);
		SetCamera(Painter, Eye, Looking);
		DrawWayOut(Painter, View, AABuild::GridToWorld(Eye), Looking, bWithWord);
		return Painter;
	};
	auto MiddleOf = [](const FAAHudPainter& Painter, const FVector& Place)
	{
		FVector2D At(-1.0e6, -1.0e6);
		Painter.Project(AABuild::GridToWorld(Place), At);
		return At;
	};

	// Straight ahead: it stands on the middle of the upper edge.
	const FVector Eye(0.5, 0.5, 1.6);
	for (const FIntPoint& Screen : Screens)
	{
		const FAAHudPainter Ahead = Draw(Wall, Screen, Eye, FRotator::ZeroRotator);
		const FBox2D Word = WordOnGap(Ahead);
		const FVector2D Edge = MiddleOf(Ahead, FVector(3.0, 0.5, 1.0));
		TestTrue(FString::Printf(TEXT("%d x %d: on the upper edge at %.0f, %.0f: %s"), Screen.X, Screen.Y, Edge.X, Edge.Y, *Word.ToString()),
			Word.bIsValid && FMath::Abs(Word.GetCenter().X - Edge.X) < 1.5 && Word.Max.Y < Edge.Y && Word.Max.Y > Edge.Y - 10.0);
		const FAAHudPainter Up = Draw(Roof, Screen, Eye, FRotator(40.0, 0.0, 0.0));
		const FBox2D Over = WordOnGap(Up);
		const FVector2D Near = MiddleOf(Up, FVector(2.0, 0.5, 4.0));
		TestTrue(FString::Printf(TEXT("%d x %d: a gap in the roof, its upper edge at %.0f, %.0f: %s"), Screen.X, Screen.Y, Near.X, Near.Y, *Over.ToString()),
			Over.bIsValid && FMath::Abs(Over.GetCenter().X - Near.X) < 1.5 && Over.Max.Y < Near.Y && Over.Max.Y > Near.Y - 10.0);
	}
	const FIntPoint Usual(1920, 1080);
	TestFalse(TEXT("A window is open: no word"), WordOnGap(Draw(Wall, Usual, Eye, FRotator::ZeroRotator, false)).bIsValid);
	TestTrue(TEXT("8 m away"), WordOnGap(Draw(Wall, Usual, FVector(-5.0, 0.5, 1.6), FRotator::ZeroRotator)).bIsValid);
	TestFalse(TEXT("40 m away the outline is too small for it"), WordOnGap(Draw(Wall, Usual, FVector(-37.0, 0.5, 1.6), FRotator::ZeroRotator)).bIsValid);
	TestFalse(TEXT("and along the wall it is too narrow"), WordOnGap(Draw(Wall, Usual, FVector(2.9, -4.0, 1.6), FRotator(0.0, 90.0, 0.0))).bIsValid);
	TestFalse(TEXT("Behind: none"), WordOnGap(Draw(Wall, Usual, Eye, FRotator(0.0, 180.0, 0.0))).bIsValid);

	// From anywhere, looking anywhere: whole, on the outline, and never on the crosshair, the hint under it or a panel.
	FRandomStream Random(188);
	int32 Shown = 0;
	int32 Free = 0;
	int32 Pointed = 0;
	for (int32 Turn = 0; Turn < 20000; ++Turn)
	{
		const FIntPoint Screen = Screens[Random.RandHelper(UE_ARRAY_COUNT(Screens))];
		const bool bRoof = Random.FRand() < 0.3;
		const FAARoomView& View = bRoof ? Roof : Wall;
		const FVector From(Random.FRandRange(-6.0f, 6.0f), Random.FRandRange(-6.0f, 6.0f), 1.6);
		const FRotator Looking = (View.Gap - From).Rotation() + FRotator(Random.FRandRange(-40.0f, 40.0f), Random.FRandRange(-55.0f, 55.0f), 0.0);
		const FAAHudPainter Painter = Draw(View, Screen, From, FRotator(FMath::Clamp(Looking.Pitch, -89.0, 89.0), Looking.Yaw, 0.0));
		const FBox2D Word = WordOnGap(Painter);
		const double Wide = Painter.Width();
		const FBox2D Others[] = {
			FBox2D(FVector2D(Wide * 0.5 - 15.0, 525.0), FVector2D(Wide * 0.5 + 15.0, 555.0)),
			FBox2D(FVector2D(Wide * 0.5 - 195.0, 574.0), FVector2D(Wide * 0.5 + 195.0, 610.0)),
			FBox2D(FVector2D(Wide - CornerMargin - CornerWidth(Wide, 404.0), 0.0), FVector2D(Wide, 158.0)),
			FBox2D(FVector2D(0.0, 0.0), FVector2D(Wide, 118.0)),
			FBox2D(FVector2D(0.0, 0.0), FVector2D(CornerMargin + CornerWidth(Wide, 404.0), 550.0)),
			FBox2D(FVector2D(0.0, 864.0), FVector2D(Wide, 1080.0)),
		};
		auto IsClear = [&Others](const FBox2D& Area) { return !Algo::AnyOf(Others, [&Area](const FBox2D& Other) { return Other.Intersect(Area); }); };
		if (!Word.bIsValid)
		{
			continue;
		}
		++Shown;
		// With the middle of the gap out of sight there is a pointer, too, drawn after the word.
		FBox2D Pointer(ForceInit);
		const TArray<FAAHudPainter::FMark>& Marks = Painter.GetMarks();
		for (int32 Index = Marks.IndexOfByPredicate([](const FAAHudPainter::FMark& Mark) { return Mark.Text == TEXT("gap"); }) + 1; Index < Marks.Num(); ++Index)
		{
			Pointer += Marks[Index].Area;
		}
		Pointed += Pointer.bIsValid ? 1 : 0;
		FBox2D Outline(ForceInit);
		for (const double Side : { -0.5, 0.5 })
		{
			for (const double Up : { -0.5, 0.5 })
			{
				Outline += MiddleOf(Painter, View.Gap + (bRoof ? FVector(Side, Up, 0.0) : FVector(0.0, Side, Up)));
			}
		}
		const bool bWhole = Word.Min.X >= 0.0 && Word.Min.Y >= 0.0 && Word.Max.X <= Wide && Word.Max.Y <= 1080.0;
		// Four units from the edge, and a little more where that is steep: the plate stands upright.
		if (!bWhole || !IsClear(Word) || (Pointer.bIsValid && Pointer.Intersect(Word)) || !Outline.ExpandBy(4.0 + 0.5 * Word.GetSize().X).Intersect(Word) || Outline.GetSize().X < Word.GetSize().X || Outline.GetSize().Y < Word.GetSize().Y - 0.5)
		{
			AddError(FString::Printf(TEXT("%d x %d, from %s looking %s: the word at %s, the outline at %s"), Screen.X, Screen.Y, *From.ToString(), *Painter.GetMarks().Last().Area.ToString(), *Word.ToString(), *Outline.ToString()));
			break;
		}
		Free += FMath::Abs(Word.GetCenter().X - Outline.GetCenter().X) < Outline.GetSize().X * 0.5 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("%d times of 20000 it was there, %d times over or in the outline, %d times beside the pointer"), Shown, Free, Pointed), Shown > 8000 && Free == Shown && Pointed > 200);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelOpenRoomTest, "AboveAmbient.Panels.OutdoorsTellsOfAWarmRoomThatStandsOpen", AATests::Flags)
bool FAAPanelOpenRoomTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	Stage.Heat->SetPaused(true);
	Stage.World->GetSubsystem<UAATimeOfDaySubsystem>()->SetHours(20.0);
	Stage.Heat->AdvanceSim(0.1, false);
	// Huts of 4 x 4 m round the player, each with a stove that gives so much. All doors are shut.
	auto Hut = [&Stage](int32 X, int32 Y, double Watts)
	{
		int32 Door = 0;
		Stage.Build->PlaceSmallHut(FIntVector(X, Y, 0), &Door);
		const int32 Stove = Stage.Place(EAAPieceType::Stove, FIntVector(X + 2, Y + 1, 0));
		Stage.Heat->SetMachineOn(Stove, true);
		Stage.Heat->SetSteadyHeat(Stove, Watts);
		return Door;
	};
	const int32 Near = Hut(8, -2, 5000.0);
	const int32 Far = Hut(-44, -2, 15000.0);
	const int32 Cold = Hut(-2, 8, 0.0);
	Stage.Heat->AdvanceSim(120.0, true);
	auto Celsius = [&Stage](double X, double Y)
	{
		FAARoomView Room;
		Stage.Heat->GetRoomView(AABuild::GridToWorld(FVector(X, Y, 2.0)), Room);
		return Room.Celsius;
	};
	/** What the card says about open rooms, in one: "" if nothing. */
	auto Line = [&Stage]()
	{
		FAAHudPainter Painter(1920.0, 1080.0);
		AAGameWindows::DrawRoomPanel(*Stage.Player, Painter);
		FString Said;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			Said += Mark.Text.Contains(TEXT(" open")) ? (Said.IsEmpty() ? TEXT("") : TEXT(" / ")) + Mark.Text : FString();
		}
		return Said;
	};
	/** The same after a third of a second of the game: the card has asked again. */
	auto Later = [&Stage, &Line]()
	{
		Stage.Heat->AdvanceSim(0.3, true);
		Stage.World.Tick(20);
		return Line();
	};
	/** Whether it says that of the hut there, with its temperature as it is now. */
	auto Names = [this, &Celsius](const TCHAR* What, const FString& Said, double HutX, int32 Metres, const TCHAR* Others = TEXT(""))
	{
		TestEqual(What, Said, FString::Printf(TEXT("A room %d m away, door open: %s%s"), Metres, *Degrees(Celsius(HutX + 1.0, 1.0)).ToString(), Others));
	};
	Stage.Avatar->SetActorLocation(FVector(0.0, 0.0, 95.0));
	TestTrue(FString::Printf(TEXT("Two are warm, one is not: %.1f, %.1f, %.1f C, outdoors %.1f"), Celsius(9.0, 1.0), Celsius(-43.0, 1.0), Celsius(-1.0, 11.0), Stage.Heat->GetAmbientCelsius()),
		Celsius(9.0, 1.0) > 5.0 && Celsius(-43.0, 1.0) > 40.0 && Celsius(-1.0, 11.0) < Stage.Heat->GetAmbientCelsius() + 3.0);
	TestEqual(TEXT("All shut"), Later(), FString());
	Stage.Build->SetDoorOpen(Cold, true);
	TestEqual(TEXT("A cold one stands open: no word"), Later(), FString());
	Stage.Build->SetDoorOpen(Near, true);
	Names(TEXT("A warm one: said at once"), Line(), 8.0, 8);
	Names(TEXT("and it stays"), Later(), 8.0, 8);
	Stage.Build->SetDoorOpen(Near, false);
	TestEqual(TEXT("Shut: gone at once, in the same picture"), Line(), FString());
	TestEqual(TEXT("and it stays away"), Later(), FString());

	// Two at once: the one that loses more, however far away, and that there is another.
	Stage.Build->SetDoorOpen(Near, true);
	Stage.Build->SetDoorOpen(Far, true);
	Stage.Heat->AdvanceSim(1.0, true);
	Names(TEXT("Two"), Later(), -44.0, 40, TEXT(" / 1 other stands open too"));
	Stage.Avatar->SetActorLocation(FVector(-3000.0, 0.0, 95.0));
	Names(TEXT("From nearer by"), Later(), -44.0, 10, TEXT(" / 1 other stands open too"));
	Stage.Build->SetDoorOpen(Far, false);
	Names(TEXT("That one shut: at once the other"), Line(), 8.0, 38);
	Stage.Build->SetDoorOpen(Far, true);

	// Whoever is in a room is told of that one.
	Stage.Avatar->SetActorLocation(FVector(100.0, 1050.0, 95.0));
	TestEqual(TEXT("In the cold hut"), Later(), FString(TEXT("1 of 1 open")));
	// Under a roof that is not closed in one is outdoors, and there it is said.
	Stage.Place(EAAPieceType::Foundation, FIntVector(-4, -16, 0));
	Stage.Place(EAAPieceType::Roof, FIntVector(-4, -16, AABuild::WallHeight));
	Stage.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(-4, -16, 0), 2));
	Stage.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(-4, -16, 0), 1));
	Stage.Avatar->SetActorLocation(FVector(-200.0, -1400.0, 110.0));
	TestTrue(TEXT("Under a mere roof: ") + Later(), Later().Contains(TEXT("door open: ")));
	Stage.Avatar->SetActorLocation(FVector(0.0, 0.0, 95.0));

	// Left open for the night, with the fire out: it goes when the room is hardly warmer than the outdoors, and does not come back.
	Stage.Build->SetDoorOpen(Far, false);
	Stage.Heat->SetSteadyHeat(Stage.Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Stove; })->Id, 0.0);
	int32 Changes = 0;
	FString Before = Later();
	TestFalse(TEXT("Still warm"), Before.IsEmpty());
	for (int32 Turn = 0; Turn < 200; ++Turn)
	{
		Stage.Heat->AdvanceSim(2.0, true);
		const FString Now = Later();
		Changes += Now.IsEmpty() != Before.IsEmpty() ? 1 : 0;
		Before = Now;
	}
	TestTrue(FString::Printf(TEXT("Once cold it is no longer named: %.1f C, outdoors %.1f"), Celsius(9.0, 1.0), Stage.Heat->GetAmbientCelsius()), Before.IsEmpty() && Changes == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelOpenRoomCalmTest, "AboveAmbient.Panels.TheOpenRoomThatIsNamedStaysTheSame", AATests::Flags)
bool FAAPanelOpenRoomCalmTest::RunTest(const FString& Parameters)
{
	using namespace AAPanels;
	FRoomWatch Watch;
	// Number, degrees, air, metres. Outdoors it is -10 C.
	auto Pick = [&Watch](std::initializer_list<FAAOpenRoomView> Rooms)
	{
		FAARoomView View;
		Watch.PickOpenRoom(TArray<FAAOpenRoomView>(Rooms), -10.0, View);
		return View;
	};
	TestTrue(TEXT("None"), Pick({}).OpenRoom.Room == -1);
	FAARoomView View = Pick({ { 1, 20.0, 0.5, 5.0 }, { 2, 30.0, 0.5, 9.0 }, { 3, -8.0, 3.0, 2.0 } });
	TestTrue(TEXT("The one that loses the most, and one more; the third is too cold to count"), View.OpenRoom.Room == 2 && View.OtherOpenRooms == 1);
	View = Pick({ { 1, 34.0, 0.5, 5.0 }, { 2, 30.0, 0.5, 9.0 } });
	TestTrue(TEXT("Another loses a little more: still the same"), View.OpenRoom.Room == 2 && View.OpenRoom.Metres == 9.0 && View.OtherOpenRooms == 1);
	View = Pick({ { 1, 45.0, 0.5, 5.0 }, { 2, 30.0, 0.5, 9.0 } });
	TestTrue(TEXT("Clearly more: that one"), View.OpenRoom.Room == 1);
	View = Pick({ { 1, 35.0, 0.5, 5.0 }, { 2, 37.0, 0.5, 9.0 } });
	TestTrue(TEXT("and it stays in its turn"), View.OpenRoom.Room == 1);
	View = Pick({ { 2, 37.0, 0.5, 9.0 } });
	TestTrue(TEXT("Shut: the other one, alone"), View.OpenRoom.Room == 2 && View.OtherOpenRooms == 0);
	// At the edge of what counts as warm: 5 degrees to get in, 4 to stay.
	TestTrue(TEXT("4.5 degrees warmer are too little"), Pick({ { 5, -5.5, 0.5, 9.0 } }).OpenRoom.Room == -1);
	TestTrue(TEXT("5 are not"), Pick({ { 5, -5.0, 0.5, 9.0 } }).OpenRoom.Room == 5);
	TestTrue(TEXT("Then 4.5 are still enough"), Pick({ { 5, -5.5, 0.5, 9.0 } }).OpenRoom.Room == 5);
	TestTrue(TEXT("and 3.9 not"), Pick({ { 5, -6.1, 0.5, 9.0 } }).OpenRoom.Room == -1);
	TestTrue(TEXT("A door just opened: no air is known yet"), Pick({ { 6, 20.0, 0.0, 9.0 } }).OpenRoom.Room == 6);
	TestTrue(TEXT("No number"), Pick({ { 7, std::numeric_limits<double>::quiet_NaN(), 0.5, 9.0 } }).OpenRoom.Room == -1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelColdStationTest, "AboveAmbient.Panels.TheColdStationIsNoWarmRoom", AATests::Flags)
bool FAAPanelColdStationTest::RunTest(const FString& Parameters)
{
	// Nothing heats the station's hut. At night the outdoors cool faster than its walls and its floor: opened at whatever hour,
	// it is no room that one would have to hear of.
	double Warmest = -1.0e9;
	double WarmestShut = -1.0e9;
	for (const int32 HoursShut : { 0, 3, 6, 9, 12 })
	{
		AATests::FTestWorld World(false);
		UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
		UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
		if (!TestTrue(TEXT("the bridge"), Build && Heat && Heat->IsReady()))
		{
			return false;
		}
		Heat->SetPaused(true);
		Build->SetVisualsEnabled(false);
		Build->PlaceFieldStation(FIntVector(-4, -4, 0));
		const int32 Door = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; })->Id;
		Build->SetDoorOpen(Door, false);
		Heat->AdvanceSim(HoursShut * 100.0, true);
		FAARoomView Room;
		Heat->GetRoomView(AABuild::GridToWorld(FVector(-0.5, -3.5, 1.0)), Room);
		WarmestShut = FMath::Max(WarmestShut, Room.Celsius - Heat->GetAmbientCelsius());
		Build->SetDoorOpen(Door, true);
		AAPanels::FRoomWatch Watch;
		int32 Named = 0;
		for (int32 Turn = 0; Turn < 300; ++Turn)
		{
			const FAARoomView* View = Watch.Look(*World.Get(), FVector(1000.0, 0.0, 90.0), Turn);
			Named += View == nullptr || View->OpenRoom.Room >= 0 ? 1 : 0;
			TArray<FAAOpenRoomView> Open;
			Heat->GetOpenRooms(FVector::ZeroVector, Open);
			Warmest = FMath::Max(Warmest, Open.Num() == 1 ? Open[0].Celsius - Heat->GetAmbientCelsius() : 1.0e9);
			Heat->AdvanceSim(Turn < 100 ? 0.3 : 5.0, true);
		}
		TestEqual(FString::Printf(TEXT("shut for %d hours, then open: looks at which it was named"), HoursShut), Named, 0);
	}
	AddInfo(FString::Printf(TEXT("The station's hut without any heat is at most %.1f K warmer than the outdoors while it is shut, %.1f K once it is open"), WarmestShut, Warmest));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPanelRoomWatchTest, "AboveAmbient.Panels.RoomIsAskedForFourTimesASecond", AATests::Flags)
bool FAAPanelRoomWatchTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("build system"), Build))
	{
		return false;
	}
	AAPanels::FRoomWatch Watch;
	double Now = 100.0;
	for (int32 Frame = 0; Frame < 120; ++Frame, Now += 1.0 / 60.0)
	{
		Watch.Look(*World.Get(), FVector(0.0, 0.0, 90.0), Now);
	}
	TestTrue(FString::Printf(TEXT("two seconds of frames: asked %d times"), Watch.GetTimesAsked()), Watch.GetTimesAsked() >= 7 && Watch.GetTimesAsked() <= 9);
	const int32 Before = Watch.GetTimesAsked();
	Watch.Look(*World.Get(), FVector::ZeroVector, Now);
	const int32 Settled = Watch.GetTimesAsked();
	TestTrue(TEXT("not again in the same moment"), Settled <= Before + 1);
	Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(0, 0, 0)));
	Watch.Look(*World.Get(), FVector::ZeroVector, Now);
	TestEqual(TEXT("at once when a piece was placed"), Watch.GetTimesAsked(), Settled + 1);
	Watch.Look(*World.Get(), FVector::ZeroVector, Now);
	TestEqual(TEXT("and then not again"), Watch.GetTimesAsked(), Settled + 1);
	return true;
}

namespace AAPanelTests
{
	/** Fast time on a stage, with machines that the test makes up. */
	struct FFastStage : FStage
	{
		UAAFastTimeComponent* Fast = nullptr;
		UAATimeOfDaySubsystem* Clock = nullptr;
		TArray<FAAMachineView> Machines;

		bool BeginFast(FAutomationTestBase& Test)
		{
			if (!Begin(Test))
			{
				return false;
			}
			Fast = Player->GetFastTime();
			Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
			if (!Test.TestTrue(TEXT("fast time and the clock"), Fast && Clock))
			{
				return false;
			}
			Fast->SetMachineSource([this](TArray<FAAMachineView>& Out) { Out = Machines; });
			return true;
		}
		FAAMachineView& Add(int32 Id, EAAPieceType Type, EAAWork Work)
		{
			FAAMachineView& View = Machines.Add_GetRef(AAPanelTests::View(Type, Work));
			View.PieceId = Id;
			View.StorePieceId = 100;
			View.Recipes = OwnHabit(Type);
			return View;
		}
		/** The air a machine feels, and how fast it works in it, as the sim has it. */
		void Feel(int32 Machine, double Celsius)
		{
			FAAMachineView& View = Machines[Machine];
			View.FeltCelsius = Celsius;
			View.Speed = FMath::Clamp((Celsius - View.StopColdCelsius) / (View.SlowColdCelsius - View.StopColdCelsius), 0.0, 1.0)
				* FMath::Clamp((View.StopHotCelsius - Celsius) / (View.StopHotCelsius - View.SlowHotCelsius), 0.0, 1.0);
		}
		void KeyDown() { Player->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Pressed, 1.0f)); World.Tick(1); }
		void KeyUp() { Player->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Released, 0.0f)); World.Tick(1); }
		double Speed() const { return Clock->GetGameSpeed(); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeRisesTest, "AboveAmbient.FastTime.RisesInASecondAndFallsAtOnce", AATests::Flags)
bool FAAFastTimeRisesTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FFastStage Stage;
	if (!Stage.BeginFast(*this))
	{
		return false;
	}
	TestEqual(TEXT("normal at first"), Stage.Speed(), 1.0);
	Stage.KeyDown();
	Stage.World.Tick(30);
	TestTrue(FString::Printf(TEXT("half way after half a second: %.1f"), Stage.Speed()), Stage.Speed() > 3.5 && Stage.Speed() < 5.5);
	Stage.World.Tick(33);
	TestEqual(TEXT("8 times after a second"), Stage.Speed(), 8.0);
	TestTrue(TEXT("and it says so"), Stage.Fast->IsFast());
	Stage.World.Tick(90);
	TestTrue(FString::Printf(TEXT("the sim keeps up, or it says how far: %.1f"), Stage.Fast->GetRealSpeed()), Stage.Fast->GetRealSpeed() > 0.5 && Stage.Fast->GetRealSpeed() <= 8.0);
	Stage.KeyUp();
	TestEqual(TEXT("let go: normal at once"), Stage.Speed(), 1.0);
	TestFalse(TEXT("no longer fast"), Stage.Fast->IsFast());

	// Eight times whatever the game ran at, and back to that.
	Stage.Clock->SetGameSpeed(0.5);
	Stage.KeyDown();
	Stage.World.Tick(90);
	TestEqual(TEXT("8 times half speed"), Stage.Speed(), 4.0);
	Stage.KeyUp();
	TestEqual(TEXT("back to half speed"), Stage.Speed(), 0.5);
	// A clock that stands still, or that somebody else sets meanwhile, is left alone.
	Stage.Clock->SetGameSpeed(0.0);
	Stage.KeyDown();
	Stage.World.Tick(90);
	TestTrue(TEXT("a clock that stands still"), Stage.Speed() == 0.0 && !Stage.Fast->IsFast());
	Stage.KeyUp();
	Stage.Clock->SetGameSpeed(1.0);
	Stage.KeyDown();
	Stage.World.Tick(20);
	Stage.Clock->SetGameSpeed(3.0);
	Stage.World.Tick(20);
	Stage.KeyUp();
	TestEqual(TEXT("a speed set by somebody else stays"), Stage.Speed(), 3.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeMeasuredTest, "AboveAmbient.FastTime.SaysHowFastItReallyIs", AATests::Flags)
bool FAAFastTimeMeasuredTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FFastStage Stage;
	if (!Stage.BeginFast(*this) || !Stage.Heat->IsReady())
	{
		return false;
	}
	// A PC that manages one step of the sim in a frame.
	UAAGameSettings* Settings = GetMutableDefault<UAAGameSettings>();
	TGuardValue<decltype(Settings->SimBudgetMsPerFrame)> Budget(Settings->SimBudgetMsPerFrame, 0);
	const double OneStepAFrame = Stage.Heat->GetStepSeconds() * 60.0;
	Stage.KeyDown();
	Stage.World.Tick(240);
	AddInfo(FString::Printf(TEXT("asked for 8, a step a frame gives %.2f, measured %.2f"), OneStepAFrame, Stage.Fast->GetRealSpeed()));
	TestTrue(TEXT("this PC is too slow for 8"), OneStepAFrame < 7.5 && Stage.Fast->GetAskedSpeed() == 8.0);
	TestEqual(TEXT("it says what it manages"), Stage.Fast->GetRealSpeed(), OneStepAFrame, 0.2);
	Stage.KeyUp();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeStopsTest, "AboveAmbient.FastTime.LetsGoOnceWhenAMachineStops", AATests::Flags)
bool FAAFastTimeStopsTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FFastStage Stage;
	if (!Stage.BeginFast(*this))
	{
		return false;
	}
	Stage.Add(1, EAAPieceType::Stove, EAAWork::Working);
	Stage.Add(2, EAAPieceType::Press, EAAWork::TooCold).FeltCelsius = -22.0;

	// A stove that goes out ends it, with its name and the reason.
	Stage.KeyDown();
	Stage.World.Tick(90);
	TestEqual(TEXT("a machine that stood still before does not matter"), Stage.Speed(), 8.0);
	Stage.Machines[0].Work = EAAWork::NoFuel;
	Stage.World.Tick(1);
	TestEqual(TEXT("the stove is out: normal at once"), Stage.Speed(), 1.0);
	TestEqual(TEXT("and why"), Stage.Player->GetNotice(), FString(TEXT("Stove: No timber or charcoal.")));
	TestEqual(TEXT("as long as the key is down"), Stage.Fast->GetStopText().ToString(), FString(TEXT("Stove: No timber or charcoal.")));

	// Once: with the key still down nothing starts again and nothing is said again.
	Stage.Player->SetNotice(TEXT("something else"));
	Stage.World.Tick(120);
	TestTrue(TEXT("the key must come up first"), Stage.Speed() == 1.0 && !Stage.Fast->IsFast());
	TestEqual(TEXT("told once"), Stage.Player->GetNotice(), FString(TEXT("something else")));
	Stage.KeyUp();
	TestTrue(TEXT("let go: no reason any more"), Stage.Fast->GetStopText().IsEmpty());
	Stage.KeyDown();
	Stage.World.Tick(90);
	TestEqual(TEXT("pressed again it runs, though the stove is still out"), Stage.Speed(), 8.0);

	// Lit and out again while time runs fast: that is a new stop.
	Stage.Machines[0].Work = EAAWork::Working;
	Stage.World.Tick(5);
	Stage.Machines[0].Work = EAAWork::NoFuel;
	Stage.World.Tick(1);
	TestEqual(TEXT("out again: let go again"), Stage.Speed(), 1.0);
	Stage.KeyUp();

	// By cold, by heat, without a store. Several at once: the first, and how many more.
	for (const EAAWork Reason : { EAAWork::TooCold, EAAWork::TooHot, EAAWork::NoStore })
	{
		Stage.Machines.Reset();
		Stage.Add(5, EAAPieceType::Press, EAAWork::Working);
		Stage.Add(6, EAAPieceType::Crusher, EAAWork::Working);
		Stage.KeyDown();
		Stage.World.Tick(70);
		Stage.Machines[0].Work = Stage.Machines[1].Work = Reason;
		Stage.Machines[0].FeltCelsius = Reason == EAAWork::TooCold ? -20.4 : 91.0;
		Stage.World.Tick(1);
		TestEqual(TEXT("both stop: let go"), Stage.Speed(), 1.0);
		TestEqual(TEXT("both are told"), Stage.Player->GetNotice(), FString(TEXT("Press: ")) + WorkLine(Stage.Machines[0]).ToString() + TEXT(" And 1 more."));
		Stage.KeyUp();
	}

	// What the player did himself is no stop: switched off, nothing chosen, taken away.
	Stage.Machines.Reset();
	Stage.Add(7, EAAPieceType::Press, EAAWork::Working);
	Stage.Add(8, EAAPieceType::Kiln, EAAWork::HeatingUp);
	Stage.Add(9, EAAPieceType::Crusher, EAAWork::Working);
	Stage.KeyDown();
	Stage.World.Tick(70);
	Stage.Machines[0].Work = EAAWork::Off;
	Stage.Machines[1].Work = EAAWork::NoRecipe;
	Stage.World.Tick(2);
	Stage.Machines.RemoveAt(2);
	Stage.World.Tick(30);
	TestEqual(TEXT("switched off, nothing chosen, taken away: goes on"), Stage.Speed(), 8.0);
	Stage.KeyUp();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeSlowTest, "AboveAmbient.FastTime.LetsGoOnceAtEachOfTwoSpeeds", AATests::Flags)
bool FAAFastTimeSlowTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FFastStage Stage;
	if (!Stage.BeginFast(*this))
	{
		return false;
	}
	Stage.Clock->SetHours(9.0);  // far from the evening, when time lets go for the night's test
	enum { Bloomery, Press, Crusher };
	Stage.Add(1, EAAPieceType::Bloomery, EAAWork::Working).Recipe = TEXT("iron_bloom");
	Stage.Add(2, EAAPieceType::Press, EAAWork::Working).Recipe = TEXT("wrought_iron");
	auto GoesOn = [this, &Stage](const TCHAR* What)
	{
		Stage.World.Tick(1);
		TestTrue(FString::Printf(TEXT("%s: goes on (%s)"), What, *Stage.Fast->GetStopText().ToString()), Stage.Fast->IsFast() && Stage.Speed() == 8.0);
	};
	auto LetsGo = [this, &Stage](const TCHAR* What, const TCHAR* Why)
	{
		Stage.World.Tick(1);
		TestTrue(FString::Printf(TEXT("%s: normal at once"), What), !Stage.Fast->IsFast() && Stage.Speed() == 1.0);
		TestEqual(FString::Printf(TEXT("%s: says why"), What), Stage.Fast->GetStopText().ToString(), FString(Why));
		TestEqual(FString::Printf(TEXT("%s: also on the screen"), What), Stage.Player->GetNotice(), FString(Why));
		Stage.Player->SetNotice(TEXT("something else"));
		Stage.World.Tick(60);
		TestTrue(FString::Printf(TEXT("%s: told once, and the key must come up first"), What), !Stage.Fast->IsFast() && Stage.Player->GetNotice() == TEXT("something else"));
		Stage.KeyUp();
		Stage.KeyDown();
		Stage.World.Tick(70);
		TestTrue(FString::Printf(TEXT("%s: pressed again it runs, with the slow machine as it is"), What), Stage.Fast->IsFast() && Stage.Speed() == 8.0);
	};

	// The press beside the bloomery, hotter by the hour: below 90 %, and below the 80 % of the night's test.
	Stage.Feel(Press, 40.0);
	Stage.KeyDown();
	Stage.World.Tick(70);
	Stage.Feel(Press, 71.9);
	GoesOn(TEXT("90 %"));
	Stage.Feel(Press, 72.1);
	LetsGo(TEXT("89 %"), TEXT("Press: too hot at 72 °C, speed 89 %."));
	for (int32 Time = 0; Time < 20; ++Time)
	{
		Stage.Feel(Press, Time % 2 ? 72.3 : 71.8);
		Stage.World.Tick(2);
	}
	GoesOn(TEXT("it hovers about 90 %"));
	Stage.Feel(Press, 70.7);
	GoesOn(TEXT("96 %"));
	Stage.Feel(Press, 73.0);
	GoesOn(TEXT("85 %, and it has not been well in between"));
	Stage.Feel(Press, 74.1);
	LetsGo(TEXT("79 %"), TEXT("Press: too hot at 74 °C, speed 79 %."));
	for (int32 Time = 0; Time < 20; ++Time)
	{
		Stage.Feel(Press, Time % 2 ? 74.2 : 73.9);
		Stage.World.Tick(2);
	}
	Stage.Feel(Press, 86.0);
	GoesOn(TEXT("hotter still: both are told"));

	// Well again at 97 %: both speeds count anew. Past both at one go is one word.
	Stage.Feel(Press, 70.6);
	GoesOn(TEXT("97 %"));
	Stage.Feel(Press, 72.1);
	LetsGo(TEXT("89 % again"), TEXT("Press: too hot at 72 °C, speed 89 %."));
	Stage.Feel(Press, 74.1);
	LetsGo(TEXT("79 % again"), TEXT("Press: too hot at 74 °C, speed 79 %."));
	Stage.Feel(Press, 20.0);
	GoesOn(TEXT("well"));
	Stage.Feel(Press, -11.0);
	LetsGo(TEXT("the door stands open"), TEXT("Press: too cold at -11 °C, speed 60 %."));
	Stage.Feel(Press, -7.4);
	GoesOn(TEXT("84 %"));

	// It stops, which is told, and runs again at a third of its speed, which is not.
	Stage.Machines[Press].Work = EAAWork::TooCold;
	Stage.Feel(Press, -20.4);
	LetsGo(TEXT("stopped"), TEXT("Press: Stopped by the cold at -20.4 °C. Runs again at -15 °C."));
	Stage.Machines[Press].Work = EAAWork::Working;
	Stage.Feel(Press, -15.0);
	GoesOn(TEXT("runs again, slowly"));

	// Well again while F is up, and then a little slower: that counts, too.
	Stage.KeyUp();
	Stage.Feel(Press, 20.0);
	Stage.World.Tick(60);
	Stage.Feel(Press, 71.4);
	Stage.World.Tick(60);
	Stage.KeyDown();
	Stage.World.Tick(70);
	GoesOn(TEXT("93 %"));
	Stage.Feel(Press, 72.1);
	LetsGo(TEXT("well while F was up"), TEXT("Press: too hot at 72 °C, speed 89 %."));

	// It gets slow while F is up: nobody is told then, but when F is pressed, once.
	Stage.KeyUp();
	Stage.Feel(Press, 20.0);
	Stage.World.Tick(60);
	Stage.Feel(Press, 73.0);
	Stage.Player->SetNotice(FString());
	Stage.World.Tick(60);
	TestEqual(TEXT("no word without the key"), Stage.Player->GetNotice(), FString());
	Stage.KeyDown();
	LetsGo(TEXT("slow before F was pressed"), TEXT("Press: too hot at 73 °C, speed 85 %."));
	Stage.KeyUp();
	Stage.World.Tick(60);
	Stage.KeyDown();
	Stage.World.Tick(70);
	GoesOn(TEXT("and pressed once more"));
	Stage.Feel(Press, 74.1);
	LetsGo(TEXT("but not below 80 %"), TEXT("Press: too hot at 74 °C, speed 79 %."));

	// One that waits is slow only once it works. What the air does not slow, and a hearth that heats up, are never slow.
	Stage.Feel(Press, 20.0);
	Stage.World.Tick(1);
	Stage.Machines[Press].Work = EAAWork::WaitingForGoods;
	Stage.Machines[Press].Missing = { { TEXT("iron_bloom"), 1.0 } };
	Stage.Feel(Press, 73.0);
	Stage.Machines[Bloomery].Speed = 0.5;
	GoesOn(TEXT("it waits for a bloom in air of 73 degrees"));
	Stage.Add(4, EAAPieceType::Kiln, EAAWork::HeatingUp).Speed = 0.0;
	Stage.Add(5, EAAPieceType::Stove, EAAWork::Working).Speed = 0.3;
	GoesOn(TEXT("fires"));
	Stage.Machines[Press].Work = EAAWork::Working;
	LetsGo(TEXT("the bloom is there"), TEXT("Press: too hot at 73 °C, speed 85 %."));

	// Several at once: the slowest is named, and before it one that has stopped.
	auto Two = [&](double PressCelsius, EAAWork CrusherWork, double CrusherCelsius)
	{
		Stage.KeyUp();
		Stage.Machines.Reset();
		Stage.Add(1, EAAPieceType::Bloomery, EAAWork::Working);
		Stage.Add(12, EAAPieceType::Press, EAAWork::Working);
		Stage.Add(13, EAAPieceType::Crusher, EAAWork::Working);
		Stage.World.Tick(60);
		Stage.KeyDown();
		Stage.World.Tick(70);
		Stage.Feel(Press, PressCelsius);
		Stage.Machines[Crusher].Work = CrusherWork;
		Stage.Feel(Crusher, CrusherCelsius);
	};
	Two(72.5, EAAWork::Working, 75.0);
	LetsGo(TEXT("two get slow"), TEXT("Crusher: too hot at 75 °C, speed 75 %. And 1 more."));
	Two(72.5, EAAWork::TooHot, 91.0);
	LetsGo(TEXT("one stops and one gets slow"), TEXT("Crusher: Stopped by the heat at 91 °C. Runs again at 50 °C. And 1 more."));

	// What the night has to say goes before a machine that gets slow in the same moment, as when the sledge comes with the
	// verdict and the crusher has ore again. That machine is told of at the next press.
	const UAANightSubsystem* Night = Stage.World->GetSubsystem<UAANightSubsystem>();
	Stage.Clock->SetHours(17.3);
	Two(20.0, EAAWork::Working, 20.0);
	const uint32 Before = Night ? Night->CountMoments() : 0;
	for (int32 Frame = 0; Night && Frame < 2000 && Night->CountMoments() == Before; ++Frame)
	{
		Stage.World.Tick(1);
	}
	TestTrue(TEXT("it is 17:30, and F does not know yet"), Night && Night->CountMoments() == Before + 1 && Stage.Fast->IsFast());
	Stage.Feel(Press, 73.0);
	Stage.World.Tick(1);
	TestEqual(TEXT("the night first"), Stage.Fast->GetStopText().ToString(), FString(TEXT("17:30: the night's test has begun.")));
	Stage.KeyUp();
	Stage.KeyDown();
	LetsGo(TEXT("then the press"), TEXT("Press: too hot at 73 °C, speed 85 %."));
	Stage.KeyUp();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeMomentsTest, "AboveAmbient.FastTime.LetsGoAtTheMomentsThatCount", AATests::Flags)
bool FAAFastTimeMomentsTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	const AATests::FSimBudget Budget(1000.0f);  // no step is lost to a busy PC
	FFastStage Stage;
	UAANightSubsystem* Night = Stage.BeginFast(*this) ? Stage.World->GetSubsystem<UAANightSubsystem>() : nullptr;
	if (!TestNotNull(TEXT("the night"), Night))
	{
		return false;
	}
	// Frames of a twentieth of a second with F held, until it lets go or so much of the clock has gone by. The hours that went by.
	auto Run = [&Stage](double MostHours)
	{
		const double From = Stage.Clock->GetDay() * 24.0 + Stage.Clock->GetHours();
		double Gone = 0.0;
		for (int32 Frame = 0; Frame < 20000 && Stage.Fast->IsFast() && Gone < MostHours; ++Frame)
		{
			Stage.World.Tick(1, 0.05f);
			Gone = Stage.Clock->GetDay() * 24.0 + Stage.Clock->GetHours() - From;
		}
		return Gone;
	};
	auto LetsGo = [this, &Stage](const TCHAR* What, const TCHAR* Why)
	{
		TestTrue(FString::Printf(TEXT("%s: normal at once"), What), !Stage.Fast->IsFast() && Stage.Speed() == 1.0);
		TestEqual(FString::Printf(TEXT("%s: says why"), What), Stage.Fast->GetStopText().ToString(), FString(Why));
		TestEqual(FString::Printf(TEXT("%s: also on the screen"), What), Stage.Player->GetNotice(), FString(Why));
		Stage.World.Tick(60);
		TestTrue(FString::Printf(TEXT("%s: the key must come up first"), What), !Stage.Fast->IsFast() && Stage.Speed() == 1.0);
		Stage.KeyUp();
		TestTrue(FString::Printf(TEXT("%s: let go, no reason any more"), What), Stage.Fast->GetStopText().IsEmpty());
		Stage.KeyDown();
		TestTrue(FString::Printf(TEXT("%s: pressed again, it runs"), What), Stage.Fast->IsFast());
	};

	// The survey's first words are no such moment: the game has only begun.
	Stage.Clock->SetHours(17.2);
	Stage.World.Tick(20);
	TestTrue(TEXT("Something has been said"), Night->GetMessages().Num() > 0);
	Stage.KeyDown();
	Run(1.0);
	TestNearlyEqual(TEXT("The test begins at 17:30: the clock stands there"), Stage.Clock->GetHours(), 17.5, 0.01);
	LetsGo(TEXT("The test begins"), TEXT("17:30: the night's test has begun."));

	// A bloom. The next order says so itself.
	TestTrue(TEXT("Some of the night goes by"), Run(0.2) >= 0.2 && Stage.Fast->IsFast());
	auto Made = [](FName Item) { return Item == TEXT("iron_bloom") ? 1.0 : 0.0; };
	Night->StepOrders(Stage.Clock->GetHours(), Made);
	Stage.World.Tick(1);
	LetsGo(TEXT("The first iron"), TEXT("Order done: the first iron."));

	// The message that this night can't be passed any more comes meanwhile; time runs on until the verdict.
	const int32 Said = Night->GetMessages().Num();
	Run(20.0);
	TestEqual(TEXT("The verdict comes at 07:30 of the next day: the clock stands there"), Stage.Clock->GetDay() * 24.0 + Stage.Clock->GetHours(), 24.0 + 7.5, 0.01);
	TestTrue(TEXT("The night was lost, and its verdict is there"), Night->GetNights().Num() == 1 && Night->GetMessages().Num() >= Said + 2);
	LetsGo(TEXT("The verdict"), TEXT("07:30: Night 1 not passed."));

	// By day nothing holds it up. The second evening's test begins as well, though the survey says nothing about it any more.
	Run(20.0);
	TestEqual(TEXT("17:30 of the second day"), Stage.Clock->GetDay() * 24.0 + Stage.Clock->GetHours(), 24.0 + 17.5, 0.01);
	LetsGo(TEXT("The second test"), TEXT("17:30: the night's test has begun."));
	Stage.KeyUp();

	// Without the key the next verdict comes and nobody is told why time runs as it does.
	const uint32 Before = Night->CountMoments();
	Stage.Clock->SetGameSpeed(8.0);
	for (int32 Frame = 0; Frame < 20000 && Night->GetNights().Num() < 2; ++Frame)
	{
		Stage.World.Tick(1, 0.05f);
	}
	TestTrue(TEXT("The second verdict is a moment, too"), Night->GetNights().Num() == 2 && Night->CountMoments() == Before + 1);
	TestTrue(TEXT("No word without the key"), Stage.Player->GetNotice().IsEmpty() && Stage.Fast->GetStopText().IsEmpty() && Stage.Speed() == 8.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeGoodsTest, "AboveAmbient.FastTime.GoodsOnTheirWayAreNoStop", AATests::Flags)
bool FAAFastTimeGoodsTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FFastStage Stage;
	if (!Stage.BeginFast(*this))
	{
		return false;
	}
	enum { Bloomery, Press, Assembler, Crusher };
	Stage.Add(1, EAAPieceType::Bloomery, EAAWork::Working).Recipe = TEXT("iron_bloom");
	Stage.Add(2, EAAPieceType::Press, EAAWork::Working).Recipe = TEXT("wrought_iron");
	Stage.Add(3, EAAPieceType::Assembler, EAAWork::Working).Recipe = TEXT("frame");
	Stage.Add(4, EAAPieceType::Crusher, EAAWork::Working).Recipe = TEXT("crushed_ore");
	auto Wait = [&Stage](int32 Machine, const FAAGoods& Missing)
	{
		Stage.Machines[Machine].Work = EAAWork::WaitingForGoods;
		Stage.Machines[Machine].Recipe = NAME_None;
		Stage.Machines[Machine].Missing = Missing;
	};
	Stage.KeyDown();
	Stage.World.Tick(70);

	// The press waits for bars that it makes itself from the bloom in the bloomery; the assembler for plates from those bars.
	Wait(Press, { { TEXT("wrought_iron_bar"), 1.0 } });
	Stage.World.Tick(5);
	Wait(Assembler, { { TEXT("iron_plate"), 2.0 }, { TEXT("iron_rod"), 4.0 } });
	Stage.World.Tick(5);
	TestEqual(TEXT("the next bloom is on its way: goes on"), Stage.Speed(), 8.0);

	// But the cold stops a press that waits, too.
	Stage.Machines[Press].Work = EAAWork::TooCold;
	Stage.World.Tick(1);
	TestEqual(TEXT("frozen while it waited: let go"), Stage.Speed(), 1.0);
	Stage.KeyUp();

	// Ore comes from no machine: a crusher without it has stopped.
	Stage.KeyDown();
	Stage.World.Tick(70);
	Wait(Crusher, { { TEXT("hematite_ore"), 38.0 } });
	Stage.World.Tick(1);
	TestEqual(TEXT("no ore"), Stage.Player->GetNotice(), FString(TEXT("Crusher: Waits for 38 kg ore.")));
	Stage.KeyUp();

	// The bloomery out of charcoal: it is told, once, and not the assembler that has waited for it.
	Stage.KeyDown();
	Stage.World.Tick(70);
	Stage.Machines[Bloomery].Work = EAAWork::NoFuel;
	Stage.World.Tick(1);
	TestEqual(TEXT("let go"), Stage.Speed(), 1.0);
	TestTrue(TEXT("the bloomery is named: ") + Stage.Player->GetNotice(), Stage.Player->GetNotice().StartsWith(TEXT("Bloomery: No charcoal.")));
	Stage.KeyUp();

	// Another store: what is made there does not help here.
	Stage.Machines.Reset();
	Stage.Add(1, EAAPieceType::Bloomery, EAAWork::Working).Recipe = TEXT("iron_bloom");
	Stage.Machines[0].StorePieceId = 200;
	Stage.Add(2, EAAPieceType::Press, EAAWork::Working).Recipe = TEXT("wrought_iron");
	Stage.KeyDown();
	Stage.World.Tick(70);
	Wait(Press, { { TEXT("iron_bloom"), 1.0 } });
	Stage.World.Tick(1);
	TestEqual(TEXT("a bloom in another store: let go"), Stage.Speed(), 1.0);
	Stage.KeyUp();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeWorkTest, "AboveAmbient.FastTime.ALookTakesNoLongerForEachThatWaits", AATests::Flags)
bool FAAFastTimeWorkTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	// It looks in every picture while F is held. Three stores with many presses that wait for the bars of one another.
	int32 Asked = 0;
	const TArray<FAARecipeView> Press = { { TEXT("wrought_iron"), FText::GetEmpty(), { { TEXT("iron_bloom"), 1.0 } }, { { TEXT("wrought_iron_bar"), 1.0 } } } };
	auto RecipesOf = [&](EAAPieceType) -> const TArray<FAARecipeView>& { ++Asked; return Press; };
	auto WorkFor = [&](int32 Presses)
	{
		TArray<FAAMachineView> Machines;
		for (int32 Index = 0; Index < Presses; ++Index)
		{
			FAAMachineView& One = Machines.AddDefaulted_GetRef();
			One.PieceId = Index + 1;
			One.Type = EAAPieceType::Press;
			One.StorePieceId = 100 + Index % 3;
			One.Recipes = { TEXT("wrought_iron") };
			One.Work = Index < 3 ? EAAWork::Working : EAAWork::WaitingForGoods;
			One.Recipe = Index < 3 ? FName(TEXT("wrought_iron")) : NAME_None;
			One.Missing = Index < 3 ? FAAGoods() : FAAGoods{ { TEXT("wrought_iron_bar"), 1.0 } };
		}
		FAARunWatch Watch;
		Watch.Begin(Machines, RecipesOf);
		Asked = 0;
		TestEqual(TEXT("Bars are on their way: none has stopped"), Watch.Look(Machines, RecipesOf).Num(), 0);
		const int32 Work = Asked;
		// The press that worked at the first store stops: those that waited for it have stopped with it, and no others.
		Machines[0].Work = EAAWork::NoStore;
		TestEqual(TEXT("At that store all"), Watch.Look(Machines, RecipesOf).Num(), Presses / 3);
		return Work;
	};
	const int32 Few = WorkFor(30);
	const int32 Many = WorkFor(120);
	TestTrue(FString::Printf(TEXT("Four times the machines, asked for their recipes %d and %d times"), Few, Many), Few > 0 && Many <= 5 * Few);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeKeyTest, "AboveAmbient.FastTime.KeyNeverSticks", AATests::Flags)
bool FAAFastTimeKeyTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FFastStage Stage;
	if (!Stage.BeginFast(*this))
	{
		return false;
	}
	const int32 Press = Stage.Place(EAAPieceType::Press, FIntVector(3, -1, 0));
	TestTrue(TEXT("a machine to look at"), Press != 0);

	// The game loses the focus: every key comes up.
	Stage.KeyDown();
	Stage.World.Tick(70);
	TestEqual(TEXT("fast"), Stage.Speed(), 8.0);
	Stage.Player->FlushPressedKeys();
	Stage.World.Tick(2);
	TestTrue(TEXT("focus lost: normal"), Stage.Speed() == 1.0 && !Stage.Fast->IsFast());

	// A window that opens and closes meanwhile.
	Stage.KeyDown();
	Stage.Press(EKeys::E);
	Stage.Draw();
	TestTrue(TEXT("a window is open and time runs fast"), Stage.Player->GetWindows().IsOpen() && Stage.Fast->IsFast());
	Stage.Press(EKeys::Escape);
	TestFalse(TEXT("closed"), Stage.Player->GetWindows().IsOpen());
	Stage.KeyUp();
	TestTrue(TEXT("let go: normal"), Stage.Speed() == 1.0 && !Stage.Fast->IsFast());
	Stage.Press(EKeys::E);
	Stage.KeyDown();
	Stage.World.Tick(5);
	TestTrue(TEXT("pressed with a window open it runs, too"), Stage.Fast->IsFast());
	Stage.KeyUp();
	TestFalse(TEXT("and comes up with it open"), Stage.Fast->IsFast());
	Stage.Press(EKeys::Escape);

	// Paused while it is held, and let go in the pause.
	Stage.KeyDown();
	Stage.World.Tick(20);
	Stage.World->GetWorldSettings()->SetPauserPlayerState(Stage.Player->PlayerState);
	TestTrue(TEXT("paused"), Stage.World->IsPaused());
	Stage.World.Tick(2);
	Stage.Player->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Released, 0.0f));
	Stage.World.Tick(2);
	Stage.World->GetWorldSettings()->SetPauserPlayerState(nullptr);
	Stage.World.Tick(5);
	TestTrue(TEXT("after the pause: normal"), Stage.Speed() == 1.0 && !Stage.Fast->IsFast());
	Stage.KeyDown();
	Stage.World.Tick(5);
	TestTrue(TEXT("and the key works again"), Stage.Fast->IsFast());

	// The player goes while it is held: the clock is not left running.
	Stage.Player->Destroy();
	Stage.World.Tick(1);
	TestEqual(TEXT("no player: normal"), Stage.Speed(), 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeLoadTest, "AboveAmbient.FastTime.ALoadedGameIsWatchedAnew", AATests::Flags)
bool FAAFastTimeLoadTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FFastStage Stage;
	UAASaveSubsystem* Saves = Stage.BeginFast(*this) ? Stage.World->GetSubsystem<UAASaveSubsystem>() : nullptr;
	if (!TestNotNull(TEXT("saves"), Saves))
	{
		return false;
	}
	const FString Saved = Saves->SaveToString();
	Stage.Add(1, EAAPieceType::Press, EAAWork::Working);
	Stage.KeyDown();
	Stage.World.Tick(70);
	TestEqual(TEXT("fast"), Stage.Speed(), 8.0);

	// In the saved game a machine of the same number stands still, and always has.
	Stage.Machines[0].Work = EAAWork::TooCold;
	FString Error;
	TestTrue(TEXT("loaded with the key down"), Saves->LoadFromString(Saved, Error));
	Stage.World.Tick(2);
	TestTrue(TEXT("time still runs fast"), Stage.Fast->IsFast() && Stage.Fast->GetStopText().IsEmpty());
	TestFalse(TEXT("and no machine is said to have stopped"), Stage.Player->GetNotice().Contains(TEXT("Press")));
	Stage.World.Tick(70);
	TestEqual(TEXT("as fast as before"), Stage.Speed(), 8.0);
	Stage.KeyUp();
	TestEqual(TEXT("let go: normal"), Stage.Speed(), 1.0);

	// Who was told of as slow in the game before is a machine like any other in this one, also if the key is up.
	auto GetsSlow = [&Stage]
	{
		Stage.Feel(0, 72.1);
		Stage.World.Tick(1);
		return !Stage.Fast->IsFast() && Stage.Fast->GetStopText().ToString().StartsWith(TEXT("Press: too hot"));
	};
	Stage.Machines[0].Work = EAAWork::Working;
	Stage.Feel(0, 71.4);
	Stage.KeyDown();
	Stage.World.Tick(2);
	TestTrue(TEXT("a press gets slow, and that is told"), GetsSlow());
	Stage.KeyUp();
	Stage.Feel(0, 71.4);
	Stage.KeyDown();
	Stage.World.Tick(2);
	TestFalse(TEXT("once"), GetsSlow());
	Stage.KeyUp();
	const FString SavedTold = Saves->SaveToString();
	TestTrue(TEXT("loaded with the key up"), Saves->LoadFromString(Saved, Error));
	TestEqual(TEXT("saved again it is the same"), Saves->SaveToString(), Saved);
	Stage.Feel(0, 71.4);
	Stage.KeyDown();
	Stage.World.Tick(2);
	TestTrue(TEXT("told in the loaded game"), GetsSlow());
	Stage.KeyUp();

	// A game that was saved after the word goes on as it would have: below 90 % no more, but below 80 %.
	Stage.Feel(0, 20.0);
	Stage.World.Tick(2);
	Stage.Feel(0, 71.4);
	TestTrue(TEXT("saved after the word"), Saves->LoadFromString(SavedTold, Error));
	TestEqual(TEXT("saved again that is the same, too"), Saves->SaveToString(), SavedTold);
	Stage.KeyDown();
	Stage.World.Tick(2);
	TestFalse(TEXT("not told again"), GetsSlow());
	Stage.Feel(0, 74.1);
	Stage.World.Tick(1);
	TestEqual(TEXT("until it gets slower still"), Stage.Fast->GetStopText().ToString(), FString(TEXT("Press: too hot at 74 °C, speed 79 %.")));
	Stage.KeyUp();
	return true;
}

namespace AAPanelTests
{
	/** The whole screen, as the HUD draws it every frame. */
	FAAHudPainter DrawHud(const FStage& Stage, const FIntPoint& Screen = FIntPoint(1920, 1080))
	{
		FAAHudPainter Painter(Screen.X, Screen.Y);
		SetCamera(Painter, FVector(0.0, 0.0, 1.6));
		if (AAAHUD* Hud = Cast<AAAHUD>(Stage.Player->GetHUD()))
		{
			Hud->DrawAll(Painter);
		}
		return Painter;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFastTimeSlowFitsTest, "AboveAmbient.FastTime.WhatIsToldOfASlowMachineFits", AATests::Flags)
bool FAAFastTimeSlowFitsTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	AAAHUD* Hud = Stage.Begin(*this) ? Cast<AAAHUD>(Stage.Player->GetHUD()) : nullptr;
	if (!TestNotNull(TEXT("the HUD"), Hud))
	{
		return false;
	}
	FAAMachineView Slow = View(EAAPieceType::Assembler, EAAWork::Working, -12.4, 0.507);
	const FText Longest = FText::Format(NSLOCTEXT("AATests", "AndMore", "{0} And {1} more."), FAARunWatch::SlowText(FText::FromString(TEXT("Assembler 12")), Slow), FText::AsNumber(11));
	TestEqual(TEXT("the longest"), Longest.ToString(), FString(TEXT("Assembler 12: too cold at -12 °C, speed 50 %. And 11 more.")));
	for (const FIntPoint& Screen : Screens)
	{
		// All of it, on every screen, with a window and without one.
		for (const TCHAR* Window : { TEXT(""), TEXT("Press") })
		{
			Stage.Player->GetWindows().Close();
			TestTrue(TEXT("a window of that name"), *Window == 0 || AAShowView::Show(*Stage.Player, Window));
			const FString What = FString::Printf(TEXT("%d x %d, window '%s'"), Screen.X, Screen.Y, Window);
			TestTrue(TEXT("the made-up view"), AAShowView::Show(*Stage.Player, TEXT("FastHot")));
			FAAHudPainter Painter = DrawHud(Stage, Screen);
			CheckMarks(*this, Painter, What);
			TestTrue(What + TEXT(": a hot press"), Shows(Painter, TEXT("Press: too hot at 72 °C, speed 89 %.")));
			Hud->PretendFast(1.0, 1.0, Longest);
			Painter = DrawHud(Stage, Screen);
			CheckMarks(*this, Painter, What);
			TestTrue(What + TEXT(": the longest"), Shows(Painter, Longest.ToString()));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHudNewestTest, "AboveAmbient.Hud.WhoeverSavesWithFHeldSeesHowItWent", AATests::Flags)
bool FAAHudNewestTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FFastStage Stage;
	if (!Stage.BeginFast(*this))
	{
		return false;
	}
	Stage.Add(1, EAAPieceType::Press, EAAWork::Working);
	Stage.KeyDown();
	Stage.World.Tick(70);
	Stage.Machines[0].Work = EAAWork::TooCold;
	Stage.World.Tick(2);
	TestTrue(TEXT("A press has stopped, and that is said"), !Stage.Fast->IsFast() && Shows(DrawHud(Stage), TEXT("Press: ")));

	// F6, with the other finger still on F.
	Stage.Player->SetNotice(TEXT("Not saved: the disk is full"));
	FAAHudPainter Painter = DrawHud(Stage);
	TestTrue(TEXT("The answer of F6"), Shows(Painter, TEXT("Not saved: the disk is full")) && !Shows(Painter, TEXT("Press: ")));
	Stage.World.Tick(60 * 6, 1.0f / 60.0f);
	Painter = DrawHud(Stage);
	TestTrue(TEXT("Then again why time let go, for as long as F is down"), Shows(Painter, TEXT("Press: ")) && !Shows(Painter, TEXT("Not saved")));
	Stage.KeyUp();
	TestFalse(TEXT("And no longer"), Shows(DrawHud(Stage), TEXT("Press: ")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHudFitsTest, "AboveAmbient.Hud.FitsEveryScreen", AATests::Flags)
bool FAAHudFitsTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	AAAHUD* Hud = Cast<AAAHUD>(Stage.Player->GetHUD());
	if (!TestNotNull(TEXT("the HUD"), Hud))
	{
		return false;
	}
	// Everything there is at once: the visor and its scale, a piece in the hand, the developers' box, a gap that is
	// marked, fast time on a slow PC, and a message far too long.
	Hud->ToggleDeveloperBox();
	Stage.Player->GetVisor()->SetVisorEnabled(true);
	Stage.Player->GetBuildTool()->SelectSlot(2);
	Stage.LookAt(FVector(4.0, 0.0, 0.0));
	TestTrue(TEXT("a wall in the hand"), Stage.Player->GetBuildTool()->HasCandidate());
	TestTrue(TEXT("a gap"), AAShowView::Show(*Stage.Player, TEXT("UnderRoof")));
	Hud->PretendFast(8.0, 6.1, FText::FromString(FString(TEXT("Assembler 12: Waits for ")) + FString::ChrN(200, TEXT('w'))));
	for (const FIntPoint& Screen : Screens)
	{
		for (const TCHAR* Window : { TEXT(""), TEXT("Keys"), TEXT("Press"), TEXT("Bloomery"), TEXT("StoreFull") })
		{
			Stage.Player->GetWindows().Close();
			TestTrue(TEXT("a window of that name"), *Window == 0 || AAShowView::Show(*Stage.Player, Window));
			const FString What = FString::Printf(TEXT("%d x %d, window '%s'"), Screen.X, Screen.Y, Window);
			const FAAHudPainter Painter = DrawHud(Stage, Screen);
			CheckMarks(*this, Painter, What);
			TestTrue(What + TEXT(": fast time"), Shows(Painter, TEXT("6.1x")) && Shows(Painter, TEXT("of 8x")));
			TestTrue(What + TEXT(": the message, cut short"), Shows(Painter, TEXT("Assembler 12")) && Shows(Painter, TEXT("ww...")));
			TestTrue(What + TEXT(": the developers' box"), Shows(Painter, TEXT("frame")) && Shows(Painter, TEXT("ms/tick")));
			// On a narrow screen a window takes the place of what stands in the corners.
			const bool bCorners = *Window == 0 || Screen.X * 10 >= Screen.Y * 16;
			TestEqual(What + TEXT(": the visor's scale"), Shows(Painter, TEXT("-30")), bCorners);
			TestEqual(What + TEXT(": the room"), Shows(Painter, TEXT("Not closed in")), bCorners);
			FVector2D Unused;
			TestEqual(What + TEXT(": the word on the gap, and none under a window"), FindText(Painter, TEXT("gap"), Unused), *Window == 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHudApartTest, "AboveAmbient.Hud.NothingLiesOverAnything", AATests::Flags)
bool FAAHudApartTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	AAAHUD* Hud = Cast<AAAHUD>(Stage.Player->GetHUD());
	UAANightSubsystem* Night = Stage.World->GetSubsystem<UAANightSubsystem>();
	if (!TestTrue(TEXT("the HUD and the nights"), Hud && Night))
	{
		return false;
	}
	FAAWindows& Windows = Stage.Player->GetWindows();
	Stage.Player->GetVisor()->SetVisorEnabled(true);
	Stage.Player->GetBuildTool()->SelectPiece(EAAPieceType::Assembler);
	Stage.LookAt(FVector(4.0, 0.0, 0.0));
	TestTrue(TEXT("a machine in the hand"), Stage.Player->GetBuildTool()->GetSelected() == EAAPieceType::Assembler);
	const FString Clock = AANight::ClockText(Stage.World->GetSubsystem<UAATimeOfDaySubsystem>()->GetHours()).ToString();

	AAPanels::FTopScene Top;
	auto AreaOf = [](const FIntPoint& Screen, TFunctionRef<void(FAAHudPainter&)> Draw)
	{
		FAAHudPainter Painter(Screen.X, Screen.Y);
		Draw(Painter);
		FBox2D Area(ForceInit);
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			Area += Mark.Area;
		}
		return Area;
	};

	int32 Looks = 0;
	// Every one of these windows on every screen.
	auto Look = [&](const TArray<FString>& Names, const FString& Scene, bool bFast)
	{
		for (const FString& Name : Names)
		{
			const TCHAR* Window = *Name;
			TestTrue(TEXT("the longest card of a room"), AAShowView::Show(*Stage.Player, TEXT("RoomVent")));
			Windows.Close();
			if (Name == TEXT("Build"))
			{
				Windows.Open(AAGameWindows::MakeBuildMenu(*Stage.Player));
			}
			else if (Name == TEXT("Board"))
			{
				Windows.Open(AAGameWindows::MakeBoardWindow(*Stage.Player));
			}
			else if (!Name.IsEmpty())
			{
				TestTrue(TEXT("the window ") + Name, AAShowView::Show(*Stage.Player, Name));
			}
			for (const FIntPoint& Screen : Screens)
			{
				++Looks;
				const FString What = FString::Printf(TEXT("%d x %d, night '%s', window '%s'%s"), Screen.X, Screen.Y, *Scene, Window, bFast ? TEXT(", fast") : TEXT(""));
				const FAAHudPainter Painter = DrawHud(Stage, Screen);
				CheckMarks(*this, Painter, What);
				// Each part alone, and whether it is on the screen now. No two of them may share a place, with their plates.
				struct FPart { const TCHAR* Name; FBox2D Area; };
				TArray<FPart> Parts;
				auto Add = [&](const TCHAR* Part, bool bShown, TFunctionRef<void(FAAHudPainter&)> Draw)
				{
					if (bShown)
					{
						Parts.Add({ Part, AreaOf(Screen, Draw) });
					}
				};
				FAARoomView Vent;
				AAShowView::MakeRoom(TEXT("RoomVent"), FIntVector::ZeroValue, Vent);
				const bool bStatus = Painter.GetMarks().ContainsByPredicate([&Clock](const FAAHudPainter::FMark& Mark) { return Mark.Text == Clock && Mark.TextSize > 30.0; });
				Add(TEXT("the status and the survey's messages"), bStatus, [&](FAAHudPainter& Alone) { AAGameWindows::DrawStatusPanel(*Stage.Player, Alone); });
				Add(TEXT("the room"), Shows(Painter, TEXT("average of")), [&](FAAHudPainter& Alone) { AAPanels::DrawRoom(Alone, Vent, 0.0); });
				Add(TEXT("the visor's scale"), Shows(Painter, TEXT("-30")), [&](FAAHudPainter& Alone) { Alone.Box(Alone.Width() - 186.0, 372.0, 166.0, 336.0, FLinearColor::Black); });
				Top.bWindow = Windows.IsOpen();
				Top.bCorners = bStatus;
				const bool bTools = Shows(Painter, TEXT("Foundation")) && Name != TEXT("Build");
				TestEqual(What + TEXT(": the line of the tools"), bTools, Name != TEXT("Build") && Name != TEXT("Board"));
				TestEqual(What + TEXT(": what a click does with the thing in the hand"), Shows(Painter, TEXT("puts it away")), !Windows.IsOpen());
				Add(TEXT("the tool line"), bTools, [&](FAAHudPainter& Alone) { AAGameWindows::DrawToolLine(*Stage.Player, Alone); });
				Add(TEXT("the top line"), true, [&](FAAHudPainter& Alone) { AAPanels::DrawTop(Alone, Top); });
				Add(TEXT("the window"), Windows.IsOpen(), [&](FAAHudPainter& Alone) { Windows.Get()->Draw(Alone, FVector2D::ZeroVector); });
				for (int32 A = 0; A < Parts.Num(); ++A)
				{
					for (int32 B = A + 1; B < Parts.Num(); ++B)
					{
						// Side by side may touch.
						const FBox2D Shared = Parts[A].Area.Overlap(Parts[B].Area);
						if (Shared.bIsValid && Shared.GetSize().X > 0.5 && Shared.GetSize().Y > 0.5)
						{
							AddError(FString::Printf(TEXT("%s: %s and %s share %.0f x %.0f units at %.0f, %.0f"), *What, Parts[A].Name, Parts[B].Name,
								Shared.GetSize().X, Shared.GetSize().Y, Shared.Min.X, Shared.Min.Y));
						}
					}
				}
			}
		}
	};

	TArray<FString> AllWindows = { FString(), TEXT("Board"), TEXT("Keys"), TEXT("Build") };
	AllWindows.Append(AAShowView::Names().FilterByPredicate([](const FString& Name)
	{
		return !Name.StartsWith(TEXT("Room")) && !Name.StartsWith(TEXT("Fast")) && !Name.StartsWith(TEXT("Outdoors")) && !Name.StartsWith(TEXT("UnderRoof")) && Name != TEXT("Keys");
	}));
	for (const FString& Scene : AANightScenes::Names())
	{
		AANightScenes::FScene Made;
		TestTrue(TEXT("the scene can be made"), AANightScenes::Make(Scene, Made));
		// All its messages have just been said, and one that is long.
		Made.News.Add({ NSLOCTEXT("AATests", "LongNews", "Assembler 12 down to 79 % at 19:04, too cold at -18.5 °C: tonight's test can't be passed any more. The night goes on.") });
		for (FAAMessage& Message : Made.News)
		{
			Message.SaidAt = Night->GetNewsSeconds();
		}
		Night->ShowMadeUp(Made.Nights, Made.Orders, Made.News);
		for (const bool bFast : { false, true })
		{
			// Fast time on a slow PC, with and without a message below it.
			const FText Message = NSLOCTEXT("AATests", "Notice", "Assembler 12: Waits for 4 iron plate, 6 iron rod and 2 coil.");
			Hud->PretendFast(bFast ? 8.0 : 1.0, bFast ? 6.1 : 1.0, Message);
			Top.bFast = bFast;
			Top.Asked = bFast ? 8.0 : 1.0;
			Top.Real = bFast ? 6.1 : 1.0;
			Top.Message = Message;
			Top.bWindow = false;
			// The board is another one every night; the rest of the windows are looked at in one of them.
			Look(Scene == TEXT("underway") ? AllWindows : TArray<FString>{ FString(), TEXT("Board"), TEXT("Press") }, Scene, bFast);
		}
	}

	// The remover at a store with some of everything: what comes back takes many lines, and so does what there is no room for.
	Windows.Close();
	FAAGoods Much;
	for (const FName Item : AAGoods::AllItems())
	{
		Much.Add(Item, 120.0);
	}
	// The first store is the station's, which can't be removed at all. It stands too far away to take anything.
	TestTrue(TEXT("a store far away"), Stage.Place(EAAPieceType::Store, FIntVector(3, UAABuildSubsystem::GetBuildArea().Max.Y - 4, 0)) != 0);
	const int32 Store = Stage.Place(EAAPieceType::Store, FIntVector(3, -1, 0));
	Stage.Heat->PutGoods(Store, Much);
	Stage.Player->GetBuildTool()->SelectRemove();
	Stage.LookAt(FVector(4.0, 0.0, 1.0));
	TestEqual(TEXT("the store under the crosshair"), Stage.Player->GetBuildTool()->GetRemoveTargetId(), Store);
	TestTrue(TEXT("no other store takes what is in it"), Stage.Player->GetBuildTool()->GetBlockedReason().Contains(TEXT("No other store within 40 m for")));
	Look(AllWindows, TEXT("no room"), Top.bFast);
	Windows.Close();
	Stage.Place(EAAPieceType::Store, FIntVector(3, 12, 0));
	Stage.World.Tick(3);
	TestTrue(TEXT("another store takes it"), Stage.Player->GetBuildTool()->GetRefund().bPossible);
	Look(AllWindows, TEXT("much back"), Top.bFast);
	AddInfo(FString::Printf(TEXT("%d screens looked at"), Looks));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHudOutsideTest, "AboveAmbient.Hud.TheAirOutsideIsSaidOnce", AATests::Flags)
bool FAAHudOutsideTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	const UAATimeOfDaySubsystem* Clock = Stage.World->GetSubsystem<UAATimeOfDaySubsystem>();
	auto Look = [&](const TCHAR* Where, const TCHAR* Card, bool bBesideTheClock)
	{
		const FAAHudPainter Painter = DrawHud(Stage);
		const FString Outside = Degrees(Clock->GetAmbientCelsius()).ToString();
		int32 Times = 0;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			Times += Mark.Text == Outside || Mark.Text.Contains(Outside + TEXT(" ")) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("%s: the card says '%s'"), Where, Card), Painter.GetMarks().ContainsByPredicate([Card](const FAAHudPainter::FMark& Mark) { return Mark.Text.Contains(Card, ESearchCase::CaseSensitive); }));
		TestEqual(FString::Printf(TEXT("%s: %s stands on the screen so many times"), Where, *Outside), Times, 1);
		TestEqual(FString::Printf(TEXT("%s: beside the clock"), Where), Shows(Painter, Outside + TEXT(" outdoors")), bBesideTheClock);
	};
	Look(TEXT("outdoors"), TEXT("Outdoors"), false);

	// A hut of 8 x 4 m is built round the player, and gets warm: now the card has the air of the room.
	for (int32 X = 0; X < 8; X += AABuild::FoundationSize)
	{
		Stage.Place(EAAPieceType::Foundation, FIntVector(X, 0, 0));
		Stage.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(X, 0, 0), 1));
		Stage.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(X, 4, 0), 1));
		Stage.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(2 * X, 0, 0), 0));
	}
	const int32 Stove = Stage.Place(EAAPieceType::Stove, FIntVector(6, 1, 0));
	Stage.Heat->PutGoods(Stage.Place(EAAPieceType::Store, FIntVector(12, 0, 0)), { { TEXT("timber"), 100.0 } });
	Stage.Heat->SetMachineOn(Stove, true);
	Stage.Avatar->SetActorLocation(AABuild::GridToWorld(FVector(2.0, 2.0, 1.1)), false, nullptr, ETeleportType::TeleportPhysics);
	Stage.World.Tick(60);
	Look(TEXT("walls without a roof"), TEXT("Not closed in"), false);
	for (int32 X = 0; X < 8; X += AABuild::FoundationSize)
	{
		Stage.Place(EAAPieceType::Roof, FIntVector(X, 0, AABuild::WallHeight));
	}
	Stage.World.Tick(1200);
	Look(TEXT("in the hut"), TEXT("average of"), true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHudHintTest, "AboveAmbient.Hud.HintSaysWhatEDoes", AATests::Flags)
bool FAAHudHintTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	const AAAHUD* Hud = Cast<AAAHUD>(Stage.Player->GetHUD());
	if (!TestNotNull(TEXT("the HUD"), Hud))
	{
		return false;
	}
	auto Hint = [Hud]() { return Hud->GetUseHint().ToString(); };
	TestEqual(TEXT("nothing in front"), Hint(), FString());
	TestFalse(TEXT("E does nothing"), Stage.Player->Interact());

	// What opens a window: its name.
	struct FThing { EAAPieceType Type; const TCHAR* Name; const TCHAR* Window; };
	for (const FThing& Thing : { FThing{ EAAPieceType::Bloomery, TEXT("Bloomery"), TEXT("Machine") }, FThing{ EAAPieceType::Store, TEXT("Store"), TEXT("Machine") }, FThing{ EAAPieceType::Board, TEXT("Notice board"), TEXT("Board") } })
	{
		const int32 Id = Stage.Place(Thing.Type, FIntVector(3, 0, 0));
		const FAAPiece* Piece = Stage.Build->FindPiece(Id);
		if (!TestNotNull(Thing.Name, Piece))
		{
			continue;
		}
		// The board is a thin sheet of planks at the back of its cells: aim at what stands there, not at the middle of the cells.
		TArray<FAAPiecePart> Parts;
		AABuild::GetParts(*Piece, Parts);
		FBox Body(ForceInit);
		for (const FAAPiecePart& Part : Parts)
		{
			Body += FBox(Part.Min, Part.Max);
		}
		const FVector Middle = Body.GetCenter();
		Stage.LookAt(Middle);
		TestEqual(TEXT("the hint names it"), Hint(), FString(Thing.Name));
		TestTrue(TEXT("beside the crosshair"), Shows(DrawHud(Stage), Thing.Name));
		Stage.Press(EKeys::E);
		TestTrue(FString(Thing.Name) + TEXT(": E opens its window"), Stage.Player->GetWindows().IsOpen(Thing.Window));
		Stage.Press(EKeys::E);
		TestFalse(FString(Thing.Name) + TEXT(": and closes it"), Stage.Player->GetWindows().IsOpen());

		// From too far away neither the hint nor the key does anything.
		const FVector Here = Stage.Avatar->GetActorLocation();
		Stage.Avatar->SetActorLocation(Here - FVector(1500.0, 0.0, 0.0));
		Stage.LookAt(Middle);
		TestEqual(TEXT("out of reach"), Hint(), FString());
		TestFalse(TEXT("nor does E reach it"), Stage.Player->Interact());
		Stage.Avatar->SetActorLocation(Here);
		Stage.Build->RemovePiece(Id);
		Stage.World.Tick(2);
	}

	// A kiln waits to be told what to make: one sees it without opening its window. A stove that is off waits for nothing.
	for (const EAAPieceType Type : { EAAPieceType::Kiln, EAAPieceType::Stove })
	{
		const int32 Id = Stage.Place(Type, FIntVector(3, 0, 0));
		Stage.LookAt(FVector(AABuild::GetCells(FAAPiece(Type, FIntVector(3, 0, 0))).Min + AABuild::GetCells(FAAPiece(Type, FIntVector(3, 0, 0))).Max) * 0.5);
		const FString Name = AABuild::DisplayName(Type).ToString();
		TestEqual(Name + TEXT(", just placed"), Hint(), Type == EAAPieceType::Kiln ? Name + TEXT(": nothing chosen to make") : Name);
		TestTrue(Name + TEXT(": beside the crosshair, whole"), Shows(DrawHud(Stage), Hint()));
		if (Type == EAAPieceType::Kiln)
		{
			Stage.Heat->SetRecipes(Id, { TEXT("charcoal") });
			TestEqual(TEXT("told what to make: its name"), Hint(), Name);
		}
		Stage.Build->RemovePiece(Id);
		Stage.World.Tick(2);
	}

	// A wall seen past a press: E reaches for the press beside the crosshair. With the remover in the hand the wall is red and
	// named below, and no other name stands at the crosshair. E does what it did.
	{
		UAABuildToolComponent* Tool = Stage.Player->GetBuildTool();
		const int32 Press = Stage.Place(EAAPieceType::Press, FIntVector(3, 0, 0));
		const int32 Wall = Stage.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(6, 1, 0), 0));
		TestTrue(TEXT("a press and a wall behind it"), Press != 0 && Wall != 0);
		Tool->SelectRemove();
		double Past = 0.5;
		for (; Past < 5.0; Past += 0.05)
		{
			Stage.LookAt(FVector(6.0, Past, 1.6));
			const FAAPiece* Used = Stage.Player->PickForUse();
			if (Tool->GetRemoveTargetId() == Wall && Used && Used->Id == Press)
			{
				break;
			}
		}
		// Where the models are not built, a gray box fills the press's whole place, and nobody sees past it but outside E's reach.
		const bool bShape = FAAMachineModels::Get().IsAvailable();
		TestTrue(FString::Printf(TEXT("the wall in the crosshair, the press beside it (%.2f)"), Past), Past < 5.0 || !bShape);
		if (Past < 5.0)
		{
			TestEqual(TEXT("the remover: no name of the press"), Hint(), FString());
			const FAAHudPainter Painter = DrawHud(Stage);
			TestTrue(TEXT("but that of the wall below"), Shows(Painter, TEXT("Timber wall")) && !Shows(Painter, TEXT("Press")));
			TestTrue(TEXT("E still opens its window"), Stage.Player->Interact() && Stage.Player->GetWindows().IsOpen(TEXT("Machine")));
			TestTrue(TEXT("and closes it"), Stage.Player->Interact() && !Stage.Player->GetWindows().IsOpen());
			Tool->SelectSlot(0);
			Stage.World.Tick(3);
			TestEqual(TEXT("the remover put away: the press again"), Hint(), FString(TEXT("Press")));
			Tool->SelectPiece(EAAPieceType::Stove);
			Stage.World.Tick(3);
			TestEqual(TEXT("and with a piece in the hand"), Hint(), FString(TEXT("Press")));
		}
		// Wherever one looks about the press: it is named where it is what would go, and nowhere else, though E reaches for it.
		Tool->SelectRemove();
		int32 Named = 0;
		int32 Reached = 0;
		for (double Y = -1.0; Y < 4.0; Y += 0.2)
		{
			for (double Z = 0.2; Z < 3.4; Z += 0.4)
			{
				Stage.LookAt(FVector(3.0, Y, Z));
				const FAAPiece* Used = Stage.Player->PickForUse();
				const bool bGoes = Used && Used->Id == Tool->GetRemoveTargetId();
				Named += bGoes ? 1 : 0;
				Reached += Used && !bGoes ? 1 : 0;
				TestEqual(FString::Printf(TEXT("towards 3, %.1f, %.1f with piece %d to go"), Y, Z, Tool->GetRemoveTargetId()), Hint(), FString(bGoes ? TEXT("Press") : TEXT("")));
			}
		}
		TestTrue(FString::Printf(TEXT("named %d times, and %d times E would open what doesn't go"), Named, Reached), Named > 10 && (Reached > 3 || !bShape));
		Stage.LookAt(FVector(AABuild::GetCells(FAAPiece(EAAPieceType::Press, FIntVector(3, 0, 0))).Min + AABuild::GetCells(FAAPiece(EAAPieceType::Press, FIntVector(3, 0, 0))).Max) * 0.5);
		TestEqual(TEXT("the press itself would go"), Tool->GetRemoveTargetId(), Press);
		TestEqual(TEXT("so it is named"), Hint(), FString(TEXT("Press")));
		Stage.Build->RemovePiece(Press);
		Stage.Build->RemovePiece(Wall);
		const int32 Door = Stage.Build->PlacePiece(FAAPiece(EAAPieceType::DoorWall, FIntVector(3, -2, 0), 2));
		FVector Low = FVector::ZeroVector;
		FVector High = FVector::ZeroVector;
		TestTrue(TEXT("a doorway"), AABuild::GetOpeningHole(*Stage.Build->FindPiece(Door), Low, High));
		Stage.LookAt((Low + High) * 0.5);
		TestEqual(TEXT("a door in the crosshair would go"), Tool->GetRemoveTargetId(), Door);
		TestEqual(TEXT("and E opens it"), Hint(), FString(TEXT("Open")));
		Tool->SelectSlot(0);
		Stage.Build->RemovePiece(Door);
		Stage.World.Tick(3);
	}

	// Doors and vents: what E would do now.
	for (const EAAPieceType Type : { EAAPieceType::DoorWall, EAAPieceType::WallVent })
	{
		const int32 Id = Stage.Build->PlacePiece(FAAPiece(Type, FIntVector(3, -2, 0), 2));
		const FAAPiece* Piece = Stage.Build->FindPiece(Id);
		if (!TestNotNull(TEXT("a wall with an opening"), Piece))
		{
			continue;
		}
		FVector Low = FVector::ZeroVector;
		FVector High = FVector::ZeroVector;
		TestTrue(TEXT("it has a hole"), AABuild::GetOpeningHole(*Piece, Low, High));
		Stage.LookAt((Low + High) * 0.5);
		const FString Name = AABuild::TypeId(Type);
		TestEqual(Name + TEXT(" shut"), Hint(), FString(TEXT("Open")));
		Stage.Press(EKeys::E);
		TestTrue(Name + TEXT(": E opens it"), Stage.Build->FindPiece(Id)->bDoorOpen);
		TestEqual(Name + TEXT(" open"), Hint(), FString(TEXT("Shut")));
		Stage.Press(EKeys::E);
		TestFalse(Name + TEXT(": E shuts it"), Stage.Build->FindPiece(Id)->bDoorOpen);
		Stage.Build->RemovePiece(Id);
		Stage.World.Tick(2);
	}

	// While the leaf swings the doorway is the door's: the hint names what stands behind it when one sees that, and
	// a second E shuts the door again.
	{
		const int32 Door = Stage.Build->PlacePiece(FAAPiece(EAAPieceType::DoorWall, FIntVector(3, -1, 0), 2));
		const int32 Behind = Stage.Place(EAAPieceType::Store, FIntVector(3, 0, 0));
		Stage.World.Tick(2);
		Stage.LookAt(FVector(4.0, 0.5, 1.2));
		TestEqual(TEXT("shut, before the store"), Hint(), FString(TEXT("Open")));
		TArray<FString> Said;
		TestTrue(TEXT("E opens it"), Stage.Player->Interact());
		for (int32 Frame = 0; Frame < 60; ++Frame)
		{
			Said.Add(Hint());
			Stage.World.Tick(1);
		}
		const int32 First = Said.IndexOfByKey(FString(TEXT("Store")));
		TestTrue(FString::Printf(TEXT("'Shut' while the leaf swings (half a second, %d frames), then the store"), First), First >= 28 && First <= 32);
		for (int32 Frame = 0; Frame < Said.Num(); ++Frame)
		{
			TestEqual(FString::Printf(TEXT("frame %d"), Frame), Said[Frame], FString(Frame < First ? TEXT("Shut") : TEXT("Store")));
		}
		Stage.Build->SetDoorOpen(Door, false);
		Stage.World.Tick(60);
		TestTrue(TEXT("E"), Stage.Player->Interact());
		Stage.World.Tick(6);
		TestTrue(TEXT("and E again"), Stage.Player->Interact());
		TestTrue(TEXT("opens and shuts the door, and no window"), !Stage.Build->FindPiece(Door)->bDoorOpen && !Stage.Player->GetWindows().IsOpen());
		Stage.Build->RemovePiece(Behind);
		Stage.Build->RemovePiece(Door);
		Stage.World.Tick(2);
	}

	// In a doorway E does nothing: the leaf would go through him. It says so, once he stands still.
	{
		const FString Why = TEXT("The door can't shut: you stand in it");
		const int32 Door = Stage.Build->PlacePiece(FAAPiece(EAAPieceType::DoorWall, FIntVector(3, -1, 0), 2));  // its doorway: y 0 to 1
		Stage.Build->SetDoorOpen(Door, true);
		auto StandAt = [&Stage](double X)
		{
			Stage.Avatar->SetActorLocation(FVector(X, 50.0, 95.0));
			Stage.World.Tick(30);
			Stage.LookAt(FVector(X / 100.0 + 5.0, 0.5, 1.6));
		};
		for (const double X : { 275.0, 300.0, 325.0 })
		{
			StandAt(X);
			TestTrue(TEXT("no hint in the doorway"), Hint().IsEmpty() && Stage.Player->GetDoorwayStoodIn() && Stage.Player->GetDoorwayStoodIn()->Id == Door);
			const FAAHudPainter Painter = DrawHud(Stage);
			TestTrue(TEXT("but a word why"), Shows(Painter, Why));
			TestFalse(TEXT("without a key"), Painter.GetMarks().ContainsByPredicate([](const FAAHudPainter::FMark& Mark) { return Mark.Text == TEXT("E") && FMath::Abs(Mark.Area.GetCenter().Y - 592.0) < 20.0; }));
			Stage.Press(EKeys::E);
			TestTrue(TEXT("the door stays open"), Stage.Build->FindPiece(Door)->bDoorOpen);
		}
		// Whoever walks through is not told.
		Stage.Avatar->MoveInput(FVector2D(0.0, 1.0));
		for (int32 Frame = 0; Frame < 12; ++Frame)
		{
			Stage.Avatar->MoveInput(FVector2D(0.0, -1.0));
			Stage.World.Tick(1);
		}
		TestTrue(TEXT("on his way through"), Stage.Player->GetDoorwayStoodIn() && !Shows(DrawHud(Stage), Why));
		// A step before it he can shut it, and stands free.
		StandAt(250.0);
		TestEqual(TEXT("before the doorway"), Hint(), FString(TEXT("Shut")));
		TestFalse(TEXT("no other word there"), Shows(DrawHud(Stage), Why));
		const FVector Stood = Stage.Avatar->GetActorLocation();
		Stage.Press(EKeys::E);
		TestFalse(TEXT("E shuts it"), Stage.Build->FindPiece(Door)->bDoorOpen);
		Stage.World.Tick(60);
		TestTrue(TEXT("and doesn't push him"), FVector::Dist2D(Stage.Avatar->GetActorLocation(), Stood) < 1.0);
		Stage.Build->RemovePiece(Door);
		Stage.Avatar->SetActorLocation(FVector(0.0, 0.0, 95.0));
		Stage.World.Tick(30);
	}

	// A plain wall is good for nothing.
	Stage.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(3, -2, 0), 2));
	Stage.LookAt(FVector(3.0, 0.0, 1.5));
	TestEqual(TEXT("a wall"), Hint(), FString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHudKeysTest, "AboveAmbient.Hud.KeysAndMessages", AATests::Flags)
bool FAAHudKeysTest::RunTest(const FString& Parameters)
{
	using namespace AAPanelTests;
	FStage Stage;
	if (!Stage.Begin(*this))
	{
		return false;
	}
	const AAAHUD* Hud = Cast<AAAHUD>(Stage.Player->GetHUD());
	if (!TestNotNull(TEXT("the HUD"), Hud))
	{
		return false;
	}
	FAAWindows& Windows = Stage.Player->GetWindows();

	// After the start: the first keys to know. A message goes before them.
	const FString LastOfLine = TEXT("All keys");
	TestTrue(TEXT("the first keys"), Shows(DrawHud(Stage), LastOfLine));
	Stage.Player->SetNotice(TEXT("Saved 17 pieces"));
	FAAHudPainter Painter = DrawHud(Stage);
	TestTrue(TEXT("a message"), Shows(Painter, TEXT("Saved 17 pieces")));
	TestFalse(TEXT("alone"), Shows(Painter, LastOfLine));
	Stage.Player->SetNotice(FString());
	TestTrue(TEXT("and then the keys again"), Shows(DrawHud(Stage), LastOfLine));

	// A message stays as long as it takes to read: four seconds, a long one longer.
	const FString Short = TEXT("Game saved");
	const FString Long = TEXT("Assembler 2: Waits for 4 iron plate, 6 iron rod and 2 coil. And 3 more.");
	Stage.Player->SetNotice(Short);
	Stage.World.Tick(210);
	TestEqual(TEXT("three and a half seconds later"), Stage.Player->GetNotice(), Short);
	Stage.World.Tick(60);
	TestEqual(TEXT("and a second later"), Stage.Player->GetNotice(), FString());
	Stage.Player->SetNotice(Long);
	Stage.World.Tick(360);
	TestEqual(TEXT("six seconds for a long one"), Stage.Player->GetNotice(), Long);
	Stage.World.Tick(240);
	TestEqual(TEXT("not ten"), Stage.Player->GetNotice(), FString());

	// H, and every way to close the list.
	for (const FKey& Closes : { EKeys::H, EKeys::E, EKeys::Q, EKeys::Escape })
	{
		Stage.Press(EKeys::H);
		TestTrue(TEXT("H opens the list"), Windows.IsOpen(TEXT("Keys")));
		Painter = DrawHud(Stage);
		TestTrue(TEXT("with what every key does"), Shows(Painter, TEXT("All pieces and machines")) && Shows(Painter, TEXT("Load what F6 saved")));
		Stage.Press(Closes);
		TestFalse(Closes.ToString() + TEXT(" closes it"), Windows.IsOpen());
	}
	TestFalse(TEXT("who has seen the list needs no line"), Shows(DrawHud(Stage), LastOfLine));
	Stage.Press(EKeys::H);
	Stage.Press(EKeys::Two);
	TestFalse(TEXT("a number takes a piece and closes the list"), Windows.IsOpen());
	TestTrue(TEXT("a wall is in the hand"), Stage.Player->GetBuildTool()->GetSlot() == 2);
	Stage.Press(EKeys::Two);
	TestTrue(TEXT("and away again"), Stage.Player->GetBuildTool()->IsAway());
	Stage.Press(EKeys::H);
	DrawHud(Stage);
	Windows.SetCursor(FVector2D(960.0, 540.0));
	Stage.Press(EKeys::LeftMouseButton);
	TestTrue(TEXT("a click on it"), Windows.IsOpen(TEXT("Keys")));
	Windows.SetCursor(FVector2D(100.0, 540.0));
	Stage.Press(EKeys::LeftMouseButton);
	TestFalse(TEXT("a click beside it"), Windows.IsOpen());

	// F3: hidden from players until asked for.
	TestTrue(TEXT("no developers' box"), !Hud->ShowsDeveloperBox() && !Shows(DrawHud(Stage), TEXT("ms/tick")));
	Stage.Press(EKeys::F3);
	TestTrue(TEXT("F3 shows it"), Hud->ShowsDeveloperBox() && Shows(DrawHud(Stage), TEXT("ms/tick")));
	Stage.Press(EKeys::F3);
	TestTrue(TEXT("and hides it"), !Hud->ShowsDeveloperBox() && !Shows(DrawHud(Stage), TEXT("ms/tick")));

	// Fast time as it is: the speed that is asked for while it rises, and nothing once it is over.
	// A busy PC makes no difference: the frames here have a fixed length, and nothing is measured while the speed rises.
	Stage.Player->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Pressed, 1.0f));
	Stage.World.Tick(30);
	Painter = DrawHud(Stage);
	TestTrue(TEXT("rising"), Shows(Painter, TEXT("4x")) || Shows(Painter, TEXT("5x")));
	TestFalse(TEXT("no word of a limit yet"), Shows(Painter, TEXT("PC's limit")));  // "of" alone also stands in an order: "0 of 10 plates"
	Stage.Player->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Released, 0.0f));
	Stage.World.Tick(2);
	Painter = DrawHud(Stage);
	TestFalse(TEXT("over"), Shows(Painter, TEXT("4x")) || Shows(Painter, TEXT("5x")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHudKeyListTest, "AboveAmbient.Hud.EveryKeyIsInTheList", AATests::Flags)
bool FAAHudKeyListTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	AAAPlayerController* Player = World->SpawnActor<AAAPlayerController>();
	const UInputMappingContext* Context = Player ? Player->GetMappingContext() : nullptr;
	if (!TestNotNull(TEXT("the key mapping"), Context))
	{
		return false;
	}
	TSet<FString> Listed;
	for (const AAPanels::FKeyLine& Line : AAPanels::AllKeys())
	{
		for (const FText& Key : Line.Keys)
		{
			Listed.Add(Key.ToString());
		}
		TestFalse(TEXT("every line says something"), Line.Does.IsEmpty());
	}
	const TMap<FKey, FString> Names = {
		{ EKeys::Mouse2D, TEXT("Mouse") }, { EKeys::LeftMouseButton, TEXT("Left mouse") }, { EKeys::LeftShift, TEXT("Shift") }, { EKeys::SpaceBar, TEXT("Space") },
		{ EKeys::One, TEXT("1") }, { EKeys::Two, TEXT("1") }, { EKeys::Three, TEXT("1") }, { EKeys::Four, TEXT("1") }, { EKeys::Five, TEXT("1") }, { EKeys::Six, TEXT("1") }, { EKeys::Seven, TEXT("1") }, { EKeys::Eight, TEXT("1") }, { EKeys::Nine, TEXT("1") }, { EKeys::Zero, TEXT("0") },  // "1 to 0"
	};
	TMap<FKey, FString> Actions;
	for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
	{
		const FString* Name = Names.Find(Mapping.Key);
		const FString Cap = Name ? *Name : Mapping.Key.ToString();
		TestTrue(Mapping.Key.ToString() + TEXT(" is in the list"), Listed.Contains(Cap));
		TestFalse(Mapping.Key.ToString() + TEXT(" does one thing"), Actions.Contains(Mapping.Key));
		Actions.Add(Mapping.Key, Mapping.Action ? Mapping.Action->GetName() : FString());
	}
	TestEqual(TEXT("H"), Actions.FindRef(EKeys::H), FString(TEXT("IA_KeyList")));
	TestEqual(TEXT("F3"), Actions.FindRef(EKeys::F3), FString(TEXT("IA_DeveloperBox")));
	TestEqual(TEXT("B"), Actions.FindRef(EKeys::B), FString(TEXT("IA_BuildMenu")));
	TestEqual(TEXT("F"), Actions.FindRef(EKeys::F), FString(TEXT("IA_Fast")));
	return true;
}

#endif
