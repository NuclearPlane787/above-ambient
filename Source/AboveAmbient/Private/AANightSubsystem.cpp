#include "AANightSubsystem.h"

#include "AABuildSubsystem.h"
#include "AAEconomySubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AASaveSubsystem.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/World.h"

namespace
{
	const FName NightSectionName(TEXT("night"));
	/** After the pieces, the sim and the clock: what is saved here speaks of them. */
	constexpr int32 NightSectionOrder = 500;
	constexpr int32 MessagesKept = 60;

	/** The store of the field station, or 0 if there is none, or as long as the build subsystem has no word for it. */
	template <typename TBuild>
	int32 FindSurveysStore(const TBuild& Build)
	{
		if constexpr (requires { Build.GetStationStore(); })
		{
			return Build.GetStationStore();
		}
		else
		{
			return 0;
		}
	}
}

bool UAANightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

template <typename TEconomy>
void UAANightSubsystem::ListenToSledge(TEconomy& From)
{
	if constexpr (requires { From.OnSledge.AddUObject(this, &UAANightSubsystem::HandleSledge); })
	{
		From.OnSledge.AddUObject(this, &UAANightSubsystem::HandleSledge);
	}
}

void UAANightSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Build = Cast<UAABuildSubsystem>(Collection.InitializeDependency(UAABuildSubsystem::StaticClass()));
	Clock = Cast<UAATimeOfDaySubsystem>(Collection.InitializeDependency(UAATimeOfDaySubsystem::StaticClass()));
	Heat = Cast<UAAHeatBridgeSubsystem>(Collection.InitializeDependency(UAAHeatBridgeSubsystem::StaticClass()));
	Economy = Cast<UAAEconomySubsystem>(Collection.InitializeDependency(UAAEconomySubsystem::StaticClass()));
	Saves = Cast<UAASaveSubsystem>(Collection.InitializeDependency(UAASaveSubsystem::StaticClass()));
	if (Heat)
	{
		StepHandle = Heat->OnSimStepped.AddUObject(this, &UAANightSubsystem::HandleStep);
	}
	if (Economy)
	{
		ListenToSledge(*Economy);
	}
	if (Saves)
	{
		FAASaveSection Section;
		Section.Name = NightSectionName;
		Section.Order = NightSectionOrder;
		Section.Save = [this]
		{
			// A machine placed since the last step has its number too, whether anything on the screen has named it or not.
			if (Build)
			{
				RefreshPieces();
			}
			return SaveState();
		};
		Section.Check = [](const FJsonObject& Saved, FString& OutError, FText&)
		{
			FState NotUsed;
			return ReadState(Saved, NotUsed, OutError);
		};
		Section.Load = [this](const FJsonObject& Saved)
		{
			FState Loaded;
			FString NotUsed;
			if (ReadState(Saved, Loaded, NotUsed))
			{
				State = MoveTemp(Loaded);
				bPiecesKnown = false;
			}
		};
		Saves->AddSection(Section);
	}
}

void UAANightSubsystem::Deinitialize()
{
	if (Heat)
	{
		Heat->OnSimStepped.Remove(StepHandle);
	}
	if (Saves)
	{
		Saves->RemoveSection(NightSectionName);
	}
	// The sledge's delegate knows this object only weakly; the economy goes with the same world.
	Super::Deinitialize();
}

double UAANightSubsystem::GetHoursSinceStart() const
{
	return Clock ? Clock->GetDay() * 24.0 + Clock->GetHours() : 0.0;
}

void UAANightSubsystem::HandleStep(double /*DtSeconds*/)
{
	if (bMadeUp || !Heat || !Build || !Clock)
	{
		return;
	}
	RefreshPieces();
	const FAANightSample Sample = TakeSample();
	StepNight(Sample);
	StepOrders(Sample.Hours, [this](FName Item) { return Heat->GetMadeSoFar(Item); });
}

