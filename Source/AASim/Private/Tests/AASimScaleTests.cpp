#include "AASimFluid.h"
#include "AASimHeat.h"
#include "AASimJson.h"
#include "AASimProcess.h"
#include "AASimTestCommon.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// Spec 004, A1: one number (Data/scale.json) puts heat on the game's clock. What stores heat is
// divided by it, conductivities and walls stay real.

namespace
{
	using namespace AASimTests;
}

/** Every table that holds a specific, latent or recipe heat divides it by the one number; nothing else is scaled. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAScaleOneNumberTest, "AASim.Scale.OneNumber", AASimTests::Flags)
bool FAAScaleOneNumberTest::RunTest(const FString& Parameters)
{
	double Time = 0.0;
	FString Error;
	if (!TestTrue(TEXT("Data/scale.json loads"), AASim::LoadTimeScale(Time, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("A day passes in 40 real minutes: heat runs 36 times faster"), Time, 36.0);

	FAAMaterialTable Materials;
	FAAWallTable Walls;
	FAAFluidTable Fluids;
	FAAComponentTable Components;
	FAAItemTable Items;
	FAABuildingTable Buildings;
	FAARecipeTable Recipes;
	if (!TestTrue(TEXT("The data files load"), Materials.LoadDefault(Error) && Walls.LoadDefault(Error) && Fluids.LoadDefault(Error) && Components.LoadDefault(Error) &&
		Items.LoadDefault(Components, Error) && Buildings.LoadDefault(Error) && Recipes.LoadDefault(Components, Items, Buildings, Error)))
	{
		AddError(Error);
		return false;
	}
	TestTrue(TEXT("Every table says which scale it was loaded with"), Materials.TimeScale == Time && Walls.TimeScale == Time && Fluids.TimeScale == Time && Items.TimeScale == Time && Recipes.TimeScale == Time);

	const FAAMaterial& Air = Materials[Materials.Find(TEXT("air"))];
	const FAAMaterial& Water = Materials[Materials.Find(TEXT("water"))];
	TestEqual(TEXT("Air: 1005 / 36 J/(kg K)"), static_cast<double>(Air.SpecificHeat), 1005.0 / 36.0, 1.0e-5);
	TestEqual(TEXT("Air: density is not scaled"), Air.Density, 1.2f);
	TestEqual(TEXT("Air: conductivity is not scaled"), Air.Conductivity, 0.026f);
	TestEqual(TEXT("Ice: latent heat 334,000 / 36 J/kg"), static_cast<double>(Water.LatentHeatFusion), 334000.0 / 36.0, 1.0e-2);
	TestEqual(TEXT("Ice: specific heat 2,100 / 36 J/(kg K)"), static_cast<double>(Water.SolidSpecificHeat), 2100.0 / 36.0, 1.0e-4);
	TestEqual(TEXT("Brick wall: conductivity is not scaled"), Walls[Walls.Find(TEXT("brick"))].Conductivity, 0.70, 1.0e-12);
	const FAAFluid& Coolant = Fluids[Fluids.Find(TEXT("water"))];
	TestEqual(TEXT("Water in pipes: 4,186 / 36 J/(kg K)"), Coolant.SpecificHeat, 4186.0 / 36.0, 1.0e-9);
	TestEqual(TEXT("Water in pipes: heat of vaporisation 2,257,000 / 36 J/kg"), Coolant.LatentHeatVaporisation, 2257000.0 / 36.0, 1.0e-6);
	TestEqual(TEXT("Timber: 1,700 / 36 J/(kg K)"), Items[Items.Find(TEXT("timber"))].SpecificHeat, 1700.0 / 36.0, 1.0e-9);
	TestEqual(TEXT("A batch of bloom: 460 MJ / 36"), Recipes[Recipes.Find(TEXT("iron_bloom"))].HeatJoules, 4.6e8 / 36.0, 1.0e-3);
	TestEqual(TEXT("What leaves by the vent: 1,000 / 36 J/(kg K)"), Recipes.VentSpecificHeat, 1000.0 / 36.0, 1.0e-9);
	return true;
}

/** What is not a usable scale is refused, and so is a data file that still brings a scale of its own. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAScaleRefusedTest, "AASim.Scale.BadScalesAreRefused", AASimTests::Flags)
bool FAAScaleRefusedTest::RunTest(const FString& Parameters)
{
	FString Error;
	double Time = 7.0;
	const TCHAR* Bad[] = { TEXT(""), TEXT("null"), TEXT("36"), TEXT("[]"), TEXT("{}"), TEXT("{\"time\":\"36\"}"), TEXT("{\"time\":0}"), TEXT("{\"time\":-36}"),
		TEXT("{\"time\":1e-9}"), TEXT("{\"time\":1e9}"), TEXT("{\"time\":1e999}"), TEXT("{\"Time\"") };
	for (const TCHAR* Text : Bad)
	{
		Error.Reset();
		TestFalse(FString::Printf(TEXT("Refused as a scale: %s"), Text), AASim::ParseTimeScale(Text, Time, Error));
		TestTrue(FString::Printf(TEXT("...with a reason: %s"), Text), !Error.IsEmpty());
		TestEqual(FString::Printf(TEXT("...and the old number is left alone: %s"), Text), Time, 7.0);
	}
	TestTrue(TEXT("A good one is taken"), AASim::ParseTimeScale(TEXT("{ \"time\": 72 }"), Time, Error) && Time == 72.0);

	const FString Material = TEXT("{ \"materials\": [ { \"name\": \"a\", \"density\": 1, \"specificHeat\": 360, \"conductivity\": 2, \"isSolid\": true } ] }");
	const FString Stale = TEXT("{ \"scale\": { \"specificHeat\": 0.01 }, \"materials\": [ { \"name\": \"a\", \"density\": 1, \"specificHeat\": 360, \"conductivity\": 2, \"isSolid\": true } ] }");
	FAAMaterialTable Table;
	TestTrue(TEXT("Real values load"), Table.LoadFromJsonString(Material, Error, 36.0) && Table[0].SpecificHeat == 10.0f && Table[0].Conductivity == 2.0f && Table.TimeScale == 36.0);
	TestTrue(TEXT("Without a scale they stay real"), Table.LoadFromJsonString(Material, Error) && Table[0].SpecificHeat == 360.0f && Table.TimeScale == 1.0);
	TestFalse(TEXT("Materials with a scale block of their own are refused"), Table.LoadFromJsonString(Stale, Error, 36.0));
	TestEqual(TEXT("...and leave the table empty"), Table.Num(), 0);
	for (const double Unusable : { 0.0, -1.0, 1.0e-9, 1.0e12, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN() })
	{
		TestFalse(FString::Printf(TEXT("Materials are refused with a time scale of %g"), Unusable), Table.LoadFromJsonString(Material, Error, Unusable));
	}

	FAAWallTable Walls;
	TestFalse(TEXT("Walls with a scale block are refused"), Walls.LoadFromJsonString(TEXT("{ \"scale\": { \"conductivity\": 100 }, \"walls\": [ { \"name\": \"x\", \"thickness\": 0.1, \"conductivity\": 1 } ] }"), Error, 36.0));
	FAAComponentTable Components;
	FAAItemTable Items;
	FAABuildingTable Buildings;
	FAARecipeTable Recipes;
	FAAFluidTable Fluids;
	TestTrue(TEXT("Components load"), Components.LoadDefault(Error) && Items.LoadDefault(Components, Error) && Buildings.LoadDefault(Error));
	TestFalse(TEXT("Fluids with a scale block are refused"), Fluids.LoadFromJsonString(TEXT("{ \"scale\": { \"specificHeat\": 0.01 }, \"fluids\": [ { \"name\": \"x\", \"density\": 1000, \"specificHeat\": 4000, \"composition\": { \"water\": 1 } } ] }"), Error, &Components, 36.0));
	FAAItemTable StaleItems;
	TestFalse(TEXT("Items with a scale block are refused"), StaleItems.LoadFromJsonString(TEXT("{ \"scale\": { \"specificHeat\": 0.01 }, \"items\": [ { \"name\": \"x\", \"kind\": \"bulk\", \"bulk_density\": 1000, \"specific_heat\": 900, \"composition\": { \"iron\": 1 } } ] }"), Components, Error, 36.0));
	TestFalse(TEXT("Recipes with a scale block are refused"), Recipes.LoadFromJsonString(TEXT("{ \"scale\": { \"heat\": 0.01 }, \"recipes\": [ { \"name\": \"x\" } ] }"), Components, Items, Buildings, Error, 36.0));
	TestTrue(TEXT("The reason names the file that holds the scale"), Error.Contains(TEXT("scale.json")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
