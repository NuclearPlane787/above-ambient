#include "AASimProcess.h"

#include "AASimArchive.h"
#include "AASimLimits.h"
#include "Serialization/Archive.h"

#include <cmath>

// Process machines, their fires, and stores (spec 003a, stage E; spec 004, A5 and A6). The tables
// they go by (items, building types, recipes) are in AASimProcess.cpp.

namespace AAProcess
{
	/** Seconds. A hearth moves in steps of at most this, however long the step of the world is: a kiln's hearth holds only a minute of its own heat loss. */
	constexpr double LongestHearthStep = 1.0;
	/** Kelvin. A hearth this close to its machine's body gives it nothing. Without this a cold hearth would wake its chunk for ever. It keeps what it holds, so nothing is lost. */
	constexpr double ShellAtRest = 0.01;

	/** How far off an amount still counts as that amount. */
	double Slack(double Amount)
	{
		return FAAProcessSystem::QuantityTolerance * FMath::Min(Amount, 1.0);
	}

	/** How much leaves when Wanted is asked for and Held is there: whole pieces of a part, anything of bulk. A rest too small to see goes along. */
	double Leaving(const FAAItem& Item, double Held, double Wanted)
	{
		double Amount = FMath::Min(Held, Wanted);
		if (Item.Kind == EAAItemKind::Part)
		{
			Amount = FMath::FloorToDouble(Amount + FAAProcessSystem::QuantityTolerance);
		}
		if (!(Amount > 0.0))
		{
			return 0.0;
		}
		return Held - Amount < Slack(Amount) ? Held : Amount;
	}

	/** One buffer: an item, and the most of it that one batch takes (or makes). */
	struct FSlot
	{
		int32 Item = -1;
		double Amount = 0.0;
	};
	using FSlots = TArray<FSlot, TInlineAllocator<16>>;

	FSlot* FindSlot(FSlots& Slots, int32 Item)
	{
		return Slots.FindByPredicate([Item](const FSlot& Slot) { return Slot.Item == Item; });
	}

	/** The buffers a list of recipes needs, for what they take or for what they make: each item once, in the order it first comes up. */
	FSlots SlotsOf(const FAARecipeTable& Recipes, TConstArrayView<int32> List, bool bInputs)
	{
		FSlots Slots;
		for (const int32 Recipe : List)
		{
			FSlots One;
			const auto Add = [&One](int32 Item, double Amount)
			{
				if (FSlot* Slot = FindSlot(One, Item))
				{
					Slot->Amount += Amount;
				}
				else
				{
					One.Add(FSlot{ Item, Amount });
				}
			};
			if (bInputs)
			{
				for (const FAARecipeInput& Input : Recipes[Recipe].Inputs)
				{
					Add(Input.Item, Input.Amount);
				}
			}
			else
			{
				for (const FAARecipeOutput& Output : Recipes[Recipe].Outputs)
				{
					Add(Output.Item, Output.Amount);
				}
			}
			for (const FSlot& New : One)
			{
				if (FSlot* Slot = FindSlot(Slots, New.Item))
				{
					Slot->Amount = FMath::Max(Slot->Amount, New.Amount);
				}
				else
				{
					Slots.Add(New);
				}
			}
		}
		return Slots;
	}

	TArray<FAALot> EmptyLots(const FSlots& Slots)
	{
		TArray<FAALot> Lots;
		Lots.SetNum(Slots.Num());
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			Lots[Index].Item = Slots[Index].Item;
		}
		return Lots;
	}

	int32 FindLot(const TArray<FAALot>& Lots, int32 Item)
	{
		return Lots.IndexOfByPredicate([Item](const FAALot& Lot) { return Lot.Item == Item; });
	}

	/** Where in a store's sorted list an item is, or would go. */
	int32 StoreIndexOf(const TArray<FAALot>& Lots, int32 Item)
	{
		int32 Index = 0;
		while (Index < Lots.Num() && Lots[Index].Item < Item)
		{
			++Index;
		}
		return Index;
	}

	/** Pours one lot into another of the same item. What was poured is taken out of From. False if the two do not go together (nothing happens). */
	bool Pour(FAALot& From, FAALot& Into)
	{
		const int32 Item = From.Item;
		if (!AALots::TryMerge(Into, From, Into))
		{
			return false;
		}
		Into.Item = Item;
		From = FAALot();
		From.Item = Item;
		return true;
	}

	/** The middle of a recipe's window, which is what a hearth aims at. */
	double AimOf(const FAARecipe& Recipe)
	{
		return 0.5 * (Recipe.TMin + Recipe.TMax);
	}

	bool IsAmount(double Value)
	{
		return FMath::IsFinite(Value) && Value >= 0.0;
	}

	void Hash(uint64& Value, const void* Data, int64 NumBytes)
	{
		const uint8* Bytes = static_cast<const uint8*>(Data);
		for (int64 Index = 0; Index < NumBytes; ++Index)
		{
			Value ^= Bytes[Index];
			Value *= 1099511628211ull;
		}
	}

	template <typename Type>
	void HashValue(uint64& Value, const Type& Data)
	{
		static_assert(std::is_arithmetic_v<Type>);
		Hash(Value, &Data, sizeof(Type));
	}

	void HashLots(uint64& Value, const TArray<FAALot>& Lots)
	{
		HashValue(Value, Lots.Num());
		for (const FAALot& Lot : Lots)
		{
			AALots::AppendHash(Lot, Value);
		}
	}

	/** Bytes one lot takes in a save, at least: quantity, item, energy, and a composition of no parts. */
	constexpr int32 LotBytes = 24;

	/** Saves or loads a list of lots. False on a load that cannot be right. */
	bool SerializeLots(FArchive& Ar, TArray<FAALot>& Lots, int32 MostLots, const FAAItemTable& Items, int32 NumComponents)
	{
		int32 Count = Lots.Num();
		Ar << Count;
		if (Ar.IsLoading())
		{
			if (Ar.IsError() || Count < 0 || Count > MostLots || !AASim::CountFitsInArchive(Ar, Count, LotBytes))
			{
				return false;
			}
			Lots.SetNum(Count);
		}
		for (FAALot& Lot : Lots)
		{
			AALots::Serialize(Ar, Lot);
			if (Ar.IsLoading() && (Ar.IsError() || !AALots::IsValid(Lot, NumComponents) || Lot.Item < 0 || Lot.Item >= Items.Num() || !(Items.TemperatureOf(Lot) <= AALimits::MaxLoadedTemperature)))
			{
				return false;
			}
		}
		return true;
	}

	/**
	 * Whether a lot from outside is one this system may hold: valid, of an item it knows, and no hotter
	 * than anything in the sim may be. Without that last rule two lots with an absurd heat would add up
	 * to infinity.
	 */
	bool IsUsable(const FAAItemTable& Items, const FAALot& Lot, int32 NumComponents)
	{
		return Lot.Item >= 0 && Lot.Item < Items.Num() && Lot.Quantity > 0.0 && AALots::IsValid(Lot, NumComponents) && Items.TemperatureOf(Lot) <= AALimits::MaxTemperature;
	}

	/** Saves or loads a list of numbers of a given length. */
	bool SerializeAmounts(FArchive& Ar, TArray<double>& Values, int32 Count)
	{
		if (Ar.IsLoading())
		{
			if (Ar.IsError() || !AASim::CountFitsInArchive(Ar, Count, sizeof(double)))
			{
				return false;
			}
			Values.SetNumZeroed(Count);
		}
		check(Values.Num() == Count);
		for (double& Value : Values)
		{
			Ar << Value;
			if (Ar.IsLoading() && (Ar.IsError() || !IsAmount(Value)))
			{
				return false;
			}
		}
		return true;
	}
}

// ---------------------------------------------------------------------------------------------
// Tables
// ---------------------------------------------------------------------------------------------