void UAANightSubsystem::RefreshPieces()
{
	if (bPiecesKnown && SeenRevision == Build->GetRevision())
	{
		return;
	}
	bPiecesKnown = true;
	SeenRevision = Build->GetRevision();
	Machines.Reset();
	Stores.Reset();
	// The station's store first, else the first one placed: there the survey takes from first, and puts its thanks.
	if (const int32 StationStore = FindSurveysStore(*Build))
	{
		Stores.Add(StationStore);
	}
	TMap<int32, int32> Numbers;
	TMap<EAAPieceType, TSet<int32>> Taken;
	for (const FAAPiece& Piece : Build->GetPieces())
	{
		if (Piece.Type == EAAPieceType::Store)
		{
			Stores.AddUnique(Piece.Id);
		}
		if (const int32* Number = State.NumberOfPiece.Find(Piece.Id))
		{
			Numbers.Add(Piece.Id, *Number);
			Taken.FindOrAdd(Piece.Type).Add(*Number);
		}
	}
	for (const FAAPiece& Piece : Build->GetPieces())
	{
		if (!AABuild::IsMachine(Piece.Type))
		{
			continue;
		}
		int32& Number = Numbers.FindOrAdd(Piece.Id);
		if (Number == 0)
		{
			// A new machine gets the lowest number that no other of its kind has.
			TSet<int32>& OfItsKind = Taken.FindOrAdd(Piece.Type);
			for (Number = 1; OfItsKind.Contains(Number); ++Number) {}
			OfItsKind.Add(Number);
		}
		FMachine& Machine = Machines.AddDefaulted_GetRef();
		Machine.PieceId = Piece.Id;
		Machine.Name = Number <= 1
			? AABuild::DisplayName(Piece.Type)
			: FText::Format(NSLOCTEXT("AboveAmbient", "MachineNumbered", "{0} {1}"), AABuild::DisplayName(Piece.Type), FText::AsNumber(Number));
	}
	State.NumberOfPiece = MoveTemp(Numbers);
}

FText UAANightSubsystem::GetMachineName(int32 PieceId)
{
	if (!Build)
	{
		return FText::GetEmpty();
	}
	RefreshPieces();
	const FMachine* Machine = Machines.FindByPredicate([PieceId](const FMachine& Candidate) { return Candidate.PieceId == PieceId; });
	return Machine ? Machine->Name : FText::GetEmpty();
}

FAANightSample UAANightSubsystem::TakeSample()
{
	FAANightSample Sample;
	Sample.Hours = GetHoursSinceStart();
	if (!FAANightBook::LooksAtMachines(Sample.Hours))
	{
		return Sample;  // by day the test looks at nothing
	}
	Sample.bIron = Heat->IsIronBeingMade();
	Sample.Frames = Heat->GetMadeSoFar(TEXT("frame"));
	int32 Bloomeries = 0;
	Sample.Machines.Reserve(Machines.Num());
	for (const FMachine& Known : Machines)
	{
		FAAMachineView View;
		if (!Heat->GetMachineView(Known.PieceId, View))
		{
			continue;
		}
		FAANightMachineSample& Machine = Sample.Machines.Add_GetRef(AANight::LookAt(View));
		Machine.PieceId = Known.PieceId;
		Machine.Name = Known.Name;
		if (View.Type != EAAPieceType::Bloomery || Sample.bIron)
		{
			continue;
		}
		// No iron: the bloomery that is nearest to making some says what holds it up.
		FName Missing;
		const EAANoIron Why = AANight::WhyNoIron(View, Missing);
		if (++Bloomeries == 1 || Why > Sample.NoIron)
		{
			Sample.NoIron = Why;
			Sample.Missing = Missing;
			Sample.Bloomery = Machine.Name.ToString();
		}
	}
	if (Bloomeries <= 1)
	{
		Sample.Bloomery.Reset();
	}
	return Sample;
}

void UAANightSubsystem::StepNight(const FAANightSample& Sample)
{
	const bool bPassedBefore = State.Nights.CountPassed() > 0;
	const bool bFirst = State.Nights.CountJudged() == 0;
	const bool bHadItsFrames = State.Nights.HasItsFrames();
	const FAANightBook::EEvent Event = State.Nights.Step(Sample);
	if (Event == FAANightBook::EEvent::Began)
	{
		if (bFirst)
		{
			SayAt(Sample.Hours, AANight::FirstBeginsText());
		}
		MarkMoment(FText::Format(NSLOCTEXT("AboveAmbient", "Moment_Begins", "{0}: the night's test has begun."), AANight::ClockText(AANight::FromHour)));
	}
	if (!bHadItsFrames && State.Nights.HasItsFrames())
	{
		SayAt(Sample.Hours, AANight::FramesText());  // no moment that ends fast time: nothing is left to do for it
	}
	if (Event == FAANightBook::EEvent::Lost)
	{
		SayAt(Sample.Hours, AANight::LostText(*GetTonight()));
	}
	if (Event == FAANightBook::EEvent::Ended)
	{
		SayAt(Sample.Hours, AANight::VerdictText(GetNights().Last(), !bPassedBefore));
		MarkMoment(FText::Format(NSLOCTEXT("AboveAmbient", "Moment_Verdict", "{0}: {1}"), AANight::ClockText(AANight::ToHour), AANight::VerdictInShort(GetNights().Last())));
	}
}

