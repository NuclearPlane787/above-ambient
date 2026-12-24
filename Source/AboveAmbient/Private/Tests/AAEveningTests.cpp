#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAEvenings.h"
#include "AAFieldStation.h"
#include "AAGameSettings.h"
#include "AAHeatBridgeSubsystem.h"
#include "AANightSubsystem.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AASaveSubsystem.h"
#include "AATimeOfDaySubsystem.h"
#include "Dom/JsonObject.h"

/** The four scripted evenings (spec 004, B8): that a person could do what the player does, and how they end. */
namespace AAEveningTests
{
	using EKind = FAAEveningAct::EKind;

	/** The world of an evening: the field station with what the player brings. The sim moves only when the evening does. */
	struct FEveningWorld
	{
		AATests::FTestWorld World;
		UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
		UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
		UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
		UAAEconomySubsystem* Economy = World->GetSubsystem<UAAEconomySubsystem>();
		UAASaveSubsystem* Saves = World->GetSubsystem<UAASaveSubsystem>();
		UAANightSubsystem* Night = World->GetSubsystem<UAANightSubsystem>();

		explicit FEveningWorld(bool bStation = true, bool bFloor = false) : World(bFloor)
		{
			Build->SetVisualsEnabled(bFloor);
			Heat->SetPaused(true);
			if (bStation)
			{
				World->SpawnActor<AAAFieldStation>(FVector(-400.0, -400.0, 0.0), FRotator::ZeroRotator);  // as in the valley
			}
		}
		FAAGoods Stock() const
		{
			FAAGoods Goods;
			Heat->GetStoreGoods(Economy->GetStationStore(), Goods);
			return Goods;
		}
	};

	FString ToText(const FAAPiece& Piece)
	{
		return FString::Printf(TEXT("%s at %d %d %d turned %d"), AABuild::TypeId(Piece.Type), Piece.Origin.X, Piece.Origin.Y, Piece.Origin.Z, Piece.Rotation);
	}

	FString NameOf(const FAAEveningChoice& Choice)
	{
		return FString::Printf(TEXT("evening %d%s%s"), Choice.Number, Choice.bNightsWork ? TEXT("") : TEXT(", crate only"), Choice.bPressBetween ? TEXT(", press between") : TEXT(""));
	}

	TArray<FAAEveningChoice> AllChoices()
	{
		return { { 1 }, { 2 }, { 3 }, { 4 }, { 3, false }, { 4, false }, { 3, true, true }, { 4, true, true } };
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
			: FString::Printf(TEXT("'%s' against '%s'"), *A.Mid(FMath::Max(0, At - 60), 120), *B.Mid(FMath::Max(0, At - 60), 120));
	}

