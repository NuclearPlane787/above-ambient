#include "AAEconomySubsystem.h"

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AASaveSubsystem.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/World.h"

namespace
{
	const FName EconomySectionName = TEXT("economy");
	/** After the pieces (this section speaks of their ids). Loading it reads no other section. */
	constexpr int32 EconomySectionOrder = 50;
	/** More crates than this in a save is taken as damage, and nobody can have more. */
	constexpr int32 MaxCrates = 1000000;
	/** Ids are whole numbers from 1 up to this. */
	constexpr double MaxPaidId = 2147483647.0;

	/**
	 * The store of the field station. The build subsystem knows it once the bridge's part of spec 004 is in
	 * (GetStationStore()). Until then, and in a world without a station, it is the first store placed.
	 */
	template <typename BuildType>
	int32 StationStoreOf(const BuildType& Build)
	{
		if constexpr (requires { Build.GetStationStore(); })
		{
			if (const int32 Id = Build.GetStationStore())
			{
				return Id;
			}
		}
		const FAAPiece* First = Build.GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Store; });
		return First ? First->Id : 0;
	}

	/** Mornings, counted from the first day's, whose sledge has come by this time of the clock (hours). */
	double SledgesBy(double Clock)
	{
		return FMath::FloorToDouble((Clock - UAAEconomySubsystem::SledgeHour) / 24.0);
	}

	bool ReadPieceId(double Number, int32& OutId)
	{
		if (!(Number >= 1.0 && Number <= MaxPaidId) || FMath::FloorToDouble(Number) != Number)
		{
			return false;
		}
		OutId = static_cast<int32>(Number);
		return true;
	}

	/** Reads "goods": { "timber": 48 }. False if there is an unknown item or a number that makes no sense. */
	bool ReadGoods(const FJsonObject& From, FAAGoods& Out)
	{
		const TSharedPtr<FJsonObject>* Lines = nullptr;
		if (!From.TryGetObjectField(TEXT("goods"), Lines) || Lines == nullptr || !Lines->IsValid())
		{
			return false;
		}
		Out = FAAGoods();
		for (const auto& Line : (*Lines)->Values)
		{
			const FName Item(*FString(Line.Key));
			double Quantity = 0.0;
			if (!AAGoods::AllItems().Contains(Item) || !Line.Value.IsValid() || !Line.Value->TryGetNumber(Quantity) || !FMath::IsFinite(Quantity) || Quantity <= 0.0)
			{
				return false;
			}
			Out.Add(Item, Quantity);
		}
		return true;
	}
}

bool UAAEconomySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAAEconomySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UAATimeOfDaySubsystem>();
	UAAHeatBridgeSubsystem* Heat = Collection.InitializeDependency<UAAHeatBridgeSubsystem>();
	UAASaveSubsystem* Saves = Collection.InitializeDependency<UAASaveSubsystem>();

	SledgeClock = GetClock();
	if (Heat)
	{
		SimSteppedHandle = Heat->OnSimStepped.AddUObject(this, &UAAEconomySubsystem::HandleSimStepped);
	}
	if (Saves)
	{
		FAASaveSection Section;
		Section.Name = EconomySectionName;
		Section.Order = EconomySectionOrder;
		Section.Save = [this]() { return Save(); };
		Section.Check = [](const FJsonObject& Saved, FString& OutError, FText&) { return CheckSaved(Saved, OutError); };
		Section.Load = [this](const FJsonObject& Saved) { Load(Saved); };
		Saves->AddSection(Section);
	}
}

void UAAEconomySubsystem::Deinitialize()
{
	if (const UWorld* World = GetWorld())
	{
		if (UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>())
		{
			Heat->OnSimStepped.Remove(SimSteppedHandle);
		}
		if (UAASaveSubsystem* Saves = World->GetSubsystem<UAASaveSubsystem>())
		{
			Saves->RemoveSection(EconomySectionName);
		}
	}
	OnSledge.Clear();
	Super::Deinitialize();
}

// ---------------------------------------------------------------------------------------------
// Prices and crates
// ---------------------------------------------------------------------------------------------

