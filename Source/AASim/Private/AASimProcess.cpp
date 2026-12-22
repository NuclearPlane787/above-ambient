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

	FORCEINLINE void HashBytes(uint64& Hash, const void* Data, int64 NumBytes)
	{
		const uint8* Bytes = static_cast<const uint8*>(Data);
		for (int64 Index = 0; Index < NumBytes; ++Index)
		{
			Hash ^= Bytes[Index];
			Hash *= 1099511628211ull;
		}
	}

	bool IsMass(double Value)
	{
		return FMath::IsFinite(Value) && Value >= 0.0;
	}
}

// ---------------------------------------------------------------------------------------------
// Items
// ---------------------------------------------------------------------------------------------

bool FAAItemTable::LoadFromJsonString(const FString& Json, const FAAComponentTable& Components, FString& OutError)
{
	Items.Reset();
	SpecificHeatScale = 1.0;
	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	if (const FAAJsonValue* Scale = Root.IsObject() ? Root.Find(TEXT("scale")) : nullptr)
	{
		Scale->GetNumber(TEXT("specificHeat"), SpecificHeatScale);
	}
	if (!(SpecificHeatScale > 0.0) || !FMath::IsFinite(SpecificHeatScale))
	{
		OutError = TEXT("items: the specific heat scale must be positive");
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
		Item.SpecificHeat *= SpecificHeatScale;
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
			OutError = FString::Printf(TEXT("items: entry %d ('%s') is not usable: it needs a unique name, kind 'bulk' with bulk_density or 'part' with mass_per_piece and volume_per_piece, and a composition of known components. %s"),
				Items.Num(), *Item.Name, *Why);
			Items.Reset();
			return false;
		}
	}
	return true;
}

