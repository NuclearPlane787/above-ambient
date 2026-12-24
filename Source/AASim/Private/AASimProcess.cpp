#include "AASimProcess.h"

#include "AASimArchive.h"
#include "AASimJson.h"
#include "AASimLimits.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"

namespace
{
	using FMassList = TArray<FAACompositionPart, TInlineAllocator<16>>;

	/** Adds kilograms of a component to a list kept sorted by component. */
	void AddMass(FMassList& List, int32 Component, double Kilograms)
	{
		int32 Index = 0;
		while (Index < List.Num() && List[Index].Component < Component)
		{
			++Index;
		}
		if (Index < List.Num() && List[Index].Component == Component)
		{
			List[Index].Fraction += Kilograms;
		}
		else
		{
			List.Insert(FAACompositionPart{ Component, Kilograms }, Index);
		}
	}

	double MassOf(const FMassList& List, int32 Component)
	{
		for (const FAACompositionPart& Part : List)
		{
			if (Part.Component == Component)
			{
				return Part.Fraction;
			}
		}
		return 0.0;
	}

	/** Reads { "component name": number, ... } into (component, number) pairs. */
	bool ReadComponentMap(const FAAJsonValue* Object, const FAAComponentTable& Components, TArray<FAACompositionPart>& Out, FString& OutError)
	{
		Out.Reset();
		if (Object == nullptr)
		{
			return true;
		}
		if (!Object->IsObject())
		{
			OutError = TEXT("a component list must be an object of name: number");
			return false;
		}
		for (int32 Index = 0; Index < Object->Keys.Num(); ++Index)
		{
			const int32 Component = Components.Find(*Object->Keys[Index]);
			if (Component < 0 || !Object->Items[Index].IsNumber())
			{
				OutError = FString::Printf(TEXT("'%s' is not a component of the component table, or its value is not a number"), *Object->Keys[Index]);
				return false;
			}
			Out.Add(FAACompositionPart{ Component, Object->Items[Index].Number });
		}
		return true;
	}

	bool ReadShare(const FAAJsonValue& Object, const FAAComponentTable& Components, FAARecipeShare& Out, FString& OutError)
	{
		Out = FAARecipeShare();
		Object.GetNumber(TEXT("default"), Out.Default);
		Object.GetBool(TEXT("rest"), Out.bRest);
		return ReadComponentMap(Object.Find(TEXT("takes")), Components, Out.Takes, OutError);
	}

	bool LoadText(const FString& Path, FString& OutText, FString& OutError)
	{
		if (!FFileHelper::LoadFileToString(OutText, *Path))
		{
			OutError = FString::Printf(TEXT("cannot read %s"), *Path);
			return false;
		}
		return true;
	}

	void SerializeParts(FArchive& Ar, TArray<FAACompositionPart>& Parts, bool& bOk)
	{
		int32 Count = Parts.Num();
		Ar << Count;
		if (Ar.IsLoading())
		{
			if (Ar.IsError() || Count < 0 || Count > AALimits::MaxComponents || !AASim::CountFitsInArchive(Ar, Count, 12))
			{
				bOk = false;
				return;
			}
			Parts.SetNum(Count);
		}
		for (FAACompositionPart& Part : Parts)
		{
			Ar << Part.Component << Part.Fraction;
		}
	}

	void SerializeShare(FArchive& Ar, FAARecipeShare& Share, bool& bOk)
	{
		SerializeParts(Ar, Share.Takes, bOk);
		Ar << Share.Default << Share.bRest;
	}

	void SerializeThresholds(FArchive& Ar, FAAMachineThresholds& T)
	{
		Ar << T.TWarn << T.TTrip << T.TReset << T.TCold << T.TFreeze << T.FreezeResetMargin;
	}

	void SerializeFire(FArchive& Ar, FAAFire& Fire, bool& bOk)
	{
		int32 Count = Fire.Fuels.Num();
		Ar << Count;
		if (Ar.IsLoading())
		{
			if (Ar.IsError() || Count < 0 || Count > AALimits::MaxFuels || !AASim::CountFitsInArchive(Ar, Count, 4))
			{
				bOk = false;
				return;
			}
			Fire.Fuels.SetNum(Count);
		}
		for (FString& Fuel : Fire.Fuels)
		{
			Ar << Fuel;
		}
		Ar << Fire.MostWatts << Fire.FlueShare << Fire.HearthHeatCapacity << Fire.ShellConductance;
	}
}

// ---------------------------------------------------------------------------------------------
// Items
// ---------------------------------------------------------------------------------------------

