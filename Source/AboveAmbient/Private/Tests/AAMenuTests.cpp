#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildMenu.h"
#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAGameWindows.h"
#include "AAGoods.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AAPanels.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"

namespace AAMenuTest
{
	/** Screens in pixels: 5:4, 4:3, 16:10 small and large, 16:9 small and large, and three very wide ones. */
	const FVector2D Screens[] = { { 1280.0, 1024.0 }, { 1024.0, 768.0 }, { 1280.0, 800.0 }, { 1728.0, 1080.0 }, { 2560.0, 1600.0 }, { 1280.0, 720.0 }, { 1920.0, 1080.0 }, { 3840.0, 2160.0 },
		{ 2560.0, 1080.0 }, { 5120.0, 1440.0 }, { 7680.0, 2160.0 } };

	struct FMenuRig
	{
		AATests::FTestWorld World;
		UAABuildSubsystem* Build = nullptr;
		UAAHeatBridgeSubsystem* Heat = nullptr;
		UAAEconomySubsystem* Economy = nullptr;
		AAAPlayerController* Controller = nullptr;
		UAABuildToolComponent* Tool = nullptr;
		int32 StoreId = 0;

		FMenuRig()
		{
			Build = World->GetSubsystem<UAABuildSubsystem>();
			Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
			Economy = World->GetSubsystem<UAAEconomySubsystem>();
			FString Error;
			Controller = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(0.0, 0.0, 200.0)));
			Tool = Controller ? Controller->GetBuildTool() : nullptr;
			World.Tick(60);
		}

		bool IsReady() const { return Build && Heat && Economy && Tool && Controller->GetPawn(); }

		void AddStore(const FAAGoods& Goods)
		{
			StoreId = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(-12, 0, 0)));
			if (!Goods.IsEmpty())
			{
				Heat->PutGoods(StoreId, Goods);
			}
		}

		void Tap(const FKey& Key)
		{
			Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f));
			World.Tick(2);
			Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.0f));
			World.Tick(2);
		}

		void Look(double Pitch, double Yaw)
		{
			Controller->SetControlRotation(FRotator(Pitch, Yaw, 0.0));
			World.Tick(2);
		}
	};

	/** All that was written, one text a line. */
	FString Written(const FAAHudPainter& Painter)
	{
		FString All;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			All += Mark.Text.IsEmpty() ? FString() : Mark.Text.Replace(TEXT("\u00A0"), TEXT(" ")) + TEXT("\n");
		}
		return All;
	}

	/** Every text on the screen, readable, and none over another. */
	void CheckTexts(FAutomationTestBase& Test, const FString& What, const FAAHudPainter& Painter, const FBox2D& Inside)
	{
		TArray<FAAHudPainter::FMark> Texts;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			if (Mark.Text.IsEmpty())
			{
				continue;
			}
			Test.TestTrue(FString::Printf(TEXT("%s: '%s' is on it (%s in %s)"), *What, *Mark.Text, *Mark.Area.ToString(), *Inside.ToString()),
				Mark.Area.Min.X >= Inside.Min.X && Mark.Area.Min.Y >= Inside.Min.Y && Mark.Area.Max.X <= Inside.Max.X && Mark.Area.Max.Y <= Inside.Max.Y);
			Test.TestTrue(FString::Printf(TEXT("%s: '%s' is large enough (%.1f)"), *What, *Mark.Text, Mark.TextSize), Mark.TextSize >= 14.99);
			for (const FAAHudPainter::FMark& Other : Texts)
			{
				const double Wide = FMath::Min(Mark.Area.Max.X, Other.Area.Max.X) - FMath::Max(Mark.Area.Min.X, Other.Area.Min.X);
				const double Tall = FMath::Min(Mark.Area.Max.Y, Other.Area.Max.Y) - FMath::Max(Mark.Area.Min.Y, Other.Area.Min.Y);
				Test.TestFalse(FString::Printf(TEXT("%s: '%s' lies over '%s'"), *What, *Mark.Text, *Other.Text), Wide > 1.0 && Tall > 1.0);
			}
			Texts.Add(Mark);
		}
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMenuLayoutTest, "AboveAmbient.Menu.LayoutFitsEveryScreen", AATests::Flags)
bool FAAMenuLayoutTest::RunTest(const FString& Parameters)
{
	const FKey Taken[] = { EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::LeftShift, EKeys::RightShift, EKeys::SpaceBar, EKeys::E, EKeys::Q, EKeys::F, EKeys::V,
		EKeys::Escape, EKeys::B, EKeys::R, EKeys::H, EKeys::F6, EKeys::F7 };
	// How high the words get in the two rows: hardly any, the usual, and more than there ever are.
	const TPair<double, double> WordsHigh[] = { { 30.0, 60.0 }, { 77.0, 245.0 }, { 156.0, 298.0 }, { 207.0, 254.0 }, { 253.0, 270.0 } };
	for (int32 Case = 0; Case < UE_ARRAY_COUNT(Screens) * UE_ARRAY_COUNT(WordsHigh); ++Case)
	{
		const FVector2D& Screen = Screens[Case / UE_ARRAY_COUNT(WordsHigh)];
		const TPair<double, double>& High = WordsHigh[Case % UE_ARRAY_COUNT(WordsHigh)];
		const double Wide = Screen.X * 1080.0 / Screen.Y;
		const FString Name = FString::Printf(TEXT("%.0f x %.0f, words %.0f and %.0f high"), Screen.X, Screen.Y, High.Key, High.Value);
		const FAABuildMenuLayout Layout(Wide, High.Key, High.Value);
		TestTrue(Name + TEXT(": the window is on the screen, below the line at the top and well above the bottom"),
			Layout.Panel.Min.X >= 0.0 && Layout.Panel.Min.Y >= AAPanels::WindowTop && Layout.Panel.Max.X <= Wide && Layout.Panel.Max.Y <= 1080.0 - 24.0 + 0.01);
		TestTrue(Name + TEXT(": the mouse pointer starts on no tile"), Layout.FindTile(FVector2D(Wide * 0.5, 540.0)) == nullptr);
		TestTrue(Name + TEXT(": in its middle"), FMath::IsNearlyEqual(Layout.Panel.GetCenter().X, Wide * 0.5, 0.01));

		TSet<FKey> Keys;
		TMap<EAAPieceType, int32> Seen;
		for (const FAABuildMenuLayout::FTile& Tile : Layout.Tiles)
		{
			const FString What = Name + TEXT(", key ") + Tile.Key.ToString();
			TestTrue(What + TEXT(": in the window"), Layout.Panel.IsInside(Tile.Box.Min) && Layout.Panel.IsInside(Tile.Box.Max));
			TestTrue(What + TEXT(": large enough to hit"), Tile.Box.GetSize().X >= 140.0 && Tile.Box.GetSize().Y >= 40.0);
			TestFalse(What + TEXT(": twice"), Keys.Contains(Tile.Key));
			for (const FKey& Key : Taken)
			{
				TestFalse(What + TEXT(": the player needs it for something else"), Tile.Key == Key);
			}
			Keys.Add(Tile.Key);
			++Seen.FindOrAdd(Tile.Type);
			for (const FAABuildMenuLayout::FTile& Other : Layout.Tiles)
			{
				TestFalse(What + TEXT(": over another tile"), &Tile != &Other && Tile.Box.Intersect(Other.Box));
			}
			if (Tile.Type != EAAPieceType::Count)
			{
				TestTrue(What + TEXT(": its picture can be seen"), Tile.Box.IsInside(Tile.Picture) && Tile.Picture.GetSize().Y >= 40.0);
				TestTrue(What + TEXT(": the words have their place under it"), Tile.Box.Max.Y - Tile.Picture.Max.Y - FAABuildMenuLayout::WordsBelow >= (Tile.Row == 0 ? High.Key : High.Value));
			}
			TestTrue(What + TEXT(": found by its key"), Layout.FindTile(Tile.Key) == &Tile);
			TestTrue(What + TEXT(": found at its middle"), Layout.FindTile(Tile.Box.GetCenter()) == &Tile);
		}
		TestTrue(Name + TEXT(": nothing beside the tiles"), Layout.FindTile(Layout.Panel.Min + FVector2D(2.0, 2.0)) == nullptr && Layout.FindTile(EKeys::W) == nullptr);

		// Every piece once, the remover once, the board not at all.
		for (uint8 Index = 0; Index <= static_cast<uint8>(EAAPieceType::Count); ++Index)
		{
			const EAAPieceType Type = static_cast<EAAPieceType>(Index);
			TestEqual(FString::Printf(TEXT("%s: tiles of type %d"), *Name, Index), Seen.FindRef(Type), Type == EAAPieceType::Count || UAAEconomySubsystem::CanBeBuilt(Type) ? 1 : 0);
		}
		// The keys 1 to 7 mean the same with and without the menu.
		const FKey Numbers[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven };
		for (int32 Slot = 1; Slot <= UAABuildToolComponent::NumSlots; ++Slot)
		{
			const FAABuildMenuLayout::FTile* Tile = Layout.FindTile(Numbers[Slot - 1]);
			EAAPieceType Type = EAAPieceType::Count;
			UAABuildToolComponent::SlotPieceType(Slot, Type);
			TestTrue(FString::Printf(TEXT("%s: key %d as without the menu"), *Name, Slot), Tile && Tile->Type == Type);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMenuKeysTest, "AboveAmbient.Menu.EveryKeyAndClick", AATests::Flags)
bool FAAMenuKeysTest::RunTest(const FString& Parameters)
{
	FMenuRig Rig;
	if (!TestTrue(TEXT("A player"), Rig.IsReady()))
	{
		return false;
	}
	FAAWindows& Windows = Rig.Controller->GetWindows();
	// Where things are in the menu that is open, on this screen.
	auto Opened = [&Windows](const FVector2D& Screen = FVector2D(1920.0, 1080.0))
	{
		FAAHudPainter Painter(Screen.X, Screen.Y);
		Windows.Draw(Painter);
		const FAABuildMenuLayout* Open = AABuildMenu::GetOpenLayout(Windows);
		return Open ? *Open : FAABuildMenuLayout(Painter.Width());
	};
	const FAABuildMenuLayout Layout(1920.0);
	auto InHand = [&Rig](EAAPieceType Type)
	{
		return Type == EAAPieceType::Count ? Rig.Tool->IsRemoving() : !Rig.Tool->IsRemoving() && Rig.Tool->GetSelected() == Type;
	};
	for (const FAABuildMenuLayout::FTile& Tile : Layout.Tiles)
	{
		const FString Name = Tile.Type == EAAPieceType::Count ? FString(TEXT("Remove")) : FString(AABuild::TypeId(Tile.Type));
		// Two keys.
		Rig.Tool->PutAway();
		Rig.Tap(EKeys::B);
		TestTrue(Name + TEXT(": B opens the menu"), Windows.IsOpen(TEXT("Build")));
		Rig.Tap(Tile.Key);
		TestTrue(FString::Printf(TEXT("%s: %s takes it"), *Name, *Tile.Key.ToString()), InHand(Tile.Type));
		TestFalse(Name + TEXT(": and closes the menu"), Windows.IsOpen());

		// A key and a click, also with the same piece in the hand already.
		Rig.Tap(EKeys::B);
		Windows.SetCursor(Opened().FindTile(Tile.Key)->Box.GetCenter());
		Rig.Tap(EKeys::LeftMouseButton);
		TestTrue(Name + TEXT(": a click takes it"), InHand(Tile.Type));
		TestFalse(Name + TEXT(": and closes the menu"), Windows.IsOpen());
	}
	TestEqual(TEXT("Clicks in the menu built nothing"), Rig.Build->GetPieces().Num(), 0);

	// Every way to close it leaves the hand as it was.
	Rig.Tool->SelectPiece(EAAPieceType::Kiln);
	for (const FKey& Key : { EKeys::B, EKeys::E, EKeys::Q, EKeys::Escape })
	{
		Rig.Tap(EKeys::B);
		TestTrue(TEXT("Open"), Windows.IsOpen(TEXT("Build")));
		Rig.Tap(Key);
		TestFalse(Key.ToString() + TEXT(" closes it"), Windows.IsOpen());
		TestTrue(Key.ToString() + TEXT(": the kiln is still in the hand"), InHand(EAAPieceType::Kiln));
	}
	Rig.Tap(EKeys::B);
	Windows.SetCursor(Opened().Panel.Min + FVector2D(5.0, 5.0));
	Rig.Tap(EKeys::LeftMouseButton);
	TestTrue(TEXT("A click between the tiles does nothing"), Windows.IsOpen(TEXT("Build")) && InHand(EAAPieceType::Kiln));
	Windows.SetCursor(Opened().Panel.Min - FVector2D(20.0, 20.0));
	Rig.Tap(EKeys::LeftMouseButton);
	TestTrue(TEXT("A click beside the window closes it"), !Windows.IsOpen() && InHand(EAAPieceType::Kiln));
	TestEqual(TEXT("Still nothing built"), Rig.Build->GetPieces().Num(), 0);

	// The mouse pointer starts in the middle of the screen: on no tile, on any screen.
	Rig.Tap(EKeys::B);
	for (const FVector2D& Screen : Screens)
	{
		const double Wide = Screen.X * 1080.0 / Screen.Y;
		TestTrue(FString::Printf(TEXT("%.0f x %.0f: nothing is chosen by opening the menu"), Screen.X, Screen.Y), Opened(Screen).FindTile(FVector2D(Wide * 0.5, 540.0)) == nullptr);
	}
	Rig.Tap(EKeys::B);
	TestNull(TEXT("no menu, no tiles"), AABuildMenu::GetOpenLayout(Windows));

	// The player can walk with the menu open.
	Rig.Tap(EKeys::B);
	const FVector Before = Rig.Controller->GetPawn()->GetActorLocation();
	Rig.Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W, IE_Pressed, 1.0f));
	Rig.World.Tick(60);
	Rig.Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W, IE_Released, 0.0f));
	TestTrue(TEXT("W walks behind the menu"), FVector::Dist2D(Before, Rig.Controller->GetPawn()->GetActorLocation()) > 100.0);
	TestTrue(TEXT("which stays open"), Windows.IsOpen(TEXT("Build")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMenuNeedsTest, "AboveAmbient.Menu.SaysWhatAMachineMakesGivesAndBears", AATests::Flags)
bool FAAMenuNeedsTest::RunTest(const FString& Parameters)
{
	FMenuRig Rig;
	if (!TestTrue(TEXT("A player"), Rig.IsReady()))
	{
		return false;
	}
	// How the tiles call the goods. Slag comes along with others and is not what a machine is for.
	const TMap<FName, FString> Words = {
		{ TEXT("timber"), TEXT("timber") }, { TEXT("charcoal"), TEXT("charcoal") }, { TEXT("clay"), TEXT("clay") }, { TEXT("brick"), TEXT("bricks") }, { TEXT("limestone"), TEXT("limestone") },
		{ TEXT("quicklime"), TEXT("quicklime") }, { TEXT("native_copper"), TEXT("from copper") }, { TEXT("soft_copper"), TEXT("soft copper") }, { TEXT("copper_wire"), TEXT("wire") },
		{ TEXT("hematite_ore"), TEXT("from ore") }, { TEXT("crushed_hematite"), TEXT("crushed ore") }, { TEXT("iron_bloom"), TEXT("blooms") }, { TEXT("wrought_iron_bar"), TEXT("bars") },
		{ TEXT("iron_plate"), TEXT("plates") }, { TEXT("iron_rod"), TEXT("rods") }, { TEXT("frame"), TEXT("frames") }, { TEXT("coil"), TEXT("coils") }, { TEXT("slag"), FString() } };
	const EAAPieceType Machines[] = { EAAPieceType::Stove, EAAPieceType::Bloomery, EAAPieceType::Kiln, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler };

	// The menu, with the pointer on every tile: what stands in a machine's tile, or beside the remover on a narrow screen.
	FAAWindows& Windows = Rig.Controller->GetWindows();
	Rig.Tap(EKeys::B);
	for (const FVector2D& Screen : Screens)
	{
		FAAHudPainter First(Screen.X, Screen.Y);
		Windows.Draw(First);
		const FAABuildMenuLayout Layout = *AABuildMenu::GetOpenLayout(Windows);
		for (const FAABuildMenuLayout::FTile& Pointed : Layout.Tiles)
		{
			const FString What = FString::Printf(TEXT("%.0f x %.0f, pointer on %s"), Screen.X, Screen.Y, Pointed.Type == EAAPieceType::Count ? TEXT("Remove") : AABuild::TypeId(Pointed.Type));
			FAAHudPainter Painter(Screen.X, Screen.Y);
			Windows.SetCursor(Pointed.Box.GetCenter());
			Windows.Draw(Painter);
			CheckTexts(*this, What, Painter, Layout.Panel);
			if (!AABuild::IsMachine(Pointed.Type))
			{
				continue;
			}
			const FAABuildMenuLayout::FTile* Remover = Layout.FindTile(EKeys::Seven);
			FString Said;
			for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
			{
				const bool bThere = Layout.bNarrow ? Mark.Area.Min.Y >= Remover->Box.Min.Y && Mark.Area.Min.X > Remover->Box.Max.X : Pointed.Box.IsInsideOrOn(Mark.Area.Min);
				Said += bThere && !Mark.Text.IsEmpty() ? Mark.Text.Replace(TEXT("\u00A0"), TEXT(" ")) + TEXT(" ") : FString();
			}
			for (const FAARecipeView& Recipe : Rig.Heat->GetRecipesFor(Pointed.Type))
			{
				for (const FAAGoods* Goods : { &Recipe.In, &Recipe.Out })
				{
					for (const FAAGoodsLine& Line : Goods->Lines)
					{
						const FString* Word = Words.Find(Line.Item);
						TestTrue(FString::Printf(TEXT("%s: %s has %s in '%s'"), *What, *Recipe.Id.ToString(), *Line.Item.ToString(), *Said), Word && Said.Contains(*Word));
					}
				}
			}
			for (const FAAFireView::FFuel& Fuel : Rig.Heat->GetFireOf(Pointed.Type).Fuels)
			{
				// Of what one can have. "charcoal" has "coal" in it: whole words count.
				TestTrue(What + TEXT(": names what a stove burns"), Pointed.Type != EAAPieceType::Stove
					|| Said.Contains(TEXT(" ") + AAGoods::ItemName(Fuel.Item).ToString()) == Rig.Heat->CanBeHad(Fuel.Item));
			}
			for (const FText& Line : AAPanels::KindLines(Pointed.Type, Rig.Heat->GetRecipesFor(Pointed.Type), Rig.Heat->GetFireOf(Pointed.Type), Rig.Heat->GetLimitsOf(Pointed.Type), Rig.Heat->GetAmbientCelsius()))
			{
				TestTrue(FString::Printf(TEXT("%s: '%s' in '%s'"), *What, *Line.ToString(), *Said), Said.Contains(Line.ToString()));
			}
		}
	}

	// The lines themselves, as the data is today, on the evening of the arrival at -5 °C.
	auto LinesOf = [&Rig](EAAPieceType Type)
	{
		TArray<FString> Lines;
		for (const FText& Line : AAPanels::KindLines(Type, Rig.Heat->GetRecipesFor(Type), Rig.Heat->GetFireOf(Type), Rig.Heat->GetLimitsOf(Type), -5.0))
		{
			Lines.Add(Line.ToString());
		}
		return FString::Join(Lines, TEXT(" | "));
	};
	const FString Bears = TEXT("full speed from -5 to 70 °C, stops at -20 and 90 °C");
	TestEqual(TEXT("Stove"), LinesOf(EAAPieceType::Stove), FString(TEXT("gives 10 kW of heat | works at any temperature")));
	TestEqual(TEXT("Bloomery"), LinesOf(EAAPieceType::Bloomery), FString(TEXT("gives 19 kW of heat | hot after 43 min | works at any temperature")));
	TestEqual(TEXT("Kiln"), LinesOf(EAAPieceType::Kiln), FString(TEXT("gives 8 to 17 kW of heat | hot after 6 to 20 min | works at any temperature")));
	TestEqual(TEXT("Crusher"), LinesOf(EAAPieceType::Crusher), TEXT("gives 5 kW of heat | ") + Bears);
	TestEqual(TEXT("Press"), LinesOf(EAAPieceType::Press), TEXT("gives 8 kW of heat | ") + Bears);
	TestEqual(TEXT("Assembler"), LinesOf(EAAPieceType::Assembler), TEXT("gives 2 kW of heat | ") + Bears);
	TestEqual(TEXT("A store is no machine"), LinesOf(EAAPieceType::Store), FString());

	// And the game does what they say: every machine with every recipe, set up cold beside a full store.
	FAAGoods Plenty;
	for (const FName Item : AAGoods::AllItems())
	{
		Plenty.Add(Item, 5000.0);
	}
	Rig.AddStore(Plenty);
	const double Outdoors = Rig.Heat->GetAmbientCelsius();
	for (const EAAPieceType Type : Machines)
	{
		const FAAFireView Fire = Rig.Heat->GetFireOf(Type);
		TArray<FAARecipeView> Recipes = Rig.Heat->GetRecipesFor(Type);
		if (Recipes.Num() == 0)
		{
			Recipes.AddDefaulted();  // a stove
		}
		for (const FAARecipeView& Recipe : Recipes)
		{
			const FString What = FString::Printf(TEXT("%s, %s"), AABuild::TypeId(Type), *Recipe.Id.ToString());
			const int32 Id = Rig.Build->PlacePiece(FAAPiece(Type, FIntVector(4, 8, 0)));
			TestTrue(What + TEXT(": placed and told what to do"), Id != 0 && (Recipe.Id.IsNone() ? Rig.Heat->SetMachineOn(Id, true) : Rig.Heat->SetRecipes(Id, { Recipe.Id })));
			FAAMachineView View;
			double Seconds = 0.0;
			for (; Seconds < 200.0 && Rig.Heat->GetMachineView(Id, View) && View.Work != EAAWork::Working; Seconds += 0.1)
			{
				Rig.Heat->AdvanceSim(0.1, false);
			}
			const bool bHearth = Fire.HearthKilojoulesPerKelvin > 0.0;
			const double Expected = bHearth ? AAFuel::SecondsToHeat(Fire, Recipe.LowCelsius, Outdoors, Outdoors) : 0.0;
			TestEqual(What + TEXT(": minutes of the clock until it works"), AAPanels::ClockHours(Seconds) * 60.0, AAPanels::ClockHours(Expected) * 60.0, 1.0);
			Rig.Heat->AdvanceSim(150.0, false);
			double Given = 0.0;
			for (int32 Step = 0; Step < 100; ++Step)
			{
				Rig.Heat->AdvanceSim(0.1, false);
				Rig.Heat->GetMachineView(Id, View);
				Given += View.RoomKilowatts / 100.0;
			}
			const double Said = Fire.Fuels.Num() > 0 ? AAFuel::KilowattsGiven(Fire, Type, &Recipe, Outdoors) : Recipe.HeatKilowatts;
			TestEqual(What + TEXT(": kilowatts it gives"), Given, Said, 0.05 * Said);
			TestEqual(What + TEXT(": it has limits or none"), View.bHasLimits, Rig.Heat->GetLimitsOf(Type).bAny);
			Rig.Build->RemovePiece(Id);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMenuTextsTest, "AboveAmbient.Menu.SaysWhatThereIsAndWhatIsMissing", AATests::Flags)
bool FAAMenuTextsTest::RunTest(const FString& Parameters)
{
	FMenuRig Rig;
	if (!TestTrue(TEXT("A player"), Rig.IsReady()))
	{
		return false;
	}
	FAAWindows& Windows = Rig.Controller->GetWindows();
	auto Look = [&](const TCHAR* State)
	{
		FString Last;
		for (const FVector2D& Screen : Screens)
		{
			const FString What = FString::Printf(TEXT("%s, %.0f x %.0f"), State, Screen.X, Screen.Y);
			FAAHudPainter Painter(Screen.X, Screen.Y);
			Windows.Open(AAGameWindows::MakeBuildMenu(*Rig.Controller));
			Windows.Draw(Painter);
			const FAABuildMenuLayout Layout = *AABuildMenu::GetOpenLayout(Windows);
			CheckTexts(*this, What, Painter, Layout.Panel);
			TestTrue(FString::Printf(TEXT("%s: from %.0f to %.0f, clear of the line at the top and of the bottom"), *What, Layout.Panel.Min.Y, Layout.Panel.Max.Y),
				Layout.Panel.Min.Y >= AAPanels::WindowTop && Layout.Panel.Max.Y <= 1080.0 - 24.0 + 0.01);
			TestTrue(What + TEXT(": the pointer starts on no tile"), Layout.FindTile(FVector2D(Painter.Width() * 0.5, 540.0)) == nullptr);
			// What begins in a tile ends in it, and no row of them is higher than its words need.
			double Empty[2] = { 1000.0, 1000.0 };
			for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
			{
				const FAABuildMenuLayout::FTile* Tile = Mark.Text.IsEmpty() ? nullptr : Layout.FindTile(Mark.Area.Min);
				TestTrue(FString::Printf(TEXT("%s: '%s' stays in its tile"), *What, *Mark.Text), Tile == nullptr || Tile->Box.IsInsideOrOn(Mark.Area.Max));
				if (Tile && Tile->Row < 2)
				{
					Empty[Tile->Row] = FMath::Min(Empty[Tile->Row], Tile->Box.Max.Y - Mark.Area.Max.Y);
				}
			}
			TestTrue(FString::Printf(TEXT("%s: below the fullest tiles %.0f and %.0f units are empty"), *What, Empty[0], Empty[1]), Empty[0] <= 20.0 && Empty[1] <= 20.0);
			AddInfo(FString::Printf(TEXT("%s: window %.0f to %.0f, rows %.0f and %.0f, pictures %.0f and %.0f high"), *What, Layout.Panel.Min.Y, Layout.Panel.Max.Y,
				Layout.Tiles[0].Box.GetSize().Y, Layout.Tiles[7].Box.GetSize().Y, Layout.Tiles[0].Picture.GetSize().Y, Layout.Tiles[7].Picture.GetSize().Y));
			Last = Written(Painter);
			// The whole of it, not cut short: the station's hut was not paid for, and gives nothing back.
			TestTrue(What + TEXT(": what Remove gives back"), Last.Contains(TEXT("\nRemove\ngives back what you paid for it\n")));
		}
		return Last;
	};
	auto Says = [this](const TCHAR* State, const FString& All, const TCHAR* Text) { TestTrue(FString::Printf(TEXT("%s: it says '%s'"), State, Text), All.Contains(Text)); };
	auto SaysNot = [this](const TCHAR* State, const FString& All, const TCHAR* Text) { TestFalse(FString::Printf(TEXT("%s: it says '%s'"), State, Text), All.Contains(Text)); };

	FString All = Look(TEXT("Nothing"));
	Says(TEXT("Nothing"), All, TEXT("No store within 40 m"));
	Says(TEXT("Nothing"), All, TEXT("no crate left"));
	SaysNot(TEXT("Nothing"), All, TEXT("missing"));

	Rig.AddStore(FAAGoods());
	All = Look(TEXT("Bare"));
	Says(TEXT("Bare"), All, TEXT("nothing to build with"));
	// All of the price is missing: that is said once, and not the price above it as well.
	Says(TEXT("Bare"), All, TEXT("\n48 kg timber missing\n"));
	SaysNot(TEXT("Bare"), All, TEXT("\n48 kg timber\n"));

	Rig.Heat->PutGoods(Rig.StoreId, FAAGoods({ { TEXT("timber"), 41.0 }, { TEXT("brick"), 6.0 }, { TEXT("iron_rod"), 3.0 }, { TEXT("crushed_hematite"), 500.0 } }));
	All = Look(TEXT("Poor"));
	Says(TEXT("Poor"), All, TEXT("41 kg timber, 6 bricks, 3 rods"));
	Says(TEXT("Poor"), All, TEXT("\n48 kg timber\n7 kg timber missing\n"));
	Says(TEXT("Poor"), All, TEXT("21 bricks"));
	TArray<FString> Lines;
	All.ParseIntoArrayLines(Lines);
	const FString* Title = Lines.FindByPredicate([](const FString& Line) { return Line.StartsWith(TEXT("Store, ")); });
	TestTrue(TEXT("Poor: nothing is built from ore, so the title leaves it out"), Title && Title->Contains(TEXT("41 kg timber, 6 bricks, 3 rods")) && !Title->Contains(TEXT("crushed")));

	FAAGoods Rich;
	for (const FName Item : AAGoods::AllItems())
	{
		Rich.Add(Item, 98765.0);
	}
	Rig.Heat->PutGoods(Rig.StoreId, Rich);
	All = Look(TEXT("Rich"));
	SaysNot(TEXT("Rich"), All, TEXT("missing"));

	for (const EAAPieceType Type : { EAAPieceType::Stove, EAAPieceType::Bloomery, EAAPieceType::Kiln, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler })
	{
		Rig.Economy->AddCrates(Type, Type == EAAPieceType::Stove ? 1 : 12345);
	}
	All = Look(TEXT("Crates"));
	Says(TEXT("Crates"), All, TEXT("1 crate left: free"));
	Says(TEXT("Crates"), All, TEXT("12,345 crates left: free"));
	SaysNot(TEXT("Crates"), All, TEXT("no crate left"));

	// Every piece has its name, and no text gives advice.
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		if (UAAEconomySubsystem::CanBeBuilt(Type))
		{
			Says(TEXT("Crates"), All.Replace(TEXT("\n"), TEXT(" ")), *AABuild::DisplayName(Type).ToString());
		}
	}
	for (const TCHAR* Word : { TEXT("cold"), TEXT("warm"), TEXT("frost"), TEXT("should"), TEXT("insulat"), TEXT("draught") })
	{
		SaysNot(TEXT("Crates"), All.ToLower(), Word);
	}

	// The window outlives neither its player nor a store that goes while it is open.
	Rig.Build->RemovePiece(Rig.StoreId);
	Says(TEXT("The store is gone"), Look(TEXT("The store is gone")), TEXT("No store within 40 m"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMenuStillTest, "AboveAmbient.Menu.TilesStayUnderThePointer", AATests::Flags)
bool FAAMenuStillTest::RunTest(const FString& Parameters)
{
	FMenuRig Rig;
	if (!TestTrue(TEXT("A player"), Rig.IsReady()))
	{
		return false;
	}
	FAAWindows& Windows = Rig.Controller->GetWindows();
	auto Rows = [&Windows](FAABuildMenuLayout* OutLayout = nullptr)
	{
		FAAHudPainter Painter(1920.0, 1080.0);
		Windows.Draw(Painter);
		const FAABuildMenuLayout* Open = AABuildMenu::GetOpenLayout(Windows);
		if (Open && OutLayout)
		{
			*OutLayout = *Open;
		}
		return Open ? FVector2D(Open->Tiles[0].Box.GetSize().Y, Open->Tiles[7].Box.GetSize().Y) : FVector2D::ZeroVector;
	};
	// Without a store no tile says that anything is missing. An empty one comes: now all of them do, and are higher.
	Rig.Tap(EKeys::B);
	const FVector2D Low = Rows();
	Rig.AddStore(FAAGoods());
	FAABuildMenuLayout Before(1920.0);
	const FVector2D High = Rows(&Before);
	TestTrue(FString::Printf(TEXT("rows %.0f and %.0f high, with what is missing %.0f and %.0f"), Low.X, Low.Y, High.X, High.Y), High.X > Low.X + 20.0 && High.Y > Low.Y + 20.0);
	// It has gone again: the tiles stay where they are, for the pointer may be on one.
	Rig.Build->RemovePiece(Rig.StoreId);
	FAABuildMenuLayout After(1920.0);
	TestEqual(TEXT("no lower while the menu is open"), Rows(&After), High);
	for (int32 Index = 0; Index < Before.Tiles.Num(); ++Index)
	{
		TestTrue(TEXT("each tile where it was"), Before.Tiles[Index].Box == After.Tiles[Index].Box);
	}
	Rig.Tap(EKeys::B);
	Rig.Tap(EKeys::B);
	TestEqual(TEXT("opened again: as low as before"), Rows(), Low);

	// The words are measured in every frame. The best of many tries, for the PC may be busy with something else.
	double Best = 1000.0;
	for (int32 Try = 0; Try < 60; ++Try)
	{
		const double Began = FPlatformTime::Seconds();
		Rows();
		Best = FMath::Min(Best, (FPlatformTime::Seconds() - Began) * 1000.0);
	}
	TestTrue(FString::Printf(TEXT("a frame of the menu takes %.2f ms at best"), Best), Best < 2.0);
	AddInfo(FString::Printf(TEXT("a frame of the menu takes %.2f ms at best"), Best));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMenuStoreTest, "AboveAmbient.Menu.NamesTheStoreThatHasSomethingToBuildWith", AATests::Flags)
bool FAAMenuStoreTest::RunTest(const FString& Parameters)
{
	FMenuRig Rig;
	if (!TestTrue(TEXT("A player"), Rig.IsReady()))
	{
		return false;
	}
	Rig.Tap(EKeys::B);
	auto Title = [&Rig]()
	{
		FAAHudPainter Painter(1920.0, 1080.0);
		Rig.Controller->GetWindows().Draw(Painter);
		TArray<FString> Lines;
		Written(Painter).ParseIntoArrayLines(Lines);
		return Lines.Num() > 1 && Lines[0] == TEXT("Build") ? Lines[1] : FString();
	};
	TestEqual(TEXT("no store"), Title(), TEXT("No store within 40 m"));

	// The old store 11 m away pays for what is built; a new one stands beside the player, and is empty.
	Rig.AddStore(FAAGoods({ { TEXT("timber"), 1000.0 }, { TEXT("iron_rod"), 24.0 } }));
	const FString Old = Title();
	TestTrue(TEXT("the one store: ") + Old, Old.StartsWith(TEXT("Store, ")) && Old.EndsWith(TEXT(" m away: 1,000 kg timber, 24 rods")));
	const int32 New = Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(3, 0, 0)));
	TestTrue(TEXT("the new one is nearer"), New != 0 && Rig.Economy->FindStore(FVector::ZeroVector) == New);
	TestEqual(TEXT("with an empty one beside the player"), Title(), Old);
	Rig.Heat->PutGoods(New, FAAGoods({ { TEXT("crushed_hematite"), 300.0 } }));
	TestEqual(TEXT("with ore in it: nothing is built from ore"), Title(), Old);
	TestTrue(TEXT("a wall is paid for all the same"), Rig.Economy->PlanPayment(EAAPieceType::Wall, FVector::ZeroVector).StoreId == Rig.StoreId);

	// As soon as the new one has something it is the nearest that does.
	Rig.Heat->PutGoods(New, FAAGoods({ { TEXT("brick"), 7.0 } }));
	const FString Bricks = Title();
	TestTrue(TEXT("with bricks in it: ") + Bricks, Bricks.StartsWith(TEXT("Store, ")) && Bricks.EndsWith(TEXT(" m away: 7 bricks")));

	// None has anything.
	Rig.Build->RemovePiece(Rig.StoreId);
	Rig.Build->RemovePiece(New);
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(3, 0, 0)));
	TestEqual(TEXT("one that is empty"), Title(), TEXT("Nothing to build with in the store"));
	Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(8, 0, 0)));
	TestEqual(TEXT("two that are"), Title(), TEXT("Nothing to build with in the stores"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMenuKeysAloneTest, "AboveAmbient.Menu.ItsKeysWorkWithoutIt", AATests::Flags)
bool FAAMenuKeysAloneTest::RunTest(const FString& Parameters)
{
	FMenuRig Rig;
	if (!TestTrue(TEXT("A player"), Rig.IsReady()))
	{
		return false;
	}
	auto Hand = [&Rig]() { return Rig.Tool->IsAway() ? FString(TEXT("nothing")) : Rig.Tool->IsRemoving() ? FString(TEXT("remover")) : FString(AABuild::TypeId(Rig.Tool->GetSelected())); };
	const FAABuildMenuLayout Layout(1920.0);
	int32 Letters = 0;
	for (const FAABuildMenuLayout::FTile& Tile : Layout.Tiles)
	{
		const FString Key = Tile.Key.ToString();
		const FString Piece = Tile.Type == EAAPieceType::Count ? TEXT("remover") : AABuild::TypeId(Tile.Type);
		Rig.Tap(Tile.Key);
		TestEqual(Key + TEXT(" without the menu"), Hand(), Piece);
		TestFalse(Key + TEXT(": no window has opened"), Rig.Controller->GetWindows().IsOpen());
		Rig.Tap(Tile.Key);
		TestEqual(Key + TEXT(" again"), Hand(), FString(TEXT("nothing")));
		// From one piece straight to another, and with the menu as before.
		Rig.Tap(EKeys::Two);
		Rig.Tap(Tile.Key);
		TestEqual(Key + TEXT(" with a wall in the hand"), Hand(), Tile.Type == EAAPieceType::Wall ? FString(TEXT("nothing")) : Piece);
		Rig.Tap(EKeys::Q);
		Rig.Tap(EKeys::B);
		Rig.Tap(Tile.Key);
		TestTrue(Key + TEXT(" in the menu: ") + Hand(), Hand() == Piece && !Rig.Controller->GetWindows().IsOpen());
		Rig.Tap(EKeys::B);
		Rig.Tap(Tile.Key);
		TestEqual(Key + TEXT(" in the menu, with it in the hand: it stays"), Hand(), Piece);
		Rig.Tap(EKeys::Q);
		Letters += Tile.Key.ToString().Len() == 1 ? 1 : 0;
	}
	TestTrue(TEXT("Numbers and letters"), Layout.Tiles.Num() == 15 && Letters == 5);

	// A window that knows the key keeps it: X is a machine's switch there. One that doesn't makes room for the piece.
	const int32 Press = Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Press, FIntVector(4, 4, 0)));
	auto IsOn = [&]()
	{
		FAAMachineView View;
		Rig.Heat->GetMachineView(Press, View);
		return View.bOn;
	};
	const bool bBefore = IsOn();
	Rig.Controller->GetWindows().Open(AAGameWindows::MakeMachineWindow(*Rig.Controller, Press));
	Rig.Tap(EKeys::X);
	TestTrue(TEXT("X in a press's window switches it"), IsOn() != bBefore && Rig.Controller->GetWindows().IsOpen() && Rig.Tool->IsAway());
	Rig.Tap(EKeys::T);
	TestTrue(TEXT("T there takes an assembler: ") + Hand(), !Rig.Controller->GetWindows().IsOpen() && Rig.Tool->GetSelected() == EAAPieceType::Assembler);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMenuKeyHeldTest, "AboveAmbient.Menu.AKeyHeldDownCountsOnce", AATests::Flags)
