#include "AAHeatBridgeSubsystem.h"

// The only file of the game that includes the simulation. Keep it that way: when the sim's calls
// change, this is the one place to update.
#include "AASimJson.h"
#include "AASimWorld.h"

#include "AAEconomySubsystem.h"
#include "AAGameSettings.h"
#include "AASaveSubsystem.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Algo/AnyOf.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/Base64.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"

// Order of this file: names and places; set-up; stepping; pieces into the sim; goods; recipes; what a
// machine does; temperatures and rooms; what the visor is told; saving; numbers and questions of tests.

// ---------------------------------------------------------------------------------------------
// Names and places
// ---------------------------------------------------------------------------------------------

namespace
{
	// The box in chunks: 8 x 8 x 2 chunks of 16 cells. Sim cell = grid cell + SimOffset, so the
	// box starts at sim cell (0, 0, 0) and is aligned with the sim's chunks.
	constexpr int32 BoxCellsX = 8 * FAAHeatWorld::ChunkSize;
	constexpr int32 BoxCellsY = 8 * FAAHeatWorld::ChunkSize;
	constexpr int32 BoxCellsZ = 2 * FAAHeatWorld::ChunkSize;
	constexpr int32 GroundLayers = 2;  // metres of ground inside the box
	const FIntVector SimOffset(BoxCellsX / 2, BoxCellsY / 2, GroundLayers);

	constexpr double KelvinOffset = 273.15;

	const FName SimSectionName(TEXT("sim"));
	constexpr int32 SimSectionOrder = 20;  // after the pieces it speaks of
	/** A save that claims to unpack to more than this is taken as damage. A big base takes about 1 MB. */
	constexpr int32 MaxSavedSimBytes = 256 * 1024 * 1024;

	/** A store looks full with this much in it. PLACEHOLDER: the sim's stores have no limit. */
	constexpr double FullStoreCubicMetres = 6.0;

	FAACellBox ToSim(const FAAGridBox& Grid)
	{
		return FAACellBox(Grid.Min + SimOffset, Grid.Max + SimOffset);
	}

	static_assert(static_cast<uint8>(EAAAxis::X) == 0 && static_cast<uint8>(EAAAxis::Y) == 1 && static_cast<uint8>(EAAAxis::Z) == 2, "FAAFaceBox::Axis is the sim's axis");
	EAAAxis ToSim(uint8 Axis)
	{
		return static_cast<EAAAxis>(Axis);
	}

	FIntVector UnitOf(int32 Axis)
	{
		return FIntVector(Axis == 0 ? 1 : 0, Axis == 1 ? 1 : 0, Axis == 2 ? 1 : 0);
	}

	FAAGridBox Clip(const FAAGridBox& Box, const FAAGridBox& To)
	{
		return FAAGridBox(
			FIntVector(FMath::Max(Box.Min.X, To.Min.X), FMath::Max(Box.Min.Y, To.Min.Y), FMath::Max(Box.Min.Z, To.Min.Z)),
			FIntVector(FMath::Min(Box.Max.X, To.Max.X), FMath::Min(Box.Max.Y, To.Max.Y), FMath::Min(Box.Max.Z, To.Max.Z)));
	}

	template <typename FuncType>
	void ForEachCell(const FIntVector& Min, const FIntVector& Max, FuncType&& Func)
	{
		for (int32 Z = Min.Z; Z < Max.Z; ++Z)
		{
			for (int32 Y = Min.Y; Y < Max.Y; ++Y)
			{
				for (int32 X = Min.X; X < Max.X; ++X)
				{
					Func(FIntVector(X, Y, Z));
				}
			}
		}
	}

	/** What each kind of machine is called in Data/machines.json. Null for a piece that is no machine. */
	const TCHAR* BuildingName(EAAPieceType Type)
	{
		switch (Type)
		{
		case EAAPieceType::Stove: return TEXT("stove");
		case EAAPieceType::Kiln: return TEXT("kiln");
		case EAAPieceType::Bloomery: return TEXT("shaft_furnace");
		case EAAPieceType::Crusher: return TEXT("crusher");
		case EAAPieceType::Press: return TEXT("press");
		case EAAPieceType::Assembler: return TEXT("assembler");
		default: return nullptr;
		}
	}

	/** A recipe's name as the player reads it. */
	FText RecipeText(FName Id)
	{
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
		const FText* Name = Names.Find(Id);
		return Name ? *Name : FText::FromString(Id.ToString());
	}
}

const TArray<FName>& UAAHeatBridgeSubsystem::GetFirstRecipes(EAAPieceType Type)
{
	static const TArray<FName> None;
	static const TArray<FName> Bloomery = { TEXT("iron_bloom") };
	static const TArray<FName> Crusher = { TEXT("crushed_ore") };
	static const TArray<FName> Press = { TEXT("iron_plate_and_rod"), TEXT("wrought_iron"), TEXT("copper_wire") };
	static const TArray<FName> Assembler = { TEXT("frame"), TEXT("coil") };
	switch (Type)
	{
	case EAAPieceType::Bloomery: return Bloomery;
	case EAAPieceType::Crusher: return Crusher;
	case EAAPieceType::Press: return Press;
	case EAAPieceType::Assembler: return Assembler;
	default: return None;
	}
}

FAAGridBox UAAHeatBridgeSubsystem::GetSimBox()
{
	return FAAGridBox(FIntVector(0, 0, 0) - SimOffset, FIntVector(BoxCellsX, BoxCellsY, BoxCellsZ) - SimOffset);
}

int32 UAAHeatBridgeSubsystem::FindMachine(int32 PieceId) const
{
	const int32* Machine = bReady ? MachineOfPiece.Find(PieceId) : nullptr;
	return Machine ? *Machine : -1;
}

int32 UAAHeatBridgeSubsystem::FindStoreOf(int32 PieceId) const
{
	const int32* Store = bReady ? StoreOfPiece.Find(PieceId) : nullptr;
	return Store ? *Store : -1;
}

// ---------------------------------------------------------------------------------------------
// Set-up
// ---------------------------------------------------------------------------------------------

struct UAAHeatBridgeSubsystem::FSavedSim
{
	TUniquePtr<FAASimWorld> World;
	TMap<int32, int32> Machines;  // piece, the sim's process machine
	TMap<int32, int32> Stores;    // piece, the sim's store
	TMap<int32, int32> Openings;  // piece, the sim's opening
	double SecondsOwed = 0.0;     // the part of a step that time has gone on by since the last one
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

void UAAHeatBridgeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UAATimeOfDaySubsystem* Clock = Collection.InitializeDependency<UAATimeOfDaySubsystem>();
	UAABuildSubsystem* Build = Collection.InitializeDependency<UAABuildSubsystem>();

	Accumulator = 0.0;
	Stats = FAAHeatBridgeStats();
	TotalStepMs = 0.0;
	MachineOfPiece.Reset();
	StoreOfPiece.Reset();
	OpeningOfPiece.Reset();
	ChunkWatches.Reset();
	bReady = SetUpSim(Clock ? Clock->GetAmbientKelvin() : UAATimeOfDaySubsystem::AmbientCelsiusAt(UAAGameSettings::Get().StartHour) + KelvinOffset);
	if (!bReady)
	{
		return;
	}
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
		auto Read = [this](const FJsonObject& Saved, FSavedSim& Out, FString& OutError, FText& OutToPlayer)
		{
			const UAASaveSubsystem* InHand = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr;
			const FJsonObject* SavedPieces = InHand ? InHand->FindSectionInHand(TEXT("pieces")) : nullptr;
			UAABuildSubsystem::FSavedPieces Pieces;
			if (SavedPieces == nullptr || !UAABuildSubsystem::ReadSaved(*SavedPieces, Pieces, OutError))
			{
				OutError = TEXT("the pieces it speaks of are missing");
				return false;
			}
			return ReadSaved(Saved, Pieces.Pieces, Out, OutError, OutToPlayer);
		};
		FAASaveSection Section;
		Section.Name = SimSectionName;
		Section.Order = SimSectionOrder;
		Section.Save = [this]() { return Save(); };
		Section.Check = [Read](const FJsonObject& Saved, FString& OutError, FText& OutToPlayer)
		{
			FSavedSim NotUsed;
			return Read(Saved, NotUsed, OutError, OutToPlayer);
		};
		Section.Load = [this, Read](const FJsonObject& Saved)
		{
			FSavedSim Loaded;
			FString Error;
			FText NotUsed;
			if (Read(Saved, Loaded, Error, NotUsed))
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

bool UAAHeatBridgeSubsystem::SetUpSim(double OutdoorKelvin)
{
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	FString Why;
	auto Refuse = [&Why](const TCHAR* What)
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("Heat bridge: %s (%s). The heat sim is off."), What, *Why);
		return false;
	};

	// The sim's heat runs on the game's clock: a day must take as long for both.
	double TimeScale = 0.0;
	if (!AASim::LoadTimeScale(TimeScale, Why))
	{
		return Refuse(TEXT("Data/scale.json did not load"));
	}
	if (!FMath::IsNearlyEqual(static_cast<double>(Settings.DayLengthMinutes) * TimeScale, 24.0 * 60.0, 1.0e-6))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("Heat bridge: a day takes %g minutes and heat runs %g times faster than in the real world. Their product must be 1440: everything warms and cools at a wrong speed."),
			Settings.DayLengthMinutes, TimeScale);
	}

	FAAMaterialTable Materials;
	FAAWallTable Walls;
	FAAComponentTable Components;
	FAAItemTable Items;
	FAABuildingTable Buildings;
	FAARecipeTable Recipes;
	if (!Materials.LoadDefault(Why))
	{
		return Refuse(TEXT("Data/materials.json did not load"));
	}
	if (!Walls.LoadDefault(Why))
	{
		return Refuse(TEXT("Data/walls.json did not load"));
	}
	if (!Components.LoadDefault(Why) || !Items.LoadDefault(Components, Why))
	{
		return Refuse(TEXT("Data/components.json or Data/items.json did not load"));
	}
	if (!Buildings.LoadDefault(Why) || !Recipes.LoadDefault(Components, Items, Buildings, Why))
	{
		return Refuse(TEXT("Data/machines.json or Data/recipes.json did not load"));
	}
	NumDataMaterials = Materials.Num();
	TimberWall = Walls.Find(*Settings.TimberWallType);
	BrickWall = Walls.Find(*Settings.BrickWallType);
	if (TimberWall < 0 || BrickWall < 0)
	{
		Why = Settings.TimberWallType + TEXT(", ") + Settings.BrickWallType;
		return Refuse(TEXT("Data/walls.json lacks a kind of wall"));
	}

	// Only what is built is simulated: the air of rooms, foundations, walls and machines.
	FAAHeatParams Params;
	Params.CellSize = 1.0f;
	Params.bRooms = true;
	Params.AmbientTemperature = static_cast<float>(OutdoorKelvin);
	Params.DeepGroundTemperature = static_cast<float>(Settings.DeepGroundCelsius + KelvinOffset);
	Sim = MakeUnique<FAASimWorld>();
	if (!Sim->Heat.Init(Materials, Params) || !Sim->Heat.SetWallTypes(Walls) || !Sim->Processes.Init(Components, Items, Buildings, Recipes))
	{
		Why = TEXT("its numbers");
		return Refuse(TEXT("the sim refused its settings"));
	}
	LearnNames();
	if (BuildingOfType.Num() != 6)
	{
		Why = TEXT("stove, kiln, shaft_furnace, crusher, press, assembler");
		return Refuse(TEXT("Data/machines.json lacks a kind of machine"));
	}
	return true;
}