bool FAAProcessSystem::Init(const FAAComponentTable& Components, const FAAItemTable& InItems, const FAABuildingTable& InBuildings, const FAARecipeTable& InRecipes)
{
	Reset();
	if (Components.Num() < 1 || Components.Num() > AALimits::MaxComponents)
	{
		return false;
	}
	// The tables are checked against each other again here: they may have been built by hand.
	for (int32 Index = 0; Index < InItems.Num(); ++Index)
	{
		if (!InItems[Index].Composition.IsValid(Components.Num()))
		{
			return false;
		}
	}
	FAARecipeTable Checked;
	Checked.TimeScale = InRecipes.TimeScale;
	Checked.VentSpecificHeat = InRecipes.VentSpecificHeat;
	for (int32 Index = 0; Index < InRecipes.Num(); ++Index)
	{
		if (Checked.Add(InRecipes[Index], Components.Num(), InItems.Num(), InBuildings.Num()) != Index)
		{
			return false;
		}
	}
	NumComponents = Components.Num();
	Items = InItems;
	Buildings = InBuildings;
	Recipes = MoveTemp(Checked);
	if (!SetUpTables())
	{
		Reset();
		return false;
	}
	VentedByComponent.SetNumZeroed(NumComponents);
	SmokeByComponent.SetNumZeroed(NumComponents);
	BatchesByRecipe.SetNumZeroed(Recipes.Num());
	return true;
}

bool FAAProcessSystem::SetUpTables()
{
	FuelsOf.Reset();
	FuelsOf.SetNum(Buildings.Num());
	for (int32 Building = 0; Building < Buildings.Num(); ++Building)
	{
		for (const FString& Name : Buildings[Building].Fire.Fuels)
		{
			// Only loose goods: a fire takes a little at a time, and there is no such thing as a piece half burnt.
			const int32 Item = Items.Find(*Name);
			if (Item < 0 || !(Items[Item].FuelHeat > 0.0) || Items[Item].Kind != EAAItemKind::Bulk)
			{
				return false;
			}
			FuelsOf[Building].Add(Item);
		}
	}
	for (int32 Recipe = 0; Recipe < Recipes.Num(); ++Recipe)
	{
		if (!FAARecipeTable::FitsBuilding(Recipes[Recipe], Buildings[Recipes[Recipe].Building]))
		{
			return false;
		}
	}
	return true;
}

void FAAProcessSystem::Reset()
{
	NumComponents = 0;
	Items = FAAItemTable();
	Buildings = FAABuildingTable();
	Recipes = FAARecipeTable();
	FuelsOf.Reset();
	Machines.Reset();
	Stores.Reset();
	FirstFreeMachine = 0;
	FirstFreeStore = 0;
	TotalMassIn = 0.0;
	TotalMassOut = 0.0;
	TotalMassVented = 0.0;
	TotalMassBurnt = 0.0;
	TotalEnergyVented = 0.0;
	TotalFuelJoules = 0.0;
	TotalFlueJoules = 0.0;
	TotalShellJoules = 0.0;
	TotalRecipeJoules = 0.0;
	TotalHearthBatchJoules = 0.0;
	TotalHearthJoulesAdded = 0.0;
	VentedByComponent.Reset();
	SmokeByComponent.Reset();
	BatchesByRecipe.Reset();
}

TConstArrayView<int32> FAAProcessSystem::GetFuels(int32 Building) const
{
	return FuelsOf.IsValidIndex(Building) ? TConstArrayView<int32>(FuelsOf[Building]) : TConstArrayView<int32>();
}

// ---------------------------------------------------------------------------------------------
// Machines: adding, removing, telling them what to do
// ---------------------------------------------------------------------------------------------

namespace AAProcess
{
	/** Takes a machine out of the heat world: its index is free there and its cells are air again. */
	void RemoveHeatMachine(FAAHeatWorld& Heat, int32 Machine)
	{
		if (!Heat.RemoveMachine(Machine))
		{
			Heat.SetMachineEnabled(Machine, false);  // what can't be removed must at least stand still
		}
	}
}

int32 FAAProcessSystem::AddMachine(FAAHeatWorld& Heat, int32 Building, const FAACellBox& Box, int32 BodyMaterial)
{
	if (!IsInitialized() || Building < 0 || Building >= Buildings.Num())
	{
		return -1;
	}
	while (FirstFreeMachine < Machines.Num() && Machines[FirstFreeMachine].bAlive)
	{
		++FirstFreeMachine;
	}
	const int32 Index = FirstFreeMachine;
	if (Index >= AALimits::MaxProcessMachines)
	{
		return -1;
	}
	const FAABuildingType& Type = Buildings[Building];
	if (BodyMaterial < 0 && Heat.HasRooms() && Type.HeatMassKg > 0.0)
	{
		BodyMaterial = Heat.GetBodyMaterial(Type.HeatMassKg, Box.NumCells());
	}
	const int32 HeatMachine = Heat.AddMachine(Box, 0.0f, Type.Thresholds, BodyMaterial);
	if (HeatMachine < 0)
	{
		return -1;
	}
	if (Index == Machines.Num())
	{
		Machines.AddDefaulted();
	}
	FAAProcessMachine& Machine = Machines[Index];
	Machine = FAAProcessMachine();
	Machine.bAlive = true;
	Machine.Building = Building;
	Machine.HeatMachine = HeatMachine;
	const TArray<int32>& Fuels = FuelsOf[Building];
	Machine.BurntKg.SetNumZeroed(Fuels.Num());
	Machine.Firebox.SetNum(Fuels.Num());
	for (int32 Fuel = 0; Fuel < Fuels.Num(); ++Fuel)
	{
		Machine.Firebox[Fuel].Item = Fuels[Fuel];
	}
	if (Type.Fire.HasHearth())
	{
		Machine.HearthJoules = Type.Fire.HearthHeatCapacity * FMath::Max(Heat.GetMeanTemperature(Box), 0.0);
		Machine.HearthStartJoules = Machine.HearthJoules;
		TotalHearthJoulesAdded += Machine.HearthJoules;
	}
	else if (Type.Fire.Exists())
	{
		Machine.State = EAAProcessState::NoFuel;  // a stove needs no recipe, only something to burn
		Machine.WaitsFor = Fuels[0];
	}
	return Index;
}

bool FAAProcessSystem::RemoveMachine(FAAHeatWorld& Heat, int32 MachineIndex, TArray<FAALot>& OutGoods)
{
	if (!IsMachine(MachineIndex))
	{
		return false;
	}
	FAAProcessMachine& Machine = Machines[MachineIndex];
	for (TArray<FAALot>* Lots : { &Machine.Batch, &Machine.Inputs, &Machine.Outputs, &Machine.Firebox })
	{
		for (FAALot& Lot : *Lots)
		{
			if (Lot.Quantity > 0.0)
			{
				OutGoods.Add(MoveTemp(Lot));
			}
		}
	}
	TotalHearthJoulesAdded -= Machine.HearthJoules;
	if (Machine.HeatMachine < Heat.NumMachines())
	{
		AAProcess::RemoveHeatMachine(Heat, Machine.HeatMachine);
	}
	Machine = FAAProcessMachine();
	FirstFreeMachine = FMath::Min(FirstFreeMachine, MachineIndex);
	return true;
}

bool FAAProcessSystem::SetRecipes(int32 MachineIndex, TConstArrayView<int32> InRecipes, TArray<FAALot>* OutGoods)
{
	if (!IsMachine(MachineIndex) || InRecipes.Num() > AALimits::MaxMachineRecipes)
	{
		return false;
	}
	FAAProcessMachine& Machine = Machines[MachineIndex];
	TArray<int32> List;
	for (const int32 Recipe : InRecipes)
	{
		if (Recipe < 0 || Recipe >= Recipes.Num() || Recipes[Recipe].Building != Machine.Building || List.Contains(Recipe))
		{
			return false;
		}
		List.Add(Recipe);
	}

	// What may have to leave: the batch in hand, if nobody wants it any more, and what waits in the input buffers.
	TArray<FAALot> Goods;
	if (Machine.Batch.Num() > 0 && !List.Contains(Machine.Recipe))
	{
		Goods = MoveTemp(Machine.Batch);
		Machine.Batch.Reset();
		Machine.Progress = 0.0;
	}
	Goods.Append(MoveTemp(Machine.Inputs));
	TArray<FAALot> Made = MoveTemp(Machine.Outputs);
	Machine.Recipes = MoveTemp(List);
	Machine.Inputs = AAProcess::EmptyLots(AAProcess::SlotsOf(Recipes, Machine.Recipes, true));
	Machine.Outputs = AAProcess::EmptyLots(AAProcess::SlotsOf(Recipes, Machine.Recipes, false));
	for (FAALot& Lot : Made)
	{
		Keep(Machine, Lot);
	}
	for (FAALot& Lot : Goods)
	{
		GiveBack(Machine, Lot, OutGoods);
	}
	HandOut(Machine);

	if (!Buildings[Machine.Building].Fire.Exists() || Buildings[Machine.Building].Fire.HasHearth())
	{
		if (Machine.Recipes.Num() == 0)
		{
			Machine.Recipe = -1;
			Machine.State = EAAProcessState::NoRecipe;
			Machine.WaitsFor = -1;
		}
		else if (Machine.Batch.Num() == 0)
		{
			// Until the next step says more: what it goes for now.
			const int32 Next = ChooseRecipe(Machine);
			Machine.Recipe = Next >= 0 ? Next : Machine.Recipes[0];
			Machine.State = EAAProcessState::WaitingForInput;
			Machine.WaitsFor = MissingInput(Machine, Recipes[Machine.Recipe]);
		}
	}
	return true;
}

