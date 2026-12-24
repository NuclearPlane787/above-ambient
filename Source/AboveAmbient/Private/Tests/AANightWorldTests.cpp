#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAEconomySubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AANightSubsystem.h"
#include "AASaveSubsystem.h"
#include "AATimeOfDaySubsystem.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

/** The night's test and the orders in a world: what the sim's steps bring, what is taken and given, saving. */
namespace AANightWorldTests
{
	/** A world with its subsystems at hand; the sim stands still unless a test moves it. */
	struct FNightWorld
	{
		AATests::FTestWorld World{ false };
		UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
		UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
		UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
		UAAEconomySubsystem* Economy = World->GetSubsystem<UAAEconomySubsystem>();
		UAASaveSubsystem* Saves = World->GetSubsystem<UAASaveSubsystem>();
		UAANightSubsystem* Night = World->GetSubsystem<UAANightSubsystem>();
		double Blooms = 0.0;
		double Frames = 0.0;

		FNightWorld()
		{
			Build->SetVisualsEnabled(false);
			Heat->SetPaused(true);
			Clock->SetGameSpeed(0.0);
		}
		int32 Place(EAAPieceType Type, int32 X, int32 Y)
		{
			return Build->PlacePiece(FAAPiece(Type, FIntVector(X, Y, 0)));
		}
		void StepOrders(int32 Steps = 1)
		{
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				Night->StepOrders(17.0, [this](FName Item) { return Item == TEXT("frame") ? Frames : Item == TEXT("iron_bloom") ? Blooms : 0.0; });
			}
		}
		FString Standing() const { return Night->GetOrder() ? Night->GetOrder()->Id.ToString() : TEXT("none"); }
	};

	/** Lets the economy tell that the sledge has come. False where it has no such delegate yet. */
	template <typename TEconomy>
	bool TellSledge(TEconomy& Economy, const FAAGoods& Goods)
	{
		if constexpr (requires { Economy.OnSledge.Broadcast(Goods); })
		{
			Economy.OnSledge.Broadcast(Goods);
			return true;
		}
		else
		{
			return false;
		}
	}

	/** Where two long texts part, short enough to read; empty if they are the same. */
	FString FirstDifference(const FString& A, const FString& B)
	{
		int32 At = 0;
		while (At < A.Len() && At < B.Len() && A[At] == B[At])
		{
			++At;
		}
		return At == A.Len() && At == B.Len() ? FString()
			: FString::Printf(TEXT("'%s' against '%s'"), *A.Mid(FMath::Max(0, At - 60), 100), *B.Mid(FMath::Max(0, At - 60), 100));
	}

	/** The part of a saved game that is the night's, as text. */
	FString NightPartOf(const UAASaveSubsystem& Saves)
	{
		TSharedPtr<FJsonObject> Root;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Saves.SaveToString()), Root);
		FString Text;
		if (Root.IsValid() && Root->HasTypedField<EJson::Object>(TEXT("night")))
		{
			FJsonSerializer::Serialize(Root->GetObjectField(TEXT("night")).ToSharedRef(), TJsonWriterFactory<>::Create(&Text));
		}
		return Text;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightWorldOrdersTest, "AboveAmbient.Night.World.OrdersTakeAndGive", AATests::Flags)
	bool FAANightWorldOrdersTest::RunTest(const FString& /*Parameters*/)
	{
		FNightWorld Game;
		const int32 Station = Game.Place(EAAPieceType::Store, 0, 0);
		const int32 Shed = Game.Place(EAAPieceType::Store, 20, 0);
		if (!TestTrue(TEXT("Two stores"), Station != 0 && Shed != 0))
		{
			return false;
		}
		const int32 Bloomeries = Game.Economy->GetCrates(EAAPieceType::Bloomery);
		const int32 Presses = Game.Economy->GetCrates(EAAPieceType::Press);
		Game.StepOrders();
		TestEqual(TEXT("The first order stands"), Game.Standing(), TEXT("iron"));
		Game.Blooms = 1.0;
		Game.StepOrders();
		TestEqual(TEXT("The second"), Game.Standing(), TEXT("ten_frames"));

		// Twelve frames, four of them in the station's store.
		Game.Frames = 12.0;
		Game.Heat->PutGoods(Station, { { TEXT("frame"), 4.0 }, { TEXT("timber"), 100.0 } });
		Game.Heat->PutGoods(Shed, { { TEXT("frame"), 5.0 } });
		Game.StepOrders();
		TestEqual(TEXT("Nine lie in the stores"), Game.Night->GetOrder()->Have.Count(TEXT("frame")), 9.0);
		TestEqual(TEXT("Nothing is taken before all are there"), Game.Heat->CountGoods(Station, TEXT("frame")), 4.0);
		Game.Heat->PutGoods(Shed, { { TEXT("frame"), 3.0 } });
		Game.StepOrders();
		TestEqual(TEXT("The third"), Game.Standing(), TEXT("twenty_frames"));
		TestEqual(TEXT("The station's four went first"), Game.Heat->CountGoods(Station, TEXT("frame")), 0.0);
		TestEqual(TEXT("Then six of the other eight"), Game.Heat->CountGoods(Shed, TEXT("frame")), 2.0);
		TestEqual(TEXT("600 kg timber came"), Game.Heat->CountGoods(Station, TEXT("timber")), 700.0);
		TestEqual(TEXT("A bloomery in its crate"), Game.Economy->GetCrates(EAAPieceType::Bloomery), Bloomeries + 1);
		TestEqual(TEXT("A press in its crate"), Game.Economy->GetCrates(EAAPieceType::Press), Presses + 1);

		// Loaded right after the thanks, and stepped on: they don't come again.
		FString Error;
		TestTrue(TEXT("Loads"), Game.Saves->LoadFromString(Game.Saves->SaveToString(), Error));
		Game.StepOrders(20);
		TestEqual(TEXT("The third still stands"), Game.Standing(), TEXT("twenty_frames"));
		TestEqual(TEXT("No more timber"), Game.Heat->CountGoods(Station, TEXT("timber")), 700.0);
		TestEqual(TEXT("No more bloomeries"), Game.Economy->GetCrates(EAAPieceType::Bloomery), Bloomeries + 1);
		TestEqual(TEXT("Four things were said: three orders, and what the night asks for"), Game.Night->GetMessages().Num(), 4);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightWorldArrivalTest, "AboveAmbient.Night.World.TheRulesAreSaidOnArrival", AATests::Flags)
	bool FAANightWorldArrivalTest::RunTest(const FString& /*Parameters*/)
	{
		FNightWorld Game;
		auto Said = [&Game](int32 Index) { return Game.Night->GetMessages().IsValidIndex(Index) ? Game.Night->GetMessages()[Index].ToString() : FString(); };
		// The numbers in the text are the rules': they aren't typed in a second time.
		auto NamesTheRules = [](const FString& Text)
		{
			return Text.Contains(AANight::ClockText(AANight::ToHour).ToString()) && Text.Contains(TEXT("iron without a break"))
				&& Text.Contains(FString::Printf(TEXT("%d frames"), AANight::LeastFrames)) && Text.Contains(AANight::PercentText(AANight::LeastSpeed).ToString() + TEXT(" speed"));
		};
		Game.Heat->AdvanceSim(0.1, /*bAdvanceClock*/ true);
		TestEqual(TEXT("Two messages with the very first step"), Game.Night->GetMessages().Num(), 2);
		TestTrue(TEXT("The first names the key that places a machine"), Said(0).Contains(TEXT("ready to place (B)")));
		TestTrue(TEXT("The second says when the test is"), Said(1).Contains(TEXT("Tonight from ") + AANight::ClockText(AANight::FromHour).ToString()));
		TestTrue(TEXT("what it asks"), NamesTheRules(Said(1)));
		TestTrue(TEXT("and where it is kept"), Said(1).Contains(TEXT("notice board in the hut")));
		FString Error;
		TestTrue(TEXT("Loads"), Game.Saves->LoadFromString(Game.Saves->SaveToString(), Error));
		Game.Heat->AdvanceSim(1.0, true);
		TestEqual(TEXT("Not said again, also not after a load"), Game.Night->GetMessages().Num(), 2);
		Game.Clock->SetHours(17.49);
		Game.Heat->AdvanceSim(2.0, true);
		TestEqual(TEXT("At 17:30 a third"), Game.Night->GetMessages().Num(), 3);
		TestTrue(TEXT("The test has begun, with what it asks"), Said(2).StartsWith(TEXT("The night's test has begun.")) && NamesTheRules(Said(2)));

		// "On the right as you come in", held against the station as it stands. Seen from above, right of (x, y) is (-y, x).
		TestTrue(TEXT("and where that hangs"), Said(1).Contains(TEXT("on the right as you come in")));
		FNightWorld Station;
		Station.Build->PlaceFieldStation(FIntVector::ZeroValue);
		auto Find = [&Station](EAAPieceType Type) { return Station.Build->GetPieces().FindByPredicate([Type](const FAAPiece& Piece) { return Piece.Type == Type; }); };
		const FAAPiece* Door = Find(EAAPieceType::DoorWall);
		const FAAPiece* Floor = Find(EAAPieceType::Foundation);
		const FAAPiece* Board = Station.Build->FindPiece(Station.Build->GetStationBoard());
		FVector Low = FVector::ZeroVector;
		FVector High = FVector::ZeroVector;
		if (TestTrue(TEXT("The station has a door, a floor and a board"), Door && Floor && Board && AABuild::GetOpeningHole(*Door, Low, High)))
		{
			const FVector Threshold = (Low + High) * 0.5;
			const FVector In = (AABuild::GetFootprintMiddle(*Floor) - Threshold).GetSafeNormal2D();
			const FVector ToBoard = (AABuild::GetFootprintMiddle(*Board) - Threshold).GetSafeNormal2D();
			TestTrue(TEXT("The board is on the right for who comes in"), ToBoard.X * -In.Y + ToBoard.Y * In.X > 0.7);
		}

		const TArray<FText> Asked = AANight::WhatIsAsked();
		TestTrue(TEXT("The board's words have the same numbers"), Asked.Num() == 4
			&& Asked[0].ToString().Contains(TEXT("from 17:30 to 07:30")) && Asked[1].ToString().Contains(TEXT("at least 97 % of the time"))
			&& Asked[2].ToString().StartsWith(TEXT("3 frames")) && Asked[3].ToString().Contains(TEXT("below 80 % of its speed")));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightWorldNamesTest, "AboveAmbient.Night.World.MachinesKeepTheirNames", AATests::Flags)
	bool FAANightWorldNamesTest::RunTest(const FString& /*Parameters*/)
	{
		FNightWorld Game;
		const int32 First = Game.Place(EAAPieceType::Press, 0, 0);
		const int32 Second = Game.Place(EAAPieceType::Press, 8, 0);
		const int32 Stove = Game.Place(EAAPieceType::Stove, 16, 0);
		TestEqual(TEXT("The first"), Game.Night->GetMachineName(First).ToString(), TEXT("Press"));
		TestEqual(TEXT("The second"), Game.Night->GetMachineName(Second).ToString(), TEXT("Press 2"));
		TestEqual(TEXT("Another kind counts for itself"), Game.Night->GetMachineName(Stove).ToString(), TEXT("Stove"));
		Game.Build->RemovePiece(First);
		TestEqual(TEXT("Its number stays when the first goes"), Game.Night->GetMachineName(Second).ToString(), TEXT("Press 2"));
		const int32 Third = Game.Place(EAAPieceType::Press, 0, 0);
		const int32 Fourth = Game.Place(EAAPieceType::Press, 24, 0);
		TestEqual(TEXT("The next takes the free number"), Game.Night->GetMachineName(Third).ToString(), TEXT("Press"));
		TestEqual(TEXT("And the one after it a new one"), Game.Night->GetMachineName(Fourth).ToString(), TEXT("Press 3"));
		FString Error;
		TestTrue(TEXT("Loads"), Game.Saves->LoadFromString(Game.Saves->SaveToString(), Error));
		TestEqual(TEXT("The same after a load"), Game.Night->GetMachineName(Second).ToString(), TEXT("Press 2"));
		TestTrue(TEXT("No name for what isn't there"), Game.Night->GetMachineName(First).IsEmpty() && Game.Night->GetMachineName(999).IsEmpty());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightWorldNumbersSavedTest, "AboveAmbient.Night.World.TheSaveKnowsEveryNumber", AATests::Flags)
	bool FAANightWorldNumbersSavedTest::RunTest(const FString& /*Parameters*/)
	{
		// No step of the sim goes by and nothing on the screen names a machine: the save has the numbers all the same.
		FNightWorld Game;
		const int32 First = Game.Place(EAAPieceType::Press, 0, 0);
		Game.Place(EAAPieceType::Press, 8, 0);
		const int32 Third = Game.Place(EAAPieceType::Press, 16, 0);
		const FString Saved = Game.Saves->SaveToString();
		TestEqual(TEXT("The third"), Game.Night->GetMachineName(Third).ToString(), TEXT("Press 3"));
		TestEqual(TEXT("The save does not depend on whether a name was asked for"), FirstDifference(Saved, Game.Saves->SaveToString()), FString());
		// Without its number the third would be another press once the first is gone.
		FNightWorld Loaded;
		FString Error;
		TestTrue(TEXT("Loads"), Loaded.Saves->LoadFromString(Saved, Error));
		Loaded.Build->RemovePiece(First);
		TestEqual(TEXT("The third in the loaded game"), Loaded.Night->GetMachineName(Third).ToString(), TEXT("Press 3"));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightWorldStepsTest, "AboveAmbient.Night.World.TheSimsStepsAreTheMeasure", AATests::Flags)
	bool FAANightWorldStepsTest::RunTest(const FString& /*Parameters*/)
	{
		FNightWorld Game;
		if (!TestTrue(TEXT("The heat bridge is ready"), Game.Heat->IsReady()))
		{
			return false;
		}
		const int32 Press = Game.Place(EAAPieceType::Press, 0, 0);
		Game.Clock->SetHours(17.45);
		Game.Heat->AdvanceSim(1.0, /*bAdvanceClock*/ true);
		TestTrue(TEXT("Nothing before 17:30"), Game.Night->GetTonight() == nullptr);
		TestEqual(TEXT("The first order came with the first step"), Game.Standing(), TEXT("iron"));
		// Twenty minutes of the clock, 33.4 seconds of the sim.
		Game.Heat->AdvanceSim(40.0, true);
		const FAANightResult* Tonight = Game.Night->GetTonight();
		if (!TestNotNull(TEXT("The night is under way"), Tonight))
		{
			return false;
		}
		TestNearlyEqual(TEXT("As long as the clock says"), Tonight->SoFarHours, Game.Clock->GetHours() - 17.5, 1.0e-6);
		TestTrue(TEXT("The press has a strip"), Tonight->Strips.Num() == 1 && Tonight->Strips[0].PieceId == Press);
		TestEqual(TEXT("No iron so far"), Tonight->IronShare, 0.0);
		TestFalse(TEXT("It was said that the test has begun"), Game.Night->GetMessages().Last().IsEmpty());

		// Steps without the clock add nothing.
		const double SoFar = Tonight->SoFarHours;
		Game.Heat->AdvanceSim(5.0, false);
		TestEqual(TEXT("The clock stood"), Game.Night->GetTonight()->SoFarHours, SoFar);

		// What looking at the workshop costs in every step, with twenty machines and two stores: for the log only.
		for (int32 Index = 0; Index < 19; ++Index)
		{
			Game.Place(EAAPieceType::Press, 8 + 4 * (Index % 10), 8 + 4 * (Index / 10));
		}
		Game.Place(EAAPieceType::Store, 0, 20);
		Game.Place(EAAPieceType::Store, 8, 20);
		constexpr int32 Looks = 2000;
		const double Began = FPlatformTime::Seconds();
		for (int32 Look = 0; Look < Looks; ++Look)
		{
			Game.Heat->OnSimStepped.Broadcast(0.1);
		}
		AddInfo(FString::Printf(TEXT("%.1f microseconds a step with %d machines"), (FPlatformTime::Seconds() - Began) * 1.0e6 / Looks, Game.Build->CountPieces(EAAPieceType::Press)));

		// The press goes in the middle of the night.
		Game.Build->RemovePiece(Press);
		Game.Heat->AdvanceSim(1.0, true);
		TestTrue(TEXT("Its strip has an end"), Game.Night->GetTonight()->Strips[0].GoneHours > 17.5);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightWorldSpeedTest, "AboveAmbient.Night.World.TheSameAtEveryGameSpeed", AATests::Flags)
	bool FAANightWorldSpeedTest::RunTest(const FString& /*Parameters*/)
	{
		// The first hour of a night in real frames: a press that slows down as it gets colder outdoors, with
		// what it feels from the sim, and a quarter of an hour without iron. After a thousand steps the book
		// is written down.
		constexpr int32 Steps = 1000;
		auto PlayHour = [this](double GameSpeed, float FrameSeconds)
		{
			FNightWorld Game;
			const int32 Press = Game.Place(EAAPieceType::Press, 0, 0);
			Game.Clock->SetHours(17.45);
			FAANightBook Book;
			int32 Seen = 0;
			FString Written;
			const FDelegateHandle Handle = Game.Heat->OnSimStepped.AddLambda([&](double)
			{
				FAANightSample Sample;
				Sample.Hours = Game.Clock->GetDay() * 24.0 + Game.Clock->GetHours();
				Sample.bIron = Sample.Hours < 17.8 || Sample.Hours > 18.05;
				FAAMachineView View;
				Game.Heat->GetMachineView(Press, View);
				FAANightMachineSample& Machine = Sample.Machines.AddDefaulted_GetRef();
				Machine.PieceId = Press;
				Machine.bHasWork = true;
				Machine.bCold = true;
				Machine.FeltCelsius = View.FeltCelsius;
				Machine.Speed = FMath::Clamp((Game.Clock->GetAmbientCelsius() + 20.0) / 15.0, 0.0, 1.0);
				Book.Step(Sample);
				if (++Seen == Steps)
				{
					const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
					Book.Save(*Object);
					FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Written));
					Written += NightPartOf(*Game.Saves);  // and what the subsystem itself made of it
				}
			});
			Game.Heat->SetPaused(false);
			Game.Clock->SetGameSpeed(GameSpeed);
			for (int32 Frame = 0; Frame < 4 * Steps && Seen < Steps; ++Frame)
			{
				Game.World.Tick(1, FrameSeconds);
			}
			Game.Heat->OnSimStepped.Remove(Handle);
			const FAANightResult* Tonight = Book.GetTonight();
			TestTrue(TEXT("An hour of the night went by, with a gap in the iron and a press that got slower"), Tonight && Tonight->SoFarHours > 0.9
				&& Tonight->Gaps.Num() == 1 && Tonight->Strips[0].LowestSpeed < 0.95 && Tonight->Strips[0].LowestHours > 18.0);
			return Written;
		};
		const FString Normal = PlayHour(1.0, 0.1f);
		TestFalse(TEXT("There is something to compare"), Normal.IsEmpty());
		TestEqual(TEXT("Eight times the speed, 20 frames a second"), FirstDifference(PlayHour(8.0, 0.05f), Normal), FString());
		TestEqual(TEXT("Ten times the speed, 60 frames a second"), FirstDifference(PlayHour(10.0, 1.0f / 60.0f), Normal), FString());
		TestEqual(TEXT("Normal speed, 25 frames a second"), FirstDifference(PlayHour(1.0, 0.04f), Normal), FString());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightWorldSavedTest, "AboveAmbient.Night.World.SavedAtElevenLoadedIntoAnother", AATests::Flags)
	bool FAANightWorldSavedTest::RunTest(const FString& /*Parameters*/)
	{
		auto Feed = [](UAANightSubsystem& Night, int32 FromStep, int32 ToStep)
		{
			for (int32 Step = FromStep + 1; Step <= ToStep; ++Step)
			{
				FAANightSample Sample;
				Sample.Hours = Step / 1000.0;
				Sample.bIron = Step < 21500 || Step > 23500;
				Sample.NoIron = EAANoIron::NoGoods;
				Sample.Missing = TEXT("charcoal");
				Sample.Frames = Step / 2000;
				FAANightMachineSample& Press = Sample.Machines.AddDefaulted_GetRef();
				Press.PieceId = 5;
				Press.Name = FText::FromString(TEXT("Press"));
				Press.bHasWork = Step % 700 > 100;
				Press.Speed = Step > 22000 ? 0.7 - (Step - 22000) / 20000.0 : 1.0;
				Press.bCold = true;
				Press.FeltCelsius = -5.0 - Step / 3000.0;
				Night.StepNight(Sample);
			}
		};
		// In the middle of a slot.
		FNightWorld Whole;
		Whole.StepOrders();
		Feed(*Whole.Night, 17000, 23020);
		const FString Saved = Whole.Saves->SaveToString();
		FNightWorld Other;
		Feed(*Other.Night, 10000, 25000);  // it had a night of its own, which goes
		FString Error;
		if (!TestTrue(TEXT("Loads into another world"), Other.Saves->LoadFromString(Saved, Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("The same right after"), NightPartOf(*Other.Saves), NightPartOf(*Whole.Saves));
		Feed(*Whole.Night, 23020, 32000);
		Feed(*Other.Night, 23020, 32000);
		TestEqual(TEXT("The same in the morning, to the last digit"), NightPartOf(*Other.Saves), NightPartOf(*Whole.Saves));
		TestEqual(TEXT("What was said is the same"), Other.Night->GetMessages().Last().ToString(), Whole.Night->GetMessages().Last().ToString());
		TestEqual(TEXT("The verdict, with the first thing first"), Whole.Night->GetMessages().Last().ToString(),
			TEXT("Night 1 not passed. No iron from 21:29 to 23:30: the bloomery had no charcoal."));

		// A save whose night is damaged changes nothing.
		const FString Before = NightPartOf(*Other.Saves);
		TestFalse(TEXT("Damaged"), Other.Saves->LoadFromString(Saved.Replace(TEXT("\"iron_hours\""), TEXT("\"iron_hour\"")), Error));
		TestTrue(TEXT("With the part's name in the reason"), Error.StartsWith(TEXT("night")));
		TestEqual(TEXT("Nothing changed"), NightPartOf(*Other.Saves), Before);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightWorldFramesTest, "AboveAmbient.Night.World.TheThirdFrameIsSaidOnce", AATests::Flags)
	bool FAANightWorldFramesTest::RunTest(const FString& /*Parameters*/)
	{
		const FString Words = AANight::FramesText().ToString();
		TestEqual(TEXT("Its words"), Words, TEXT("3 frames: what the night asks for."));
		FNightWorld Game;
		// Two frames were made by day: they don't count. From 18:00 on there is one more every hour, without a break in the iron.
		auto Play = [&Game](double From, double To, bool bIron = true)
		{
			for (double Hours = From + 0.05; Hours < To + 0.001; Hours += 0.05)
			{
				FAANightSample Sample;
				Sample.Hours = Hours;
				Sample.bIron = bIron;
				Sample.Frames = 2.0 + FMath::Max(0.0, FMath::FloorToDouble(Hours - 17.0 + 1.0e-6));
				Game.Night->StepNight(Sample);
			}
		};
		auto TimesSaid = [&Game, &Words]() { return Game.Night->GetNews().FilterByPredicate([&Words](const FAAMessage& Message) { return Message.Text.ToString() == Words; }).Num(); };
		Play(17.0, 19.9);
		const uint32 Moments = Game.Night->CountMoments();
		TestTrue(TEXT("Two of three: not yet"), Game.Night->GetTonight() && Game.Night->GetTonight()->Frames == 2 && TimesSaid() == 0);
		Play(19.9, 20.1);
		TestTrue(TEXT("The third: said"), Game.Night->GetTonight()->Frames == 3 && TimesSaid() == 1);
		TestNearlyEqual(TEXT("At 20:00"), Game.Night->GetNews().Last().Hours, 20.0, 1.0e-6);
		TestTrue(TEXT("Fast time goes on"), Game.Night->CountMoments() == Moments);
		Play(20.1, 23.0);
		FString Error;
		TestTrue(TEXT("Loads"), Game.Saves->LoadFromString(Game.Saves->SaveToString(), Error));
		Play(23.0, 41.0);
		TestTrue(TEXT("Not with every frame, and not after a load"), Game.Night->GetNights().Num() == 1 && Game.Night->GetNights()[0].bPassed && TimesSaid() == 1);
		Play(41.0, 48.0);
		TestEqual(TEXT("The next night has frames of its own"), TimesSaid(), 2);
		// When the night can't be passed any more, three frames are not what it lacks.
		Play(48.0, 65.45);
		Play(65.45, 72.0, /*bIron*/ false);
		TestTrue(TEXT("Not in a night that is lost"), Game.Night->GetTonight() && Game.Night->GetTonight()->Frames > 3 && Game.Night->GetTonight()->IsLost() && TimesSaid() == 2);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAANightWorldSaidTest, "AboveAmbient.Night.World.WhatTheSurveySays", AATests::Flags)
	bool FAANightWorldSaidTest::RunTest(const FString& /*Parameters*/)
	{
		FNightWorld Game;
		auto Night = [&Game](int32 Day, bool bIron)
		{
			for (int32 Step = 0; Step <= 300; ++Step)
			{
				FAANightSample Sample;
				Sample.Hours = (Day - 1) * 24.0 + 17.45 + Step * 0.05;
				Sample.bIron = bIron;
				Sample.Frames = Day * 100.0 + Step / 10;
				Game.Night->StepNight(Sample);
			}
			return Game.Night->GetMessages().Num() > 0 ? Game.Night->GetMessages().Last().ToString() : FString();
		};
		TestEqual(TEXT("A failed night"), Night(1, false), TEXT("Night 1 not passed. No iron all night: no bloomery was set up."));
		if (TestEqual(TEXT("On the first evening it also said that the test begins, and that it can't be passed any more"), Game.Night->GetMessages().Num(), 3))
		{
			TestEqual(TEXT("Said once, when more than 25 minutes were missing"), Game.Night->GetMessages()[1].ToString(),
				TEXT("No iron from 17:30 to 17:57: no bloomery was set up. That is more than 3 % of the night: tonight's test can't be passed any more. The night goes on until 07:30."));
			TestNearlyEqual(TEXT("At 17:57"), Game.Night->GetNews()[1].Hours, 17.95, 1.0e-6);
		}
		TestEqual(TEXT("The first that passed"), Night(2, true), TEXT("Night 2 passed. Iron all night, 28 frames, and no machine below 80 %. That was the survey's test. The nights go on."));
		TestEqual(TEXT("The next"), Night(3, true), TEXT("Night 3 passed. Iron all night, 28 frames, and no machine below 80 %."));
		TestEqual(TEXT("Two messages a night from then on: it has its frames, and the verdict"), Game.Night->GetMessages().Num(), 7);
		for (int32 Day = 4; Day <= 46; ++Day)
		{
			Night(Day, false);
		}
		TestEqual(TEXT("The first that passed is told once, also when it has left the list"), Night(47, true), TEXT("Night 47 passed. Iron all night, 28 frames, and no machine below 80 %."));
		for (int32 Index = 0; Index < 100; ++Index)
		{
			Game.Night->Say(FText::AsNumber(Index));
		}
		TestEqual(TEXT("60 messages are kept"), Game.Night->GetMessages().Num(), 60);
		TestEqual(TEXT("The latest last"), Game.Night->GetMessages().Last().ToString(), TEXT("99"));
		if (TellSledge(*Game.Economy, { { TEXT("charcoal"), 150.0 }, { TEXT("iron_rod"), 24.0 } }))
		{
			TestEqual(TEXT("The sledge"), Game.Night->GetMessages().Last().ToString(), TEXT("The morning sledge has come. In the station's store: 150 kg charcoal, 24 rods."));
			Game.Night->Say(FText::AsNumber(99));
		}
		Game.Night->Say(FText::GetEmpty());
		TestEqual(TEXT("Nothing said, nothing kept"), Game.Night->GetMessages().Last().ToString(), TEXT("99"));
		return true;
	}
}

#endif
