#include "AAEvenings.h"

#include "AABuildSubsystem.h"
#include "AAEconomySubsystem.h"
#include "AAGameSettings.h"
#include "AAHeatBridgeSubsystem.h"
#include "AANightSubsystem.h"
#include "AASaveSubsystem.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace AAEveningParts
{
	/** Where he comes from (the player start of the valley), and the lowest corner of his hut: beside the station, 4 m from it, the door on his side. */
	const FVector2D Start(-14.0, 1.5);
	const FIntVector Site(-4, 4, 0);
	constexpr int32 F = AABuild::FoundationSize;

	// A person's time in seconds of play. He knows the keys, but he looks before he builds.
	constexpr double SecondsToLookRound = 6.0;
	constexpr double SecondsToThink = 3.0;     // between one part of the work and the next
	constexpr double SecondsToTake = 2.0;      // another piece out of the build menu
	constexpr double SecondsToAim = 2.0;       // and to place it
	constexpr double SecondsInRow = 0.7;       // for each further piece while the button stays down
	constexpr double SecondsForWindow = 4.0;   // E, a click on the recipe, E

	/** What comes with the second bloomery, so that both have ore and charcoal until the morning. */
	FAAGoods NightsWork()
	{
		return { { TEXT("hematite_ore"), 250.0 }, { TEXT("charcoal"), 125.0 } };
	}

	/** Clock times closer to each other than this are the same: the clock adds up thousands of small steps. */
	constexpr double SameHours = 1.0e-7;
	/** The night's test looks at a machine below this speed as slow. */
	constexpr double Slow = AANight::LeastSpeed;
	/** He gives up after so much of the PC's time. */
	constexpr double MostWallSeconds = 900.0;

	double HoursPerSimSecond()
	{
		return UAATimeOfDaySubsystem::ClockSecondsPerSimSecond() / 3600.0;
	}

	FString ClockOf(double Hours)
	{
		return AANight::ClockText(Hours).ToString();
	}

	FString CelsiusOf(double Celsius)
	{
		return FString::Printf(TEXT("%.1f C"), Celsius);
	}

	/** Two bloomeries, in the small hut. */
	bool HasTwoBloomeries(const FAAEveningChoice& Choice)
	{
		return Choice.Number == 3 || Choice.Number == 4;
	}

	/** Foundations of the hut along x and y. */
	FIntPoint SizeOf(const FAAEveningChoice& Choice)
	{
		return HasTwoBloomeries(Choice) ? FIntPoint(2, 2) : FIntPoint(3, 2);
	}

	/** Writes down what he does, one thing after the other, and adds up the time it takes him. */
	class FPlanner
	{
	public:
		TArray<FAAEveningAct> Acts;

		void Think(double InSeconds) { Seconds += InSeconds; }
		void WalkTo(double X, double Y)
		{
			const FVector2D To(X, Y);
			Seconds += FVector2D::Distance(At, To) / (UAAGameSettings::Get().WalkSpeed / AABuild::CellCm);
			At = To;
		}
		/** Origin counts from the corner of the site. */
		void Put(EAAPieceType Type, const FIntVector& Origin, uint8 Rotation = 0)
		{
			Seconds += (InHand == Type ? 0.0 : SecondsToTake) + SecondsToAim;
			InHand = Type;
			Add(FAAEveningAct::EKind::Build).Piece = FAAPiece(Type, Site + Origin, Rotation);
		}
		void PutRow(EAAPieceType Type, const FIntVector& First, const FIntVector& Step, int32 Num, uint8 Rotation = 0)
		{
			Put(Type, First, Rotation);
			Seconds += SecondsInRow * (Num - 1);  // the others come when he lets go of the button
			for (int32 Index = 1; Index < Num; ++Index)
			{
				FAAEveningAct& Act = Add(FAAEveningAct::EKind::Build);
				Act.Piece = FAAPiece(Type, Site + First + Step * Index, Rotation);
				Act.bInRow = true;
			}
		}
		/** Chooses what the machine placed last makes. */
		void Choose(const TArray<FName>& Recipes)
		{
			Seconds += SecondsForWindow;
			const FAAPiece Machine = Acts.Last().Piece;
			FAAEveningAct& Act = Add(FAAEveningAct::EKind::Recipes);
			Act.Piece = Machine;
			Act.Recipes = Recipes;
		}
		void OpenDoor(const FAAPiece& Door, double Hours)
		{
			FAAEveningAct& Act = Add(FAAEveningAct::EKind::Door);
			Act.Piece = Door;
			Act.bOpen = true;
			Act.Hours = Hours;
		}
		FAAEveningAct& Add(FAAEveningAct::EKind Kind)
		{
			FAAEveningAct& Act = Acts.AddDefaulted_GetRef();
			Act.Kind = Kind;
			Act.Hours = FAAEvening::Arrival + Seconds * HoursPerSimSecond();
			Act.Stand = At;
			return Act;
		}

	private:
		double Seconds = 0.0;
		FVector2D At = Start;
		EAAPieceType InHand = EAAPieceType::Count;
	};

	TSharedRef<FJsonObject> JsonOfMachine(const FAAEvening::FMachineNight& Machine)
	{
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		auto Time = [&Out](const TCHAR* Field, double Hours) { Out->SetStringField(Field, Hours < 0.0 ? FString() : ClockOf(Hours)); };
		Out->SetStringField(TEXT("name"), Machine.Name);
		Time(TEXT("slow_from"), Machine.SlowFrom);
		Time(TEXT("stopped_at"), Machine.StoppedAt);
		Out->SetNumberField(TEXT("slowest"), Machine.Slowest);
		Time(TEXT("slowest_at"), Machine.SlowestAt);
		Out->SetNumberField(TEXT("slowest_c"), Machine.SlowestCelsius);
		Out->SetNumberField(TEXT("hottest_c"), Machine.Hottest);
		Time(TEXT("hottest_at"), Machine.HottestAt);
		Out->SetNumberField(TEXT("coldest_c"), Machine.Coldest);
		Time(TEXT("coldest_at"), Machine.ColdestAt);
		Time(TEXT("too_hot_from"), Machine.TooHotFrom);
		return Out;
	}

	TArray<TSharedPtr<FJsonValue>> JsonOfTexts(const TArray<FString>& Texts)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FString& Text : Texts)
		{
			Out.Add(MakeShared<FJsonValueString>(Text));
		}
		return Out;
	}

	/** What the command line asks for. False if there is no evening on it. */
	bool ReadChoice(FAAEveningChoice& Out)
	{
		if (!FParse::Value(FCommandLine::Get(), TEXT("AAEvening="), Out.Number))
		{
			return false;
		}
		int32 Value = 0;
		Out.bNightsWork = !(FParse::Value(FCommandLine::Get(), TEXT("AAEveningCrateOnly="), Value) && Value != 0);
		Out.bPressBetween = FParse::Value(FCommandLine::Get(), TEXT("AAEveningPress="), Value) && Value != 0;
		return true;
	}
}