bool FAAProcessSystem::SetMachineOn(FAAHeatWorld& Heat, int32 MachineIndex, bool bOn)
{
	if (!IsMachine(MachineIndex) || Machines[MachineIndex].HeatMachine >= Heat.NumMachines())
	{
		return false;
	}
	Heat.SetMachineEnabled(Machines[MachineIndex].HeatMachine, bOn);
	return true;
}

bool FAAProcessSystem::IsMachineOn(const FAAHeatWorld& Heat, int32 MachineIndex) const
{
	return IsMachine(MachineIndex) && Machines[MachineIndex].HeatMachine < Heat.NumMachines() && Heat.GetMachine(Machines[MachineIndex].HeatMachine).bEnabled;
}

bool FAAProcessSystem::LinkStore(int32 MachineIndex, int32 StoreIndex)
{
	if (!IsMachine(MachineIndex) || (StoreIndex != -1 && !IsStore(StoreIndex)))
	{
		return false;
	}
	FAAProcessMachine& Machine = Machines[MachineIndex];
	Machine.Store = StoreIndex;
	if (StoreIndex >= 0)
	{
		// From now on it draws what it needs when it needs it, fuel too.
		for (TArray<FAALot>* Lots : { &Machine.Inputs, &Machine.Firebox })
		{
			for (FAALot& Lot : *Lots)
			{
				Put(StoreIndex, Lot);
			}
		}
		HandOut(Machine);
	}
	return true;
}

bool FAAProcessSystem::SetHearthKelvin(int32 MachineIndex, double Kelvin)
{
	if (!IsMachine(MachineIndex) || !AALimits::InRange(Kelvin, 0.0, AALimits::MaxTemperature) || !Buildings[Machines[MachineIndex].Building].Fire.HasHearth())
	{
		return false;
	}
	FAAProcessMachine& Machine = Machines[MachineIndex];
	const double Joules = Buildings[Machine.Building].Fire.HearthHeatCapacity * Kelvin;
	const double Change = Joules - Machine.HearthJoules;
	Machine.HearthJoules = Joules;
	Machine.HearthStartJoules += Change;
	TotalHearthJoulesAdded += Change;
	return true;
}

// ---------------------------------------------------------------------------------------------
// Machines: what the game reads
// ---------------------------------------------------------------------------------------------

int32 FAAProcessSystem::FindMissingInput(int32 MachineIndex, int32 Recipe) const
{
	return IsMachine(MachineIndex) && Recipe >= 0 && Recipe < Recipes.Num() ? MissingInput(Machines[MachineIndex], Recipes[Recipe]) : -1;
}

double FAAProcessSystem::GetHearthKelvin(int32 MachineIndex) const
{
	if (!IsMachine(MachineIndex))
	{
		return 0.0;
	}
	const FAAFire& Fire = Buildings[Machines[MachineIndex].Building].Fire;
	return Fire.HasHearth() ? Machines[MachineIndex].HearthJoules / Fire.HearthHeatCapacity : 0.0;
}

double FAAProcessSystem::GetFuel(int32 MachineIndex, int32 Item) const
{
	if (IsMachine(MachineIndex))
	{
		const TArray<FAALot>& Firebox = Machines[MachineIndex].Firebox;
		const int32 Index = AAProcess::FindLot(Firebox, Item);
		return Index >= 0 ? Firebox[Index].Quantity : 0.0;
	}
	return 0.0;
}

double FAAProcessSystem::GetBurntKg(int32 MachineIndex, int32 Item) const
{
	if (IsMachine(MachineIndex))
	{
		const int32 Index = FuelsOf[Machines[MachineIndex].Building].Find(Item);
		return Index >= 0 ? Machines[MachineIndex].BurntKg[Index] : 0.0;
	}
	return 0.0;
}

int64 FAAProcessSystem::GetMachineBatches(int32 MachineIndex, int32 Recipe) const
{
	if (IsMachine(MachineIndex))
	{
		for (const FAARecipeCount& Count : Machines[MachineIndex].BatchesOf)
		{
			if (Count.Recipe == Recipe)
			{
				return Count.Batches;
			}
		}
	}
	return 0;
}

// ---------------------------------------------------------------------------------------------
// Stores
// ---------------------------------------------------------------------------------------------

int32 FAAProcessSystem::AddStore()
{
	if (!IsInitialized())
	{
		return -1;
	}
	while (FirstFreeStore < Stores.Num() && Stores[FirstFreeStore].bAlive)
	{
		++FirstFreeStore;
	}
	const int32 Index = FirstFreeStore;
	if (Index >= AALimits::MaxStores)
	{
		return -1;
	}
	if (Index == Stores.Num())
	{
		Stores.AddDefaulted();
	}
	Stores[Index].bAlive = true;
	return Index;
}

bool FAAProcessSystem::RemoveStore(int32 StoreIndex, TArray<FAALot>& OutGoods)
{
	if (!IsStore(StoreIndex))
	{
		return false;
	}
	OutGoods.Append(MoveTemp(Stores[StoreIndex].Lots));
	Stores[StoreIndex] = FAAStore();
	FirstFreeStore = FMath::Min(FirstFreeStore, StoreIndex);
	for (FAAProcessMachine& Machine : Machines)
	{
		if (Machine.Store == StoreIndex)
		{
			Machine.Store = -1;
		}
	}
	return true;
}

double FAAProcessSystem::Put(int32 StoreIndex, FAALot& Lot)
{
	if (!IsStore(StoreIndex) || !AAProcess::IsUsable(Items, Lot, NumComponents))
	{
		return 0.0;
	}
	TArray<FAALot>& Lots = Stores[StoreIndex].Lots;
	const int32 Index = AAProcess::StoreIndexOf(Lots, Lot.Item);
	if (Index == Lots.Num() || Lots[Index].Item != Lot.Item)
	{
		const double Quantity = Lot.Quantity;
		FAALot Emptied;
		Emptied.Item = Lot.Item;
		Lots.Insert(MoveTemp(Lot), Index);
		Lot = MoveTemp(Emptied);
		return Quantity;
	}
	// A lot holds at most a trillion; what does not fit stays with the caller.
	FAALot Rest = Lot;
	FAALot Part = AALots::Split(Rest, FMath::Clamp(AALimits::MaxLotQuantity - Lots[Index].Quantity, 0.0, Lot.Quantity));
	const double Quantity = Part.Quantity;
	if (!(Quantity > 0.0) || !AAProcess::Pour(Part, Lots[Index]))
	{
		return 0.0;
	}
	Lot = MoveTemp(Rest);
	return Quantity;
}

FAALot FAAProcessSystem::Take(int32 StoreIndex, int32 Item, double Quantity)
{
	if (!IsStore(StoreIndex) || !(Quantity > 0.0) || !FMath::IsFinite(Quantity))
	{
		return FAALot();
	}
	TArray<FAALot>& Lots = Stores[StoreIndex].Lots;
	const int32 Index = AAProcess::StoreIndexOf(Lots, Item);
	if (Index == Lots.Num() || Lots[Index].Item != Item)
	{
		return FAALot();
	}
	if (Lots[Index].Quantity - Quantity < AAProcess::Slack(Quantity))
	{
		FAALot All = MoveTemp(Lots[Index]);
		Lots.RemoveAt(Index);
		return All;
	}
	return AALots::Split(Lots[Index], Quantity);
}