bool FAAItemTable::LoadFromJsonString(const FString& Json, const FAAComponentTable& Components, FString& OutError, double InTimeScale)
{
	Items.Reset();
	TimeScale = 1.0;
	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	if (!AASim::CheckScale(Root, InTimeScale, TEXT("items"), OutError))
	{
		return false;
	}
	const FAAJsonValue* List = Root.IsObject() ? Root.Find(TEXT("items")) : nullptr;
	if (List == nullptr || !List->IsArray() || List->Items.Num() == 0)
	{
		OutError = TEXT("items: 'items' must be a non-empty array");
		return false;
	}
	for (const FAAJsonValue& Entry : List->Items)
	{
		FAAItem Item;
		FString Kind;
		bool bOk = Entry.GetString(TEXT("name"), Item.Name) && Entry.GetString(TEXT("kind"), Kind) && Entry.GetNumber(TEXT("specific_heat"), Item.SpecificHeat);
		Item.SpecificHeat /= InTimeScale;
		Entry.GetNumber(TEXT("fuel_heat"), Item.FuelHeat);
		Item.FuelHeat /= InTimeScale;
		if (bOk && Kind.Equals(TEXT("bulk"), ESearchCase::IgnoreCase))
		{
			Item.Kind = EAAItemKind::Bulk;
			bOk = Entry.GetNumber(TEXT("bulk_density"), Item.BulkDensity);
		}
		else if (bOk && Kind.Equals(TEXT("part"), ESearchCase::IgnoreCase))
		{
			Item.Kind = EAAItemKind::Part;
			bOk = Entry.GetNumber(TEXT("mass_per_piece"), Item.MassPerPiece) && Entry.GetNumber(TEXT("volume_per_piece"), Item.VolumePerPiece);
		}
		else
		{
			bOk = false;
		}
		TArray<FAACompositionPart> Amounts;
		FString Why;
		bOk = bOk && ReadComponentMap(Entry.Find(TEXT("composition")), Components, Amounts, Why);
		Item.Composition = FAAComposition::Make(Amounts);
		if (!bOk || Add(Item, Components.Num()) < 0)
		{
			OutError = FString::Printf(TEXT("items: entry %d ('%s') is not usable: it needs a unique name, kind 'bulk' with bulk_density or 'part' with mass_per_piece and volume_per_piece, a specific_heat, no negative fuel_heat, and a composition of known components. %s"),
				Items.Num(), *Item.Name, *Why);
			Items.Reset();
			return false;
		}
	}
	TimeScale = InTimeScale;
	return true;
}

bool FAAItemTable::LoadFromFile(const FString& Path, const FAAComponentTable& Components, FString& OutError)
{
	FString Text;
	double Scale = 1.0;
	if (!AASim::LoadTimeScale(Scale, OutError) || !LoadText(Path, Text, OutError))
	{
		return false;
	}
	if (!LoadFromJsonString(Text, Components, OutError, Scale))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}

bool FAAItemTable::LoadDefault(const FAAComponentTable& Components, FString& OutError)
{
	return LoadFromFile(FPaths::Combine(AASim::GetDataDir(), TEXT("items.json")), Components, OutError);
}

int32 FAAItemTable::Add(const FAAItem& Item, int32 NumComponents)
{
	const bool bSizeOk = Item.Kind == EAAItemKind::Bulk
		? AALimits::InRange(Item.BulkDensity, AALimits::MinBulkDensity, AALimits::MaxBulkDensity)
		: (Item.Kind == EAAItemKind::Part && AALimits::InRange(Item.MassPerPiece, AALimits::MinPieceMass, AALimits::MaxPieceMass) &&
			AALimits::InRange(Item.VolumePerPiece, AALimits::MinPieceVolume, AALimits::MaxPieceVolume));
	if (!bSizeOk || !AASim::NameIsUsable(Item.Name) || Find(*Item.Name) >= 0 || Items.Num() >= AALimits::MaxItems ||
		!AALimits::InRange(Item.SpecificHeat, AALimits::MinItemSpecificHeat, AALimits::MaxItemSpecificHeat) ||
		(Item.FuelHeat != 0.0 && !AALimits::InRange(Item.FuelHeat, AALimits::MinFuelHeat, AALimits::MaxFuelHeat)) ||
		Item.Composition.IsEmpty() || !Item.Composition.IsValid(NumComponents))
	{
		return -1;
	}
	return Items.Add(Item);
}

int32 FAAItemTable::Find(const TCHAR* Name) const
{
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		if (Items[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Index;
		}
	}
	return -1;
}

FAALot FAAItemTable::MakeLot(int32 Item, double Quantity, double Kelvin) const
{
	FAALot Lot;
	if (Items.IsValidIndex(Item) && AALimits::InRange(Quantity, 0.0, AALimits::MaxLotQuantity) && AALimits::InRange(Kelvin, 0.0, AALimits::MaxTemperature))
	{
		Lot.Item = Item;
		Lot.Quantity = Quantity;
		Lot.Composition = Items[Item].Composition;
		Lot.Energy = Items[Item].MassOf(Quantity) * Items[Item].SpecificHeat * Kelvin;
	}
	return Lot;
}

double FAAItemTable::MassOf(const FAALot& Lot) const
{
	return Items.IsValidIndex(Lot.Item) ? Items[Lot.Item].MassOf(Lot.Quantity) : Lot.Quantity;
}