// ---------------------------------------------------------------------------------------------
// What he does
// ---------------------------------------------------------------------------------------------

TArray<FAAEveningAct> FAAEvening::PlanOf(const FAAEveningChoice& Choice)
{
	using namespace AAEveningParts;
	if (Choice.Number < 1 || Choice.Number > Count)
	{
		return {};
	}
	const bool bHut = Choice.Number != 1;
	const bool bTwo = HasTwoBloomeries(Choice);
	const bool bBetween = bTwo && Choice.bPressBetween;
	const FIntPoint Size = SizeOf(Choice);
	const FIntVector Along(F, 0, 0);
	const FIntVector Across(0, F, 0);
	const int32 Wide = Size.X * F;
	const int32 Deep = Size.Y * F;
	// From here he sees and reaches every place in the hut, also those beside a crusher that is higher than his
	// eyes. No machine will stand on it.
	const double MiddleX = Site.X + Wide * 0.5;
	const double MiddleY = Site.Y + 4.5;

	FPlanner He;
	if (bTwo)
	{
		He.Add(FAAEveningAct::EKind::Given);
	}
	He.Think(SecondsToLookRound);
	if (bHut)
	{
		He.WalkTo(Site.X - 1.5, Site.Y + Deep * 0.5);
		for (int32 Row = 0; Row < Size.Y; ++Row)
		{
			He.PutRow(EAAPieceType::Foundation, Across * Row, Along, Size.X);
		}
	}
	He.WalkTo(MiddleX, MiddleY);

	// The furnace first: it takes over a minute to get hot, and at 17:30 there should be iron. All furnaces
	// stand at the wall away from the station, their mouths to the room (turned by 2), the rest opposite.
	He.Put(EAAPieceType::Bloomery, FIntVector(1, 6, 0), 2);
	if (bTwo)
	{
		He.Put(EAAPieceType::Bloomery, FIntVector(bBetween ? 5 : 3, 6, 0), 2);
	}
	He.Think(SecondsToThink);

	const FAAPiece Door(EAAPieceType::DoorWall, Site + Across, 2);
	if (bHut)
	{
		// The wall behind the furnaces from its free end on; then round to the door, which is new and so shut.
		He.PutRow(EAAPieceType::Wall, FIntVector(Wide - F, Deep, 0), Along * -1, Size.X, 1);
		He.PutRow(EAAPieceType::Wall, FIntVector(Wide, Deep - F, 0), Across * -1, Size.Y, 0);
		He.PutRow(EAAPieceType::Wall, FIntVector(Wide - F, 0, 0), Along * -1, Size.X, 3);
		He.Put(EAAPieceType::Wall, FIntVector(0, 0, 0), 2);
		He.Put(EAAPieceType::DoorWall, Across, 2);
		He.Think(SecondsToThink);
		for (int32 Row = 0; Row < Size.Y; ++Row)
		{
			He.PutRow(EAAPieceType::Roof, Across * Row + FIntVector(0, 0, AABuild::WallHeight), Along, Size.X);
		}
		He.Think(SecondsToThink);
	}

	// The others as the iron goes, crusher, press, assembler, with a way of 2 m and more down the middle. They
	// come with what they usually make; only the kiln must be told: the timber that is left becomes charcoal.
	He.Put(EAAPieceType::Crusher, FIntVector(bBetween ? 3 : 0, 0, 0));
	if (bBetween)
	{
		He.Put(EAAPieceType::Press, FIntVector(3, 6, 0), 2);
	}
	else
	{
		He.Put(EAAPieceType::Press, FIntVector(bTwo ? 3 : 4, 0, 0));
	}
	He.Put(EAAPieceType::Assembler, FIntVector(Wide - 3, 0, 0));
	if (bBetween)
	{
		He.Put(EAAPieceType::Kiln, FIntVector(0, 0, 0));
	}
	else
	{
		He.Put(EAAPieceType::Kiln, FIntVector(5, 5, 0), 2);
	}
	He.Choose({ TEXT("charcoal") });
	// The stove stays unlit: the furnaces warm the hut, and the timber is worth more as charcoal.
	He.Put(EAAPieceType::Stove, FIntVector(Wide - 1, 3, 0), 1);

	if (Choice.Number == 4)
	{
		He.WalkTo(Site.X + 1.5, Site.Y + 4.5);
		He.OpenDoor(Door, 29.0);
	}
	return MoveTemp(He.Acts);
}

