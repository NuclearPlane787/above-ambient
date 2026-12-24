#include "AAHarnessScenario.h"

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEvenings.h"
#include "AAGameWindows.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudWindow.h"
#include "AAMachineScenario.h"
#include "AAPieceYard.h"
#include "AANightScenes.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AAShowMenu.h"
#include "AAShowView.h"
#include "AAThermalVisorComponent.h"
#include "AboveAmbient.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	const TCHAR* ScenarioSwitches[] = {
		TEXT("AAShowNight="), TEXT("AAEveningUntil="),
		TEXT("AAView="), TEXT("AABuildSlot="), TEXT("AADoorOpen="), TEXT("AAStove="),
		TEXT("AAExtraPieces="), TEXT("AASimAdvance="), TEXT("AAHud="), TEXT("AAVisor="), TEXT("AANumbers="),
		TEXT("AAWindow="), TEXT("AACursor="), TEXT("AAMachineRow="), TEXT("AAMachines="),
		TEXT("AAShowView="), TEXT("AAYard="), TEXT("AAPlace="), TEXT("AAWorkshop="), TEXT("AAShowStore="), TEXT("AAShowHand="), TEXT("AAShowSweep="),
	};

	bool ReadInt(const TCHAR* Switch, int32& OutValue)
	{
		return FParse::Value(FCommandLine::Get(), Switch, OutValue);
	}

	/** What the sim says at this moment, unrounded, to hold beside the numbers in a picture. */
	void LogNumbers(const UAAHeatBridgeSubsystem& Heat, const UAABuildSubsystem& Build, const FVector& EyesCm)
	{
		FAARoomView Room;
		Heat.GetRoomView(EyesCm, Room);
		UE_LOG(LogAboveAmbient, Display, TEXT("AANumbers: here %.2f C, %.1f m3 of air, machines %+.2f, walls %+.2f, floor %+.2f, openings %+.2f kW, %d of %d open; outdoors %.2f C"),
			Room.Celsius, Room.AirCubicMetres, Room.FromMachines, Room.ThroughWalls, Room.ThroughFloor, Room.ThroughOpenings, Room.OpeningsOpen, Room.Openings, Heat.GetAmbientCelsius());
		for (const FAAPiece& Piece : Build.GetPieces())
		{
			FAAMachineView View;
			if (Heat.GetMachineView(Piece.Id, View))
			{
				UE_LOG(LogAboveAmbient, Display, TEXT("AANumbers: %s %d: work %d, speed %.3f, batch %.3f, feels %.2f C, body %.2f C, hearth %.1f C, fire %.2f, flue %.2f, room %+.2f kW, %lld batches"),
					AABuild::TypeName(Piece.Type), Piece.Id, static_cast<int32>(View.Work), View.Speed, View.Progress, View.FeltCelsius, View.BodyCelsius, View.HearthCelsius,
					View.FireKilowatts, View.FlueKilowatts, View.RoomKilowatts, View.BatchesDone);
			}
		}
	}

	/** Places up to Count more pieces in a fixed pattern: small roofed rooms in rows, east of the hut. */
	int32 PlaceExtraPieces(UAABuildSubsystem* Build, int32 Count)
	{
		int32 Placed = 0;
		auto Place = [Build, &Placed, Count](EAAPieceType Type, const FIntVector& At, uint8 Rotation = 0)
		{
			if (Placed < Count && Build->PlacePiece(FAAPiece(Type, At, Rotation)) != 0)
			{
				++Placed;
			}
		};
		// Each room: a foundation, three walls (open towards the hut), a roof, and a stove in every
		// second one. Rooms stand 8 m apart, starting 12 m east of the origin.
		for (int32 Index = 0; Index < 64 && Placed < Count; ++Index)
		{
			const FIntVector O(12 + (Index % 5) * 8, -20 + (Index / 5) * 8, 0);
			Place(EAAPieceType::Foundation, O);
			Place(EAAPieceType::Wall, O + FIntVector(4, 0, 0), 0);
			Place(EAAPieceType::Wall, O, 3);
			Place(EAAPieceType::Wall, O + FIntVector(0, 4, 0), 1);
			Place(EAAPieceType::Roof, O + FIntVector(0, 0, 4));
			if ((Index & 1) == 0)
			{
				Place(EAAPieceType::Stove, O + FIntVector(1, 1, 0));
			}
		}
		return Placed;
	}
}

bool FAAHarnessScenario::IsRequested()
{
	for (const TCHAR* Switch : ScenarioSwitches)
	{
		if (FCString::Stristr(FCommandLine::Get(), Switch) != nullptr)
		{
			return true;
		}
	}
	return false;
}