bool FAAMenuKeyHeldTest::RunTest(const FString& Parameters)
{
	FMenuRig Rig;
	if (!TestTrue(TEXT("A player"), Rig.IsReady()))
	{
		return false;
	}
	FAAWindows& Windows = Rig.Controller->GetWindows();
	auto Hand = [&Rig]() { return Rig.Tool->IsAway() ? FString(TEXT("nothing")) : Rig.Tool->IsRemoving() ? FString(TEXT("remover")) : FString(AABuild::TypeId(Rig.Tool->GetSelected())); };
	// For a second, as a keyboard sends it: once, after half a second again and again, and at last that it is up.
	auto Hold = [&Rig](const FKey& Key)
	{
		Rig.Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f));
		Rig.World.Tick(30);
		for (int32 Again = 0; Again < 15; ++Again)
		{
			Rig.Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Repeat, 1.0f));
			Rig.World.Tick(2);
		}
		Rig.Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.0f));
		Rig.World.Tick(2);
	};

	// In the menu it takes a piece, and that is all it does.
	const FAABuildMenuLayout Layout(1920.0);
	for (const FAABuildMenuLayout::FTile& Tile : Layout.Tiles)
	{
		const FString Piece = Tile.Type == EAAPieceType::Count ? TEXT("remover") : AABuild::TypeId(Tile.Type);
		Rig.Tap(EKeys::B);
		Hold(Tile.Key);
		TestTrue(Tile.Key.ToString() + TEXT(" held in the menu: ") + Hand(), Hand() == Piece && !Windows.IsOpen());
		Rig.Tap(EKeys::Q);
		Hold(Tile.Key);
		TestEqual(Tile.Key.ToString() + TEXT(" held without it"), Hand(), Piece);
		Rig.Tap(EKeys::Q);
	}

	// With a press under the crosshair, E closes the menu and does not go on to open the press.
	const int32 Press = Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Press, FIntVector(2, -1, 0)));
	Rig.Look(-10.0, 0.0);
	Rig.Tap(EKeys::B);
	Hold(EKeys::E);
	TestFalse(TEXT("E held in the menu"), Windows.IsOpen());
	Hold(EKeys::E);
	TestTrue(TEXT("E held before the press"), Windows.IsOpen(TEXT("Machine")));

	// In its window a number is a recipe or nothing, and X its switch: neither takes a piece from behind the window.
	auto IsOn = [&]()
	{
		FAAMachineView View;
		Rig.Heat->GetMachineView(Press, View);
		return View.bOn;
	};
	for (const FKey& Key : { EKeys::Two, EKeys::Nine, EKeys::X })
	{
		const bool bBefore = IsOn();
		Hold(Key);
		TestTrue(FString::Printf(TEXT("%s held in the press's window: %s in the hand"), *Key.ToString(), *Hand()), Windows.IsOpen(TEXT("Machine")) && Rig.Tool->IsAway());
		TestEqual(Key.ToString() + TEXT(" held in the press's window: switched once, or not at all"), IsOn() != bBefore, Key == EKeys::X);
	}
	// Once it was let go, and the window is shut, the key is the game's again.
	Rig.Tap(EKeys::E);
	Hold(EKeys::X);
	TestEqual(TEXT("X held without a window"), Hand(), FString(TEXT("Crusher")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMenuDoubleClickTest, "AboveAmbient.Menu.ADoubleClickStaysInTheWindow", AATests::Flags)
bool FAAMenuDoubleClickTest::RunTest(const FString& Parameters)
{
	FMenuRig Rig;
	if (!TestTrue(TEXT("A player"), Rig.IsReady()))
	{
		return false;
	}
	// He could pay for anything, and has a floor before him: whatever he takes, a click would place it or remove the floor.
	FAAGoods Goods;
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		Goods.Add(UAAEconomySubsystem::PriceOf(static_cast<EAAPieceType>(Index)), 20.0);
	}
	Rig.AddStore(Goods);
	Rig.Look(-15.0, 0.0);
	auto Again = [&Rig]()
	{
		for (const FAAPiece& Piece : TArray<FAAPiece>(Rig.Build->GetPieces()))
		{
			if (Piece.Id != Rig.StoreId)
			{
				Rig.Build->RemovePiece(Piece.Id);
			}
		}
		for (const FIntVector& At : { FIntVector(4, -4, 0), FIntVector(4, 0, 0) })
		{
			Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, At));
		}
		Rig.Tool->PutAway();
		Rig.World.Tick(2);
	};
	auto Stand = [&Rig]()
	{
		return FString::JoinBy(Rig.Build->GetPieces(), TEXT(", "), [](const FAAPiece& Piece) { return FString(AABuild::TypeId(Piece.Type)); });
	};
	Again();
	const FString AsBefore = Stand();
	// As Windows sends it: down, up, and in place of the second "down" that it was a double click.
	auto Click = [&Rig](EInputEvent Down, double Between)
	{
		const int32 Half = FMath::Max(1, FMath::RoundToInt32(Between * 30.0));
		Rig.Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, Down, 1.0f));
		Rig.World.Tick(Half);
		Rig.Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Released, 0.0f));
		Rig.World.Tick(Half);
	};
	FAAWindows& Windows = Rig.Controller->GetWindows();
	const FAABuildMenuLayout Layout(1920.0);
	auto InHand = [&Rig](EAAPieceType Type) { return Type == EAAPieceType::Count ? Rig.Tool->IsRemoving() : Rig.Tool->GetSelected() == Type; };
	int32 Fit = 0;
	for (const FAABuildMenuLayout::FTile& Tile : Layout.Tiles)
	{
		const FString Name = Tile.Type == EAAPieceType::Count ? FString(TEXT("Remove")) : FString(AABuild::TypeId(Tile.Type));
		for (const double Between : { 0.07, 0.15, 0.28 })
		{
			Rig.Tap(EKeys::B);
			Windows.SetCursor(Tile.Box.GetCenter());
			Click(IE_Pressed, Between);
			Click(IE_DoubleClick, 0.07);
			TestTrue(FString::Printf(TEXT("%s: a double click takes it, %.2f s apart"), *Name, Between), InHand(Tile.Type) && !Windows.IsOpen());
			TestEqual(FString::Printf(TEXT("%s: and does nothing in the world, %.2f s apart"), *Name, Between), Stand(), AsBefore);
			Again();
		}
		// Beside the window: it shuts, and what is in the hand stays there unused.
		if (Tile.Type == EAAPieceType::Count)
		{
			Rig.Tool->SelectRemove();
		}
		else
		{
			Rig.Tool->SelectPiece(Tile.Type);
		}
		Rig.Tap(EKeys::B);
		Windows.SetCursor(Layout.Panel.Min - FVector2D(20.0, 20.0));
		Click(IE_Pressed, 0.15);
		Click(IE_DoubleClick, 0.07);
		TestTrue(Name + TEXT(": a double click beside the menu shuts it"), InHand(Tile.Type) && !Windows.IsOpen());
		TestEqual(Name + TEXT(": and does nothing else"), Stand(), AsBefore);
		Again();
		// Half a second later he means it.
		Rig.Tap(EKeys::B);
		Windows.SetCursor(Tile.Box.GetCenter());
		Click(IE_Pressed, 0.1);
		Rig.World.Tick(24);
		const bool bFits = Rig.Tool->IsRemoving() ? Rig.Tool->GetRemoveTargetId() != 0 : Rig.Tool->IsCandidateValid();
		Click(IE_Pressed, 0.1);
		TestEqual(Name + TEXT(": half a second later a click counts"), Stand() != AsBefore, bFits);
		Fit += bFits ? 1 : 0;
		Again();
		// And so does one right after the key of its tile.
		Rig.Tap(EKeys::B);
		Rig.Tap(Tile.Key);
		Click(IE_Pressed, 0.1);
		TestEqual(Name + TEXT(": taken with its key, a click counts at once"), Stand() != AsBefore, bFits);
		Again();
	}
	AddInfo(FString::Printf(TEXT("%d of %d tiles could have done something in the world"), Fit, Layout.Tiles.Num()));
	TestTrue(TEXT("Most could"), Fit * 3 > Layout.Tiles.Num() * 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAToolLineTest, "AboveAmbient.Menu.TheLineAtTheBottom", AATests::Flags)
