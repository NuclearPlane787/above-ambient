#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "AAGameSettings.generated.h"

/**
 * Tunable numbers of the gray-box game, read from Config/DefaultGame.ini
 * ([/Script/AboveAmbient.AAGameSettings]). Every default here is a PLACEHOLDER: real values come
 * later from Shane.
 */
UCLASS(Config = Game, DefaultConfig)
class ABOVEAMBIENT_API UAAGameSettings : public UObject
{
	GENERATED_BODY()

public:
	static const UAAGameSettings& Get() { return *GetDefault<UAAGameSettings>(); }

	// ---- Drawing ----

	/**
	 * The most frames a second the game draws; 0 is no limit. Without a limit this scene gives groups of
	 * 20 to 35 ms frames among the short ones, because the processor runs ahead and then waits for the
	 * graphics card. A player's own value goes into the Game.ini of his own Saved/Config/Windows folder,
	 * under this same section and name. UAAGameUserSettings applies it; the switch -AAFrameLimit=N beats it.
	 */
	UPROPERTY(Config)
	float FrameRateLimit = 120.0f;

	// ---- Player (placeholders) ----

	/** Walking speed, cm/s. */
	UPROPERTY(Config)
	float WalkSpeed = 450.0f;

	/** Speed while Shift is held, cm/s. */
	UPROPERTY(Config)
	float SprintSpeed = 800.0f;

	/** Upward speed at the start of a jump, cm/s. */
	UPROPERTY(Config)
	float JumpSpeed = 450.0f;

	/** Degrees of turn per unit of mouse movement. */
	UPROPERTY(Config)
	float LookSensitivity = 0.6f;

	/** How far the player can reach to build, remove and open doors, cm. */
	UPROPERTY(Config)
	float ReachDistance = 1200.0f;

	// ---- Day and night (placeholders) ----

	/** Real minutes one full game day takes. */
	UPROPERTY(Config)
	float DayLengthMinutes = 40.0f;

	/** Game time at the start, in hours (16.5 = 16:30). */
	UPROPERTY(Config)
	float StartHour = 16.5f;

	/** Sunrise and sunset, in hours of game time. */
	UPROPERTY(Config)
	float SunriseHour = 7.5f;

	UPROPERTY(Config)
	float SunsetHour = 17.5f;

	/** Height of the sun at midday, degrees above the horizon. */
	UPROPERTY(Config)
	float SunNoonElevation = 28.0f;

	// ---- Ambient temperature (placeholder curve) ----

	/** Warmest point of the day, degrees Celsius, and the hour it is reached. */
	UPROPERTY(Config)
	float AmbientHighCelsius = -4.0f;

	UPROPERTY(Config)
	float AmbientHighHour = 14.0f;

	/** Coldest point of the day, degrees Celsius, and the hour it is reached. */
	UPROPERTY(Config)
	float AmbientLowCelsius = -20.0f;

	UPROPERTY(Config)
	float AmbientLowHour = 5.0f;

	// ---- Heat bridge (placeholders) ----

	/** Sim steps per second of sim time. docs/sim-model.md: a fixed 10 Hz tick. */
	UPROPERTY(Config)
	float SimHz = 10.0f;

	/** The most milliseconds of a frame the sim may take. If it needs more, the sim runs slow. */
	UPROPERTY(Config)
	float SimBudgetMsPerFrame = 4.0f;

	/**
	 * Which wall of Data/walls.json each kind of panel is in the sim. Walls, roofs, doors, flaps and lids are of
	 * timber; brick walls are of brick.
	 */
	UPROPERTY(Config)
	FString TimberWallType = TEXT("timber_plank");

	UPROPERTY(Config)
	FString BrickWallType = TEXT("brick");

	/** The deep ground under foundations, degrees Celsius. It is the same all day. */
	UPROPERTY(Config)
	float DeepGroundCelsius = -12.0f;

	// ---- Thermal visor ----

	/**
	 * Temperatures at the two ends of the visor's colour scale, degrees Celsius. The upper one lies above what a shut hut with two
	 * bloomeries reaches (95) and above the limits at which machines slow down and stop (70 and 90).
	 */
	UPROPERTY(Config)
	float VisorMinCelsius = -30.0f;

	UPROPERTY(Config)
	float VisorMaxCelsius = 120.0f;
};
