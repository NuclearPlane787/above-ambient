#include "AAHeatBridgeSubsystem.h"

// The only file of the game module that includes the simulation. Keep it that way: when spec 003a
// changes the AASim API, this is the one class to update.
#include "AASimWorld.h"

#include "AAGameSettings.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"

namespace
{
	// The sim box in chunks: 8 x 8 x 2 chunks of 16 cells. Sim cell = grid cell + SimOffset, so the
	// box starts at sim cell (0, 0, 0) and is aligned with the chunks.
	constexpr int32 BoxCellsX = 8 * FAAHeatWorld::ChunkSize;
	constexpr int32 BoxCellsY = 8 * FAAHeatWorld::ChunkSize;
	constexpr int32 BoxCellsZ = 2 * FAAHeatWorld::ChunkSize;
	constexpr int32 GroundLayers = 2;  // PLACEHOLDER: metres of ground inside the box
	const FIntVector SimOffset(BoxCellsX / 2, BoxCellsY / 2, GroundLayers);

	constexpr double KelvinOffset = 273.15;


	FAACellBox ToSim(const FAAGridBox& Grid)
	{
		return FAACellBox(Grid.Min + SimOffset, Grid.Max + SimOffset);
	}

	FAAGridBox Clip(const FAAGridBox& Box, const FAAGridBox& To)
	{
		return FAAGridBox(
			FIntVector(FMath::Max(Box.Min.X, To.Min.X), FMath::Max(Box.Min.Y, To.Min.Y), FMath::Max(Box.Min.Z, To.Min.Z)),
			FIntVector(FMath::Min(Box.Max.X, To.Max.X), FMath::Min(Box.Max.Y, To.Max.Y), FMath::Min(Box.Max.Z, To.Max.Z)));
	}
}

UAAHeatBridgeSubsystem::UAAHeatBridgeSubsystem() = default;
UAAHeatBridgeSubsystem::~UAAHeatBridgeSubsystem() = default;
UAAHeatBridgeSubsystem::UAAHeatBridgeSubsystem(FVTableHelper& Helper) : Super(Helper) {}

bool UAAHeatBridgeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UAAHeatBridgeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAAHeatBridgeSubsystem, STATGROUP_Tickables);
}

FAAGridBox UAAHeatBridgeSubsystem::GetSimBox()
{
	return FAAGridBox(FIntVector(0, 0, 0) - SimOffset, FIntVector(BoxCellsX, BoxCellsY, BoxCellsZ) - SimOffset);
}

double UAAHeatBridgeSubsystem::GetStepSeconds() const
{
	return 1.0 / FMath::Clamp(static_cast<double>(UAAGameSettings::Get().SimHz), 1.0, 1000.0);
}

void UAAHeatBridgeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UAATimeOfDaySubsystem* Clock = Collection.InitializeDependency<UAATimeOfDaySubsystem>();
	UAABuildSubsystem* Build = Collection.InitializeDependency<UAABuildSubsystem>();

	bReady = false;
	Accumulator = 0.0;
	Stats = FAAHeatBridgeStats();
	TotalStepMs = 0.0;
	MachineOfPiece.Reset();
	bOutdoorAir = UAAGameSettings::Get().bOutdoorAirFollowsAmbient;
	bOutdoorBoxesDirty = true;
	StepsSinceOutdoorPass = 0;
	SkyFloor.Init(static_cast<int8>(GroundTopZ), BoxCellsX * BoxCellsY);
	OutdoorBoxes.Reset();
	Openings.Reset();
	Sim = MakeUnique<FAASimWorld>();

	FAAMaterialTable Table;
	FString Error;
	if (!Table.LoadDefault(Error))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("Heat bridge: Data/materials.json did not load (%s). The heat sim is off."), *Error);
		return;
	}
	// PLACEHOLDER materials, by their names in Data/materials.json (Config/DefaultGame.ini).
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	AirMaterial = Table.Find(TEXT("air"));
	GroundMaterial = Table.Find(*Settings.GroundSimMaterial);
	FoundationMaterial = Table.Find(*Settings.FoundationSimMaterial);
	RoofMaterial = Table.Find(*Settings.RoofSimMaterial);
	WallMaterial = Table.Find(*Settings.WallSimMaterial);
	MachineMaterial = Table.Find(*Settings.MachineSimMaterial);
	if (AirMaterial != 0 || GroundMaterial < 0 || FoundationMaterial < 0 || RoofMaterial < 0 || WallMaterial < 0 || MachineMaterial < 0)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("Heat bridge: Data/materials.json lacks a material the bridge needs (air first, then '%s', '%s', '%s', '%s', '%s'). The heat sim is off."),
			*Settings.GroundSimMaterial, *Settings.FoundationSimMaterial, *Settings.RoofSimMaterial, *Settings.WallSimMaterial, *Settings.MachineSimMaterial);
		return;
	}

	FAAHeatParams Params;
	Params.CellSize = 1.0f;
	Params.AmbientTemperature = static_cast<float>(Clock ? Clock->GetAmbientKelvin() : UAATimeOfDaySubsystem::AmbientCelsiusAt(UAAGameSettings::Get().StartHour) + KelvinOffset);

	Sim->Reset();
	if (!Sim->Heat.Init(Table, Params))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("Heat bridge: the heat world refused its settings. The heat sim is off."));
		return;
	}

	// The whole box exists from the start: air at ambient above the ground, ground below.
	const FAAGridBox Box = GetSimBox();
	Sim->Heat.EnsureChunks(ToSim(Box));
	Sim->Heat.SetMaterial(ToSim(FAAGridBox(Box.Min, FIntVector(Box.Max.X, Box.Max.Y, GroundTopZ))), GroundMaterial);
	bReady = true;

	if (Build)
	{
		PieceChangedHandle = Build->OnPieceChanged.AddUObject(this, &UAAHeatBridgeSubsystem::HandlePieceChanged);
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			HandlePieceChanged(Piece, EAAPieceChange::Added);
		}
	}
}