FVector FAAEvening::MiddleOf(const FAAEveningChoice& Choice)
{
	using namespace AAEveningParts;
	const FIntPoint Size = SizeOf(Choice);
	return FVector(Site.X + Size.X * F * 0.5, Site.Y + 3.5, 1.6);
}

// ---------------------------------------------------------------------------------------------
// Playing
// ---------------------------------------------------------------------------------------------

FAAEvening::FAAEvening(UWorld& InWorld, const FAAEveningChoice& InChoice, bool bGoOn)
	: Build(InWorld.GetSubsystem<UAABuildSubsystem>())
	, Economy(InWorld.GetSubsystem<UAAEconomySubsystem>())
	, Heat(InWorld.GetSubsystem<UAAHeatBridgeSubsystem>())
	, Night(InWorld.GetSubsystem<UAANightSubsystem>())
	, Clock(InWorld.GetSubsystem<UAATimeOfDaySubsystem>())
	, Choice(InChoice)
	, Plan(PlanOf(InChoice))
{
	using namespace AAEveningParts;
	if (Plan.Num() == 0)
	{
		Trouble.Add(FString::Printf(TEXT("there is no evening %d"), Choice.Number));
	}
	if (!IsReady())
	{
		Trouble.Add(TEXT("the world has no running sim"));
		return;
	}
	if (bGoOn)
	{
		while (NextAct < Plan.Num() && Plan[NextAct].Hours <= Now() + SameHours)
		{
			++NextAct;
		}
		while (NextRow <= Now() + SameHours)
		{
			NextRow += 1.0;
		}
	}
}

