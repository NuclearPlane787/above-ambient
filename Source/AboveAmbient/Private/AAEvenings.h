#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "AAGameViews.h"

class FJsonObject;
class UAABuildSubsystem;
class UAAEconomySubsystem;
class UAAHeatBridgeSubsystem;
class UAANightSubsystem;
class UAATimeOfDaySubsystem;
class UWorld;

/** One thing the player of an evening does. */
struct FAAEveningAct
{
	enum class EKind : uint8
	{
		Given,    // what this evening gives him besides what every player has
		Build,
		Recipes,  // chooses what a machine makes, in its window
		Door,     // opens or shuts it
	};
	EKind Kind = EKind::Build;
	/** When it is done, in hours since the start: 17.0 is 17:00 on the first day, 29.0 is 05:00 the next morning. */
	double Hours = 0.0;
	/** Where he stands then, in grid metres. */
	FVector2D Stand = FVector2D::ZeroVector;
	/** What he builds. For the others: the piece it is about, known by its type and place. */
	FAAPiece Piece;
	/** Laid in one go with the piece before it: the button stays down. */
	bool bInRow = false;
	TArray<FName> Recipes;
	bool bOpen = false;
};

/** Which evening, in which version. */
struct FAAEveningChoice
{
	/** 1 to 4, as in FAAEvening. */
	int32 Number = 1;
	/** Evenings 3 and 4: the second bloomery comes with ore and charcoal for its night's work. Without them it is only the crate. */
	bool bNightsWork = true;
	/** Evenings 3 and 4: the press stands between the bloomeries, not at the opposite wall. */
	bool bPressBetween = false;
};

/**
 * Four evenings played by a script (spec 004, B8): a player who arrives at 16:30, builds beside the field
 * station, sets his machines to work and leaves them alone until 07:30.
 *
 *   1  everything outdoors          3  a hut of 8 x 8 m with two bloomeries, shut
 *   2  a hut of 8 x 12 m, shut      4  the same, but he opens the door at 05:00
 *
 * He does it through the same calls as the tool in the player's hand, pays for every piece, stands within
 * reach of it, and takes a person's time (see PlanOf). He has what every player has; only the second
 * bloomery of evenings 3 and 4 is given to him.
 *
 * From the command line, with the harness (evenings.ps1; capture.ps1 -GameArgs):
 *
 *   -AAEvening=3            which one
 *   -AAEveningUntil=4.5     plays it up to this hour of the clock before the picture is taken
 *   -AAEveningOut=<json>    plays it to the end, writes down what happened, and ends the game; needs no window
 *   -AAEveningCrateOnly=1   evenings 3 and 4 without a night's work for the second bloomery
 *   -AAEveningPress=1       evenings 3 and 4 with the press between the bloomeries
 */
class FAAEvening
{
public:
	static constexpr int32 Count = 4;
	/** Hours since the start. */
	static constexpr double Arrival = 16.5;
	static constexpr double Morning = 31.5;

	/** All he does in an evening, in order. Empty for a number that is none. */
	static TArray<FAAEveningAct> PlanOf(const FAAEveningChoice& Choice);
	/** The middle of the hut, or of where it would stand, in grid metres at the height of a person's head. */
	static FVector MiddleOf(const FAAEveningChoice& Choice);

	/**
	 * For a world that has just begun, or with bGoOn for one in the middle of this evening: a saved game that
	 * was loaded. Then what lies before the clock's time counts as done.
	 */
	FAAEvening(UWorld& InWorld, const FAAEveningChoice& InChoice, bool bGoOn = false);
	~FAAEvening();
	FAAEvening(const FAAEvening&) = delete;
	FAAEvening& operator=(const FAAEvening&) = delete;

	/** Plays on until this time, in hours since the start, as fast as the sim goes. False if anything did not go as planned; see GetTrouble. */
	bool PlayUntil(double Hours);
	/** What did not go as planned: a piece that was refused, and why. */
	const TArray<FString>& GetTrouble() const { return Trouble; }

