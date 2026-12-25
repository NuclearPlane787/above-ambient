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
#include "Components/PostProcessComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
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

	// Frames drive it, through the steps of the sim: one second of them is 0.01 h, give or take the step
	// (0.001 h) that is just about due; as it is drawn, exactly.
	Clock->SetHours(12.0);
	World.Tick(60);
	TestEqual(TEXT("Sixty frames of 1/60 s move the clock by 0.01 h"), Clock->GetHours(), 12.01, 0.001 + 1.0e-6);
	TestEqual(TEXT("Sixty frames of 1/60 s move the drawn clock by 0.01 h"), Clock->GetDrawnHours(), 12.01, 1.0e-6);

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
	TestEqual(TEXT("At midnight the sky lights what the moon does not"), Environment->GetSkyLight()->Intensity, static_cast<float>(AAAEnvironment::NightSky));
	const float NightRoom = Environment->GetExposure()->Settings.LumenSkylightLeaking * Environment->GetSkyLight()->Intensity;
	TestTrue(TEXT("A shut room without a lamp is not black at night"), Environment->GetExposure()->Settings.bOverride_LumenSkylightLeaking && NightRoom > 0.0f);
	LightsAt(16.5, Sun, Moon);
	TestEqual(TEXT("By day it is as bright as it looks"), Environment->GetSkyLight()->Intensity, 1.0f);
	TestTrue(TEXT("nor by day, when a far smaller share does"), Environment->GetExposure()->Settings.LumenSkylightLeaking > 0.0f && Environment->GetExposure()->Settings.LumenSkylightLeaking < 0.2f * NightRoom);
	LightsAt(0.0, Sun, Moon);

	// Between day and night it is never darker than at night. In the shadow of the mountains only the sky's
	// share of the sunlight is left, about a tenth.
	const float Night = Moon;
	float Darkest = 1.0e6f;
	double DarkestHour = 0.0;
	for (int32 Minute = 0; Minute < 24 * 60; Minute += 2)
	{
		const double Hour = Minute / 60.0;
		const float Light = 0.1f * static_cast<float>(AAAEnvironment::SunStrengthAt(Hour)) * NoonSun + static_cast<float>(AAAEnvironment::MoonStrengthAt(Hour)) * Night;
		if (Light < Darkest)
		{
			Darkest = Light;
			DarkestHour = Hour;
		}
	}
	TestTrue(FString::Printf(TEXT("No moment is darker than midnight (%.3f lux at %.2f h, %.3f at midnight)"), Darkest, DarkestHour, Night), Darkest >= Night * 0.95f);

	// A wall that neither sun nor moon reaches has the light of the sky alone: what it scatters of both, and more than
	// that where the game adds to it. Of the low sun's light it scatters half as much as of the high moon's (pictures
	// of the hut's side, 5 minutes apart). It was black for 20 minutes after sunset and before sunrise.
	auto InTheShade = [&](double Hour)
	{
		return static_cast<float>(AAAEnvironment::SkyStrengthAt(Hour)) * (Night * static_cast<float>(AAAEnvironment::MoonStrengthAt(Hour)) + 0.5f * NoonSun * static_cast<float>(AAAEnvironment::SunStrengthAt(Hour)));
	};
	Darkest = 1.0e6f;
	for (int32 Minute = 0; Minute < 24 * 60; ++Minute)
	{
		const float Light = InTheShade(Minute / 60.0);
		if (Light < Darkest)
		{
			Darkest = Light;
			DarkestHour = Minute / 60.0;
		}
	}
	TestTrue(FString::Printf(TEXT("Nor is a wall in the shade (%.3f lux at %.2f h, %.3f at midnight)"), Darkest, DarkestHour, InTheShade(0.0)), Darkest >= InTheShade(0.0) * 0.95f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAValleyShadeTest, "AboveAmbient.Valley.NoBouncedSunInTheShadeOfARidge", AATests::Flags)
