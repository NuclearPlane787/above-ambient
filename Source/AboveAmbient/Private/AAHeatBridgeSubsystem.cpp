#include "AAHeatBridgeSubsystem.h"

// The only file of the game module that includes the simulation. Keep it that way: when spec 003a
// changes the AASim API, this is the one class to update.
#include "AASimWorld.h"

#include "AAGameSettings.h"
#include "AASaveSubsystem.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/Base64.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"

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

	/** A copy of a chunk is out of date when a cell has moved this far. The visor's palette has steps of 0.35 K. */
	constexpr float ChunkRevisionKelvin = 0.02f;

	const FName SimSectionName(TEXT("sim"));
	constexpr int32 SimSectionOrder = 20;  // after the pieces it speaks of
	/** A save that claims to unpack to more than this is taken as damage. The box takes about 7 MB. */
	constexpr int32 MaxSavedSimBytes = 256 * 1024 * 1024;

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

	// ---- STAND-IN until the sim has walls on faces, rooms and openings (second half of B3) ----
	//
	// Walls and roofs lie on cell faces; this sim is still given cells. So a wall goes into it as the row
	// of cells along its inside (the side away from its normal), and a roof as the layer of cells above
	// its underside. Where a machine stands right against the inside of a wall, its cells win.

	/** Moves a rectangle of faces to the cells that stand in for it. */
	FAAGridBox StandInCells(const FAAPiece& Piece, const FAAFaceBox& Faces)
	{
		// A face is named by the cell on its high side. That is a wall's inside if it faces a negative direction.
		const FIntVector Normal = AABuild::WallNormal(Piece.Rotation);
		return AABuild::IsWall(Piece.Type) && Normal.X + Normal.Y > 0
			? FAAGridBox(Faces.Cells.Min - Normal, Faces.Cells.Max - Normal)
			: Faces.Cells;
	}

	/** The cells that a piece fills in the sim. */
	FAAGridBox StandInCells(const FAAPiece& Piece)
	{
		return AABuild::IsWall(Piece.Type) || AABuild::IsRoof(Piece.Type) ? StandInCells(Piece, AABuild::GetFaces(Piece)) : AABuild::GetCells(Piece);
	}

	/** Those of them that are air while its door or vent is open. */
	FAAGridBox StandInOpeningCells(const FAAPiece& Piece)
	{
		return AABuild::HasOpening(Piece.Type) ? StandInCells(Piece, AABuild::GetOpeningFaces(Piece)) : FAAGridBox();
	}
}

