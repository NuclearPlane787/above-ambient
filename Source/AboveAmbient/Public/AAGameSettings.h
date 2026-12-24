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
	 * Which material of Data/materials.json each kind of cell is in the sim. The ground uses concrete
	 * until real ground materials exist. Foundations, roofs and walls use the insulation placeholder:
	 * with concrete foundations a stove's heat goes into the slab and the hut gains only 4 K in ten
	 * sim minutes (measured, see docs/reports/003b-gray-box.md).
	 */
	UPROPERTY(Config)
	FString GroundSimMaterial = TEXT("concrete");

	UPROPERTY(Config)
	FString FoundationSimMaterial = TEXT("insulation");

	UPROPERTY(Config)
	FString RoofSimMaterial = TEXT("insulation");

	UPROPERTY(Config)
	FString WallSimMaterial = TEXT("insulation");

	UPROPERTY(Config)
	FString MachineSimMaterial = TEXT("machine_body");

	/** Waste heat of the stove and of the bloomery, watts. */
	UPROPERTY(Config)
	float StoveWatts = 10000.0f;

	UPROPERTY(Config)
	float BloomeryWatts = 60000.0f;

	/**
	 * Machine limits in degrees Celsius: above Warn a machine's heat falls off, at Trip it stops,
	 * below Reset it starts again. Set high so a stove behaves like a stove.
	 */
	UPROPERTY(Config)
	float MachineWarnCelsius = 400.0f;

	UPROPERTY(Config)
	float MachineTripCelsius = 600.0f;

	UPROPERTY(Config)
	float MachineResetCelsius = 300.0f;

	/**
	 * Stand-in for air moving through an open door or doorway until the sim has rooms and openings
	 * (spec 003a): each sim step the air in an open doorway and the air within 3 m on either side move
	 * this fraction of the way to their common temperature. 0 turns it off.
	 */
	UPROPERTY(Config)
	float OpeningMixPerStep = 0.5f;

	/**
	 * STAND-IN, off by default. The sim on main couples only the outer faces of its box to the
	 * ambient temperature, so the air around a base does not follow the clock. With this on, the heat
	 * bridge sets every air cell that has open sky above it to the ambient temperature, as wind
	 * would, every OutdoorAirEverySteps sim steps. Air under a roof is left to the sim.
	 */
	UPROPERTY(Config)
	bool bOutdoorAirFollowsAmbient = false;

	UPROPERTY(Config)
	int32 OutdoorAirEverySteps = 5;

	// ---- Thermal visor ----

	/** Temperatures at the two ends of the visor's colour scale, degrees Celsius. */
	UPROPERTY(Config)
	float VisorMinCelsius = -30.0f;

	UPROPERTY(Config)
	float VisorMaxCelsius = 60.0f;
};
