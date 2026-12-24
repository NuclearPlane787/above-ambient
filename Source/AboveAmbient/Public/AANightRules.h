#pragma once

#include "CoreMinimal.h"
#include "AAGameViews.h"

class FJsonObject;

/**
 * The night's test (spec 004, B6) as plain data: no Unreal objects, no world, no frames. It is fed with
 * what the workshop did in each step of the sim and says what became of the night. The same samples
 * always give the same result, at every game speed, and a night that is saved in the middle goes on as
 * if nothing had happened.
 *
 * Two ways to write a time: "hours since the start" count on from the midnight before day 1 (17:30 on
 * day 1 is 17.5, 07:30 the next morning 31.5); a "clock time" is what the clock shows, 0 to 24.
 */
namespace AANight
{
	/** The night by the clock. */
	constexpr double FromHour = 17.5;
	constexpr double ToHour = 7.5;
	constexpr double LengthHours = 14.0;

	/** What the test asks: iron for this share of the night, so many frames, and no machine with work to do below this speed. */
	constexpr double IronShare = 0.97;
	constexpr int32 LeastFrames = 3;
	constexpr double LeastSpeed = 0.8;

	/** The slots of a strip: three minutes of the clock each, five seconds at normal speed. */
	constexpr int32 Slots = 280;
	constexpr double SlotHours = LengthHours / Slots;

	/** The day of a time since the start: 1 for the first. */
	inline int32 DayOf(double HoursSinceStart) { return 1 + FMath::FloorToInt32(HoursSinceStart / 24.0 + 1.0e-7); }

	/** Hours from 17:30 to a clock time in the same night: 0 to 14. */
	ABOVEAMBIENT_API double HoursIntoNight(double ClockTime);

	/** Numbers as the player reads them: "22:10", "83 %", "-21 °C". A share is rounded down, so that what fell short never reads as if it hadn't. */
	ABOVEAMBIENT_API FText ClockText(double Hours);
	ABOVEAMBIENT_API FText PercentText(double Share);
	ABOVEAMBIENT_API FText CelsiusText(double Celsius);
}

/** Why no iron was made, from far away from it to nearly there. Of several bloomeries the one that is nearest says why. */
enum class EAANoIron : uint8
{
	NoBloomery,     // none stood
	SwitchedOff,
	NothingToMake,  // nothing chosen
	NoStore,
	NoGoods,        // something for the next bloom was missing, or charcoal to burn
	HeatingUp,
	NotSaid,        // it was between two blooms
	Count,
};

/** One machine in one step of the sim, as the test sees it. */
struct FAANightMachineSample
{
	int32 PieceId = 0;
	FText Name;
	bool bHasWork = false;      // it was at work, or would have been but for the cold or the heat
	double Speed = 1.0;         // 0 to 1. A stove, kiln or bloomery minds neither cold nor heat: always 1
	bool bCold = false;         // below full speed: the cold did it (else the heat)
	double FeltCelsius = 0.0;
};

/** What the workshop did in one step of the sim. */
struct FAANightSample
{
	double Hours = 0.0;         // the clock at the end of the step, since the start
	bool bIron = false;         // a bloomery moved on with its iron
	EAANoIron NoIron = EAANoIron::NoBloomery;  // if not: why
	FName Missing;              // NoGoods: what
	FString Bloomery;           // which one, by its name; empty if there is only one
	double Frames = 0.0;        // made since the game began
	TArray<FAANightMachineSample> Machines;    // all that stand, in the order they were placed
};

/**
 * One machine's night: a value for each slot of the strip, and it is these values that are judged, as in the
 * mockup: a machine that falters for a moment has not failed the night. What the board shows is what counts.
 */
struct FAANightStrip
{
	int32 PieceId = 0;
	FText Name;                  // "Press", or "Press 2" if there are several
	/**
	 * How fast it went in each slot that is over: the mean over the time in which it had work to do, in whole
	 * percent, 0 to 1; -1 where it had nothing to do. Ends early for a machine that was taken down.
	 */
	TArray<float> Speed;
	TArray<bool> Hot;            // for each slot: what slowed it was the heat (else the cold)
	int32 FirstSlot = 0;         // it was placed then
	double GoneHours = -1.0;     // clock time at which it was taken down, or -1

	// Its lowest slot so far.
	bool bWorked = false;        // it had work to do at all
	double LowestSpeed = 1.0;    // the next three mean nothing at full speed
	double LowestHours = 0.0;    // clock time of the middle of that slot, the first that was so low
	double LowestCelsius = 0.0;  // what it felt there while it was slowed, the mean
	bool bCold = false;          // the cold did it (else the heat)

	// Below the speed the test asks for.
	bool bWasSlow = false;
	double SlowFromHours = 0.0;  // clock time at which the first slot below it began

	/** The slot under way, added up step by step. It counts when it is over. */
	struct FSum
	{
		double Work = 0.0;       // hours of the clock with work to do
		double ColdLost = 0.0;   // of them what the cold took: an hour at 80 % is 0.2 hours lost
		double HotLost = 0.0;    // and what the heat took
		double ColdFelt = 0.0;   // the lost hours times what it felt then, in degrees
		double HotFelt = 0.0;
	};
	FSum Now;
};

/** A stretch of the night in which no iron was made. */
struct FAANightGap
{
	/** One thing that held it up, and for how long. The longest is the one the board names. */
	struct FReason
	{
		EAANoIron Why = EAANoIron::NotSaid;
		FName Item;
		FString Bloomery;
		double Hours = 0.0;
	};
	double From = 0.0;           // hours since the start
	double To = 0.0;
	TArray<FReason> Reasons;