	/** One machine through the night (17:30 to 07:30), looked at once a second of play. Times are hours since the start, -1 for never. */
	struct FMachineNight
	{
		int32 PieceId = 0;
		EAAPieceType Type = EAAPieceType::Count;
		FString Name;
		/** With work to do: first below 80 % of its speed, first standing still. */
		double SlowFrom = -1.0;
		double StoppedAt = -1.0;
		/** Slowest with work to do, and what it felt then. */
		double Slowest = 1.0;
		double SlowestAt = -1.0;
		double SlowestCelsius = 0.0;
		/** What it felt at the most and at the least, whether it had work or not. */
		double Hottest = -1000.0;
		double HottestAt = -1.0;
		double Coldest = 1000.0;
		double ColdestAt = -1.0;
		/** First felt so much heat that it would stop, whether it had work or not. */
		double TooHotFrom = -1.0;
		/** At the last look: its speed, and whether it had work. */
		double SpeedNow = 1.0;
		bool bWorkNow = false;
	};
	const TArray<FMachineNight>& GetMachines() const { return Machines; }
	/** The first of its kind, or null. */
	const FMachineNight* FindMachine(EAAPieceType Type) const;

	/** One of the things the spec says of an evening, and what really came. */
	struct FCheck
	{
		FString Written;
		FString Found;
		bool bMet = false;
	};
	/** What the spec says of this evening against what happened. Once it is morning. */
	TArray<FCheck> Judge() const;
	/** Everything about the evening, for evenings.ps1. */
	TSharedRef<FJsonObject> ToJson() const;

	/** For pictures: plays what the command line asks for, up to -AAEveningUntil. */
	static void ApplySwitch(UWorld* World);
	/** With -AAEveningOut on the command line: plays the evening once the map is up, writes it down and ends the game. */
	static void StartIfRequested();

private:
	/** What there was at one time. */
	struct FRow
	{
		double Hours = 0.0;
		double Outdoors = 0.0;
		double Room = 0.0;
		TArray<FAAMachineView> Machines;
		FAAGoods Goods;
		double Frames = 0.0;
	};
	/** What he did, as it is told: pieces of a kind that he built one after the other are one line. */
	struct FDeed
	{
		double From = 0.0;
		double To = 0.0;
		FString What;
		int32 Count = 1;
	};

	bool IsReady() const;
	double Now() const;
	void Do(const FAAEveningAct& Act);
	/** The id of the piece of this type at this place, or 0. */
	int32 FindId(const FAAPiece& Piece) const;
	void Look();
	void AddRow();

	TWeakObjectPtr<UAABuildSubsystem> Build;
	TWeakObjectPtr<UAAEconomySubsystem> Economy;
	TWeakObjectPtr<UAAHeatBridgeSubsystem> Heat;
	TWeakObjectPtr<UAANightSubsystem> Night;
	TWeakObjectPtr<UAATimeOfDaySubsystem> Clock;

	FAAEveningChoice Choice;
	TArray<FAAEveningAct> Plan;
	int32 NextAct = 0;
	double NextRow = Arrival;
	TArray<FString> Trouble;
	TArray<FDeed> Deeds;
	TArray<FRow> Rows;
	TArray<FMachineNight> Machines;

	/** Evening 4: when the door was opened, what was slow or stood still then, and when the last of that was well again. */
	double DoorAt = -1.0;
	TArray<FMachineNight> BadAtDoor;
	double AllWellAt = -1.0;
	double ColdestSinceDoor = 1000.0;
	double ColdestSinceDoorAt = -1.0;
	FString ColdestSinceDoorName;

	/** The morning's sledge comes in the step that ends the night: its goods are left out of the last row. */
	FAAGoods Sledge;
	FDelegateHandle SledgeHandle;
	double WallSeconds = 0.0;
	int32 Steps = 0;
};