FAAGoods UAAEconomySubsystem::PriceOf(EAAPieceType Type)
{
	// The table of spec 004, B4. Walls and roofs cost by the square metre and measure 4 x 4 m; a door or a
	// vent comes on top of the timber wall or roof it sits in.
	constexpr double SquareMetres = 16.0;
	FAAGoods Price;
	switch (Type)
	{
	case EAAPieceType::Foundation:
		return { { TEXT("timber"), 16.0 } };
	case EAAPieceType::Wall:
	case EAAPieceType::Roof:
		return { { TEXT("timber"), 3.0 * SquareMetres } };
	case EAAPieceType::DoorWall:
		Price = PriceOf(EAAPieceType::Wall);
		Price.Add({ { TEXT("timber"), 10.0 }, { TEXT("iron_rod"), 2.0 } });
		return Price;
	case EAAPieceType::RoofVent:
		Price = PriceOf(EAAPieceType::Roof);
		Price.Add({ { TEXT("timber"), 8.0 }, { TEXT("iron_rod"), 2.0 } });
		return Price;
	case EAAPieceType::WallVent:
		Price = PriceOf(EAAPieceType::Wall);
		Price.Add({ { TEXT("timber"), 5.0 }, { TEXT("iron_rod"), 1.0 } });
		return Price;
	case EAAPieceType::BrickWall:
		return { { TEXT("brick"), 0.25 * SquareMetres }, { TEXT("quicklime"), 0.4 * SquareMetres } };
	case EAAPieceType::Store:
		return { { TEXT("timber"), 60.0 }, { TEXT("iron_rod"), 4.0 } };
	case EAAPieceType::Stove:
		return { { TEXT("brick"), 6.0 }, { TEXT("iron_plate"), 2.0 } };
	case EAAPieceType::Kiln:
		return { { TEXT("brick"), 18.0 }, { TEXT("clay"), 30.0 } };
	case EAAPieceType::Bloomery:
		return { { TEXT("brick"), 27.0 }, { TEXT("clay"), 40.0 }, { TEXT("iron_rod"), 4.0 } };
	case EAAPieceType::Crusher:
		return { { TEXT("frame"), 2.0 }, { TEXT("iron_plate"), 2.0 } };
	case EAAPieceType::Press:
		return { { TEXT("frame"), 3.0 }, { TEXT("coil"), 1.0 } };
	case EAAPieceType::Assembler:
		return { { TEXT("frame"), 2.0 }, { TEXT("coil"), 2.0 } };
	default:
		return Price;  // the notice board can't be built
	}
}

FAAGoods UAAEconomySubsystem::StartingGoods()
{
	return { { TEXT("timber"), 1000.0 }, { TEXT("hematite_ore"), 260.0 }, { TEXT("crushed_hematite"), 80.0 }, { TEXT("charcoal"), 150.0 }, { TEXT("iron_rod"), 24.0 } };
}

FAAGoods UAAEconomySubsystem::SledgeGoods()
{
	return { { TEXT("timber"), 900.0 }, { TEXT("hematite_ore"), 300.0 }, { TEXT("clay"), 100.0 }, { TEXT("limestone"), 60.0 }, { TEXT("native_copper"), 40.0 } };
}

int32 UAAEconomySubsystem::GetCrates(EAAPieceType Type) const
{
	const int32* Count = Crates.Find(Type);
	return Count ? *Count : 0;
}

void UAAEconomySubsystem::AddCrates(EAAPieceType Type, int32 Count)
{
	if (AABuild::IsMachine(Type))
	{
		Crates.Add(Type, static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(GetCrates(Type)) + Count, 0, MaxCrates)));
	}
}

void UAAEconomySubsystem::GiveStartingGoods(int32 StorePieceId)
{
	if (bArrived)
	{
		return;
	}
	UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (Heat == nullptr || !Heat->PutGoods(StorePieceId, StartingGoods()))
	{
		UE_LOG(LogAboveAmbient, Warning, TEXT("Economy: piece %d is no store, so the player arrives with nothing"), StorePieceId);
		return;
	}
	bArrived = true;
	for (const EAAPieceType Type : { EAAPieceType::Stove, EAAPieceType::Kiln, EAAPieceType::Bloomery, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler })
	{
		AddCrates(Type, 1);
	}
}

// ---------------------------------------------------------------------------------------------
// Stores
// ---------------------------------------------------------------------------------------------

FVector UAAEconomySubsystem::FootprintMiddle(const FAAPiece& Piece)
{
	return AABuild::GetFootprintMiddle(Piece);
}

TArray<int32> UAAEconomySubsystem::StoresNear(const FVector& GridMetres, int32 ExceptId) const
{
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	return Build ? AABuild::StoresWithin(Build->GetPieces(), GridMetres, StoreReachMetres, ExceptId) : TArray<int32>();
}

