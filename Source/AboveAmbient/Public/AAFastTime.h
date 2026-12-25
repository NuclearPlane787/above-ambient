#pragma once

#include "CoreMinimal.h"
#include "AAGameViews.h"
#include "Components/ActorComponent.h"
#include "AAFastTime.generated.h"

/**
 * Which machines run, from one look to the next, and which of them the cold or the heat slows. A machine runs while it
 * works or heats up, and also while it waits for goods that are on their way: a press between two blooms has not stopped.
 */
struct ABOVEAMBIENT_API FAARunWatch
{
	using FRecipesOf = TFunctionRef<const TArray<FAARecipeView>&(EAAPieceType)>;

	/** A machine that works is told of when it falls below this speed, and once more below that of the night's test. */
	static constexpr double SlowSpeed = 0.9;
	/** One that has been back at this is told of anew. The way there is long, so that none is told of over and over. */
	static constexpr double WellSpeed = 0.97;

	/** Forgets who ran and remembers who runs now. Who was told of as slow it still knows. */
	void Begin(TConstArrayView<FAAMachineView> Machines, FRecipesOf RecipesOf);
	/**
	 * The machines that ran and have come to a stand since the last look: by cold, by heat, without fuel, goods
	 * or a store. One that was switched off, told to make nothing, or taken away is not among them. Each stop
	 * is told once. Indices into Machines.
	 */
	TArray<int32> Look(TConstArrayView<FAAMachineView> Machines, FRecipesOf RecipesOf);
	/**
	 * The machines that work below one of the two speeds and were not told of yet, the slowest first. Each of the two is
	 * told once for a machine until it is well again, also if it got slow while nobody looked. One that the cold or the
	 * heat has stopped is a matter for Look, and is not told of when it runs on slowly. No stove, kiln or bloomery: the
	 * air does not slow them.
	 */
	TArray<int32> LookForSlow(TConstArrayView<FAAMachineView> Machines);
	/** The same for a time in which nobody is told: only who is well again. */
	void SeeWhoIsWell(TConstArrayView<FAAMachineView> Machines);
	/** Of how many of the two speeds a machine was told, by its piece id; none is not in it. */
	const TMap<int32, int32>& GetToldSlow() const { return Slow; }
	void SetToldSlow(const TMap<int32, int32>& Told) { Slow = Told; }
	/** What is told of one: "Press: too hot at 72 °C, speed 89 %." */
	static FText SlowText(const FText& Name, const FAAMachineView& View);

private:
	TSet<int32> Running;  // piece ids
	TMap<int32, int32> Slow;
};

/**
 * F, held: time runs up to 8 times as fast (spec 004, B5). It rises within a second and falls at once.
 * It lets go by itself when a machine stops or gets slow (FAARunWatch), when the night's test begins, when an order is
 * over and when the night's verdict comes (UAANightSubsystem::CountMoments). F must then be let go and pressed again.
 */
UCLASS()
class ABOVEAMBIENT_API UAAFastTimeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Times normal speed, and the real seconds it takes to get there. */
	static constexpr double FastSpeed = 8.0;
	static constexpr double RiseSeconds = 1.0;

	UAAFastTimeComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** The key goes down, or comes up. */
	void SetHeld(bool bInHeld);
	/**
	 * Another game has been loaded: as if the key, if it is down, had only now been pressed. ToldSlow is what GetToldSlow
	 * was when that game was saved: it goes on as it would have.
	 */
	void StartOver(const TMap<int32, int32>& ToldSlow);
	/** The machines of which was told that they are slow (FAARunWatch::GetToldSlow). A part of the saved game. */
	const TMap<int32, int32>& GetToldSlow() const { return Watch.GetToldSlow(); }
	bool IsFast() const { return bFast; }
	/** How many times as fast as normal it should run now: rises from 1 to FastSpeed. 1 while it is not fast. */
	double GetAskedSpeed() const { return bFast ? Asked : 1.0; }
	/** How fast the clock and the sim really run, measured. Less than asked for when the PC cannot keep up. */
	double GetRealSpeed() const { return bFast ? FMath::Min(Real, Asked) : 1.0; }
	/** Why time let go by itself, as long as the key is still down: "Press 2: Stopped by the cold at -20 °C. ..." */
	const FText& GetStopText() const { return StopText; }

	/** For tests: takes the machines from here and not from the bridge. */
	void SetMachineSource(TFunction<void(TArray<FAAMachineView>&)> Source) { MachineSource = MoveTemp(Source); }

private:
	void Begin();
	void End();
	/** Lets go although the key is down, and says why. */
	void LetGo(const FText& Why);
	void GatherMachines(TArray<FAAMachineView>& Out) const;
	/** While time does not run fast: a machine that was slow may be well again. */
	void SeeWhoIsWell();
	/** The time the sim has really run, in its own seconds; that of the clock if there is no sim. */
	double GetSimSeconds() const;

	bool bHeld = false;        // the key, as far as is known
	bool bKeySeen = false;     // the real key has been seen down since: then it is also asked whether it still is
	bool bFast = false;
	double BaseSpeed = 1.0;    // the clock's speed before
	double SetSpeed = 1.0;     // what this component last gave the clock
	double HeldSeconds = 0.0;
	double Asked = 1.0;
	double Real = FastSpeed;   // the last measurement; FastSpeed while there is none
	double SampleSeconds = 0.0;
	double SampleSim = 0.0;
	FAARunWatch Watch;
	uint32 SeenMoments = 0;    // of the night subsystem's, when it began
	FText StopText;
	TFunction<void(TArray<FAAMachineView>&)> MachineSource;
};
