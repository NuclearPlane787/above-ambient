#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AATimeOfDaySubsystem.generated.h"

/**
 * The game clock, and what follows from it: where the sun is and how cold the air is.
 *
 * The clock has no beat of its own: the heat bridge moves it on with every step the sim takes. So the
 * two stay together at any game speed, and slow down together on a PC that can't keep up. Only where
 * there is no sim (the bridge isn't ready) does the clock run by itself.
 *
 * A full day takes UAAGameSettings::DayLengthMinutes real minutes; the game starts at StartHour.
 * The ambient temperature is a PLACEHOLDER curve: two half cosines through the day's low and high.
 * Game speed multiplies the clock and (in the heat bridge) the sim alike.
 */
UCLASS()
class ABOVEAMBIENT_API UAATimeOfDaySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Game time of day in hours, 0 to 24. */
	double GetHours() const { return Hours; }
	void SetHours(double InHours);
	/** Whole days passed since the start. */
	int32 GetDay() const { return Day; }

	/** Moves the clock on by this many real seconds at the current game speed. Tick calls it while no sim drives the clock. */
	void AdvanceRealSeconds(double RealSeconds);
	/** Moves the clock on by this many seconds of game-world time (the sim's seconds). The bridge calls it for every step. */
	void AdvanceGameSeconds(double GameSeconds);

	/** Whether the heat bridge moves the clock on. The bridge sets it once its sim is ready. */
	void SetDrivenBySim(bool bDriven);
	bool IsDrivenBySim() const { return bDrivenBySim; }

	/**
	 * The hours as they are drawn. The sim steps ten times a second, pictures come more often: this adds
	 * the part of a step that has passed since the last one, so that the sun moves smoothly.
	 */
	double GetDrawnHours() const;
	/** The bridge tells after each frame how much sim time has passed since its last step. */
	void SetSecondsSinceStep(double SimSeconds) { SecondsSinceStep = SimSeconds; }

	/** 1 is normal. The clock and the sim both run this many times faster. 0 to 1000. */
	double GetGameSpeed() const { return GameSpeed; }
	void SetGameSpeed(double InSpeed);

	/**
	 * How many seconds the clock moves per second of sim time. One sim second is one real second at
	 * game speed 1, and a day takes DayLengthMinutes of those: 36 clock seconds per sim second with
	 * the default 40 minutes.
	 */
	static double ClockSecondsPerSimSecond();

	/** Ambient air temperature now, and at any hour, in degrees Celsius and in kelvin. */
	double GetAmbientCelsius() const { return AmbientCelsiusAt(Hours); }
	double GetAmbientKelvin() const { return AmbientCelsiusAt(Hours) + 273.15; }
	static double AmbientCelsiusAt(double InHours);

	/** Height of the sun above the horizon in degrees (negative at night), at any hour. */
	static double SunElevationAt(double InHours);
	/** Unit vector from the ground towards the sun, at any hour. +X is east, -Y is south. */
	static FVector SunDirectionAt(double InHours);
	bool IsNight() const { return SunElevationAt(Hours) < 0.0; }

private:
	double Hours = 16.5;
	int32 Day = 0;
	double GameSpeed = 1.0;
	bool bDrivenBySim = false;
	double SecondsSinceStep = 0.0;
};