void UAAHeatBridgeSubsystem::Deinitialize()
{
	if (UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr)
	{
		Build->OnPieceChanged.Remove(PieceChangedHandle);
	}
	bReady = false;
	Sim.Reset();
	Super::Deinitialize();
}

void UAAHeatBridgeSubsystem::Tick(float DeltaTime)
{
	if (!bReady || bPaused || !(DeltaTime > 0.0f))
	{
		return;
	}
	++Stats.Frames;

	const UAATimeOfDaySubsystem* Clock = GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>();
	const double Speed = Clock ? Clock->GetGameSpeed() : 1.0;
	const double Dt = GetStepSeconds();
	Accumulator += static_cast<double>(DeltaTime) * Speed;

	// Fixed steps, with two caps per frame: a count and a time budget. One step is always allowed,
	// so the sim cannot stand still.
	const double BudgetSeconds = FMath::Max(0.0, static_cast<double>(UAAGameSettings::Get().SimBudgetMsPerFrame)) / 1000.0;
	const double Start = FPlatformTime::Seconds();
	constexpr int32 MaxStepsPerFrame = 64;
	int32 StepsThisFrame = 0;
	while (Accumulator >= Dt && StepsThisFrame < MaxStepsPerFrame)
	{
		if (StepsThisFrame > 0 && FPlatformTime::Seconds() - Start >= BudgetSeconds)
		{
			break;
		}
		StepOnce(static_cast<float>(Dt));
		Accumulator -= Dt;
		++StepsThisFrame;
	}

	// Still a whole step or more owed: the sim fell behind. Drop what is owed, so the sim runs slow
	// instead of trying to catch up at the cost of frames.
	if (Accumulator >= Dt)
	{
		const double Owed = FMath::FloorToDouble(Accumulator / Dt) * Dt;
		Accumulator -= Owed;
		Stats.SimSecondsDropped += Owed;
		++Stats.FramesBehind;
	}
}

void UAAHeatBridgeSubsystem::StepOnce(float Dt)
{
	const double Start = FPlatformTime::Seconds();

	// The ambient temperature follows the game clock, and goes to the sim before every step.
	if (const UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr)
	{
		Sim->Heat.SetAmbientTemperature(static_cast<float>(Clock->GetAmbientKelvin()));
	}
	MixOpenings();
	ApplyOutdoorAir();
	Sim->Step(Dt);

	const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
	++Stats.Steps;
	Stats.LastStepMs = Ms;
	Stats.MaxStepMs = FMath::Max(Stats.MaxStepMs, Ms);
	TotalStepMs += Ms;
	OnSimStepped.Broadcast(Dt);
}

int32 UAAHeatBridgeSubsystem::AdvanceSim(double SimSeconds, bool bAdvanceClock, int32 MaxSteps, double MaxWallSeconds)
{
	if (!bReady || !(SimSeconds > 0.0))
	{
		return 0;
	}
	UAATimeOfDaySubsystem* Clock = bAdvanceClock && GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr;
	const double Dt = GetStepSeconds();
	const int64 Wanted = FMath::CeilToInt64(SimSeconds / Dt - 1.0e-9);
	const int32 StepsToTake = static_cast<int32>(FMath::Clamp<int64>(Wanted, 0, FMath::Max(0, MaxSteps)));
	const double Start = FPlatformTime::Seconds();
	int32 Taken = 0;
	for (; Taken < StepsToTake; ++Taken)
	{
		if ((Taken & 63) == 0 && FPlatformTime::Seconds() - Start > MaxWallSeconds)
		{
			break;
		}
		if (Clock)
		{
			Clock->AdvanceGameSeconds(Dt);
		}
		StepOnce(static_cast<float>(Dt));
	}
	return Taken;
}

