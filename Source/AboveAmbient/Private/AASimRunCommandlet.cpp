#include "AASimRunCommandlet.h"

#include "AASimBelt.h"
#include "AASimFluid.h"
#include "AASimHeat.h"
#include "AASimScenarios.h"
#include "AASimWorld.h"
#include "AboveAmbient.h"
#include "Async/TaskGraphInterfaces.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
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

	/** Collects "key": value pairs for one JSON object. Values are numbers, booleans or plain ASCII names. */
	struct FJsonFields
	{
		TArray<FString> Fields;

		void Number(const TCHAR* Key, double Value) { Fields.Add(FString::Printf(TEXT("\"%s\": %.9g"), Key, Value)); }
		void Integer(const TCHAR* Key, int64 Value) { Fields.Add(FString::Printf(TEXT("\"%s\": %lld"), Key, Value)); }
		void Bool(const TCHAR* Key, bool bValue) { Fields.Add(FString::Printf(TEXT("\"%s\": %s"), Key, bValue ? TEXT("true") : TEXT("false"))); }
		void Text(const TCHAR* Key, const FString& Value) { Fields.Add(FString::Printf(TEXT("\"%s\": \"%s\""), Key, *Value.ReplaceCharWithEscapedChar())); }

		FString ToString(const TCHAR* Indent) const
		{
			FString Out = TEXT("{\n");
			for (int32 Index = 0; Index < Fields.Num(); ++Index)
			{
				Out += FString::Printf(TEXT("%s  %s%s\n"), Indent, *Fields[Index], Index + 1 < Fields.Num() ? TEXT(",") : TEXT(""));
			}
			Out += FString::Printf(TEXT("%s}"), Indent);
			return Out;
		}
	};

	struct FRunSettings
	{
		int64 Ticks = 0;
		float Dt = 0.1f;
		double MaxSeconds = 120.0;
	};

	/** Steps something Ticks times, or until the time cap, and records how long each step took. */
	struct FTickTimer
	{
		TArray<double> StepMs;
		double TotalMs = 0.0;
		bool bTimedOut = false;

		template <typename StepFunc>
		void Run(const FRunSettings& Settings, StepFunc&& Step)
		{
			StepMs.Reserve(static_cast<int32>(FMath::Min<int64>(Settings.Ticks, 1 << 24)));
			const double SecondsPerCycle = FPlatformTime::GetSecondsPerCycle64();
			const uint64 RunStart = FPlatformTime::Cycles64();
			const uint64 Deadline = RunStart + static_cast<uint64>(Settings.MaxSeconds / SecondsPerCycle);
			for (int64 Index = 0; Index < Settings.Ticks; ++Index)
			{
				const uint64 StepStart = FPlatformTime::Cycles64();
				if (StepStart > Deadline)
				{
					bTimedOut = true;
					break;
				}
				Step();
				const double Ms = static_cast<double>(FPlatformTime::Cycles64() - StepStart) * SecondsPerCycle * 1000.0;
				StepMs.Add(Ms);
				TotalMs += Ms;
			}
		}

		void Write(FJsonFields& Json, const FRunSettings& Settings) const
		{
			TArray<double> Sorted = StepMs;
			Sorted.Sort();
			const int32 Count = Sorted.Num();
			Json.Integer(TEXT("ticks"), Count);
			Json.Integer(TEXT("ticks_requested"), Settings.Ticks);
			Json.Bool(TEXT("completed"), !bTimedOut && Count == Settings.Ticks);
			Json.Number(TEXT("total_ms"), TotalMs);
			Json.Number(TEXT("mean_ms_per_tick"), Count > 0 ? TotalMs / Count : 0.0);
			Json.Number(TEXT("p50_ms_per_tick"), Count > 0 ? Percentile(Sorted, 0.50) : 0.0);
			Json.Number(TEXT("p99_ms_per_tick"), Count > 0 ? Percentile(Sorted, 0.99) : 0.0);
			Json.Number(TEXT("max_ms_per_tick"), Count > 0 ? Sorted.Last() : 0.0);
		}

		bool Completed(const FRunSettings& Settings) const { return !bTimedOut && StepMs.Num() == Settings.Ticks; }
	};

	bool RunStub(const FRunSettings& Settings, FJsonFields& Json)
	{
		FAASimWorld World;
		FTickTimer Timer;
		Timer.Run(Settings, [&]() { World.Step(Settings.Dt); });
		Json.Text(TEXT("scenario"), TEXT("stub"));
		Timer.Write(Json, Settings);
		Json.Number(TEXT("sim_seconds"), World.GetSimTimeSeconds());
		return Timer.Completed(Settings) && World.GetTickCount() == static_cast<uint64>(Settings.Ticks);
	}

	void WriteMachineSummary(const FAAHeatWorld& World, FJsonFields& Json)
	{
		int32 FullSpeed = 0;
		int32 Slowed = 0;
		int32 Tripped = 0;
		int32 Frozen = 0;
		double Sum = 0.0;
		float Min = TNumericLimits<float>::Max();
		float Max = -TNumericLimits<float>::Max();
		for (int32 Index = 0; Index < World.NumMachines(); ++Index)
		{
			const FAAMachine& Machine = World.GetMachine(Index);
			if (Machine.State == EAAMachineState::Tripped)
			{
				++Tripped;
			}
			else if (Machine.State == EAAMachineState::Frozen)
			{
				++Frozen;
			}
			else if (Machine.Speed < 1.0f)
			{
				++Slowed;
			}
			else
			{
				++FullSpeed;
			}
			Sum += Machine.MeanTemperature;
			Min = FMath::Min(Min, Machine.MeanTemperature);
			Max = FMath::Max(Max, Machine.MeanTemperature);
		}
		const int32 Count = World.NumMachines();
		Json.Integer(TEXT("machines"), Count);
		Json.Integer(TEXT("machines_full_speed"), FullSpeed);
		Json.Integer(TEXT("machines_slowed"), Slowed);
		Json.Integer(TEXT("machines_tripped"), Tripped);
		Json.Integer(TEXT("machines_frozen"), Frozen);
		Json.Number(TEXT("machine_temp_min_k"), Count > 0 ? Min : 0.0);
		Json.Number(TEXT("machine_temp_mean_k"), Count > 0 ? Sum / Count : 0.0);
		Json.Number(TEXT("machine_temp_max_k"), Count > 0 ? Max : 0.0);
	}

	bool RunHeat(const FString& Scenario, const FAAMaterialTable& Materials, const FAAWallTable& Walls, float CellSize, bool bParallel, bool bSleep,
		const FRunSettings& Settings, FJsonFields& Json)
	{
		FAAHeatParams Params;
		Params.CellSize = CellSize;
		Params.bParallel = bParallel;
		Params.bEnableSleeping = bSleep;

		const uint64 MemoryBefore = FPlatformMemory::GetStats().UsedPhysical;
		const double BuildStart = FPlatformTime::Seconds();
		FAAHeatWorld World;
		FAAScenarioInfo Info;
		if (!AAScenarios::Build(Scenario, World, Materials, Walls, Params, &Info))
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: scenario '%s' did not build."), *Scenario);
			return false;
		}
		const double BuildMs = (FPlatformTime::Seconds() - BuildStart) * 1000.0;
		const uint64 MemoryAfter = FPlatformMemory::GetStats().UsedPhysical;

		int64 AwakeSum = 0;
		int32 AwakeMax = 0;
		FTickTimer Timer;
		Timer.Run(Settings, [&]()
		{
			World.Step(Settings.Dt);
			const int32 Awake = World.GetStats().NumAwake;
			AwakeSum += Awake;
			AwakeMax = FMath::Max(AwakeMax, Awake);
		});

		const FAAHeatStats Stats = World.GetStats();
		const int32 Ticks = Timer.StepMs.Num();
		Json.Text(TEXT("scenario"), Scenario);
		Json.Number(TEXT("cell_size_m"), CellSize);
		Json.Bool(TEXT("parallel"), bParallel);
		Json.Bool(TEXT("sleeping"), bSleep);
		Timer.Write(Json, Settings);
		Json.Number(TEXT("dt_seconds"), Settings.Dt);
		Json.Integer(TEXT("conduction_substeps"), Stats.Substeps);
		Json.Integer(TEXT("chunks"), Stats.NumChunks);
		Json.Integer(TEXT("cells"), Stats.NumCells);
		Json.Number(TEXT("chunks_awake_mean"), Ticks > 0 ? static_cast<double>(AwakeSum) / Ticks : 0.0);
		Json.Integer(TEXT("chunks_awake_max"), AwakeMax);
		Json.Integer(TEXT("chunks_awake_end"), Stats.NumAwake);
		Json.Integer(TEXT("chunks_asleep_end"), Stats.NumAsleep);
		Json.Number(TEXT("sim_memory_mb"), static_cast<double>(Stats.AllocatedBytes) / (1024.0 * 1024.0));
		Json.Integer(TEXT("bytes_per_cell"), FAAHeatWorld::GetBytesPerCell());
		Json.Integer(TEXT("wall_faces"), World.NumWallFaces());
		Json.Number(TEXT("process_memory_delta_mb"), (static_cast<double>(MemoryAfter) - static_cast<double>(MemoryBefore)) / (1024.0 * 1024.0));
		Json.Number(TEXT("build_ms"), BuildMs);
		WriteMachineSummary(World, Json);
		const FAAHeatProfile& Profile = World.GetProfile();
		const double PerTickMs = Profile.Steps > 0 ? 1000.0 / static_cast<double>(Profile.Steps) : 0.0;
		Json.Number(TEXT("phase_prepare_ms"), Profile.PrepareSeconds * PerTickMs);
		Json.Number(TEXT("phase_sources_ms"), Profile.SourcesSeconds * PerTickMs);
		Json.Number(TEXT("phase_conduction_ms"), Profile.ConductionSeconds * PerTickMs);
		Json.Number(TEXT("phase_buoyancy_loss_ms"), Profile.BuoyancySeconds * PerTickMs);
		Json.Number(TEXT("phase_machines_sleep_ms"), Profile.MachinesSeconds * PerTickMs);
		Json.Number(TEXT("energy_from_machines_j"), World.GetEnergyFromMachines());
		Json.Number(TEXT("energy_lost_to_ambient_j"), World.GetEnergyLostToAmbient());
		Json.Text(TEXT("state_hash"), FString::Printf(TEXT("%016llx"), World.ComputeStateHash()));

		UE_LOG(LogAboveAmbient, Display, TEXT("AASimRun: %s %.1f m %s: %d ticks, mean %.3f ms, awake %d/%d at end"),
			*Scenario, CellSize, bParallel ? TEXT("parallel") : TEXT("serial"), Ticks,
			Ticks > 0 ? Timer.TotalMs / Ticks : 0.0, Stats.NumAwake, Stats.NumChunks);
		return Timer.Completed(Settings);
	}

	/** `fluid`: 100 networks of 200 segments. Run once reusing steady solutions and once solving every tick. */
	bool RunFluid(const FAAFluidTable& Fluids, bool bCache, const FRunSettings& Settings, FJsonFields& Json)
	{
		const double BuildStart = FPlatformTime::Seconds();
		FAAFluidSystem System;
		if (!AAScenarios::BuildFluidBench(System, Fluids, 100))
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: the fluid scenario did not build."));
			return false;
		}
		System.SetSolveCacheEnabled(bCache);
		const double BuildMs = (FPlatformTime::Seconds() - BuildStart) * 1000.0;

		FTickTimer Timer;
		Timer.Run(Settings, [&]() { System.Step(Settings.Dt); });

		int32 Segments = 0;
		for (int32 Index = 0; Index < System.NumSegments(); ++Index)
		{
			Segments += System.IsSegment(Index) ? 1 : 0;
		}
		Json.Text(TEXT("scenario"), bCache ? TEXT("fluid") : TEXT("fluid-resolve"));
		Json.Bool(TEXT("solve_cache"), bCache);
		Timer.Write(Json, Settings);
		Json.Number(TEXT("dt_seconds"), Settings.Dt);
		Json.Integer(TEXT("networks"), System.NumNetworks());
		Json.Integer(TEXT("segments"), Segments);
		Json.Integer(TEXT("nodes"), System.NumNodes());
		Json.Integer(TEXT("network_solves"), System.GetSolveCount());
		Json.Integer(TEXT("network_solves_reused"), System.GetCacheHitCount());
		Json.Number(TEXT("volume_produced_m3"), System.GetVolumeProduced());
		Json.Number(TEXT("volume_consumed_m3"), System.GetVolumeConsumed());
		Json.Number(TEXT("build_ms"), BuildMs);
		Json.Text(TEXT("state_hash"), FString::Printf(TEXT("%016llx"), System.ComputeStateHash()));
		UE_LOG(LogAboveAmbient, Display, TEXT("AASimRun: fluid (%s): %d ticks, mean %.3f ms"),
			bCache ? TEXT("reusing steady solutions") : TEXT("solving every tick"), Timer.StepMs.Num(),
			Timer.StepMs.Num() > 0 ? Timer.TotalMs / Timer.StepMs.Num() : 0.0);
		return Timer.Completed(Settings);
	}

	/** `belt`: 10,000 belt segments carrying lots. Inputs are kept supplied and outputs emptied every tick. */
	bool RunBelt(const FRunSettings& Settings, FJsonFields& Json)
	{
		const double BuildStart = FPlatformTime::Seconds();
		FAABeltSystem System;
		if (!AAScenarios::BuildBeltBench(System, 200))
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: the belt scenario did not build."));
			return false;
		}
		const double BuildMs = (FPlatformTime::Seconds() - BuildStart) * 1000.0;

		// Placeholder lot: one unit of a three-part ore.
		FAALot Lot;
		Lot.Quantity = 1.0;
		const FAACompositionPart Parts[] = { { 1, 0.55 }, { 4, 0.35 }, { 5, 0.10 } };
		Lot.Composition = FAAComposition::Make(Parts);

		// Warm-up, not timed: 5 minutes of sim time, so that every line is carrying lots end to end.
		// Capped by count (3,000 ticks) and by the run's time cap.
		const int32 WarmupTicks = 3000;
		const double WarmupDeadline = FPlatformTime::Seconds() + Settings.MaxSeconds;
		int32 WarmupDone = 0;
		for (; WarmupDone < WarmupTicks && FPlatformTime::Seconds() < WarmupDeadline; ++WarmupDone)
		{
			AAScenarios::DriveBeltBench(System, Lot);
			System.Step(Settings.Dt);
		}
		const int64 DeliveredBefore = System.GetLotsPopped();

		int64 HeldSum = 0;
		FTickTimer Timer;
		Timer.Run(Settings, [&]()
		{
			AAScenarios::DriveBeltBench(System, Lot);
			System.Step(Settings.Dt);
			HeldSum += System.CountLotsHeld();
		});

		int32 Segments = 0;
		for (int32 Index = 0; Index < System.NumBelts(); ++Index)
		{
			Segments += System.IsBelt(Index) ? 1 : 0;
		}
		const int32 Ticks = Timer.StepMs.Num();
		Json.Text(TEXT("scenario"), TEXT("belt"));
		Timer.Write(Json, Settings);
		Json.Number(TEXT("dt_seconds"), Settings.Dt);
		Json.Integer(TEXT("segments"), Segments);
		Json.Integer(TEXT("nodes"), System.NumNodes());
		Json.Integer(TEXT("lots_pushed_total"), System.GetLotsPushed());
		Json.Integer(TEXT("warmup_ticks"), WarmupDone);
		Json.Integer(TEXT("lots_delivered"), System.GetLotsPopped() - DeliveredBefore);
		Json.Integer(TEXT("lots_on_belts_end"), System.CountLotsHeld());
		Json.Number(TEXT("lots_on_belts_mean"), Ticks > 0 ? static_cast<double>(HeldSum) / Ticks : 0.0);
		Json.Number(TEXT("build_ms"), BuildMs);
		Json.Text(TEXT("state_hash"), FString::Printf(TEXT("%016llx"), System.ComputeStateHash()));
		UE_LOG(LogAboveAmbient, Display, TEXT("AASimRun: belt: %d ticks, mean %.3f ms, %lld lots on belts at the end"),
			Ticks, Ticks > 0 ? Timer.TotalMs / Ticks : 0.0, System.CountLotsHeld());
		return Timer.Completed(Settings);
	}

	/** Dark blue (cold) through magenta and orange to pale yellow (hot). */
	FColor HeatColour(float Fraction)
	{
		static const float Stops[5][3] = {
			{ 8.0f, 8.0f, 48.0f }, { 40.0f, 70.0f, 200.0f }, { 200.0f, 40.0f, 150.0f }, { 255.0f, 140.0f, 0.0f }, { 255.0f, 255.0f, 200.0f } };
		const float Scaled = FMath::Clamp(Fraction, 0.0f, 1.0f) * 4.0f;
		const int32 Lower = FMath::Min(FMath::FloorToInt32(Scaled), 3);
		const float Blend = Scaled - static_cast<float>(Lower);
		const auto Channel = [&](int32 Index)
		{
			return static_cast<uint8>(FMath::RoundToInt32(FMath::Lerp(Stops[Lower][Index], Stops[Lower + 1][Index], Blend)));
		};
		return FColor(Channel(0), Channel(1), Channel(2), 255);
	}

	/**
	 * Runs the hall scenario for WarmupTicks and writes one horizontal slice (through the machines)
	 * as a PNG heat map, straight from the sim data. A colour bar along the bottom runs from
	 * ambient (left) to the machines' trip temperature (right).
	 */
	bool WriteHallHeatMap(const FAAMaterialTable& Materials, float CellSize, float Dt, int32 WarmupTicks, double MaxSeconds, const FString& Path, FJsonFields& Json)
	{
		FAAHeatParams Params;
		Params.CellSize = CellSize;
		FAAHeatWorld World;
		FAAScenarioInfo Info;
		if (!AAScenarios::BuildHall(World, Materials, Params, &Info))
		{
			return false;
		}
		const double Deadline = FPlatformTime::Seconds() + MaxSeconds;
		int32 Ticks = 0;
		for (; Ticks < WarmupTicks && FPlatformTime::Seconds() < Deadline; ++Ticks)
		{
			World.Step(Dt);
		}

		const int32 CellsX = Info.SizeCells.X;
		const int32 CellsY = Info.SizeCells.Y;
		TArray<float> Slice;
		World.CopySlice(Info.SliceZ, 0, 0, CellsX, CellsY, Slice);

		const float Cold = Params.AmbientTemperature;
		const float Hot = AAScenarios::MachineTTrip;
		const int32 Pixel = FMath::Max(512 / FMath::Max(CellsX, 1), 1);
		const int32 Width = CellsX * Pixel;
		const int32 BarHeight = 16;
		const int32 Height = CellsY * Pixel + BarHeight;

		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Width * Height);
		float SliceMin = TNumericLimits<float>::Max();
		float SliceMax = -TNumericLimits<float>::Max();
		for (int32 Y = 0; Y < CellsY; ++Y)
		{
			for (int32 X = 0; X < CellsX; ++X)
			{
				const float T = Slice[X + CellsX * Y];
				SliceMin = FMath::Min(SliceMin, T);
				SliceMax = FMath::Max(SliceMax, T);
				const FColor Colour = HeatColour((T - Cold) / (Hot - Cold));
				for (int32 Py = 0; Py < Pixel; ++Py)
				{
					// Image rows run downward; flip so +Y is up, as on a map.
					FColor* Row = Pixels.GetData() + Width * ((CellsY - 1 - Y) * Pixel + Py) + X * Pixel;
					for (int32 Px = 0; Px < Pixel; ++Px)
					{
						Row[Px] = Colour;
					}
				}
			}
		}
		for (int32 Py = 0; Py < BarHeight; ++Py)
		{
			FColor* Row = Pixels.GetData() + Width * (CellsY * Pixel + Py);
			for (int32 Px = 0; Px < Width; ++Px)
			{
				Row[Px] = Py < 2 ? FColor(0, 0, 0, 255) : HeatColour(static_cast<float>(Px) / static_cast<float>(Width - 1));
			}
		}

		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		if (Png.Num() == 0 || !FFileHelper::SaveArrayToFile(Png, *Path))
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: could not write heat map %s"), *Path);
			return false;
		}

		Json.Text(TEXT("scenario"), TEXT("hall-heatmap"));
		Json.Number(TEXT("cell_size_m"), CellSize);
		Json.Integer(TEXT("ticks"), Ticks);
		Json.Integer(TEXT("ticks_requested"), WarmupTicks);
		Json.Bool(TEXT("completed"), Ticks == WarmupTicks);
		Json.Number(TEXT("sim_seconds"), static_cast<double>(Ticks) * Dt);
		Json.Integer(TEXT("slice_z_cell"), Info.SliceZ);
		Json.Number(TEXT("slice_height_m"), (Info.SliceZ + 0.5) * CellSize);
		Json.Integer(TEXT("image_width"), Width);
		Json.Integer(TEXT("image_height"), Height);
		Json.Number(TEXT("colour_cold_k"), Cold);
		Json.Number(TEXT("colour_hot_k"), Hot);
		Json.Number(TEXT("slice_min_k"), SliceMin);
		Json.Number(TEXT("slice_max_k"), SliceMax);
		Json.Number(TEXT("air_mean_k"), World.GetMeanTemperature(FAACellBox(FIntVector(0, 0, 0), Info.SizeCells)));
		WriteMachineSummary(World, Json);
		UE_LOG(LogAboveAmbient, Display, TEXT("AASimRun: heat map %dx%d after %d ticks -> %s"), Width, Height, Ticks, *Path);
		return Ticks == WarmupTicks;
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
	FRunSettings Settings;
	FString OutPath;
	FString Scenario = TEXT("all");
	FString HeatMapPath;
	float CellSize = 0.0f;
	float HeatMapCell = 0.5f;
	int32 ParallelMode = 2;
	int32 SleepMode = 1;
	int32 HeatMapTicks = 3000;

	FParse::Value(*Params, TEXT("Ticks="), Settings.Ticks);
	FParse::Value(*Params, TEXT("Out="), OutPath);
	FParse::Value(*Params, TEXT("Dt="), Settings.Dt);
	FParse::Value(*Params, TEXT("MaxSeconds="), Settings.MaxSeconds);
	FParse::Value(*Params, TEXT("Scenario="), Scenario);
	FParse::Value(*Params, TEXT("CellSize="), CellSize);
	FParse::Value(*Params, TEXT("Parallel="), ParallelMode);
	FParse::Value(*Params, TEXT("Sleep="), SleepMode);
	FParse::Value(*Params, TEXT("HeatMap="), HeatMapPath);
	FParse::Value(*Params, TEXT("HeatMapTicks="), HeatMapTicks);
	FParse::Value(*Params, TEXT("HeatMapCell="), HeatMapCell);

	if (Settings.Ticks < 1 || Settings.Ticks > MaxTicksAllowed)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: -Ticks must be 1..%lld (got %lld)."), MaxTicksAllowed, Settings.Ticks);
		return 1;
	}
	if (OutPath.IsEmpty())
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: -Out=<path> is required."));
		return 1;
	}
	if (!FMath::IsFinite(Settings.Dt) || Settings.Dt <= 0.0f)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: -Dt must be a positive number of seconds."));
		return 1;
	}
	if (CellSize < 0.0f || HeatMapCell <= 0.0f || !FMath::IsFinite(CellSize) || !FMath::IsFinite(HeatMapCell))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: cell sizes must be positive."));
		return 1;
	}
	Settings.MaxSeconds = FMath::Clamp(Settings.MaxSeconds, 1.0, 3600.0);
	HeatMapTicks = FMath::Clamp(HeatMapTicks, 1, 100000);
	OutPath = FPaths::ConvertRelativePathToFull(OutPath);

	const bool bAll = Scenario.Equals(TEXT("all"), ESearchCase::IgnoreCase);
	const bool bKnown = bAll || Scenario.Equals(TEXT("stub"), ESearchCase::IgnoreCase) ||
		Scenario.Equals(TEXT("hall"), ESearchCase::IgnoreCase) || Scenario.Equals(TEXT("large"), ESearchCase::IgnoreCase) ||
		Scenario.Equals(TEXT("building"), ESearchCase::IgnoreCase) ||
		Scenario.Equals(TEXT("fluid"), ESearchCase::IgnoreCase) || Scenario.Equals(TEXT("belt"), ESearchCase::IgnoreCase);
	if (!bKnown)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: unknown -Scenario=%s."), *Scenario);
		return 1;
	}

	FAAMaterialTable Materials;
	FString Error;
	if (!Materials.LoadDefault(Error))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: %s"), *Error);
		return 1;
	}

	FAAWallTable Walls;
	if (!Walls.LoadDefault(Error))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: %s"), *Error);
		return 1;
	}

	TArray<FString> Runs;
	bool bAllCompleted = true;
	const auto Finish = [&](bool bCompleted, const FJsonFields& Json)
	{
		bAllCompleted &= bCompleted;
		Runs.Add(Json.ToString(TEXT("    ")));
	};

	if (Scenario.Equals(TEXT("stub"), ESearchCase::IgnoreCase))
	{
		FJsonFields Json;
		Finish(RunStub(Settings, Json), Json);
	}

	for (const TCHAR* Name : { TEXT("hall"), TEXT("large"), TEXT("building") })
	{
		if (!bAll && !Scenario.Equals(Name, ESearchCase::IgnoreCase))
		{
			continue;
		}
		for (const float Size : { 1.0f, 0.5f })
		{
			if (CellSize > 0.0f && CellSize != Size)
			{
				continue;
			}
			for (const int32 Parallel : { 0, 1 })
			{
				if (ParallelMode != 2 && ParallelMode != Parallel)
				{
					continue;
				}
				FJsonFields Json;
				Finish(RunHeat(Name, Materials, Walls, Size, Parallel != 0, SleepMode != 0, Settings, Json), Json);
			}
		}
	}

	if (bAll || Scenario.Equals(TEXT("fluid"), ESearchCase::IgnoreCase))
	{
		FAAFluidTable Fluids;
		if (!Fluids.LoadDefault(Error))
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: %s"), *Error);
			return 1;
		}
		for (const bool bCache : { true, false })
		{
			FJsonFields Json;
			Finish(RunFluid(Fluids, bCache, Settings, Json), Json);
		}
	}

	if (bAll || Scenario.Equals(TEXT("belt"), ESearchCase::IgnoreCase))
	{
		FJsonFields Json;
		Finish(RunBelt(Settings, Json), Json);
	}

	if (!HeatMapPath.IsEmpty())
	{
		FJsonFields Json;
		const bool bOk = WriteHallHeatMap(Materials, HeatMapCell, Settings.Dt, HeatMapTicks, Settings.MaxSeconds,
			FPaths::ConvertRelativePathToFull(HeatMapPath), Json);
		if (Json.Fields.Num() > 0)
		{
			Finish(bOk, Json);
		}
		else
		{
			bAllCompleted = false;
		}
	}

	FString Json = TEXT("{\n");
	Json += TEXT("  \"schema\": 2,\n");
	Json += FString::Printf(TEXT("  \"scenario\": \"%s\",\n"), *Scenario.ReplaceCharWithEscapedChar());
	Json += FString::Printf(TEXT("  \"completed\": %s,\n"), bAllCompleted ? TEXT("true") : TEXT("false"));
	Json += FString::Printf(TEXT("  \"dt_seconds\": %.9g,\n"), static_cast<double>(Settings.Dt));
	Json += FString::Printf(TEXT("  \"ticks_requested\": %lld,\n"), Settings.Ticks);
	Json += FString::Printf(TEXT("  \"max_seconds_per_run\": %.9g,\n"), Settings.MaxSeconds);
	Json += FString::Printf(TEXT("  \"worker_threads\": %d,\n"), FTaskGraphInterface::Get().GetNumWorkerThreads());
	Json += TEXT("  \"runs\": [\n");
	for (int32 Index = 0; Index < Runs.Num(); ++Index)
	{
		Json += FString::Printf(TEXT("    %s%s\n"), *Runs[Index], Index + 1 < Runs.Num() ? TEXT(",") : TEXT(""));
	}
	Json += TEXT("  ]\n}\n");

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutPath), true);
	if (!FFileHelper::SaveStringToFile(Json, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: could not write %s"), *OutPath);
		return 1;
	}
	UE_LOG(LogAboveAmbient, Display, TEXT("AASimRun: %d run(s) -> %s"), Runs.Num(), *OutPath);

	if (!bAllCompleted)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: at least one run did not complete (time cap reached or a scenario failed)."));
		return 1;
	}
	return 0;
}
