#pragma once

#include "CoreMinimal.h"
#include "AAGameViews.h"
#include "AAMachineModels.h"
#include "Containers/BitArray.h"
#include "GameFramework/Actor.h"
#include "Templates/UniquePtr.h"
#include "AAMachineRenderer.generated.h"

class UInstancedStaticMeshComponent;
class UPrimitiveComponent;
class USpotLightComponent;
class UStaticMesh;
struct FHitResult;

/** Which machine stands where. */
struct FAAPlacedMachine
{
	int32 PieceId = 0;
	/** The model's name: "stove", "bin" for a store, and so on. */
	FName Model;
	/** The lowest corner of the cells it fills once it is turned. */
	FIntVector Origin = FIntVector::ZeroValue;
	uint8 QuarterTurns = 0;
	/** How far above the level of Origin it stands, metres: a foundation's top is a little higher than the ground. */
	double Lift = 0.0;
};

/** What of the machines a ray meets first. */
struct FAAMachineSeen
{
	int32 PieceId = 0;
	double DistanceCm = 0.0;
	/** Out of the surface, towards the eye. */
	FVector Normal = FVector::UpVector;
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
 * Collision is a component of its own that is never drawn, with one box for each box of the descriptions. It
 * stops a player. What one looks at goes by the triangles that are drawn: LookAt.
 *
 * A fire lights up what is around it, as brightly as its hearth glows. Lights that cast shadows are dear, so
 * only the nearest few fires have one; the others are far off and show their glowing coals.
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
	 * Draws exactly these machines: puts up, moves and takes away what differs from what is drawn, and leaves
	 * every other machine as it is, frost and all. A machine without a model is left out: ask HasMachine.
	 */
	void ShowMachines(TConstArrayView<FAAPlacedMachine> Placed);

	/**
	 * Puts a machine into the world: cold, without frost, standing still and empty. Origin is the lowest corner
	 * of the cells it fills once it is turned. False, and nothing is drawn, if there is no such model or the id
	 * is 0 or taken.
	 */
	bool AddMachine(int32 PieceId, FName ModelName, const FIntVector& Origin, uint8 QuarterTurns, double Lift = 0.0);
	/** Moves and turns a machine that is there. */
	bool MoveMachine(int32 PieceId, const FIntVector& Origin, uint8 QuarterTurns, double Lift = 0.0);
	bool RemoveMachine(int32 PieceId);
	void RemoveAllMachines();
	bool HasMachine(int32 PieceId) const { return Machines.Contains(PieceId); }
	int32 GetMachineCount() const { return Machines.Num(); }

	/**
	 * What the sim says about a machine now, and how far its frost and its fire have come. Call it whenever the
	 * sim has stepped. From 450 C on its hearth glows, and so does any fire that burns in it, over a cold hearth
	 * too. Running up and down, and the contents of a store, follow over the next frames, or bAtOnce.
	 */
	bool ShowLook(int32 PieceId, const FAAMachineLook& Look, const FAASlowLook& Slow, bool bAtOnce);

	/** Sets the four numbers at once, for pictures and tests. The machine goes on running at that speed. */
	bool SetNumbers(int32 PieceId, const FAAMachineNumbers& Numbers);
	bool GetNumbers(int32 PieceId, FAAMachineNumbers& OutNumbers) const;
	/** How full a store or crate is, 0 to 1, at once. */
	bool SetLevel(int32 PieceId, double Level);

	/** Fires that light up their surroundings at the same time, at most. */
	static constexpr int32 MaxFireLights = 8;
	/** The light of a hearth at full heat, candela. PLACEHOLDER number. */
	static constexpr double FullFireCandela = 4.0;

	/** The piece whose collision box a trace or a sweep has hit; 0 if it hit something else. */
	int32 GetPieceFromHit(const FHitResult& Hit) const;
	/** The boxes that stop a player, which are no part of the picture: for a trace that must not see them. Null before the first machine. */
	const UPrimitiveComponent* GetBoxes() const;