struct UAAHeatBridgeSubsystem::FSavedSim
{
	TUniquePtr<FAASimWorld> World;
	TMap<int32, int32> Machines;  // piece, sim machine
	double SecondsOwed = 0.0;     // the part of a step that time has gone on by since the last one
	int32 StepsSinceOutdoorPass = 0;
	// STAND-INS, as in the bridge.
	TMap<int32, FAAGoods> Stores;
	TMap<int32, TArray<FName>> Recipes;
	TSet<int32> Off;
};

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
	UAATimeOfDaySubsystem* Clock = Collection.InitializeDependency<UAATimeOfDaySubsystem>();
	UAABuildSubsystem* Build = Collection.InitializeDependency<UAABuildSubsystem>();

	bReady = false;
	Accumulator = 0.0;
	Stats = FAAHeatBridgeStats();
	TotalStepMs = 0.0;
	MachineOfPiece.Reset();
	ChunkWatches.Reset();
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
	if (Clock)
	{
		Clock->SetDrivenBySim(true);
	}

	if (Build)
	{
		PieceChangedHandle = Build->OnPieceChanged.AddUObject(this, &UAAHeatBridgeSubsystem::HandlePieceChanged);
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			HandlePieceChanged(Piece, EAAPieceChange::Added);
		}
	}

	if (UAASaveSubsystem* Saves = Collection.InitializeDependency<UAASaveSubsystem>())
	{
		// The section speaks of pieces: it reads those of the same save, not the ones in the world.
		auto Read = [this](const FJsonObject& Saved, FSavedSim& Out, FString& OutError)
		{
			const UAASaveSubsystem* InHand = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr;
			const FJsonObject* SavedPieces = InHand ? InHand->FindSectionInHand(TEXT("pieces")) : nullptr;
			UAABuildSubsystem::FSavedPieces Pieces;
			if (SavedPieces == nullptr || !UAABuildSubsystem::ReadSaved(*SavedPieces, Pieces, OutError))
			{
				OutError = TEXT("the pieces it speaks of are missing");
				return false;
			}
			return ReadSaved(Saved, Pieces.Pieces, Out, OutError);
		};
		FAASaveSection Section;
		Section.Name = SimSectionName;
		Section.Order = SimSectionOrder;
		Section.Save = [this]() { return Save(); };
		Section.Check = [Read](const FJsonObject& Saved, FString& OutError)
		{
			FSavedSim NotUsed;
			return Read(Saved, NotUsed, OutError);
		};
		Section.Load = [this, Read](const FJsonObject& Saved)
		{
			FSavedSim Loaded;
			FString Error;
			if (Read(Saved, Loaded, Error))
			{
				Load(Loaded);
			}
			else
			{
				UE_LOG(LogAboveAmbient, Error, TEXT("Heat bridge: a checked save did not load (%s)"), *Error);
			}
		};
		Saves->AddSection(Section);
	}
}

void UAAHeatBridgeSubsystem::Deinitialize()
{
	if (UAASaveSubsystem* Saves = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr)
	{
		Saves->RemoveSection(SimSectionName);
	}
	if (UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr)
	{
		Build->OnPieceChanged.Remove(PieceChangedHandle);
	}
	if (UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr)
	{
		Clock->SetDrivenBySim(false);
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

	UAATimeOfDaySubsystem* Clock = GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>();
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
		StepOnce(Dt, /*bAdvanceClock*/ true);
		Accumulator -= Dt;
		++StepsThisFrame;
	}

	// Still a whole step or more owed: the sim fell behind. Drop what is owed, so the sim runs slow
	// instead of trying to catch up at the cost of frames. The clock only counts steps: it runs slow too.
	if (Accumulator >= Dt)
	{
		const double Owed = FMath::FloorToDouble(Accumulator / Dt) * Dt;
		Accumulator -= Owed;
		Stats.SimSecondsDropped += Owed;
		++Stats.FramesBehind;
	}
	if (Clock)
	{
		Clock->SetSecondsSinceStep(Accumulator);
	}
}