int32 UAAEconomySubsystem::FindStore(const FVector& GridMetres) const
{
	const TArray<int32> Near = StoresNear(GridMetres);
	return Near.Num() > 0 ? Near[0] : 0;
}

int32 UAAEconomySubsystem::GetStationStore() const
{
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	return Build ? StationStoreOf(*Build) : 0;
}

FAAGoods UAAEconomySubsystem::GoodsInside(int32 PieceId) const
{
	// The batch in hand, the fuel, and what is made but not yet put away. This only says what will come
	// back: when the piece goes, the heat bridge puts the sim's own lots, heat and all, into the store the
	// machine is linked to, which is the one PlanRefund names.
	FAAMachineView View;
	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	return Heat && Heat->GetMachineView(PieceId, View) ? View.Inside : FAAGoods();
}

// ---------------------------------------------------------------------------------------------
// Building and removing
// ---------------------------------------------------------------------------------------------

FAAPayment UAAEconomySubsystem::PlanPayment(EAAPieceType Type, const FVector& GridMetres, const TMap<int32, FAAGoods>* Promised) const
{
	FAAPayment Plan;
	Plan.Price = PriceOf(Type);
	if (Plan.Price.IsEmpty())
	{
		Plan.Why = FText::Format(NSLOCTEXT("AboveAmbient", "Pay_NotForSale", "{0}: can't be built"), AABuild::DisplayName(Type));
		return Plan;
	}
	if (GetCrates(Type) > 0)
	{
		Plan.bPossible = true;
		Plan.bFromCrate = true;
		return Plan;
	}
	FindPayer(Plan, GridMetres, Promised);
	return Plan;
}

void FAAPayment::SetBalance(const FAAGoods& Rest)
{
	Price = FAAGoods();
	GivenBack = FAAGoods();
	for (const FAAGoodsLine& Line : Rest.Lines)
	{
		(Line.Quantity > 0.0 ? Price : GivenBack).Add(Line.Item, FMath::Abs(Line.Quantity));
	}
}

FAAPayment UAAEconomySubsystem::PlanPayment(const FAAPiece& Piece, const TMap<int32, FAAGoods>* Promised) const
{
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	const FAAPiece* Old = Build ? Build->FindReplaced(Piece) : nullptr;
	if (Old == nullptr)
	{
		return PlanPayment(Piece.Type, FootprintMiddle(Piece), Promised);
	}
	// Each good once: as what is still to be paid, or as what is left over. The station's own walls give nothing.
	FAAGoods Rest = PriceOf(Piece.Type);
	if (const FAAGoods* Paid = PaidGoods.Find(Old->Id))
	{
		Rest.Add(*Paid, -1.0);
	}
	FAAPayment Plan;
	Plan.ReplacedId = Old->Id;
	Plan.SetBalance(Rest);
	FindPayer(Plan, FootprintMiddle(Piece), Promised);
	return Plan;
}

void UAAEconomySubsystem::FindPayer(FAAPayment& Plan, const FVector& GridMetres, const TMap<int32, FAAGoods>* Promised) const
{
	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	for (const int32 StoreId : Heat ? StoresNear(GridMetres) : TArray<int32>())
	{
		FAAGoods Goods;
		Heat->GetStoreGoods(StoreId, Goods);
		if (const FAAGoods* Gone = Promised ? Promised->Find(StoreId) : nullptr)
		{
			Goods.Add(*Gone, -1.0);
		}
		const FAAGoods Missing = Goods.Lacks(Plan.Price);
		if (Missing.IsEmpty())
		{
			Plan.bPossible = true;
			Plan.StoreId = StoreId;
			Plan.Missing = FAAGoods();
			return;
		}
		if (Plan.StoreId == 0 || Missing.Lines.Num() < Plan.Missing.Lines.Num())
		{
			Plan.StoreId = StoreId;
			Plan.Missing = Missing;
		}
	}
	Plan.Why = Plan.StoreId == 0
		? NSLOCTEXT("AboveAmbient", "Pay_NoStore", "No store within 40 m")
		: FText::Format(NSLOCTEXT("AboveAmbient", "Pay_Missing", "{0} missing"), Plan.Missing.ToText());
}