bool FAAToolLineTest::RunTest(const FString& Parameters)
{
	FMenuRig Rig;
	if (!TestTrue(TEXT("A player"), Rig.IsReady()))
	{
		return false;
	}
	Rig.AddStore(FAAGoods({ { TEXT("timber"), 1000.0 }, { TEXT("iron_rod"), 1.0 } }));
	double FrontY = 300.0;  // where the front of a machine is on the screen: from the middle to the bottom
	auto Look = [&](const TCHAR* State)
	{
		FString Last;
		for (const FVector2D& Screen : Screens)
		{
			FAAHudPainter Painter(Screen.X, Screen.Y);
			Painter.SetProjection([&](const FVector&, FVector2D& Out) { Out = FVector2D(FrontY > 300.0 ? Painter.Width() * 0.5 : 300.0, FrontY); return true; });
			AAGameWindows::DrawToolLine(*Rig.Controller, Painter);
			// At the bottom, but for the word at a machine's front.
			CheckTexts(*this, FString::Printf(TEXT("%s, %.0f x %.0f"), State, Screen.X, Screen.Y), Painter, FBox2D(FVector2D(0.0, 280.0), FVector2D(Painter.Width(), 1080.0)));
			Last = Written(Painter);
		}
		return Last;
	};
	auto Says = [this](const TCHAR* State, const FString& All, std::initializer_list<const TCHAR*> Texts)
	{
		for (const TCHAR* Text : Texts)
		{
			TestTrue(FString::Printf(TEXT("%s: it says '%s'"), State, Text), All.Contains(Text));
		}
	};

	Says(TEXT("Empty hand"), Look(TEXT("Empty hand")), { TEXT("Foundation"), TEXT("Wall"), TEXT("Door"), TEXT("Roof"), TEXT("Stove"), TEXT("Bloomery"), TEXT("Remove"), TEXT("All pieces") });
	TestFalse(TEXT("Empty hand: no more than that"), Look(TEXT("Empty hand")).Contains(TEXT("puts it away")));

	// Looking at the floor two metres ahead.
	Rig.Look(-40.0, 0.0);
	Rig.Tap(EKeys::Two);
	FString All = Look(TEXT("Wall"));
	Says(TEXT("Wall"), All, { TEXT("Timber wall"), TEXT("48 of 1,000 kg timber"), TEXT("turns it"), TEXT("a row"), TEXT("puts it away") });
	TestFalse(TEXT("Wall: nothing is wrong"), All.Contains(TEXT("missing")) || All.Contains(TEXT("there)")));
	TestFalse(TEXT("Wall: which way it faces is seen"), All.Contains(TEXT("facing any way")));

	Rig.Tap(EKeys::Three);
	Says(TEXT("Door"), Look(TEXT("Door")), { TEXT("Timber wall with door"), TEXT("58 of 1,000 kg timber"), TEXT("2 rods (1 there)"), TEXT("1 rod missing") });

	Rig.Tap(EKeys::One);
	All = Look(TEXT("Foundation"));
	Says(TEXT("Foundation"), All, { TEXT("16 of 1,000 kg timber") });
	TestFalse(TEXT("Foundation: R does not turn it"), All.Contains(TEXT("turns it")));

	// A row: how many more, and what they cost.
	Rig.Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Pressed, 1.0f));
	Rig.World.Tick(30);
	Rig.Look(-10.0, 0.0);
	Says(TEXT("Row"), Look(TEXT("Row")), { TEXT("2 more: Foundation"), TEXT("32 of 984 kg timber"), TEXT("Letting go of the button builds them") });
	Rig.Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Released, 0.0f));
	Rig.World.Tick(2);
	TestEqual(TEXT("They are built"), Rig.Build->CountPieces(EAAPieceType::Foundation), 3);

	// Out of reach, and a machine from its crate.
	Rig.Look(60.0, 0.0);
	Says(TEXT("Sky"), Look(TEXT("Sky")), { TEXT("Nothing within reach"), TEXT("16 of 952 kg timber") });
	Rig.Economy->AddCrates(EAAPieceType::Bloomery, 1);
	Rig.Look(-30.0, 0.0);
	Rig.Tap(EKeys::Six);
	Says(TEXT("Crate"), Look(TEXT("Crate")), { TEXT("Bloomery"), TEXT("1 crate left: free"), TEXT("front"), TEXT("turns it: it works facing any way") });
	FrontY = 800.0;
	Says(TEXT("Front near the line"), Look(TEXT("Front near the line")), { TEXT("front") });
	for (const double Y : { 930.0, 985.0, 1015.0, 1045.0, 1075.0 })
	{
		FrontY = Y;
		TestFalse(FString::Printf(TEXT("The word does not lie over the line, at %.0f"), Y), Look(TEXT("Front in the line")).Contains(TEXT("front")));
	}
	FrontY = 300.0;
	Rig.Tap(EKeys::LeftMouseButton);
	TestEqual(TEXT("It is placed"), Rig.Build->CountPieces(EAAPieceType::Bloomery), 1);

	// Removing: what comes back, or why not.
	Rig.Tap(EKeys::Seven);
	Rig.Look(-15.0, 0.0);
	Says(TEXT("Remove a machine"), Look(TEXT("Remove a machine")), { TEXT("Bloomery"), TEXT("goes back into its crate"), TEXT("removes it") });
	Rig.Tap(EKeys::LeftMouseButton);
	Rig.Look(-30.0, 0.0);
	Says(TEXT("Remove a foundation"), Look(TEXT("Remove a foundation")), { TEXT("Foundation"), TEXT("gives back 16 kg timber") });
	Rig.Look(60.0, 0.0);
	Says(TEXT("Remove nothing"), Look(TEXT("Remove nothing")), { TEXT("no piece under the crosshair") });
	const int32 Free = Rig.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(3, -2, 0), 0));
	Rig.Look(0.0, 0.0);
	TestEqual(TEXT("A wall that nobody paid for"), Rig.Tool->GetRemoveTargetId(), Free);
	Says(TEXT("Remove a free wall"), Look(TEXT("Remove a free wall")), { TEXT("gives nothing back") });

	// Another kind in its place: what gives way, what it costs, what comes back.
	Rig.Heat->PutGoods(Rig.StoreId, FAAGoods({ { TEXT("brick"), 10.0 }, { TEXT("quicklime"), 20.0 } }));
	Rig.Tool->SelectPiece(EAAPieceType::BrickWall);
	Rig.Look(0.0, 0.0);
	All = Look(TEXT("Bricks for a free wall"));
	Says(TEXT("Bricks for a free wall"), All, { TEXT("Brick wall"), TEXT("in place of the timber wall"), TEXT("4 of 10 bricks"), TEXT("6.4 of 20 kg quicklime") });
	TestFalse(TEXT("Nobody paid for it, so nothing comes back"), All.Contains(TEXT("gives back")));
	Rig.Tap(EKeys::LeftMouseButton);
	Rig.Tool->SelectPiece(EAAPieceType::Wall);
	Rig.Look(0.0, 0.0);
	Says(TEXT("Timber for bricks"), Look(TEXT("Timber for bricks")), { TEXT("Timber wall"), TEXT("in place of the brick wall"), TEXT("48 of 952 kg timber"), TEXT("gives back 4 bricks, 6.4 kg quicklime") });
	const FAAPiece* Bricks = Rig.Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::BrickWall; });
	TestTrue(TEXT("The bricks have taken the free wall's place"), Bricks && Rig.Build->FindPiece(Free) == nullptr);

	// Without any store, and with the menu open, which says all of it.
	Rig.Build->RemovePiece(Rig.StoreId);
	Rig.Build->RemovePiece(Bricks ? Bricks->Id : 0);
	Rig.Tool->PutAway();
	Rig.Tap(EKeys::Two);
	Rig.Look(-30.0, 0.0);
	Says(TEXT("No store"), Look(TEXT("No store")), { TEXT("48 kg timber"), TEXT("No store within 40 m") });
	Rig.Tap(EKeys::B);
	TestTrue(TEXT("Nothing below the menu"), Look(TEXT("Menu open")).IsEmpty());
	return true;
}
}

#endif
