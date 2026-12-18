#include "AASimRunCommandlet.h"

#include "AASimWorld.h"
#include "AboveAmbient.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AASimRunCommandlet)

namespace
{
	constexpr int64 MaxTicksAllowed = 10000000;

	/** Nearest-rank percentile of an ascending-sorted, non-empty array. */
	double Percentile(const TArray<double>& Sorted, double Fraction)
	{
		const int32 Rank = FMath::Clamp(FMath::CeilToInt32(Fraction * Sorted.Num()), 1, Sorted.Num());
		return Sorted[Rank - 1];
	}
}

UAASimRunCommandlet::UAASimRunCommandlet()
{
	// IsEditor stays true (the default). With IsEditor = false, UE 5.9.0 asserts on GEditor while
	// loading StateTreeEditorModule (BlueprintEditorModule.cpp:215) before Main() is reached.
	IsClient = false;
	IsServer = false;
	LogToConsole = true;
}

int32 UAASimRunCommandlet::Main(const FString& Params)
{
	int64 Ticks = 0;
	FString OutPath;
	float Dt = 0.1f;
	double MaxSeconds = 300.0;

	FParse::Value(*Params, TEXT("Ticks="), Ticks);
	FParse::Value(*Params, TEXT("Out="), OutPath);
	FParse::Value(*Params, TEXT("Dt="), Dt);
	FParse::Value(*Params, TEXT("MaxSeconds="), MaxSeconds);

	if (Ticks < 1 || Ticks > MaxTicksAllowed)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: -Ticks must be 1..%lld (got %lld)."), MaxTicksAllowed, Ticks);
		return 1;
	}
	if (OutPath.IsEmpty())
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: -Out=<path> is required."));
		return 1;
	}
	if (!FMath::IsFinite(Dt) || Dt <= 0.0f)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: -Dt must be a positive number of seconds."));
		return 1;
	}
	MaxSeconds = FMath::Clamp(MaxSeconds, 1.0, 3600.0);
	OutPath = FPaths::ConvertRelativePathToFull(OutPath);

	TArray<double> StepMs;
	StepMs.Reserve(static_cast<int32>(Ticks));

	FAASimWorld World;
	const double SecondsPerCycle = FPlatformTime::GetSecondsPerCycle64();
	const uint64 RunStart = FPlatformTime::Cycles64();
	const uint64 Deadline = RunStart + static_cast<uint64>(MaxSeconds / SecondsPerCycle);
	bool bTimedOut = false;

	for (int64 Index = 0; Index < Ticks; ++Index)
	{
		const uint64 StepStart = FPlatformTime::Cycles64();
		if (StepStart > Deadline)
		{
			bTimedOut = true;
			break;
		}
		World.Step(Dt);
		const uint64 StepEnd = FPlatformTime::Cycles64();
		StepMs.Add(static_cast<double>(StepEnd - StepStart) * SecondsPerCycle * 1000.0);
	}

	const double WallMs = static_cast<double>(FPlatformTime::Cycles64() - RunStart) * SecondsPerCycle * 1000.0;

	const int32 TicksRun = StepMs.Num();
	double TotalMs = 0.0;
	for (const double Ms : StepMs)
	{
		TotalMs += Ms;
	}
	const double MeanMs = TicksRun > 0 ? TotalMs / TicksRun : 0.0;

	StepMs.Sort();
	const double P50Ms = TicksRun > 0 ? Percentile(StepMs, 0.50) : 0.0;
	const double P99Ms = TicksRun > 0 ? Percentile(StepMs, 0.99) : 0.0;
	const double MaxMs = TicksRun > 0 ? StepMs.Last() : 0.0;

	const bool bWorldAgrees = World.GetTickCount() == static_cast<uint64>(TicksRun);
	const bool bCompleted = !bTimedOut && TicksRun == Ticks && bWorldAgrees;

	// All values are numbers or booleans, so the JSON is written directly.
	FString Json;
	Json += TEXT("{\n");
	Json += FString::Printf(TEXT("  \"ticks\": %d,\n"), TicksRun);
	Json += FString::Printf(TEXT("  \"ticks_requested\": %lld,\n"), Ticks);
	Json += FString::Printf(TEXT("  \"completed\": %s,\n"), bCompleted ? TEXT("true") : TEXT("false"));
	Json += FString::Printf(TEXT("  \"dt_seconds\": %.9g,\n"), static_cast<double>(Dt));
	Json += FString::Printf(TEXT("  \"sim_seconds\": %.9g,\n"), World.GetSimTimeSeconds());
	Json += FString::Printf(TEXT("  \"total_ms\": %.9g,\n"), TotalMs);
	Json += FString::Printf(TEXT("  \"wall_ms\": %.9g,\n"), WallMs);
	Json += FString::Printf(TEXT("  \"mean_ms_per_tick\": %.9g,\n"), MeanMs);
	Json += FString::Printf(TEXT("  \"p50_ms_per_tick\": %.9g,\n"), P50Ms);
	Json += FString::Printf(TEXT("  \"p99_ms_per_tick\": %.9g,\n"), P99Ms);
	Json += FString::Printf(TEXT("  \"max_ms_per_tick\": %.9g\n"), MaxMs);
	Json += TEXT("}\n");

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutPath), true);
	if (!FFileHelper::SaveStringToFile(Json, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: could not write %s"), *OutPath);
		return 1;
	}

	UE_LOG(LogAboveAmbient, Display, TEXT("AASimRun: %d/%lld ticks, total %.3f ms, mean %.6f ms, p99 %.6f ms -> %s"),
		TicksRun, Ticks, TotalMs, MeanMs, P99Ms, *OutPath);

	if (!bCompleted)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: run did not complete (timed out: %s, world tick count: %llu)."),
			bTimedOut ? TEXT("yes") : TEXT("no"), World.GetTickCount());
		return 1;
	}
	return 0;
}