bool FAAEvening::IsReady() const
{
	return Build.IsValid() && Economy.IsValid() && Heat.IsValid() && Heat->IsReady() && Night.IsValid() && Clock.IsValid();
}

double FAAEvening::Now() const
{
	return Clock->GetDay() * 24.0 + Clock->GetHours();
}

int32 FAAEvening::FindId(const FAAPiece& Piece) const
{
	const FAAPiece* Found = Build->GetPieces().FindByPredicate([&Piece](const FAAPiece& Each) { return Each.Type == Piece.Type && Each.Origin == Piece.Origin; });
	return Found ? Found->Id : 0;
}

void FAAEvening::Do(const FAAEveningAct& Act)
{
	using namespace AAEveningParts;
	const FString Name = AABuild::DisplayName(Act.Piece.Type).ToString();
	FString What = Name;
	FText Why;
	bool bDone = false;
	switch (Act.Kind)
	{
	case FAAEveningAct::EKind::Given:
		Economy->AddCrates(EAAPieceType::Bloomery, 1);
		bDone = !Choice.bNightsWork || Heat->PutGoods(Economy->GetStationStore(), NightsWork());
		What = TEXT("given: a second bloomery in its crate");
		if (Choice.bNightsWork)
		{
			What += TEXT(", and ") + NightsWork().ToText().ToString();
		}
		break;
	case FAAEveningAct::EKind::Build:
		bDone = Economy->Build(Act.Piece, &Why) != 0;
		break;
	case FAAEveningAct::EKind::Recipes:
		bDone = Heat->SetRecipes(FindId(Act.Piece), Act.Recipes);
		What = Name + TEXT(" set to make ") + FString::JoinBy(Act.Recipes, TEXT(", "), [](FName Recipe) { return Recipe.ToString(); });
		break;
	case FAAEveningAct::EKind::Door:
		bDone = Build->SetDoorOpen(FindId(Act.Piece), Act.bOpen);
		What = Act.bOpen ? TEXT("door opened") : TEXT("door shut");
		if (bDone && Act.bOpen)
		{
			Look();
			DoorAt = Now();
			BadAtDoor = Machines.FilterByPredicate([](const FMachineNight& Machine) { return Machine.bWorkNow && Machine.SpeedNow < Slow; });
		}
		break;
	}
	if (!bDone)
	{
		Trouble.Add(FString::Printf(TEXT("%s: %s at (%d, %d) refused: %s"), *ClockOf(Now()), *What, Act.Piece.Origin.X, Act.Piece.Origin.Y,
			Why.IsEmpty() ? TEXT("no such piece or goods") : *Why.ToString()));
		UE_LOG(LogAboveAmbient, Warning, TEXT("AAEvening: %s"), *Trouble.Last());
		return;
	}
	if (Act.Kind == FAAEveningAct::EKind::Build && Deeds.Num() > 0 && Deeds.Last().What == What)
	{
		Deeds.Last().To = Now();
		++Deeds.Last().Count;
	}
	else
	{
		Deeds.Add({ Now(), Now(), What, 1 });
	}
}

bool FAAEvening::PlayUntil(double Until)
{
	using namespace AAEveningParts;
	if (Plan.Num() == 0 || !IsReady())
	{
		return false;
	}
	const double StepHours = Heat->GetStepSeconds() * HoursPerSimSecond();
	// The morning's sledge comes in the step that ends the night, and gives everybody work: the last row is from the step before.
	const auto TimeOf = [StepHours](double Row) { return Row < Morning - SameHours ? Row : Row - StepHours; };
	const double Began = FPlatformTime::Seconds();
	const double WallBefore = WallSeconds;
	// Every turn takes at least one step, so this many are enough for any evening.
	const int32 MostTurns = FMath::CeilToInt32(FMath::Max(0.0, Until - Now()) / StepHours) + 2;
	for (int32 Turn = 0; Turn < MostTurns; ++Turn)
	{
		while (NextAct < Plan.Num() && Plan[NextAct].Hours <= Now() + SameHours)
		{
			Do(Plan[NextAct++]);
		}
		if (TimeOf(NextRow) <= Now() + SameHours)
		{
			AddRow(NextRow);
			NextRow += 1.0;
		}
		if (Now() >= Until - SameHours)
		{
			break;
		}
		// On to whatever comes first: the end, a row, something to do; and by night no further than the next step.
		double Next = FMath::Min3(Until, TimeOf(NextRow), FMath::Max(AANight::FromHour, Now() + StepHours));
		if (NextAct < Plan.Num())
		{
			Next = FMath::Min(Next, Plan[NextAct].Hours);
		}
		const int32 Wanted = FMath::Max(1, FMath::CeilToInt32((Next - Now()) / StepHours - 1.0e-3));
		const int32 Taken = Heat->AdvanceSim(Wanted * Heat->GetStepSeconds(), /*bAdvanceClock*/ true);
		Steps += Taken;
		WallSeconds = WallBefore + FPlatformTime::Seconds() - Began;
		if (Taken < Wanted || WallSeconds > MostWallSeconds)
		{
			Trouble.Add(FString::Printf(TEXT("%s: the sim took %d steps of %d, after %.0f s"), *ClockOf(Now()), Taken, Wanted, WallSeconds));
			break;
		}
		Look();
	}
	return Trouble.Num() == 0;
}