	double Length() const { return To - From; }
};

/** One night, from 17:30 to 07:30. */
struct FAANightResult
{
	int32 Day = 0;               // the day it began on, 1 for the first
	bool bOver = false;
	bool bPassed = false;
	double IronShare = 0.0;      // in which iron was made: of the night, or of what there was of it so far
	int32 Frames = 0;
	double SlowestSpeed = 1.0;
	bool bWorked = false;        // a machine had work to do: the strips that say so are gone after some nights
	double SoFarHours = 0.0;     // how much of the night has passed
	bool bLost = false;          // it was said that it can't be passed any more
	/** In the order the machines came. Only the last few nights keep their strips and gaps. */
	TArray<FAANightStrip> Strips;
	TArray<FAANightGap> Gaps;
	/** What went wrong, the first thing first; one line saying that all was well for a night that passed. */
	TArray<FText> Lines;

	/** The strip that went lowest, or null if no machine had work. */
	const FAANightStrip* FindSlowest() const;
	/** The iron that is missing already is more than the test allows, whatever comes. */
	bool HasLostIron() const;
	/** Whatever comes, the test can't be passed any more: for the iron, or because a machine was too slow in a slot. */
	bool IsLost() const;
};

/** All nights: the one under way and those that are over. */
class ABOVEAMBIENT_API FAANightBook
{
public:
	enum class EEvent : uint8
	{
		None,
		Began,  // it is 17:30
		Lost,   // since the slot that has just ended the test can't be passed any more. Once a night at most
		Ended,  // it is 07:30: the result is GetNights().Last()
	};

	/**
	 * Takes in what the workshop did in one step. How long the step took is what the clock moved on by, so
	 * a clock that stands still adds nothing.
	 *
	 * A night is judged from its 17:30 on, whatever there was then: before the first bloomery stands there
	 * is no iron. A game that begins in the middle of a night isn't judged until the next evening. A machine
	 * counts from the step it is placed; what happened to one that was taken down stays on the board.
	 */
	EEvent Step(const FAANightSample& Sample);
	/** False by day, when the machines of a sample aren't looked at. */
	static bool LooksAtMachines(double HoursSinceStart);

	/** The night under way, or null in the daytime. */
	const FAANightResult* GetTonight() const { return bOn ? &Tonight : nullptr; }
	/** Tonight has the frames it asks for, and can still be passed. */
	bool HasItsFrames() const { return bOn && Tonight.Frames >= AANight::LeastFrames && !Tonight.IsLost(); }
	/** Nights that are over, oldest first: the last forty. */
	const TArray<FAANightResult>& GetNights() const { return Nights; }
	/** All nights that were judged, and how many of them passed, however long ago. */
	int32 CountJudged() const { return Judged; }
	int32 CountPassed() const { return Passed; }

	void Save(FJsonObject& Out) const;
	/** False, with the reason, if what was saved is damaged; Out is then not to be used. */
	static bool Load(const FJsonObject& Saved, FAANightBook& Out, FString& OutError);

private:
	void Begin(double Evening, double FramesMade);
	/** True if a slot ended with this step, or with the one before. */
	bool Add(const FAANightSample& Sample, double Start, double End);
	void AddMissingIron(const FAANightSample& Sample, double Start, double End);
	/** Writes down what each machine did in the slot under way. */
	void EndSlot();
	void End();

	double LastHours = -1.0;     // the clock at the step before, since the start; -1 before the first
	TArray<FAANightResult> Nights;
	int32 Judged = 0;
	int32 Passed = 0;

	bool bOn = false;
	FAANightResult Tonight;
	double From = 0.0;           // since the start
	double IronHours = 0.0;
	double FramesBefore = 0.0;
	int32 SlotNow = 0;           // the slot under way
};

namespace AANight
{
	/** Says whether a night that is over has passed, and writes its lines. */
	ABOVEAMBIENT_API void Judge(FAANightResult& Night);

	/** What the test asks, in plain words: a heading and one line for each of the three things. */
	ABOVEAMBIENT_API TArray<FText> WhatIsAsked();
	/** The same in one breath: what the survey says on the first day, and when the first test begins. */
	ABOVEAMBIENT_API FText AnnouncementText();
	ABOVEAMBIENT_API FText FirstBeginsText();
	/** What is said once a night, when it has the frames it asks for. */
	ABOVEAMBIENT_API FText FramesText();
	/** What went wrong so far in a night under way, the first thing first; nothing as long as it can still be passed. */
	ABOVEAMBIENT_API TArray<FText> WhatWentWrong(const FAANightResult& Tonight);
	/** What is said when the test can't be passed any more: which demand, why, when, and that the night goes on. */
	ABOVEAMBIENT_API FText LostText(const FAANightResult& Tonight);
	/** "Night 2 passed." */
	ABOVEAMBIENT_API FText VerdictInShort(const FAANightResult& Night);
	/** What is said in the morning: the same, with the first thing that went wrong. */
	ABOVEAMBIENT_API FText VerdictText(const FAANightResult& Night, bool bFirstToPass);

	/** What the test sees of a machine. The name is left to the caller. */
	ABOVEAMBIENT_API FAANightMachineSample LookAt(const FAAMachineView& View);
	/** Why a bloomery makes no iron, and what it lacks. */
	ABOVEAMBIENT_API EAANoIron WhyNoIron(const FAAMachineView& Bloomery, FName& OutMissing);
}
