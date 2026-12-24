#pragma once

#include "CoreMinimal.h"
#include "AASimBelt.h"
#include "AASimHeat.h"
#include "AASimJson.h"
#include "AASimLot.h"
#include "AASimProcess.h"
#include "AASimScenarios.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace AASimTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	/** Loads Data/materials.json as the game does; reports a test error and returns false if that fails. */
	inline bool LoadMaterials(FAutomationTestBase& Test, FAAMaterialTable& Table)
	{
		FString Error;
		if (!Table.LoadDefault(Error))
		{
			Test.AddError(FString::Printf(TEXT("Data/materials.json did not load: %s"), *Error));
			return false;
		}
		return true;
	}

	/** The factor on what stores heat in the fast tables below: a hundredth. */
	constexpr double FastTimeScale = 100.0;

	/**
	 * The materials of Data/materials.json in which heat moves 10,000 times faster than in the real
	 * ones: 100 times the conductivity and a hundredth of the specific and latent heats. These were the
	 * game's numbers until spec 004 (A1), to the bit, and the tests of the solver itself were written
	 * for them: substeps, stability, hysteresis, melting, heat that crosses chunks within a short run.
	 * With the game's own numbers next to nothing would move in those tests.
	 */
	inline bool LoadFastMaterials(FAAMaterialTable& Table, FString& OutError)
	{
		FAAJsonValue Root;
		if (!AASim::LoadJsonFile(FPaths::Combine(AASim::GetDataDir(), TEXT("materials.json")), Root, OutError))
		{
			return false;
		}
		constexpr double HeatScale = 0.01;
		constexpr double ConductivityScale = 100.0;
		Table = FAAMaterialTable();
		const FAAJsonValue* List = Root.Find(TEXT("materials"));
		bool bOk = List != nullptr && List->Items.Num() > 0;
		for (int32 Index = 0; bOk && Index < List->Items.Num(); ++Index)
		{
			const FAAJsonValue& Entry = List->Items[Index];
			FAAMaterial Material;
			double Density = 0.0, SpecificHeat = 0.0, Conductivity = 0.0, MeltingPoint = 0.0, LatentHeat = 0.0;
			bOk = Entry.GetString(TEXT("name"), Material.Name) && Entry.GetNumber(TEXT("density"), Density) && Entry.GetNumber(TEXT("specificHeat"), SpecificHeat) &&
				Entry.GetNumber(TEXT("conductivity"), Conductivity) && Entry.GetBool(TEXT("isSolid"), Material.bIsSolid);
			Material.Density = static_cast<float>(Density);
			Material.SpecificHeat = static_cast<float>(SpecificHeat * HeatScale);
			Material.Conductivity = static_cast<float>(Conductivity * ConductivityScale);
			if (Entry.GetNumber(TEXT("meltingPoint"), MeltingPoint))
			{
				double SolidSpecificHeat = SpecificHeat;
				Entry.GetNumber(TEXT("latentHeatFusion"), LatentHeat);
				Entry.GetNumber(TEXT("solidSpecificHeat"), SolidSpecificHeat);
				Material.MeltingPoint = static_cast<float>(MeltingPoint);
				Material.LatentHeatFusion = static_cast<float>(LatentHeat * HeatScale);
				Material.SolidSpecificHeat = static_cast<float>(SolidSpecificHeat * HeatScale);
			}
			bOk = bOk && Table.Add(Material) == Index;
		}
		Table.TimeScale = FastTimeScale;
		if (!bOk)
		{
			OutError = TEXT("Data/materials.json did not load");
		}
		return bOk;
	}

	inline bool LoadFastMaterials(FAutomationTestBase& Test, FAAMaterialTable& Table)
	{
		FString Error;
		if (!LoadFastMaterials(Table, Error))
		{
			Test.AddError(Error);
			return false;
		}
		return true;
	}

	/** The walls of Data/walls.json with 100 times their conductivity, to go with LoadFastMaterials. */
	inline bool LoadFastWalls(FAAWallTable& Table, FString& OutError)
	{
		FAAWallTable Data;
		if (!Data.LoadDefault(OutError))
		{
			return false;
		}
		Table = FAAWallTable();
		for (int32 Index = 0; Index < Data.Num(); ++Index)
		{
			FAAWallType Type = Data[Index];
			Type.Conductivity *= 100.0;
			Table.Add(Type);
		}
		Table.TimeScale = FastTimeScale;
		return Table.Num() == Data.Num();
	}

	/** The text of a file in Data/, for tables that are to be loaded with another time scale than the game's. */
	inline FString DataText(const TCHAR* Name)
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *FPaths::Combine(AASim::GetDataDir(), Name));
		return Text;
	}

	/** Fluids, items and recipes with the heat of the fast tables, for worlds that are built with LoadFastMaterials. */
	inline bool LoadFastFluids(FAAFluidTable& Table, FString& OutError)
	{
		return Table.LoadFromJsonString(DataText(TEXT("fluids.json")), OutError, nullptr, FastTimeScale);
	}
	inline bool LoadFastItems(FAAItemTable& Table, const FAAComponentTable& Components, FString& OutError)
	{
		return Table.LoadFromJsonString(DataText(TEXT("items.json")), Components, OutError, FastTimeScale);
	}
	/** The building types with hearths that hold as much less heat, to go with LoadFastRecipes. */
	inline bool LoadFastBuildings(FAABuildingTable& Table, FString& OutError)
	{
		return Table.LoadFromJsonString(DataText(TEXT("machines.json")), OutError, FastTimeScale);
	}
	inline bool LoadFastRecipes(FAARecipeTable& Table, const FAAComponentTable& Components, const FAAItemTable& Items, const FAABuildingTable& Buildings, FString& OutError)
	{
		return Table.LoadFromJsonString(DataText(TEXT("recipes.json")), Components, Items, Buildings, OutError, FastTimeScale);
	}

	/** Test settings: one thread and no sleeping, unless a test turns them on. */
	inline FAAHeatParams TestParams(float CellSize)
	{
		FAAHeatParams Params;
		Params.CellSize = CellSize;
		Params.bParallel = false;
		Params.bEnableSleeping = false;
		return Params;
	}

	/** The placeholder material machines are made of. */
	inline int32 Body(const FAAMaterialTable& Table)
	{
		return AAScenarios::FindMachineBody(Table);
	}

	/** A belt tier for tests of the belts themselves: it moves so many lots a minute, of any size and temperature. */
	inline FAABeltTier LotsPerMinute(double Lots, double SlotLength = 1.0)
	{
		FAABeltTier Tier;
		Tier.CrossSection = AALimits::MaxBeltCrossSection;
		Tier.Speed = Lots * SlotLength;
		Tier.MaxLotTemperature = AALimits::MaxTemperature;
		Tier.HeatUAPerMetre = 0.0;
		return Tier;
	}

	/** AALots::TryMerge where the merge must succeed: a refusal is a test error and gives A back. */
	inline FAALot MergeMust(FAutomationTestBase& Test, const FAALot& A, const FAALot& B)
	{
		FAALot Result = A;
		if (!AALots::TryMerge(A, B, Result))
		{
			Test.AddError(FString::Printf(TEXT("TryMerge refused lots of %g and %g"), A.Quantity, B.Quantity));
		}
		return Result;
	}

	/** The largest float that is not above Value. */
	inline float FloatAtMost(double Value)
	{
		float Result = static_cast<float>(Value);
		if (static_cast<double>(Result) > Value)
		{
			Result = std::nextafter(Result, 0.0f);
		}
		return Result;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