double FAAProcessSystem::Count(int32 StoreIndex, int32 Item) const
{
	if (!IsStore(StoreIndex))
	{
		return 0.0;
	}
	const TArray<FAALot>& Lots = Stores[StoreIndex].Lots;
	const int32 Index = AAProcess::StoreIndexOf(Lots, Item);
	return Index < Lots.Num() && Lots[Index].Item == Item ? Lots[Index].Quantity : 0.0;
}

bool FAAProcessSystem::Has(int32 StoreIndex, int32 Item, double Quantity) const
{
	return IsStore(StoreIndex) && Quantity >= 0.0 && Count(StoreIndex, Item) >= Quantity - AAProcess::Slack(Quantity);
}

// ---------------------------------------------------------------------------------------------
// Goods in machines
// ---------------------------------------------------------------------------------------------

double FAAProcessSystem::InputCapacity(const FAAProcessMachine& Machine, int32 Item) const
{
	AAProcess::FSlots Slots = AAProcess::SlotsOf(Recipes, Machine.Recipes, true);
	const AAProcess::FSlot* Slot = AAProcess::FindSlot(Slots, Item);
	return Slot != nullptr ? Buildings[Machine.Building].BufferBatches * Slot->Amount : 0.0;
}

double FAAProcessSystem::FireboxRoom(const FAAProcessMachine& Machine, int32 Fuel, double Seconds) const
{
	double Room = Buildings[Machine.Building].Fire.MostWatts * Seconds;
	for (const FAALot& Lot : Machine.Firebox)
	{
		Room -= Lot.Quantity * Items[Lot.Item].FuelHeat;
	}
	return FMath::Max(Room, 0.0) / Items[FuelsOf[Machine.Building][Fuel]].FuelHeat;
}

double FAAProcessSystem::GetInputRoom(int32 MachineIndex, int32 Item) const
{
	if (!IsMachine(MachineIndex) || Machines[MachineIndex].Store >= 0 || Item < 0 || Item >= Items.Num())
	{
		return 0.0;
	}
	const FAAProcessMachine& Machine = Machines[MachineIndex];
	const int32 Fuel = AAProcess::FindLot(Machine.Firebox, Item);
	const int32 Input = AAProcess::FindLot(Machine.Inputs, Item);
	return (Fuel >= 0 ? FireboxRoom(Machine, Fuel, HandFuelSeconds) : 0.0) +
		(Input >= 0 ? FMath::Max(InputCapacity(Machine, Item) - Machine.Inputs[Input].Quantity, 0.0) : 0.0);
}

double FAAProcessSystem::OfferInput(int32 MachineIndex, FAALot& Lot)
{
	if (!IsMachine(MachineIndex) || Machines[MachineIndex].Store >= 0 || !AAProcess::IsUsable(Items, Lot, NumComponents))
	{
		return 0.0;
	}
	FAAProcessMachine& Machine = Machines[MachineIndex];
	double Taken = 0.0;
	const auto Fill = [&Lot, &Taken](FAALot& Buffer, double Room)
	{
		const double Quantity = FMath::Min(Room, Lot.Quantity);
		if (Quantity > 0.0)
		{
			FAALot Rest = Lot;
			FAALot Part = AALots::Split(Rest, Quantity);  // its share of the heat comes with it
			if (AAProcess::Pour(Part, Buffer))
			{
				Lot = MoveTemp(Rest);
				Taken += Quantity;
			}
		}
	};
	// The fire first: a cold hearth with full buffers would never start.
	const int32 Fuel = AAProcess::FindLot(Machine.Firebox, Lot.Item);
	const int32 Input = AAProcess::FindLot(Machine.Inputs, Lot.Item);
	if (Fuel >= 0)
	{
		Fill(Machine.Firebox[Fuel], FireboxRoom(Machine, Fuel, HandFuelSeconds));
	}
	if (Input >= 0)
	{
		Fill(Machine.Inputs[Input], InputCapacity(Machine, Lot.Item) - Machine.Inputs[Input].Quantity);
	}
	return Taken;
}

FAALot FAAProcessSystem::TakeOutput(int32 MachineIndex, int32 OutputIndex, double Quantity)
{
	if (!IsMachine(MachineIndex) || !Machines[MachineIndex].Outputs.IsValidIndex(OutputIndex))
	{
		return FAALot();
	}
	FAALot& Buffer = Machines[MachineIndex].Outputs[OutputIndex];
	FAALot Taken;
	if (Quantity > 0.0 && FMath::IsFinite(Quantity))
	{
		Taken = AALots::Split(Buffer, AAProcess::Leaving(Items[Buffer.Item], Buffer.Quantity, Quantity));
	}
	Taken.Item = Buffer.Item;
	return Taken;
}

double FAAProcessSystem::Available(const FAAProcessMachine& Machine, int32 Item) const
{
	if (Machine.Store >= 0)
	{
		return Count(Machine.Store, Item);
	}
	const int32 Index = AAProcess::FindLot(Machine.Inputs, Item);
	return Index >= 0 ? Machine.Inputs[Index].Quantity : 0.0;
}

int32 FAAProcessSystem::MissingInput(const FAAProcessMachine& Machine, const FAARecipe& Recipe) const
{
	for (const FAARecipeInput& Input : Recipe.Inputs)
	{
		if (!(Available(Machine, Input.Item) >= Input.Amount - AAProcess::Slack(Input.Amount)))
		{
			return Input.Item;
		}
	}
	return -1;
}

int32 FAAProcessSystem::ChooseRecipe(const FAAProcessMachine& Machine) const
{
	for (const int32 Recipe : Machine.Recipes)
	{
		if (MissingInput(Machine, Recipes[Recipe]) < 0)
		{
			return Recipe;
		}
	}
	return -1;
}

void FAAProcessSystem::StartBatch(FAAProcessMachine& Machine)
{
	Machine.Batch.Reset();
	Machine.Progress = 0.0;
	for (const FAARecipeInput& Input : Recipes[Machine.Recipe].Inputs)
	{
		if (Machine.Store >= 0)
		{
			Machine.Batch.Add(Take(Machine.Store, Input.Item, Input.Amount));
		}
		else
		{
			FAALot& Buffer = Machine.Inputs[AAProcess::FindLot(Machine.Inputs, Input.Item)];
			const bool bAll = Buffer.Quantity - Input.Amount < AAProcess::Slack(Input.Amount);
			Machine.Batch.Add(AALots::Split(Buffer, bAll ? Buffer.Quantity : Input.Amount));
		}
	}
}

void FAAProcessSystem::Keep(FAAProcessMachine& Machine, FAALot& Lot)
{
	if (!(Lot.Quantity > 0.0))
	{
		return;
	}
	const int32 Index = AAProcess::FindLot(Machine.Outputs, Lot.Item);
	if (Index < 0 || !AAProcess::Pour(Lot, Machine.Outputs[Index]))
	{
		Machine.Outputs.Add(MoveTemp(Lot));
	}
}

void FAAProcessSystem::GiveBack(FAAProcessMachine& Machine, FAALot& Lot, TArray<FAALot>* OutGoods)
{
	if (!(Lot.Quantity > 0.0))
	{
		return;
	}
	if (Machine.Store >= 0)
	{
		Put(Machine.Store, Lot);
	}
	else
	{
		const int32 Index = AAProcess::FindLot(Machine.Inputs, Lot.Item);
		if (Index >= 0)
		{
			FAALot Part = AALots::Split(Lot, FMath::Max(InputCapacity(Machine, Lot.Item) - Machine.Inputs[Index].Quantity, 0.0));
			if (!AAProcess::Pour(Part, Machine.Inputs[Index]))
			{
				AAProcess::Pour(Part, Lot);
			}
		}
	}
	if (Lot.Quantity > 0.0)
	{
		if (OutGoods != nullptr)
		{
			OutGoods->Add(MoveTemp(Lot));
		}
		else
		{
			Keep(Machine, Lot);
		}
	}
}

