#pragma once

#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAGameSettings.h"
#include "AAGoods.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"

namespace AAToolTest
{
	inline FString ToText(const FAAPiece& Piece)
	{
		return FString::Printf(TEXT("%s at %d %d %d turned %d"), AABuild::TypeId(Piece.Type), Piece.Origin.X, Piece.Origin.Y, Piece.Origin.Z, Piece.Rotation);
	}

	/**
	 * A player on a flat floor, with a store beside the building site. Everything he does goes through the
	 * keys, the mouse button and the direction of his view, and takes the time a hand needs.
	 */
	struct FToolRig
	{
		AATests::FTestWorld World;
		UAABuildSubsystem* Build = nullptr;
		UAAHeatBridgeSubsystem* Heat = nullptr;
		UAAEconomySubsystem* Economy = nullptr;
		AAAPlayerController* Controller = nullptr;
		AAAPlayerCharacter* Player = nullptr;
		UAABuildToolComponent* Tool = nullptr;
		int32 StoreId = 0;
		double Seconds = 0.0;
		int32 Clicks = 0;

		explicit FToolRig(const FAAGoods& Goods)
		{
			Build = World->GetSubsystem<UAABuildSubsystem>();
			Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
			Economy = World->GetSubsystem<UAAEconomySubsystem>();
			FString Error;
			Controller = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(0.0, -300.0, 200.0)));
			Player = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr;
			Tool = Controller ? Controller->GetBuildTool() : nullptr;
			if (IsReady())
			{
				StoreId = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(12, 4, 0)));
				Heat->PutGoods(StoreId, Goods);
				World.Tick(90);  // land
			}
		}

		bool IsReady() const { return Build && Heat && Economy && Player && Tool; }

		void Wait(double For)
		{
			World.Tick(FMath::Max(1, FMath::RoundToInt32(For * 60.0)));
			Seconds += For;
		}

		void Press(const FKey& Key) { Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f)); }
		void Release(const FKey& Key) { Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.0f)); }
		/** Finding and pressing a key. */
		void Tap(const FKey& Key)
		{
			Wait(0.4);
			Press(Key);
			Wait(0.05);
			Release(Key);
			Wait(0.05);
		}
		void Click()
		{
			++Clicks;
			Press(EKeys::LeftMouseButton);
			Wait(0.1);
			Release(EKeys::LeftMouseButton);
			Wait(0.05);
		}

		/** Goes to another place; walking there is not simulated, but its time counts. */
		void WalkTo(double X, double Y)
		{
			const FVector To = AABuild::GridToWorld(FVector(X, Y, 0.0)) + FVector(0.0, 0.0, 100.0);
			Seconds += FVector::Dist2D(To, Player->GetActorLocation()) / UAAGameSettings::Get().WalkSpeed;
			Player->SetActorLocation(To);
			Wait(0.4);
		}

		/** Turns the view to a point in grid metres: half a turn a second, and a moment to aim. */
		void LookAt(double X, double Y, double Z)
		{
			for (int32 Frame = 0; Frame < 120; ++Frame)
			{
				FVector Eye;
				FVector Direction;
				Player->GetAim(Eye, Direction);
				const FRotator Wanted = (AABuild::GridToWorld(FVector(X, Y, Z)) - Eye).Rotation();
				// Straight across the screen, 3 degrees a frame.
				const FRotator Left = (Wanted - Controller->GetControlRotation()).GetNormalized();
				const double Angle = FMath::Sqrt(FMath::Square(Left.Yaw) + FMath::Square(Left.Pitch));
				Controller->SetControlRotation(Controller->GetControlRotation() + Left * FMath::Min(1.0, 3.0 / FMath::Max(Angle, 1.0e-6)));
				Wait(1.0 / 60.0);
				if (Angle < 0.05)
				{
					break;
				}
			}
			Wait(0.25);
		}

		/** Presses the button at one point and lets it go at another. */
		void Sweep(const FVector& From, const FVector& To)
		{
			LookAt(From.X, From.Y, From.Z);
			++Clicks;
			Press(EKeys::LeftMouseButton);
			Wait(0.1);
			LookAt(To.X, To.Y, To.Z);
			Release(EKeys::LeftMouseButton);
			Wait(0.05);
		}

		FString Stock() const
		{
			FAAGoods Goods;
			Heat->GetStoreGoods(StoreId, Goods);
			return Goods.ToText().ToString();
		}
	};
}

#endif