void UAAHeatBridgeSubsystem::MixOpenings()
{
	// PLACEHOLDER for air moving through an open doorway.
	//
	// The sim on main has no airflow: heat only conducts from cell to cell and rises. Still air in
	// an open doorway then insulates better than the wall around it, and a door makes almost no
	// difference (measured: 0.05 K after ten sim minutes; see the report). Until rooms and openings
	// arrive with spec 003a, each open doorway gets a draught: every step the air in the doorway and
	// the air within 3 m on either side of it move part of the way to their common temperature. Heat
	// is moved, never made: what one side gives up, the other receives.
	const double Fraction = FMath::Clamp(static_cast<double>(UAAGameSettings::Get().OpeningMixPerStep), 0.0, 1.0);
	if (Fraction <= 0.0 || Openings.Num() == 0)
	{
		return;
	}
	const FAAGridBox SimBox = GetSimBox();

	struct FGroup
	{
		TArray<FIntVector, TInlineAllocator<32>> Cells;  // sim cells that are air
		double Mean = 0.0;                                // kelvin
	};
	auto Gather = [this, &SimBox](const FAAGridBox& GridBox, FGroup& Group)
	{
		const FAAGridBox Box = Clip(GridBox, SimBox);
		double Sum = 0.0;
		for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
		{
			for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
			{
				for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
				{
					const FIntVector Cell = FIntVector(X, Y, Z) + SimOffset;
					if (Sim->Heat.GetMaterial(Cell) == AirMaterial)
					{
						Group.Cells.Add(Cell);
						Sum += Sim->Heat.GetTemperature(Cell);
					}
				}
			}
		}
		Group.Mean = Group.Cells.Num() > 0 ? Sum / Group.Cells.Num() : 0.0;
	};
	// Moves two groups of air cells towards their common temperature. Every cell of a group shifts by
	// the same amount, so the pattern inside a group is kept.
	auto Mix = [this, Fraction](FGroup& A, FGroup& B)
	{
		const int32 NumA = A.Cells.Num();
		const int32 NumB = B.Cells.Num();
		if (NumA == 0 || NumB == 0 || FMath::Abs(A.Mean - B.Mean) < 1.0e-4)
		{
			return;
		}
		const double Capacity = Sim->Heat.GetHeatCapacity(FAACellBox(A.Cells[0], A.Cells[0] + FIntVector(1, 1, 1)));  // one air cell
		const double Common = (A.Mean * NumA + B.Mean * NumB) / (NumA + NumB);
		const double JoulesPerCellA = Capacity * Fraction * (Common - A.Mean);
		double TakenByA = 0.0;
		for (const FIntVector& Cell : A.Cells)
		{
			TakenByA += Sim->Heat.AddHeat(FAACellBox(Cell, Cell + FIntVector(1, 1, 1)), JoulesPerCellA);
		}
		const double JoulesPerCellB = -TakenByA / NumB;
		for (const FIntVector& Cell : B.Cells)
		{
			Sim->Heat.AddHeat(FAACellBox(Cell, Cell + FIntVector(1, 1, 1)), JoulesPerCellB);
		}
		A.Mean += Fraction * (Common - A.Mean);
		B.Mean += Fraction * (Common - B.Mean);
	};

	constexpr int32 Reach = 3;  // metres of air on each side that the draught stirs
	for (const FOpening& Opening : Openings)
	{
		// The doorway, widened by one cell to each side along the wall and one cell up, pushed 1 to
		// Reach cells out of the wall's plane on each side.
		const FIntVector Along(FMath::Abs(Opening.Normal.Y), FMath::Abs(Opening.Normal.X), 0);
		const FAAGridBox Wide(Opening.Cells.Min - Along, Opening.Cells.Max + Along + FIntVector(0, 0, 1));
		auto Pushed = [&Wide](const FIntVector& Direction)
		{
			const FIntVector Near = Direction;
			const FIntVector Far = Direction * Reach;
			return FAAGridBox(
				FIntVector(Wide.Min.X + FMath::Min(Near.X, Far.X), Wide.Min.Y + FMath::Min(Near.Y, Far.Y), Wide.Min.Z),
				FIntVector(Wide.Max.X + FMath::Max(Near.X, Far.X), Wide.Max.Y + FMath::Max(Near.Y, Far.Y), Wide.Max.Z));
		};
		FGroup Inside;
		FGroup Doorway;
		FGroup Outside;
		Gather(Pushed(FIntVector(0, 0, 0) - Opening.Normal), Inside);
		Gather(Opening.Cells, Doorway);
		Gather(Pushed(Opening.Normal), Outside);
		Mix(Inside, Doorway);
		Mix(Doorway, Outside);
	}
}

