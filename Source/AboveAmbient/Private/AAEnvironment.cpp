#include "AAEnvironment.h"

#include "AAGameSettings.h"
#include "AATimeOfDaySubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

AAAEnvironment::AAAEnvironment()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->bAtmosphereSunLight = true;
	Sun->AtmosphereSunLightIndex = 0;
	Sun->Intensity = SunLux;
	Sun->LightColor = FColor(255, 244, 230);

	// The moon stays in one place: high in the north-east. It only fades in and out.
	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetupAttachment(RootComponent);
	Moon->SetMobility(EComponentMobility::Movable);
	Moon->bAtmosphereSunLight = true;
	Moon->AtmosphereSunLightIndex = 1;
	Moon->Intensity = 0.0f;
	Moon->LightColor = FColor(170, 195, 255);
	Moon->SetRelativeRotation(FRotator(-50.0, -130.0, 0.0));

	SkyAtmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphere"));
	SkyAtmosphere->SetupAttachment(RootComponent);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->Intensity = 1.0f;

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);
	Fog->FogDensity = 0.012f;
	Fog->FogHeightFalloff = 0.08f;
	Fog->StartDistance = 1500.0f;
	// Black here lets the sky atmosphere colour the fog, so it darkens with the sky at night.
	Fog->FogInscatteringLuminance = FLinearColor::Black;

	// Exposure limits for the whole map: the eye adapts between dusk and day, but a night stays dark.
	Exposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Exposure"));
	Exposure->SetupAttachment(RootComponent);
	Exposure->bUnbound = true;
	Exposure->Settings.bOverride_AutoExposureMinBrightness = true;
	Exposure->Settings.AutoExposureMinBrightness = 0.0f;
	Exposure->Settings.bOverride_AutoExposureMaxBrightness = true;
	Exposure->Settings.AutoExposureMaxBrightness = 5.0f;
	Exposure->Settings.bOverride_AutoExposureSpeedUp = true;
	Exposure->Settings.AutoExposureSpeedUp = 20.0f;
	Exposure->Settings.bOverride_AutoExposureSpeedDown = true;
	Exposure->Settings.AutoExposureSpeedDown = 20.0f;
	Exposure->Settings.bOverride_LumenSkylightLeaking = true;  // see RoomLightAt
	Exposure->Settings.bOverride_LumenFullSkylightLeakingDistance = true;
	Exposure->Settings.LumenFullSkylightLeakingDistance = 300.0f;
}

double AAAEnvironment::SunStrengthAt(double Hours)
{
	// Fades over the last few degrees above the horizon; gone 1 degree below it.
	return FMath::SmoothStep(-1.0, 6.0, UAATimeOfDaySubsystem::SunElevationAt(Hours));
}

double AAAEnvironment::MoonStrengthAt(double Hours)
{
	// Full when the sun has gone, and up before that: the valley floor lies in the mountains' shadow then
	// and has only the sky's light, which goes with the sun. With a moon that came later the picture was
	// black for a quarter of a minute at every nightfall.
	return 1.0 - FMath::SmoothStep(-1.0, 2.0, UAATimeOfDaySubsystem::SunElevationAt(Hours));
}

double AAAEnvironment::SkyStrengthAt(double Hours)
{
	// Up as the sun's share goes, from 2 degrees above the horizon to half a degree below it. When it came later, after
	// the evening glow, a hut's side in the shade was black for 20 minutes after sunset and before sunrise.
	return FMath::Lerp(1.0, NightSky, FMath::SmoothStep(-2.0, 0.5, -UAATimeOfDaySubsystem::SunElevationAt(Hours)));
}

double AAAEnvironment::RoomLightAt(double Hours)
{
	return FMath::Lerp(RoomLightByNight, RoomLightByDay, SunStrengthAt(Hours));
}

void AAAEnvironment::ApplyHour(double Hours)
{
	AppliedHours = Hours;

	const FVector ToSun = UAATimeOfDaySubsystem::SunDirectionAt(Hours);
	const float SunStrength = static_cast<float>(SunStrengthAt(Hours));
	Sun->SetWorldRotation((-ToSun).Rotation());
	Sun->SetIntensity(SunLux * SunStrength);
	// A light with no strength casts no shadows worth paying for.
	Sun->SetCastShadows(SunStrength > 0.001f);

	const float MoonStrength = static_cast<float>(MoonStrengthAt(Hours));
	Moon->SetIntensity(MoonLux * MoonStrength);
	Moon->SetCastShadows(MoonStrength > 0.001f);
	SkyLight->SetIntensity(static_cast<float>(SkyStrengthAt(Hours)));
	Exposure->Settings.LumenSkylightLeaking = static_cast<float>(RoomLightAt(Hours));
}

void AAAEnvironment::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyHour(UAAGameSettings::Get().StartHour);
}

void AAAEnvironment::BeginPlay()
{
	Super::BeginPlay();
	const UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr;
	ApplyHour(Clock ? Clock->GetDrawnHours() : UAAGameSettings::Get().StartHour);
}

void AAAEnvironment::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr;
	if (Clock && Clock->GetDrawnHours() != AppliedHours)
	{
		ApplyHour(Clock->GetDrawnHours());
	}
	StepBounce(DeltaSeconds);
}

void AAAEnvironment::StepBounce(double DeltaSeconds)
{
	const bool bFirst = SecondsToNextLook == 0.0;
	SecondsToNextLook -= DeltaSeconds;
	if (SecondsToNextLook <= 0.0)
	{
		SecondsToNextLook = 0.5;
		bInTheSun = IsPlayerInTheSun();
	}
	const float Goal = bInTheSun ? 1.0f : 0.0f;
	Sun->SetIndirectLightingIntensity(bFirst ? Goal : FMath::FInterpConstantTo(Sun->IndirectLightingIntensity, Goal, static_cast<float>(DeltaSeconds), 1.0f));
}

bool AAAEnvironment::IsPlayerInTheSun() const
{
	const UWorld* World = GetWorld();
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	if (Player == nullptr)
	{
		return true;
	}
	FVector Eye;
	FRotator Looking;
	Player->GetPlayerViewPoint(Eye, Looking);
	// Only what is far away: what counts is the shade of a mountain, and not of the roof one stands under.
	constexpr double NearCm = 8000.0;
	constexpr double FarCm = 200000.0;
	const FVector ToSun = -Sun->GetForwardVector();
	return !World->LineTraceTestByChannel(Eye + ToSun * NearCm, Eye + ToSun * FarCm, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(AASunShade), /*bTraceComplex*/ false));
}