void FAAEvening::Look()
{
	using namespace AAEveningParts;
	const double Hours = Now();
	if (Hours < AANight::FromHour - SameHours || Hours > Morning - SameHours)
	{
		return;  // by day nothing counts, and what the sledge brings at 07:30 is not the night's work
	}
	const bool bAfterDoor = DoorAt >= 0.0 && Hours > DoorAt + SameHours;
	for (const FAAPiece& Piece : Build->GetPieces())
	{
		FAAMachineView View;
		if (!AABuild::IsMachine(Piece.Type) || !Heat->GetMachineView(Piece.Id, View))
		{
			continue;
		}
		FMachineNight* Machine = Machines.FindByPredicate([&Piece](const FMachineNight& Each) { return Each.PieceId == Piece.Id; });
		if (Machine == nullptr)
		{
			Machine = &Machines.AddDefaulted_GetRef();
			Machine->PieceId = Piece.Id;
			Machine->Type = Piece.Type;
			Machine->Name = Night->GetMachineName(Piece.Id).ToString();
		}
		// As the night's test sees it.
		const FAANightMachineSample Seen = AANight::LookAt(View);
		Machine->SpeedNow = Seen.Speed;
		Machine->bWorkNow = Seen.bHasWork;
		if (Seen.bHasWork)
		{
			if (Seen.Speed < Machine->Slowest)
			{
				Machine->Slowest = Seen.Speed;
				Machine->SlowestAt = Hours;
				Machine->SlowestCelsius = View.FeltCelsius;
			}
			Machine->SlowFrom = Machine->SlowFrom < 0.0 && Seen.Speed < Slow ? Hours : Machine->SlowFrom;
			Machine->StoppedAt = Machine->StoppedAt < 0.0 && Seen.Speed <= 0.0 ? Hours : Machine->StoppedAt;
		}
		if (View.FeltCelsius > Machine->Hottest)
		{
			Machine->Hottest = View.FeltCelsius;
			Machine->HottestAt = Hours;
		}
		if (View.FeltCelsius < Machine->Coldest)
		{
			Machine->Coldest = View.FeltCelsius;
			Machine->ColdestAt = Hours;
		}
		if (View.bHasLimits && Machine->TooHotFrom < 0.0 && View.FeltCelsius >= View.StopHotCelsius)
		{
			Machine->TooHotFrom = Hours;
		}
		if (bAfterDoor && View.FeltCelsius < ColdestSinceDoor)
		{
			ColdestSinceDoor = View.FeltCelsius;
			ColdestSinceDoorAt = Hours;
			ColdestSinceDoorName = Machine->Name;
		}
	}
	if (bAfterDoor && AllWellAt < 0.0 && !BadAtDoor.ContainsByPredicate([this](const FMachineNight& Bad)
	{
		const FMachineNight* Machine = Machines.FindByPredicate([&Bad](const FMachineNight& Each) { return Each.PieceId == Bad.PieceId; });
		return Machine && Machine->SpeedNow < Slow;
	}))
	{
		AllWellAt = Hours;
	}
}