void UAAHeatBridgeSubsystem::RefreshCells(const FAAGridBox& GridBox)
{
	const FAAGridBox Box = Clip(GridBox, GetSimBox());
	if (!bReady || Box.IsEmpty())
	{
		return;
	}

	// What the cells are with nothing built: ground below z = 0, air above.
	const FAAGridBox Below = Clip(Box, FAAGridBox(FIntVector(MIN_int32, MIN_int32, MIN_int32), FIntVector(MAX_int32, MAX_int32, GroundTopZ)));
	const FAAGridBox Above = Clip(Box, FAAGridBox(FIntVector(MIN_int32, MIN_int32, GroundTopZ), FIntVector(MAX_int32, MAX_int32, MAX_int32)));
	if (!Below.IsEmpty())
	{
		Sim->Heat.SetMaterial(ToSim(Below), GroundMaterial);
	}
	if (!Above.IsEmpty())
	{
		Sim->Heat.SetMaterial(ToSim(Above), AirMaterial);
	}

	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Build == nullptr)
	{
		UpdateSkyFloor(Box);
		return;
	}
	// Then every piece that touches the box, in a fixed order: slabs, walls, open doorways, machines.
	// A piece is written whole (clipped to the sim box), which is harmless: its cells are its own.
	const FAAGridBox SimBox = GetSimBox();
	for (int32 Pass = 0; Pass < 4; ++Pass)
	{
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			const FAAGridBox Cells = Clip(AABuild::GetCells(Piece), SimBox);
			if (Cells.IsEmpty() || !Cells.Intersects(Box))
			{
				continue;
			}
			if (Pass == 0 && Piece.Type == EAAPieceType::Foundation)
			{
				Sim->Heat.SetMaterial(ToSim(Cells), FoundationMaterial);
			}
			else if (Pass == 0 && Piece.Type == EAAPieceType::Roof)
			{
				Sim->Heat.SetMaterial(ToSim(Cells), RoofMaterial);
			}
			else if (Pass == 1 && AABuild::IsWall(Piece.Type))
			{
				// TEMPORARY: the cells along the wall's inside face. Walls move onto cell faces with spec 003a.
				Sim->Heat.SetMaterial(ToSim(Cells), WallMaterial);
			}
			else if (Pass == 2 && Piece.Type == EAAPieceType::DoorWall && Piece.bDoorOpen)
			{
				const FAAGridBox Door = Clip(AABuild::GetDoorCells(Piece), SimBox);
				if (!Door.IsEmpty())
				{
					Sim->Heat.SetMaterial(ToSim(Door), AirMaterial);
				}
			}
			else if (Pass == 3 && AABuild::IsMachine(Piece.Type))
			{
				Sim->Heat.SetMaterial(ToSim(Cells), MachineMaterial);
			}
		}
	}
	UpdateSkyFloor(Box);
}

int32 UAAHeatBridgeSubsystem::GetSkyFloor(int32 GridX, int32 GridY) const
{
	const int32 X = GridX + SimOffset.X;
	const int32 Y = GridY + SimOffset.Y;
	if (X < 0 || X >= BoxCellsX || Y < 0 || Y >= BoxCellsY || !SkyFloor.IsValidIndex(Y * BoxCellsX + X))
	{
		return GroundTopZ;
	}
	return SkyFloor[Y * BoxCellsX + X];
}

void UAAHeatBridgeSubsystem::UpdateSkyFloor(const FAAGridBox& GridBox)
{
	// For every column of the box: go down from the top of the sim box until something is not air.
	const FAAGridBox SimBox = GetSimBox();
	const FAAGridBox Box = Clip(GridBox, SimBox);
	if (!bReady || Box.IsEmpty() || SkyFloor.Num() != BoxCellsX * BoxCellsY)
	{
		return;
	}
	for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
	{
		for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
		{
			int32 Floor = SimBox.Max.Z;
			while (Floor > SimBox.Min.Z && Sim->Heat.GetMaterial(FIntVector(X, Y, Floor - 1) + SimOffset) == AirMaterial)
			{
				--Floor;
			}
			int8& Stored = SkyFloor[(Y + SimOffset.Y) * BoxCellsX + (X + SimOffset.X)];
			if (Stored != Floor)
			{
				Stored = static_cast<int8>(Floor);
				bOutdoorBoxesDirty = true;
			}
		}
	}
}

