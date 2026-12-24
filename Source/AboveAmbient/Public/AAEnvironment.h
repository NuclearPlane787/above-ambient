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
	/** How much more light the sky gives than its colour would: 1 by day, NightSky at night. */
	static double SkyStrengthAt(double Hours);
	/**
	 * The share of the sky's light that comes through walls: about as much light at any hour. There are no
	 * windows, so a shut room without a lantern or a fire was black, and one could not find its door again. Now
	 * one just sees what stands there. Beside any lamp it doesn't show.
	 */
	static double RoomLightAt(double Hours);
	USkyLightComponent* GetSkyLight() const { return SkyLight; }
	const UPostProcessComponent* GetExposure() const { return Exposure; }
	static constexpr double NightSky = 4.0;  // PLACEHOLDER: with 1, a hut's side in the moon's shadow is black, and its door can't be found
	static constexpr double RoomLightByDay = 0.03;   // PLACEHOLDER
	static constexpr double RoomLightByNight = 0.3;  // PLACEHOLDER

private:
	/**
	 * Whether the sun reaches the place where the player is, looked up twice a second and followed within a
	 * second. The light that bounces is worked out from what stands near alone. It misses the ridges, so in
	 * their shade the sides of a hut that one can't see shone on the snow in the colour of the low sun.
	 */
	void StepBounce(double DeltaSeconds);
	bool IsPlayerInTheSun() const;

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
	double SecondsToNextLook = 0.0;
	bool bInTheSun = true;
};
