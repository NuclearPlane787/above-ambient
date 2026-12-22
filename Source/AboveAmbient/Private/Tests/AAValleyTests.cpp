#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAEnvironment.h"
#include "AAFieldStation.h"
#include "AAGameSettings.h"
#include "AAPieceRenderer.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AATimeOfDaySubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GameMapsSettings.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAATimeOfDayClockTest, "AboveAmbient.TimeOfDay.Clock", AATests::Flags)
bool FAATimeOfDayClockTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (!TestNotNull(TEXT("Clock subsystem"), Clock))
	{
		return false;
	}
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	TestEqual(TEXT("The game starts at 16:30"), Clock->GetHours(), 16.5, 1.0e-9);
	TestEqual(TEXT("A day takes 40 real minutes by default"), static_cast<double>(Settings.DayLengthMinutes), 40.0, 1.0e-6);

	// One real minute is a fortieth of a day: 0.6 game hours.
	Clock->AdvanceRealSeconds(60.0);
	TestEqual(TEXT("One real minute moves the clock by 0.6 h"), Clock->GetHours(), 17.1, 1.0e-9);

	// A full day (40 real minutes) comes back to the same hour, one day later.
	Clock->AdvanceRealSeconds(40.0 * 60.0);
	TestEqual(TEXT("A full day returns to the same hour"), Clock->GetHours(), 17.1, 1.0e-9);
	TestEqual(TEXT("A full day counts one day"), Clock->GetDay(), 1);

	// Game speed 10 runs the clock ten times as fast.
	Clock->SetHours(8.0);
	Clock->SetGameSpeed(10.0);
	Clock->AdvanceRealSeconds(60.0);
	TestEqual(TEXT("At speed 10 one real minute is 6 h"), Clock->GetHours(), 14.0, 1.0e-9);
	Clock->SetGameSpeed(1.0);

	// The world's own tick drives it: one second of frames is 0.01 h.
	Clock->SetHours(12.0);
	World.Tick(60);
	TestEqual(TEXT("Sixty frames of 1/60 s move the clock by 0.01 h"), Clock->GetHours(), 12.01, 1.0e-6);

	Clock->SetHours(25.5);
	TestEqual(TEXT("Hours wrap at 24"), Clock->GetHours(), 1.5, 1.0e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAATimeOfDayAmbientAndSunTest, "AboveAmbient.TimeOfDay.AmbientAndSun", AATests::Flags)