	/** Whether the way from A to B, in a straight line on the ground, goes through a wall or a machine. */
	bool IsWayBlocked(const FVector2D& A, const FVector2D& B, const TArray<FAAPiece>& Pieces)
	{
		constexpr int32 Samples = 200;
		for (const FAAPiece& Piece : Pieces)
		{
			if (Piece.Type == EAAPieceType::Foundation || AABuild::IsRoof(Piece.Type))
			{
				continue;
			}
			const FAAGridBox Cells = AABuild::GetCells(Piece);
			constexpr double Body = 0.35;  // half of a person's width
			const FBox2D Box(FVector2D(Cells.Min.X - Body, Cells.Min.Y - Body), FVector2D(Cells.Max.X + Body, Cells.Max.Y + Body));
			for (int32 Sample = 0; Sample <= Samples; ++Sample)
			{
				if (Box.IsInside(FMath::Lerp(A, B, static_cast<double>(Sample) / Samples)))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** Plays an evening from arrival to morning in a world of its own, and says what became of it. */
	bool PlayWhole(FAutomationTestBase& Test, FEveningWorld& Game, FAAEvening& Evening, const FAAEveningChoice& Choice)
	{
		const bool bWell = Evening.PlayUntil(FAAEvening::Morning);
		Test.TestEqual(TEXT("Nothing went wrong"), FString::Join(Evening.GetTrouble(), TEXT("; ")), FString());
		Test.TestEqual(TEXT("It is 07:30"), Game.Clock->GetHours(), 7.5, 1.0e-6);
		Test.TestEqual(TEXT("the next day"), Game.Clock->GetDay(), 1);
		if (!bWell || !Test.TestEqual(TEXT("One night was judged"), Game.Night->GetNights().Num(), 1))
		{
			return false;
		}
		const FAANightResult& Night = Game.Night->GetNights()[0];
		Test.AddInfo(FString::Printf(TEXT("%s: %s, iron %.2f %% of the night, %d frames, slowest %.0f %%"), *NameOf(Choice),
			Night.bPassed ? TEXT("passed") : TEXT("failed"), 100.0 * Night.IronShare, Night.Frames, 100.0 * Night.SlowestSpeed));
		for (const FText& Line : Night.Lines)
		{
			Test.AddInfo(TEXT("  board: ") + Line.ToString());
		}
		for (const FAAEvening::FMachineNight& Machine : Evening.GetMachines())
		{
			Test.AddInfo(FString::Printf(TEXT("  %s felt %.1f to %.1f C, slowest %.0f %%"), *Machine.Name, Machine.Coldest, Machine.Hottest, 100.0 * Machine.Slowest));
		}
		for (const FAAEvening::FCheck& Check : Evening.Judge())
		{
			Test.AddInfo(FString::Printf(TEXT("  %s: %s -> %s"), *Check.Written, *Check.Found, Check.bMet ? TEXT("so it is") : TEXT("not so")));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEveningPlanTest, "AboveAmbient.Evenings.APersonCouldDoIt", AATests::Flags)
	bool FAAEveningPlanTest::RunTest(const FString& /*Parameters*/)
	{
		for (const int32 Number : { MIN_int32, -1, 0, 5, MAX_int32 })
		{
			TestEqual(FString::Printf(TEXT("There is no evening %d"), Number), FAAEvening::PlanOf({ Number }).Num(), 0);
		}
		const double Walk = UAAGameSettings::Get().WalkSpeed / AABuild::CellCm;
		const double Reach = UAAGameSettings::Get().ReachDistance / AABuild::CellCm;
		const double SecondsPerHour = 3600.0 / UAATimeOfDaySubsystem::ClockSecondsPerSimSecond();
		for (const FAAEveningChoice& Choice : AllChoices())
		{
			const FString Name = NameOf(Choice);
			const TArray<FAAEveningAct> Plan = FAAEvening::PlanOf(Choice);
			TestTrue(Name + TEXT(": there is something to do"), Plan.Num() >= 7);

			double Before = FAAEvening::Arrival;
			FVector2D From(-14.0, 1.5);  // the player start of the valley
			TArray<FAAPiece> Standing;
			TMap<EAAPieceType, int32> Machines;
			FAAGoods Bill;
			double Closed = 0.0;
			for (const FAAEveningAct& Act : Plan)
			{
				const FString What = FString::Printf(TEXT("%s, %s"), *Name, *ToText(Act.Piece));
				const double Seconds = (Act.Hours - Before) * SecondsPerHour;
				if (Act.Kind != EKind::Given)
				{
					// The time for it: the way there, and a second and a half for what isn't laid in the same go.
					const double Least = FVector2D::Distance(From, Act.Stand) / Walk + (Act.bInRow ? 0.0 : Act.Kind == EKind::Recipes ? 3.0 : 1.5);
					TestTrue(FString::Printf(TEXT("%s: %.2f s are enough (%.2f)"), *What, Seconds, Least), Seconds >= Least - 1.0e-6);
					TestFalse(What + TEXT(": the way there is free"), IsWayBlocked(From, Act.Stand, Standing));
					// He must see the middle of its place, or with E of the machine or the doorway.
					const FVector Eye(Act.Stand.X, Act.Stand.Y, 1.6);
					FVector At = UAAEconomySubsystem::FootprintMiddle(Act.Piece);
					At.Z += AABuild::IsWall(Act.Piece.Type) ? 1.5 : 0.0;
					const double Limit = Act.Kind == EKind::Build ? Reach : Reach * 0.5;
					TestTrue(FString::Printf(TEXT("%s: %.1f m away, he reaches %.1f"), *What, FVector::Distance(Eye, At), Limit), FVector::Distance(Eye, At) <= Limit);
				}
				if (Act.Kind == EKind::Build)
				{
					TestTrue(What + TEXT(": before the night"), Act.Hours < AANight::FromHour);
					Closed = AABuild::IsRoof(Act.Piece.Type) || AABuild::IsWall(Act.Piece.Type) ? Act.Hours : Closed;
					if (AABuild::IsMachine(Act.Piece.Type))
					{
						++Machines.FindOrAdd(Act.Piece.Type);
					}
					else
					{
						Bill.Add(UAAEconomySubsystem::PriceOf(Act.Piece.Type));
					}
					Standing.Add(Act.Piece);
				}
				Before = Act.Hours;
				From = Act.Stand;
			}

			// One of each machine, and what the rest costs lies in the store.
			const bool bTwo = Choice.Number >= 3;
			for (const EAAPieceType Type : { EAAPieceType::Stove, EAAPieceType::Kiln, EAAPieceType::Bloomery, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler })
			{
				TestEqual(FString::Printf(TEXT("%s: %s"), *Name, AABuild::TypeId(Type)), Machines.FindRef(Type), bTwo && Type == EAAPieceType::Bloomery ? 2 : 1);
			}
			TestTrue(Name + TEXT(": he can pay for it: ") + Bill.ToText().ToString(), UAAEconomySubsystem::StartingGoods().Lacks(Bill).IsEmpty());
			TestEqual(Name + TEXT(": timber"), Bill.Count(TEXT("timber")), Choice.Number == 1 ? 0.0 : bTwo ? 650.0 : 874.0);
			if (Choice.Number != 1)
			{
				AddInfo(FString::Printf(TEXT("%s: the hut stands at %s for %s"), *Name, *AANight::ClockText(Closed).ToString(), *Bill.ToText().ToString()));
			}

			// From the door one comes to the mouth of every machine, on a way of 1 m.
			const FAAEveningAct* Door = Plan.FindByPredicate([](const FAAEveningAct& Act) { return Act.Piece.Type == EAAPieceType::DoorWall; });
			if (Door == nullptr)
			{
				continue;
			}
			FAAGridBox Inside;
			for (const FAAPiece& Piece : Standing)
			{
				if (Piece.Type == EAAPieceType::Foundation)
				{
					const FAAGridBox Slab(Piece.Origin, Piece.Origin + FIntVector(4, 4, 1));
					Inside = Inside.IsEmpty() ? Slab : FAAGridBox(FIntVector(FMath::Min(Inside.Min.X, Slab.Min.X), FMath::Min(Inside.Min.Y, Slab.Min.Y), 0),
						FIntVector(FMath::Max(Inside.Max.X, Slab.Max.X), FMath::Max(Inside.Max.Y, Slab.Max.Y), 1));
				}
			}
			auto IsFree = [&](const FIntVector& Cell)
			{
				return Inside.ContainsCell(Cell) && !Standing.ContainsByPredicate([&Cell](const FAAPiece& Piece) { return AABuild::IsMachine(Piece.Type) && AABuild::GetCells(Piece).ContainsCell(Cell); });
			};
			TArray<FIntVector> Reached = { Door->Piece.Origin + FIntVector(0, AABuild::DoorOffset, 0) };
			TestTrue(Name + TEXT(": nothing stands in the door"), IsFree(Reached[0]));
			for (int32 Index = 0; Index < Reached.Num(); ++Index)
			{
				for (const FIntVector& Step : { FIntVector(1, 0, 0), FIntVector(-1, 0, 0), FIntVector(0, 1, 0), FIntVector(0, -1, 0) })
				{
					if (IsFree(Reached[Index] + Step))
					{
						Reached.AddUnique(Reached[Index] + Step);
					}
				}
			}
			for (const FAAPiece& Piece : Standing)
			{
				if (AABuild::IsMachine(Piece.Type))
				{
					const FIntVector Size = AABuild::MachineCells(Piece.Type);
					const FVector Mouth = AABuild::FromUnturned(Piece, FVector(Size.X * 0.5 + 0.01, Size.Y + 0.5, 0.5));
					TestTrue(FString::Printf(TEXT("%s: one can stand before %s"), *Name, *ToText(Piece)), Reached.Contains(AABuild::WorldToCell(AABuild::GridToWorld(Mouth))));
				}
			}
		}
		return true;
	}

	/** Looks at a piece's place as a person would, until the tool shows it there: the direction, or none. */
	bool FindLook(UAABuildToolComponent* Tool, const FVector& Eye, const FAAPiece& Piece, FVector& OutDirection)
	{
		TArray<FVector> Points;
		const FVector Middle = UAAEconomySubsystem::FootprintMiddle(Piece);
		if (AABuild::IsWall(Piece.Type))
		{
			const FVector Along(AABuild::WallAlong(Piece.Rotation));
			for (const double Up : { 1.5, 2.5, 3.5, 0.7 })
			{
				for (const double Aside : { 0.0, 1.0, -1.0, 1.7, -1.7 })
				{
					Points.Add(Middle + Along * Aside + FVector(0.0, 0.0, Up));
				}
			}
		}
		else
		{
			for (const double X : { 0.0, 0.4, -0.4, 1.2, -1.2 })
			{
				for (const double Y : { 0.0, 0.4, -0.4, 1.2, -1.2 })
				{
					Points.Add(Middle + FVector(X, Y, AABuild::IsMachine(Piece.Type) ? AABuild::FoundationLip : 0.0));
				}
			}
		}
		for (const FVector& Point : Points)
		{
			OutDirection = (AABuild::GridToWorld(Point) - Eye).GetSafeNormal();
			Tool->UpdateAim(Eye, OutDirection);
			if (Tool->IsCandidateValid() && ToText(Tool->GetCandidate()) == ToText(Piece))
			{
				return true;
			}
		}
		return false;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEveningToolTest, "AboveAmbient.Evenings.TheToolInTheHandDoesTheSame", AATests::Flags)
	bool FAAEveningToolTest::RunTest(const FString& /*Parameters*/)
	{
		for (const FAAEveningChoice& Choice : { FAAEveningChoice{ 1 }, FAAEveningChoice{ 2 }, FAAEveningChoice{ 4 }, FAAEveningChoice{ 4, true, true } })
		{
			const FString Name = NameOf(Choice);
			FEveningWorld Game(/*bStation*/ true, /*bFloor*/ true);
			FString Error;
			AAAPlayerController* Controller = Cast<AAAPlayerController>(Game.World.LogInPlayer(Error, FVector(-1400.0, 150.0, 100.0)));
			AAAPlayerCharacter* Player = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr;
			if (!TestNotNull(TEXT("A player"), Player))
			{
				return false;
			}
			UAABuildToolComponent* Tool = Controller->GetBuildTool();
			TArray<FString> Wanted;
			const TArray<FAAEveningAct> Plan = FAAEvening::PlanOf(Choice);
			for (int32 Index = 0; Index < Plan.Num(); ++Index)
			{
				const FAAEveningAct& Act = Plan[Index];
				if (Act.Kind == EKind::Given)
				{
					Game.Economy->AddCrates(EAAPieceType::Bloomery, 1);
				}
				if (Act.Kind != EKind::Build)
				{
					continue;
				}
				const FString What = FString::Printf(TEXT("%s: %s"), *Name, *ToText(Act.Piece));
				Player->SetActorLocation(AABuild::GridToWorld(FVector(Act.Stand.X, Act.Stand.Y, 0.0)) + FVector(0.0, 0.0, 96.0));
				Game.World.Tick(2);  // and what was placed before gets its collision
				FVector Eye;
				FVector Direction;
				Player->GetAim(Eye, Direction);
				Tool->SelectPiece(Act.Piece.Type);
				for (int32 Turn = 0; Turn < 3 && AABuild::IsMachine(Act.Piece.Type) && Tool->GetRotation() != Act.Piece.Rotation; ++Turn)
				{
					Tool->Rotate();
				}
				if (!TestTrue(FString::Printf(TEXT("%s: he finds its place (%s)"), *What, *Tool->GetBlockedReason()), FindLook(Tool, Eye, Act.Piece, Direction)))
				{
					return false;
				}
				TestTrue(What + TEXT(": placed"), Tool->PrimaryAction());
				Wanted.Add(ToText(Act.Piece));
				// The rest of a row: the button stays down until the last of them is shown.
				int32 Last = Index;
				while (Plan.IsValidIndex(Last + 1) && Plan[Last + 1].bInRow)
				{
					Wanted.Add(ToText(Plan[++Last].Piece));
				}
				if (Last > Index)
				{
					const FVector Far = UAAEconomySubsystem::FootprintMiddle(Plan[Last].Piece) + FVector(0.0, 0.0, AABuild::IsWall(Act.Piece.Type) ? 1.5 : 0.0);
					Tool->ContinueRow(Eye, (AABuild::GridToWorld(Far) - Eye).GetSafeNormal());
					TestEqual(What + TEXT(": the rest of the row"), Tool->FinishRow(), Last - Index);
					Index = Last;
				}
			}
			TArray<FString> Built;
			for (const FAAPiece& Piece : Game.Build->GetPieces())
			{
				if (Piece.Id > 8)  // the station's own come first
				{
					Built.Add(ToText(Piece));
				}
			}
			Wanted.Sort();
			Built.Sort();
			TestEqual(Name + TEXT(": the same pieces"), FString::Join(Built, TEXT("; ")), FString::Join(Wanted, TEXT("; ")));
			FAAGoods Bill;
			for (const FAAEveningAct& Act : Plan)
			{
				if (Act.Kind == EKind::Build && !AABuild::IsMachine(Act.Piece.Type))
				{
					Bill.Add(UAAEconomySubsystem::PriceOf(Act.Piece.Type));
				}
			}
			const FAAGoods Left = Game.Stock();
			TestEqual(Name + TEXT(": the same price"), Left.Count(TEXT("timber")), 1000.0 - Bill.Count(TEXT("timber")), 1.0e-6);
		}
		return true;
	}

	/** The night's verdict, its iron and frames, and that the board has exactly these lines (the first words of each). */
	void TestNight(FAutomationTestBase& Test, const FEveningWorld& Game, const FString& Name, bool bPassed, double IronShare, int32 Frames, const TArray<FString>& Lines)
	{
		const FAANightResult& Night = Game.Night->GetNights()[0];
		Test.TestEqual(Name + TEXT(": passed"), Night.bPassed, bPassed);
		Test.TestEqual(Name + TEXT(": iron, share of the night"), Night.IronShare, IronShare, 0.01);
		Test.TestEqual(Name + TEXT(": frames"), Night.Frames, Frames);
		if (Test.TestEqual(Name + TEXT(": lines on the board"), Night.Lines.Num(), Lines.Num()))
		{
			for (int32 Index = 0; Index < Lines.Num(); ++Index)
			{
				Test.TestTrue(FString::Printf(TEXT("%s: \"%s\" begins with \"%s\""), *Name, *Night.Lines[Index].ToString(), *Lines[Index]), Night.Lines[Index].ToString().StartsWith(Lines[Index]));
			}
		}
	}

	/** Every single thing the spec says of this evening came true. */
	void TestAsWritten(FAutomationTestBase& Test, const FAAEvening& Evening, const FString& Name)
	{
		for (const FAAEvening::FCheck& Check : Evening.Judge())
		{
			Test.TestTrue(FString::Printf(TEXT("%s: %s (%s)"), *Name, *Check.Written, *Check.Found), Check.bMet);
		}
	}

	/** Between two times of the clock, in hours since the start. */
	bool IsBetween(double Hours, double From, double To)
	{
		return Hours >= From && Hours <= To;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEveningOutdoorsTest, "AboveAmbient.Evenings.One.Outdoors", AATests::Flags)
	bool FAAEveningOutdoorsTest::RunTest(const FString& /*Parameters*/)
	{
		const FAAEveningChoice Choice{ 1 };
		FEveningWorld Game;
		FAAEvening Evening(*Game.World.Get(), Choice);
		if (!PlayWhole(*this, Game, Evening, Choice))
		{
			return false;
		}
		TestAsWritten(*this, Evening, NameOf(Choice));
		// The furnace does not mind the cold. The crusher was done before it was cold; that the sledge brings it ore at 07:30 is not the night's matter.
		TestNight(*this, Game, NameOf(Choice), false, 1.0, 0, { TEXT("Press: stood still at 04:"), TEXT("Assembler: stood still at 04:"), TEXT("Not one frame") });
		const FAAEvening::FMachineNight* Press = Evening.FindMachine(EAAPieceType::Press);
		if (TestNotNull(TEXT("A press"), Press))
		{
			TestTrue(TEXT("It feels the outdoors: -20 C at 05:00"), FMath::IsNearlyEqual(Press->Coldest, -20.0, 0.05) && FMath::IsNearlyEqual(Press->ColdestAt, 29.0, 0.1));
			TestTrue(TEXT("Slow from the first bloom on, before 20:00"), IsBetween(Press->SlowFrom, 19.0, 20.0));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEveningHutTest, "AboveAmbient.Evenings.Two.AHutThatPasses", AATests::Flags)
	bool FAAEveningHutTest::RunTest(const FString& /*Parameters*/)
	{
		const FAAEveningChoice Choice{ 2 };
		FEveningWorld Game;
		FAAEvening Evening(*Game.World.Get(), Choice);
		if (!PlayWhole(*this, Game, Evening, Choice))
		{
			return false;
		}
		TestAsWritten(*this, Evening, NameOf(Choice));
		TestNight(*this, Game, NameOf(Choice), true, 1.0, 4, { TEXT("Iron all night") });
		for (const FAAEvening::FMachineNight& Machine : Evening.GetMachines())
		{
			TestEqual(Machine.Name + TEXT(": always at full speed"), Machine.Slowest, 1.0);
			TestTrue(FString::Printf(TEXT("%s: far from its limits (%.1f to %.1f C)"), *Machine.Name, Machine.Coldest, Machine.Hottest), Machine.Coldest > -5.0 && Machine.Hottest < 70.0);
		}
		return true;
	}

	/**
	 * The spec wants the crusher past 90 C soon after midnight and the press before morning. That cannot
	 * come: at 19:30 the crusher has no ore left, so nothing of it stands still later, and the press slows down
	 * from 70 C on, gives less heat and so stays below 90. What does come: the night fails by the heat, because of the press.
	 */
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEveningHotTest, "AboveAmbient.Evenings.Three.TooHot", AATests::Flags)
	bool FAAEveningHotTest::RunTest(const FString& /*Parameters*/)
	{
		{
			const FAAEveningChoice Choice{ 3 };
			FEveningWorld Game;
			FAAEvening Evening(*Game.World.Get(), Choice);
			if (!PlayWhole(*this, Game, Evening, Choice))
			{
				return false;
			}
			TestNight(*this, Game, NameOf(Choice), false, 1.0, 3, { TEXT("Press: down to 5") });
			TestTrue(TEXT("The board names the heat"), Game.Night->GetNights()[0].Lines[0].ToString().Contains(TEXT("too hot")));
			const FAAEvening::FMachineNight* Press = Evening.FindMachine(EAAPieceType::Press);
			const FAAEvening::FMachineNight* Crusher = Evening.FindMachine(EAAPieceType::Crusher);
			if (TestTrue(TEXT("A press and a crusher"), Press && Crusher))
			{
				TestTrue(TEXT("The press is below 80 % some time between 22:00 and midnight"), IsBetween(Press->SlowFrom, 22.0, 24.0));
				TestTrue(TEXT("It is slowest between midnight and 03:00, at 77 to 81 C"), IsBetween(Press->SlowestAt, 24.0, 27.0) && IsBetween(Press->SlowestCelsius, 77.0, 81.0));
				TestTrue(TEXT("It does not stand still"), Press->StoppedAt < 0.0);
				TestTrue(TEXT("The crusher is as hot by then, but has nothing to do"), Crusher->Hottest > 77.0 && Crusher->SlowFrom < 0.0);
			}
		}
		{
			// Without ore and charcoal for the second bloomery the iron ends early in the morning as well.
			const FAAEveningChoice Choice{ 3, false };
			FEveningWorld Game;
			FAAEvening Evening(*Game.World.Get(), Choice);
			if (PlayWhole(*this, Game, Evening, Choice))
			{
				TestNight(*this, Game, NameOf(Choice), false, 0.68, 4, { TEXT("Press: down to 5"), TEXT("No iron from 03:") });
			}
		}
		{
			// A press between the bloomeries does stand still, long before midnight.
			const FAAEveningChoice Choice{ 3, true, true };
			FEveningWorld Game;
			FAAEvening Evening(*Game.World.Get(), Choice);
			if (PlayWhole(*this, Game, Evening, Choice))
			{
				TestNight(*this, Game, NameOf(Choice), false, 1.0, 0, { TEXT("Press: stood still at 22:"), TEXT("Not one frame") });
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEveningDoorTest, "AboveAmbient.Evenings.Four.TheDoorAtFive", AATests::Flags)
	bool FAAEveningDoorTest::RunTest(const FString& /*Parameters*/)
	{
		for (const FAAEveningChoice& Choice : { FAAEveningChoice{ 4 }, FAAEveningChoice{ 4, true, true } })
		{
			FEveningWorld Game;
			FAAEvening Evening(*Game.World.Get(), Choice);
			if (!PlayWhole(*this, Game, Evening, Choice))
			{
				return false;
			}
			// The press slow, or standing still between the bloomeries: at work again within seconds, and nothing freezes until morning.
			TestAsWritten(*this, Evening, NameOf(Choice));
			const FAAEvening::FMachineNight* Press = Evening.FindMachine(EAAPieceType::Press);
			TestTrue(TEXT("The press was too hot"), Press && Press->SlowFrom >= 0.0);
			TestEqual(TEXT("It stood still only between the bloomeries"), Press && Press->StoppedAt >= 0.0, Choice.bPressBetween);
			TestEqual(TEXT("It ends the night at full speed"), Press ? Press->SpeedNow : 0.0, 1.0);
			TestFalse(TEXT("The heat of the night stays on the board"), Game.Night->GetNights()[0].bPassed);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEveningSavedTest, "AboveAmbient.Evenings.SavedAtElevenEndsTheSame", AATests::Flags)
	bool FAAEveningSavedTest::RunTest(const FString& /*Parameters*/)
	{
		// The fourth: machines at their limit at 23:00, and a door that is opened after the load.
		const FAAEveningChoice Choice{ 4 };
		FString AtEleven;
		FString MorningAfter;
		TArray<FString> Board;
		{
			FEveningWorld Game;
			FAAEvening Evening(*Game.World.Get(), Choice);
			if (!TestTrue(TEXT("Played until 23:00"), Evening.PlayUntil(23.0)))
			{
				return false;
			}
			AtEleven = Game.Saves->SaveToString();
			TestTrue(TEXT("and on to the morning"), Evening.PlayUntil(FAAEvening::Morning));
			MorningAfter = Game.Saves->SaveToString();
			for (const FText& Line : Game.Night->GetNights().Last().Lines)
			{
				Board.Add(Line.ToString());
			}
		}
		// A new game, without the station: the pieces come with the save.
		FEveningWorld Other(/*bStation*/ false);
		FString Error;
		if (!TestTrue(TEXT("Loads"), Other.Saves->LoadFromString(AtEleven, Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("Saved again at once, it is the same"), FirstDifference(Other.Saves->SaveToString(), AtEleven), FString());
		FAAEvening GoesOn(*Other.World.Get(), Choice, /*bGoOn*/ true);
		TestTrue(TEXT("Played on from 23:00"), GoesOn.PlayUntil(FAAEvening::Morning));
		TestEqual(TEXT("The game in the morning, to the last digit"), FirstDifference(Other.Saves->SaveToString(), MorningAfter), FString());
		TArray<FString> OtherBoard;
		for (const FText& Line : Other.Night->GetNights().Num() > 0 ? Other.Night->GetNights().Last().Lines : TArray<FText>())
		{
			OtherBoard.Add(Line.ToString());
		}
		TestEqual(TEXT("The board"), FString::Join(OtherBoard, TEXT(" ")), FString::Join(Board, TEXT(" ")));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAEveningOddTest, "AboveAmbient.Evenings.WhatGoesWrongIsSaid", AATests::Flags)
	bool FAAEveningOddTest::RunTest(const FString& /*Parameters*/)
	{
		AddExpectedMessagePlain(TEXT("AAEvening: "), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
		{
			FEveningWorld Game;
			for (const int32 Number : { 0, 5 })
			{
				FAAEvening None(*Game.World.Get(), { Number });
				TestFalse(TEXT("An evening that is none is not played"), None.PlayUntil(20.0));
				TestEqual(TEXT("and it is said"), None.GetTrouble().Num(), 1);
			}
			TestEqual(TEXT("The clock stands"), Game.Clock->GetHours(), FAAEvening::Arrival);

			// Not until now or before now: nothing happens but what is due.
			FAAEvening Evening(*Game.World.Get(), { 2 });
			TestTrue(TEXT("Until the past"), Evening.PlayUntil(-1.0e9) && Evening.PlayUntil(FAAEvening::Arrival));
			TestEqual(TEXT("The clock still stands"), Game.Clock->GetHours(), FAAEvening::Arrival);
			TestEqual(TEXT("Nothing stands but the station"), Game.Build->GetPieces().Num(), 8);
			TestEqual(TEXT("Judged by day: no night yet"), Evening.Judge().Num(), 1);
			TestFalse(TEXT("which is not as written"), Evening.Judge()[0].bMet);
		}
		{
			// A crusher stands where the bloomery goes, and a wall goes; and the timber does not last for all roofs.
			FEveningWorld Game;
			Game.Build->PlacePiece(FAAPiece(EAAPieceType::Crusher, FIntVector(-3, 10, 0)));
			Game.Heat->TakeGoods(Game.Economy->GetStationStore(), { { TEXT("timber"), 250.0 } });
			FAAEvening Evening(*Game.World.Get(), { 2 });
			TestFalse(TEXT("It does not go as planned"), Evening.PlayUntil(AANight::FromHour));
			const FString Said = FString::Join(Evening.GetTrouble(), TEXT("; "));
			AddInfo(Said);
			TestTrue(TEXT("The bloomery's place is taken"), Said.Contains(TEXT("Bloomery")));
			TestTrue(TEXT("The timber ran out"), Said.Contains(TEXT("timber missing")));
			TestEqual(TEXT("He went on all the same"), Game.Build->CountPieces(EAAPieceType::Assembler), 1);
			TestEqual(TEXT("until 17:30"), Game.Clock->GetHours(), AANight::FromHour, 1.0e-6);
		}
		{
			// Without the station nobody pays, and there is no store for what is given.
			FEveningWorld Game(/*bStation*/ false);
			FAAEvening Evening(*Game.World.Get(), { 3 });
			TestFalse(TEXT("No station"), Evening.PlayUntil(17.0));
			TestTrue(TEXT("and that is said"), Evening.GetTrouble().Num() > 1);
			TestEqual(TEXT("Only the crate that was given can be built"), Game.Build->GetPieces().Num(), 1);
		}
		return true;
	}
}

#endif