void UAAHeatBridgeSubsystem::ApplyOutdoorAir()
{
	// STAND-IN for wind, off by default. See SetOutdoorAirFollowsAmbient.
	if (!bOutdoorAir)
	{
		StepsSinceOutdoorPass = 0;
		return;
	}
	if (++StepsSinceOutdoorPass < FMath::Max(1, UAAGameSettings::Get().OutdoorAirEverySteps))
	{
		return;
	}
	StepsSinceOutdoorPass = 0;

	const FAAGridBox SimBox = GetSimBox();
	if (bOutdoorBoxesDirty)
	{
		// The open air as few boxes: everything above the highest thing built, as one box, and
		// below that one box per run of columns with the same sky floor.
		bOutdoorBoxesDirty = false;
		OutdoorBoxes.Reset();
		int32 Highest = GroundTopZ;
		for (const int8 Floor : SkyFloor)
		{
			Highest = FMath::Max(Highest, static_cast<int32>(Floor));
		}
		if (Highest < SimBox.Max.Z)
		{
			OutdoorBoxes.Add(FAAGridBox(FIntVector(SimBox.Min.X, SimBox.Min.Y, Highest), SimBox.Max));
		}
		for (int32 Y = 0; Y < BoxCellsY; ++Y)
		{
			int32 RunStart = 0;
			for (int32 X = 1; X <= BoxCellsX; ++X)
			{
				const int32 RunFloor = SkyFloor[Y * BoxCellsX + RunStart];
				if (X == BoxCellsX || SkyFloor[Y * BoxCellsX + X] != RunFloor)
				{
					if (RunFloor < Highest)
					{
						OutdoorBoxes.Add(FAAGridBox(
							FIntVector(RunStart - SimOffset.X, Y - SimOffset.Y, RunFloor),
							FIntVector(X - SimOffset.X, Y - SimOffset.Y + 1, Highest)));
					}
					RunStart = X;
				}
			}
		}
	}

	const float AmbientKelvin = Sim->Heat.GetParams().AmbientTemperature;
	for (const FAAGridBox& Box : OutdoorBoxes)
	{
		Sim->Heat.SetTemperature(ToSim(Box), AmbientKelvin);
	}
}

void UAAHeatBridgeSubsystem::HandlePieceChanged(const FAAPiece& Piece, EAAPieceChange Change)
{
	if (!bReady)
	{
		return;
	}
	const FAAGridBox Cells = Clip(AABuild::GetCells(Piece), GetSimBox());
	const UAAGameSettings& Settings = UAAGameSettings::Get();

	auto DropOpening = [this](int32 PieceId)
	{
		Openings.RemoveAll([PieceId](const FOpening& Opening) { return Opening.PieceId == PieceId; });
	};
	auto AddOpening = [this](const FAAPiece& Door)
	{
		FOpening Opening;
		Opening.PieceId = Door.Id;
		Opening.Cells = AABuild::GetDoorCells(Door);
		Opening.Normal = AABuild::WallNormal(Door.Rotation);
		Openings.Add(Opening);
	};

	switch (Change)
	{
	case EAAPieceChange::Added:
	{
		// New material arrives cold: at the ambient temperature. A foundation replaces ground and
		// keeps the ground's temperature.
		if (Piece.Type != EAAPieceType::Foundation && !Cells.IsEmpty())
		{
			Sim->Heat.SetTemperature(ToSim(Cells), Sim->Heat.GetParams().AmbientTemperature);
		}
		RefreshCells(Cells);
		if (AABuild::IsMachine(Piece.Type) && !Cells.IsEmpty())
		{
			// PLACEHOLDER powers and limits (Config/DefaultGame.ini).
			const float Watts = Piece.Type == EAAPieceType::Stove ? Settings.StoveWatts : Settings.BloomeryWatts;
			const int32 Machine = Sim->Heat.AddMachine(ToSim(Cells), Watts,
				Settings.MachineWarnCelsius + static_cast<float>(KelvinOffset),
				Settings.MachineTripCelsius + static_cast<float>(KelvinOffset),
				Settings.MachineResetCelsius + static_cast<float>(KelvinOffset),
				MachineMaterial);
			if (Machine >= 0)
			{
				MachineOfPiece.Add(Piece.Id, Machine);
			}
			else
			{
				UE_LOG(LogAboveAmbient, Warning, TEXT("Heat bridge: the sim refused the machine of piece %d"), Piece.Id);
			}
		}
		if (Piece.Type == EAAPieceType::DoorWall && Piece.bDoorOpen)
		{
			AddOpening(Piece);
		}
		break;
	}

	case EAAPieceChange::Removed:
		if (const int32* Machine = MachineOfPiece.Find(Piece.Id))
		{
			// The sim has no call to remove a machine: it is switched off and left behind.
			Sim->Heat.SetMachineEnabled(*Machine, false);
			MachineOfPiece.Remove(Piece.Id);
		}
		DropOpening(Piece.Id);
		RefreshCells(Cells);
		break;

	case EAAPieceChange::DoorToggled:
		DropOpening(Piece.Id);
		if (Piece.bDoorOpen)
		{
			AddOpening(Piece);
		}
		RefreshCells(AABuild::GetDoorCells(Piece));
		break;
	}
}

