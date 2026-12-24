#pragma once

#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AATimeOfDaySubsystem.h"

namespace AATests
{
	/** A world whose sim stands still unless a test moves it, for tests of the heat bridge. */
	struct FBridgeRig
	{
		FTestWorld World{ false };
		UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
		UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
		UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();

		explicit FBridgeRig(double Hours = 17.0)
		{
			Build->SetVisualsEnabled(false);
			Heat->SetPaused(true);
			SetHours(Hours);
		}

		/** Sets the clock. The outdoors reaches the sim with a step: what is built after this starts as cold as the hour says. */
		void SetHours(double Hours)
		{
			Clock->SetHours(Hours);
			Heat->AdvanceSim(0.1, false);
		}

		int32 Place(EAAPieceType Type, int32 X, int32 Y, uint8 Rotation = 0, int32 Z = 0) { return Build->PlacePiece(FAAPiece(Type, FIntVector(X, Y, Z), Rotation)); }

		/** The first piece of this kind, 0 if there is none. */
		int32 Find(EAAPieceType Type) const
		{
			const FAAPiece* Found = Build->GetPieces().FindByPredicate([Type](const FAAPiece& Piece) { return Piece.Type == Type; });
			return Found ? Found->Id : 0;
		}

		FAAMachineView See(int32 PieceId) const
		{
			FAAMachineView View;
			Heat->GetMachineView(PieceId, View);
			return View;
		}

		/** The room round the middle of a grid cell. */
		FAARoomView Room(const FIntVector& Cell) const
		{
			FAARoomView View;
			Heat->GetRoomView(AABuild::GridToWorld(FVector(Cell) + FVector(0.5)), View, /*bWithWayOut*/ true);
			return View;
		}
	};
}

#endif
