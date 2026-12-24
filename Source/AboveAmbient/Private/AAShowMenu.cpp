#include "AAShowMenu.h"

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAGoods.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAPlayerController.h"
#include "AboveAmbient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

void AAShowMenu::Apply(AAAPlayerController* Player)
{
	UWorld* World = Player ? Player->GetWorld() : nullptr;
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (World == nullptr || Pawn == nullptr)
	{
		return;
	}
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAEconomySubsystem* Economy = World->GetSubsystem<UAAEconomySubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAABuildToolComponent* Tool = Player->GetBuildTool();

	FString Text;
	if (FParse::Value(FCommandLine::Get(), TEXT("AAShowStore="), Text) && Text != TEXT("none"))
	{
		// To his left, in his own direction, so that it is in the picture's corner at most.
		const FVector Left = FRotator(0.0, Player->GetControlRotation().Yaw - 90.0, 0.0).Vector();
		const FVector At = AABuild::WorldToGrid(Pawn->GetActorLocation()) + Left * 5.0;
		const int32 StoreId = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(FMath::RoundToInt32(At.X - 1.0), FMath::RoundToInt32(At.Y - 1.0), 0)));
		UE_CLOG(StoreId == 0, LogAboveAmbient, Warning, TEXT("AAShowMenu: no room for a store"));
		if (StoreId != 0 && Text == TEXT("poor"))
		{
			Heat->PutGoods(StoreId, FAAGoods({ { TEXT("timber"), 41.0 }, { TEXT("brick"), 6.0 }, { TEXT("iron_rod"), 3.0 } }));
		}
		else if (StoreId != 0)
		{
			Economy->GiveStartingGoods(StoreId);
		}
	}
	int32 Turns = 0;
	FParse::Value(FCommandLine::Get(), TEXT("AAShowTurns="), Turns);
	for (int32 Turn = 0; Turn < (Turns & 3); ++Turn)
	{
		Tool->Rotate();
	}
	if (FParse::Value(FCommandLine::Get(), TEXT("AAShowHand="), Text))
	{
		EAAPieceType Type = EAAPieceType::Count;
		if (Text == TEXT("Remove"))
		{
			Tool->SelectRemove();
		}
		else if (AABuild::TypeFromId(Text, Type))
		{
			Tool->SelectPiece(Type);
		}
		else
		{
			UE_LOG(LogAboveAmbient, Warning, TEXT("AAShowMenu: there is no piece %s"), *Text);
		}
	}
	FString Pitch;
	FString Yaw;
	if (FParse::Value(FCommandLine::Get(), TEXT("AAShowSweep="), Text, false) && Text.Split(TEXT(","), &Pitch, &Yaw))
	{
		// Through the same keys and view as a player's: down, and a little later the view turns.
		const FRotator To(FCString::Atod(*Pitch), FCString::Atod(*Yaw), 0.0);
		TWeakObjectPtr<AAAPlayerController> Weak = Player;
		FTimerHandle Down;
		FTimerHandle Turn;
		World->GetTimerManager().SetTimer(Down, [Weak]()
		{
			if (Weak.IsValid())
			{
				Weak->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Pressed, 1.0f));
			}
		}, 0.5f, false);
		World->GetTimerManager().SetTimer(Turn, [Weak, To]()
		{
			if (Weak.IsValid())
			{
				Weak->SetControlRotation(To);
			}
		}, 0.8f, false);
	}
}