double FAAItemTable::HeatCapacityOf(const FAALot& Lot) const
{
	return Items.IsValidIndex(Lot.Item) ? Items[Lot.Item].MassOf(Lot.Quantity) * Items[Lot.Item].SpecificHeat : 0.0;
}

double FAAItemTable::TemperatureOf(const FAALot& Lot) const
{
	const double Capacity = HeatCapacityOf(Lot);
	return Capacity > 0.0 ? Lot.Energy / Capacity : 0.0;
}

void FAAItemTable::SetTemperature(FAALot& Lot, double Kelvin) const
{
	if (AALimits::InRange(Kelvin, 0.0, AALimits::MaxTemperature))
	{
		Lot.Energy = HeatCapacityOf(Lot) * Kelvin;
	}
}

double FAAItemTable::VolumeOf(const FAALot& Lot) const
{
	return Items.IsValidIndex(Lot.Item) ? Items[Lot.Item].VolumeOf(Lot.Quantity) : 0.0;
}

void FAAItemTable::Serialize(FArchive& Ar, int32 NumComponents, bool& bOutOk)
{
	int32 Count = Items.Num();
	Ar << TimeScale << Count;
	if (Ar.IsLoading())
	{
		Items.Reset();
		if (Ar.IsError() || !AASim::TimeScaleIsUsable(TimeScale) || Count < 0 || Count > AALimits::MaxItems || !AASim::CountFitsInArchive(Ar, Count, 49))
		{
			bOutOk = false;
			return;
		}
	}
	for (int32 Index = 0; Index < Count && bOutOk; ++Index)
	{
		FAAItem Item = Ar.IsLoading() ? FAAItem() : Items[Index];
		uint8 Kind = static_cast<uint8>(Item.Kind);
		Ar << Item.Name << Kind << Item.BulkDensity << Item.MassPerPiece << Item.VolumePerPiece << Item.SpecificHeat << Item.FuelHeat;
		Item.Composition.Serialize(Ar);
		if (Ar.IsLoading())
		{
			Item.Kind = static_cast<EAAItemKind>(Kind);
			bOutOk = !Ar.IsError() && Kind <= static_cast<uint8>(EAAItemKind::Part) && Add(Item, NumComponents) == Index;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Building types
// ---------------------------------------------------------------------------------------------

bool FAABuildingTable::LoadFromJsonString(const FString& Json, FString& OutError, double InTimeScale)
{
	Types.Reset();
	TimeScale = 1.0;
	if (!Defaults.LoadFromJsonString(Json, OutError))
	{
		return false;
	}
	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	if (!AASim::CheckScale(Root, InTimeScale, TEXT("machines"), OutError))
	{
		return false;
	}
	const FAAJsonValue* List = Root.Find(TEXT("types"));
	if (List == nullptr || !List->IsArray())
	{
		OutError = TEXT("machines: 'types' must be an array");
		return false;
	}
	for (const FAAJsonValue& Entry : List->Items)
	{
		FAABuildingType Type;
		Type.Thresholds = Defaults;
		const auto Read = [&Entry](const TCHAR* Key, float& Out)
		{
			double Value = 0.0;
			if (Entry.GetNumber(Key, Value))
			{
				Out = static_cast<float>(Value);
			}
		};
		Read(TEXT("t_warn"), Type.Thresholds.TWarn);
		Read(TEXT("t_trip"), Type.Thresholds.TTrip);
		Read(TEXT("t_reset"), Type.Thresholds.TReset);
		Read(TEXT("t_cold"), Type.Thresholds.TCold);
		Read(TEXT("t_freeze"), Type.Thresholds.TFreeze);
		Read(TEXT("freeze_reset_margin"), Type.Thresholds.FreezeResetMargin);
		bool bLimits = true;
		if (Entry.GetBool(TEXT("temperature_limits"), bLimits) && !bLimits)
		{
			// Nothing slows it or stops it: it is built to be hot and does not mind the cold.
			Type.Thresholds.TWarn = Type.Thresholds.TTrip = Type.Thresholds.TReset = AALimits::MaxTemperature;
			Type.Thresholds.TCold = Type.Thresholds.TFreeze = Type.Thresholds.FreezeResetMargin = 0.0f;
		}
		double Batches = Type.BufferBatches;
		Entry.GetNumber(TEXT("buffer_batches"), Batches);
		Type.BufferBatches = FMath::IsFinite(Batches) ? static_cast<int32>(FMath::Clamp(Batches, -1.0, 1.0e6)) : -1;
		Entry.GetNumber(TEXT("heat_mass_kg"), Type.HeatMassKg);
		bool bFuelsOk = true;
		if (const FAAJsonValue* Fire = Entry.Find(TEXT("fire")))
		{
			Fire->GetNumber(TEXT("most_watts"), Type.Fire.MostWatts);
			Fire->GetNumber(TEXT("flue_share"), Type.Fire.FlueShare);
			Fire->GetNumber(TEXT("hearth_heat_capacity"), Type.Fire.HearthHeatCapacity);
			Type.Fire.HearthHeatCapacity /= InTimeScale;
			Fire->GetNumber(TEXT("shell_conductance"), Type.Fire.ShellConductance);
			const FAAJsonValue* Fuels = Fire->Find(TEXT("fuels"));
			bFuelsOk = Fuels != nullptr && Fuels->IsArray() && Fuels->Items.Num() > 0;  // a fire that burns nothing is a mistake in the file
			for (int32 Index = 0; bFuelsOk && Index < Fuels->Items.Num(); ++Index)
			{
				bFuelsOk = Fuels->Items[Index].IsString();
				Type.Fire.Fuels.Add(Fuels->Items[Index].String);
			}
		}
		if (!Entry.GetString(TEXT("name"), Type.Name) || !bFuelsOk || Add(Type) < 0)
		{
			OutError = FString::Printf(TEXT("machines: type %d ('%s') is not usable: it needs a unique name, thresholds in order, buffer_batches from 1 to %d, and a fire, if it has one, needs most_watts, fuels (each once), and flue_share, hearth_heat_capacity and shell_conductance within their limits"),
				Types.Num(), *Type.Name, AALimits::MaxBufferBatches);
			Types.Reset();
			return false;
		}
	}
	TimeScale = InTimeScale;
	return true;
}

bool FAABuildingTable::LoadFromFile(const FString& Path, FString& OutError)
{
	FString Text;
	double Scale = 1.0;
	if (!AASim::LoadTimeScale(Scale, OutError) || !LoadText(Path, Text, OutError))
	{
		return false;
	}
	if (!LoadFromJsonString(Text, OutError, Scale))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}

bool FAABuildingTable::LoadDefault(FString& OutError)
{
	return LoadFromFile(FPaths::Combine(AASim::GetDataDir(), TEXT("machines.json")), OutError);
}

bool FAAFire::IsUsable() const
{
	if (MostWatts == 0.0)
	{
		return Fuels.Num() == 0 && FlueShare == 0.0 && HearthHeatCapacity == 0.0 && ShellConductance == 0.0;
	}
	for (int32 Index = 0; Index < Fuels.Num(); ++Index)
	{
		if (Fuels[Index].IsEmpty() || Fuels.IndexOfByPredicate([this, Index](const FString& Name) { return Name.Equals(Fuels[Index], ESearchCase::IgnoreCase); }) != Index)
		{
			return false;
		}
	}
	const bool bHearthOk = HearthHeatCapacity == 0.0
		? ShellConductance == 0.0
		: AALimits::InRange(HearthHeatCapacity, AALimits::MinHearthHeatCapacity, AALimits::MaxHearthHeatCapacity) && AALimits::InRange(ShellConductance, 0.0, AALimits::MaxShellConductance);
	return bHearthOk && Fuels.Num() >= 1 && Fuels.Num() <= AALimits::MaxFuels &&
		AALimits::InRange(MostWatts, 0.0, AALimits::MaxFireWatts) && AALimits::InRange(FlueShare, 0.0, AALimits::MaxFlueShare);
}

int32 FAABuildingTable::Add(const FAABuildingType& Type)
{
	if (!AASim::NameIsUsable(Type.Name) || Find(*Type.Name) >= 0 || Types.Num() >= AALimits::MaxBuildingTypes || !Type.Thresholds.IsUsable() || !Type.Fire.IsUsable() ||
		(Type.HeatMassKg != 0.0 && !AALimits::InRange(Type.HeatMassKg, AALimits::MinHeatMass, AALimits::MaxHeatMass)) ||
		Type.BufferBatches < 1 || Type.BufferBatches > AALimits::MaxBufferBatches)
	{
		return -1;
	}
	return Types.Add(Type);
}

int32 FAABuildingTable::Find(const TCHAR* Name) const
{
	for (int32 Index = 0; Index < Types.Num(); ++Index)
	{
		if (Types[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Index;
		}
	}
	return -1;
}

void FAABuildingTable::Serialize(FArchive& Ar, bool& bOutOk)
{
	SerializeThresholds(Ar, Defaults);
	int32 Count = Types.Num();
	Ar << TimeScale << Count;
	if (Ar.IsLoading())
	{
		Types.Reset();
		if (Ar.IsError() || !Defaults.IsUsable() || !AASim::TimeScaleIsUsable(TimeScale) || Count < 0 || Count > AALimits::MaxBuildingTypes || !AASim::CountFitsInArchive(Ar, Count, 76))
		{
			bOutOk = false;
			return;
		}
	}
	for (int32 Index = 0; Index < Count && bOutOk; ++Index)
	{
		FAABuildingType Type = Ar.IsLoading() ? FAABuildingType() : Types[Index];
		Ar << Type.Name;
		SerializeThresholds(Ar, Type.Thresholds);
		Ar << Type.BufferBatches << Type.HeatMassKg;
		SerializeFire(Ar, Type.Fire, bOutOk);
		if (Ar.IsLoading())
		{
			bOutOk = bOutOk && !Ar.IsError() && Add(Type) == Index;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Recipes
// ---------------------------------------------------------------------------------------------

double FAARecipeShare::Of(int32 Component) const
{
	for (const FAACompositionPart& Entry : Takes)
	{
		if (Entry.Component == Component)
		{
			return Entry.Fraction;
		}
	}
	return Default;
}

bool FAARecipeTable::LoadFromJsonString(const FString& Json, const FAAComponentTable& Components, const FAAItemTable& Items, const FAABuildingTable& Buildings, FString& OutError, double InTimeScale)
{
	Recipes.Reset();
	TimeScale = 1.0;
	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	if (!AASim::CheckScale(Root, InTimeScale, TEXT("recipes"), OutError))
	{
		return false;
	}
	double VentReal = 0.0;
	VentSpecificHeat = 10.0;
	if (Root.GetNumber(TEXT("vent_specific_heat"), VentReal))
	{
		VentSpecificHeat = VentReal / InTimeScale;
	}
	const FAAJsonValue* List = Root.Find(TEXT("recipes"));
	if (!AALimits::InRange(VentSpecificHeat, AALimits::MinItemSpecificHeat, AALimits::MaxItemSpecificHeat) ||
		List == nullptr || !List->IsArray() || List->Items.Num() == 0)
	{
		OutError = TEXT("recipes: 'recipes' must be a non-empty array and vent_specific_heat within limits");
		return false;
	}
	for (const FAAJsonValue& Entry : List->Items)
	{
		FAARecipe Recipe;
		FString Why;
		FString BuildingName;
		bool bOk = Entry.GetString(TEXT("name"), Recipe.Name) && Entry.GetString(TEXT("building"), BuildingName) &&
			Entry.GetNumber(TEXT("batch_seconds"), Recipe.BatchSeconds);
		Recipe.Building = Buildings.Find(*BuildingName);
		Entry.GetNumber(TEXT("heat"), Recipe.HeatJoules);
		Recipe.HeatJoules /= InTimeScale;
		Recipe.TMax = AALimits::MaxTemperature;
		if (const FAAJsonValue* Window = Entry.Find(TEXT("window")))
		{
			Window->GetNumber(TEXT("min"), Recipe.TMin);
			Window->GetNumber(TEXT("max"), Recipe.TMax);
		}
		const FAAJsonValue* Inputs = Entry.Find(TEXT("inputs"));
		const FAAJsonValue* Outputs = Entry.Find(TEXT("outputs"));
		bOk = bOk && Inputs != nullptr && Inputs->IsArray() && Outputs != nullptr && Outputs->IsArray();
		for (int32 Index = 0; bOk && Index < Inputs->Items.Num(); ++Index)
		{
			FAARecipeInput Input;
			FString ItemName;
			bOk = Inputs->Items[Index].GetString(TEXT("item"), ItemName) && Inputs->Items[Index].GetNumber(TEXT("amount"), Input.Amount);
			Input.Item = Items.Find(*ItemName);
			Recipe.Inputs.Add(Input);
		}
		for (int32 Index = 0; bOk && Index < Outputs->Items.Num(); ++Index)
		{
			FAARecipeOutput Output;
			FString ItemName;
			bOk = Outputs->Items[Index].GetString(TEXT("item"), ItemName) && Outputs->Items[Index].GetNumber(TEXT("amount"), Output.Amount) &&
				ReadShare(Outputs->Items[Index], Components, Output.Share, Why);
			Output.Item = Items.Find(*ItemName);
			Recipe.Outputs.Add(MoveTemp(Output));
		}
		if (const FAAJsonValue* Vent = Entry.Find(TEXT("vent")))
		{
			bOk = bOk && ReadShare(*Vent, Components, Recipe.Vent, Why);
		}
		if (const FAAJsonValue* Reactions = Entry.Find(TEXT("reactions")))
		{
			for (int32 Index = 0; bOk && Index < Reactions->Items.Num(); ++Index)
			{
				FAARecipeReaction Reaction;
				Reactions->Items[Index].GetNumber(TEXT("extent"), Reaction.Extent);
				bOk = ReadComponentMap(Reactions->Items[Index].Find(TEXT("from")), Components, Reaction.From, Why) &&
					ReadComponentMap(Reactions->Items[Index].Find(TEXT("to")), Components, Reaction.To, Why);
				Recipe.Reactions.Add(MoveTemp(Reaction));
			}
		}
		if (bOk && Recipe.Building >= 0 && !FitsBuilding(Recipe, Buildings[Recipe.Building]))
		{
			bOk = false;
			Why = Buildings[Recipe.Building].Fire.HasHearth() ? TEXT("A building with a hearth needs a 'window' with 'min' and 'max': its fire aims at the middle.") : TEXT("A building with a fire and no hearth makes nothing.");
		}
		if (!bOk || Add(Recipe, Components.Num(), Items.Num(), Buildings.Num()) < 0)
		{
			OutError = FString::Printf(TEXT("recipes: entry %d ('%s') is not usable (see FAARecipeTable::Add for the rules). %s"), Recipes.Num(), *Recipe.Name, *Why);
			Recipes.Reset();
			return false;
		}
	}
	TimeScale = InTimeScale;
	return true;
}

bool FAARecipeTable::LoadFromFile(const FString& Path, const FAAComponentTable& Components, const FAAItemTable& Items, const FAABuildingTable& Buildings, FString& OutError)
{
	FString Text;
	double Scale = 1.0;
	if (!AASim::LoadTimeScale(Scale, OutError) || !LoadText(Path, Text, OutError))
	{
		return false;
	}
	if (!LoadFromJsonString(Text, Components, Items, Buildings, OutError, Scale))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}

bool FAARecipeTable::LoadDefault(const FAAComponentTable& Components, const FAAItemTable& Items, const FAABuildingTable& Buildings, FString& OutError)
{
	return LoadFromFile(FPaths::Combine(AASim::GetDataDir(), TEXT("recipes.json")), Components, Items, Buildings, OutError);
}

int32 FAARecipeTable::Add(const FAARecipe& Recipe, int32 NumComponents, int32 NumItems, int32 NumBuildings)
{
	const auto ShareOk = [NumComponents](const FAARecipeShare& Share)
	{
		if (!AALimits::InRange(Share.Default, 0.0, 1.0) || Share.Takes.Num() > NumComponents)
		{
			return false;
		}
		for (int32 Index = 0; Index < Share.Takes.Num(); ++Index)
		{
			const FAACompositionPart& Entry = Share.Takes[Index];
			if (Entry.Component < 0 || Entry.Component >= NumComponents || !AALimits::InRange(Entry.Fraction, 0.0, 1.0))
			{
				return false;
			}
			for (int32 Other = 0; Other < Index; ++Other)
			{
				if (Share.Takes[Other].Component == Entry.Component)
				{
					return false;
				}
			}
		}
		return true;
	};

	if (!AASim::NameIsUsable(Recipe.Name) || Find(*Recipe.Name) >= 0 || Recipes.Num() >= AALimits::MaxRecipes ||
		Recipe.Building < 0 || Recipe.Building >= NumBuildings ||
		Recipe.Inputs.Num() < 1 || Recipe.Inputs.Num() > AALimits::MaxRecipeParts ||
		Recipe.Outputs.Num() < 1 || Recipe.Outputs.Num() > AALimits::MaxRecipeParts || Recipe.Reactions.Num() > AALimits::MaxRecipeParts ||
		!AALimits::InRange(Recipe.BatchSeconds, AALimits::MinBatchSeconds, AALimits::MaxBatchSeconds) ||
		!AALimits::InRange(Recipe.TMin, 0.0, AALimits::MaxTemperature) || !AALimits::InRange(Recipe.TMax, Recipe.TMin, AALimits::MaxTemperature) ||
		!AALimits::InRange(Recipe.HeatJoules, -AALimits::MaxBatchJoules, AALimits::MaxBatchJoules) || !ShareOk(Recipe.Vent))
	{
		return -1;
	}
	for (int32 Index = 0; Index < Recipe.Inputs.Num(); ++Index)
	{
		const FAARecipeInput& Input = Recipe.Inputs[Index];
		if (Input.Item < 0 || Input.Item >= NumItems || !AALimits::InRange(Input.Amount, AALimits::MinBatchAmount, AALimits::MaxBatchAmount))
		{
			return -1;
		}
		for (int32 Other = 0; Other < Index; ++Other)
		{
			if (Recipe.Inputs[Other].Item == Input.Item)
			{
				return -1;  // an item is offered to a machine by what it is, so it can fill only one input
			}
		}
	}
	int32 RestTakers = Recipe.Vent.bRest ? 1 : 0;
	for (const FAARecipeOutput& Output : Recipe.Outputs)
	{
		if (Output.Item < 0 || Output.Item >= NumItems || !AALimits::InRange(Output.Amount, AALimits::MinBatchAmount, AALimits::MaxBatchAmount) || !ShareOk(Output.Share))
		{
			return -1;
		}
		RestTakers += Output.Share.bRest ? 1 : 0;
	}
	if (RestTakers != 1)
	{
		return -1;
	}
	// No component may be shared out more than once over: for the components named anywhere, and
	// for one that is named nowhere (it gets every taker's default).
	TArray<int32> Named;
	Named.Add(-1);
	const auto Collect = [&Named](const FAARecipeShare& Share)
	{
		for (const FAACompositionPart& Entry : Share.Takes)
		{
			Named.AddUnique(Entry.Component);
		}
	};
	Collect(Recipe.Vent);
	for (const FAARecipeOutput& Output : Recipe.Outputs)
	{
		Collect(Output.Share);
	}
	for (const int32 Component : Named)
	{
		double Sum = Recipe.Vent.bRest ? 0.0 : Recipe.Vent.Of(Component);
		for (const FAARecipeOutput& Output : Recipe.Outputs)
		{
			Sum += Output.Share.bRest ? 0.0 : Output.Share.Of(Component);
		}
		if (Sum > 1.0 + 1.0e-12)
		{
			return -1;
		}
	}
	for (const FAARecipeReaction& Reaction : Recipe.Reactions)
	{
		double FromTotal = 0.0;
		double ToTotal = 0.0;
		if (!AALimits::InRange(Reaction.Extent, 0.0, 1.0) || Reaction.From.Num() < 1 || Reaction.To.Num() < 1 ||
			Reaction.From.Num() > NumComponents || Reaction.To.Num() > NumComponents)
		{
			return -1;
		}
		for (const FAACompositionPart& Entry : Reaction.From)
		{
			if (Entry.Component < 0 || Entry.Component >= NumComponents || !(Entry.Fraction > 0.0) || !FMath::IsFinite(Entry.Fraction))
			{
				return -1;
			}
			FromTotal += Entry.Fraction;
		}
		for (const FAACompositionPart& Entry : Reaction.To)
		{
			if (Entry.Component < 0 || Entry.Component >= NumComponents || !(Entry.Fraction > 0.0) || !FMath::IsFinite(Entry.Fraction))
			{
				return -1;
			}
			ToTotal += Entry.Fraction;
		}
		if (!FMath::IsFinite(FromTotal) || !FMath::IsFinite(ToTotal) || FMath::Abs(FromTotal - ToTotal) > 1.0e-4 * FromTotal)
		{
			return -1;  // the two sides of a reaction must weigh the same
		}
	}
	return Recipes.Add(Recipe);
}

int32 FAARecipeTable::Find(const TCHAR* Name) const
{
	for (int32 Index = 0; Index < Recipes.Num(); ++Index)
	{
		if (Recipes[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Index;
		}
	}
	return -1;
}

bool FAARecipeTable::FitsBuilding(const FAARecipe& Recipe, const FAABuildingType& Building)
{
	return !Building.Fire.Exists() || (Building.Fire.HasHearth() && Recipe.TMin > 0.0 && Recipe.TMax < AALimits::MaxTemperature);
}

TArray<int32> FAARecipeTable::FindByBuilding(int32 Building) const
{
	TArray<int32> Result;
	for (int32 Index = 0; Index < Recipes.Num(); ++Index)
	{
		if (Recipes[Index].Building == Building)
		{
			Result.Add(Index);
		}
	}
	return Result;
}

bool FAARecipeTable::RunBatch(const FAARecipe& Recipe, const FAAItemTable& Items, TConstArrayView<FAALot> InputLots, FAABatchResult& Out)
{
	Out = FAABatchResult();
	if (InputLots.Num() != Recipe.Inputs.Num())
	{
		return false;
	}

	// Everything that goes in, as kilograms of each component.
	FMassList Pool;
	for (int32 Index = 0; Index < InputLots.Num(); ++Index)
	{
		const FAALot& Lot = InputLots[Index];
		if (Lot.Item != Recipe.Inputs[Index].Item || Lot.Item < 0 || Lot.Item >= Items.Num() || !AALots::IsValid(Lot) || !(Lot.Quantity > 0.0))
		{
			return false;
		}
		const double Mass = Items[Lot.Item].MassOf(Lot.Quantity);
		Out.MassIn += Mass;
		for (const FAACompositionPart& Part : Lot.Composition.Parts)
		{
			AddMass(Pool, Part.Component, Mass * Part.Fraction);
		}
	}

	// Reactions, in order. Each uses up some components and makes the same mass of others.
	FMassList Away;
	FMassList Into;
	for (const FAARecipeReaction& Reaction : Recipe.Reactions)
	{
		double Units = TNumericLimits<double>::Max();
		double ToTotal = 0.0;
		for (const FAACompositionPart& Entry : Reaction.From)
		{
			Units = FMath::Min(Units, MassOf(Pool, Entry.Component) / Entry.Fraction);
		}
		for (const FAACompositionPart& Entry : Reaction.To)
		{
			ToTotal += Entry.Fraction;
		}
		Units *= Reaction.Extent;
		if (!(Units > 0.0) || !FMath::IsFinite(Units) || !(ToTotal > 0.0))
		{
			continue;
		}
		double Used = 0.0;
		for (const FAACompositionPart& Entry : Reaction.From)
		{
			const double Kilograms = FMath::Min(Units * Entry.Fraction, MassOf(Pool, Entry.Component));
			AddMass(Pool, Entry.Component, -Kilograms);
			AddMass(Away, Entry.Component, Kilograms);
			Used += Kilograms;
		}
		for (const FAACompositionPart& Entry : Reaction.To)
		{
			const double Kilograms = Used * (Entry.Fraction / ToTotal);
			AddMass(Pool, Entry.Component, Kilograms);
			AddMass(Into, Entry.Component, Kilograms);
		}
	}

	// Share out what is there. The taker of the rest gets what the others leave of every component.
	TArray<FMassList, TInlineAllocator<4>> Amounts;
	Amounts.SetNum(Recipe.Outputs.Num());
	FMassList Vented;
	for (const FAACompositionPart& Part : Pool)
	{
		if (!(Part.Fraction > 0.0))
		{
			continue;
		}
		double Given = 0.0;
		for (int32 Index = 0; Index < Recipe.Outputs.Num(); ++Index)
		{
			const FAARecipeShare& Share = Recipe.Outputs[Index].Share;
			if (!Share.bRest)
			{
				const double Kilograms = Part.Fraction * Share.Of(Part.Component);
				AddMass(Amounts[Index], Part.Component, Kilograms);
				Given += Kilograms;
			}
		}
		if (!Recipe.Vent.bRest)
		{
			const double Kilograms = Part.Fraction * Recipe.Vent.Of(Part.Component);
			AddMass(Vented, Part.Component, Kilograms);
			Given += Kilograms;
		}
		const double Rest = FMath::Max(Part.Fraction - Given, 0.0);
		if (Recipe.Vent.bRest)
		{
			AddMass(Vented, Part.Component, Rest);
		}
		for (int32 Index = 0; Index < Recipe.Outputs.Num(); ++Index)
		{
			if (Recipe.Outputs[Index].Share.bRest)
			{
				AddMass(Amounts[Index], Part.Component, Rest);
			}
		}
	}

	Out.Outputs.SetNum(Recipe.Outputs.Num());
	for (int32 Index = 0; Index < Recipe.Outputs.Num(); ++Index)
	{
		double Mass = 0.0;
		for (const FAACompositionPart& Part : Amounts[Index])
		{
			Mass += Part.Fraction;
		}
		FAALot& Lot = Out.Outputs[Index];
		Lot.Item = Recipe.Outputs[Index].Item;
		if (Mass > 0.0)
		{
			Lot.Composition = FAAComposition::Make(Amounts[Index]);
			Lot.Quantity = Items[Lot.Item].QuantityOfMass(Mass);
			Out.MassOut += Mass;
		}
	}
	for (const FAACompositionPart& Part : Vented)
	{
		if (Part.Fraction > 0.0)
		{
			Out.Vented.Add(Part);
			Out.MassVented += Part.Fraction;
		}
	}
	Out.ReactedAway.Append(Away.GetData(), Away.Num());
	Out.ReactedInto.Append(Into.GetData(), Into.Num());
	return true;
}

void FAARecipeTable::Serialize(FArchive& Ar, int32 NumComponents, int32 NumItems, int32 NumBuildings, bool& bOutOk)
{
	int32 Count = Recipes.Num();
	Ar << TimeScale << VentSpecificHeat << Count;
	if (Ar.IsLoading())
	{
		Recipes.Reset();
		if (Ar.IsError() || !AASim::TimeScaleIsUsable(TimeScale) || !AALimits::InRange(VentSpecificHeat, AALimits::MinItemSpecificHeat, AALimits::MaxItemSpecificHeat) ||
			Count < 0 || Count > AALimits::MaxRecipes || !AASim::CountFitsInArchive(Ar, Count, 60))
		{
			bOutOk = false;
			return;
		}
	}
	const auto ListCount = [&Ar, &bOutOk](int32 Num, int32 MinBytes)
	{
		int32 Read = Num;
		Ar << Read;
		if (Ar.IsLoading() && (Ar.IsError() || Read < 0 || Read > AALimits::MaxRecipeParts || !AASim::CountFitsInArchive(Ar, Read, MinBytes)))
		{
			bOutOk = false;
			Read = 0;
		}
		return Read;
	};
	for (int32 Index = 0; Index < Count && bOutOk; ++Index)
	{
		FAARecipe Recipe = Ar.IsLoading() ? FAARecipe() : Recipes[Index];
		Ar << Recipe.Name << Recipe.Building << Recipe.TMin << Recipe.TMax << Recipe.BatchSeconds << Recipe.HeatJoules;
		Recipe.Inputs.SetNum(ListCount(Recipe.Inputs.Num(), 12));
		for (FAARecipeInput& Input : Recipe.Inputs)
		{
			Ar << Input.Item << Input.Amount;
		}
		Recipe.Reactions.SetNum(ListCount(Recipe.Reactions.Num(), 16));
		for (FAARecipeReaction& Reaction : Recipe.Reactions)
		{
			Ar << Reaction.Extent;
			SerializeParts(Ar, Reaction.From, bOutOk);
			SerializeParts(Ar, Reaction.To, bOutOk);
		}
		Recipe.Outputs.SetNum(ListCount(Recipe.Outputs.Num(), 25));
		for (FAARecipeOutput& Output : Recipe.Outputs)
		{
			Ar << Output.Item << Output.Amount;
			SerializeShare(Ar, Output.Share, bOutOk);
		}
		SerializeShare(Ar, Recipe.Vent, bOutOk);
		if (Ar.IsLoading())
		{
			bOutOk = bOutOk && !Ar.IsError() && Add(Recipe, NumComponents, NumItems, NumBuildings) == Index;
		}
	}
}
