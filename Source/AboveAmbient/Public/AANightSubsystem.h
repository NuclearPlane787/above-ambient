#pragma once

#include "CoreMinimal.h"
#include "AANightRules.h"
#include "AAOrders.h"
#include "Subsystems/WorldSubsystem.h"
#include "AANightSubsystem.generated.h"

class UAABuildSubsystem;
class UAAEconomySubsystem;
class UAAHeatBridgeSubsystem;
class UAASaveSubsystem;
class UAATimeOfDaySubsystem;

/** Something the survey said. */
struct FAAMessage
{
	FText Text;
	double Hours = 0.0;    // the clock then, since the start (see AANightRules.h)
	double SaidAt = -1.0;  // in the time of UAANightSubsystem::GetNewsSeconds; -1 if it was said before this game was loaded
};

/**
 * The night's test, the survey's orders and what the survey says (spec 004, B6). It looks at the
 * machines after every step of the sim and hands what it sees to two plain books, FAANightBook and
 * FAAOrderBook, so the results depend on the sim alone and not on the frame rate. What an order asks
 * for is taken from the stores here, and its thanks are brought.
 */
UCLASS()
class ABOVEAMBIENT_API UAANightSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** The night under way, or null in the daytime. */
	const FAANightResult* GetTonight() const { return State.Nights.GetTonight(); }
	/** Nights that are over, oldest first. */
	const TArray<FAANightResult>& GetNights() const { return State.Nights.GetNights(); }
	const FAANightBook& GetNightBook() const { return State.Nights; }
	/** The order that stands, or null if there is none. */
	const FAAOrder* GetOrder() const { return State.Orders.GetOrder(); }
	const FAAOrderBook& GetOrders() const { return State.Orders; }

	/** What the survey has said, oldest first; GetNews also knows when. */
	TArray<FText> GetMessages() const;
	const TArray<FAAMessage>& GetNews() const { return State.News; }
	/** Says something in the survey's name: some seconds on the screen, and on the board. */
	void Say(const FText& Text);
	/**
	 * The time that counts for messages on the screen: the world's time in seconds, but it stands still
	 * while the screen has no place for them, as under the build menu. So none runs out unseen.
	 */
	double GetNewsSeconds() const;
	void SetNewsShown(bool bShown);

	/**
	 * How many moments have come that nobody should run past: the night's test has begun, an order is over, the
	 * night's verdict is there. Fast time lets go at each (AAFastTime.cpp). Only to compare: it is not saved.
	 */
	uint32 CountMoments() const { return Moments; }
	/** What the last of them was, in a few words. */
	const FText& GetLastMoment() const { return LastMoment; }

	/** "Press", or "Press 2" if there are several. A machine keeps its number for as long as it stands. */
	FText GetMachineName(int32 PieceId);

	/**
	 * One step of the night's test, and one of the orders with what machines have made since the game
	 * began. The sim's steps come here by themselves; tests bring their own.
	 */
	void StepNight(const FAANightSample& Sample);
	void StepOrders(double Hours, TFunctionRef<double(FName)> Made);

	/** Shows this from now on, whatever the sim does. For pictures and tests. */
	void ShowMadeUp(const FAANightBook& Nights, const FAAOrderBook& Orders, const TArray<FAAMessage>& News);

private:
	/** Everything that is saved. */
	struct FState
	{
		FAANightBook Nights;
		FAAOrderBook Orders;
		TArray<FAAMessage> News;
		TMap<int32, int32> NumberOfPiece;  // 1 for the first machine of a kind
	};
	TSharedRef<FJsonObject> SaveState() const;
	static bool ReadState(const FJsonObject& Saved, FState& Out, FString& OutError);

	void SayAt(double Hours, const FText& Text);
	void MarkMoment(const FText& What);
	void HandleStep(double DtSeconds);
	void HandleSledge(const FAAGoods& Goods);
	/** Lists machines and stores anew if a piece has come or gone. */
	void RefreshPieces();
	double GetHoursSinceStart() const;
	FAANightSample TakeSample();
	/** Takes goods out of the stores together, the station's first: all of them, or nothing and false. */
	bool TakeFromStores(const FAAGoods& Goods);
	/** The sledge's delegate is the economy's. A template, so that this file also builds where it isn't there yet. */
	template <typename TEconomy> void ListenToSledge(TEconomy& From);

	FState State;
	bool bMadeUp = false;
	uint32 Moments = 0;
	FText LastMoment;
	double NewsHiddenSince = -1.0;  // the world's time; -1 while messages have their place on the screen
	double NewsHiddenSeconds = 0.0; // before that

	struct FMachine
	{
		int32 PieceId = 0;
		FText Name;
	};
	TArray<FMachine> Machines;  // in the order they were placed
	TArray<int32> Stores;       // piece ids, the station's first, then in the order they were placed
	uint32 SeenRevision = 0;
	bool bPiecesKnown = false;

	UPROPERTY(Transient)
	TObjectPtr<UAABuildSubsystem> Build;
	UPROPERTY(Transient)
	TObjectPtr<UAAHeatBridgeSubsystem> Heat;
	UPROPERTY(Transient)
	TObjectPtr<UAATimeOfDaySubsystem> Clock;
	UPROPERTY(Transient)
	TObjectPtr<UAAEconomySubsystem> Economy;
	UPROPERTY(Transient)
	TObjectPtr<UAASaveSubsystem> Saves;
	FDelegateHandle StepHandle;
};