void UAAHeatBridgeSubsystem::LearnNames()
{
	const FAAItemTable& Items = Sim->Processes.GetItems();
	const FAABuildingTable& Buildings = Sim->Processes.GetBuildings();
	const FAARecipeTable& Recipes = Sim->Processes.GetRecipes();
	ItemNames.Reset();
	RecipeNames.Reset();
	BuildingOfType.Reset();
	RecipesOfType.Reset();
	ToBeHad.Reset();
	for (const FAAGoods& Brought : { UAAEconomySubsystem::StartingGoods(), UAAEconomySubsystem::SledgeGoods() })
	{
		for (const FAAGoodsLine& Line : Brought.Lines)
		{
			ToBeHad.Add(Line.Item);
		}
	}
	for (int32 Item = 0; Item < Items.Num(); ++Item)
	{
		ItemNames.Add(*Items[Item].Name);
	}
	for (int32 Recipe = 0; Recipe < Recipes.Num(); ++Recipe)
	{
		RecipeNames.Add(*Recipes[Recipe].Name);
	}
	for (int32 Index = 0; Index < static_cast<int32>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		const TCHAR* Name = BuildingName(Type);
		const int32 Building = Name ? Buildings.Find(Name) : -1;
		if (Building < 0)
		{
			continue;
		}
		BuildingOfType.Add(Type, Building);
		TArray<FAARecipeView>& Views = RecipesOfType.Add(Type);
		for (const int32 Recipe : Recipes.FindByBuilding(Building))
		{
			FAARecipeView& View = Views.AddDefaulted_GetRef();
			View.Id = RecipeNames[Recipe];
			View.Name = RecipeText(View.Id);
			for (const FAARecipeInput& Input : Recipes[Recipe].Inputs)
			{
				View.In.Add(ItemNames[Input.Item], Input.Amount);
			}
			for (const FAARecipeOutput& Output : Recipes[Recipe].Outputs)
			{
				View.Out.Add(ItemNames[Output.Item], Output.Amount);
				ToBeHad.Add(ItemNames[Output.Item]);
			}
			View.BatchSeconds = Recipes[Recipe].BatchSeconds;
			View.HeatKilowatts = Recipes[Recipe].HeatJoules / Recipes[Recipe].BatchSeconds / 1000.0;
			if (Buildings[Building].Fire.HasHearth())
			{
				View.LowCelsius = Recipes[Recipe].TMin - KelvinOffset;
				View.HighCelsius = Recipes[Recipe].TMax - KelvinOffset;
			}
		}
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

// ---------------------------------------------------------------------------------------------
// Stepping
// ---------------------------------------------------------------------------------------------

double UAAHeatBridgeSubsystem::GetStepSeconds() const
{
	return 1.0 / FMath::Clamp(static_cast<double>(UAAGameSettings::Get().SimHz), 1.0, 1000.0);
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

	// Rooms that pieces have closed in since the last step hold the outdoor air of then. The sim works rooms
	// out when it is asked for one: left to the step itself, their air would depend on whether somebody asked.
	Sim->Heat.NumRooms();

	// The clock counts the sim's steps. The outdoor temperature follows it, and goes to the sim before every step.
	if (UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr)
	{
		if (bAdvanceClock)
		{
			Clock->AdvanceGameSeconds(Dt);
		}
		Sim->Heat.SetAmbientTemperature(static_cast<float>(Clock->GetAmbientKelvin()));
	}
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

// ---------------------------------------------------------------------------------------------
// Pieces into the sim
// ---------------------------------------------------------------------------------------------

void UAAHeatBridgeSubsystem::HandlePieceChanged(const FAAPiece& Piece, EAAPieceChange Change)
{
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (!bReady || (Build && Build->IsLoading()))
	{
		return;  // the sim of a saved game knows the pieces that come with it
	}
	++StateNumber;
	if (Change == EAAPieceChange::DoorToggled)
	{
		// The room stays the same room: a door closes it whether it is open or shut.
		if (const int32* Opening = OpeningOfPiece.Find(Piece.Id))
		{
			Sim->Heat.SetOpeningOpen(*Opening, Piece.bDoorOpen);
		}
		return;
	}

	// No temperature and no room is asked for in here: several calls to the sim count as one change
	// only until somebody asks, and a room that has half its walls loses its warm air.
	++BuildNumber;
	const bool bAdded = Change == EAAPieceChange::Added;
	bool bDone = true;
	if (Piece.Type == EAAPieceType::Foundation)
	{
		const FAACellBox Cells = ToSim(AABuild::GetCells(Piece));
		bDone = (bAdded ? Sim->Heat.AddFoundation(Cells) : Sim->Heat.RemoveFoundation(Cells)) == Cells.NumCells();
	}
	else if (AABuild::IsWall(Piece.Type) || AABuild::IsRoof(Piece.Type))
	{
		bDone = bAdded ? AddWalls(Piece) : RemoveWalls(Piece);
	}
	else if (AABuild::IsMachine(Piece.Type))
	{
		bDone = bAdded ? AddMachine(Piece) : RemoveMachine(Piece);
	}
	else if (Piece.Type == EAAPieceType::Store)
	{
		bDone = bAdded ? AddStore(Piece) : RemoveStore(Piece);
	}
	if (!bDone)
	{
		// UAABuildSubsystem::CanPlace should have refused it first.
		UE_LOG(LogAboveAmbient, Error, TEXT("Heat bridge: the sim refused to %s piece %d (%s)"), bAdded ? TEXT("add") : TEXT("remove"), Piece.Id, AABuild::TypeName(Piece.Type));
	}
}

bool UAAHeatBridgeSubsystem::AddWalls(const FAAPiece& Piece)
{
	const int32 Type = Piece.Type == EAAPieceType::BrickWall ? BrickWall : TimberWall;
	TArray<FAAFaceBox> Closed;
	AABuild::GetClosedFaces(Piece, Closed);
	bool bDone = Closed.Num() > 0;
	for (const FAAFaceBox& Faces : Closed)
	{
		bDone &= Sim->Heat.SetWalls(ToSim(Faces.Cells), ToSim(Faces.Axis), Type) == Faces.Num();
	}
	if (AABuild::HasOpening(Piece.Type))
	{
		// The door, the flap or the lid is a wall of its own, of timber.
		const FAAFaceBox Hole = AABuild::GetOpeningFaces(Piece);
		const int32 Opening = Sim->Heat.AddOpening(FAAOpening::OnFaces(ToSim(Hole.Cells), ToSim(Hole.Axis), TimberWall, Piece.bDoorOpen));
		bDone &= Opening >= 0;
		if (Opening >= 0)
		{
			OpeningOfPiece.Add(Piece.Id, Opening);
		}
	}
	return bDone;
}

bool UAAHeatBridgeSubsystem::RemoveWalls(const FAAPiece& Piece)
{
	const FAAFaceBox Faces = AABuild::GetFaces(Piece);
	int32 Expected = Faces.Num();
	int32 Opening = -1;
	if (OpeningOfPiece.RemoveAndCopyValue(Piece.Id, Opening))
	{
		// First: ClearWalls leaves the faces of an opening alone.
		Sim->Heat.RemoveOpening(Opening);
		Expected -= AABuild::GetOpeningFaces(Piece).Num();
	}
	return Sim->Heat.ClearWalls(ToSim(Faces.Cells), ToSim(Faces.Axis)) == Expected;
}

bool UAAHeatBridgeSubsystem::AddMachine(const FAAPiece& Piece)
{
	FAAProcessSystem& Processes = Sim->Processes;
	const int32* Building = BuildingOfType.Find(Piece.Type);
	const int32 Machine = Building ? Processes.AddMachine(Sim->Heat, *Building, ToSim(AABuild::GetCells(Piece))) : -1;
	if (Machine < 0)
	{
		return false;
	}
	MachineOfPiece.Add(Piece.Id, Machine);
	if (Piece.Type == EAAPieceType::Stove)
	{
		Processes.SetMachineOn(Sim->Heat, Machine, false);  // it waits to be lit
	}
	LinkMachine(Piece);
	return SetRecipes(Piece.Id, GetFirstRecipes(Piece.Type));
}

bool UAAHeatBridgeSubsystem::AddStore(const FAAPiece& Piece)
{
	const int32 Store = Sim->Processes.AddStore();
	if (Store < 0)
	{
		return false;
	}
	StoreOfPiece.Add(Piece.Id, Store);
	LinkMachines();
	return true;
}

void UAAHeatBridgeSubsystem::LinkMachine(const FAAPiece& Piece)
{
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	const int32 Machine = FindMachine(Piece.Id);
	if (Machine < 0 || Build == nullptr)
	{
		return;
	}
	int32 Store = -1;
	for (const int32 Near : AABuild::StoresWithin(Build->GetPieces(), AABuild::GetFootprintMiddle(Piece), UAAEconomySubsystem::StoreReachMetres))
	{
		if (const int32 Found = FindStoreOf(Near); Found >= 0)
		{
			Store = Found;
			break;
		}
	}
	// Only if it really changes: linking pours the machine's firebox and buffers into the store.
	if (Sim->Processes.GetMachine(Machine).Store != Store)
	{
		Sim->Processes.LinkStore(Machine, Store);
	}
}

void UAAHeatBridgeSubsystem::LinkMachines()
{
	if (const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr)
	{
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			if (AABuild::IsMachine(Piece.Type))
			{
				LinkMachine(Piece);
			}
		}
	}
}

namespace
{
	/**
	 * Puts lots away that a removed machine or store leaves behind: into this store, or else into the one
	 * that stands nearest, however far. Only if there is none at all they are lost, with a warning.
	 */
	void PutAway(FAAProcessSystem& Processes, TArray<FAALot>& Lots, int32 Store, const UAABuildSubsystem* Build, const TMap<int32, int32>& StoreOfPiece, const FAAPiece& From)
	{
		if (!Processes.IsStore(Store) && Build)
		{
			for (const int32 Near : AABuild::StoresWithin(Build->GetPieces(), AABuild::GetFootprintMiddle(From), TNumericLimits<float>::Max(), From.Id))
			{
				if (const int32* Found = StoreOfPiece.Find(Near))
				{
					Store = *Found;
					break;
				}
			}
		}
		double LostKg = 0.0;
		for (FAALot& Lot : Lots)
		{
			if (Lot.Quantity > 0.0)
			{
				Processes.Put(Store, Lot);
				LostKg += Processes.GetItems().MassOf(Lot);  // what the store did not take is still in the lot
			}
		}
		if (LostKg > 0.0)
		{
			UE_LOG(LogAboveAmbient, Warning, TEXT("Heat bridge: %.1f kg of goods in piece %d are gone with it: there is no store"), LostKg, From.Id);
		}
	}
}

bool UAAHeatBridgeSubsystem::RemoveMachine(const FAAPiece& Piece)
{
	int32 Machine = -1;
	if (!MachineOfPiece.RemoveAndCopyValue(Piece.Id, Machine))
	{
		return false;
	}
	const int32 Store = Sim->Processes.GetMachine(Machine).Store;
	TArray<FAALot> Lots;
	const bool bRemoved = Sim->Processes.RemoveMachine(Sim->Heat, Machine, Lots);
	PutAway(Sim->Processes, Lots, Store, GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr, StoreOfPiece, Piece);
	return bRemoved;
}

bool UAAHeatBridgeSubsystem::RemoveStore(const FAAPiece& Piece)
{
	int32 Store = -1;
	if (!StoreOfPiece.RemoveAndCopyValue(Piece.Id, Store))
	{
		return false;
	}
	// The economy moves the goods to another store first. What is still in it here is what a tool or a test left.
	TArray<FAALot> Lots;
	const bool bRemoved = Sim->Processes.RemoveStore(Store, Lots);
	LinkMachines();
	PutAway(Sim->Processes, Lots, -1, GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr, StoreOfPiece, Piece);
	return bRemoved;
}

// ---------------------------------------------------------------------------------------------
// Goods
// ---------------------------------------------------------------------------------------------

bool UAAHeatBridgeSubsystem::GetStoreGoods(int32 StorePieceId, FAAGoods& Out) const
{
	Out = FAAGoods();
	const int32 Store = FindStoreOf(StorePieceId);
	if (Store < 0)
	{
		return false;
	}
	for (const FAALot& Lot : Sim->Processes.GetStore(Store).Lots)
	{
		Out.Add(ItemNames[Lot.Item], Lot.Quantity);
	}
	return true;
}

double UAAHeatBridgeSubsystem::CountGoods(int32 StorePieceId, FName Item) const
{
	const int32 Store = FindStoreOf(StorePieceId);
	const int32 Index = Store >= 0 ? ItemNames.Find(Item) : INDEX_NONE;
	return Index != INDEX_NONE ? Sim->Processes.Count(Store, Index) : 0.0;
}

namespace
{
	/** The lines of a list as places in the sim's item table. False if one is unknown or its number makes no sense. */
	bool FindItems(const FAAGoods& Goods, const TArray<FName>& ItemNames, TArray<int32>& Out)
	{
		for (const FAAGoodsLine& Line : Goods.Lines)
		{
			const int32 Item = ItemNames.Find(Line.Item);
			if (Item == INDEX_NONE || !(Line.Quantity > 0.0) || !(Line.Quantity <= AALimits::MaxLotQuantity))
			{
				return false;
			}
			Out.Add(Item);
		}
		return true;
	}
}

bool UAAHeatBridgeSubsystem::PutGoods(int32 StorePieceId, const FAAGoods& Goods)
{
	const int32 Store = FindStoreOf(StorePieceId);
	TArray<int32> Items;
	if (Store < 0 || !FindItems(Goods, ItemNames, Items))
	{
		return false;
	}
	for (int32 Line = 0; Line < Items.Num(); ++Line)
	{
		FAALot Lot = Sim->Processes.GetItems().MakeLot(Items[Line], Goods.Lines[Line].Quantity, Sim->Heat.GetParams().AmbientTemperature);
		Sim->Processes.Put(Store, Lot);
	}
	return true;
}

bool UAAHeatBridgeSubsystem::TakeGoods(int32 StorePieceId, const FAAGoods& Goods)
{
	const int32 Store = FindStoreOf(StorePieceId);
	TArray<int32> Items;
	if (Store < 0 || !FindItems(Goods, ItemNames, Items))
	{
		return false;
	}
	for (int32 Line = 0; Line < Items.Num(); ++Line)
	{
		// To within the game's tolerance: two rods may be 1.9999999, and a price of two is paid with them.
		if (Sim->Processes.Count(Store, Items[Line]) < Goods.Lines[Line].Quantity - AAGoods::Tolerance)
		{
			return false;
		}
	}
	for (int32 Line = 0; Line < Items.Num(); ++Line)
	{
		Sim->Processes.Take(Store, Items[Line], Goods.Lines[Line].Quantity);
	}
	return true;
}

bool UAAHeatBridgeSubsystem::MoveAllGoods(int32 FromStorePieceId, int32 ToStorePieceId)
{
	const int32 From = FindStoreOf(FromStorePieceId);
	const int32 To = FindStoreOf(ToStorePieceId);
	if (From < 0 || To < 0 || From == To)
	{
		return false;
	}
	// The lots themselves go over, with what they are made of and as warm as they are.
	const TArray<FAALot> Lots = Sim->Processes.GetStore(From).Lots;
	for (const FAALot& Lot : Lots)
	{
		FAALot Moved = Sim->Processes.Take(From, Lot.Item, Lot.Quantity);
		Sim->Processes.Put(To, Moved);
	}
	return true;
}

double UAAHeatBridgeSubsystem::GetMadeSoFar(FName Item) const
{
	const int32 Index = bReady ? ItemNames.Find(Item) : INDEX_NONE;
	double Sum = 0.0;
	if (Index != INDEX_NONE)
	{
		const FAARecipeTable& Recipes = Sim->Processes.GetRecipes();
		for (int32 Recipe = 0; Recipe < Recipes.Num(); ++Recipe)
		{
			for (const FAARecipeOutput& Output : Recipes[Recipe].Outputs)
			{
				if (Output.Item == Index)
				{
					Sum += static_cast<double>(Sim->Processes.GetTotalBatches(Recipe)) * Output.Amount;
				}
			}
		}
	}
	return Sum;
}

// ---------------------------------------------------------------------------------------------
// Recipes
// ---------------------------------------------------------------------------------------------

TArray<FAARecipeView> UAAHeatBridgeSubsystem::GetRecipesFor(EAAPieceType Type) const
{
	const TArray<FAARecipeView>* Views = RecipesOfType.Find(Type);
	return Views ? *Views : TArray<FAARecipeView>();
}

FAAFireView UAAHeatBridgeSubsystem::GetFireOf(EAAPieceType Type) const
{
	FAAFireView View;
	const int32* Building = BuildingOfType.Find(Type);
	if (Building == nullptr || !Sim->Processes.GetBuildings()[*Building].Fire.Exists())
	{
		return View;
	}
	const FAAFire& Fire = Sim->Processes.GetBuildings()[*Building].Fire;
	for (const int32 Fuel : Sim->Processes.GetFuels(*Building))
	{
		View.Fuels.Add({ ItemNames[Fuel], Sim->Processes.GetItems()[Fuel].FuelHeat / 1.0e6 });
	}
	View.MostKilowatts = Fire.MostWatts / 1000.0;
	View.FlueShare = Fire.FlueShare;
	View.HearthKilojoulesPerKelvin = Fire.HearthHeatCapacity / 1000.0;
	View.ShellKilowattsPerKelvin = Fire.ShellConductance / 1000.0;
	return View;
}

FAALimitsView UAAHeatBridgeSubsystem::GetLimitsOf(EAAPieceType Type) const
{
	FAALimitsView View;
	const int32* Building = BuildingOfType.Find(Type);
	if (Building == nullptr || Sim->Processes.GetBuildings()[*Building].Thresholds.TCold <= 0.0f)
	{
		return View;  // without a cold band it has no limits at all: FAAMachineThresholds::NoLimits
	}
	const FAAMachineThresholds& Limits = Sim->Processes.GetBuildings()[*Building].Thresholds;
	View.bAny = true;
	View.SlowColdCelsius = Limits.TCold - KelvinOffset;
	View.StopColdCelsius = Limits.TFreeze - KelvinOffset;
	View.SlowHotCelsius = Limits.TWarn - KelvinOffset;
	View.StopHotCelsius = Limits.TTrip - KelvinOffset;
	return View;
}

bool UAAHeatBridgeSubsystem::SetRecipes(int32 PieceId, const TArray<FName>& Recipes)
{
	const int32 Machine = FindMachine(PieceId);
	if (Machine < 0)
	{
		return false;
	}
	TArray<int32> List;
	for (const FName Id : Recipes)
	{
		List.Add(RecipeNames.Find(Id));  // -1, which the sim refuses, for a name that is none
	}
	return Sim->Processes.SetRecipes(Machine, List);
}

bool UAAHeatBridgeSubsystem::SetMachineOn(int32 PieceId, bool bOn)
{
	const int32 Machine = FindMachine(PieceId);
	return Machine >= 0 && Sim->Processes.SetMachineOn(Sim->Heat, Machine, bOn);
}

bool UAAHeatBridgeSubsystem::IsIronBeingMade() const
{
	static const FName Bloom(TEXT("iron_bloom"));
	if (!bReady)
	{
		return false;
	}
	const FAAProcessSystem& Processes = Sim->Processes;
	for (const TPair<int32, int32>& Entry : MachineOfPiece)
	{
		const FAAProcessMachine& Machine = Processes.GetMachine(Entry.Value);
		if (Machine.State == EAAProcessState::Running && Machine.Batch.Num() > 0 && Machine.Recipe >= 0
			&& Processes.GetRecipes()[Machine.Recipe].Outputs.ContainsByPredicate([this](const FAARecipeOutput& Output) { return ItemNames[Output.Item] == Bloom; }))
		{
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------------------------
// What a machine does
// ---------------------------------------------------------------------------------------------

namespace
{
	/** The room a machine stands in, or -1. The cell on top of it is air of that room: walls are higher than any machine. */
	int32 RoomOf(const FAASimWorld& Sim, const FAAMachine& Body)
	{
		return Sim.Heat.GetRoomAt(FIntVector(Body.Box.Min.X, Body.Box.Min.Y, Body.Box.Max.Z));
	}

	/**
	 * What a machine is doing, or the one thing that keeps it from it. In the order in which one would
	 * have to deal with them: a frozen press does not tell of the goods it lacks.
	 */
	EAAWork WorkOf(const FAASimWorld& Sim, int32 Index)
	{
		const FAAProcessSystem& Processes = Sim.Processes;
		const FAAProcessMachine& Machine = Processes.GetMachine(Index);
		if (!Processes.IsMachineOn(Sim.Heat, Index))
		{
			return EAAWork::Off;
		}
		switch (Sim.Heat.GetMachine(Machine.HeatMachine).State)
		{
		case EAAMachineState::Tripped: return EAAWork::TooHot;
		case EAAMachineState::Frozen: return EAAWork::TooCold;
		default: break;
		}
		if (Machine.State == EAAProcessState::Running)
		{
			return EAAWork::Working;  // also without a store: a batch in hand goes on
		}
		const FAAFire& Fire = Processes.GetBuildings()[Machine.Building].Fire;
		const bool bStove = Fire.Exists() && !Fire.HasHearth();
		if (Machine.Recipes.Num() == 0 && !bStove)
		{
			return EAAWork::NoRecipe;
		}
		if (Machine.Store < 0)
		{
			return EAAWork::NoStore;
		}
		if (Machine.State == EAAProcessState::HeatingUp || Machine.State == EAAProcessState::OutsideWindow)
		{
			return EAAWork::HeatingUp;  // outside: the hearth is still too hot, after a hotter recipe
		}

		// It stood still in the last step. Goods, fuel or the player's orders may have come since then, and a
		// window must not go on saying what is missing when it is there: this is what the next step will find.
		const bool bFuel = Algo::AnyOf(Machine.Firebox, [](const FAALot& Lot) { return Lot.Quantity > 0.0; })
			|| Algo::AnyOf(Processes.GetFuels(Machine.Building), [&](int32 Fuel) { return Processes.Count(Machine.Store, Fuel) > 0.0; });
		if (bStove)
		{
			return bFuel ? EAAWork::Working : EAAWork::NoFuel;
		}
		int32 Next = Machine.Batch.Num() > 0 ? Machine.Recipe : INDEX_NONE;
		for (int32 Turn = 0; Turn < Machine.Recipes.Num() && Next < 0; ++Turn)
		{
			Next = Processes.FindMissingInput(Index, Machine.Recipes[Turn]) < 0 ? Machine.Recipes[Turn] : INDEX_NONE;
		}
		if (Next < 0)
		{
			return EAAWork::WaitingForGoods;
		}
		if (Fire.HasHearth())
		{
			const double Hearth = Processes.GetHearthKelvin(Index);
			const FAARecipe& Recipe = Processes.GetRecipes()[Next];
			return Hearth >= Recipe.TMin && Hearth <= Recipe.TMax ? EAAWork::Working : bFuel || Hearth > Recipe.TMax ? EAAWork::HeatingUp : EAAWork::NoFuel;
		}
		return EAAWork::Working;
	}
}

bool UAAHeatBridgeSubsystem::GetMachineView(int32 PieceId, FAAMachineView& Out) const
{
	const int32 Index = FindMachine(PieceId);
	if (Index < 0)
	{
		return false;
	}
	const FAAProcessSystem& Processes = Sim->Processes;
	const FAAItemTable& Items = Processes.GetItems();
	const FAAProcessMachine& Machine = Processes.GetMachine(Index);
	const FAAMachine& Body = Sim->Heat.GetMachine(Machine.HeatMachine);
	const FAABuildingType& Building = Processes.GetBuildings()[Machine.Building];

	Out = FAAMachineView();
	Out.PieceId = PieceId;
	if (const EAAPieceType* Type = BuildingOfType.FindKey(Machine.Building))
	{
		Out.Type = *Type;
	}

	// What it makes.
	Out.Work = WorkOf(*Sim, Index);
	Out.bOn = Processes.IsMachineOn(Sim->Heat, Index);
	if (Machine.Batch.Num() > 0 && Machine.Recipe >= 0)
	{
		Out.Recipe = RecipeNames[Machine.Recipe];
		Out.Progress = Machine.Progress;
	}
	for (const int32 Recipe : Machine.Recipes)
	{
		Out.Recipes.Add(RecipeNames[Recipe]);
		Out.bHasWork |= Processes.FindMissingInput(Index, Recipe) < 0;
	}
	Out.bHasWork |= Machine.Batch.Num() > 0;
	if (Out.Work == EAAWork::WaitingForGoods)
	{
		for (const FAARecipeInput& Input : Processes.GetRecipes()[Machine.Recipes[0]].Inputs)
		{
			// A part of a piece in the store is no help: one bar is missing then, not 0.98.
			const double Lacks = Input.Amount - AAGoods::WholeQuantity(ItemNames[Input.Item], Processes.Count(Machine.Store, Input.Item));
			if (Lacks > FAAProcessSystem::QuantityTolerance)
			{
				Out.Missing.Add(ItemNames[Input.Item], Lacks);
			}
		}
	}
	Out.Speed = Body.Speed;
	Out.BatchesDone = Machine.Batches;

	// What it feels.
	Out.FeltCelsius = Body.MeanTemperature - KelvinOffset;
	Out.BodyCelsius = Body.BodyTemperature - KelvinOffset;
	Out.bHasLimits = Body.HasColdBand();
	if (Out.bHasLimits)
	{
		Out.SlowColdCelsius = Body.TCold - KelvinOffset;
		Out.StopColdCelsius = Body.TFreeze - KelvinOffset;
		Out.RestartColdCelsius = Body.TFreezeReset - KelvinOffset;
		Out.SlowHotCelsius = Body.TWarn - KelvinOffset;
		Out.StopHotCelsius = Body.TTrip - KelvinOffset;
		Out.RestartHotCelsius = Body.TReset - KelvinOffset;
	}

	// Its fire.
	Out.bBurnsFuel = Building.Fire.Exists();
	Out.bHasHearth = Building.Fire.HasHearth();
	if (Out.bHasHearth)
	{
		Out.HearthCelsius = Processes.GetHearthKelvin(Index) - KelvinOffset;
		const int32 Recipe = Machine.Recipe >= 0 ? Machine.Recipe : Machine.Recipes.Num() > 0 ? Machine.Recipes[0] : -1;
		if (Recipe >= 0)
		{
			Out.WindowLowCelsius = Processes.GetRecipes()[Recipe].TMin - KelvinOffset;
			Out.WindowHighCelsius = Processes.GetRecipes()[Recipe].TMax - KelvinOffset;
		}
	}
	Out.FireKilowatts = Machine.FireWatts / 1000.0;
	// In the step in which a batch ends, the heat of its goods goes up the flue all at once: thousands of kilowatts for
	// a tenth of a second. That is no fire, and only a flash in the window.
	Out.FlueKilowatts = FMath::Min(Machine.FlueWatts, Machine.FireWatts + FMath::Max(Machine.RecipeWatts, 0.0)) / 1000.0;
	Out.RoomKilowatts = Machine.BodyWatts / 1000.0;
	Out.bInRoom = RoomOf(*Sim, Body) >= 0;
	for (const int32 Fuel : Processes.GetFuels(Machine.Building))
	{
		Out.Fuel.Add(ItemNames[Fuel], Processes.Count(Machine.Store, Fuel));
		if (Out.Work == EAAWork::NoFuel && CanBeHad(ItemNames[Fuel]))
		{
			Out.WouldBurn.Add(ItemNames[Fuel]);
		}
	}
	if (const FAALot* Burning = Machine.Firebox.FindByPredicate([](const FAALot& Lot) { return Lot.Quantity > 0.0; }))
	{
		const double FuelHeat = Items[Burning->Item].FuelHeat;
		Out.FuelKgPerMinute = FuelHeat > 0.0 ? Machine.FireWatts / FuelHeat * 60.0 : 0.0;
	}

	const int32* StorePiece = Machine.Store >= 0 ? StoreOfPiece.FindKey(Machine.Store) : nullptr;
	Out.StorePieceId = StorePiece ? *StorePiece : 0;
	for (const TArray<FAALot>* Lots : { &Machine.Batch, &Machine.Inputs, &Machine.Outputs, &Machine.Firebox })
	{
		for (const FAALot& Lot : *Lots)
		{
			if (Lot.Quantity > 0.0)
			{
				Out.Inside.Add(ItemNames[Lot.Item], Lot.Quantity);
			}
		}
	}
	return true;
}

bool UAAHeatBridgeSubsystem::GetMachineLook(int32 PieceId, FAAMachineLook& Out) const
{
	Out = FAAMachineLook();
	if (const int32 Store = FindStoreOf(PieceId); Store >= 0)
	{
		double CubicMetres = 0.0;
		for (const FAALot& Lot : Sim->Processes.GetStore(Store).Lots)
		{
			CubicMetres += Sim->Processes.GetItems().VolumeOf(Lot);
		}
		Out.Fill = FMath::Clamp(CubicMetres / FullStoreCubicMetres, 0.0, 1.0);
		const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
		const FAAPiece* Piece = Build ? Build->FindPiece(PieceId) : nullptr;
		Out.BodyCelsius = Piece ? GetCellCelsius(Piece->Origin) : GetAmbientCelsius();
		return true;
	}
	const int32 Index = FindMachine(PieceId);
	if (Index < 0)
	{
		return false;
	}
	const FAAProcessMachine& Machine = Sim->Processes.GetMachine(Index);
	const FAAMachine& Body = Sim->Heat.GetMachine(Machine.HeatMachine);
	const FAAFire& Fire = Sim->Processes.GetBuildings()[Machine.Building].Fire;
	Out.Speed = WorkOf(*Sim, Index) == EAAWork::Working ? Body.Speed : 0.0;
	Out.BodyCelsius = Body.BodyTemperature - KelvinOffset;
	Out.HearthCelsius = Fire.HasHearth() ? Sim->Processes.GetHearthKelvin(Index) - KelvinOffset : 0.0;
	Out.Fire = Fire.Exists() ? FMath::Clamp((Machine.FireWatts + FMath::Max(Machine.RecipeWatts, 0.0)) / Fire.MostWatts, 0.0, 1.0) : 0.0;
	return true;
}

// ---------------------------------------------------------------------------------------------
// Temperatures and rooms
// ---------------------------------------------------------------------------------------------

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

float UAAHeatBridgeSubsystem::GetShownKelvin(const FIntVector& SimCell, int32 Axis, bool bHigh) const
{
	const FAAHeatWorld& Heat = Sim->Heat;
	float Kelvin = 0.0f;
	if (Heat.GetWallFaceTemperature(SimCell, static_cast<EAAAxis>(Axis), bHigh, Kelvin))
	{
		return Kelvin;
	}
	const float Here = Heat.GetTemperature(SimCell);
	const FIntVector Below = SimCell - FIntVector(0, 0, 1);
	const bool bMachine = IsMachineCell(SimCell - SimOffset);
	if (Axis == 2 && !bHigh && Heat.IsFoundation(Below) && (bMachine || Heat.GetRoomAt(SimCell) >= 0))
	{
		// The top of a floor: between the slab and what is above it, it is as far down as half that cell takes
		// of the whole way, and on air the film of still air on the boards too.
		const FAAHeatParams& Params = Heat.GetParams();
		const double Half = bMachine ? 0.5 * Params.CellSize / FMath::Max(Heat.GetMaterials()[Heat.GetMaterial(SimCell)].Conductivity, UE_SMALL_NUMBER)
			: 0.5 * Params.CellSize / Params.AirConductivity + Params.IndoorFilm;
		return static_cast<float>(Here - FMath::Clamp(Heat.GetFaceConductance(SimCell, EAAAxis::Z) * Half, 0.0, 1.0) * (Here - Heat.GetTemperature(Below)));
	}
	if (bMachine && Axis == 2 && !bHigh && !IsMachineCell(Below - SimOffset))
	{
		return Heat.GetParams().AmbientTemperature;  // the snow a machine stands on
	}
	return Here;
}

double UAAHeatBridgeSubsystem::GetSurfaceCelsius(const FVector& WorldCm, const FVector& Normal) const
{
	// The visor's material does the same (VISOR_HLSL in Tools/harness/make_materials.py).
	const FVector N = Normal.GetSafeNormal();
	const FVector A = N.GetAbs();
	const int32 Axis = A.X >= A.Y && A.X >= A.Z ? 0 : A.Y >= A.Z ? 1 : 2;

	// A machine shows its own temperature. A wall stands on the border between two cells, 6 or 10 cm thick on
	// either side: a machine right against it, on this side or the other, must not be taken for it.
	const FVector Grid = AABuild::WorldToGrid(WorldCm);
	const double Off = (Grid[Axis] - FMath::RoundToDouble(Grid[Axis])) * FMath::Sign(N[Axis]);
	FIntVector Behind = AABuild::WorldToCell(WorldCm - N * 5.0);
	bool bMachine = IsMachineZone(GetZone(Behind));
	if (A[Axis] > 0.8 && Off > 0.03 && Off < 0.13)
	{
		FVector Across = Grid;
		Across[Axis] -= 0.16 * FMath::Sign(N[Axis]);
		bMachine = bMachine && GetZone(AABuild::WorldToCell(WorldCm)) / MachineZones == GetZone(AABuild::WorldToCell(AABuild::GridToWorld(Across))) / MachineZones;
	}
	if (bMachine)
	{
		return GetCellCelsius(Behind);
	}
	// From far enough below for the lid of a roof vent, which lies 38 cm above the roof's underside.
	const FIntVector Front = AABuild::WorldToCell(WorldCm + N * (N.Z < -0.5 ? 45.0 : 10.0));
	if (!bReady || !GetSimBox().ContainsCell(Front))
	{
		return GetAmbientCelsius();
	}
	return GetShownKelvin(Front + SimOffset, Axis, N[Axis] < 0.0) - KelvinOffset;
}

double UAAHeatBridgeSubsystem::GetMeanAirCelsius(const FAAGridBox& GridBox, bool* bOutAny) const
{
	const FAAGridBox Box = Clip(GridBox, GetSimBox());
	double Sum = 0.0;
	int64 Count = 0;
	if (bReady && !Box.IsEmpty())
	{
		ForEachCell(Box.Min, Box.Max, [&](const FIntVector& Cell)
		{
			if (IsAirCell(Cell))
			{
				Sum += Sim->Heat.GetTemperature(Cell + SimOffset);
				++Count;
			}
		});
	}
	if (bOutAny)
	{
		*bOutAny = Count > 0;
	}
	return Count > 0 ? Sum / Count - KelvinOffset : GetAmbientCelsius();
}

bool UAAHeatBridgeSubsystem::IsAirCell(const FIntVector& GridCell) const
{
	return bReady && GridCell.Z >= GroundTopZ && GetSimBox().ContainsCell(GridCell) && Sim->Heat.GetMaterial(GridCell + SimOffset) == 0;
}

void UAAHeatBridgeSubsystem::CopyLayerKelvin(int32 GridZ, TArray<float>& Out) const
{
	Out.Reset();
	if (bReady)
	{
		Sim->Heat.CopySlice(GridZ + SimOffset.Z, 0, 0, BoxCellsX, BoxCellsY, Out);
	}
}

namespace
{
	/**
	 * What the machines in a room give it, watts. The sim's own FAARoom::WattsFromMachines also has the heat of
	 * goods that leave a machine warmer or colder than they came: it comes in one lump at the end of a batch,
	 * up to 150 kW for a tenth of a second, and would make the panel flicker. The machines' windows don't show
	 * it either, so the panel's number is the sum of theirs.
	 */
	double WattsOfMachinesIn(const FAASimWorld& Sim, int32 Room)
	{
		double Watts = 0.0;
		for (int32 Index = 0; Index < Sim.Processes.NumMachines(); ++Index)
		{
			const FAAProcessMachine& Machine = Sim.Processes.GetMachine(Index);
			if (!Machine.bAlive || Machine.HeatMachine >= Sim.Heat.NumMachines())
			{
				continue;
			}
			const FAAMachine& Body = Sim.Heat.GetMachine(Machine.HeatMachine);
			if (RoomOf(Sim, Body) == Room)
			{
				Watts += Machine.BodyWatts + Body.WasteHeatWatts * Body.Speed;
			}
		}
		return Watts;
	}

	/**
	 * How far some open doors and vents reach from bottom to top. Warm air leaves high up and cold air comes in for it
	 * lower down: those that all lie at one height, as a vent in a roof does alone, let none pass.
	 */
	struct FOpenHeights
	{
		double Lowest = TNumericLimits<double>::Max();
		double Highest = TNumericLimits<double>::Lowest();
		void Add(const FAAOpening& Opening)
		{
			Lowest = FMath::Min(Lowest, Opening.Middle - 0.5 * Opening.Height);
			Highest = FMath::Max(Highest, Opening.Middle + 0.5 * Opening.Height);
		}
		bool LetAirPass() const { return Highest - Lowest >= 1.0e-6; }
	};
}

bool UAAHeatBridgeSubsystem::GetRoomView(const FVector& WorldCm, FAARoomView& Out, bool bWithWayOut) const
{
	Out = FAARoomView();
	Out.Celsius = GetAmbientCelsius();
	if (!bReady)
	{
		return false;
	}
	const FAAHeatWorld& Heat = Sim->Heat;
	FIntVector Cell = AABuild::WorldToCell(WorldCm) + SimOffset;
	if (Heat.IsFoundation(Cell))
	{
		++Cell.Z;  // feet that stand a hair below the floor
	}
	Out.Room = Heat.GetRoomAt(Cell);
	if (Out.Room >= 0)
	{
		const FAARoom& Room = Heat.GetRoom(Out.Room);
		Out.Kind = FAARoomView::EKind::Room;
		Out.Celsius = Room.MeanKelvin - KelvinOffset;
		Out.AirCubicMetres = Room.Volume;
		Out.FromMachines = WattsOfMachinesIn(*Sim, Out.Room) / 1000.0;
		Out.ThroughWalls = Room.WattsThroughWalls / 1000.0;
		Out.ThroughFloor = Room.WattsThroughFloor / 1000.0;
		Out.ThroughOpenings = Room.WattsThroughOpenings / 1000.0;
		Out.AirPerSecond = Room.OutdoorAir;
		Out.Openings = Room.Openings.Num();
		// A door to another room needs no second opening: it takes as much back as it gives.
		FOpenHeights Heights;
		bool bToRoom = false;
		for (const int32 Index : Room.Openings)
		{
			const FAAOpening& Opening = Heat.GetOpening(Index);
			if (Opening.bOpen)
			{
				++Out.OpeningsOpen;
				bToRoom |= Opening.RoomLow >= 0 && Opening.RoomHigh >= 0;
				Heights.Add(Opening);
			}
		}
		Out.bNoDraught = Out.OpeningsOpen > 0 && !bToRoom && !Heights.LetAirPass();
		return true;
	}

	// Outdoors, or under a roof that is not closed in: that is told apart by whether there is a way to go.
	if (LastWayOut.BuildNumber != BuildNumber || LastWayOut.Cell != Cell)
	{
		LastWayOut.BuildNumber = BuildNumber;
		LastWayOut.Cell = Cell;
		LastWayOut.Gap = FVector::ZeroVector;
		Heat.FindWayOut(Cell, LastWayOut.Way);
		FIntVector GapCell;
		EAAAxis GapAxis = EAAAxis::X;
		if (Heat.FindGap(LastWayOut.Way, GapCell, GapAxis))
		{
			// The middle of a face: half a cell on in the two directions it lies in.
			LastWayOut.Gap = FVector(GapCell - SimOffset) + FVector(0.5);
			LastWayOut.Gap[static_cast<int32>(GapAxis)] -= 0.5;
		}
		else if (LastWayOut.Way.Num() > 1)
		{
			// Nothing stands beside the gap to know it by, as in a yard without any roof: the last face on the way,
			// there the one level with the top of the walls.
			LastWayOut.Gap = (FVector(LastWayOut.Way.Last() - SimOffset) + FVector(LastWayOut.Way.Last(1) - SimOffset)) * 0.5 + FVector(0.5);
		}
		for (FIntVector& Step : LastWayOut.Way)
		{
			Step -= SimOffset;
		}
	}
	if (LastWayOut.Way.Num() > 1)
	{
		Out.Kind = FAARoomView::EKind::UnderRoof;
		if (bWithWayOut)
		{
			Out.WayOut = LastWayOut.Way;
			Out.Gap = LastWayOut.Gap;
		}
	}
	return true;
}

void UAAHeatBridgeSubsystem::GetOpenRooms(const FVector& WorldCm, TArray<FAAOpenRoomView>& Out) const
{
	Out.Reset();
	if (!bReady)
	{
		return;
	}
	const FAAHeatWorld& Heat = Sim->Heat;
	// By the openings and not by the rooms: there are few of them, and asking for a room adds up all its air.
	struct FRoomHeights { int32 Room; FOpenHeights Heights; };
	TArray<FRoomHeights, TInlineAllocator<16>> Rooms;
	for (int32 Index = 0; Index < Heat.NumOpenings(); ++Index)
	{
		const FAAOpening& Opening = Heat.GetOpening(Index);
		if (!Opening.bAlive || !Opening.bOpen || (Opening.RoomLow < 0) == (Opening.RoomHigh < 0))
		{
			continue;  // shut, between two rooms, or with the outdoors on both sides
		}
		const int32 Number = FMath::Max(Opening.RoomLow, Opening.RoomHigh);
		FRoomHeights* Room = Rooms.FindByPredicate([Number](const FRoomHeights& Known) { return Known.Room == Number; });
		(Room ? *Room : Rooms.Add_GetRef({ Number, FOpenHeights() })).Heights.Add(Opening);
	}
	const FVector Place = AABuild::WorldToGrid(WorldCm) + FVector(SimOffset);
	for (const FRoomHeights& Open : Rooms)
	{
		if (Open.Heights.LetAirPass())
		{
			const FAARoom& Room = Heat.GetRoom(Open.Room);
			FAAOpenRoomView& View = Out.AddDefaulted_GetRef();
			View.Room = Open.Room;
			View.Celsius = Room.MeanKelvin - KelvinOffset;
			View.AirPerSecond = Room.OutdoorAir;
			View.Metres = FMath::Sqrt(FBox(FVector(Room.Bounds.Min), FVector(Room.Bounds.Max)).ComputeSquaredDistanceToPoint(Place));
		}
	}
}

bool UAAHeatBridgeSubsystem::GetAirsBeside(const FAAPiece& Piece, FAARoomView& OutWarm, FAARoomView& OutCold) const
{
	FAAFaceBox Faces = AABuild::GetFaces(Piece);
	if (Piece.Type == EAAPieceType::Foundation)
	{
		Faces.Axis = 2;
		Faces.Cells = FAAGridBox(Piece.Origin, Piece.Origin + FIntVector(AABuild::FoundationSize, AABuild::FoundationSize, 1));
	}
	if (!bReady || Faces.IsEmpty())
	{
		return false;
	}
	const FAAHeatWorld& Heat = Sim->Heat;
	const double Outdoors = GetAmbientCelsius();
	auto AirOf = [&Heat, Outdoors](int32 Room)
	{
		FAARoomView Air;
		Air.Room = Room;
		Air.Kind = Room >= 0 ? FAARoomView::EKind::Room : FAARoomView::EKind::Outdoors;
		Air.Celsius = Room >= 0 ? Heat.GetRoom(Room).MeanKelvin - KelvinOffset : Outdoors;
		return Air;
	};
	bool bFound = false;
	for (int32 X = Faces.Cells.Min.X; X < Faces.Cells.Max.X; ++X)
	{
		for (int32 Y = Faces.Cells.Min.Y; Y < Faces.Cells.Max.Y; ++Y)
		{
			for (int32 Z = Faces.Cells.Min.Z; Z < Faces.Cells.Max.Z; ++Z)
			{
				const FIntVector High = FIntVector(X, Y, Z) + SimOffset;
				FIntVector Low = High;
				--Low[Faces.Axis];
				const FAARoomView A = AirOf(Heat.GetRoomAt(Low));
				const FAARoomView B = AirOf(Heat.GetRoomAt(High));
				if (A.Room != B.Room && (!bFound || FMath::Abs(A.Celsius - B.Celsius) > OutWarm.Celsius - OutCold.Celsius))
				{
					OutWarm = A.Celsius >= B.Celsius ? A : B;
					OutCold = A.Celsius >= B.Celsius ? B : A;
					bFound = true;
				}
			}
		}
	}
	return bFound;
}

// ---------------------------------------------------------------------------------------------
// What the visor is told
// ---------------------------------------------------------------------------------------------

namespace
{
	const FIntVector ChunkCount(BoxCellsX / FAAHeatWorld::ChunkSize, BoxCellsY / FAAHeatWorld::ChunkSize, BoxCellsZ / FAAHeatWorld::ChunkSize);

	int32 ChunkIndex(const FIntVector& Chunk)
	{
		return Chunk.X + ChunkCount.X * (Chunk.Y + ChunkCount.Y * Chunk.Z);
	}

	bool IsChunk(const FIntVector& Chunk)
	{
		return Chunk.X >= 0 && Chunk.Y >= 0 && Chunk.Z >= 0 && Chunk.X < ChunkCount.X && Chunk.Y < ChunkCount.Y && Chunk.Z < ChunkCount.Z;
	}

	/** Adds a number to the list of every chunk that a box of sim cells reaches into. */
	void AddToChunks(const FIntVector& Min, const FIntVector& Max, int32 Number, TArray<TArray<int32>>& Lists)
	{
		constexpr int32 Size = FAAHeatWorld::ChunkSize;
		const FIntVector First(FMath::Max(0, Min.X) / Size, FMath::Max(0, Min.Y) / Size, FMath::Max(0, Min.Z) / Size);
		const FIntVector Last(FMath::Min(BoxCellsX, Max.X) - 1, FMath::Min(BoxCellsY, Max.Y) - 1, FMath::Min(BoxCellsZ, Max.Z) - 1);
		if (Last.X >= 0 && Last.Y >= 0 && Last.Z >= 0)
		{
			ForEachCell(First, FIntVector(Last.X / Size + 1, Last.Y / Size + 1, Last.Z / Size + 1), [&](const FIntVector& Chunk)
			{
				Lists[ChunkIndex(Chunk)].Add(Number);
			});
		}
	}
}

FIntVector UAAHeatBridgeSubsystem::GetChunkCount()
{
	static_assert(ChunkCells == FAAHeatWorld::ChunkSize, "the visor's chunks are the sim's");
	return ChunkCount;
}

void UAAHeatBridgeSubsystem::FindWhatIsInChunks() const
{
	const int32 Num = ChunkCount.X * ChunkCount.Y * ChunkCount.Z;
	PiecesInChunk.SetNum(Num);
	RoomsInChunk.SetNum(Num);
	ChunkWatches.SetNum(Num);
	if (InChunksNumber == BuildNumber)
	{
		return;
	}
	InChunksNumber = BuildNumber;
	for (int32 Index = 0; Index < Num; ++Index)
	{
		PiecesInChunk[Index].Reset();
		RoomsInChunk[Index].Reset();
	}
	if (const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr)
	{
		const TArray<FAAPiece>& Pieces = Build->GetPieces();
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			// One cell more on every side: a wall is seen from the cells beside it, a floor from those above.
			const FAACellBox Box = ToSim(AABuild::GetCells(Pieces[Index]));
			AddToChunks(Box.Min - FIntVector(1, 1, 1), Box.Max + FIntVector(1, 1, 1), Index, PiecesInChunk);
		}
	}
	for (int32 Room = 0; Room < Sim->Heat.NumRooms(); ++Room)
	{
		if (Sim->Heat.GetRoom(Room).bAlive)
		{
			AddToChunks(Sim->Heat.GetRoom(Room).Bounds.Min, Sim->Heat.GetRoom(Room).Bounds.Max, Room, RoomsInChunk);
		}
	}
}

const UAAHeatBridgeSubsystem::FChunkWatch& UAAHeatBridgeSubsystem::LookAt(const FIntVector& Chunk) const
{
	FindWhatIsInChunks();
	const int32 Index = ChunkIndex(Chunk);
	FChunkWatch& Watch = ChunkWatches[Index];
	const FAAHeatWorld& Heat = Sim->Heat;
	if (Watch.BuildNumber != BuildNumber)
	{
		Watch.BuildNumber = BuildNumber;
		TArray<uint16> Zones;
		TArray<FSeenFace> Faces;
		if (PiecesInChunk[Index].Num() + RoomsInChunk[Index].Num() > 0)
		{
			Zones.SetNumZeroed(CellsPerChunk);
			const FIntVector Low = Chunk * ChunkCells;
			const FAAGridBox InHere(Low, Low + FIntVector(ChunkCells, ChunkCells, ChunkCells));
			auto PlaceOf = [&Low](const FIntVector& Cell)
			{
				return (Cell.X - Low.X) + ChunkCells * ((Cell.Y - Low.Y) + ChunkCells * (Cell.Z - Low.Z));
			};
			auto Add = [&](const FAACellBox& Box, int32 Zone)
			{
				const FAAGridBox Part = Clip(FAAGridBox(Box.Min, Box.Max), InHere);
				ForEachCell(Part.Min, Part.Max, [&](const FIntVector& Cell) { Zones[PlaceOf(Cell)] += static_cast<uint16>(Zone); });
			};

			for (const int32 Room : RoomsInChunk[Index])
			{
				const FAACellBox& Bounds = Heat.GetRoom(Room).Bounds;
				const FAAGridBox Part = Clip(FAAGridBox(Bounds.Min, Bounds.Max), InHere);
				ForEachCell(Part.Min, Part.Max, [&](const FIntVector& Cell)
				{
					if (Heat.GetRoomAt(Cell) == Room)
					{
						Zones[PlaceOf(Cell)] = static_cast<uint16>(FirstRoomZone + Room % NumRoomZones);
					}
				});
			}
			const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
			const TArray<FAAPiece> None;
			const TArray<FAAPiece>& Pieces = Build ? Build->GetPieces() : None;
			for (const int32 Which : PiecesInChunk[Index])
			{
				const FAAPiece& Piece = Pieces[Which];
				if (Piece.Type == EAAPieceType::Foundation)
				{
					Add(ToSim(AABuild::GetCells(Piece)), FoundationZone);
				}
				else if (const int32 Machine = FindMachine(Piece.Id); Machine >= 0)
				{
					Add(ToSim(AABuild::GetCells(Piece)), MachineZones * (1 + Machine % NumMachineZones));
				}
			}

			// The surfaces, each noted at the cells it is seen from. That may be a machine's: one sees past it.
			auto IsRoomZone = [](int32 Zone) { return Zone >= FirstRoomZone && Zone < FirstRoomZone + NumRoomZones; };
			auto See = [&](const FIntVector& Cell, int32 Axis, bool bHigh, bool bFloor, int32 PieceId)
			{
				if (!InHere.ContainsCell(Cell))
				{
					return;
				}
				uint16& Zone = Zones[PlaceOf(Cell)];
				if (Zone % MachineZones == OutdoorZone && !bFloor)
				{
					Zone += OutsideOfWallZone;
				}
				if (IsRoomZone(Zone) || IsMachineZone(Zone) || (Zone == OutsideOfWallZone && !bFloor))
				{
					FSeenFace& Face = Faces.AddDefaulted_GetRef();
					Face.Cell = static_cast<uint16>(PlaceOf(Cell));
					Face.Axis = static_cast<uint8>(Axis);
					Face.bHigh = bHigh;
					Face.bFloor = bFloor;
					Face.PieceId = PieceId;
				}
			};
			for (const int32 Which : PiecesInChunk[Index])
			{
				const FAAPiece& Piece = Pieces[Which];
				if (Piece.Type == EAAPieceType::Foundation)
				{
					const FAACellBox Box = ToSim(AABuild::GetCells(Piece));
					ForEachCell(FIntVector(Box.Min.X, Box.Min.Y, Box.Max.Z), FIntVector(Box.Max.X, Box.Max.Y, Box.Max.Z + 1),
						[&](const FIntVector& Above) { See(Above, 2, /*bHigh*/ false, /*bFloor*/ true, Piece.Id); });
				}
				else if (AABuild::IsMachine(Piece.Type))
				{
					// What it stands on, also if that is snow.
					const FAACellBox Box = ToSim(AABuild::GetCells(Piece));
					ForEachCell(Box.Min, FIntVector(Box.Max.X, Box.Max.Y, Box.Min.Z + 1), [&](const FIntVector& Lowest)
					{
						if (!Heat.IsFoundation(Lowest - FIntVector(0, 0, 1)))
						{
							See(Lowest, 2, /*bHigh*/ false, /*bFloor*/ true, Piece.Id);
						}
					});
				}
				else if (const FAAFaceBox Wall = AABuild::GetFaces(Piece); !Wall.IsEmpty())
				{
					const FAACellBox Box = ToSim(Wall.Cells);
					ForEachCell(Box.Min, Box.Max, [&](const FIntVector& Cell)
					{
						See(Cell, Wall.Axis, /*bHigh*/ false, /*bFloor*/ false, Piece.Id);
						See(Cell - UnitOf(Wall.Axis), Wall.Axis, /*bHigh*/ true, /*bFloor*/ false, Piece.Id);
					});
				}
			}
			Faces.Sort([](const FSeenFace& A, const FSeenFace& B)
			{
				return A.Cell != B.Cell ? A.Cell < B.Cell : A.Axis != B.Axis ? A.Axis < B.Axis : A.bHigh < B.bHigh;
			});
			if (!Zones.ContainsByPredicate([](int32 Zone) { return Zone != OutdoorZone; }))
			{
				Zones.Empty();
			}
		}
		if (Zones != Watch.Zones || Faces != Watch.Faces)
		{
			Watch.Zones = MoveTemp(Zones);
			Watch.Faces = MoveTemp(Faces);
			++Watch.Given;
		}
	}
	return Watch;
}

int32 UAAHeatBridgeSubsystem::GetZone(const FIntVector& GridCell) const
{
	const FIntVector Cell = GridCell + SimOffset;
	if (!bReady || !GetSimBox().ContainsCell(GridCell))
	{
		return OutdoorZone;
	}
	const FIntVector Chunk(Cell.X / ChunkCells, Cell.Y / ChunkCells, Cell.Z / ChunkCells);
	const FIntVector Place = Cell - Chunk * ChunkCells;
	const FChunkWatch& Watch = LookAt(Chunk);
	return Watch.Zones.Num() > 0 ? Watch.Zones[Place.X + ChunkCells * (Place.Y + ChunkCells * Place.Z)] : OutdoorZone;
}

uint32 UAAHeatBridgeSubsystem::GetChunkRevision(const FIntVector& Chunk) const
{
	if (!bReady || !IsChunk(Chunk))
	{
		return 0;
	}
	LookAt(Chunk);
	FChunkWatch& Watch = ChunkWatches[ChunkIndex(Chunk)];
	// The sim's own number goes up everywhere when it gets colder outdoors. Where everything is
	// outdoors that is no news: the visor asks the clock there.
	if (Watch.Zones.Num() > 0)
	{
		const uint32 Now = Sim->Heat.GetChunkRevision(Chunk);
		if (Now != Watch.Seen)
		{
			Watch.Seen = Now;
			++Watch.Given;
		}
	}
	return Watch.Given;
}

bool UAAHeatBridgeSubsystem::CopyChunk(const FIntVector& Chunk, TArrayView<FVector4f> Out) const
{
	if (!bReady || !IsChunk(Chunk) || Out.Num() != CellsPerChunk)
	{
		return false;
	}
	const FChunkWatch& Watch = LookAt(Chunk);
	if (Watch.Zones.Num() == 0)
	{
		const float Outdoors = Sim->Heat.GetParams().AmbientTemperature;
		for (FVector4f& Cell : Out)
		{
			Cell = FVector4f(Outdoors, Outdoors, Outdoors, 0.0f);
		}
		return true;
	}
	TArray<float> Kelvin;
	Kelvin.SetNumUninitialized(CellsPerChunk);
	Sim->Heat.CopyChunk(Chunk, Kelvin);
	for (int32 Index = 0; Index < CellsPerChunk; ++Index)
	{
		const int32 Zone = Watch.Zones[Index];
		Out[Index] = FVector4f(Kelvin[Index], Kelvin[Index], Kelvin[Index], IsMachineZone(Zone) ? Zone + FMath::Clamp(Kelvin[Index], 0.0f, MostMachineKelvin) / KelvinPerZone : Zone);
	}
	// Where a cell has a wall on both sides, what is seen on that axis is the mean of the two.
	const FIntVector Low = Chunk * ChunkCells;
	for (int32 First = 0; First < Watch.Faces.Num();)
	{
		const FSeenFace& Face = Watch.Faces[First];
		const FIntVector Cell = Low + FIntVector(Face.Cell % ChunkCells, Face.Cell / ChunkCells % ChunkCells, Face.Cell / (ChunkCells * ChunkCells));
		float Sum = 0.0f;
		int32 Next = First;
		for (; Next < Watch.Faces.Num() && Watch.Faces[Next].Cell == Face.Cell && Watch.Faces[Next].Axis == Face.Axis; ++Next)
		{
			Sum += GetShownKelvin(Cell, Face.Axis, Watch.Faces[Next].bHigh);
		}
		Out[Face.Cell][Face.Axis] = Sum / (Next - First);
		First = Next;
	}
	return true;
}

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

	bool UnpackSim(const FString& Text, int32 Bytes, double Check, FAASimWorld& Out, FString& OutError, FText& OutToPlayer)
	{
		TArray<uint8> Packed;
		TArray<uint8> Raw;
		OutError = TEXT("its data is damaged");
		if (Text.IsEmpty() || !FBase64::Decode(Text, Packed) || PackedCheck(Packed.GetData(), Packed.Num(), Bytes) != Check)
		{
			return false;
		}
		Raw.SetNumUninitialized(Bytes);
		if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), static_cast<int64>(Bytes), Packed.GetData(), static_cast<int64>(Packed.Num())))
		{
			return false;
		}
		if (!Out.Load(Raw, OutError))
		{
			// The bytes are those that were saved: it was another sim that wrote them.
			OutToPlayer = NSLOCTEXT("AboveAmbient", "Save_OtherVersion", "the save is from another version of the game");
			return false;
		}
		return true;
	}

	/** Whether two tables name the same things in the same order (Count: only the first so many). */
	template <typename TableType>
	bool HaveSameNames(const TableType& A, const TableType& B, int32 Count = -1)
	{
		const int32 Num = Count >= 0 ? Count : A.Num();
		if (A.Num() < Num || B.Num() < Num || (Count < 0 && A.Num() != B.Num()))
		{
			return false;
		}
		for (int32 Index = 0; Index < Num; ++Index)
		{
			if (A[Index].Name != B[Index].Name)
			{
				return false;
			}
		}
		return true;
	}

	/** { "12": 0, "15": 1 }: for every piece of the given kind its place in the sim, -1 if the sim has none for it. */
	template <typename PredicateType>
	TSharedRef<FJsonObject> PlacesToJson(const TArray<FAAPiece>& Pieces, const TMap<int32, int32>& PlaceOf, PredicateType&& IsOfKind)
	{
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		for (const FAAPiece& Piece : Pieces)
		{
			if (IsOfKind(Piece.Type))
			{
				const int32* Place = PlaceOf.Find(Piece.Id);
				Out->SetNumberField(FString::FromInt(Piece.Id), Place ? *Place : -1);
			}
		}
		return Out;
	}

	/**
	 * Reads such a list. False unless it names every piece of the kind and no other, gives none of the
	 * sim's things to two pieces, and IsRight says that thing and piece go together.
	 */
	template <typename PredicateType>
	bool PlacesFromJson(const FJsonObject& Saved, const TCHAR* Field, const TMap<int32, const FAAPiece*>& ById, PredicateType&& IsOfKind,
		TFunctionRef<bool(const FAAPiece&, int32)> IsRight, TMap<int32, int32>& Out)
	{
		int32 ToFind = 0;
		for (const TPair<int32, const FAAPiece*>& Entry : ById)
		{
			ToFind += IsOfKind(Entry.Value->Type) ? 1 : 0;
		}
		TSet<int32> Taken;
		int32 Found = 0;
		return ForEachPieceField(Saved, Field, [&](int32 Id, const FJsonValue& Value)
		{
			const FAAPiece* const* Piece = ById.Find(Id);
			double Number = 0.0;
			if (Piece == nullptr || !IsOfKind((*Piece)->Type) || Value.Type != EJson::Number || !Value.TryGetNumber(Number)
				|| !(Number >= -1.0 && Number <= 1.0e6) || FMath::FloorToDouble(Number) != Number)
			{
				return false;
			}
			++Found;
			const int32 Place = static_cast<int32>(Number);
			if (Place < 0)
			{
				return true;  // the sim refused it when it was placed
			}
			bool bTwice = false;
			Taken.Add(Place, &bTwice);
			Out.Add(Id, Place);
			return !bTwice && IsRight(**Piece, Place);
		}) && Found == ToFind;
	}

	bool IsStoreType(EAAPieceType Type)
	{
		return Type == EAAPieceType::Store;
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

	// The sim's own bytes hold the goods, the recipes, the fires and the links. What they don't know is
	// which piece is what.
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	const TArray<FAAPiece> Pieces = Build ? Build->GetPieces() : TArray<FAAPiece>();
	Out->SetObjectField(TEXT("machines"), PlacesToJson(Pieces, MachineOfPiece, &AABuild::IsMachine));
	Out->SetObjectField(TEXT("stores"), PlacesToJson(Pieces, StoreOfPiece, &IsStoreType));
	Out->SetObjectField(TEXT("openings"), PlacesToJson(Pieces, OpeningOfPiece, &AABuild::HasOpening));
	return Out;
}

bool UAAHeatBridgeSubsystem::ReadSaved(const FJsonObject& Saved, const TArray<FAAPiece>& Pieces, FSavedSim& Out, FString& OutError, FText& OutToPlayer) const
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
	if (!UnpackSim(Text, Bytes, Check, *Out.World, OutError, OutToPlayer))
	{
		return false;
	}
	double Steps = 0.0;
	if (!AASaved::ReadNumber(Saved, TEXT("steps"), 0.0, 1.0e15, Steps) || Steps != static_cast<double>(Out.World->GetTickCount()))
	{
		OutError = TEXT("its count of steps is not that of its data");
		return false;
	}
	if (!AASaved::ReadNumber(Saved, TEXT("seconds_owed"), 0.0, 1.0, Out.SecondsOwed))
	{
		OutError = TEXT("it does not say how far the next step is");
		return false;
	}

	// The same kind of world, and the same tables: the bridge knows everything by its place in them. (The
	// numbers behind the names may differ. A saved game goes on with those it was made with.) Behind the
	// materials of the data file stands one for each kind of machine body that has been built.
	const FAAHeatWorld& Mine = Sim->Heat;
	const FAAHeatWorld& Theirs = Out.World->Heat;
	const FAAProcessSystem& MyProcesses = Sim->Processes;
	const FAAProcessSystem& Processes = Out.World->Processes;
	if (!Theirs.HasRooms() || Theirs.GetParams().CellSize != Mine.GetParams().CellSize || Theirs.GetParams().TimeScale != Mine.GetParams().TimeScale
		|| !HaveSameNames(Mine.GetMaterials(), Theirs.GetMaterials(), NumDataMaterials) || !HaveSameNames(Mine.GetWallTypes(), Theirs.GetWallTypes())
		|| !HaveSameNames(MyProcesses.GetItems(), Processes.GetItems()) || !HaveSameNames(MyProcesses.GetBuildings(), Processes.GetBuildings())
		|| !HaveSameNames(MyProcesses.GetRecipes(), Processes.GetRecipes()))
	{
		OutError = TEXT("it was made with other materials, goods or recipes");
		OutToPlayer = NSLOCTEXT("AboveAmbient", "Save_OtherTables", "the save was made with other materials, goods or recipes");
		return false;
	}

	// Every machine among the pieces, and nothing else, has its machine in the sim, in the same place. The
	// same for stores, and for doors and vents, which must stand open or shut on both sides.
	TMap<int32, const FAAPiece*> ById;
	for (const FAAPiece& Piece : Pieces)
	{
		ById.Add(Piece.Id, &Piece);
	}
	int32 Alive = 0;
	for (int32 Index = 0; Index < Processes.NumMachines(); ++Index)
	{
		Alive += Processes.IsMachine(Index) ? 1 : 0;
	}
	const bool bMachines = PlacesFromJson(Saved, TEXT("machines"), ById, &AABuild::IsMachine, [&](const FAAPiece& Piece, int32 Index)
	{
		if (!Processes.IsMachine(Index) || Processes.GetMachine(Index).Building != BuildingOfType.FindRef(Piece.Type, -1))
		{
			return false;
		}
		const int32 Body = Processes.GetMachine(Index).HeatMachine;
		const FAACellBox Place = ToSim(AABuild::GetCells(Piece));
		return Body >= 0 && Body < Theirs.NumMachines() && Theirs.GetMachine(Body).bAlive && Theirs.GetMachine(Body).Box.Min == Place.Min && Theirs.GetMachine(Body).Box.Max == Place.Max;
	}, Out.Machines);
	if (!bMachines || Out.Machines.Num() != Alive)
	{
		OutError = TEXT("its machines are not those that stand there");
		return false;
	}
	Alive = 0;
	for (int32 Index = 0; Index < Processes.NumStores(); ++Index)
	{
		Alive += Processes.IsStore(Index) ? 1 : 0;
	}
	if (!PlacesFromJson(Saved, TEXT("stores"), ById, &IsStoreType, [&](const FAAPiece&, int32 Index) { return Processes.IsStore(Index); }, Out.Stores)
		|| Out.Stores.Num() != Alive)
	{
		OutError = TEXT("its stores are not those that stand there");
		return false;
	}
	Alive = 0;
	for (int32 Index = 0; Index < Theirs.NumOpenings(); ++Index)
	{
		Alive += Theirs.GetOpening(Index).bAlive ? 1 : 0;
	}
	const bool bOpenings = PlacesFromJson(Saved, TEXT("openings"), ById, &AABuild::HasOpening, [&](const FAAPiece& Piece, int32 Index)
	{
		const FAAOpening& There = Theirs.GetOpening(Index);
		const FAAFaceBox Hole = AABuild::GetOpeningFaces(Piece);
		const FAACellBox Place = ToSim(Hole.Cells);
		return There.bAlive && There.Cells.Min == Place.Min && There.Cells.Max == Place.Max && There.Axis == ToSim(Hole.Axis) && There.WallType == TimberWall && There.bOpen == Piece.bDoorOpen;
	}, Out.Openings);
	if (!bOpenings || Out.Openings.Num() != Alive)
	{
		OutError = TEXT("its doors and vents are not those that stand there");
		return false;
	}

	// And the walls, roofs and foundations are in the sim's own bytes: face by face the same.
	int64 Faces = 0;
	bool bSame = true;
	for (const FAAPiece& Piece : Pieces)
	{
		if (const FAAFaceBox Wall = AABuild::GetFaces(Piece); !Wall.IsEmpty())
		{
			const int32 Type = Piece.Type == EAAPieceType::BrickWall ? BrickWall : TimberWall;
			const FAACellBox Box = ToSim(Wall.Cells);
			ForEachCell(Box.Min, Box.Max, [&](const FIntVector& Cell) { bSame &= Theirs.GetWall(Cell, ToSim(Wall.Axis)) == Type; });
			Faces += Wall.Num();
		}
		else if (Piece.Type == EAAPieceType::Foundation)
		{
			const FAACellBox Box = ToSim(AABuild::GetCells(Piece));
			ForEachCell(Box.Min, Box.Max, [&](const FIntVector& Cell) { bSame &= Theirs.IsFoundation(Cell); });
		}
	}
	if (!bSame || Theirs.NumWallFaces() != Faces)
	{
		OutError = TEXT("its walls and floors are not those that stand there");
		return false;
	}
	OutError.Reset();
	return true;
}

