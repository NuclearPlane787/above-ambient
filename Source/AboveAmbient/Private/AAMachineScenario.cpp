#include "AAMachineScenario.h"

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAMachineModels.h"
#include "AAMachineRenderer.h"
#include "AboveAmbient.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	/** The ids of the machines in rows, which are no placed pieces: far above those of pieces. */
	constexpr int32 FirstMachineScenarioPiece = 1000000;

	/** The numbers of a machine in a state that a picture asks for: a word, or its heat number. False for an unknown word. */
	bool MachineStateNumbers(const FString& State, FAAMachineNumbers& Out)
	{
		Out = FAAMachineNumbers();
		if (State.IsNumeric())
		{
			Out.Heat = FMath::Clamp(FCString::Atod(*State), 0.0, 1.0);
		}
		else if (State == TEXT("run"))
		{
			Out.Heat = 1.0;
			Out.Run = 1.0;
		}
		else if (State == TEXT("half"))
		{
			Out.Frost = 0.5;
		}
		else if (State == TEXT("frozen"))
		{
			Out.Frost = 1.0;
		}
		else if (State != TEXT("rest"))
		{
			return false;
		}
		return true;
	}

	/** Cells, collision boxes and ports as lines. */
	void DrawMachineOutlines(UWorld* World, const FAAMachineModel& Model, const FIntVector& Origin, uint8 Turns)
	{
#if ENABLE_DRAW_DEBUG
		auto Box = [World](const FVector& Min, const FVector& Max, const FColor& Color, float Thick)
		{
			DrawDebugBox(World, (Min + Max) * 50.0, (Max - Min) * 50.0, Color, /*bPersistentLines*/ true, -1.0f, 0, Thick);
		};
		Box(FVector(Origin), FVector(Origin + AAMachine::TurnedCells(Model.Cells, Turns)), FColor::White, 1.0f);
		TArray<FBox> Boxes;
		AAMachine::GetBoxes(Model, Origin, Turns, Boxes);
		for (const FBox& One : Boxes)
		{
			Box(One.Min, One.Max, FColor::Red, 1.5f);
		}
		TArray<FAAMachinePort> Ports;
		AAMachine::GetPorts(Model, Origin, Turns, Ports);
		for (const FAAMachinePort& Port : Ports)
		{
			const FVector At = Port.At * AAMachine::CellCm;
			const FVector Outside = At + FVector(Port.Facing) * 70.0;
			const bool bIn = Port.Way == EAAMachinePortWay::In;
			const FColor Color = bIn ? FColor::Green : Port.Way == EAAMachinePortWay::Out ? FColor::Blue : FColor::Yellow;
			DrawDebugDirectionalArrow(World, bIn ? Outside : At, bIn ? At : Outside, 30.0f, Color, true, -1.0f, 0, 2.5f);
		}
#endif
	}

	/** Reads a list with commas; empty if the switch is not there. */
	TArray<FString> ReadList(const TCHAR* Switch)
	{
		FString Text;
		TArray<FString> List;
		if (FParse::Value(FCommandLine::Get(), Switch, Text, /*bShouldStopOnSeparator*/ false))
		{
			Text.ParseIntoArray(List, TEXT(","));
		}
		return List;
	}

	/** Rows of all models, one state for each row. */
	void PlaceMachineRows(UWorld* World, const TArray<FString>& States)
	{
		if (States.Num() == 0)
		{
			return;
		}
		if (!AAAMachineRenderer::IsAvailable())
		{
			UE_LOG(LogAboveAmbient, Error, TEXT("AAMachineScenario: %s"), *FAAMachineModels::Get().GetMissingText().ToString());
			return;
		}
		AAAMachineRenderer* Renderer = World->SpawnActor<AAAMachineRenderer>();
		int32 Piece = FirstMachineScenarioPiece;
		const TArray<FString> Turns = ReadList(TEXT("AAMachineTurn="));
		int32 Outlines = 0;
		FParse::Value(FCommandLine::Get(), TEXT("AAMachineBoxes="), Outlines);
		for (int32 Row = 0; Row < FMath::Min(States.Num(), 8); ++Row)
		{
			FAAMachineNumbers Numbers;
			if (!MachineStateNumbers(States[Row], Numbers))
			{
				UE_LOG(LogAboveAmbient, Error, TEXT("AAMachineScenario: there is no state \"%s\""), *States[Row]);
				continue;
			}
			const uint8 Turn = Turns.Num() > 0 ? static_cast<uint8>(FCString::Atoi(*Turns[FMath::Min(Row, Turns.Num() - 1)]) & 3) : 2;
			for (int32 Column = 0; Column < FAAMachineModels::Names().Num(); ++Column)
			{
				const FName Name = FAAMachineModels::Names()[Column];
				const FIntVector Origin(-20 + Column * 5, -16 - Row * 8, 0);
				Numbers.Phase = AAFrost::StartRunSeconds(++Piece);
				if (Renderer->AddMachine(Piece, Name, Origin, Turn))
				{
					Renderer->SetNumbers(Piece, Numbers);
					Renderer->SetLevel(Piece, 1.0);
					if (Outlines != 0)
					{
						DrawMachineOutlines(World, *FAAMachineModels::Get().Find(Name), Origin, Turn);
					}
				}
			}
		}
	}

	/** Many machines at work close together, as placed pieces: the sim runs them from the full stores among them. */
	void PlaceMachinesAtWork(UWorld* World, int32 Count)
	{
		UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
		UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
		if (Count <= 0 || Build == nullptr || Heat == nullptr)
		{
			return;
		}
		constexpr EAAPieceType Types[] = { EAAPieceType::Stove, EAAPieceType::Bloomery, EAAPieceType::Crusher, EAAPieceType::Kiln,
			EAAPieceType::Press, EAAPieceType::Assembler, EAAPieceType::Store };
		FAAGoods Plenty;
		for (const FName Item : AAGoods::AllItems())
		{
			Plenty.Add(Item, 5000.0);
		}

		int32 Placed = 0;
		FIntVector At(-18, -14, 0);
		Build->BeginVisualsBatch();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// Turned in all four ways, 1 m apart.
			const EAAPieceType Type = Types[Index % UE_ARRAY_COUNT(Types)];
			const uint8 Turn = static_cast<uint8>((Index / 3) & 3);
			const FIntVector Cells = AAMachine::TurnedCells(AABuild::MachineCells(Type), Turn);
			if (At.X + Cells.X > 18)
			{
				At = FIntVector(-18, At.Y - 4, 0);
			}
			const int32 Id = Build->PlacePiece(FAAPiece(Type, FIntVector(At.X, At.Y - Cells.Y, 0), Turn));
			At.X += Cells.X + 1;
			Placed += Id != 0 ? 1 : 0;
			if (Type == EAAPieceType::Store)
			{
				Heat->PutGoods(Id, Plenty);
			}
			else
			{
				if (Type == EAAPieceType::Kiln)
				{
					Heat->SetRecipes(Id, { TEXT("bricks") });  // a new one waits to be told
				}
				Heat->SetMachineOn(Id, true);
			}
		}
		Build->EndVisualsBatch();
		UE_LOG(LogAboveAmbient, Display, TEXT("AAMachineScenario: placed %d of %d machines"), Placed, Count);
	}
}

bool FAAMachineScenario::IsRequested()
{
	return FCString::Stristr(FCommandLine::Get(), TEXT("AAMachineRow=")) != nullptr || FCString::Stristr(FCommandLine::Get(), TEXT("AAMachines=")) != nullptr;
}

void FAAMachineScenario::Apply(UWorld* World)
{
	if (World == nullptr || !IsRequested())
	{
		return;
	}

	int32 Count = 0;
	FParse::Value(FCommandLine::Get(), TEXT("AAMachines="), Count);
	PlaceMachinesAtWork(World, FMath::Clamp(Count, 0, 100));
	PlaceMachineRows(World, ReadList(TEXT("AAMachineRow=")));

	// A picture from above: the player hangs in the air where -AAView has put him.
	const APlayerController* Controller = World->GetFirstPlayerController();
	const ACharacter* Player = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	if (Player && Player->GetActorLocation().Z > 150.0)
	{
		Player->GetCharacterMovement()->DisableMovement();
	}
}