bool FAAItemTable::LoadFromFile(const FString& Path, const FAAComponentTable& Components, FString& OutError)
{
	FString Text;
	if (!LoadText(Path, Text, OutError))
	{
		return false;
	}
	if (!LoadFromJsonString(Text, Components, OutError))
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
	if (!bSizeOk || Item.Name.IsEmpty() || Find(*Item.Name) >= 0 || Items.Num() >= AALimits::MaxItems ||
		!AALimits::InRange(Item.SpecificHeat, AALimits::MinItemSpecificHeat, AALimits::MaxItemSpecificHeat) ||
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
	Ar << SpecificHeatScale << Count;
	if (Ar.IsLoading())
	{
		Items.Reset();
		if (Ar.IsError() || !(SpecificHeatScale > 0.0) || !FMath::IsFinite(SpecificHeatScale) || Count < 0 || Count > AALimits::MaxItems || !AASim::CountFitsInArchive(Ar, Count, 41))
		{
			bOutOk = false;
			return;
		}
	}
	for (int32 Index = 0; Index < Count && bOutOk; ++Index)
	{
		FAAItem Item = Ar.IsLoading() ? FAAItem() : Items[Index];
		uint8 Kind = static_cast<uint8>(Item.Kind);
		Ar << Item.Name << Kind << Item.BulkDensity << Item.MassPerPiece << Item.VolumePerPiece << Item.SpecificHeat;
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

bool FAABuildingTable::LoadFromJsonString(const FString& Json, FString& OutError)
{
	Types.Reset();
	if (!Defaults.LoadFromJsonString(Json, OutError))
	{
		return false;
	}
	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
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
		Entry.GetNumber(TEXT("idle_watts"), Type.IdleWatts);
		double Batches = Type.BufferBatches;
		Entry.GetNumber(TEXT("buffer_batches"), Batches);
		Type.BufferBatches = FMath::IsFinite(Batches) ? static_cast<int32>(FMath::Clamp(Batches, -1.0, 1.0e6)) : -1;
		if (!Entry.GetString(TEXT("name"), Type.Name) || Add(Type) < 0)
		{
			OutError = FString::Printf(TEXT("machines: type %d ('%s') is not usable: it needs a unique name, thresholds in order, idle_watts within limits and buffer_batches from 1 to %d"),
				Types.Num(), *Type.Name, AALimits::MaxBufferBatches);
			Types.Reset();
			return false;
		}
	}
	return true;
}

bool FAABuildingTable::LoadFromFile(const FString& Path, FString& OutError)
{
	FString Text;
	if (!LoadText(Path, Text, OutError))
	{
		return false;
	}
	if (!LoadFromJsonString(Text, OutError))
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

int32 FAABuildingTable::Add(const FAABuildingType& Type)
{
	if (Type.Name.IsEmpty() || Find(*Type.Name) >= 0 || Types.Num() >= AALimits::MaxBuildingTypes || !Type.Thresholds.IsUsable() ||
		!AALimits::InRange(Type.IdleWatts, -static_cast<double>(AALimits::MaxMachineWatts), AALimits::MaxMachineWatts) ||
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
	Ar << Count;
	if (Ar.IsLoading())
	{
		Types.Reset();
		if (Ar.IsError() || !Defaults.IsUsable() || Count < 0 || Count > AALimits::MaxBuildingTypes || !AASim::CountFitsInArchive(Ar, Count, 40))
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
		Ar << Type.IdleWatts << Type.BufferBatches;
		if (Ar.IsLoading())
		{
			bOutOk = !Ar.IsError() && Add(Type) == Index;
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

bool FAARecipeTable::LoadFromJsonString(const FString& Json, const FAAComponentTable& Components, const FAAItemTable& Items, const FAABuildingTable& Buildings, FString& OutError)
{
	Recipes.Reset();
	HeatScale = 1.0;
	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	if (const FAAJsonValue* Scale = Root.Find(TEXT("scale")))
	{
		Scale->GetNumber(TEXT("heat"), HeatScale);
	}
	double VentReal = 0.0;
	VentSpecificHeat = 10.0;
	if (Root.GetNumber(TEXT("vent_specific_heat"), VentReal))
	{
		VentSpecificHeat = VentReal * HeatScale;
	}
	const FAAJsonValue* List = Root.Find(TEXT("recipes"));
	if (!(HeatScale > 0.0) || !FMath::IsFinite(HeatScale) || !AALimits::InRange(VentSpecificHeat, AALimits::MinItemSpecificHeat, AALimits::MaxItemSpecificHeat) ||
		List == nullptr || !List->IsArray() || List->Items.Num() == 0)
	{
		OutError = TEXT("recipes: 'recipes' must be a non-empty array and the heat scale positive");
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
		Recipe.HeatJoules *= HeatScale;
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
		if (!bOk || Add(Recipe, Components.Num(), Items.Num(), Buildings.Num()) < 0)
		{
			OutError = FString::Printf(TEXT("recipes: entry %d ('%s') is not usable (see FAARecipeTable::Add for the rules). %s"), Recipes.Num(), *Recipe.Name, *Why);
			Recipes.Reset();
			return false;
		}
	}
	return true;
}

bool FAARecipeTable::LoadFromFile(const FString& Path, const FAAComponentTable& Components, const FAAItemTable& Items, const FAABuildingTable& Buildings, FString& OutError)
{
	FString Text;
	if (!LoadText(Path, Text, OutError))
	{
		return false;
	}
	if (!LoadFromJsonString(Text, Components, Items, Buildings, OutError))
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

	if (Recipe.Name.IsEmpty() || Find(*Recipe.Name) >= 0 || Recipes.Num() >= AALimits::MaxRecipes ||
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
	Ar << HeatScale << VentSpecificHeat << Count;
	if (Ar.IsLoading())
	{
		Recipes.Reset();
		if (Ar.IsError() || !(HeatScale > 0.0) || !FMath::IsFinite(HeatScale) || !AALimits::InRange(VentSpecificHeat, AALimits::MinItemSpecificHeat, AALimits::MaxItemSpecificHeat) ||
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

// ---------------------------------------------------------------------------------------------
// Process machines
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
	Checked.HeatScale = InRecipes.HeatScale;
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
	VentedByComponent.SetNumZeroed(NumComponents);
	return true;
}

void FAAProcessSystem::Reset()
{
	NumComponents = 0;
	Items = FAAItemTable();
	Buildings = FAABuildingTable();
	Recipes = FAARecipeTable();
	Machines.Reset();
	TotalMassIn = 0.0;
	TotalMassOut = 0.0;
	TotalMassVented = 0.0;
	TotalEnergyVented = 0.0;
	VentedByComponent.Reset();
}

int32 FAAProcessSystem::AddMachine(FAAHeatWorld& Heat, int32 Recipe, const FAACellBox& Box, int32 BodyMaterial)
{
	if (!IsInitialized() || Recipe < 0 || Recipe >= Recipes.Num() || Machines.Num() >= AALimits::MaxProcessMachines)
	{
		return -1;
	}
	const FAARecipe& R = Recipes[Recipe];
	const FAABuildingType& Type = Buildings[R.Building];
	const int32 HeatMachine = Heat.AddMachine(Box, static_cast<float>(Type.IdleWatts), Type.Thresholds, BodyMaterial);
	if (HeatMachine < 0)
	{
		return -1;
	}
	FAAProcessMachine Machine;
	Machine.Building = R.Building;
	Machine.Recipe = Recipe;
	Machine.HeatMachine = HeatMachine;
	Machine.Inputs.SetNum(R.Inputs.Num());
	Machine.Outputs.SetNum(R.Outputs.Num());
	for (int32 Index = 0; Index < R.Inputs.Num(); ++Index)
	{
		Machine.Inputs[Index].Item = R.Inputs[Index].Item;
	}
	for (int32 Index = 0; Index < R.Outputs.Num(); ++Index)
	{
		Machine.Outputs[Index].Item = R.Outputs[Index].Item;
	}
	return Machines.Add(MoveTemp(Machine));
}

double FAAProcessSystem::InputCapacity(const FAAProcessMachine& Machine, int32 InputIndex) const
{
	return Buildings[Machine.Building].BufferBatches * Recipes[Machine.Recipe].Inputs[InputIndex].Amount;
}

double FAAProcessSystem::OutputCapacity(const FAAProcessMachine& Machine, int32 OutputIndex) const
{
	return Buildings[Machine.Building].BufferBatches * Recipes[Machine.Recipe].Outputs[OutputIndex].Amount;
}

double FAAProcessSystem::GetInputRoom(int32 MachineIndex, int32 Item) const
{
	if (!Machines.IsValidIndex(MachineIndex))
	{
		return 0.0;
	}
	const FAAProcessMachine& Machine = Machines[MachineIndex];
	const FAARecipe& R = Recipes[Machine.Recipe];
	for (int32 Index = 0; Index < R.Inputs.Num(); ++Index)
	{
		if (R.Inputs[Index].Item == Item)
		{
			return FMath::Max(InputCapacity(Machine, Index) - Machine.Inputs[Index].Quantity, 0.0);
		}
	}
	return 0.0;
}

double FAAProcessSystem::OfferInput(int32 MachineIndex, FAALot& Lot)
{
	if (!Machines.IsValidIndex(MachineIndex) || Lot.Item < 0 || !AALots::IsValid(Lot, NumComponents) || !(Lot.Quantity > 0.0))
	{
		return 0.0;
	}
	FAAProcessMachine& Machine = Machines[MachineIndex];
	const FAARecipe& R = Recipes[Machine.Recipe];
	for (int32 Index = 0; Index < R.Inputs.Num(); ++Index)
	{
		if (R.Inputs[Index].Item != Lot.Item)
		{
			continue;
		}
		const double Take = FMath::Min(FMath::Max(InputCapacity(Machine, Index) - Machine.Inputs[Index].Quantity, 0.0), Lot.Quantity);
		if (!(Take > 0.0))
		{
			return 0.0;
		}
		FAALot Rest = Lot;
		const FAALot Part = AALots::Split(Rest, Take);  // its share of the heat comes with it
		if (!AALots::TryMerge(Machine.Inputs[Index], Part, Machine.Inputs[Index]))
		{
			return 0.0;
		}
		Machine.Inputs[Index].Item = Lot.Item;
		Lot = Rest;
		return Take;
	}
	return 0.0;
}

FAALot FAAProcessSystem::TakeOutput(int32 MachineIndex, int32 OutputIndex, double Quantity)
{
	if (!Machines.IsValidIndex(MachineIndex) || !Machines[MachineIndex].Outputs.IsValidIndex(OutputIndex))
	{
		return FAALot();
	}
	FAALot& Buffer = Machines[MachineIndex].Outputs[OutputIndex];
	FAALot Taken = AALots::Split(Buffer, Quantity);
	Taken.Item = Buffer.Item;
	return Taken;
}

bool FAAProcessSystem::FinishBatch(FAAProcessMachine& Machine, FAAHeatWorld& Heat)
{
	const FAARecipe& R = Recipes[Machine.Recipe];
	TArray<FAALot, TInlineAllocator<4>> Batch;
	double EnergyIn = 0.0;
	for (int32 Index = 0; Index < R.Inputs.Num(); ++Index)
	{
		FAALot Buffer = Machine.Inputs[Index];
		FAALot One = AALots::Split(Buffer, R.Inputs[Index].Amount);  // one batch's worth, with its share of the heat
		EnergyIn += One.Energy;
		Batch.Add(MoveTemp(One));
	}
	FAABatchResult Result;
	if (!FAARecipeTable::RunBatch(R, Items, Batch, Result))
	{
		return false;
	}
	// Products and vented gas leave the batch at the machine's temperature.
	const double Kelvin = Heat.GetMachine(Machine.HeatMachine).MeanTemperature;
	double EnergyOut = 0.0;
	for (FAALot& Lot : Result.Outputs)
	{
		Items.SetTemperature(Lot, Kelvin);
		EnergyOut += Lot.Energy;
	}
	const double VentEnergy = Result.MassVented * Recipes.VentSpecificHeat * FMath::Max(Kelvin, 0.0);
	// Room for every output, or nothing happens. A batch bigger than the whole buffer is let into an empty one.
	for (int32 Index = 0; Index < R.Outputs.Num(); ++Index)
	{
		const FAALot& Buffer = Machine.Outputs[Index];
		const double After = Buffer.Quantity + Result.Outputs[Index].Quantity;
		if ((Buffer.Quantity > 0.0 && After > OutputCapacity(Machine, Index) * (1.0 + 1.0e-12)) || !AALots::CanMerge(Buffer, Result.Outputs[Index]))
		{
			return false;
		}
	}
	for (int32 Index = 0; Index < R.Inputs.Num(); ++Index)
	{
		AALots::Split(Machine.Inputs[Index], R.Inputs[Index].Amount);
	}
	for (int32 Index = 0; Index < R.Outputs.Num(); ++Index)
	{
		AALots::TryMerge(Machine.Outputs[Index], Result.Outputs[Index], Machine.Outputs[Index]);  // cannot refuse: CanMerge said so
		Machine.Outputs[Index].Item = R.Outputs[Index].Item;
	}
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
	// Hot charging: what the inputs brought, less what the products and the vent carry off, goes into
	// (or, if negative, comes out of) the machine's cells. The cells' own limits (0 K, the highest
	// temperature) may keep them from taking all of it; the books count what they took.
	Machine.LotHeatJoules += Heat.AddMachineHeat(Machine.HeatMachine, EnergyIn - EnergyOut - VentEnergy);
	Machine.EnergyVented += VentEnergy;
	TotalEnergyVented += VentEnergy;
	++Machine.Batches;
	Machine.Progress = 0.0;
	return true;
}

void FAAProcessSystem::Step(float Dt, FAAHeatWorld& Heat)
{
	if (!(Dt > 0.0f) || !FMath::IsFinite(Dt))
	{
		return;
	}
	for (FAAProcessMachine& Machine : Machines)
	{
		if (Machine.HeatMachine < 0 || Machine.HeatMachine >= Heat.NumMachines())
		{
			Machine.State = EAAProcessState::Stopped;
			continue;
		}
		const FAAMachine& Body = Heat.GetMachine(Machine.HeatMachine);
		const FAARecipe& R = Recipes[Machine.Recipe];
		if (!Body.bEnabled || Body.State != EAAMachineState::Running || !(Body.Speed > 0.0f))
		{
			Machine.State = EAAProcessState::Stopped;
			continue;
		}
		const auto InputsReady = [&Machine, &R]()
		{
			for (int32 Index = 0; Index < R.Inputs.Num(); ++Index)
			{
				if (Machine.Inputs[Index].Quantity < R.Inputs[Index].Amount)
				{
					return false;
				}
			}
			return true;
		};
		if (!InputsReady())
		{
			Machine.State = EAAProcessState::WaitingForInput;
			continue;
		}
		const double Kelvin = Body.MeanTemperature;
		if (!(Kelvin >= R.TMin && Kelvin <= R.TMax))
		{
			Machine.State = EAAProcessState::OutsideWindow;
			continue;
		}
		if (Machine.Progress >= 1.0 && !FinishBatch(Machine, Heat))
		{
			Machine.State = EAAProcessState::OutputFull;
			continue;
		}

		// The batch moves on by dt x speed / batch time, and the recipe's heat with it.
		Machine.State = EAAProcessState::Running;
		double Remaining = static_cast<double>(Dt) * Body.Speed / R.BatchSeconds;
		for (int32 Guard = 0; Guard < AALimits::MaxBatchesPerStep && Remaining > 0.0 && InputsReady(); ++Guard)
		{
			const double ToEnd = 1.0 - Machine.Progress;
			const double Advance = FMath::Min(Remaining, ToEnd);
			Machine.Progress = Advance >= ToEnd ? 1.0 : Machine.Progress + Advance;
			Remaining -= Advance;
			if (R.HeatJoules != 0.0 && Advance > 0.0)
			{
				Machine.HeatJoules += Heat.AddMachineHeat(Machine.HeatMachine, R.HeatJoules * Advance);
			}
			if (Machine.Progress >= 1.0 && !FinishBatch(Machine, Heat))
			{
				Machine.State = EAAProcessState::OutputFull;
				break;
			}
		}
	}
}

double FAAProcessSystem::GetMassInBuffers() const
{
	double Total = 0.0;
	for (const FAAProcessMachine& Machine : Machines)
	{
		for (const FAALot& Lot : Machine.Inputs)
		{
			Total += Items.MassOf(Lot);
		}
		for (const FAALot& Lot : Machine.Outputs)
		{
			Total += Items.MassOf(Lot);
		}
	}
	return Total;
}

double FAAProcessSystem::GetEnergyInBuffers() const
{
	double Total = 0.0;
	for (const FAAProcessMachine& Machine : Machines)
	{
		for (const FAALot& Lot : Machine.Inputs)
		{
			Total += Lot.Energy;
		}
		for (const FAALot& Lot : Machine.Outputs)
		{
			Total += Lot.Energy;
		}
	}
	return Total;
}

uint64 FAAProcessSystem::ComputeStateHash() const
{
	uint64 Hash = 14695981039346656037ull;
	for (const FAAProcessMachine& Machine : Machines)
	{
		HashBytes(Hash, &Machine.Recipe, sizeof(int32));
		HashBytes(Hash, &Machine.HeatMachine, sizeof(int32));
		for (const FAALot& Lot : Machine.Inputs)
		{
			AALots::AppendHash(Lot, Hash);
		}
		for (const FAALot& Lot : Machine.Outputs)
		{
			AALots::AppendHash(Lot, Hash);
		}
		const uint8 State = static_cast<uint8>(Machine.State);
		HashBytes(Hash, &Machine.Progress, sizeof(double));
		HashBytes(Hash, &State, 1);
		HashBytes(Hash, &Machine.Batches, sizeof(int64));
		HashBytes(Hash, &Machine.MassIn, sizeof(double));
		HashBytes(Hash, &Machine.MassOut, sizeof(double));
		HashBytes(Hash, &Machine.MassVented, sizeof(double));
		HashBytes(Hash, &Machine.HeatJoules, sizeof(double));
		HashBytes(Hash, &Machine.LotHeatJoules, sizeof(double));
		HashBytes(Hash, &Machine.EnergyVented, sizeof(double));
	}
	HashBytes(Hash, &TotalMassIn, sizeof(double));
	HashBytes(Hash, &TotalMassOut, sizeof(double));
	HashBytes(Hash, &TotalMassVented, sizeof(double));
	HashBytes(Hash, &TotalEnergyVented, sizeof(double));
	HashBytes(Hash, VentedByComponent.GetData(), sizeof(double) * VentedByComponent.Num());
	return Hash;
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
	if (!bOk || Ar.IsError())
	{
		return Fail();
	}
	NumComponents = SavedComponents;

	Ar << TotalMassIn << TotalMassOut << TotalMassVented << TotalEnergyVented;
	if (bLoading)
	{
		if (Ar.IsError() || !IsMass(TotalMassIn) || !IsMass(TotalMassOut) || !IsMass(TotalMassVented) || !IsMass(TotalEnergyVented) || !AASim::CountFitsInArchive(Ar, NumComponents, sizeof(double)))
		{
			return Fail();
		}
		VentedByComponent.SetNumZeroed(NumComponents);
	}
	Ar.Serialize(VentedByComponent.GetData(), sizeof(double) * VentedByComponent.Num());
	for (const double Vented : VentedByComponent)
	{
		if (bLoading && !IsMass(Vented))
		{
			return Fail();
		}
	}

	int32 Count = Machines.Num();
	Ar << Count;
	if (bLoading)
	{
		if (Ar.IsError() || Count < 0 || Count > AALimits::MaxProcessMachines || !AASim::CountFitsInArchive(Ar, Count, 61))
		{
			return Fail();
		}
		Machines.SetNum(Count);
	}
	for (FAAProcessMachine& Machine : Machines)
	{
		uint8 State = static_cast<uint8>(Machine.State);
		Ar << Machine.Building << Machine.Recipe << Machine.HeatMachine << Machine.Progress << State << Machine.Batches;
		Ar << Machine.MassIn << Machine.MassOut << Machine.MassVented << Machine.HeatJoules << Machine.LotHeatJoules << Machine.EnergyVented;
		if (bLoading)
		{
			if (Ar.IsError() || Machine.Recipe < 0 || Machine.Recipe >= Recipes.Num() || Machine.Building != Recipes[Machine.Recipe].Building ||
				Machine.HeatMachine < 0 || Machine.HeatMachine >= NumHeatMachines || !AALimits::InRange(Machine.Progress, 0.0, 1.0) ||
				State > static_cast<uint8>(EAAProcessState::Stopped) || Machine.Batches < 0 ||
				!IsMass(Machine.MassIn) || !IsMass(Machine.MassOut) || !IsMass(Machine.MassVented) || !FMath::IsFinite(Machine.HeatJoules) ||
				!FMath::IsFinite(Machine.LotHeatJoules) || !IsMass(Machine.EnergyVented))
			{
				return Fail();
			}
			Machine.State = static_cast<EAAProcessState>(State);
			Machine.Inputs.SetNum(Recipes[Machine.Recipe].Inputs.Num());
			Machine.Outputs.SetNum(Recipes[Machine.Recipe].Outputs.Num());
		}
		const FAARecipe& R = Recipes[Machine.Recipe];
		for (int32 Index = 0; Index < Machine.Inputs.Num(); ++Index)
		{
			AALots::Serialize(Ar, Machine.Inputs[Index]);
			if (bLoading && (Ar.IsError() || !AALots::IsValid(Machine.Inputs[Index], NumComponents) || Machine.Inputs[Index].Item != R.Inputs[Index].Item ||
				Machine.Inputs[Index].Quantity > InputCapacity(Machine, Index) * (1.0 + 1.0e-9)))
			{
				return Fail();
			}
		}
		for (int32 Index = 0; Index < Machine.Outputs.Num(); ++Index)
		{
			AALots::Serialize(Ar, Machine.Outputs[Index]);
			if (bLoading && (Ar.IsError() || !AALots::IsValid(Machine.Outputs[Index], NumComponents) || Machine.Outputs[Index].Item != R.Outputs[Index].Item))
			{
				return Fail();
			}
		}
	}
	return !Ar.IsError();
}