bool UAAEconomySubsystem::CanAfford(const FAAPiece& Piece, FText* OutWhy) const
{
	const FAAPayment Plan = PlanPayment(Piece);
	if (!Plan.bPossible && OutWhy)
	{
		*OutWhy = Plan.Why;
	}
	return Plan.bPossible;
}

int32 UAAEconomySubsystem::Build(const FAAPiece& Piece, FText* OutWhy)
{
	auto Refuse = [OutWhy](const FText& Why)
	{
		if (OutWhy)
		{
			*OutWhy = Why;
		}
		return 0;
	};
	UAABuildSubsystem* Pieces = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (Pieces == nullptr || Heat == nullptr)
	{
		return 0;
	}

	// Everything that can go wrong is asked first, so that a refusal changes nothing.
	FString Blocked;
	if (!Pieces->CanPlace(Piece, &Blocked))
	{
		return Refuse(FText::FromString(Blocked));
	}
	const FAAPayment Plan = PlanPayment(Piece);
	if (!Plan.bPossible)
	{
		return Refuse(Plan.Why);
	}
	if (Plan.bFromCrate)
	{
		AddCrates(Piece.Type, -1);
	}
	else if (!Heat->TakeGoods(Plan.StoreId, Plan.Price))
	{
		return Refuse(NSLOCTEXT("AboveAmbient", "Pay_NotTaken", "The store does not give it out"));
	}

	const int32 Id = Pieces->PlacePiece(Piece, &Blocked);
	if (Id == 0)
	{
		if (Plan.bFromCrate)
		{
			AddCrates(Piece.Type, 1);
		}
		else
		{
			Heat->PutGoods(Plan.StoreId, Plan.Price);
		}
		return Refuse(FText::FromString(Blocked));
	}
	if (Plan.bFromCrate)
	{
		FromCrates.Add(Id);
	}
	else
	{
		PaidGoods.Add(Id, PriceOf(Piece.Type));
	}
	if (Plan.ReplacedId != 0)
	{
		PaidGoods.Remove(Plan.ReplacedId);
		if (!Plan.GivenBack.IsEmpty() && !Heat->PutGoods(Plan.StoreId, Plan.GivenBack))
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("Economy: store %d did not take back %s"), Plan.StoreId, *Plan.GivenBack.ToText().ToString());
		}
	}
	return Id;
}

FAARefund UAAEconomySubsystem::PlanRefund(int32 PieceId) const
{
	FAARefund Plan;
	const UAABuildSubsystem* Pieces = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	const FAAPiece* Piece = Pieces ? Pieces->FindPiece(PieceId) : nullptr;
	if (Piece == nullptr || Heat == nullptr)
	{
		Plan.Why = NSLOCTEXT("AboveAmbient", "Refund_Nothing", "Nothing there");
		return Plan;
	}
	if (Piece->Type == EAAPieceType::Board || PieceId == GetStationStore())
	{
		Plan.Why = Piece->Type == EAAPieceType::Board
			? NSLOCTEXT("AboveAmbient", "Refund_Board", "The station's board can't be removed")
			: NSLOCTEXT("AboveAmbient", "Refund_StationStore", "The station's store can't be removed");
		return Plan;
	}

	Plan.bToCrate = FromCrates.Contains(PieceId);
	if (const FAAGoods* Paid = PaidGoods.Find(PieceId))
	{
		Plan.Paid = *Paid;
	}
	if (Piece->Type == EAAPieceType::Store)
	{
		Heat->GetStoreGoods(PieceId, Plan.Inside);
	}
	else if (AABuild::IsMachine(Piece->Type))
	{
		Plan.Inside = GoodsInside(PieceId);
	}
	const TArray<int32> Near = StoresNear(FootprintMiddle(*Piece), PieceId);
	Plan.StoreId = Near.Num() > 0 ? Near[0] : 0;

	// A crate can be packed anywhere; goods need a store to go to. That holds for goods inside a machine
	// from a crate too: nothing is ever lost.
	if (Plan.StoreId == 0 && !(Plan.Paid.IsEmpty() && Plan.Inside.IsEmpty()))
	{
		FText Goods = Plan.Inside.IsEmpty() ? Plan.Paid.ToText() : Plan.Inside.ToText();
		if (Goods.IsEmpty())
		{
			Goods = NSLOCTEXT("AboveAmbient", "Refund_Rest", "what is left in it");  // less than one piece
		}
		Plan.Why = FText::Format(Piece->Type == EAAPieceType::Store
			? NSLOCTEXT("AboveAmbient", "Refund_NoOtherStore", "No other store within 40 m for {0}")
			: NSLOCTEXT("AboveAmbient", "Refund_NoStore", "No store within 40 m for {0}"), Goods);
		return Plan;
	}
	Plan.bPossible = true;
	return Plan;
}

