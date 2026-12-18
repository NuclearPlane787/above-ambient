#include "AASimWorld.h"
#include "Misc/AutomationTest.h"

#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace AASimTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASimWorldStartsAtZeroTest, "AASim.World.StartsAtZero", AASimTests::Flags)
bool FAASimWorldStartsAtZeroTest::RunTest(const FString& Parameters)
{
	const FAASimWorld World;
	TestEqual(TEXT("Tick count of a new world"), World.GetTickCount(), static_cast<uint64>(0));
	TestEqual(TEXT("Sim time of a new world"), World.GetSimTimeSeconds(), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASimWorldStepAdvancesTickTest, "AASim.World.StepAdvancesTick", AASimTests::Flags)
bool FAASimWorldStepAdvancesTickTest::RunTest(const FString& Parameters)
{
	FAASimWorld World;

	World.Step(0.1f);
	TestEqual(TEXT("Tick count after one step"), World.GetTickCount(), static_cast<uint64>(1));

	for (int32 Index = 0; Index < 99; ++Index)
	{
		World.Step(0.1f);
	}
	TestEqual(TEXT("Tick count after 100 steps"), World.GetTickCount(), static_cast<uint64>(100));
	TestEqual(TEXT("Sim time after 100 steps of 0.1 s"), World.GetSimTimeSeconds(), 10.0, 1e-4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASimWorldZeroDtChangesNothingTest, "AASim.World.ZeroDtChangesNothing", AASimTests::Flags)
bool FAASimWorldZeroDtChangesNothingTest::RunTest(const FString& Parameters)
{
	FAASimWorld World;
	World.Step(0.1f);
	World.Step(0.1f);
	const uint64 TicksBefore = World.GetTickCount();
	const double TimeBefore = World.GetSimTimeSeconds();

	World.Step(0.0f);

	TestEqual(TEXT("Tick count after Step(0)"), World.GetTickCount(), TicksBefore);
	TestEqual(TEXT("Sim time after Step(0)"), World.GetSimTimeSeconds(), TimeBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASimWorldBadDtChangesNothingTest, "AASim.World.BadDtChangesNothing", AASimTests::Flags)
bool FAASimWorldBadDtChangesNothingTest::RunTest(const FString& Parameters)
{
	FAASimWorld World;
	World.Step(0.1f);
	const uint64 TicksBefore = World.GetTickCount();
	const double TimeBefore = World.GetSimTimeSeconds();

	World.Step(-0.1f);
	World.Step(std::numeric_limits<float>::quiet_NaN());
	World.Step(std::numeric_limits<float>::infinity());

	TestEqual(TEXT("Tick count after negative, NaN and infinite Dt"), World.GetTickCount(), TicksBefore);
	TestEqual(TEXT("Sim time after negative, NaN and infinite Dt"), World.GetSimTimeSeconds(), TimeBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASimWorldResetTest, "AASim.World.ResetReturnsToZero", AASimTests::Flags)
bool FAASimWorldResetTest::RunTest(const FString& Parameters)
{
	FAASimWorld World;
	World.Step(0.1f);
	World.Step(0.1f);

	World.Reset();

	TestEqual(TEXT("Tick count after Reset"), World.GetTickCount(), static_cast<uint64>(0));
	TestEqual(TEXT("Sim time after Reset"), World.GetSimTimeSeconds(), 0.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
