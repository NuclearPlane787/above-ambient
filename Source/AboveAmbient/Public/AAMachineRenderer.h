#pragma once

#include "CoreMinimal.h"
#include "AAMachineModels.h"
#include "Containers/BitArray.h"
#include "GameFramework/Actor.h"
#include "Templates/UniquePtr.h"
#include "AAMachineRenderer.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
struct FHitResult;

/** What the sim says about one machine. The renderer makes its look from it. */
struct FAAMachineState
{
	/** The share of its full speed it works at, 0 to 1. 0: it stands, its lamps are dark. */
	double Speed = 0.0;
	/** Mean temperature of the machine's own cells. Below -2 C it frosts over. */
	double BodyCelsius = 0.0;
	/** Temperature of its hearth. From 450 C on it glows. Leave it for machines without one. */
	double HearthCelsius = 0.0;
	/** How full it is, 0 to 1. Only stores and crates show it. */
	double Level = 0.0;
};

/** The four numbers each mesh of a machine carries for the material, in its order. See Art/machines/README.md. */
struct FAAMachineNumbers
{
	/** 0 to 1. */
	double Heat = 0.0;
	/** 0 to 1. */
	double Frost = 0.0;
	/** 1 at full speed, 0 standing; above 0 the lamps are lit. */
	double Run = 0.0;
	/** Seconds the belts have run already: they stand at (Phase + Run x world time) x their own speed. */
	double Phase = 0.0;
};

/**
 * Draws every placed machine with the models of Content/Machines and gives it collision.
 *
 * One instanced mesh component for each mesh of a model: its body, each moving part and its ice. A machine
 * has the same instance number, its slot, in all of them. Adding, moving or removing a machine touches its own
 * instances and nothing else; the slot of a removed machine stays empty until the next one takes it.
 *
 * The actor ticks only while a machine runs or changes its look. Then it moves the parts of the machines that
 * run, near enough to see it and in view, in one batch for each component. Everything else costs nothing.
 *
 * Collision is a component of its own that is never drawn, with one box for each box of the descriptions.
 *
 * It knows no pieces: the build subsystem or a scenario says what stands where, by piece id.
 */
UCLASS(NotPlaceable)
class ABOVEAMBIENT_API AAAMachineRenderer : public AActor
{
	GENERATED_BODY()

public:
	AAAMachineRenderer();

	/** True if Content/Machines is there. If not, draw gray boxes and show FAAMachineModels::GetMissingText(). */
	static bool IsAvailable();

	/** SimSeconds from here on mean "long enough for everything to have settled", as after loading a game. */
	static constexpr double SettledSeconds = 3600.0;

	/**
	 * Puts a machine into the world: cold, without frost, standing still and empty. Origin is the lowest corner
	 * of the cells it fills once it is turned. False, and nothing is drawn, if there is no such model or the id
	 * is 0 or taken.
	 */
	bool AddMachine(int32 PieceId, FName ModelName, const FIntVector& Origin, uint8 QuarterTurns);
	/** Moves and turns a machine that is there. */
	bool MoveMachine(int32 PieceId, const FIntVector& Origin, uint8 QuarterTurns);
	bool RemoveMachine(int32 PieceId);
	void RemoveAllMachines();
	bool HasMachine(int32 PieceId) const { return Machines.Contains(PieceId); }
	int32 GetMachineCount() const { return Machines.Num(); }

	/**
	 * What the sim says about a machine now, and how much sim time has passed since the last call for it.
	 * Call it whenever the sim has stepped. Frost comes and goes in sim time; running up and down, and the
	 * contents of a store, follow over the next frames.
	 */
	bool StepMachine(int32 PieceId, const FAAMachineState& State, double SimSeconds);

	/** Sets the four numbers at once, for pictures and tests. The machine goes on running at that speed. */
	bool SetNumbers(int32 PieceId, const FAAMachineNumbers& Numbers);
	bool GetNumbers(int32 PieceId, FAAMachineNumbers& OutNumbers) const;
	/** How full a store or crate is, 0 to 1, at once. */
	bool SetLevel(int32 PieceId, double Level);

	/** The piece whose collision box a trace or a sweep has hit; 0 if it hit something else. */
	int32 GetPieceFromHit(const FHitResult& Hit) const;

	virtual void Tick(float DeltaSeconds) override;

	// ---- For tests and measurements ------------------------------------------------------------------

	/** Other models than those of Content/Machines. Before the first machine; they must outlive the actor. */
	void SetModels(const FAAMachineModels* InModels) { Models = InModels; }

