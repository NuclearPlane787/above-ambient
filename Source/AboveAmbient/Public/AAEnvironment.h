#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AAEnvironment.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;

/**
 * The sky of a map in one actor: sun, moon, sky atmosphere, sky light, fog and exposure limits.
 * Each frame it reads the game clock (UAATimeOfDaySubsystem) and moves and dims the sun and moon.
 * This is rendering only; nothing of the sim runs here. All light levels are placeholders.
 *
 * In the editor (no clock) it shows the light of the configured start hour.
 */
UCLASS()
class ABOVEAMBIENT_API AAAEnvironment : public AActor
{
	GENERATED_BODY()

public:
	AAAEnvironment();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Sets every light for this hour of the day. */
	void ApplyHour(double Hours);

	UDirectionalLightComponent* GetSun() const { return Sun; }
	UDirectionalLightComponent* GetMoon() const { return Moon; }

	/** Sun and moon strength at an hour, 0 to 1. */
	static double SunStrengthAt(double Hours);
	static double MoonStrengthAt(double Hours);

private:
	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UDirectionalLightComponent> Moon;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<USkyAtmosphereComponent> SkyAtmosphere;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UExponentialHeightFogComponent> Fog;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UPostProcessComponent> Exposure;

	/** Sun illuminance at full strength, lux, and the moon's. Placeholders. */
	UPROPERTY(EditAnywhere, Category = "Above Ambient")
	float SunLux = 8.0f;

	UPROPERTY(EditAnywhere, Category = "Above Ambient")
	float MoonLux = 0.12f;

	double AppliedHours = -1.0;
};