bool FAAValleyShadeTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	FString Error;
	const APlayerController* Player = World.LogInPlayer(Error);
	const AAAEnvironment* Environment = World->SpawnActor<AAAEnvironment>();
	if (!TestNotNull(TEXT("Clock"), Clock) || !TestNotNull(TEXT("Environment"), Environment) || !TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	Clock->SetHours(16.6);
	Clock->SetGameSpeed(0.0);
	auto Bounce = [Environment]() { return Environment->GetSun()->IndirectLightingIntensity; };
	World.Tick(120);
	TestEqual(TEXT("In the open the sun's light bounces"), Bounce(), 1.0f);

	// A ridge before the low sun, and nothing before the high one.
	AStaticMeshActor* Ridge = World->SpawnActor<AStaticMeshActor>(-Environment->GetSun()->GetForwardVector() * 40000.0, FRotator::ZeroRotator);
	Ridge->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Ridge->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Ridge->SetActorScale3D(FVector(100.0, 100.0, 160.0));
	World.Tick(120);
	TestEqual(TEXT("In the shade of a ridge it doesn't"), Bounce(), 0.0f);
	TestTrue(TEXT("The sun itself shines on"), Environment->GetSun()->Intensity > 1.0f);
	Clock->SetHours(12.0);
	World.Tick(20);
	TestTrue(TEXT("It comes slowly"), Bounce() < 0.7f);
	World.Tick(100);
	TestEqual(TEXT("At noon it bounces again"), Bounce(), 1.0f);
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
	FRotator StartRotation = FRotator::ZeroRotator;
	TArray<FBox> Standing;  // what rises above the snow, in grid metres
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
			StartRotation = Actor->GetActorRotation();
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
			if (Component && Mesh)
			{
				const FBox Bounds = Mesh->GetBounds().TransformBy(Shape->GetActorTransform()).GetBox();
				if (Bounds.Max.Z > 2.0)
				{
					Standing.Add(FBox(AABuild::WorldToGrid(Bounds.Min), AABuild::WorldToGrid(Bounds.Max)));
				}
			}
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
	TestTrue(TEXT("The hut is inside the build area"), Area.Contains(FAAGridBox(HutOrigin, HutOrigin + FIntVector(4, 4, 5))));
	TestTrue(TEXT("The player start is inside the build area"), Area.ContainsCell(AABuild::WorldToCell(StartLocation)));
	TestTrue(TEXT("The player start is near the hut"), FVector::Dist2D(StartLocation, FVector::ZeroVector) < 3000.0);

	// From where the player starts, the whole station, its door, and a level place of 8 x 12 m beside it are in
	// the picture (90 degrees wide), and nothing stands on that place or on the way to the door.
	const FVector Start = AABuild::WorldToGrid(StartLocation);
	const FVector Hut(HutOrigin);
	const FBox Station(Hut, Hut + FVector(4.0, 4.0, 4.0));
	const FBox Beside(Hut + FVector(0.0, 6.0, 0.0), Hut + FVector(12.0, 14.0, 5.0));
	auto DegreesAside = [&Start, &StartRotation](double X, double Y) { return FMath::Abs(FRotator::NormalizeAxis(FVector(X - Start.X, Y - Start.Y, 0.0).Rotation().Yaw - StartRotation.Yaw)); };
	double Widest = 0.0;
	for (const FBox& Place : { Station, Beside })
	{
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			Widest = FMath::Max(Widest, DegreesAside((Corner & 1) ? Place.Max.X : Place.Min.X, (Corner & 2) ? Place.Max.Y : Place.Min.Y));
		}
	}
	TestTrue(FString::Printf(TEXT("the station and the place beside it lie within 45 degrees of the first look (%.0f)"), Widest), Widest < 45.0);
	const FVector Doorway = Hut + FVector(0.0, AABuild::DoorOffset + 0.5, 0.0);
	TestTrue(TEXT("the player starts on the door's side of the hut"), Start.X < Hut.X - 3.0);
	TestTrue(TEXT("and sees the door at no more than 45 degrees aslant"), FMath::Abs(Start.Y - Doorway.Y) < Hut.X - Start.X);
	FBox Way(ForceInit);
	Way += Start;
	Way += Doorway;
	Way.Min.Z = 0.0;
	for (const FBox& Clear : { Station.ExpandBy(FVector(2.0, 2.0, 0.0)), Beside.ExpandBy(FVector(1.0, 1.0, 0.0)), Way.ExpandBy(FVector(1.0, 1.0, 1.0)) })
	{
		const FBox* InTheWay = Standing.FindByPredicate([&Clear](const FBox& Box) { return Box.Intersect(Clear); });
		TestNull(TEXT("nothing stands there"), InTheWay);
	}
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
	TestEqual(TEXT("Pieces placed by the field station"), Station->GetPlacedCount(), 8);
	TestEqual(TEXT("Pieces in the manager"), Build->GetPieces().Num(), 8);
	TestEqual(TEXT("Foundations"), Build->CountPieces(EAAPieceType::Foundation), 1);
	TestEqual(TEXT("Roofs"), Build->CountPieces(EAAPieceType::Roof), 1);
	TestEqual(TEXT("Plain walls"), Build->CountPieces(EAAPieceType::Wall), 3);
	TestEqual(TEXT("Walls with a door"), Build->CountPieces(EAAPieceType::DoorWall), 1);
	TestEqual(TEXT("No stove"), Build->CountPieces(EAAPieceType::Stove), 0);
	const int32 StoreId = Build->GetStationStore();
	const int32 BoardId = Build->GetStationBoard();
	const FAAPiece* StorePiece = Build->FindPiece(StoreId);
	const FAAPiece* BoardPiece = Build->FindPiece(BoardId);
	if (!TestTrue(TEXT("It tells its store and its board"), StorePiece && StorePiece->Type == EAAPieceType::Store && BoardPiece && BoardPiece->Type == EAAPieceType::Board))
	{
		return false;
	}

	// No furnace finds a shelter here: nothing of 2 x 2 m or more fits in, whichever way it is turned.
	const FAAGridBox Room(FIntVector(-4, -4, 0), FIntVector(0, 0, 4));
	int32 Tried = 0;
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		const FIntVector Size = AABuild::MachineCells(Type);
		for (int32 Case = 0; FMath::Min(Size.X, Size.Y) >= 2 && Case < 6 * 6 * 4; ++Case)
		{
			const FAAPiece Piece(Type, FIntVector(-5 + Case % 6, -5 + (Case / 6) % 6, 0), static_cast<uint8>(Case / 36));
			if (Room.Contains(AABuild::GetCells(Piece)))
			{
				++Tried;
				TestFalse(FString::Printf(TEXT("%s at (%d, %d) turned %d"), AABuild::TypeId(Type), Piece.Origin.X, Piece.Origin.Y, Piece.Rotation), Build->CanPlace(Piece));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("enough places tried (%d)"), Tried), Tried > 100);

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
	TestTrue(TEXT("The pieces are drawn as instances"), Instances >= 8);

	// Stand inside: the player rests on the foundation, 5 cm above the ground.
	const FVector InDoorway(-350.0, -250.0, 150.0);  // the cell inside the door, which is at x = -4 m, y = -3 to -2 m
	FString Error;
	AAAPlayerController* Controller = Cast<AAAPlayerController>(World.LogInPlayer(Error, InDoorway));
	AAAPlayerCharacter* Player = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr;
	if (!TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	Player->SetActorLocation(InDoorway);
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

	// From here E reaches the board and the store. A look at a thing goes to the middle of its picture.
	auto LookAt = [&](const FVector& GridMetres)
	{
		FVector Eye;
		FVector Direction;
		Player->GetAim(Eye, Direction);
		Controller->SetControlRotation((AABuild::GridToWorld(GridMetres) - Eye).Rotation());
	};
	const FVector BoardMiddle = AABuild::FromUnturned(*BoardPiece, FVector(0.5, 0.26, 1.35));
	const FVector StoreMiddle = AABuild::GetFootprintMiddle(*StorePiece) + FVector(0.0, 0.0, 1.0);
	LookAt(BoardMiddle);
	TestTrue(TEXT("E on the board"), Controller->Interact() && Controller->GetWindows().IsOpen(TEXT("Board")));
	Controller->GetWindows().Close();
	LookAt(StoreMiddle);
	TestTrue(TEXT("E on the store"), Controller->Interact() && Controller->GetWindows().IsOpen(TEXT("Machine")));
	Controller->GetWindows().Close();

	// One can walk all the way round the store.
	const FVector2D Corners[] = { FVector2D(-3.5, -3.5), FVector2D(-0.5, -3.5), FVector2D(-0.5, -0.5), FVector2D(-2.5, -0.5), FVector2D(-0.5, -0.5), FVector2D(-0.5, -3.5), FVector2D(-3.5, -3.5), FVector2D(-3.5, -2.5) };
	for (const FVector2D& Corner : Corners)
	{
		int32 Frames = 0;
		for (; Frames < 240 && FVector2D::Distance(FVector2D(Player->GetActorLocation()) / 100.0, Corner) > 0.15; ++Frames)
		{
			LookAt(FVector(Corner.X, Corner.Y, 1.6));
			WalkForward(1);
		}
		TestTrue(FString::Printf(TEXT("walked to (%.1f, %.1f) in %d frames"), Corner.X, Corner.Y, Frames), Frames < 240);
	}
	Controller->SetControlRotation(FRotator(0.0, 180.0, 0.0));

	// Open it and walk out.
	const FAAPiece* Door = Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall; });
	if (TestNotNull(TEXT("Door piece"), Door))
	{
		Player->SetActorLocation(FVector(-350.0, -250.0, Player->GetActorLocation().Z));
		TestTrue(TEXT("E opens the door"), Controller->Interact() && Door->bDoorOpen);
		World.Tick(2);
		WalkForward(180);
		const double OutsideX = Player->GetActorLocation().X;
		TestTrue(FString::Printf(TEXT("Through the open door and outside (x = %.0f cm)"), OutsideX), OutsideX < -600.0);
		TestTrue(FString::Printf(TEXT("Stepped down onto the ground (z = %.1f)"), Player->GetActorLocation().Z),
			FMath::Abs(Player->GetActorLocation().Z - 90.0) < 4.0);
	}

	// A plain wall stops the player too: walk east from outside into the west wall beside the door.
	Player->SetActorLocation(FVector(-700.0, -100.0, 150.0));
	Controller->SetControlRotation(FRotator::ZeroRotator);
	World.Tick(60);
	WalkForward(180);
	TestTrue(FString::Printf(TEXT("The wall blocks the way in (x = %.0f cm)"), Player->GetActorLocation().X), Player->GetActorLocation().X < -400.0);

	// And in again through the open door: two steps before the store the board is to the left, in plain view.
	Player->SetActorLocation(FVector(-700.0, -250.0, 150.0));
	World.Tick(60);
	WalkForward(180);
	TestTrue(FString::Printf(TEXT("In through the door as far as the store (x = %.0f cm)"), Player->GetActorLocation().X), Player->GetActorLocation().X > -375.0 && Player->GetActorLocation().X < -300.0);
	FVector Eye;
	FVector Direction;
	Player->GetAim(Eye, Direction);
	TestEqual(TEXT("Nothing hides the board"), Build->PickPiece(Eye, AABuild::GridToWorld(BoardMiddle) - Eye, 600.0), BoardId);
	// From before the hut, wherever he stands: E, and straight on into the doorway. The leaf is not in his way.
	for (const FVector2D& From : { FVector2D(-6.0, -4.5), FVector2D(-5.0, -4.0), FVector2D(-4.8, -2.5), FVector2D(-5.0, -1.0), FVector2D(-6.0, -0.5) })
	{
		Build->SetDoorOpen(Door->Id, false);
		Player->SetActorLocation(FVector(From.X * 100.0, From.Y * 100.0, 92.0));
		World.Tick(30);
		LookAt(FVector(-4.0, -2.5, 1.2));
		TestTrue(TEXT("E opens the door from outside"), Controller->Interact() && Door->bDoorOpen);
		int32 Frames = 0;
		for (; Frames < 120 && Player->GetActorLocation().X < -405.0; ++Frames)
		{
			LookAt(FVector(-3.9, -2.5, 1.6));
			WalkForward(1);
		}
		TestTrue(FString::Printf(TEXT("from (%.1f, %.1f) into the doorway in %d frames"), From.X, From.Y, Frames), Frames < 120);
	}
	Player->SetActorLocation(FVector(-340.0, -250.0, 95.0));
	World.Tick(30);
	Player->GetAim(Eye, Direction);
	TestTrue(TEXT("It is seen from the front"), ((AABuild::WorldToGrid(Eye) - BoardMiddle) | (AABuild::FromUnturned(*BoardPiece, FVector(0.5, 1.0, 0.0)) - AABuild::FromUnturned(*BoardPiece, FVector(0.5, 0.0, 0.0)))) > 1.0);

	// A second station (there is one in a map): the first keeps the name.
	TestEqual(TEXT("Another station"), Build->PlaceFieldStation(FIntVector(12, 12, 0)), 8);
	TestTrue(TEXT("The first one stays the station"), Build->GetStationStore() == StoreId && Build->GetStationBoard() == BoardId);
	Build->RemovePiece(StoreId);
	TestEqual(TEXT("Without its store there is none"), Build->GetStationStore(), 0);
	Build->RemoveAllPieces();
	TestEqual(TEXT("Nor a board"), Build->GetStationBoard(), 0);
	return true;
}

#endif
