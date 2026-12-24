#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "AAGoods.h"
#include "Subsystems/WorldSubsystem.h"
#include "AANightSubsystem.generated.h"

/** One machine's night: a value for each slot of the strip. */
struct FAANightStrip
{
	int32 PieceId = 0;
	FText Name;                  // "Press", or "Press 2" if there are several
	TArray<float> Speed;         // 0 to 1 in each slot; -1 where it had nothing to do
	// Its lowest point, if it fell below the speed the test asks for.
	bool bWasSlow = false;
	double SlowFromHours = 0.0;  // clock time at which it first fell below
	double LowestHours = 0.0;
	double LowestSpeed = 1.0;
	bool bCold = false;          // the cold did it (else the heat)
	double LowestCelsius = 0.0;  // what it felt then
};

/** One night, from 17:30 to 07:30. */
struct FAANightResult
{
	int32 Day = 0;               // the day it began on, 1 for the first
	bool bOver = false;
	bool bPassed = false;
	double IronShare = 0.0;      // of the night in which iron was made
	int32 Frames = 0;
	double SlowestSpeed = 1.0;
	TArray<FAANightStrip> Strips;
	/** What went wrong, the first thing first; one line saying that all was well for a night that passed. */
	TArray<FText> Lines;
};

/** An order of the survey. */
struct FAAOrder
{
	FName Id;
	FText Text;                  // "The survey asks for ten frames."
	FAAGoods Want;
	FAAGoods Have;               // counted towards it so far
	double DueHours = -1.0;      // hours from now, or -1 if it has no end
};

/**
 * The night's test, the orders and the morning sledge (spec 004, B6). It samples the machines after
 * every sim step, so its result depends on the sim alone and not on the frame rate.
 */
UCLASS()
class ABOVEAMBIENT_API UAANightSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/** The night under way, or null in the daytime. */
	const FAANightResult* GetTonight() const { return nullptr; }
	/** Nights that are over, oldest first. */
	const TArray<FAANightResult>& GetNights() const { return Nights; }
	/** The order that stands, or null if there is none. */
	const FAAOrder* GetOrder() const { return nullptr; }
	/** What the survey has said, oldest first. */
	const TArray<FText>& GetMessages() const { return Messages; }

private:
	TArray<FAANightResult> Nights;
	TArray<FText> Messages;
};