void FAAEvening::AddRow(double Hours)
{
	FRow& Row = Rows.AddDefaulted_GetRef();
	Row.Hours = Hours;
	Row.Outdoors = Clock->GetAmbientCelsius();
	FAARoomView Room;
	Row.Room = Heat->GetRoomView(AABuild::GridToWorld(MiddleOf(Choice)), Room) ? Room.Celsius : Row.Outdoors;
	for (const FAAPiece& Piece : Build->GetPieces())
	{
		FAAMachineView View;
		if (AABuild::IsMachine(Piece.Type) && Heat->GetMachineView(Piece.Id, View))
		{
			Row.Machines.Add(MoveTemp(View));
		}
	}
	Heat->GetStoreGoods(Economy->GetStationStore(), Row.Goods);
	Row.Frames = Heat->GetMadeSoFar(TEXT("frame"));
}

// ---------------------------------------------------------------------------------------------
// What came of it
// ---------------------------------------------------------------------------------------------

const FAAEvening::FMachineNight* FAAEvening::FindMachine(EAAPieceType Type) const
{
	return Machines.FindByPredicate([Type](const FMachineNight& Machine) { return Machine.Type == Type; });
}

TArray<FAAEvening::FCheck> FAAEvening::Judge() const
{
	using namespace AAEveningParts;
	TArray<FCheck> Out;
	const FAANightResult* Result = Night.IsValid() && Night->GetNights().Num() > 0 ? &Night->GetNights().Last() : nullptr;
	if (Result == nullptr)
	{
		Out.Add({ TEXT("the night is over"), TEXT("no night was judged"), false });
		return Out;
	}
	const FString Verdict = Result->bPassed ? TEXT("passed") : TEXT("failed");
	switch (Choice.Number)
	{
	case 1:
	{
		Out.Add({ TEXT("the night is failed"), Verdict, !Result->bPassed });
		const FText* Cold = Result->Lines.FindByPredicate([](const FText& Line) { return Line.ToString().Contains(TEXT("too cold")); });
		Out.Add({ TEXT("the board names the cold"), Cold ? Cold->ToString() : TEXT("no line about it"), Cold != nullptr });
		break;
	}
	case 2:
		Out.Add({ TEXT("the night is passed"), Verdict, Result->bPassed });
		break;
	case 3:
	{
		auto Passes = [](const FMachineNight* Machine)
		{
			return Machine == nullptr ? FString(TEXT("there is none"))
				: Machine->TooHotFrom >= 0.0 ? FString::Printf(TEXT("%s at %s"), *Machine->Name, *ClockOf(Machine->TooHotFrom))
				: FString::Printf(TEXT("%s never; at the most %s, at %s"), *Machine->Name, *CelsiusOf(Machine->Hottest), *ClockOf(Machine->HottestAt));
		};
		const FMachineNight* Crusher = FindMachine(EAAPieceType::Crusher);
		const FMachineNight* Press = FindMachine(EAAPieceType::Press);
		Out.Add({ TEXT("the crusher passes 90 C soon after midnight"), Passes(Crusher), Crusher && Crusher->TooHotFrom >= 24.0 && Crusher->TooHotFrom <= 26.0 });
		Out.Add({ TEXT("the press passes 90 C before morning"), Passes(Press), Press && Press->TooHotFrom >= 24.0 });
		break;
	}
	case 4:
	{
		FString Found = BadAtDoor.Num() == 0 ? TEXT("nothing was slow when the door was opened")
			: FString::JoinBy(BadAtDoor, TEXT(", "), [](const FMachineNight& Machine)
			{
				return Machine.SpeedNow > 0.0 ? FString::Printf(TEXT("%s was at %.0f %%"), *Machine.Name, Machine.SpeedNow * 100.0) : FString::Printf(TEXT("%s stood still"), *Machine.Name);
			}) + (AllWellAt < 0.0 ? FString(TEXT("; still so in the morning"))
				: FString::Printf(TEXT("; above 80 %% again %.1f s after the door was opened"), (AllWellAt - DoorAt) / HoursPerSimSecond()));
		Out.Add({ TEXT("within two minutes what stopped runs again"), MoveTemp(Found),
			BadAtDoor.Num() > 0 && AllWellAt >= 0.0 && AllWellAt - DoorAt <= 120.0 * HoursPerSimSecond() });
		Out.Add({ TEXT("nothing freezes"), FString::Printf(TEXT("coldest since then: %s, %s at %s"), *ColdestSinceDoorName, *CelsiusOf(ColdestSinceDoor), *ClockOf(ColdestSinceDoorAt)),
			DoorAt >= 0.0 && ColdestSinceDoor > 0.0 && ColdestSinceDoor < 1000.0 });
		break;
	}
	default:
		break;
	}
	return Out;
}