void UAANightSubsystem::StepOrders(double Hours, TFunctionRef<double(FName)> Made)
{
	if (!Heat || !Build)
	{
		return;
	}
	RefreshPieces();
	auto InStores = [this](FName Item)
	{
		double Sum = 0.0;
		for (const int32 Store : Stores)
		{
			Sum += Heat->CountGoods(Store, Item);
		}
		return Sum;
	};
	FAAOrderNews News;
	if (State.Orders.Step(Hours, Made, InStores, [this](const FAAGoods& Goods) { return TakeFromStores(Goods); }, News))
	{
		for (const TPair<EAAPieceType, int32>& Crate : News.Crates)
		{
			if (Economy)
			{
				Economy->AddCrates(Crate.Key, Crate.Value);
			}
		}
		if (!News.Goods.IsEmpty() && (Stores.Num() == 0 || !Heat->PutGoods(Stores[0], News.Goods)))
		{
			UE_LOG(LogAboveAmbient, Warning, TEXT("No store took the survey's thanks: %s"), *News.Goods.ToText().ToString());
		}
		SayAt(Hours, News.Text);
		SayAt(Hours, News.Besides);
		if (!News.Ended.IsEmpty())
		{
			MarkMoment(News.Ended);
		}
	}
}

void UAANightSubsystem::MarkMoment(const FText& What)
{
	++Moments;
	LastMoment = What;
}

bool UAANightSubsystem::TakeFromStores(const FAAGoods& Goods)
{
	TArray<TPair<int32, FAAGoods>> Taken;
	for (const FAAGoodsLine& Line : Goods.Lines)
	{
		double Rest = Line.Quantity;
		for (const int32 Store : Stores)
		{
			const double There = Heat->CountGoods(Store, Line.Item);
			const double Part = FMath::Min(Rest, AAGoods::WholeQuantity(Line.Item, There));
			if (Part > AAGoods::Tolerance && Heat->TakeGoods(Store, { { Line.Item, Part } }))
			{
				Taken.Emplace(Store, FAAGoods{ { Line.Item, Part } });
				Rest -= Part;
			}
		}
		if (Rest > AAGoods::Tolerance)
		{
			for (const TPair<int32, FAAGoods>& Entry : Taken)
			{
				Heat->PutGoods(Entry.Key, Entry.Value);
			}
			return false;
		}
	}
	return true;
}

void UAANightSubsystem::HandleSledge(const FAAGoods& Goods)
{
	Say(FText::Format(NSLOCTEXT("AboveAmbient", "Sledge_Came", "The morning sledge has come. In the station's store: {0}."), Goods.ToText()));
}

void UAANightSubsystem::Say(const FText& Text)
{
	SayAt(GetHoursSinceStart(), Text);
}

double UAANightSubsystem::GetNewsSeconds() const
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	return (NewsHiddenSince >= 0.0 ? NewsHiddenSince : Now) - NewsHiddenSeconds;
}

void UAANightSubsystem::SetNewsShown(bool bShown)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (bShown && NewsHiddenSince >= 0.0)
	{
		NewsHiddenSeconds += Now - NewsHiddenSince;
		NewsHiddenSince = -1.0;
	}
	else if (!bShown && NewsHiddenSince < 0.0)
	{
		NewsHiddenSince = Now;
	}
}

void UAANightSubsystem::SayAt(double Hours, const FText& Text)
{
	if (Text.IsEmpty())
	{
		return;
	}
	FAAMessage& Message = State.News.AddDefaulted_GetRef();
	Message.Text = Text;
	Message.Hours = Hours;
	Message.SaidAt = GetNewsSeconds();
	if (State.News.Num() > MessagesKept)
	{
		State.News.RemoveAt(0);
	}
	UE_LOG(LogAboveAmbient, Display, TEXT("Survey, day %d %s: %s"), AANight::DayOf(Hours), *AANight::ClockText(Hours).ToString(), *Text.ToString());
}