double UAAHeatBridgeSubsystem::GetAmbientCelsius() const
{
	if (bReady)
	{
		return Sim->Heat.GetParams().AmbientTemperature - KelvinOffset;
	}
	const UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr;
	return Clock ? Clock->GetAmbientCelsius() : 0.0;
}

double UAAHeatBridgeSubsystem::GetCellCelsius(const FIntVector& GridCell) const
{
	if (!bReady || !GetSimBox().ContainsCell(GridCell))
	{
		return GetAmbientCelsius();
	}
	return Sim->Heat.GetTemperature(GridCell + SimOffset) - KelvinOffset;
}

double UAAHeatBridgeSubsystem::GetCelsiusAt(const FVector& WorldCm) const
{
	return GetCellCelsius(AABuild::WorldToCell(WorldCm));
}

double UAAHeatBridgeSubsystem::GetSurfaceCelsius(const FVector& WorldCm, const FVector& Normal) const
{
	return GetCelsiusAt(WorldCm - Normal.GetSafeNormal() * 5.0);
}

double UAAHeatBridgeSubsystem::GetMeanAirCelsius(const FAAGridBox& GridBox, bool* bOutAny) const
{
	const FAAGridBox Box = Clip(GridBox, GetSimBox());
	double Sum = 0.0;
	int64 Count = 0;
	if (bReady && !Box.IsEmpty())
	{
		for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
		{
			for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
			{
				for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
				{
					const FIntVector Cell = FIntVector(X, Y, Z) + SimOffset;
					if (Sim->Heat.GetMaterial(Cell) == AirMaterial)
					{
						Sum += Sim->Heat.GetTemperature(Cell);
						++Count;
					}
				}
			}
		}
	}
	if (bOutAny)
	{
		*bOutAny = Count > 0;
	}
	return Count > 0 ? Sum / Count - KelvinOffset : GetAmbientCelsius();
}

bool UAAHeatBridgeSubsystem::IsAirCell(const FIntVector& GridCell) const
{
	return bReady && GetSimBox().ContainsCell(GridCell) && Sim->Heat.GetMaterial(GridCell + SimOffset) == AirMaterial;
}

FString UAAHeatBridgeSubsystem::GetCellMaterialName(const FIntVector& GridCell) const
{
	if (!bReady || !GetSimBox().ContainsCell(GridCell))
	{
		return TEXT("air");
	}
	return Sim->Heat.GetMaterials()[Sim->Heat.GetMaterial(GridCell + SimOffset)].Name;
}

bool UAAHeatBridgeSubsystem::GetMachineState(int32 PieceId, double& OutCelsius, bool& bOutRunning, double& OutSpeed) const
{
	const int32* Index = bReady ? MachineOfPiece.Find(PieceId) : nullptr;
	if (Index == nullptr || *Index < 0 || *Index >= Sim->Heat.NumMachines())
	{
		return false;
	}
	const FAAMachine& Machine = Sim->Heat.GetMachine(*Index);
	OutCelsius = Machine.MeanTemperature - KelvinOffset;
	bOutRunning = Machine.bEnabled && Machine.State == EAAMachineState::Running;
	OutSpeed = Machine.Speed;
	return true;
}

void UAAHeatBridgeSubsystem::CopyLayerKelvin(int32 GridZ, TArray<float>& Out) const
{
	Out.Reset();
	if (bReady)
	{
		Sim->Heat.CopySlice(GridZ + SimOffset.Z, 0, 0, BoxCellsX, BoxCellsY, Out);
	}
}

// ---- STUBS (lead, spec 004): the B3 agent fills these in when the sim has rooms, fires and stores ----

