#pragma once

#include "CoreMinimal.h"
#include "AASimHeat.h"
#include "AASimLot.h"
#include "AASimScenarios.h"
#include "Misc/AutomationTest.h"

#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace AASimTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	/** Loads Data/materials.json; reports a test error and returns false if that fails. */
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