void UAAHeatBridgeSubsystem::StepOnce(double Dt, bool bAdvanceClock)
{
	const double Start = FPlatformTime::Seconds();

	// The clock counts the sim's steps. The ambient temperature follows it, and goes to the sim before every step.
	if (UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr)
	{
		if (bAdvanceClock)
		{
			Clock->AdvanceGameSeconds(Dt);
		}
		Sim->Heat.SetAmbientTemperature(static_cast<float>(Clock->GetAmbientKelvin()));
	}
	MixOpenings();
	ApplyOutdoorAir();
	Sim->Step(static_cast<float>(Dt));
	++StateNumber;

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
		StepOnce(Dt, bAdvanceClock);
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
		// Reach cells out of the wall's plane on each side. (The vent of a roof: pushed up and down.)
		const FIntVector Along(FMath::Abs(Opening.Normal.Y), FMath::Abs(Opening.Normal.X), 0);
		const FAAGridBox Wide(Opening.Cells.Min - Along, Opening.Cells.Max + Along + FIntVector(0, 0, Opening.Normal.Z != 0 ? 0 : 1));
		auto Pushed = [&Wide](const FIntVector& Direction)
		{
			const FIntVector Near = Direction;
			const FIntVector Far = Direction * Reach;
			return FAAGridBox(
				FIntVector(Wide.Min.X + FMath::Min(Near.X, Far.X), Wide.Min.Y + FMath::Min(Near.Y, Far.Y), Wide.Min.Z + FMath::Min(Near.Z, Far.Z)),
				FIntVector(Wide.Max.X + FMath::Max(Near.X, Far.X), Wide.Max.Y + FMath::Max(Near.Y, Far.Y), Wide.Max.Z + FMath::Max(Near.Z, Far.Z)));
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
	// Then every piece that touches the box, in a fixed order: slabs, walls, open doorways and vents,
	// machines. Only cells of this box are written: pieces may claim the same cell here (a wall along a
	// machine), and outside the box nobody would put the right one back.
	for (int32 Pass = 0; Pass < 4; ++Pass)
	{
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			const FAAGridBox Cells = Clip(StandInCells(Piece), Box);
			if (Cells.IsEmpty())
			{
				continue;
			}
			if (Pass == 0 && Piece.Type == EAAPieceType::Foundation)
			{
				Sim->Heat.SetMaterial(ToSim(Cells), FoundationMaterial);
			}
			else if (Pass == 0 && AABuild::IsRoof(Piece.Type))
			{
				Sim->Heat.SetMaterial(ToSim(Cells), RoofMaterial);
			}
			else if (Pass == 1 && AABuild::IsWall(Piece.Type))
			{
				Sim->Heat.SetMaterial(ToSim(Cells), WallMaterial);
			}
			else if (Pass == 2 && Piece.bDoorOpen)
			{
				const FAAGridBox Opening = Clip(StandInOpeningCells(Piece), Box);
				if (!Opening.IsEmpty())
				{
					Sim->Heat.SetMaterial(ToSim(Opening), AirMaterial);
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

void UAAHeatBridgeSubsystem::AddOpening(const FAAPiece& Piece)
{
	FOpening Opening;
	Opening.PieceId = Piece.Id;
	Opening.Cells = StandInOpeningCells(Piece);
	Opening.Normal = AABuild::IsRoof(Piece.Type) ? FIntVector(0, 0, 1) : AABuild::WallNormal(Piece.Rotation);
	Openings.Add(Opening);
	// Always in the same order, whatever was opened first: a loaded game must go on as the saved one would have.
	Openings.Sort([](const FOpening& A, const FOpening& B) { return A.PieceId < B.PieceId; });
}

void UAAHeatBridgeSubsystem::HandlePieceChanged(const FAAPiece& Piece, EAAPieceChange Change)
{
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (!bReady || (Build && Build->IsLoading()))
	{
		return;  // the sim of a saved game knows the pieces that come with it
	}
	++StateNumber;
	const FAAGridBox Cells = Clip(StandInCells(Piece), GetSimBox());
	const UAAGameSettings& Settings = UAAGameSettings::Get();

	auto DropOpening = [this](int32 PieceId)
	{
		Openings.RemoveAll([PieceId](const FOpening& Opening) { return Opening.PieceId == PieceId; });
	};

	switch (Change)
	{
	case EAAPieceChange::Added:
	{
		// New material arrives cold: at the ambient temperature. A foundation replaces ground and
		// keeps the ground's temperature. A wall along a machine leaves the machine's cells alone.
		if (AABuild::IsMachine(Piece.Type) && !Cells.IsEmpty())
		{
			Sim->Heat.SetTemperature(ToSim(Cells), Sim->Heat.GetParams().AmbientTemperature);
		}
		else if (AABuild::IsWall(Piece.Type) || AABuild::IsRoof(Piece.Type))
		{
			for (int32 Z = Cells.Min.Z; Z < Cells.Max.Z; ++Z)
			{
				for (int32 Y = Cells.Min.Y; Y < Cells.Max.Y; ++Y)
				{
					for (int32 X = Cells.Min.X; X < Cells.Max.X; ++X)
					{
						const FIntVector Cell = FIntVector(X, Y, Z) + SimOffset;
						if (Sim->Heat.GetMaterial(Cell) != MachineMaterial)
						{
							Sim->Heat.SetTemperature(FAACellBox(Cell, Cell + FIntVector(1, 1, 1)), Sim->Heat.GetParams().AmbientTemperature);
						}
					}
				}
			}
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
		if (AABuild::HasOpening(Piece.Type) && Piece.bDoorOpen)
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
		StandInStores.Remove(Piece.Id);
		StandInRecipes.Remove(Piece.Id);
		StandInOff.Remove(Piece.Id);
		DropOpening(Piece.Id);
		RefreshCells(Cells);
		break;

	case EAAPieceChange::DoorToggled:
		DropOpening(Piece.Id);
		if (Piece.bDoorOpen)
		{
			AddOpening(Piece);
		}
		RefreshCells(StandInOpeningCells(Piece));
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

FIntVector UAAHeatBridgeSubsystem::GetChunkCount()
{
	static_assert(ChunkCells == FAAHeatWorld::ChunkSize, "the visor's chunks are the sim's");
	return FIntVector(BoxCellsX / ChunkCells, BoxCellsY / ChunkCells, BoxCellsZ / ChunkCells);
}

bool UAAHeatBridgeSubsystem::CopyChunk(const FIntVector& Chunk, TArrayView<float> OutKelvin, TArrayView<uint8> OutZones) const
{
	const FIntVector Count = GetChunkCount();
	if (!bReady || Chunk.X < 0 || Chunk.Y < 0 || Chunk.Z < 0 || Chunk.X >= Count.X || Chunk.Y >= Count.Y || Chunk.Z >= Count.Z
		|| OutKelvin.Num() != CellsPerChunk || OutZones.Num() != CellsPerChunk)
	{
		return false;
	}
	// STAND-IN: the new sim gives a chunk with the outdoors as it should be, and knows its rooms. Here a cell
	// is outdoors if it is air with open sky above it, or ground under open sky, and every material is a zone.
	const float Outdoors = Sim->Heat.GetParams().AmbientTemperature;
	const FIntVector First = Chunk * ChunkCells;
	int32 HighestFloor = GroundTopZ;
	for (int32 Y = First.Y; Y < First.Y + ChunkCells; ++Y)
	{
		for (int32 X = First.X; X < First.X + ChunkCells; ++X)
		{
			HighestFloor = FMath::Max(HighestFloor, static_cast<int32>(SkyFloor[Y * BoxCellsX + X]));
		}
	}
	TArray<float> Layer;
	int32 Index = 0;
	for (int32 Z = First.Z; Z < First.Z + ChunkCells; ++Z)
	{
		const int32 GridZ = Z - SimOffset.Z;
		if (GridZ >= HighestFloor || (GridZ < GroundTopZ && HighestFloor <= GroundTopZ))
		{
			// Nothing built here: the sim need not be asked.
			for (const int32 End = Index + ChunkCells * ChunkCells; Index < End; ++Index)
			{
				OutKelvin[Index] = Outdoors;
				OutZones[Index] = 0;
			}
			continue;
		}
		Layer.Reset();
		Sim->Heat.CopySlice(Z, First.X, First.Y, First.X + ChunkCells, First.Y + ChunkCells, Layer);
		int32 InLayer = 0;
		for (int32 Y = First.Y; Y < First.Y + ChunkCells; ++Y)
		{
			for (int32 X = First.X; X < First.X + ChunkCells; ++X, ++Index, ++InLayer)
			{
				const int32 Floor = SkyFloor[Y * BoxCellsX + X];
				const bool bOutdoors = GridZ >= Floor || (GridZ < GroundTopZ && Floor <= GroundTopZ);
				OutZones[Index] = bOutdoors ? 0 : static_cast<uint8>(FMath::Clamp(1 + Sim->Heat.GetMaterial(FIntVector(X, Y, Z)), 1, 255));
				OutKelvin[Index] = bOutdoors || !Layer.IsValidIndex(InLayer) ? Outdoors : Layer[InLayer];
			}
		}
	}
	return true;
}

uint32 UAAHeatBridgeSubsystem::GetChunkRevision(const FIntVector& Chunk) const
{
	const FIntVector Count = GetChunkCount();
	if (!bReady || Chunk.X < 0 || Chunk.Y < 0 || Chunk.Z < 0 || Chunk.X >= Count.X || Chunk.Y >= Count.Y || Chunk.Z >= Count.Z)
	{
		return 0;
	}
	// STAND-IN: look whether the chunk is still what it was, once for every state of the sim.
	ChunkWatches.SetNum(Count.X * Count.Y * Count.Z);
	FChunkWatch& Watch = ChunkWatches[Chunk.X + Count.X * (Chunk.Y + Count.Y * Chunk.Z)];
	if (Watch.LookedAt == StateNumber)
	{
		return Watch.Revision;
	}
	Watch.LookedAt = StateNumber;
	TArray<float> Kelvin;
	TArray<uint8> Zones;
	Kelvin.SetNumUninitialized(CellsPerChunk);
	Zones.SetNumUninitialized(CellsPerChunk);
	CopyChunk(Chunk, Kelvin, Zones);
	bool bChanged = Watch.Kelvin.Num() != CellsPerChunk || FMemory::Memcmp(Watch.Zones.GetData(), Zones.GetData(), CellsPerChunk) != 0;
	for (int32 Index = 0; Index < CellsPerChunk && !bChanged; ++Index)
	{
		bChanged = FMath::Abs(Watch.Kelvin[Index] - Kelvin[Index]) >= ChunkRevisionKelvin;
	}
	if (bChanged)
	{
		++Watch.Revision;
		Watch.Kelvin = MoveTemp(Kelvin);
		Watch.Zones = MoveTemp(Zones);
	}
	return Watch.Revision;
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
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	const FAAPiece* Piece = Build ? Build->FindPiece(PieceId) : nullptr;
	if (Piece == nullptr || !AABuild::IsMachine(Piece->Type))
	{
		return false;
	}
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

// ---------------------------------------------------------------------------------------------
// Save and load
// ---------------------------------------------------------------------------------------------

namespace
{
	/** Runs over the fields of an object whose names are piece ids. False if there is no such object, a name is no id, or Read says so. */
	bool ForEachPieceField(const FJsonObject& From, const TCHAR* Field, TFunctionRef<bool(int32 /*PieceId*/, const FJsonValue&)> Read)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!From.TryGetObjectField(Field, Object) || Object == nullptr || !Object->IsValid())
		{
			return false;
		}
		for (const auto& Entry : (*Object)->Values)
		{
			int32 Id = 0;
			const FString Name(Entry.Key);
			if (!LexTryParseString(Id, *Name) || FString::FromInt(Id) != Name || !Entry.Value.IsValid() || !Read(Id, *Entry.Value))
			{
				return false;
			}
		}
		return true;
	}

	/** Over the packed bytes and the size they unpack to: damage is found before anything is unpacked. */
	double PackedCheck(const uint8* Packed, int64 PackedBytes, int32 Bytes)
	{
		return FCrc::MemCrc32(Packed, static_cast<int32>(PackedBytes), static_cast<uint32>(Bytes));
	}

	/** The sim as text: its own bytes, compressed. Empty if that does not work, which the check of a save refuses. */
	FString PackSim(FAASimWorld& World, int32& OutBytes, double& OutCheck)
	{
		TArray<uint8> Raw;
		OutBytes = 0;
		OutCheck = 0.0;
		if (!World.Save(Raw))
		{
			return FString();
		}
		TArray<uint8> Packed;
		int64 PackedBytes = 0;
		if (!FCompression::CompressMemoryBound(NAME_Zlib, PackedBytes, static_cast<int64>(Raw.Num())))
		{
			return FString();
		}
		Packed.SetNumUninitialized(static_cast<int32>(PackedBytes));
		if (!FCompression::CompressMemory(NAME_Zlib, Packed.GetData(), PackedBytes, Raw.GetData(), static_cast<int64>(Raw.Num()), COMPRESS_BiasSpeed))
		{
			return FString();
		}
		OutBytes = Raw.Num();
		OutCheck = PackedCheck(Packed.GetData(), PackedBytes, OutBytes);
		return FBase64::Encode(Packed.GetData(), static_cast<uint32>(PackedBytes));
	}

	bool UnpackSim(const FString& Text, int32 Bytes, double Check, FAASimWorld& Out, FString& OutError)
	{
		TArray<uint8> Packed;
		TArray<uint8> Raw;
		OutError = TEXT("its data is damaged");
		if (Text.IsEmpty() || !FBase64::Decode(Text, Packed) || PackedCheck(Packed.GetData(), Packed.Num(), Bytes) != Check)
		{
			return false;
		}
		Raw.SetNumUninitialized(Bytes);
		return FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), static_cast<int64>(Bytes), Packed.GetData(), static_cast<int64>(Packed.Num()))
			&& Out.Load(Raw, OutError);
	}
}

TSharedRef<FJsonObject> UAAHeatBridgeSubsystem::Save() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	if (!bReady)
	{
		return Out;
	}
	int32 Bytes = 0;
	double Check = 0.0;
	Out->SetNumberField(TEXT("steps"), static_cast<double>(Sim->GetTickCount()));
	Out->SetStringField(TEXT("world"), PackSim(*Sim, Bytes, Check));
	Out->SetNumberField(TEXT("world_bytes"), Bytes);
	Out->SetNumberField(TEXT("world_check"), Check);
	Out->SetNumberField(TEXT("seconds_owed"), Accumulator);
	Out->SetNumberField(TEXT("steps_since_outdoor_air"), StepsSinceOutdoorPass);

	// Which sim machine is which piece. -1: the sim refused it when it was placed.
	const TSharedRef<FJsonObject> Machines = MakeShared<FJsonObject>();
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	for (const FAAPiece& Piece : Build ? Build->GetPieces() : TArray<FAAPiece>())
	{
		if (AABuild::IsMachine(Piece.Type))
		{
			const int32* Machine = MachineOfPiece.Find(Piece.Id);
			Machines->SetNumberField(FString::FromInt(Piece.Id), Machine ? *Machine : -1);
		}
	}
	Out->SetObjectField(TEXT("machines"), Machines);

	// STAND-INS: they go when the sim has stores and recipes of its own.
	const TSharedRef<FJsonObject> Stores = MakeShared<FJsonObject>();
	for (const auto& Store : StandInStores)
	{
		const TSharedRef<FJsonObject> Goods = MakeShared<FJsonObject>();
		for (const FAAGoodsLine& Line : Store.Value.Lines)
		{
			Goods->SetNumberField(Line.Item.ToString(), Line.Quantity);
		}
		Stores->SetObjectField(FString::FromInt(Store.Key), Goods);
	}
	Out->SetObjectField(TEXT("stores"), Stores);
	const TSharedRef<FJsonObject> Recipes = MakeShared<FJsonObject>();
	for (const auto& List : StandInRecipes)
	{
		TArray<TSharedPtr<FJsonValue>> Names;
		for (const FName Name : List.Value)
		{
			Names.Add(MakeShared<FJsonValueString>(Name.ToString()));
		}
		Recipes->SetArrayField(FString::FromInt(List.Key), Names);
	}
	Out->SetObjectField(TEXT("recipes"), Recipes);
	const TSharedRef<FJsonObject> Off = MakeShared<FJsonObject>();
	for (const int32 Id : StandInOff)
	{
		Off->SetBoolField(FString::FromInt(Id), true);
	}
	Out->SetObjectField(TEXT("switched_off"), Off);
	return Out;
}

bool UAAHeatBridgeSubsystem::ReadSaved(const FJsonObject& Saved, const TArray<FAAPiece>& Pieces, FSavedSim& Out, FString& OutError) const
{
	// The sim itself. Its bytes carry a checksum.
	int32 Bytes = 0;
	double Check = 0.0;
	FString Text;
	if (!Saved.TryGetStringField(TEXT("world"), Text) || !AASaved::ReadWhole(Saved, TEXT("world_bytes"), 1, MaxSavedSimBytes, Bytes)
		|| !AASaved::ReadNumber(Saved, TEXT("world_check"), 0.0, static_cast<double>(MAX_uint32), Check))
	{
		OutError = TEXT("its data is missing");
		return false;
	}
	Out.World = MakeUnique<FAASimWorld>();
	if (!UnpackSim(Text, Bytes, Check, *Out.World, OutError))
	{
		return false;
	}
	double Steps = 0.0;
	if (!AASaved::ReadNumber(Saved, TEXT("steps"), 0.0, 1.0e15, Steps) || Steps != static_cast<double>(Out.World->GetTickCount()))
	{
		OutError = TEXT("its count of steps is not that of its data");
		return false;
	}
	if (!AASaved::ReadNumber(Saved, TEXT("seconds_owed"), 0.0, 1.0, Out.SecondsOwed)
		|| !AASaved::ReadWhole(Saved, TEXT("steps_since_outdoor_air"), 0, 1000000, Out.StepsSinceOutdoorPass))
	{
		OutError = TEXT("it does not say how far the next step is");
		return false;
	}

	// The same box, and the same materials in the same order: the bridge knows them by their place.
	const FAAMaterialTable& Mine = Sim->Heat.GetMaterials();
	const FAAMaterialTable& Theirs = Out.World->Heat.GetMaterials();
	bool bSame = Mine.Num() == Theirs.Num() && Out.World->Heat.GetStats().NumChunks == Sim->Heat.GetStats().NumChunks
		&& Out.World->Heat.GetParams().CellSize == Sim->Heat.GetParams().CellSize;
	for (int32 Index = 0; bSame && Index < Mine.Num(); ++Index)
	{
		bSame = Mine[Index].Name == Theirs[Index].Name;
	}
	if (!bSame)
	{
		OutError = TEXT("it was made with other materials or another area");
		return false;
	}

	// Every machine among the pieces, and nothing else, has its machine in the sim, in the same place.
	TMap<int32, const FAAPiece*> ById;
	int32 MachinesToFind = 0;
	for (const FAAPiece& Piece : Pieces)
	{
		ById.Add(Piece.Id, &Piece);
		MachinesToFind += AABuild::IsMachine(Piece.Type) ? 1 : 0;
	}
	auto IsMachine = [&ById](int32 Id)
	{
		const FAAPiece* const* Piece = ById.Find(Id);
		return Piece && AABuild::IsMachine((*Piece)->Type);
	};
	TSet<int32> Taken;
	int32 MachinesFound = 0;
	const bool bMachines = ForEachPieceField(Saved, TEXT("machines"), [&](int32 Id, const FJsonValue& Value)
	{
		double Number = 0.0;
		if (!IsMachine(Id) || !Value.TryGetNumber(Number) || !(Number >= -1.0 && Number < Out.World->Heat.NumMachines()) || FMath::FloorToDouble(Number) != Number)
		{
			return false;
		}
		++MachinesFound;
		const int32 Machine = static_cast<int32>(Number);
		if (Machine < 0)
		{
			return true;
		}
		const FAACellBox Place = ToSim(Clip(StandInCells(*ById[Id]), GetSimBox()));
		const FAACellBox& There = Out.World->Heat.GetMachine(Machine).Box;
		bool bTwice = false;
		Taken.Add(Machine, &bTwice);
		Out.Machines.Add(Id, Machine);
		return !bTwice && There.Min == Place.Min && There.Max == Place.Max;
	});
	if (!bMachines || MachinesFound != MachinesToFind)
	{
		OutError = TEXT("its machines are not those that stand there");
		return false;
	}

	// STAND-INS.
	const bool bStores = ForEachPieceField(Saved, TEXT("stores"), [&](int32 Id, const FJsonValue& Value)
	{
		const FAAPiece* const* Piece = ById.Find(Id);
		const TSharedPtr<FJsonObject>* Lines = nullptr;
		if (Piece == nullptr || (*Piece)->Type != EAAPieceType::Store || !Value.TryGetObject(Lines) || Lines == nullptr || !Lines->IsValid())
		{
			return false;
		}
		FAAGoods& Goods = Out.Stores.Add(Id);
		for (const auto& Line : (*Lines)->Values)
		{
			const FName Item(*FString(Line.Key));
			double Quantity = 0.0;
			if (!AAGoods::AllItems().Contains(Item) || !Line.Value.IsValid() || !Line.Value->TryGetNumber(Quantity) || !FMath::IsFinite(Quantity) || !(Quantity > 0.0))
			{
				return false;
			}
			Goods.Add(Item, Quantity);
		}
		return true;
	});
	if (!bStores)
	{
		OutError = TEXT("what lies in its stores makes no sense");
		return false;
	}
	const bool bRecipes = ForEachPieceField(Saved, TEXT("recipes"), [&](int32 Id, const FJsonValue& Value)
	{
		const TArray<TSharedPtr<FJsonValue>>* Names = nullptr;
		if (!IsMachine(Id) || !Value.TryGetArray(Names) || Names == nullptr)
		{
			return false;
		}
		const TArray<FAARecipeView> Possible = GetRecipesFor(ById[Id]->Type);
		TArray<FName>& List = Out.Recipes.Add(Id);
		for (const TSharedPtr<FJsonValue>& Entry : *Names)
		{
			FString Name;
			if (!Entry.IsValid() || !Entry->TryGetString(Name) || !Possible.ContainsByPredicate([&Name](const FAARecipeView& View) { return View.Id == FName(*Name); }))
			{
				return false;
			}
			List.Add(FName(*Name));
		}
		return true;
	});
	const bool bOff = ForEachPieceField(Saved, TEXT("switched_off"), [&](int32 Id, const FJsonValue& Value)
	{
		bool bIsOff = false;
		Out.Off.Add(Id);
		return IsMachine(Id) && Value.TryGetBool(bIsOff) && bIsOff;
	});
	if (!bRecipes || !bOff)
	{
		OutError = TEXT("what its machines are to do makes no sense");
		return false;
	}
	OutError.Reset();
	return true;
}

void UAAHeatBridgeSubsystem::Load(FSavedSim& Saved)
{
	Sim = MoveTemp(Saved.World);
	MachineOfPiece = MoveTemp(Saved.Machines);
	Accumulator = Saved.SecondsOwed;
	StepsSinceOutdoorPass = Saved.StepsSinceOutdoorPass;
	StandInStores = MoveTemp(Saved.Stores);
	StandInRecipes = MoveTemp(Saved.Recipes);
	StandInOff = MoveTemp(Saved.Off);

	// What follows from the pieces is worked out again.
	Openings.Reset();
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	for (const FAAPiece& Piece : Build ? Build->GetPieces() : TArray<FAAPiece>())
	{
		if (AABuild::HasOpening(Piece.Type) && Piece.bDoorOpen)
		{
			AddOpening(Piece);
		}
	}
	UpdateSkyFloor(GetSimBox());
	bOutdoorBoxesDirty = true;
	++StateNumber;
	if (UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr)
	{
		Clock->SetSecondsSinceStep(Accumulator);
	}
}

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