bool UAAHeatBridgeSubsystem::GetMachineView(int32 PieceId, FAAMachineView& Out) const
{
	double Celsius = 0.0;
	double Speed = 0.0;
	bool bRunning = false;
	if (!GetMachineState(PieceId, Celsius, bRunning, Speed))
	{
		return false;
	}
	Out = FAAMachineView();
	Out.PieceId = PieceId;
	Out.FeltCelsius = Out.BodyCelsius = Celsius;
	Out.Speed = Speed;
	if (const TArray<FName>* List = StandInRecipes.Find(PieceId))
	{
		Out.Recipes = *List;
	}
	Out.bOn = !StandInOff.Contains(PieceId);
	return true;
}

bool UAAHeatBridgeSubsystem::GetRoomView(const FVector& WorldCm, FAARoomView& Out, bool /*bWithWayOut*/) const
{
	Out = FAARoomView();
	Out.Celsius = GetCelsiusAt(WorldCm);
	return bReady;
}

TArray<FAARecipeView> UAAHeatBridgeSubsystem::GetRecipesFor(EAAPieceType Type) const
{
	static const TMap<EAAPieceType, FString> Buildings = {
		{ EAAPieceType::Kiln, TEXT("kiln") }, { EAAPieceType::Bloomery, TEXT("shaft_furnace") }, { EAAPieceType::Crusher, TEXT("crusher") },
		{ EAAPieceType::Press, TEXT("press") }, { EAAPieceType::Assembler, TEXT("assembler") } };
	static const TMap<FName, FText> Names = {
		{ TEXT("charcoal"), NSLOCTEXT("AboveAmbient", "Recipe_charcoal", "Charcoal") },
		{ TEXT("bricks"), NSLOCTEXT("AboveAmbient", "Recipe_bricks", "Bricks") },
		{ TEXT("quicklime"), NSLOCTEXT("AboveAmbient", "Recipe_quicklime", "Quicklime") },
		{ TEXT("crushed_ore"), NSLOCTEXT("AboveAmbient", "Recipe_crushed_ore", "Crushed ore") },
		{ TEXT("iron_bloom"), NSLOCTEXT("AboveAmbient", "Recipe_iron_bloom", "Iron bloom") },
		{ TEXT("wrought_iron"), NSLOCTEXT("AboveAmbient", "Recipe_wrought_iron", "Iron bars") },
		{ TEXT("iron_plate_and_rod"), NSLOCTEXT("AboveAmbient", "Recipe_iron_plate_and_rod", "Plates and rods") },
		{ TEXT("annealed_copper"), NSLOCTEXT("AboveAmbient", "Recipe_annealed_copper", "Soft copper") },
		{ TEXT("copper_wire"), NSLOCTEXT("AboveAmbient", "Recipe_copper_wire", "Copper wire") },
		{ TEXT("frame"), NSLOCTEXT("AboveAmbient", "Recipe_frame", "Frame") },
		{ TEXT("coil"), NSLOCTEXT("AboveAmbient", "Recipe_coil", "Coil") } };

	TArray<FAARecipeView> Result;
	const FString* Building = Buildings.Find(Type);
	FAAComponentTable Components;
	FAAItemTable Items;
	FAABuildingTable BuildingTable;
	FAARecipeTable Recipes;
	FString Error;
	if (Building == nullptr || !Components.LoadDefault(Error) || !Items.LoadDefault(Components, Error) || !BuildingTable.LoadDefault(Error)
		|| !Recipes.LoadDefault(Components, Items, BuildingTable, Error))
	{
		return Result;
	}
	for (int32 Index = 0; Index < Recipes.Num(); ++Index)
	{
		const FAARecipe& Recipe = Recipes[Index];
		if (BuildingTable[Recipe.Building].Name != *Building)
		{
			continue;
		}
		FAARecipeView View;
		View.Id = *Recipe.Name;
		const FText* Name = Names.Find(View.Id);
		View.Name = Name ? *Name : FText::FromString(Recipe.Name);
		for (const FAARecipeInput& Input : Recipe.Inputs)
		{
			View.In.Add(*Items[Input.Item].Name, Input.Amount);
		}
		for (const FAARecipeOutput& Output : Recipe.Outputs)
		{
			View.Out.Add(*Items[Output.Item].Name, Output.Amount);
		}
		View.BatchSeconds = Recipe.BatchSeconds;
		Result.Add(View);
	}
	return Result;
}