void UAAHeatBridgeSubsystem::Load(FSavedSim& Saved)
{
	// Links between machines and stores come with the sim: they are not looked for again.
	Sim = MoveTemp(Saved.World);
	MachineOfPiece = MoveTemp(Saved.Machines);
	StoreOfPiece = MoveTemp(Saved.Stores);
	OpeningOfPiece = MoveTemp(Saved.Openings);
	Accumulator = Saved.SecondsOwed;
	LearnNames();

	// Another world: whatever was looked up before is out of date.
	++BuildNumber;
	++StateNumber;
	for (FChunkWatch& Watch : ChunkWatches)
	{
		++Watch.Given;
	}
	if (UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr)
	{
		Clock->SetSecondsSinceStep(Accumulator);
	}
}

// ---------------------------------------------------------------------------------------------
// Numbers, and questions of tests
// ---------------------------------------------------------------------------------------------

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

FString UAAHeatBridgeSubsystem::GetWallTypeName(const FIntVector& GridCell, uint8 Axis) const
{
	const int32 Type = bReady && Axis < 3 ? Sim->Heat.GetWall(GridCell + SimOffset, ToSim(Axis)) : -1;
	return Type >= 0 ? Sim->Heat.GetWallTypes()[Type].Name : FString();
}

bool UAAHeatBridgeSubsystem::IsFoundationCell(const FIntVector& GridCell) const
{
	return bReady && Sim->Heat.IsFoundation(GridCell + SimOffset);
}

bool UAAHeatBridgeSubsystem::IsMachineCell(const FIntVector& GridCell) const
{
	// Whatever is not air and not a foundation is the body of a machine.
	return bReady && GetSimBox().ContainsCell(GridCell) && Sim->Heat.GetMaterial(GridCell + SimOffset) != 0 && !Sim->Heat.IsFoundation(GridCell + SimOffset);
}

bool UAAHeatBridgeSubsystem::GetOpeningState(int32 PieceId, bool& bOutOpen) const
{
	const int32* Opening = bReady ? OpeningOfPiece.Find(PieceId) : nullptr;
	if (Opening == nullptr || !Sim->Heat.GetOpening(*Opening).bAlive)
	{
		return false;
	}
	bOutOpen = Sim->Heat.GetOpening(*Opening).bOpen;
	return true;
}

bool UAAHeatBridgeSubsystem::SetSteadyHeat(int32 PieceId, double Watts)
{
	const int32 Machine = FindMachine(PieceId);
	if (Machine < 0 || !(FMath::Abs(Watts) <= AALimits::MaxMachineWatts))
	{
		return false;
	}
	Sim->Heat.SetMachineWatts(Sim->Processes.GetMachine(Machine).HeatMachine, static_cast<float>(Watts));
	return true;
}