TArray<FText> UAANightSubsystem::GetMessages() const
{
	TArray<FText> Texts;
	for (const FAAMessage& Message : State.News)
	{
		Texts.Add(Message.Text);
	}
	return Texts;
}

void UAANightSubsystem::ShowMadeUp(const FAANightBook& Nights, const FAAOrderBook& Orders, const TArray<FAAMessage>& News)
{
	bMadeUp = true;
	State.Nights = Nights;
	State.Orders = Orders;
	State.News = News;
}

// ---------------------------------------------------------------------------------------------
// Saving: the section "night"
// ---------------------------------------------------------------------------------------------

TSharedRef<FJsonObject> UAANightSubsystem::SaveState() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	State.Nights.Save(*Out);
	const TSharedRef<FJsonObject> Orders = MakeShared<FJsonObject>();
	State.Orders.Save(*Orders);
	Out->SetObjectField(TEXT("orders"), Orders);
	TArray<TSharedPtr<FJsonValue>> News;
	for (const FAAMessage& Message : State.News)
	{
		const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetNumberField(TEXT("hours"), Message.Hours);
		Entry->SetStringField(TEXT("text"), Message.Text.ToString());
		News.Add(MakeShared<FJsonValueObject>(Entry));
	}
	Out->SetArrayField(TEXT("messages"), News);
	TArray<TSharedPtr<FJsonValue>> Numbers;
	for (const TPair<int32, int32>& Entry : State.NumberOfPiece)
	{
		Numbers.Add(MakeShared<FJsonValueNumber>(Entry.Key));
		Numbers.Add(MakeShared<FJsonValueNumber>(Entry.Value));
	}
	Out->SetArrayField(TEXT("machine_numbers"), Numbers);
	return Out;
}

bool UAANightSubsystem::ReadState(const FJsonObject& Saved, FState& Out, FString& OutError)
{
	const TSharedPtr<FJsonObject>* Orders = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* News = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Numbers = nullptr;
	if (!FAANightBook::Load(Saved, Out.Nights, OutError))
	{
		return false;
	}
	if (!Saved.TryGetObjectField(TEXT("orders"), Orders) || Orders == nullptr || !Orders->IsValid())
	{
		OutError = TEXT("the orders are missing");
		return false;
	}
	if (!FAAOrderBook::Load(**Orders, Out.Orders, OutError))
	{
		return false;
	}
	if (!Saved.TryGetArrayField(TEXT("messages"), News) || News == nullptr || News->Num() > MessagesKept
		|| !Saved.TryGetArrayField(TEXT("machine_numbers"), Numbers) || Numbers == nullptr || Numbers->Num() % 2 != 0)
	{
		OutError = TEXT("messages or machine numbers are missing");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *News)
	{
		const TSharedPtr<FJsonObject>* Entry = nullptr;
		FString Text;
		FAAMessage Message;
		if (!Value.IsValid() || !Value->TryGetObject(Entry) || Entry == nullptr || !Entry->IsValid() || !(*Entry)->TryGetStringField(TEXT("text"), Text)
			|| !(*Entry)->TryGetNumberField(TEXT("hours"), Message.Hours) || !(Message.Hours >= 0.0 && Message.Hours <= 1.0e9))
		{
			OutError = TEXT("a message is damaged");
			return false;
		}
		Message.Text = FText::FromString(Text);
		Out.News.Add(Message);
	}
	for (int32 Index = 0; Index < Numbers->Num(); Index += 2)
	{
		double PieceId = 0.0;
		double Number = 0.0;
		if (!(*Numbers)[Index].IsValid() || !(*Numbers)[Index]->TryGetNumber(PieceId) || !(*Numbers)[Index + 1].IsValid() || !(*Numbers)[Index + 1]->TryGetNumber(Number)
			|| !(PieceId >= 1.0 && PieceId < MAX_int32) || !(Number >= 1.0 && Number < MAX_int32))
		{
			OutError = TEXT("the machine numbers are damaged");
			return false;
		}
		Out.NumberOfPiece.Add(static_cast<int32>(PieceId), static_cast<int32>(Number));
	}
	return true;
}