bool FAATimeOfDayAmbientAndSunTest::RunTest(const FString& Parameters)
{
	// Ambient: high -4 C at 14:00, low -20 C at 05:00, and never outside that range.
	TestEqual(TEXT("Ambient at 14:00"), UAATimeOfDaySubsystem::AmbientCelsiusAt(14.0), -4.0, 1.0e-6);
	TestEqual(TEXT("Ambient at 05:00"), UAATimeOfDaySubsystem::AmbientCelsiusAt(5.0), -20.0, 1.0e-6);
	TestEqual(TEXT("Ambient at 29:00 is the same as at 05:00"), UAATimeOfDaySubsystem::AmbientCelsiusAt(29.0), -20.0, 1.0e-6);
	double Lowest = 1000.0;
	double Highest = -1000.0;
	bool bRisesInTheMorning = true;
	bool bFallsInTheEvening = true;
	for (int32 Step = 0; Step < 24 * 60; ++Step)  // every minute of a day
	{
		const double Hour = Step / 60.0;
		const double Now = UAATimeOfDaySubsystem::AmbientCelsiusAt(Hour);
		const double Next = UAATimeOfDaySubsystem::AmbientCelsiusAt(Hour + 1.0 / 60.0);
		Lowest = FMath::Min(Lowest, Now);
		Highest = FMath::Max(Highest, Now);
		if (Hour >= 5.0 && Hour < 13.98)
		{
			bRisesInTheMorning &= Next >= Now;
		}
		if (Hour >= 14.0 || Hour < 4.98)
		{
			bFallsInTheEvening &= Next <= Now;
		}
	}
	TestEqual(TEXT("Lowest ambient of the day"), Lowest, -20.0, 1.0e-3);
	TestEqual(TEXT("Highest ambient of the day"), Highest, -4.0, 1.0e-3);
	TestTrue(TEXT("Ambient rises from 05:00 to 14:00"), bRisesInTheMorning);
	TestTrue(TEXT("Ambient falls from 14:00 to 05:00"), bFallsInTheEvening);
	AddInfo(FString::Printf(TEXT("Ambient at 16:30 (start) %.2f C, at midnight %.2f C"),
		UAATimeOfDaySubsystem::AmbientCelsiusAt(16.5), UAATimeOfDaySubsystem::AmbientCelsiusAt(0.0)));

	// Sun: up at the start (16:30), on the horizon at sunset (17:30), down at night, highest at 12:30.
	TestTrue(TEXT("The sun is up at 16:30"), UAATimeOfDaySubsystem::SunElevationAt(16.5) > 2.0);
	TestEqual(TEXT("The sun is on the horizon at 17:30"), UAATimeOfDaySubsystem::SunElevationAt(17.5), 0.0, 1.0e-4);
	TestEqual(TEXT("The sun is on the horizon at 07:30"), UAATimeOfDaySubsystem::SunElevationAt(7.5), 0.0, 1.0e-4);
	TestTrue(TEXT("The sun is down at 18:30"), UAATimeOfDaySubsystem::SunElevationAt(18.5) < -2.0);
	TestTrue(TEXT("The sun is down at midnight"), UAATimeOfDaySubsystem::SunElevationAt(0.0) < -20.0);
	TestEqual(TEXT("The sun is highest at 12:30"), UAATimeOfDaySubsystem::SunElevationAt(12.5), 28.0, 1.0e-4);

	const FVector Noon = UAATimeOfDaySubsystem::SunDirectionAt(12.5);
	TestTrue(TEXT("At midday the sun is in the south and up"), Noon.Y < -0.8 && Noon.Z > 0.4 && FMath::Abs(Noon.X) < 1.0e-4);
	TestTrue(TEXT("In the morning the sun is in the east"), UAATimeOfDaySubsystem::SunDirectionAt(8.5).X > 0.5);
	TestTrue(TEXT("In the afternoon the sun is in the west"), UAATimeOfDaySubsystem::SunDirectionAt(16.5).X < -0.5);
	for (int32 Hour = 0; Hour < 24; ++Hour)
	{
		TestEqual(TEXT("The sun direction has length 1"), UAATimeOfDaySubsystem::SunDirectionAt(Hour).Size(), 1.0, 1.0e-9);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAValleyDayAndNightLightsTest, "AboveAmbient.Valley.DayAndNightLights", AATests::Flags)
bool FAAValleyDayAndNightLightsTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	AAAEnvironment* Environment = World->SpawnActor<AAAEnvironment>();
	if (!TestNotNull(TEXT("Clock"), Clock) || !TestNotNull(TEXT("Environment"), Environment))
	{
		return false;
	}

	auto LightsAt = [&](double Hour, float& OutSun, float& OutMoon)
	{
		Clock->SetHours(Hour);
		Clock->SetGameSpeed(0.0);  // hold the clock still while the frame runs
		World.Tick(1);
		OutSun = Environment->GetSun()->Intensity;
		OutMoon = Environment->GetMoon()->Intensity;
	};

	float Sun = 0.0f;
	float Moon = 0.0f;
	LightsAt(12.5, Sun, Moon);
	const float NoonSun = Sun;
	TestTrue(TEXT("At midday the sun shines"), Sun > 1.0f);
	TestEqual(TEXT("At midday there is no moonlight"), Moon, 0.0f);
	TestTrue(TEXT("At midday the sun light points down"), Environment->GetSun()->GetForwardVector().Z < -0.4);

	LightsAt(16.5, Sun, Moon);
	TestTrue(TEXT("At 16:30 the sun still shines"), Sun > 1.0f);
	TestTrue(TEXT("At 16:30 the sun light comes from the west"), Environment->GetSun()->GetForwardVector().X > 0.5);

	LightsAt(17.4, Sun, Moon);
	TestTrue(TEXT("Just before sunset the sun is dimmer than at midday"), Sun > 0.0f && Sun < NoonSun * 0.5f);

	LightsAt(0.0, Sun, Moon);
	TestEqual(TEXT("At midnight the sun is off"), Sun, 0.0f);
	TestTrue(TEXT("At midnight the moon gives some light, so the night is playable"), Moon > 0.01f);
	TestTrue(TEXT("The moon is far dimmer than the sun"), Moon < NoonSun * 0.1f);
	TestTrue(TEXT("The moon light points down"), Environment->GetMoon()->GetForwardVector().Z < -0.4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAValleyMapContentsTest, "AboveAmbient.Valley.MapContents", AATests::Flags)
bool FAAValleyMapContentsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("The default game map"), UGameMapsSettings::GetGameDefaultMap(), FString(TEXT("/Game/Maps/Valley")));

	UWorld* Map = LoadObject<UWorld>(nullptr, TEXT("/Game/Maps/Valley.Valley"));
	if (!TestNotNull(TEXT("Content/Maps/Valley.umap loads"), Map) || !TestNotNull(TEXT("Its level"), Map->PersistentLevel.Get()))
	{
		return false;
	}

	int32 Environments = 0;
	int32 Stations = 0;
	int32 Starts = 0;
	int32 Shapes = 0;
	int32 ShapesWithoutProjectMaterial = 0;
	bool bHasWideFloor = false;
	FIntVector HutOrigin(MAX_int32);
	FVector StartLocation = FVector::ZeroVector;
	for (AActor* Actor : Map->PersistentLevel->Actors)
	{
		if (Actor == nullptr)
		{
			continue;
		}
		Environments += Actor->IsA<AAAEnvironment>() ? 1 : 0;
		if (const AAAFieldStation* Station = Cast<AAAFieldStation>(Actor))
		{
			++Stations;
			HutOrigin = Station->GetHutOrigin();
		}
		if (Actor->IsA<APlayerStart>())
		{
			++Starts;
			StartLocation = Actor->GetActorLocation();
		}
		if (const AStaticMeshActor* Shape = Cast<AStaticMeshActor>(Actor))
		{
			++Shapes;
			const UStaticMeshComponent* Component = Shape->GetStaticMeshComponent();
			const UMaterialInterface* Material = Component ? Component->GetMaterial(0) : nullptr;
			const UStaticMesh* Mesh = Component ? Component->GetStaticMesh().Get() : nullptr;
			// Clean room: only the engine's basic shapes with this project's own materials.
			if (Material == nullptr || !Material->GetPathName().StartsWith(TEXT("/Game/Materials/"))
				|| Mesh == nullptr || !Mesh->GetPathName().StartsWith(TEXT("/Engine/BasicShapes/")))
			{
				++ShapesWithoutProjectMaterial;
			}
			const FVector Scale = Shape->GetActorScale3D();
			bHasWideFloor |= Scale.X >= 512.0 && Scale.Y >= 512.0 && FMath::Abs(Shape->GetActorLocation().Z + Scale.Z * 50.0) < 1.0;
		}
	}
	AddInfo(FString::Printf(TEXT("Valley: %d shapes, %d environment, %d field station, %d player start"), Shapes, Environments, Stations, Starts));
	TestEqual(TEXT("One environment actor (sky, sun, moon, fog)"), Environments, 1);
	TestEqual(TEXT("One field station"), Stations, 1);
	TestEqual(TEXT("One player start"), Starts, 1);
	TestTrue(TEXT("Hundreds of simple shapes (ridges, rocks, trees, lake)"), Shapes > 300);
	TestEqual(TEXT("Shapes that are not an engine basic shape with a project material"), ShapesWithoutProjectMaterial, 0);
	TestTrue(TEXT("A floor at least 512 x 512 m with its top at z = 0"), bHasWideFloor);
	TestEqual(TEXT("The hut's corner"), HutOrigin, FIntVector(-4, -4, 0));

	// The hut and the player start are inside the box the heat sim covers.
	const FAAGridBox Area = UAABuildSubsystem::GetBuildArea();
	TestTrue(TEXT("The hut is inside the build area"), Area.Contains(FAAGridBox(HutOrigin, HutOrigin + FIntVector(8, 8, 5))));
	TestTrue(TEXT("The player start is inside the build area"), Area.ContainsCell(AABuild::WorldToCell(StartLocation)));
	TestTrue(TEXT("The player start is near the hut"), FVector::Dist2D(StartLocation, FVector::ZeroVector) < 3000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAValleyFieldStationHutTest, "AboveAmbient.Valley.FieldStationHut", AATests::Flags)
bool FAAValleyFieldStationHutTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}

	// The same actor and position as in the Valley map.
	AAAFieldStation* Station = World->SpawnActor<AAAFieldStation>(FVector(-400.0, -400.0, 0.0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Field station"), Station))
	{
		return false;
	}
	TestEqual(TEXT("Pieces placed by the field station"), Station->GetPlacedCount(), 17);
	TestEqual(TEXT("Pieces in the manager"), Build->GetPieces().Num(), 17);
	TestEqual(TEXT("Foundations"), Build->CountPieces(EAAPieceType::Foundation), 4);
	TestEqual(TEXT("Roofs"), Build->CountPieces(EAAPieceType::Roof), 4);
	TestEqual(TEXT("Plain walls"), Build->CountPieces(EAAPieceType::Wall), 7);
	TestEqual(TEXT("Walls with a door"), Build->CountPieces(EAAPieceType::DoorWall), 1);
	TestEqual(TEXT("Stoves"), Build->CountPieces(EAAPieceType::Stove), 1);

	// No piece is an actor: the whole hut is one renderer actor, and it does not tick.
	int32 Renderers = 0;
	int32 Instances = 0;
	for (TActorIterator<AAAPieceRenderer> It(World.Get()); It; ++It)
	{
		++Renderers;
		Instances += It->GetInstanceCount();
		TestFalse(TEXT("The renderer does not tick"), It->IsActorTickEnabled());
	}
	TestEqual(TEXT("One renderer actor draws every piece"), Renderers, 1);
	TestTrue(TEXT("The pieces are drawn as instances"), Instances >= 17);

	// Stand inside: the player rests on the foundation, 5 cm above the ground.
	FString Error;
	AAAPlayerController* Controller = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(-150.0, 150.0, 150.0)));
	AAAPlayerCharacter* Player = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr;
	if (!TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	Player->SetActorLocation(FVector(-150.0, 150.0, 150.0));  // inside, in line with the door (y = 1 to 2 m)
	Controller->SetControlRotation(FRotator(0.0, 180.0, 0.0));  // facing west, towards the door
	World.Tick(60);
	TestTrue(FString::Printf(TEXT("Standing on the foundation (z = %.1f)"), Player->GetActorLocation().Z),
		FMath::Abs(Player->GetActorLocation().Z - 95.0) < 4.0);

	auto WalkForward = [&](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Player->MoveInput(FVector2D(0.0, 1.0));
			World.Tick(1);
		}
	};

	// The closed door stops the player inside (the door is at x = -4 m).
	WalkForward(180);
	const double BlockedX = Player->GetActorLocation().X;
	TestTrue(FString::Printf(TEXT("The closed door blocks the way (x = %.0f cm)"), BlockedX), BlockedX > -400.0 && BlockedX < -300.0);

	// Open it and walk out.
	const FAAPiece* Door = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; });
	if (TestNotNull(TEXT("Door piece"), Door))
	{
		TestTrue(TEXT("The door opens"), Build->SetDoorOpen(Door->Id, true));
		World.Tick(2);
		WalkForward(180);
		const double OutsideX = Player->GetActorLocation().X;
		TestTrue(FString::Printf(TEXT("Through the open door and outside (x = %.0f cm)"), OutsideX), OutsideX < -600.0);
		TestTrue(FString::Printf(TEXT("Stepped down onto the ground (z = %.1f)"), Player->GetActorLocation().Z),
			FMath::Abs(Player->GetActorLocation().Z - 90.0) < 4.0);
	}

	// A plain wall stops the player too: walk east from outside into the west wall beside the door.
	Player->SetActorLocation(FVector(-700.0, -200.0, 150.0));
	Controller->SetControlRotation(FRotator::ZeroRotator);
	World.Tick(60);
	WalkForward(180);
	TestTrue(FString::Printf(TEXT("The wall blocks the way in (x = %.0f cm)"), Player->GetActorLocation().X), Player->GetActorLocation().X < -400.0);
	return true;
}

#endif