void FAAHarnessScenario::Apply(UWorld* World)
{
	if (World == nullptr || !IsRequested())
	{
		return;
	}
	AAAPlayerController* Controller = Cast<AAAPlayerController>(World->GetFirstPlayerController());
	AAAPlayerCharacter* Player = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();

	int32 Value = 0;

	AANightScenes::Apply(World);
	FAAEvening::ApplySwitch(World);

	if (Build && ReadInt(TEXT("AAStove="), Value) && Value == 0)
	{
		TArray<int32> Stoves;
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			if (Piece.Type == EAAPieceType::Stove)
			{
				Stoves.Add(Piece.Id);
			}
		}
		for (const int32 Id : Stoves)
		{
			Build->RemovePiece(Id);
		}
	}

	if (Build && ReadInt(TEXT("AAExtraPieces="), Value) && Value > 0)
	{
		const int32 Placed = PlaceExtraPieces(Build, FMath::Min(Value, 300));
		UE_LOG(LogAboveAmbient, Display, TEXT("AAScenario: placed %d extra pieces, %d pieces in all"), Placed, Build->GetPieces().Num());
	}

	FAAPieceYard::Apply(World);

	if (Build && ReadInt(TEXT("AADoorOpen="), Value))
	{
		TArray<int32> Doors;
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			if (AABuild::HasOpening(Piece.Type))
			{
				Doors.Add(Piece.Id);
			}
		}
		for (const int32 Id : Doors)
		{
			Build->SetDoorOpen(Id, Value != 0);
		}
	}

	FString View;
	if (Player && Controller && FParse::Value(FCommandLine::Get(), TEXT("AAView="), View, false))
	{
		TArray<FString> Parts;
		View.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() == 5)
		{
			const FVector Feet(FCString::Atod(*Parts[0]) * 100.0, FCString::Atod(*Parts[1]) * 100.0, FCString::Atod(*Parts[2]) * 100.0);
			Player->SetActorLocation(Feet + FVector(0.0, 0.0, 92.0), false, nullptr, ETeleportType::TeleportPhysics);
			Controller->SetControlRotation(FRotator(FCString::Atod(*Parts[3]), FCString::Atod(*Parts[4]), 0.0));
		}
		else
		{
			UE_LOG(LogAboveAmbient, Warning, TEXT("AAScenario: -AAView needs five numbers: x,y,z,pitch,yaw"));
		}
	}

	FAAMachineScenario::Apply(World);

	if (Controller && ReadInt(TEXT("AABuildSlot="), Value))
	{
		Controller->GetBuildTool()->SelectSlot(Value);
	}

	AAShowMenu::Apply(Controller);


	double Seconds = 0.0;
	if (Heat && Heat->IsReady() && FParse::Value(FCommandLine::Get(), TEXT("AASimAdvance="), Seconds) && Seconds > 0.0)
	{
		const double Before = Heat->GetStats().MeanStepMs;
		const int32 Steps = Heat->AdvanceSim(Seconds, /*bAdvanceClock*/ false, 100000, 120.0);
		UE_LOG(LogAboveAmbient, Display, TEXT("AAScenario: ran the sim %d steps ahead (%.0f s asked), mean %.3f ms per step"),
			Steps, Seconds, Heat->GetStats().MeanStepMs > 0.0 ? Heat->GetStats().MeanStepMs : Before);
	}
	if (Heat && Build && Player && ReadInt(TEXT("AANumbers="), Value) && Value != 0)
	{
		LogNumbers(*Heat, *Build, Player->GetPawnViewLocation());
	}

	FString Window;
	if (Controller && FParse::Value(FCommandLine::Get(), TEXT("AAWindow="), Window))
	{
		if (Window == TEXT("Build"))
		{
			Controller->ToggleBuildMenu();
		}
		else if (Window == TEXT("Board"))
		{
			Controller->GetWindows().Open(AAGameWindows::MakeBoardWindow(*Controller));
		}
		else if (Window != TEXT("Machine") || !Controller->Interact())
		{
			UE_LOG(LogAboveAmbient, Warning, TEXT("AAScenario: -AAWindow=%s opened nothing"), *Window);
		}
	}
	AAShowView::ApplySwitch(Controller);
	FString CursorText;
	if (Controller && FParse::Value(FCommandLine::Get(), TEXT("AACursor="), CursorText, false))
	{
		FString X;
		FString Y;
		if (CursorText.Split(TEXT(","), &X, &Y))
		{
			Controller->GetWindows().SetCursor(FVector2D(FCString::Atod(*X), FCString::Atod(*Y)));
		}
	}

	if (Controller && ReadInt(TEXT("AAVisor="), Value))
	{
		Controller->GetVisor()->SetVisorEnabled(Value != 0);
		// The texture is brought up to date at once, so a capture a few frames later shows the sim as it is.
		Controller->GetVisor()->UpdateTextureNow();
	}

	if (Controller && ReadInt(TEXT("AAHud="), Value) && Value == 0)
	{
		if (AHUD* Hud = Controller->GetHUD())
		{
			Hud->bShowHUD = false;
		}
	}
}