void FAAProcessSystem::HandOut(FAAProcessMachine& Machine)
{
	if (Machine.Store < 0)
	{
		return;
	}
	for (FAALot& Held : Machine.Outputs)
	{
		FAALot Whole = AALots::Split(Held, AAProcess::Leaving(Items[Held.Item], Held.Quantity, Held.Quantity));
		if (Whole.Quantity > 0.0)
		{
			Put(Machine.Store, Whole);
			if (Whole.Quantity > 0.0)
			{
				AAProcess::Pour(Whole, Held);  // a store that is full to the trillion
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Stepping
// ---------------------------------------------------------------------------------------------

/** What one step of one machine moved, joules. */
struct FAAProcessSystem::FJoules
{
	double Fuel = 0.0;    // burnt
	double Flue = 0.0;    // up the flue
	double Body = 0.0;    // into the machine's cells, but for what the goods brought
	double Recipe = 0.0;  // given by the recipe (negative: taken)
	double Goods = 0.0;   // brought by the goods, less what the products and the gas carried off
	int32 Worked = -1;    // the recipe that gave the last of it
};

bool FAAProcessSystem::FinishBatch(FAAProcessMachine& Machine, double BodyKelvin, FJoules& Joules)
{
	const FAARecipe& R = Recipes[Machine.Recipe];
	FAABatchResult Result;
	if (!FAARecipeTable::RunBatch(R, Items, Machine.Batch, Result))
	{
		return false;
	}
	double EnergyIn = 0.0;
	for (const FAALot& Lot : Machine.Batch)
	{
		EnergyIn += Lot.Energy;
	}
	// Products and vented gas leave the batch at the temperature of the machine's body.
	double EnergyOut = 0.0;
	for (FAALot& Lot : Result.Outputs)
	{
		Items.SetTemperature(Lot, BodyKelvin);
		EnergyOut += Lot.Energy;
	}
	const double VentEnergy = Result.MassVented * Recipes.VentSpecificHeat * FMath::Max(BodyKelvin, 0.0);

	// Room for every output, or nothing happens. A batch bigger than the whole buffer is let into an
	// empty one. With a store there is always room: whole pieces go on to it at once.
	TArray<FAALot> After = Machine.Outputs;
	for (FAALot& Lot : Result.Outputs)
	{
		const int32 Index = AAProcess::FindLot(After, Lot.Item);
		if (Lot.Quantity > 0.0 && !AAProcess::Pour(Lot, After[Index]))
		{
			return false;
		}
	}
	if (Machine.Store < 0)
	{
		for (const AAProcess::FSlot& Slot : AAProcess::SlotsOf(Recipes, Machine.Recipes, false))
		{
			const int32 Index = AAProcess::FindLot(After, Slot.Item);
			const double Before = Machine.Outputs[Index].Quantity;
			if (Before > 0.0 && After[Index].Quantity > Before && After[Index].Quantity > Buildings[Machine.Building].BufferBatches * Slot.Amount * (1.0 + 1.0e-12))
			{
				return false;
			}
		}
	}
	Machine.Outputs = MoveTemp(After);
	for (const FAACompositionPart& Part : Result.Vented)
	{
		VentedByComponent[Part.Component] += Part.Fraction;
	}
	Machine.MassIn += Result.MassIn;
	Machine.MassOut += Result.MassOut;
	Machine.MassVented += Result.MassVented;
	TotalMassIn += Result.MassIn;
	TotalMassOut += Result.MassOut;
	TotalMassVented += Result.MassVented;
	Machine.EnergyVented += VentEnergy;
	TotalEnergyVented += VentEnergy;
	// Hot charging: what the goods brought, less what the products and the vent carry off.
	Joules.Goods += EnergyIn - EnergyOut - VentEnergy;

	++Machine.Batches;
	++BatchesByRecipe[Machine.Recipe];
	FAARecipeCount* Count = Machine.BatchesOf.FindByPredicate([&Machine](const FAARecipeCount& Entry) { return Entry.Recipe == Machine.Recipe; });
	if (Count == nullptr)
	{
		Count = &Machine.BatchesOf.Add_GetRef(FAARecipeCount{ Machine.Recipe, 0 });
	}
	++Count->Batches;
	Machine.Batch.Reset();
	Machine.Progress = 0.0;
	HandOut(Machine);
	return true;
}

void FAAProcessSystem::Work(FAAProcessMachine& Machine, double Seconds, double Kelvin, double BodyKelvin, FJoules& Joules)
{
	double Left = Seconds * Machine.Speed;  // seconds at full speed
	for (int32 Guard = 0; Guard < AALimits::MaxBatchesPerStep; ++Guard)
	{
		if (Machine.Batch.Num() == 0)
		{
			const int32 Next = ChooseRecipe(Machine);
			if (Next < 0)
			{
				Machine.Recipe = Machine.Recipes[0];
				Machine.State = EAAProcessState::WaitingForInput;
				Machine.WaitsFor = MissingInput(Machine, Recipes[Machine.Recipe]);
				return;
			}
			Machine.Recipe = Next;
		}
		const FAARecipe& R = Recipes[Machine.Recipe];
		if (Machine.Progress >= 1.0)
		{
			// Done in an earlier step, but there was no room for it.
			if (!FinishBatch(Machine, BodyKelvin, Joules))
			{
				Machine.State = EAAProcessState::OutputFull;
				return;
			}
			continue;
		}
		if (!(Kelvin >= R.TMin && Kelvin <= R.TMax))
		{
			Machine.State = EAAProcessState::OutsideWindow;
			return;
		}
		if (Machine.Batch.Num() == 0)
		{
			StartBatch(Machine);
		}
		Machine.State = EAAProcessState::Running;
		if (!(Left > 0.0))
		{
			return;
		}
		// The batch moves on, and the recipe's heat with it.
		// Ninety steps of a ninetieth are a batch, whatever their sum rounds to.
		const double ToEnd = 1.0 - Machine.Progress;
		const bool bDone = Left / R.BatchSeconds >= ToEnd - 1.0e-9;
		const double Advance = bDone ? ToEnd : Left / R.BatchSeconds;
		Machine.Progress = bDone ? 1.0 : Machine.Progress + Advance;
		Left = bDone ? FMath::Max(Left - ToEnd * R.BatchSeconds, 0.0) : 0.0;
		Joules.Recipe += R.HeatJoules * Advance;
		Joules.Worked = Machine.Recipe;
		if (bDone && !FinishBatch(Machine, BodyKelvin, Joules))
		{
			Machine.State = EAAProcessState::OutputFull;
			return;
		}
	}
}

double FAAProcessSystem::Burn(FAAProcessMachine& Machine, double Joules)
{
	const TArray<int32>& Fuels = FuelsOf[Machine.Building];
	double Burnt = 0.0;
	for (int32 Fuel = 0; Fuel < Fuels.Num(); ++Fuel)
	{
		const double Missing = Joules - Burnt;
		if (!(Missing > 1.0e-9 * Joules))
		{
			break;  // what is left is rounding, not a reason to touch the next fuel
		}
		const double FuelHeat = Items[Fuels[Fuel]].FuelHeat;
		const double Wanted = Missing / FuelHeat;
		FAALot& Lot = Machine.Firebox[Fuel];
		if (Lot.Quantity < Wanted && Machine.Store >= 0)
		{
			FAALot Portion = Take(Machine.Store, Fuels[Fuel], FireboxRoom(Machine, Fuel, StoreFuelSeconds));
			if (Portion.Quantity > 0.0 && !AAProcess::Pour(Portion, Lot))
			{
				Put(Machine.Store, Portion);
			}
		}
		const FAALot Gone = AALots::Split(Lot, Wanted);  // or all there is
		if (!(Gone.Quantity > 0.0))
		{
			continue;
		}
		Burnt += Gone.Quantity * FuelHeat;
		Machine.BurntKg[Fuel] += Gone.Quantity;
		TotalMassBurnt += Gone.Quantity;
		for (const FAACompositionPart& Part : Gone.Composition.Parts)
		{
			SmokeByComponent[Part.Component] += Gone.Quantity * Part.Fraction;
		}
		// The smoke carries off the warmth the fuel came with; the fire's heat is only what burning gives.
		Machine.EnergyVented += Gone.Energy;
		TotalEnergyVented += Gone.Energy;
	}
	return Burnt;
}

void FAAProcessSystem::StepPlain(FAAProcessMachine& Machine, double Dt, FAAHeatWorld& Heat, FJoules& Joules)
{
	if (!(Machine.Speed > 0.0))
	{
		Machine.State = EAAProcessState::Stopped;
		return;
	}
	if (Machine.Recipes.Num() == 0)
	{
		Machine.State = EAAProcessState::NoRecipe;
		return;
	}
	const double BodyKelvin = Heat.GetMeanTemperature(Heat.GetMachine(Machine.HeatMachine).Box);
	Work(Machine, Dt, BodyKelvin, BodyKelvin, Joules);
	// The cells' own limits (0 K, the highest temperature) may keep them from taking all of it: the books count what they took.
	Joules.Recipe = Heat.AddMachineHeat(Machine.HeatMachine, Joules.Recipe);
	Joules.Body = Joules.Recipe;
	Joules.Goods = Heat.AddMachineHeat(Machine.HeatMachine, Joules.Goods);
}

void FAAProcessSystem::StepStove(FAAProcessMachine& Machine, double Dt, FAAHeatWorld& Heat, FJoules& Joules)
{
	if (!(Machine.Speed > 0.0))
	{
		Machine.State = EAAProcessState::Stopped;
		return;
	}
	const FAAFire& Fire = Buildings[Machine.Building].Fire;
	const int32 Parts = FMath::CeilToInt32(Dt / AAProcess::LongestHearthStep);
	for (int32 Part = 0; Part < Parts; ++Part)
	{
		const double Burnt = Burn(Machine, Fire.MostWatts * Dt / Parts);
		const double Given = Heat.AddMachineHeat(Machine.HeatMachine, Burnt * (1.0 - Fire.FlueShare));
		Joules.Fuel += Burnt;
		Joules.Body += Given;
		Joules.Flue += FMath::Max(Burnt - Given, 0.0);  // what the cells take is rounded: it can be a hair more than was given
	}
	Machine.State = Joules.Fuel > 0.0 ? EAAProcessState::Running : EAAProcessState::NoFuel;
	Machine.WaitsFor = Joules.Fuel > 0.0 ? -1 : FuelsOf[Machine.Building][0];
}

void FAAProcessSystem::StepHearth(FAAProcessMachine& Machine, double Dt, FAAHeatWorld& Heat, FJoules& Joules)
{
	const FAAFire& Fire = Buildings[Machine.Building].Fire;
	const FAACellBox Box = Heat.GetMachine(Machine.HeatMachine).Box;
	const int32 Parts = FMath::CeilToInt32(Dt / AAProcess::LongestHearthStep);
	const double Seconds = Dt / Parts;
	for (int32 Part = 0; Part < Parts; ++Part)
	{
		// Everything below goes by the temperatures at the start of the part.
		const double Kelvin = Machine.HearthJoules / Fire.HearthHeatCapacity;
		const double BodyKelvin = Heat.GetMeanTemperature(Box);
		FJoules Now;
		Machine.WaitsFor = -1;
		if (!(Machine.Speed > 0.0))
		{
			Machine.State = EAAProcessState::Stopped;
		}
		else if (Machine.Recipes.Num() == 0)
		{
			Machine.State = EAAProcessState::NoRecipe;
		}
		else
		{
			Work(Machine, Seconds, Kelvin, BodyKelvin, Now);
		}

		// Through the shell into the machine's cells. The two approach their common temperature and never pass it.
		if (FMath::Abs(Kelvin - BodyKelvin) >= AAProcess::ShellAtRest)
		{
			const double BodyCapacity = Heat.GetHeatCapacity(Box);
			const double Shared = Fire.HearthHeatCapacity * BodyCapacity / (Fire.HearthHeatCapacity + BodyCapacity);
			if (Shared > 0.0)
			{
				Now.Body = Heat.AddMachineHeat(Machine.HeatMachine, (Kelvin - BodyKelvin) * Shared * -std::expm1(-Fire.ShellConductance * Seconds / Shared));
			}
		}
		double Hearth = FMath::Max(Machine.HearthJoules - Now.Body, 0.0);

		// The recipe's heat and what the goods brought. A hearth has no more to give than it holds.
		Now.Recipe = FMath::Max(Now.Recipe, -Hearth);
		Hearth += Now.Recipe;
		Now.Goods = FMath::Max(Now.Goods, -Hearth);
		Hearth += Now.Goods;
		if (Now.Worked >= 0)
		{
			// Of that, what is more than the hearth needs goes up the flue.
			const double Over = FMath::Min(Hearth - Fire.HearthHeatCapacity * AAProcess::AimOf(Recipes[Now.Worked]), Now.Recipe + Now.Goods);
			if (Over > 0.0)
			{
				Hearth -= Over;
				Now.Flue += Over;
			}
		}

		// The fire adds what is missing, while a batch is in hand or the goods for one are there.
		const bool bBatch = Machine.State == EAAProcessState::Running || Machine.State == EAAProcessState::OutsideWindow || Machine.State == EAAProcessState::OutputFull;
		if (bBatch)
		{
			const double Missing = Fire.HearthHeatCapacity * AAProcess::AimOf(Recipes[Machine.Recipe]) - Hearth;
			if (Missing > 0.0)
			{
				Now.Fuel = Burn(Machine, FMath::Min(Missing / (1.0 - Fire.FlueShare), Fire.MostWatts * Seconds));
				const double Lost = Now.Fuel * Fire.FlueShare;
				Now.Flue += Lost;
				Hearth += Now.Fuel - Lost;
			}
			if (Machine.State == EAAProcessState::OutsideWindow && Kelvin < Recipes[Machine.Recipe].TMin)
			{
				Machine.State = Now.Fuel > 0.0 ? EAAProcessState::HeatingUp : EAAProcessState::NoFuel;
				Machine.WaitsFor = Now.Fuel > 0.0 ? -1 : FuelsOf[Machine.Building][0];
			}
		}
		Machine.HearthJoules = Hearth;
		Joules.Fuel += Now.Fuel;
		Joules.Flue += Now.Flue;
		Joules.Body += Now.Body;
		Joules.Recipe += Now.Recipe;
		Joules.Goods += Now.Goods;
	}
	TotalHearthBatchJoules += Joules.Recipe + Joules.Goods;
}

void FAAProcessSystem::Step(float Dt, FAAHeatWorld& Heat)
{
	if (!(Dt > 0.0f) || Dt > AALimits::MaxStepSeconds)  // also refuses NaN
	{
		return;
	}
	for (FAAProcessMachine& Machine : Machines)
	{
		if (!Machine.bAlive)
		{
			continue;
		}
		Machine.WaitsFor = -1;
		Machine.Speed = 0.0;
		FJoules Joules;
		if (Machine.HeatMachine >= Heat.NumMachines())
		{
			Machine.State = EAAProcessState::Stopped;  // not this system's heat world
		}
		else
		{
			const FAAMachine& Body = Heat.GetMachine(Machine.HeatMachine);
			if (Body.bEnabled && Body.State == EAAMachineState::Running)
			{
				Machine.Speed = Body.Speed;
			}
			const FAAFire& Fire = Buildings[Machine.Building].Fire;
			if (Fire.HasHearth())
			{
				StepHearth(Machine, Dt, Heat, Joules);
			}
			else if (Fire.Exists())
			{
				StepStove(Machine, Dt, Heat, Joules);
			}
			else
			{
				StepPlain(Machine, Dt, Heat, Joules);
			}
		}
		Machine.FireWatts = Joules.Fuel / Dt;
		Machine.FlueWatts = Joules.Flue / Dt;
		Machine.BodyWatts = Joules.Body / Dt;
		Machine.RecipeWatts = Joules.Recipe / Dt;
		Machine.FuelJoules += Joules.Fuel;
		Machine.FlueJoules += Joules.Flue;
		Machine.HeatJoules += Joules.Recipe;
		Machine.LotHeatJoules += Joules.Goods;
		TotalFuelJoules += Joules.Fuel;
		TotalFlueJoules += Joules.Flue;
		TotalRecipeJoules += Joules.Recipe;
		if (Buildings[Machine.Building].Fire.Exists())
		{
			Machine.ShellJoules += Joules.Body;
			TotalShellJoules += Joules.Body;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Books, hash, save
// ---------------------------------------------------------------------------------------------

template <typename FuncType>
void FAAProcessSystem::ForEachLotInMachines(FuncType&& Func) const
{
	for (const FAAProcessMachine& Machine : Machines)
	{
		for (const TArray<FAALot>* Lots : { &Machine.Batch, &Machine.Inputs, &Machine.Outputs, &Machine.Firebox })
		{
			for (const FAALot& Lot : *Lots)
			{
				Func(Lot);
			}
		}
	}
}

double FAAProcessSystem::GetMassInBuffers() const
{
	double Total = 0.0;
	ForEachLotInMachines([this, &Total](const FAALot& Lot) { Total += Items.MassOf(Lot); });
	return Total;
}

double FAAProcessSystem::GetEnergyInBuffers() const
{
	double Total = 0.0;
	ForEachLotInMachines([&Total](const FAALot& Lot) { Total += Lot.Energy; });
	return Total;
}

double FAAProcessSystem::GetMassInStores() const
{
	double Total = 0.0;
	for (const FAAStore& Store : Stores)
	{
		for (const FAALot& Lot : Store.Lots)
		{
			Total += Items.MassOf(Lot);
		}
	}
	return Total;
}

double FAAProcessSystem::GetEnergyInStores() const
{
	double Total = 0.0;
	for (const FAAStore& Store : Stores)
	{
		for (const FAALot& Lot : Store.Lots)
		{
			Total += Lot.Energy;
		}
	}
	return Total;
}

double FAAProcessSystem::GetHearthJoules() const
{
	double Total = 0.0;
	for (const FAAProcessMachine& Machine : Machines)
	{
		Total += Machine.HearthJoules;
	}
	return Total;
}

uint64 FAAProcessSystem::ComputeStateHash() const
{
	uint64 Hash = 14695981039346656037ull;
	AAProcess::HashValue(Hash, Machines.Num());
	for (const FAAProcessMachine& Machine : Machines)
	{
		AAProcess::HashValue(Hash, Machine.bAlive);
		if (!Machine.bAlive)
		{
			continue;
		}
		AAProcess::HashValue(Hash, Machine.Building);
		AAProcess::HashValue(Hash, Machine.HeatMachine);
		AAProcess::HashValue(Hash, Machine.Store);
		AAProcess::HashValue(Hash, Machine.Recipes.Num());
		AAProcess::Hash(Hash, Machine.Recipes.GetData(), sizeof(int32) * Machine.Recipes.Num());
		AAProcess::HashValue(Hash, Machine.Recipe);
		AAProcess::HashValue(Hash, Machine.Progress);
		AAProcess::HashLots(Hash, Machine.Batch);
		AAProcess::HashLots(Hash, Machine.Inputs);
		AAProcess::HashLots(Hash, Machine.Outputs);
		AAProcess::HashLots(Hash, Machine.Firebox);
		AAProcess::HashValue(Hash, static_cast<uint8>(Machine.State));
		AAProcess::HashValue(Hash, Machine.WaitsFor);
		AAProcess::HashValue(Hash, Machine.Batches);
		for (const FAARecipeCount& Count : Machine.BatchesOf)
		{
			AAProcess::HashValue(Hash, Count.Recipe);
			AAProcess::HashValue(Hash, Count.Batches);
		}
		AAProcess::Hash(Hash, Machine.BurntKg.GetData(), sizeof(double) * Machine.BurntKg.Num());
		for (const double Value : { Machine.Speed, Machine.FireWatts, Machine.RecipeWatts, Machine.FlueWatts, Machine.BodyWatts, Machine.HearthJoules, Machine.HearthStartJoules,
			Machine.MassIn, Machine.MassOut, Machine.MassVented, Machine.FuelJoules, Machine.FlueJoules, Machine.ShellJoules, Machine.HeatJoules, Machine.LotHeatJoules, Machine.EnergyVented })
		{
			AAProcess::HashValue(Hash, Value);
		}
	}
	AAProcess::HashValue(Hash, Stores.Num());
	for (const FAAStore& Store : Stores)
	{
		AAProcess::HashValue(Hash, Store.bAlive);
		AAProcess::HashLots(Hash, Store.Lots);
	}
	for (const double Value : { TotalMassIn, TotalMassOut, TotalMassVented, TotalMassBurnt, TotalEnergyVented, TotalFuelJoules, TotalFlueJoules, TotalShellJoules, TotalRecipeJoules, TotalHearthBatchJoules, TotalHearthJoulesAdded })
	{
		AAProcess::HashValue(Hash, Value);
	}
	AAProcess::Hash(Hash, VentedByComponent.GetData(), sizeof(double) * VentedByComponent.Num());
	AAProcess::Hash(Hash, SmokeByComponent.GetData(), sizeof(double) * SmokeByComponent.Num());
	AAProcess::Hash(Hash, BatchesByRecipe.GetData(), sizeof(int64) * BatchesByRecipe.Num());
	return Hash;
}

bool FAAProcessSystem::SerializeMachine(FArchive& Ar, FAAProcessMachine& Machine, int32 NumHeatMachines)
{
	const bool bLoading = Ar.IsLoading();
	uint8 State = static_cast<uint8>(Machine.State);
	Ar << Machine.Building << Machine.HeatMachine << Machine.Store << State << Machine.WaitsFor << Machine.Recipe << Machine.Progress << Machine.Batches;
	Ar << Machine.Speed << Machine.FireWatts << Machine.RecipeWatts << Machine.FlueWatts << Machine.BodyWatts;
	Ar << Machine.HearthJoules << Machine.HearthStartJoules << Machine.MassIn << Machine.MassOut << Machine.MassVented;
	Ar << Machine.FuelJoules << Machine.FlueJoules << Machine.ShellJoules << Machine.HeatJoules << Machine.LotHeatJoules << Machine.EnergyVented;
	if (bLoading)
	{
		if (Ar.IsError() || Machine.Building < 0 || Machine.Building >= Buildings.Num() || Machine.HeatMachine < 0 || Machine.HeatMachine >= NumHeatMachines ||
			(Machine.Store != -1 && !IsStore(Machine.Store)) || State > static_cast<uint8>(EAAProcessState::NoRecipe) || Machine.WaitsFor < -1 || Machine.WaitsFor >= Items.Num() ||
			!AALimits::InRange(Machine.Progress, 0.0, 1.0) || Machine.Batches < 0 || !AALimits::InRange(Machine.Speed, 0.0, 1.0))
		{
			return false;
		}
		Machine.State = static_cast<EAAProcessState>(State);
		const double MostInHearth = Buildings[Machine.Building].Fire.HasHearth() ? Buildings[Machine.Building].Fire.HearthHeatCapacity * AALimits::MaxLoadedTemperature : 0.0;
		if (!AALimits::InRange(Machine.HearthJoules, 0.0, MostInHearth))
		{
			return false;
		}
		for (const double Value : { Machine.FireWatts, Machine.FlueWatts, Machine.MassIn, Machine.MassOut, Machine.MassVented, Machine.FuelJoules, Machine.FlueJoules, Machine.EnergyVented })
		{
			if (!AAProcess::IsAmount(Value))
			{
				return false;
			}
		}
		for (const double Value : { Machine.RecipeWatts, Machine.BodyWatts, Machine.HearthStartJoules, Machine.ShellJoules, Machine.HeatJoules, Machine.LotHeatJoules })
		{
			if (!FMath::IsFinite(Value))
			{
				return false;
			}
		}
	}

	int32 NumRecipes = Machine.Recipes.Num();
	int32 NumCounts = Machine.BatchesOf.Num();
	Ar << NumRecipes << NumCounts;
	if (bLoading)
	{
		if (Ar.IsError() || NumRecipes < 0 || NumRecipes > AALimits::MaxMachineRecipes || NumCounts < 0 || NumCounts > Recipes.Num() ||
			!AASim::CountFitsInArchive(Ar, NumRecipes, sizeof(int32)) || !AASim::CountFitsInArchive(Ar, NumCounts, sizeof(int32) + sizeof(int64)))
		{
			return false;
		}
		Machine.Recipes.SetNum(NumRecipes);
		Machine.BatchesOf.SetNum(NumCounts);
	}
	for (int32 Index = 0; Index < NumRecipes; ++Index)
	{
		int32& Recipe = Machine.Recipes[Index];
		Ar << Recipe;
		if (bLoading && (Ar.IsError() || Recipe < 0 || Recipe >= Recipes.Num() || Recipes[Recipe].Building != Machine.Building || Machine.Recipes.Find(Recipe) != Index))
		{
			return false;
		}
	}
	if (bLoading && !(NumRecipes == 0 ? Machine.Recipe == -1 : Machine.Recipes.Contains(Machine.Recipe)))
	{
		return false;
	}
	int64 Counted = 0;
	for (int32 Index = 0; Index < NumCounts; ++Index)
	{
		FAARecipeCount& Count = Machine.BatchesOf[Index];
		Ar << Count.Recipe << Count.Batches;
		if (bLoading)
		{
			if (Ar.IsError() || Count.Recipe < 0 || Count.Recipe >= Recipes.Num() || Recipes[Count.Recipe].Building != Machine.Building || Count.Batches < 1 || Count.Batches > Machine.Batches - Counted ||
				Machine.BatchesOf.IndexOfByPredicate([&Count](const FAARecipeCount& Other) { return Other.Recipe == Count.Recipe; }) != Index)
			{
				return false;
			}
			Counted += Count.Batches;
		}
	}
	if (bLoading && Counted != Machine.Batches)
	{
		return false;
	}

	const TArray<int32>& Fuels = FuelsOf[Machine.Building];
	const int32 MostLots = 2 * Items.Num() + 2 * AALimits::MaxRecipeParts;
	if (!AAProcess::SerializeAmounts(Ar, Machine.BurntKg, Fuels.Num()) ||
		!AAProcess::SerializeLots(Ar, Machine.Batch, AALimits::MaxRecipeParts, Items, NumComponents) ||
		!AAProcess::SerializeLots(Ar, Machine.Inputs, MostLots, Items, NumComponents) ||
		!AAProcess::SerializeLots(Ar, Machine.Outputs, MostLots, Items, NumComponents) ||
		!AAProcess::SerializeLots(Ar, Machine.Firebox, Fuels.Num(), Items, NumComponents))
	{
		return false;
	}
	if (!bLoading)
	{
		return true;
	}

	// The goods must be the ones this machine can have, in the places where it looks for them.
	if (Machine.Batch.Num() == 0 ? Machine.Progress != 0.0 : (Machine.Recipe < 0 || Machine.Batch.Num() != Recipes[Machine.Recipe].Inputs.Num()))
	{
		return false;
	}
	for (int32 Index = 0; Index < Machine.Batch.Num(); ++Index)
	{
		const FAARecipeInput& Input = Recipes[Machine.Recipe].Inputs[Index];
		if (Machine.Batch[Index].Item != Input.Item || !(FMath::Abs(Machine.Batch[Index].Quantity - Input.Amount) <= 2.0 * AAProcess::Slack(Input.Amount)))
		{
			return false;
		}
	}
	const AAProcess::FSlots InputSlots = AAProcess::SlotsOf(Recipes, Machine.Recipes, true);
	const AAProcess::FSlots OutputSlots = AAProcess::SlotsOf(Recipes, Machine.Recipes, false);
	if (Machine.Inputs.Num() != InputSlots.Num() || Machine.Outputs.Num() < OutputSlots.Num() || Machine.Firebox.Num() != Fuels.Num())
	{
		return false;
	}
	for (int32 Index = 0; Index < InputSlots.Num(); ++Index)
	{
		if (Machine.Inputs[Index].Item != InputSlots[Index].Item || Machine.Inputs[Index].Quantity > Buildings[Machine.Building].BufferBatches * InputSlots[Index].Amount * (1.0 + 1.0e-9))
		{
			return false;
		}
	}
	for (int32 Index = 0; Index < OutputSlots.Num(); ++Index)
	{
		if (Machine.Outputs[Index].Item != OutputSlots[Index].Item)
		{
			return false;
		}
	}
	for (int32 Index = 0; Index < Fuels.Num(); ++Index)
	{
		if (Machine.Firebox[Index].Item != Fuels[Index])
		{
			return false;
		}
	}
	return true;
}

bool FAAProcessSystem::Serialize(FArchive& Ar, int32 NumHeatMachines)
{
	const bool bLoading = Ar.IsLoading();
	if (bLoading)
	{
		Reset();
	}
	const auto Fail = [this]()
	{
		Reset();
		return false;
	};
	int32 SavedComponents = NumComponents;
	Ar << SavedComponents;
	if (bLoading && (Ar.IsError() || SavedComponents < 0 || SavedComponents > AALimits::MaxComponents))
	{
		return Fail();
	}
	if (SavedComponents == 0)
	{
		return !Ar.IsError();  // a system that was never set up: nothing more
	}
	bool bOk = true;
	Items.Serialize(Ar, SavedComponents, bOk);
	if (bOk)
	{
		Buildings.Serialize(Ar, bOk);
	}
	if (bOk)
	{
		Recipes.Serialize(Ar, SavedComponents, Items.Num(), Buildings.Num(), bOk);
	}
	if (!bOk || Ar.IsError() || (bLoading && !SetUpTables()))
	{
		return Fail();
	}
	NumComponents = SavedComponents;

	for (double* Value : { &TotalMassIn, &TotalMassOut, &TotalMassVented, &TotalMassBurnt, &TotalEnergyVented, &TotalFuelJoules, &TotalFlueJoules })
	{
		Ar << *Value;
		if (bLoading && (Ar.IsError() || !AAProcess::IsAmount(*Value)))
		{
			return Fail();
		}
	}
	for (double* Value : { &TotalShellJoules, &TotalRecipeJoules, &TotalHearthBatchJoules, &TotalHearthJoulesAdded })
	{
		Ar << *Value;
		if (bLoading && (Ar.IsError() || !FMath::IsFinite(*Value)))
		{
			return Fail();
		}
	}
	if (!AAProcess::SerializeAmounts(Ar, VentedByComponent, NumComponents) || !AAProcess::SerializeAmounts(Ar, SmokeByComponent, NumComponents))
	{
		return Fail();
	}
	if (bLoading)
	{
		if (!AASim::CountFitsInArchive(Ar, Recipes.Num(), sizeof(int64)))
		{
			return Fail();
		}
		BatchesByRecipe.SetNumZeroed(Recipes.Num());
	}
	for (int64& Batches : BatchesByRecipe)
	{
		Ar << Batches;
		if (bLoading && (Ar.IsError() || Batches < 0))
		{
			return Fail();
		}
	}

	// Stores first: a machine may be linked to one.
	int32 NumStoresSaved = Stores.Num();
	Ar << NumStoresSaved;
	if (bLoading)
	{
		if (Ar.IsError() || NumStoresSaved < 0 || NumStoresSaved > AALimits::MaxStores || !AASim::CountFitsInArchive(Ar, NumStoresSaved, 1))
		{
			return Fail();
		}
		Stores.SetNum(NumStoresSaved);
	}
	for (FAAStore& Store : Stores)
	{
		uint8 Alive = Store.bAlive ? 1 : 0;
		Ar << Alive;
		if (bLoading && (Ar.IsError() || Alive > 1))
		{
			return Fail();
		}
		Store.bAlive = Alive != 0;
		if (!Store.bAlive)
		{
			continue;
		}
		if (!AAProcess::SerializeLots(Ar, Store.Lots, Items.Num(), Items, NumComponents))
		{
			return Fail();
		}
		for (int32 Index = 0; bLoading && Index < Store.Lots.Num(); ++Index)
		{
			if (!(Store.Lots[Index].Quantity > 0.0) || (Index > 0 && Store.Lots[Index].Item <= Store.Lots[Index - 1].Item))
			{
				return Fail();
			}
		}
	}

	int32 NumMachinesSaved = Machines.Num();
	Ar << NumMachinesSaved;
	if (bLoading)
	{
		if (Ar.IsError() || NumMachinesSaved < 0 || NumMachinesSaved > AALimits::MaxProcessMachines || !AASim::CountFitsInArchive(Ar, NumMachinesSaved, 1))
		{
			return Fail();
		}
		Machines.SetNum(NumMachinesSaved);
	}
	TSet<int32> HeatMachines;
	for (FAAProcessMachine& Machine : Machines)
	{
		uint8 Alive = Machine.bAlive ? 1 : 0;
		Ar << Alive;
		if (bLoading && (Ar.IsError() || Alive > 1))
		{
			return Fail();
		}
		Machine.bAlive = Alive != 0;
		if (!Machine.bAlive)
		{
			continue;
		}
		if (!SerializeMachine(Ar, Machine, NumHeatMachines))
		{
			return Fail();
		}
		if (bLoading)
		{
			// Two machines cannot be one box in the heat world.
			bool bAlready = false;
			HeatMachines.Add(Machine.HeatMachine, &bAlready);
			if (bAlready)
			{
				return Fail();
			}
		}
	}
	return !Ar.IsError();
}