TSharedRef<FJsonObject> FAAEvening::ToJson() const
{
	using namespace AAEveningParts;
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("evening"), Choice.Number);
	Root->SetBoolField(TEXT("nights_work"), Choice.bNightsWork);
	Root->SetBoolField(TEXT("press_between"), Choice.bPressBetween);
	Root->SetNumberField(TEXT("wall_seconds"), WallSeconds);
	Root->SetNumberField(TEXT("sim_steps"), Steps);
	Root->SetArrayField(TEXT("trouble"), JsonOfTexts(Trouble));

	TArray<TSharedPtr<FJsonValue>> List;
	for (const FDeed& Deed : Deeds)
	{
		const TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
		One->SetStringField(TEXT("from"), ClockOf(Deed.From));
		One->SetStringField(TEXT("to"), ClockOf(Deed.To));
		One->SetStringField(TEXT("what"), Deed.What);
		One->SetNumberField(TEXT("count"), Deed.Count);
		List.Add(MakeShared<FJsonValueObject>(One));
	}
	Root->SetArrayField(TEXT("deeds"), List);
	// The hut stands with its last roof.
	double HutAt = -1.0;
	for (const FAAEveningAct& Act : Plan)
	{
		HutAt = Act.Piece.Type == EAAPieceType::Roof ? Act.Hours : HutAt;
	}
	Root->SetStringField(TEXT("hut_stands"), HutAt < 0.0 ? FString() : ClockOf(HutAt));

	List.Reset();
	for (const FRow& Row : Rows)
	{
		const TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
		One->SetStringField(TEXT("clock"), ClockOf(Row.Hours));
		One->SetNumberField(TEXT("outdoors_c"), Row.Outdoors);
		One->SetNumberField(TEXT("room_c"), Row.Room);
		TArray<TSharedPtr<FJsonValue>> OfRow;
		for (const FAAMachineView& View : Row.Machines)
		{
			const TSharedRef<FJsonObject> Machine = MakeShared<FJsonObject>();
			Machine->SetStringField(TEXT("name"), Night.IsValid() ? Night->GetMachineName(View.PieceId).ToString() : FString());
			Machine->SetNumberField(TEXT("felt_c"), View.FeltCelsius);
			Machine->SetNumberField(TEXT("body_c"), View.BodyCelsius);
			Machine->SetNumberField(TEXT("hearth_c"), View.HearthCelsius);
			Machine->SetNumberField(TEXT("speed"), View.Speed);
			Machine->SetBoolField(TEXT("has_work"), View.bHasWork);
			Machine->SetNumberField(TEXT("batches"), static_cast<double>(View.BatchesDone));
			OfRow.Add(MakeShared<FJsonValueObject>(Machine));
		}
		One->SetArrayField(TEXT("machines"), OfRow);
		const TSharedRef<FJsonObject> Goods = MakeShared<FJsonObject>();
		for (const FAAGoodsLine& Line : Row.Goods.Lines)
		{
			Goods->SetNumberField(Line.Item.ToString(), Line.Quantity);
		}
		One->SetObjectField(TEXT("goods"), Goods);
		One->SetNumberField(TEXT("frames"), Row.Frames);
		List.Add(MakeShared<FJsonValueObject>(One));
	}
	Root->SetArrayField(TEXT("rows"), List);

	List.Reset();
	for (const FMachineNight& Machine : Machines)
	{
		List.Add(MakeShared<FJsonValueObject>(JsonOfMachine(Machine)));
	}
	Root->SetArrayField(TEXT("machines"), List);

	const FAANightResult* Result = Night.IsValid() && Night->GetNights().Num() > 0 ? &Night->GetNights().Last() : nullptr;
	if (Result)
	{
		Root->SetBoolField(TEXT("passed"), Result->bPassed);
		Root->SetNumberField(TEXT("iron_share"), Result->IronShare);
		Root->SetNumberField(TEXT("frames"), Result->Frames);
		TArray<FString> Board;
		for (const FText& Line : Result->Lines)
		{
			Board.Add(Line.ToString());
		}
		Root->SetArrayField(TEXT("board"), JsonOfTexts(Board));
	}

	List.Reset();
	bool bAsWritten = true;
	for (const FCheck& Check : Judge())
	{
		const TSharedRef<FJsonObject> One = MakeShared<FJsonObject>();
		One->SetStringField(TEXT("written"), Check.Written);
		One->SetStringField(TEXT("found"), Check.Found);
		One->SetBoolField(TEXT("met"), Check.bMet);
		List.Add(MakeShared<FJsonValueObject>(One));
		bAsWritten &= Check.bMet;
	}
	Root->SetArrayField(TEXT("checks"), List);
	Root->SetBoolField(TEXT("as_written"), bAsWritten && Trouble.Num() == 0);
	return Root;
}

