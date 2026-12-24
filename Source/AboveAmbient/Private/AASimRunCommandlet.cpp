#include "AASimRunCommandlet.h"

#include "AASimBelt.h"
#include "AASimFluid.h"
#include "AASimHeat.h"
#include "AASimScenarios.h"
#include "AASimWorld.h"
#include "AATimeOfDaySubsystem.h"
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
			Run(Settings, [](int64) {}, Step);
		}

		/** The same, with something to do before each step that does not count as part of it. */
		template <typename BeforeFunc, typename StepFunc>
		void Run(const FRunSettings& Settings, BeforeFunc&& Before, StepFunc&& Step)
		{
			StepMs.Reserve(static_cast<int32>(FMath::Min<int64>(Settings.Ticks, 1 << 24)));
			const double SecondsPerCycle = FPlatformTime::GetSecondsPerCycle64();
			const uint64 RunStart = FPlatformTime::Cycles64();
			const uint64 Deadline = RunStart + static_cast<uint64>(Settings.MaxSeconds / SecondsPerCycle);
			for (int64 Index = 0; Index < Settings.Ticks; ++Index)
			{
				Before(Index);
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

	// ---- `workshops` (spec 004, A8): a busy evening in twelve huts ------------------------------

	/** One of the machines in a hut: where it stands and what it can make. Each hut starts its list of recipes at another one. */
	struct FBench
	{
		const TCHAR* Building;
		FIntVector Corner;  // in cells from the corner of the hut, whose air starts at z = 1
		FIntVector Size;
		const TCHAR* Recipes[4];
	};
	const FBench Benches[] = {
		{ TEXT("shaft_furnace"), FIntVector(0, 0, 1), FIntVector(2, 2, 3), { TEXT("iron_bloom") } },
		{ TEXT("crusher"), FIntVector(6, 0, 1), FIntVector(2, 3, 2), { TEXT("crushed_ore") } },
		{ TEXT("press"), FIntVector(0, 9, 1), FIntVector(2, 2, 3), { TEXT("iron_plate_and_rod"), TEXT("wrought_iron"), TEXT("copper_wire") } },
		{ TEXT("assembler"), FIntVector(5, 9, 1), FIntVector(3, 3, 2), { TEXT("frame"), TEXT("coil") } },
		{ TEXT("kiln"), FIntVector(0, 4, 1), FIntVector(3, 3, 3), { TEXT("bricks"), TEXT("quicklime"), TEXT("charcoal"), TEXT("annealed_copper") } } };
	constexpr int32 NumBenches = UE_ARRAY_COUNT(Benches);

	/** More than one hut's machines use up in SupplySeconds, whatever they make: so none of them ever waits for goods. */
	struct FSupply
	{
		const TCHAR* Item;
		double Quantity;  // kg, or pieces
	};
	const FSupply Supplies[] = {
		{ TEXT("hematite_ore"), 800.0 }, { TEXT("crushed_hematite"), 100.0 }, { TEXT("charcoal"), 150.0 }, { TEXT("timber"), 400.0 },
		{ TEXT("clay"), 90.0 }, { TEXT("limestone"), 150.0 }, { TEXT("native_copper"), 100.0 }, { TEXT("iron_bloom"), 5.0 },
		{ TEXT("wrought_iron_bar"), 10.0 }, { TEXT("soft_copper"), 20.0 }, { TEXT("iron_plate"), 20.0 }, { TEXT("iron_rod"), 30.0 }, { TEXT("copper_wire"), 40.0 } };
	constexpr double SupplySeconds = 300.0;
	/** Another door every so often. */
	constexpr double DoorSeconds = 5.0;
	constexpr double StartHours = 16.5;

	/** What can happen to one piece of a hut. Each comes with its opposite, so the huts always end up as they were built. */
	enum EChange : int32
	{
		WallOff, WallOn, RoofOff, RoofOn, FoundationOff, FoundationOn, DoorOff, DoorOn, DoorOpen, DoorShut, MachineOff, MachineOn,
		NumChanges
	};
	const TCHAR* const ChangeNames[NumChanges] = {
		TEXT("wall_off"), TEXT("wall_on"), TEXT("roof_off"), TEXT("roof_on"), TEXT("foundation_off"), TEXT("foundation_on"),
		TEXT("door_off"), TEXT("door_on"), TEXT("door_open"), TEXT("door_shut"), TEXT("machine_off"), TEXT("machine_on") };

	struct FWorkshopTables
	{
		FAAMaterialTable Materials;
		FAAWallTable Walls;
		FAAComponentTable Components;
		FAAItemTable Items;
		FAABuildingTable Buildings;
		FAARecipeTable Recipes;

		bool Load(FString& OutError)
		{
			return Materials.LoadDefault(OutError) && Walls.LoadDefault(OutError) && Components.LoadDefault(OutError) && Items.LoadDefault(Components, OutError) &&
				Buildings.LoadDefault(OutError) && Recipes.LoadDefault(Components, Items, Buildings, OutError);
		}
	};

	/**
	 * Timber huts of 8 x 12 m, 4 m high, built with the calls the game uses: pieces of 4 x 4 m of foundation, wall
	 * and roof, a door, a store, and five machines by their type of building. The clock runs from 16:30.
	 */
	struct FWorkshops
	{
		struct FHut
		{
			FIntVector Corner = FIntVector::ZeroValue;
			int32 Store = -1;
			int32 Door = -1;
			bool bDoorOpen = false;
			int32 Machines[NumBenches] = {};
		};

		explicit FWorkshops(const FWorkshopTables& InTables) : Tables(InTables) {}

		/** Huts in rows, 4 m apart: each on a foundation of its own, or all on one platform. */
		bool Build(int32 NumHuts, bool bOnePlatform, bool bParallel, bool bSleep, float InDt)
		{
			Dt = InDt;
			Timber = Tables.Walls.Find(TEXT("timber_plank"));
			FAAHeatParams Params;
			Params.bRooms = true;
			Params.bParallel = bParallel;
			Params.bEnableSleeping = bSleep;
			Params.AmbientTemperature = OutdoorKelvin();
			FAAHeatWorld& Heat = World.Heat;
			if (Timber < 0 || !Heat.Init(Tables.Materials, Params) || !Heat.SetWallTypes(Tables.Walls) ||
				!World.Processes.Init(Tables.Components, Tables.Items, Tables.Buildings, Tables.Recipes))
			{
				return false;
			}
			const int32 Across = FMath::Max(FMath::CeilToInt32(FMath::Sqrt(NumHuts * 4.0 / 3.0)), 1);
			const int32 Rows = FMath::DivideAndRoundUp(NumHuts, Across);
			if (bOnePlatform)
			{
				for (int32 Y = -4; Y < 16 * Rows; Y += 4)
				{
					for (int32 X = -4; X < 12 * Across; X += 4)
					{
						bAllWell &= Heat.AddFoundation(FAACellBox(FIntVector(X, Y, 0), FIntVector(X + 4, Y + 4, 1))) == 16;
					}
				}
			}
			Huts.SetNum(NumHuts);
			for (int32 Index = 0; Index < NumHuts; ++Index)
			{
				FHut& Hut = Huts[Index];
				Hut.Corner = FIntVector(12 * (Index % Across), 16 * (Index / Across), 0);
				for (int32 Piece = 0; Piece < NumFloorPieces; ++Piece)
				{
					bAllWell &= Heat.AddFoundation(FoundationPiece(Hut, Piece)) == 16;
					bAllWell &= Heat.SetWalls(RoofPiece(Hut, Piece), EAAAxis::Z, Timber) == 16;
				}
				PutDoor(Hut);
				for (int32 Piece = 1; Piece < NumWallPieces; ++Piece)
				{
					bAllWell &= Heat.SetWalls(WallPiece(Hut, Piece), WallAxis(Piece), Timber) == 16;
				}
				Hut.Store = World.Processes.AddStore();
				for (int32 Bench = 0; Bench < NumBenches; ++Bench)
				{
					PutMachine(Hut, Bench);
					SetToWork(Hut, Bench);
				}
			}
			return IsWhole();
		}

		/** Whether every call has done what it should, and every hut is one room with a door to outdoors. */
		bool IsWhole() const
		{
			bool bWhole = bAllWell && World.Heat.GetStats().NumRooms == Huts.Num();
			for (const FHut& Hut : Huts)
			{
				const int32 Room = World.Heat.GetRoomAt(Hut.Corner + FIntVector(4, 6, 2));
				const FAAOpening& Door = World.Heat.GetOpening(Hut.Door);
				bWhole &= Room >= 0 && Door.bAlive && Door.RoomLow == -1 && Door.RoomHigh == Room;
			}
			return bWhole;
		}

		double Hours() const { return StartHours + Ticks * static_cast<double>(Dt) * UAATimeOfDaySubsystem::ClockSecondsPerSimSecond() / 3600.0; }
		float OutdoorKelvin() const { return static_cast<float>(UAATimeOfDaySubsystem::AmbientCelsiusAt(Hours()) + 273.15); }

		/** Whether this is the first tick of another stretch of so many seconds. */
		bool IsEvery(double Seconds) const { return Ticks % FMath::Max<int64>(FMath::RoundToInt64(Seconds / Dt), 1) == 0; }

		/** Goods from outdoors into every store that has less than a hut uses up until the next time. */
		void Supply()
		{
			for (const FHut& Hut : Huts)
			{
				for (const FSupply& Goods : Supplies)
				{
					const int32 Item = Tables.Items.Find(Goods.Item);
					if (World.Processes.Count(Hut.Store, Item) < Goods.Quantity)
					{
						FAALot Lot = Tables.Items.MakeLot(Item, Goods.Quantity, OutdoorKelvin());
						bAllWell &= World.Processes.Put(Hut.Store, Lot) == Goods.Quantity;
					}
				}
			}
		}

		/** Every DoorSeconds the door of the next hut: open at its first turn, shut at its second. So about half of them stand open. */
		void MoveDoor()
		{
			if (IsEvery(DoorSeconds))
			{
				FHut& Hut = Huts[static_cast<int32>(DoorMoves++ % Huts.Num())];
				Hut.bDoorOpen = !Hut.bDoorOpen;
				World.Heat.SetOpeningOpen(Hut.Door, Hut.bDoorOpen);
			}
		}

		void Step()
		{
			World.Heat.SetAmbientTemperature(OutdoorKelvin());
			bAllWell &= World.Step(Dt);
			++Ticks;
		}

		/**
		 * One piece of one hut changes: change number Index. Each round of NumChanges goes through every kind,
		 * on the next hut and the next piece of it. Returns which it was; call AfterChange when the time is taken.
		 */
		EChange Change(int32 Index)
		{
			FAAHeatWorld& Heat = World.Heat;
			const int32 Round = Index / NumChanges;
			FHut& Hut = Huts[Round % Huts.Num()];
			const int32 Wall = 1 + Round % (NumWallPieces - 1);
			const int32 Floor = Round % NumFloorPieces;
			const int32 Bench = Round % NumBenches;
			const EChange Kind = static_cast<EChange>(Index % NumChanges);
			switch (Kind)
			{
			case WallOff: bAllWell &= Heat.ClearWalls(WallPiece(Hut, Wall), WallAxis(Wall)) == 16; break;
			case WallOn: bAllWell &= Heat.SetWalls(WallPiece(Hut, Wall), WallAxis(Wall), Timber) == 16; break;
			case RoofOff: bAllWell &= Heat.ClearWalls(RoofPiece(Hut, Floor), EAAAxis::Z) == 16; break;
			case RoofOn: bAllWell &= Heat.SetWalls(RoofPiece(Hut, Floor), EAAAxis::Z, Timber) == 16; break;
			case FoundationOff: bAllWell &= Heat.RemoveFoundation(FoundationPiece(Hut, Floor)) == 16; break;
			case FoundationOn: bAllWell &= Heat.AddFoundation(FoundationPiece(Hut, Floor)) == 16; break;
			case DoorOff:
				Heat.RemoveOpening(Hut.Door);
				bAllWell &= Heat.ClearWalls(WallPiece(Hut, 0), WallAxis(0)) == 14;
				break;
			case DoorOn: PutDoor(Hut); break;
			case DoorOpen:
			case DoorShut:
				Hut.bDoorOpen = !Hut.bDoorOpen;
				Heat.SetOpeningOpen(Hut.Door, Hut.bDoorOpen);
				return Hut.bDoorOpen ? DoorOpen : DoorShut;
			case MachineOff: bAllWell &= World.Processes.RemoveMachine(Heat, Hut.Machines[Bench], GoodsBack); break;
			case MachineOn: PutMachine(Hut, Bench); break;
			default: break;
			}
			return Kind;
		}

		/** What the game does for its goods and orders after a change; no concern of the rooms. */
		void AfterChange(int32 Index)
		{
			const int32 Round = Index / NumChanges;
			FHut& Hut = Huts[Round % Huts.Num()];
			for (FAALot& Lot : GoodsBack)
			{
				World.Processes.Put(Hut.Store, Lot);
			}
			GoodsBack.Reset();
			if (Index % NumChanges == MachineOn)
			{
				SetToWork(Hut, Round % NumBenches);
			}
		}

		int32 CountRunning() const
		{
			int32 Running = 0;
			for (int32 Index = 0; Index < World.Processes.NumMachines(); ++Index)
			{
				Running += World.Processes.GetMachine(Index).State == EAAProcessState::Running ? 1 : 0;
			}
			return Running;
		}
		int64 CountBatches() const
		{
			int64 Batches = 0;
			for (int32 Recipe = 0; Recipe < Tables.Recipes.Num(); ++Recipe)
			{
				Batches += World.Processes.GetTotalBatches(Recipe);
			}
			return Batches;
		}

		FAASimWorld World;
		TArray<FHut> Huts;
		int64 Ticks = 0;
		int64 DoorMoves = 0;
		bool bAllWell = true;

	private:
		static constexpr int32 NumWallPieces = 10;  // the first has the door in it
		static constexpr int32 NumFloorPieces = 6;  // of foundation, and of roof

		static FAACellBox Box(const FHut& Hut, int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
		{
			return FAACellBox(Hut.Corner + FIntVector(X0, Y0, Z0), Hut.Corner + FIntVector(X1, Y1, Z1));
		}
		static FAACellBox FoundationPiece(const FHut& Hut, int32 Piece)
		{
			const int32 X = 4 * (Piece % 2);
			const int32 Y = 4 * (Piece / 2);
			return Box(Hut, X, Y, 0, X + 4, Y + 4, 1);
		}
		static FAACellBox RoofPiece(const FHut& Hut, int32 Piece)
		{
			const int32 X = 4 * (Piece % 2);
			const int32 Y = 4 * (Piece / 2);
			return Box(Hut, X, Y, 5, X + 4, Y + 4, 6);
		}
		/** Two pieces on the south side, two on the north, three on the west, three on the east. */
		static FAACellBox WallPiece(const FHut& Hut, int32 Piece)
		{
			if (Piece < 4)
			{
				const int32 X = 4 * (Piece % 2);
				const int32 Y = Piece < 2 ? 0 : 12;
				return Box(Hut, X, Y, 1, X + 4, Y + 1, 5);
			}
			const int32 X = Piece < 7 ? 0 : 8;
			const int32 Y = 4 * ((Piece - 4) % 3);
			return Box(Hut, X, Y, 1, X + 1, Y + 4, 5);
		}
		static EAAAxis WallAxis(int32 Piece) { return Piece < 4 ? EAAAxis::Y : EAAAxis::X; }

		/** A piece of wall with a door of 1 x 2 m in it. */
		void PutDoor(FHut& Hut)
		{
			bAllWell &= World.Heat.SetWalls(Box(Hut, 0, 0, 1, 3, 1, 5), EAAAxis::Y, Timber) == 12;
			bAllWell &= World.Heat.SetWalls(Box(Hut, 3, 0, 3, 4, 1, 5), EAAAxis::Y, Timber) == 2;
			Hut.Door = World.Heat.AddOpening(FAAOpening::OnFaces(Box(Hut, 3, 0, 1, 4, 1, 3), EAAAxis::Y, Timber, Hut.bDoorOpen));
			bAllWell &= Hut.Door >= 0;
		}
		void PutMachine(FHut& Hut, int32 Bench)
		{
			const FIntVector Corner = Hut.Corner + Benches[Bench].Corner;
			Hut.Machines[Bench] = World.Processes.AddMachine(World.Heat, Tables.Buildings.Find(Benches[Bench].Building), FAACellBox(Corner, Corner + Benches[Bench].Size));
			bAllWell &= Hut.Machines[Bench] >= 0;
		}
		void SetToWork(const FHut& Hut, int32 Bench)
		{
			TArray<int32> Recipes;
			for (const TCHAR* Name : Benches[Bench].Recipes)
			{
				if (Name != nullptr)
				{
					Recipes.Add(Tables.Recipes.Find(Name));
				}
			}
			TArray<int32> Order;
			const int32 First = static_cast<int32>(&Hut - Huts.GetData()) % Recipes.Num();
			for (int32 Index = 0; Index < Recipes.Num(); ++Index)
			{
				Order.Add(Recipes[(First + Index) % Recipes.Num()]);
			}
			bAllWell &= World.Processes.LinkStore(Hut.Machines[Bench], Hut.Store) && World.Processes.SetRecipes(Hut.Machines[Bench], Order);
		}

		const FWorkshopTables& Tables;
		int32 Timber = -1;
		float Dt = 0.1f;
		TArray<FAALot> GoodsBack;
	};

	/** The huts of one or more runs, and how long the runs are. */
	struct FWorkshopPlan
	{
		const TCHAR* Name = TEXT("workshops");
		int32 Huts = 12;
		bool bOnePlatform = false;
		int32 Changes = 600;
		FRunSettings Settings;
	};

	/** What one run gave. Two runs of the same plan do the same work tick by tick and change by change, so their times can be compared one by one. */
	struct FWorkshopRun
	{
		bool bParallel = false;
		bool bCompleted = false;
		TArray<double> StepMs;
		double MeanMs = 0.0;
		double HeatMs = 0.0;      // of that: the step of the heat world
		double RoomsMs = 0.0;     // bringing rooms and openings up to date, and moving doors
		double MachinesMs = 0.0;  // the rest: machines, fires, goods
		TArray<double> ChangeMs;  // from the first call until the rooms are up to date
		TArray<int32> ChangeKind;
		double StepAfterChangeMs = 0.0;   // the step right after a change, on average
		double StepBesideChangeMs = 0.0;  // and the one after that
		uint64 Hash = 0;          // of the world's hashes on the way, so of every state it was compared in
		FAAHeatStats Stats;
		int32 NumMachines = 0;
	};

	/** The mean, and the worst with the kind it was. */
	struct FChangeSummary
	{
		double Mean = 0.0;
		double Median = 0.0;
		double Worst = 0.0;
		const TCHAR* WorstKind = TEXT("none");
		double KindMean[NumChanges] = {};
		double KindWorst[NumChanges] = {};

		FChangeSummary(const TArray<double>& Ms, const TArray<int32>& Kinds)
		{
			int32 Count[NumChanges] = {};
			for (int32 Index = 0; Index < Ms.Num(); ++Index)
			{
				const int32 Kind = Kinds[Index];
				Mean += Ms[Index] / Ms.Num();
				KindMean[Kind] += Ms[Index];
				KindWorst[Kind] = FMath::Max(KindWorst[Kind], Ms[Index]);
				++Count[Kind];
				if (Ms[Index] > Worst)
				{
					Worst = Ms[Index];
					WorstKind = ChangeNames[Kind];
				}
			}
			for (int32 Kind = 0; Kind < NumChanges; ++Kind)
			{
				KindMean[Kind] /= FMath::Max(Count[Kind], 1);
			}
			if (Ms.Num() > 0)
			{
				TArray<double> Sorted = Ms;
				Sorted.Sort();
				Median = Percentile(Sorted, 0.5);
			}
		}
	};

	/** The evening, tick by tick; then one piece after another changed and put back. */
	bool RunWorkshops(const FWorkshopTables& Tables, const FWorkshopPlan& Plan, bool bParallel, bool bSleep, FWorkshopRun& Out, FJsonFields& Json)
	{
		const double SecondsPerCycle = FPlatformTime::GetSecondsPerCycle64();
		const double BuildStart = FPlatformTime::Seconds();
		TUniquePtr<FWorkshops> Shops = MakeUnique<FWorkshops>(Tables);
		if (!Shops->Build(Plan.Huts, Plan.bOnePlatform, bParallel, bSleep, Plan.Settings.Dt))
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: the huts of '%s' did not build."), Plan.Name);
			return false;
		}
		const double BuildMs = (FPlatformTime::Seconds() - BuildStart) * 1000.0;
		FAAHeatWorld& Heat = Shops->World.Heat;
		Out.bParallel = bParallel;
		const auto Compare = [&]()
		{
			Out.Hash = (Out.Hash ^ Shops->World.ComputeStateHash()) * 1099511628211ull;
		};

		Heat.ResetProfile();
		uint64 DoorCycles = 0;
		FTickTimer Timer;
		Timer.Run(Plan.Settings, [&](int64 Tick)
		{
			if (Shops->IsEvery(SupplySeconds))
			{
				Shops->Supply();
			}
			if (Tick % 500 == 0)
			{
				Compare();
			}
		}, [&]()
		{
			const uint64 Start = FPlatformTime::Cycles64();
			Shops->MoveDoor();
			DoorCycles += FPlatformTime::Cycles64() - Start;
			Shops->Step();
		});
		const int32 Ticks = Timer.StepMs.Num();
		const double PerTickMs = 1000.0 / FMath::Max(Ticks, 1);
		const FAAHeatProfile& Profile = Heat.GetProfile();
		Out.StepMs = Timer.StepMs;
		Out.MeanMs = Timer.TotalMs / FMath::Max(Ticks, 1);
		Out.HeatMs = Profile.ConductionSeconds * PerTickMs;
		Out.RoomsMs = (Profile.PrepareSeconds + DoorCycles * SecondsPerCycle) * PerTickMs;
		Out.MachinesMs = Out.MeanMs - Out.HeatMs - Out.RoomsMs;
		const double EndHours = Shops->Hours();
		const float EndKelvin = Heat.GetParams().AmbientTemperature;
		const uint64 EveningHash = Shops->World.ComputeStateHash();
		const int64 Batches = Shops->CountBatches();
		const int32 Running = Shops->CountRunning();
		Out.Stats = Heat.GetStats();
		Out.NumMachines = Shops->Huts.Num() * NumBenches;
		Compare();

		// One piece at a time. The doors stay as the evening left them, some open, some shut.
		const auto Since = [SecondsPerCycle](uint64 Start) { return static_cast<double>(FPlatformTime::Cycles64() - Start) * SecondsPerCycle * 1000.0; };
		const double Deadline = FPlatformTime::Seconds() + Plan.Settings.MaxSeconds;
		const int32 Changes = Plan.Changes / NumChanges * NumChanges;  // whole rounds: every piece is back at the end
		for (int32 Index = 0; Index < Changes && FPlatformTime::Seconds() < Deadline; ++Index)
		{
			const uint64 Start = FPlatformTime::Cycles64();
			const EChange Kind = Shops->Change(Index);
			Heat.GetRoomAt(FIntVector(0, 0, 1));  // the first question brings all of it up to date
			Out.ChangeMs.Add(Since(Start));
			Out.ChangeKind.Add(Kind);
			Shops->AfterChange(Index);
			const uint64 After = FPlatformTime::Cycles64();
			Shops->Step();
			Out.StepAfterChangeMs += Since(After) / Changes;
			const uint64 Beside = FPlatformTime::Cycles64();
			Shops->Step();
			Out.StepBesideChangeMs += Since(Beside) / Changes;
			if (Index % 50 == 49)
			{
				Compare();
			}
		}
		Compare();
		const bool bWhole = Shops->IsWhole();
		Out.bCompleted = Timer.Completed(Plan.Settings) && Out.ChangeMs.Num() == Changes && bWhole;
		if (!bWhole)
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: '%s' is not what was built any more: a call was refused or a hut is no room."), Plan.Name);
		}

		const FChangeSummary Summary(Out.ChangeMs, Out.ChangeKind);
		Json.Text(TEXT("scenario"), Plan.Name);
		Json.Number(TEXT("cell_size_m"), Heat.GetParams().CellSize);
		Json.Bool(TEXT("parallel"), bParallel);
		Json.Bool(TEXT("sleeping"), bSleep);
		Timer.Write(Json, Plan.Settings);
		Json.Bool(TEXT("huts_whole"), bWhole);
		Json.Number(TEXT("dt_seconds"), Plan.Settings.Dt);
		Json.Integer(TEXT("conduction_substeps"), Out.Stats.Substeps);
		Json.Integer(TEXT("huts"), Plan.Huts);
		Json.Bool(TEXT("one_platform"), Plan.bOnePlatform);
		Json.Integer(TEXT("machines"), Out.NumMachines);
		Json.Integer(TEXT("machines_running_end"), Running);
		Json.Integer(TEXT("batches"), Batches);
		Json.Integer(TEXT("door_moves"), Shops->DoorMoves);
		Json.Number(TEXT("clock_start_hours"), StartHours);
		Json.Number(TEXT("clock_end_hours"), EndHours);
		Json.Number(TEXT("outdoors_end_k"), EndKelvin);
		Json.Integer(TEXT("cells"), Out.Stats.NumCells);
		Json.Integer(TEXT("wall_layers"), Out.Stats.NumWallLayers);
		Json.Integer(TEXT("chunks"), Out.Stats.NumChunks);
		Json.Integer(TEXT("chunks_awake_end"), Out.Stats.NumAwake);
		Json.Integer(TEXT("chunks_asleep_end"), Out.Stats.NumAsleep);
		Json.Number(TEXT("sim_memory_mb"), static_cast<double>(Out.Stats.AllocatedBytes) / (1024.0 * 1024.0));
		Json.Number(TEXT("build_ms"), BuildMs);
		Json.Number(TEXT("step_heat_ms"), Out.HeatMs);
		Json.Number(TEXT("step_rooms_ms"), Out.RoomsMs);
		Json.Number(TEXT("step_machines_ms"), Out.MachinesMs);
		Json.Integer(TEXT("changes"), Out.ChangeMs.Num());
		Json.Number(TEXT("change_mean_ms"), Summary.Mean);
		Json.Number(TEXT("change_p50_ms"), Summary.Median);
		Json.Number(TEXT("change_worst_ms"), Summary.Worst);
		Json.Text(TEXT("change_worst_kind"), Summary.WorstKind);
		Json.Number(TEXT("step_after_change_ms"), Out.StepAfterChangeMs);
		Json.Number(TEXT("step_beside_change_ms"), Out.StepBesideChangeMs);
		Json.Text(TEXT("state_hash"), FString::Printf(TEXT("%016llx"), EveningHash));
		Json.Text(TEXT("state_hash_all"), FString::Printf(TEXT("%016llx"), Out.Hash));

		UE_LOG(LogAboveAmbient, Display, TEXT("AASimRun: %s, %d huts, %s: %d ticks to %05.2f h, mean %.4f ms (heat %.4f, rooms %.4f, machines %.4f); %d changes, mean %.3f ms, worst %.3f ms (%s)"),
			Plan.Name, Plan.Huts, bParallel ? TEXT("parallel") : TEXT("serial"), Ticks, FMath::Fmod(EndHours, 24.0), Out.MeanMs, Out.HeatMs, Out.RoomsMs, Out.MachinesMs,
			Out.ChangeMs.Num(), Summary.Mean, Summary.Worst, Summary.WorstKind);
		return Out.bCompleted;
	}

	/** What several runs of one plan say together. */
	struct FWorkshopSummary
	{
		double BestMs = 0.0;       // the mean of a step in the best run, and its parts
		double MedianMs = 0.0;     // the mean of a step in the middle run
		double HeatMs = 0.0;
		double RoomsMs = 0.0;
		double MachinesMs = 0.0;
		double P50Ms = 0.0;
		double P99Ms = 0.0;
		double WorstMs = 0.0;
		double StepAfterChangeMs = 0.0;
		double StepBesideChangeMs = 0.0;
		TArray<double> ChangeMs;
		TArray<int32> ChangeKind;
		bool bSame = true;         // the same to the bit, all of them

		/**
		 * Every run does the same work, so what one tick or one change takes is the least it took in any of
		 * them: a thread the PC had something else for shows up in one run and not in the next, and what is slow in the sim
		 * is slow in all. The steps are taken from the runs the game's way (on several threads where that pays), if there are any.
		 */
		explicit FWorkshopSummary(const TArray<FWorkshopRun>& Runs)
		{
			const bool bAnyParallel = Runs.ContainsByPredicate([](const FWorkshopRun& Run) { return Run.bParallel; });
			TArray<double> Means;
			TArray<double> StepMs;
			const auto Least = [](TArray<double>& Into, const TArray<double>& From)
			{
				Into.SetNum(Into.Num() == 0 ? From.Num() : FMath::Min(Into.Num(), From.Num()));
				for (int32 Index = 0; Index < Into.Num(); ++Index)
				{
					Into[Index] = Into[Index] > 0.0 ? FMath::Min(Into[Index], From[Index]) : From[Index];
				}
			};
			for (const FWorkshopRun& Run : Runs)
			{
				bSame &= Run.Hash == Runs[0].Hash;
				Least(ChangeMs, Run.ChangeMs);
				if (Run.bParallel != bAnyParallel)
				{
					continue;
				}
				if (Means.Num() == 0 || Run.MeanMs < BestMs)
				{
					BestMs = Run.MeanMs;
					HeatMs = Run.HeatMs;
					RoomsMs = Run.RoomsMs;
					MachinesMs = Run.MachinesMs;
					StepAfterChangeMs = Run.StepAfterChangeMs;
					StepBesideChangeMs = Run.StepBesideChangeMs;
				}
				Means.Add(Run.MeanMs);
				Least(StepMs, Run.StepMs);
			}
			ChangeKind = Runs[0].ChangeKind;
			ChangeKind.SetNum(ChangeMs.Num());
			Means.Sort();
			MedianMs = Percentile(Means, 0.5);
			StepMs.Sort();
			if (StepMs.Num() > 0)
			{
				P50Ms = Percentile(StepMs, 0.50);
				P99Ms = Percentile(StepMs, 0.99);
				WorstMs = StepMs.Last();
			}
		}
	};

	/**
	 * `workshops`: the evening of twelve huts, several times over, once on one thread; the same huts on one
	 * platform, where all of them are one island and a change to one means working out all; and enough huts for the
	 * step to be spread over threads (AARooms::LeastParallelWork), to see that this changes nothing.
	 */
	bool RunAllWorkshops(const FWorkshopPlan& Plan, int32 Repeats, int32 ParallelMode, bool bSleep, TFunctionRef<void(bool, const FJsonFields&)> Finish, FJsonFields& Json)
	{
		FWorkshopTables Tables;
		FString Error;
		if (!Tables.Load(Error))
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AASimRun: %s"), *Error);
			return false;
		}
		const auto RunPlan = [&](const FWorkshopPlan& Which, int32 SerialRuns, int32 ParallelRuns)
		{
			TArray<FWorkshopRun> Runs;
			for (int32 Index = 0; Index < SerialRuns + ParallelRuns; ++Index)
			{
				// The serial ones second, third and so on: the first run of a process also warms it up.
				const bool bParallel = ParallelRuns > 0 && (Index == 0 || Index > SerialRuns);
				FJsonFields RunJson;
				const bool bCompleted = RunWorkshops(Tables, Which, bParallel, bSleep, Runs.AddDefaulted_GetRef(), RunJson);
				Finish(bCompleted, RunJson);
			}
			return FWorkshopSummary(Runs);
		};

		const FWorkshopSummary Main = RunPlan(Plan, ParallelMode == 0 ? Repeats : ParallelMode == 1 ? 0 : 1, ParallelMode == 0 ? 0 : Repeats);
		const FChangeSummary Changes(Main.ChangeMs, Main.ChangeKind);

		FWorkshopPlan Platform = Plan;
		Platform.Name = TEXT("workshops-platform");
		Platform.bOnePlatform = true;
		Platform.Settings.Ticks = FMath::Min<int64>(Plan.Settings.Ticks, 2000);
		const FWorkshopSummary OnPlatform = RunPlan(Platform, ParallelMode == 1 ? 0 : 1, ParallelMode == 0 ? 0 : 2);
		const FChangeSummary PlatformChanges(OnPlatform.ChangeMs, OnPlatform.ChangeKind);

		FWorkshopPlan Many = Plan;
		Many.Name = TEXT("workshops-many");
		Many.Huts = FMath::Max(Plan.Huts, 48);
		Many.Settings.Ticks = FMath::Min<int64>(Plan.Settings.Ticks, 2000);
		Many.Changes = FMath::Min(Plan.Changes, 120);
		const FWorkshopSummary InMany = RunPlan(Many, ParallelMode == 1 ? 0 : 1, ParallelMode == 0 ? 0 : 1);

		const auto Share = [&](double Ms) { return Main.BestMs > 0.0 ? 100.0 * Ms / Main.BestMs : 0.0; };
		Json.Integer(TEXT("huts"), Plan.Huts);
		Json.Integer(TEXT("machines"), Plan.Huts * NumBenches);
		Json.Integer(TEXT("ticks"), Plan.Settings.Ticks);
		Json.Integer(TEXT("repeats"), Repeats);
		Json.Bool(TEXT("same_result"), Main.bSame && OnPlatform.bSame && InMany.bSame);
		Json.Number(TEXT("step_mean_ms"), Main.BestMs);
		Json.Number(TEXT("step_mean_ms_median_run"), Main.MedianMs);
		Json.Number(TEXT("step_p50_ms"), Main.P50Ms);
		Json.Number(TEXT("step_p99_ms"), Main.P99Ms);
		Json.Number(TEXT("step_worst_ms"), Main.WorstMs);
		Json.Number(TEXT("step_heat_ms"), Main.HeatMs);
		Json.Number(TEXT("step_rooms_ms"), Main.RoomsMs);
		Json.Number(TEXT("step_machines_ms"), Main.MachinesMs);
		Json.Number(TEXT("step_heat_percent"), Share(Main.HeatMs));
		Json.Number(TEXT("step_rooms_percent"), Share(Main.RoomsMs));
		Json.Number(TEXT("step_machines_percent"), Share(Main.MachinesMs));
		Json.Integer(TEXT("changes"), Main.ChangeMs.Num());
		Json.Number(TEXT("change_mean_ms"), Changes.Mean);
		Json.Number(TEXT("change_p50_ms"), Changes.Median);
		Json.Number(TEXT("change_worst_ms"), Changes.Worst);
		Json.Text(TEXT("change_worst_kind"), Changes.WorstKind);
		for (int32 Kind = 0; Kind < NumChanges; ++Kind)
		{
			Json.Number(*FString::Printf(TEXT("change_%s_mean_ms"), ChangeNames[Kind]), Changes.KindMean[Kind]);
			Json.Number(*FString::Printf(TEXT("change_%s_worst_ms"), ChangeNames[Kind]), Changes.KindWorst[Kind]);
		}
		Json.Number(TEXT("step_after_change_ms"), Main.StepAfterChangeMs);
		Json.Number(TEXT("step_beside_change_ms"), Main.StepBesideChangeMs);
		Json.Number(TEXT("platform_step_mean_ms"), OnPlatform.BestMs);
		Json.Number(TEXT("platform_change_mean_ms"), PlatformChanges.Mean);
		Json.Number(TEXT("platform_change_worst_ms"), PlatformChanges.Worst);
		Json.Text(TEXT("platform_change_worst_kind"), PlatformChanges.WorstKind);
		Json.Integer(TEXT("many_huts"), Many.Huts);
		Json.Number(TEXT("many_step_mean_ms"), InMany.BestMs);
		return true;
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
	FWorkshopPlan Workshops;
	int32 Repeats = 5;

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
	FParse::Value(*Params, TEXT("Huts="), Workshops.Huts);
	FParse::Value(*Params, TEXT("Changes="), Workshops.Changes);
	FParse::Value(*Params, TEXT("Repeats="), Repeats);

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
	Workshops.Huts = FMath::Clamp(Workshops.Huts, 1, 400);
	Workshops.Changes = FMath::Clamp<int32>(Workshops.Changes, NumChanges, 100000);
	Repeats = FMath::Clamp(Repeats, 1, 100);
	OutPath = FPaths::ConvertRelativePathToFull(OutPath);

	const bool bAll = Scenario.Equals(TEXT("all"), ESearchCase::IgnoreCase);
	const bool bKnown = bAll || Scenario.Equals(TEXT("stub"), ESearchCase::IgnoreCase) ||
		Scenario.Equals(TEXT("hall"), ESearchCase::IgnoreCase) || Scenario.Equals(TEXT("large"), ESearchCase::IgnoreCase) ||
		Scenario.Equals(TEXT("building"), ESearchCase::IgnoreCase) ||
		Scenario.Equals(TEXT("fluid"), ESearchCase::IgnoreCase) || Scenario.Equals(TEXT("belt"), ESearchCase::IgnoreCase) ||
		Scenario.Equals(TEXT("workshops"), ESearchCase::IgnoreCase);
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

	FJsonFields WorkshopJson;
	if (Scenario.Equals(TEXT("workshops"), ESearchCase::IgnoreCase))
	{
		Workshops.Settings = Settings;
		const bool bLoaded = RunAllWorkshops(Workshops, Repeats, ParallelMode, SleepMode != 0, Finish, WorkshopJson);
		bAllCompleted &= bLoaded;  // not in one line: Finish changes it meanwhile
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
	if (WorkshopJson.Fields.Num() > 0)
	{
		Json += FString::Printf(TEXT("  \"workshops\": %s,\n"), *WorkshopJson.ToString(TEXT("  ")));
	}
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