	/**
	 * The first machine that a ray meets, by the triangles that are drawn: moving parts where they are now, and
	 * ice if it shows. World centimetres. With WidenCm also one that only comes that near to the ray (to at least
	 * half of it: the engine is not exact there), but nothing right beside the eye.
	 */
	bool LookAt(const FVector& Start, const FVector& Direction, double MaxCm, FAAMachineSeen& Out, double WidenCm = 0.0) const;
	/**
	 * Whether a ray that meets none of a machine's triangles goes through its open middle: between the legs of a
	 * store or the columns of a press. That is so if the machine is seen to the left of it and to the right.
	 */
	bool IsAround(int32 PieceId, const FVector& Start, const FVector& Direction, double MaxCm) const;
	/** Whether LookAt can find a machine. If its model came without triangles, one has to go by its boxes. */
	bool HasTriangles(int32 PieceId) const;
	/** The same for all machines that stand there. */
	bool HasAllTriangles() const;
	/** Makes sure that a mesh has its triangles for looking at. In a packaged game they have to be cooked in. False if there are none. */
	static bool PrepareTriangles(UStaticMesh& Mesh);

	virtual void Tick(float DeltaSeconds) override;

	// ---- For tests and measurements ------------------------------------------------------------------

	/** ShowLook without a game that keeps frost and fire: they go on from what is drawn, by so much sim time. SettledSeconds: all of it at once. */
	bool StepMachine(int32 PieceId, const FAAMachineLook& Look, double SimSeconds);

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
	/** The strength, in candela, of the light that a machine's fire gives right now, 0 if it has none, and where it stands and shines to. */
	double GetFireLight(int32 PieceId, FRay* OutShines = nullptr) const;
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
		bool bTriangles = false;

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
		/** All its meshes have their triangles. */
		bool bTriangles = false;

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
		FIntVector Origin = FIntVector::ZeroValue;
		uint8 QuarterTurns = 0;
		double Lift = 0.0;
		FTransform Whole;                         // from the model's space to the world, centimetres
		FVector Middle = FVector::ZeroVector;     // of its size, in the world
		double RadiusCm = 0.0;

		FAAMachineNumbers Numbers;
		FAAMachineNumbers SentNumbers;
		double RunTarget = 0.0;
		double Level = 0.0;
		double LevelTarget = 0.0;
		double Fire = 0.0;                        // how high it stands, for StepMachine
		TOptional<FRay> FireShines;               // where its light stands and shines to; not set: to be found out again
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

	/** LookAt for one machine, no farther than InOutNearest. True if it is there; InOutNearest is then how far. */
	static bool LookAtMachine(const FMachine& Machine, const FVector& Start, const FVector& Along, double WidenCm, double& InOutNearest, FVector& OutNormal);

	FModelSet* GetOrCreateSet(FName ModelName);
	bool CreateMeshSet(FMeshSet& Mesh, const FSoftObjectPath& Path, FName ModelName, const FAAMachinePart* Part);
	void CreateBoxes();

	/** Puts all meshes and boxes of a machine where they belong, at once. */
	void PlaceMachine(FMachine& Machine);
	void SendNumbers(FMachine& Machine);
	void Wake(FMachine& Machine);
	/** One frame of one machine; false if it has nothing more to do. */
	bool TickMachine(FMachine& Machine, double DeltaSeconds, double WorldSeconds, const FEye& Eye);
	/** A fire has changed or moved: its light follows with the next tick. */
	void FiresChanged(const FMachine& Machine);
	/** Where the light of a fire stands and shines to: out of its door, or up from the machine if a wall or another machine is before that. */
	FRay FindFireLight(const FMachine& Machine) const;
	/** Gives the lights to the nearest fires. */
	void UpdateFireLights(const FEye& Eye);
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

	/** The lights of the fires, and the machine each stands at now; 0 for one that is out. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USpotLightComponent>> FireLights;
	TArray<int32> FireLightPieces;
	bool bFiresChanged = false;
	/** There are more fires than lights, so it depends on where the player is which of them have one. */
	bool bFiresShareLights = false;

	/** Models that could not be used, so that each is reported once. */
	TSet<FName> BrokenModels;

	TArray<FTransform> ScratchNow;
	TArray<FTransform> ScratchBefore;
	int32 MovedParts = 0;
	uint64 Ticks = 0;
	double TickMsSum = 0.0;
};
