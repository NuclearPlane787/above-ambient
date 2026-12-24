#pragma once

#include "CoreMinimal.h"
#include "AAGameViews.h"
#include "Components/ActorComponent.h"
#include "AAFastTime.generated.h"

/**
 * Which machines run, from one look to the next. A machine runs while it works or heats up, and also while it
 * waits for goods that are on their way: a press between two blooms has not stopped.
 */
struct ABOVEAMBIENT_API FAARunWatch
{
	using FRecipesOf = TFunctionRef<const TArray<FAARecipeView>&(EAAPieceType)>;

	/** Forgets what it knew and remembers who runs now. */
	void Begin(TConstArrayView<FAAMachineView> Machines, FRecipesOf RecipesOf);
	/**
	 * The machines that ran and have come to a stand since the last look: by cold, by heat, without fuel, goods
	 * or a store. One that was switched off, told to make nothing, or taken away is not among them. Each stop
	 * is told once. Indices into Machines.
	 */
	TArray<int32> Look(TConstArrayView<FAAMachineView> Machines, FRecipesOf RecipesOf);

private:
	TSet<int32> Running;  // piece ids
};

/**
 * F, held: time runs up to 8 times as fast (spec 004, B5). It rises within a second and falls at once.
 * It lets go by itself when a machine stops (FAARunWatch), when the night's test begins, when an order is over
 * and when the night's verdict comes (UAANightSubsystem::CountMoments). F must then be let go and pressed again.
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
	/** Another game has been loaded: as if the key, if it is down, had only now been pressed. */
	void StartOver();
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