bool UAAEconomySubsystem::Remove(int32 PieceId, FText* OutWhy)
{
	const FAARefund Plan = PlanRefund(PieceId);
	if (!Plan.bPossible)
	{
		if (OutWhy)
		{
			*OutWhy = Plan.Why;
		}
		return false;
	}
	// PlanRefund has found the piece, so both subsystems are there.
	UAABuildSubsystem* Pieces = GetWorld()->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>();
	const EAAPieceType Type = Pieces->FindPiece(PieceId)->Type;

	if (Type == EAAPieceType::Store && !Plan.Inside.IsEmpty() && !Heat->MoveAllGoods(PieceId, Plan.StoreId))
	{
		// A store's goods move while both stores still stand.
		if (OutWhy)
		{
			*OutWhy = NSLOCTEXT("AboveAmbient", "Refund_NotMoved", "Its goods can't be moved");
		}
		return false;
	}
	if (!Pieces->RemovePiece(PieceId))
	{
		return false;
	}
	// What was inside a machine is back already: see GoodsInside. This is the price.
	if (!Plan.Paid.IsEmpty() && !Heat->PutGoods(Plan.StoreId, Plan.Paid))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("Economy: store %d did not take back %s"), Plan.StoreId, *Plan.Paid.ToText().ToString());
	}
	if (Plan.bToCrate)
	{
		AddCrates(Type, 1);
	}
	PaidGoods.Remove(PieceId);
	FromCrates.Remove(PieceId);
	return true;
}

// ---------------------------------------------------------------------------------------------
// The sledge
// ---------------------------------------------------------------------------------------------

double UAAEconomySubsystem::GetClock() const
{
	const UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr;
	return Clock ? Clock->GetDay() * 24.0 + Clock->GetHours() : 0.0;
}

void UAAEconomySubsystem::HandleSimStepped(double /*DtSeconds*/)
{
	// Not "is it 07:30 now?" but "how many times has it been 07:30 since I last looked?": the answer is right
	// for any length of step, and after a load, because the time of the last look is saved.
	const double Now = GetClock();
	const double Before = SledgeClock;
	SledgeClock = Now;  // also when the clock was set back
	const double Sledges = SledgesBy(Now) - SledgesBy(Before);
	const int32 StoreId = Sledges >= 1.0 ? GetStationStore() : 0;
	if (StoreId == 0)
	{
		return;
	}
	FAAGoods Goods;
	Goods.Add(SledgeGoods(), Sledges);
	UAAHeatBridgeSubsystem* Heat = GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>();
	if (Heat == nullptr || !Heat->PutGoods(StoreId, Goods))
	{
		UE_LOG(LogAboveAmbient, Warning, TEXT("Economy: the station's store did not take the sledge's goods"));
		return;
	}
	OnSledge.Broadcast(Goods);
}

// ---------------------------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------------------------

TSharedRef<FJsonObject> UAAEconomySubsystem::Save() const
{
	const TSharedRef<FJsonObject> Saved = MakeShared<FJsonObject>();
	Saved->SetBoolField(TEXT("arrived"), bArrived);
	Saved->SetNumberField(TEXT("sledgeClock"), SledgeClock);

	const TSharedRef<FJsonObject> SavedCrates = MakeShared<FJsonObject>();
	for (const TPair<EAAPieceType, int32>& Crate : Crates)
	{
		SavedCrates->SetNumberField(AABuild::TypeId(Crate.Key), Crate.Value);
	}
	Saved->SetObjectField(TEXT("crates"), SavedCrates);

	// In the order of the pieces, and only of pieces that stand: one may have gone without a refund, by a
	// tool of the harness.
	TArray<TSharedPtr<FJsonValue>> SavedFromCrates;
	TArray<TSharedPtr<FJsonValue>> SavedPaid;
	if (const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr)
	{
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			if (FromCrates.Contains(Piece.Id))
			{
				SavedFromCrates.Add(MakeShared<FJsonValueNumber>(Piece.Id));
			}
			if (const FAAGoods* Paid = PaidGoods.Find(Piece.Id))
			{
				const TSharedRef<FJsonObject> Goods = MakeShared<FJsonObject>();
				for (const FAAGoodsLine& Line : Paid->Lines)
				{
					Goods->SetNumberField(Line.Item.ToString(), Line.Quantity);
				}
				const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
				Entry->SetNumberField(TEXT("id"), Piece.Id);
				Entry->SetObjectField(TEXT("goods"), Goods);
				SavedPaid.Add(MakeShared<FJsonValueObject>(Entry));
			}
		}
	}
	Saved->SetArrayField(TEXT("fromCrates"), SavedFromCrates);
	Saved->SetArrayField(TEXT("paid"), SavedPaid);
	return Saved;
}