bool UAAHeatBridgeSubsystem::SetRecipes(int32 PieceId, const TArray<FName>& Recipes)
{
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	const FAAPiece* Piece = Build ? Build->FindPiece(PieceId) : nullptr;
	if (Piece == nullptr || !AABuild::IsMachine(Piece->Type))
	{
		return false;
	}
	const TArray<FAARecipeView> Possible = GetRecipesFor(Piece->Type);
	for (const FName Id : Recipes)
	{
		if (!Possible.ContainsByPredicate([Id](const FAARecipeView& View) { return View.Id == Id; }))
		{
			return false;
		}
	}
	StandInRecipes.Add(PieceId, Recipes);
	return true;
}

bool UAAHeatBridgeSubsystem::SetMachineOn(int32 PieceId, bool bOn)
{
	if (bOn)
	{
		StandInOff.Remove(PieceId);
	}
	else
	{
		StandInOff.Add(PieceId);
	}
	return true;
}

namespace
{
	bool IsStorePiece(const UWorld* World, int32 PieceId)
	{
		const UAABuildSubsystem* Build = World ? World->GetSubsystem<UAABuildSubsystem>() : nullptr;
		const FAAPiece* Piece = Build ? Build->FindPiece(PieceId) : nullptr;
		return Piece && Piece->Type == EAAPieceType::Store;
	}

	bool AreKnownAndPositive(const FAAGoods& Goods)
	{
		for (const FAAGoodsLine& Line : Goods.Lines)
		{
			if (!AAGoods::AllItems().Contains(Line.Item) || !(Line.Quantity > 0.0) || !FMath::IsFinite(Line.Quantity))
			{
				return false;
			}
		}
		return true;
	}
}

bool UAAHeatBridgeSubsystem::GetStoreGoods(int32 StorePieceId, FAAGoods& Out) const
{
	Out = FAAGoods();
	if (!IsStorePiece(GetWorld(), StorePieceId))
	{
		return false;
	}
	if (const FAAGoods* Goods = StandInStores.Find(StorePieceId))
	{
		Out = *Goods;
	}
	return true;
}

double UAAHeatBridgeSubsystem::CountGoods(int32 StorePieceId, FName Item) const
{
	const FAAGoods* Goods = StandInStores.Find(StorePieceId);
	return Goods ? Goods->Count(Item) : 0.0;
}

bool UAAHeatBridgeSubsystem::PutGoods(int32 StorePieceId, const FAAGoods& Goods)
{
	if (!IsStorePiece(GetWorld(), StorePieceId) || !AreKnownAndPositive(Goods))
	{
		return false;
	}
	StandInStores.FindOrAdd(StorePieceId).Add(Goods);
	return true;
}

bool UAAHeatBridgeSubsystem::TakeGoods(int32 StorePieceId, const FAAGoods& Goods)
{
	if (!IsStorePiece(GetWorld(), StorePieceId) || !AreKnownAndPositive(Goods))
	{
		return false;
	}
	for (const FAAGoodsLine& Line : Goods.Lines)
	{
		if (CountGoods(StorePieceId, Line.Item) < Line.Quantity - AAGoods::Tolerance)
		{
			return false;
		}
	}
	StandInStores.FindOrAdd(StorePieceId).Add(Goods, -1.0);
	return true;
}

bool UAAHeatBridgeSubsystem::MoveAllGoods(int32 FromStorePieceId, int32 ToStorePieceId)
{
	if (FromStorePieceId == ToStorePieceId || !IsStorePiece(GetWorld(), FromStorePieceId) || !IsStorePiece(GetWorld(), ToStorePieceId))
	{
		return false;
	}
	FAAGoods Goods;
	StandInStores.RemoveAndCopyValue(FromStorePieceId, Goods);
	StandInStores.FindOrAdd(ToStorePieceId).Add(Goods);
	return true;
}

double UAAHeatBridgeSubsystem::GetMadeSoFar(FName /*Item*/) const { return 0.0; }
bool UAAHeatBridgeSubsystem::IsIronBeingMade() const { return false; }

FAAHeatBridgeStats UAAHeatBridgeSubsystem::GetStats() const
{
	FAAHeatBridgeStats Result = Stats;
	Result.MeanStepMs = Stats.Steps > 0 ? TotalStepMs / static_cast<double>(Stats.Steps) : 0.0;
	if (bReady)
	{
		const FAAHeatStats Heat = Sim->Heat.GetStats();
		Result.Chunks = Heat.NumChunks;
		Result.ChunksAwake = Heat.NumAwake;
		Result.Machines = MachineOfPiece.Num();
	}
	return Result;
}

void UAAHeatBridgeSubsystem::ResetStats()
{
	Stats = FAAHeatBridgeStats();
	TotalStepMs = 0.0;
}

uint64 UAAHeatBridgeSubsystem::GetStepCount() const
{
	return Sim.IsValid() ? Sim->GetTickCount() : 0;
}
