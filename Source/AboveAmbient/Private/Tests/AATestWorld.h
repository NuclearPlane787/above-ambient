#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AAGameMode.h"
#include "AAGameSettings.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"

namespace AATests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter;

	/**
	 * A small game world made in memory for one test: the project's game mode, physics, world
	 * subsystems, and a flat floor whose top is at z = 0. Nothing is loaded from or saved to disk.
	 * Tick() advances it by fixed steps; every loop that uses it has a count cap.
	 */
	class FTestWorld
	{
	public:
		explicit FTestWorld(bool bWithFloor = true)
		{
			// A game instance of its own: the game mode is created through it.
			GameInstance = NewObject<UGameInstance>(GEngine);
			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone(TEXT("AATestWorld"));
			World = GameInstance->GetWorld();

			World->GetWorldSettings()->DefaultGameMode = AAAGameMode::StaticClass();
			FURL URL;
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();

			if (bWithFloor)
			{
				// The engine's 1 m cube, scaled to a 60 x 60 x 1 m slab under z = 0.
				AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, -50.0), FRotator::ZeroRotator);
				UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
				Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
				Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
				Floor->SetActorScale3D(FVector(60.0, 60.0, 1.0));
			}
		}

		~FTestWorld()
		{
			if (World)
			{
				World->EndPlay(EEndPlayReason::Quit);
				GameInstance->Shutdown();
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
				GameInstance->RemoveFromRoot();
				GameInstance = nullptr;
				World = nullptr;
			}
		}

		FTestWorld(const FTestWorld&) = delete;
		FTestWorld& operator=(const FTestWorld&) = delete;

		UWorld* Get() const { return World; }

		/**
		 * Logs a local player in through the game mode, as the real game does. The game mode spawns
		 * the player controller and the pawn, at StartLocation. Returns the controller, or null with
		 * OutError set.
		 */
		APlayerController* LogInPlayer(FString& OutError, const FVector& StartLocation = FVector(0.0, 0.0, 200.0))
		{
			// The game mode spawns the pawn at a player start.
			World->SpawnActor<APlayerStart>(StartLocation, FRotator::ZeroRotator);
			// Not UGameInstance::CreateLocalPlayer: it insists on a game viewport, and a headless test has none.
			ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine, GEngine->LocalPlayerClass);
			if (GameInstance->AddLocalPlayer(LocalPlayer, FGenericPlatformMisc::GetPlatformUserForUserIndex(0)) == INDEX_NONE
				|| !LocalPlayer->SpawnPlayActor(TEXT(""), OutError, World))
			{
				return nullptr;
			}
			return GameInstance->GetFirstLocalPlayerController(World);
		}
		UWorld* operator->() const { return World; }

		/** Advances the world by Steps frames of StepSeconds each. */
		void Tick(int32 Steps, float StepSeconds = 1.0f / 60.0f)
		{
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				World->Tick(LEVELTICK_All, StepSeconds);
				++GFrameCounter;
			}
		}

	private:
		UWorld* World = nullptr;
		UGameInstance* GameInstance = nullptr;
	};

	/**
	 * Gives the sim another time budget per frame for the length of a test: 0 for a PC that manages one
	 * step a frame, a second for one that is never too slow.
	 */
	class FSimBudget
	{
	public:
		explicit FSimBudget(float Milliseconds) : Was(UAAGameSettings::Get().SimBudgetMsPerFrame)
		{
			GetMutableDefault<UAAGameSettings>()->SimBudgetMsPerFrame = Milliseconds;
		}
		~FSimBudget() { GetMutableDefault<UAAGameSettings>()->SimBudgetMsPerFrame = Was; }
		FSimBudget(const FSimBudget&) = delete;
		FSimBudget& operator=(const FSimBudget&) = delete;

	private:
		float Was;
	};
}

#endif