bool UAAEconomySubsystem::CheckSaved(const FJsonObject& Saved, FString& OutError)
{
	bool bSavedArrived = false;
	double SavedClock = 0.0;
	if (!Saved.TryGetBoolField(TEXT("arrived"), bSavedArrived) || !Saved.TryGetNumberField(TEXT("sledgeClock"), SavedClock) || !FMath::IsFinite(SavedClock))
	{
		OutError = TEXT("it does not say when the last sledge came");
		return false;
	}
	const TSharedPtr<FJsonObject>* SavedCrates = nullptr;
	if (!Saved.TryGetObjectField(TEXT("crates"), SavedCrates) || SavedCrates == nullptr || !SavedCrates->IsValid())
	{
		OutError = TEXT("it has no list of crates");
		return false;
	}
	for (const auto& Crate : (*SavedCrates)->Values)
	{
		const FString Name(Crate.Key);
		EAAPieceType Type;
		double Count = 0.0;
		if (!AABuild::TypeFromId(Name, Type) || !AABuild::IsMachine(Type) || !Crate.Value.IsValid() || !Crate.Value->TryGetNumber(Count)
			|| !(Count >= 0.0 && Count <= MaxCrates) || FMath::FloorToDouble(Count) != Count)
		{
			OutError = FString::Printf(TEXT("its crates of \"%s\" make no sense"), *Name);
			return false;
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	int32 Id = 0;
	if (!Saved.TryGetArrayField(TEXT("fromCrates"), List) || List == nullptr)
	{
		OutError = TEXT("it does not say which pieces came from crates");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *List)
	{
		double Number = 0.0;
		if (!Value.IsValid() || !Value->TryGetNumber(Number) || !ReadPieceId(Number, Id))
		{
			OutError = TEXT("a piece from a crate has no usable number");
			return false;
		}
	}
	if (!Saved.TryGetArrayField(TEXT("paid"), List) || List == nullptr)
	{
		OutError = TEXT("it does not say what was paid");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *List)
	{
		const TSharedPtr<FJsonObject>* Entry = nullptr;
		double Number = 0.0;
		FAAGoods Goods;
		if (!Value.IsValid() || !Value->TryGetObject(Entry) || Entry == nullptr || !Entry->IsValid() || !(*Entry)->TryGetNumberField(TEXT("id"), Number)
			|| !ReadPieceId(Number, Id) || !ReadGoods(**Entry, Goods))
		{
			OutError = TEXT("what was paid for a piece makes no sense");
			return false;
		}
	}
	return true;
}

void UAAEconomySubsystem::Load(const FJsonObject& Saved)
{
	bArrived = Saved.GetBoolField(TEXT("arrived"));
	SledgeClock = Saved.GetNumberField(TEXT("sledgeClock"));
	Crates.Reset();
	for (const auto& Crate : Saved.GetObjectField(TEXT("crates"))->Values)
	{
		EAAPieceType Type;
		if (AABuild::TypeFromId(FString(Crate.Key), Type))
		{
			Crates.Add(Type, static_cast<int32>(Crate.Value->AsNumber()));
		}
	}
	FromCrates.Reset();
	for (const TSharedPtr<FJsonValue>& Value : Saved.GetArrayField(TEXT("fromCrates")))
	{
		FromCrates.Add(static_cast<int32>(Value->AsNumber()));
	}
	PaidGoods.Reset();
	for (const TSharedPtr<FJsonValue>& Value : Saved.GetArrayField(TEXT("paid")))
	{
		const TSharedPtr<FJsonObject> Entry = Value->AsObject();
		FAAGoods Goods;
		ReadGoods(*Entry, Goods);
		PaidGoods.Add(static_cast<int32>(Entry->GetNumberField(TEXT("id"))), Goods);
	}
}