// ---------------------------------------------------------------------------------------------
// From the command line
// ---------------------------------------------------------------------------------------------

void FAAEvening::ApplySwitch(UWorld* World)
{
	using namespace AAEveningParts;
	FAAEveningChoice Choice;
	double Until = 0.0;
	if (World == nullptr || !ReadChoice(Choice) || !FParse::Value(FCommandLine::Get(), TEXT("AAEveningUntil="), Until))
	{
		return;
	}
	// Before noon is the next morning.
	Until = FMath::Clamp(Until < 12.0 ? Until + 24.0 : Until, Arrival, Morning);
	FAAEvening Evening(*World, Choice);
	const bool bWell = Evening.PlayUntil(Until);
	// All those hours passed within one frame, so everything the survey said stood on the screen at once. Saved and
	// loaded here, the game is the same to the last digit, and what was said before a load is no longer news.
	UAASaveSubsystem* Saves = World->GetSubsystem<UAASaveSubsystem>();
	FString Error;
	if (Saves == nullptr || !Saves->LoadFromString(Saves->SaveToString(), Error))
	{
		UE_LOG(LogAboveAmbient, Warning, TEXT("AAScenario: evening %d could not be loaded again: %s"), Choice.Number, *Error);
	}
	UE_LOG(LogAboveAmbient, Display, TEXT("AAScenario: played evening %d until %s in %.1f s%s"), Choice.Number, *ClockOf(Until), Evening.WallSeconds,
		bWell ? TEXT("") : *(TEXT("; ") + FString::Join(Evening.GetTrouble(), TEXT("; "))));
}

void FAAEvening::StartIfRequested()
{
	using namespace AAEveningParts;
	FString OutPath;
	FAAEveningChoice Choice;
	if (!FParse::Value(FCommandLine::Get(), TEXT("AAEveningOut="), OutPath) || OutPath.IsEmpty() || !ReadChoice(Choice))
	{
		return;
	}
	OutPath = FPaths::ConvertRelativePathToFull(OutPath);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([OutPath, Choice, Began = FPlatformTime::Seconds()](float /*DeltaSeconds*/)
	{
		// The map is up once the station has its store.
		UWorld* World = GEngine ? GEngine->GetCurrentPlayWorld() : nullptr;
		const UAAEconomySubsystem* Economy = World && World->HasBegunPlay() ? World->GetSubsystem<UAAEconomySubsystem>() : nullptr;
		if (Economy == nullptr || Economy->GetStationStore() == 0)
		{
			World = nullptr;
		}
		if (World == nullptr)
		{
			constexpr double MostSecondsToWait = 120.0;
			if (FPlatformTime::Seconds() - Began < MostSecondsToWait)
			{
				return true;
			}
			UE_LOG(LogAboveAmbient, Error, TEXT("AAEvening: FAILED, no map with a field station after %.0f s"), MostSecondsToWait);
			FPlatformMisc::RequestExitWithStatus(false, 1);
			return false;
		}
		FAAEvening Evening(*World, Choice);
		const bool bWell = Evening.PlayUntil(Morning);
		FString Json;
		FJsonSerializer::Serialize(Evening.ToJson(), TJsonWriterFactory<>::Create(&Json));
		const bool bWritten = FFileHelper::SaveStringToFile(Json, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogAboveAmbient, Display, TEXT("AAEvening: evening %d played in %.1f s, %s %s"), Choice.Number, Evening.WallSeconds, bWritten ? TEXT("wrote") : TEXT("could not write"), *OutPath);
		FPlatformMisc::RequestExitWithStatus(false, bWell && bWritten ? 0 : 1);
		return false;
	}));
}