	/** What is drawn for a machine right now, read back from the components. Ice counts only while it shows. */
	void GetDrawnMeshes(int32 PieceId, TArray<FAAMachineMesh>& OutMeshes) const;
	/** The numbers a mesh of a machine carries right now, read back from the components; 0 is the body. */
	bool GetDrawnNumbers(int32 PieceId, int32 MeshIndex, float (&OutNumbers)[4]) const;
	/** Instances drawn, counted in the components. */
	int32 GetInstanceCount() const { return CountInstances(true); }
	/** Instances of no size: empty slots, and ice that does not show. */
	int32 GetEmptyInstanceCount() const { return CountInstances(false); }
	int32 GetCollisionBoxCount() const { return BoxPieces.Num(); }
	/** Parts moved by the last tick, and the time ticks take on the game thread. */
	int32 GetMovedPartCount() const { return MovedParts; }
	double GetMeanTickMs() const { return Ticks > 0 ? TickMsSum / Ticks : 0.0; }
	void ResetStats();

private:
	/** One mesh of a model. */
	struct FMeshSet
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		/** Where each slot's instance stands, and where it stood when the renderer was last told. World, centimetres. */
		TArray<FTransform> Now;
		TArray<FTransform> Sent;
		/** Slots that have moved since the last send, and slots that moved in the one before. */
		TBitArray<> Changed;
		TBitArray<> Moving;
		/** Beyond this distance nobody sees the part move. */
		double SeenFromCm = 0.0;
		/** Instances carry where they stood in the frame before, so that what moves is sharp and not smeared. */
		bool bVelocity = false;

		bool IsValid() const { return Component != nullptr; }
		/** Puts an instance somewhere at once. */
		void Place(int32 Slot, const FTransform& Transform);
		/** Lets an instance move there with the next send. */
		void Move(int32 Slot, const FTransform& Transform);
		/** Tells the component about everything that moved, one call for each run of slots. */
		void Send(TArray<FTransform>& ScratchNow, TArray<FTransform>& ScratchBefore);
	};

	/** All machines of one model. */
	struct FModelSet
	{
		const FAAMachineModel* Model = nullptr;
		FMeshSet Body;
		TArray<FMeshSet> Parts;  // as in the model
		FMeshSet Ice;            // not valid if the model has none
		/** The piece in each slot, 0 for an empty one. */
		TArray<int32> Slots;

		template <typename FuncType>
		void ForEachMesh(FuncType&& Func)
		{
			Func(Body);
			for (FMeshSet& Part : Parts)
			{
				Func(Part);
			}
			if (Ice.IsValid())
			{
				Func(Ice);
			}
		}
	};

	/** One machine. */
	struct FMachine
	{
		int32 PieceId = 0;
		FModelSet* Set = nullptr;
		int32 Slot = INDEX_NONE;
		FTransform Whole;                         // from the model's space to the world, centimetres
		FVector Middle = FVector::ZeroVector;     // of its size, in the world
		double RadiusCm = 0.0;

		FAAMachineNumbers Numbers;
		FAAMachineNumbers SentNumbers;
		double RunTarget = 0.0;
		double Level = 0.0;
		double LevelTarget = 0.0;
		bool bIce = false;
		bool bAwake = false;
	};

	/** Where the player looks from. */
	struct FEye
	{
		bool bValid = false;
		FVector Location = FVector::ZeroVector;
		FVector Forward = FVector::ForwardVector;
		double CosHalfAngle = -1.0;
	};

	FModelSet* GetOrCreateSet(FName ModelName);
	bool CreateMeshSet(FMeshSet& Mesh, const FSoftObjectPath& Path, FName ModelName, const FAAMachinePart* Part);
	void CreateBoxes();

	/** Puts all meshes and boxes of a machine where they belong, at once. */
	void PlaceMachine(FMachine& Machine);
	void SendNumbers(FMachine& Machine);
	void Wake(FMachine& Machine);
	/** One frame of one machine; false if it has nothing more to do. */
	bool TickMachine(FMachine& Machine, double DeltaSeconds, double WorldSeconds, const FEye& Eye);
	FEye FindEye() const;
	int32 CountInstances(bool bDrawn) const;

	/** Null: those of Content/Machines. */
	const FAAMachineModels* Models = nullptr;
	TArray<TUniquePtr<FModelSet>> Sets;
	TMap<int32, FMachine> Machines;
	/** Machines that run or change their look, by piece id. */
	TArray<int32> Awake;

	/** The boxes, one instance each, and the piece each instance belongs to. */
	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Boxes;
	TArray<int32> BoxPieces;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> MeshComponents;

	/** Models that could not be used, so that each is reported once. */
	TSet<FName> BrokenModels;

	TArray<FTransform> ScratchNow;
	TArray<FTransform> ScratchBefore;
	int32 MovedParts = 0;
	uint64 Ticks = 0;
	double TickMsSum = 0.0;
};
