#include "AAMachineRenderer.h"

#include "AboveAmbient.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"

namespace
{
	/** The numbers per instance that M_Machine reads. */
	constexpr int32 MachineNumberCount = 4;

	/** A part is moved up to this many times its own radius away: there it is about ten pixels wide at 1080p. */
	constexpr double PartSeenFromRadii = 200.0;
	constexpr double PartSeenFromMinCm = 1500.0;
	constexpr double PartSeenFromMaxCm = 12000.0;
	/** Within this distance parts move wherever the player looks: their shadows may be in view. */
	constexpr double MachineAlwaysMovedCm = 1000.0;
	/** Added to half the view's angle, so that nothing at the edge stands still when the view turns. */
	constexpr double MachineViewMarginDegrees = 15.0;

	/** Parts smaller than this cast no shadow of their own: needles and switches. */
	constexpr double PartShadowFromRadiusCm = 12.0;

	/** The least change of heat or frost that anybody sees. */
	constexpr double MachineLookStep = 1.0 / 256.0;
	/** Speeds come from temperatures and drift all the time; a machine follows them in steps of this size. */
	constexpr double MachineSpeedStep = 0.02;
	/** How long an empty store takes to look full. */
	constexpr double MachineSecondsToFill = 2.0;

	/** An instance of no size draws nothing; the renderer leaves it out before it costs anything. */
	FTransform EmptyMachineSlot(const FTransform& Where)
	{
		return FTransform(FQuat::Identity, Where.GetLocation(), FVector::ZeroVector);
	}

	bool IsNewMachineNumber(double Now, double Sent)
	{
		// The two ends are always reached exactly: no hint of frost stays on a machine that has thawed.
		return FMath::Abs(Now - Sent) >= MachineLookStep || (Now != Sent && (Now <= 0.0 || Now >= 1.0));
	}

	bool MachineNumbersNeedSending(const FAAMachineNumbers& Now, const FAAMachineNumbers& Sent)
	{
		return Now.Run != Sent.Run || Now.Phase != Sent.Phase || IsNewMachineNumber(Now.Heat, Sent.Heat) || IsNewMachineNumber(Now.Frost, Sent.Frost);
	}
}

// ---------------------------------------------------------------------------------------------------
// One mesh
// ---------------------------------------------------------------------------------------------------

void AAAMachineRenderer::FMeshSet::Place(int32 Slot, const FTransform& Transform)
{
	Now[Slot] = Transform;
	Sent[Slot] = Transform;
	Changed[Slot] = false;
	Moving[Slot] = false;
	if (bVelocity)
	{
		const TArray<FTransform> One = { Transform };
		Component->BatchUpdateInstancesTransforms(Slot, One, One, /*bWorldSpace*/ false, /*bMarkRenderStateDirty*/ false, /*bTeleport*/ true);
	}
	else
	{
		Component->UpdateInstanceTransform(Slot, Transform, /*bWorldSpace*/ false, /*bMarkRenderStateDirty*/ false, /*bTeleport*/ true);
	}
}

void AAAMachineRenderer::FMeshSet::Move(int32 Slot, const FTransform& Transform)
{
	Now[Slot] = Transform;
	Changed[Slot] = true;
}

void AAAMachineRenderer::FMeshSet::Send(TArray<FTransform>& ScratchNow, TArray<FTransform>& ScratchBefore)
{
	int32 Slot = 0;
	while (Slot < Now.Num())
	{
		if (!Changed[Slot] && !Moving[Slot])
		{
			++Slot;
			continue;
		}
		const int32 First = Slot;
		ScratchNow.Reset();
		ScratchBefore.Reset();
		for (; Slot < Now.Num() && (Changed[Slot] || Moving[Slot]); ++Slot)
		{
			// A part that has only just started, or comes back into view, has no speed yet: the way from
			// where it was last seen would be a streak. One that has stopped is sent once more, without speed.
			const bool bHasSpeed = Changed[Slot] && Moving[Slot];
			ScratchNow.Add(Now[Slot]);
			ScratchBefore.Add(bHasSpeed ? Sent[Slot] : Now[Slot]);
			Sent[Slot] = Now[Slot];
			Moving[Slot] = bVelocity && Changed[Slot];
			Changed[Slot] = false;
		}
		// The component stands at the world's origin and is never moved, so its space is the world's.
		if (bVelocity)
		{
			Component->BatchUpdateInstancesTransforms(First, ScratchNow, ScratchBefore);
		}
		else
		{
			Component->BatchUpdateInstancesTransforms(First, ScratchNow);
		}
	}
}

// ---------------------------------------------------------------------------------------------------
// Set-up
// ---------------------------------------------------------------------------------------------------

AAAMachineRenderer::AAAMachineRenderer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

bool AAAMachineRenderer::IsAvailable()
{
	return FAAMachineModels::Get().IsAvailable();
}

bool AAAMachineRenderer::CreateMeshSet(FMeshSet& Mesh, const FSoftObjectPath& Path, FName ModelName, const FAAMachinePart* Part)
{
	UStaticMesh* StaticMesh = Cast<UStaticMesh>(Path.TryLoad());
	if (StaticMesh == nullptr)
	{
		return false;
	}

	UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(StaticMesh);
	Component->SetNumCustomDataFloats(MachineNumberCount);
	// The dirt and frost of a machine are shifted by a number that Unreal makes from this seed and the slot:
	// with one seed for a model, a part carries on where its body ends.
	Component->InstancingRandomSeed = static_cast<int32>(GetTypeHash(ModelName.ToString()) & 0x7fffffff) | 1;
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetupAttachment(RootComponent);

	if (Part != nullptr)
	{
		// The mesh is modelled about its pivot, so the farthest corner of its box is its reach.
		const FBox Box = StaticMesh->GetBoundingBox();
		const double Radius = FVector(FMath::Max(-Box.Min.X, Box.Max.X), FMath::Max(-Box.Min.Y, Box.Max.Y), FMath::Max(-Box.Min.Z, Box.Max.Z)).Size();
		Mesh.SeenFromCm = FMath::Clamp(Radius * PartSeenFromRadii, PartSeenFromMinCm, PartSeenFromMaxCm);
		Component->SetCastShadow(Radius >= PartShadowFromRadiusCm);
		// Light that bounces does not miss a turning wheel, and following it would cost time every frame.
		Component->bAffectDistanceFieldLighting = false;
		Component->bAffectDynamicIndirectLighting = false;
		if (AAMachineMotion::GoesRound(Part->Motion.Kind))
		{
			Mesh.bVelocity = true;
			Component->SetHasPerInstancePrevTransforms(true);
		}
	}

	Component->RegisterComponent();
	MeshComponents.Add(Component);
	Mesh.Component = Component;
	return true;
}

AAAMachineRenderer::FModelSet* AAAMachineRenderer::GetOrCreateSet(FName ModelName)
{
	for (const TUniquePtr<FModelSet>& Set : Sets)
	{
		if (Set->Model->Name == ModelName)
		{
			return Set.Get();
		}
	}
	const FAAMachineModel* Model = (Models ? *Models : FAAMachineModels::Get()).Find(ModelName);
	if (Model == nullptr || BrokenModels.Contains(ModelName))
	{
		return nullptr;
	}

	TUniquePtr<FModelSet> Set = MakeUnique<FModelSet>();
	Set->Model = Model;
	Set->Parts.SetNum(Model->Parts.Num());
	bool bComplete = CreateMeshSet(Set->Body, Model->Body, ModelName, nullptr);
	for (int32 Index = 0; Index < Model->Parts.Num() && bComplete; ++Index)
	{
		bComplete = CreateMeshSet(Set->Parts[Index], Model->Parts[Index].Mesh, ModelName, &Model->Parts[Index]);
	}
	if (bComplete && Model->HasIce())
	{
		bComplete = CreateMeshSet(Set->Ice, Model->Ice, ModelName, nullptr);
	}
	if (!bComplete)
	{
		BrokenModels.Add(ModelName);
		UE_LOG(LogAboveAmbient, Error, TEXT("AAMachines: a mesh of \"%s\" does not load, so it is not drawn"), *ModelName.ToString());
		Set->ForEachMesh([this](FMeshSet& Mesh)
		{
			if (Mesh.IsValid())
			{
				MeshComponents.Remove(Mesh.Component);
				Mesh.Component->DestroyComponent();
			}
		});
		return nullptr;
	}
	return Sets.Add_GetRef(MoveTemp(Set)).Get();
}

void AAAMachineRenderer::CreateBoxes()
{
	if (Boxes != nullptr)
	{
		return;
	}
	Boxes = NewObject<UInstancedStaticMeshComponent>(this);
	Boxes->SetMobility(EComponentMobility::Movable);
	// The engine's cube: 1 m across, centred on its origin.
	Boxes->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Boxes->SetCollisionProfileName(TEXT("BlockAll"));
	Boxes->SetCanEverAffectNavigation(false);
	Boxes->SetVisibility(false);
	Boxes->SetHiddenInGame(true);
	Boxes->SetCastShadow(false);
	// A removed box is replaced by the last one; BoxPieces does the same.
	Boxes->SetRemoveSwap();
	Boxes->SetupAttachment(RootComponent);
	Boxes->RegisterComponent();
}

// ---------------------------------------------------------------------------------------------------
// Adding, moving, removing
// ---------------------------------------------------------------------------------------------------

bool AAAMachineRenderer::AddMachine(int32 PieceId, FName ModelName, const FIntVector& Origin, uint8 QuarterTurns)
{
	if (PieceId == 0 || Machines.Contains(PieceId))
	{
		return false;
	}
	FModelSet* Set = GetOrCreateSet(ModelName);
	if (Set == nullptr)
	{
		return false;
	}
	CreateBoxes();

	// The first empty slot, or a new one at the end of every component.
	int32 Slot = Set->Slots.Find(0);
	if (Slot == INDEX_NONE)
	{
		Slot = Set->Slots.Add(0);
		Set->ForEachMesh([](FMeshSet& Mesh)
		{
			Mesh.Component->AddInstance(EmptyMachineSlot(FTransform::Identity));
			Mesh.Now.AddDefaulted();
			Mesh.Sent.AddDefaulted();
			Mesh.Changed.Add(false);
			Mesh.Moving.Add(false);
		});
	}
	Set->Slots[Slot] = PieceId;

	TArray<FBox> ModelBoxes;
	AAMachine::GetBoxes(*Set->Model, Origin, QuarterTurns, ModelBoxes);
	for (const FBox& Box : ModelBoxes)
	{
		Boxes->AddInstance(FTransform(FQuat::Identity, Box.GetCenter() * AAMachine::CellCm, Box.GetSize()));
		BoxPieces.Add(PieceId);
	}

	FMachine& Machine = Machines.Add(PieceId);
	Machine.PieceId = PieceId;
	Machine.Set = Set;
	Machine.Slot = Slot;
	Machine.Numbers.Phase = AAFrost::StartRunSeconds(PieceId);
	Machine.Whole = AAMachine::MachineTransform(Origin, Set->Model->Cells, QuarterTurns);
	PlaceMachine(Machine);
	SendNumbers(Machine);
	return true;
}

bool AAAMachineRenderer::MoveMachine(int32 PieceId, const FIntVector& Origin, uint8 QuarterTurns)
{
	FMachine* Machine = Machines.Find(PieceId);
	if (Machine == nullptr)
	{
		return false;
	}
	Machine->Whole = AAMachine::MachineTransform(Origin, Machine->Set->Model->Cells, QuarterTurns);
	PlaceMachine(*Machine);

	TArray<FBox> ModelBoxes;
	AAMachine::GetBoxes(*Machine->Set->Model, Origin, QuarterTurns, ModelBoxes);
	int32 Next = 0;
	for (int32 Index = 0; Index < BoxPieces.Num() && Next < ModelBoxes.Num(); ++Index)
	{
		if (BoxPieces[Index] == PieceId)
		{
			const FBox& Box = ModelBoxes[Next++];
			Boxes->UpdateInstanceTransform(Index, FTransform(FQuat::Identity, Box.GetCenter() * AAMachine::CellCm, Box.GetSize()),
				/*bWorldSpace*/ false, /*bMarkRenderStateDirty*/ false, /*bTeleport*/ true);
		}
	}
	return true;
}

bool AAAMachineRenderer::RemoveMachine(int32 PieceId)
{
	const FMachine* Machine = Machines.Find(PieceId);
	if (Machine == nullptr)
	{
		return false;
	}
	FModelSet& Set = *Machine->Set;
	const int32 Slot = Machine->Slot;
	Set.Slots[Slot] = 0;
	Set.ForEachMesh([Slot](FMeshSet& Mesh)
	{
		Mesh.Place(Slot, EmptyMachineSlot(Mesh.Now[Slot]));
	});
	// Empty slots at the end go. One in the middle stays: closing the gap would give another machine a new
	// slot, and with it other dirt.
	while (Set.Slots.Num() > 0 && Set.Slots.Last() == 0)
	{
		const int32 Last = Set.Slots.Num() - 1;
		Set.Slots.RemoveAt(Last);
		Set.ForEachMesh([Last](FMeshSet& Mesh)
		{
			Mesh.Component->RemoveInstance(Last);
			Mesh.Now.RemoveAt(Last);
			Mesh.Sent.RemoveAt(Last);
			Mesh.Changed.RemoveAt(Last);
			Mesh.Moving.RemoveAt(Last);
		});
	}

	for (int32 Index = BoxPieces.Num() - 1; Index >= 0; --Index)
	{
		if (BoxPieces[Index] == PieceId)
		{
			Boxes->RemoveInstance(Index);
			BoxPieces.RemoveAtSwap(Index);
		}
	}

	Awake.RemoveSwap(PieceId);
	Machines.Remove(PieceId);
	return true;
}

void AAAMachineRenderer::RemoveAllMachines()
{
	for (const TUniquePtr<FModelSet>& Set : Sets)
	{
		Set->Slots.Reset();
		Set->ForEachMesh([](FMeshSet& Mesh)
		{
			Mesh.Component->ClearInstances();
			Mesh.Now.Reset();
			Mesh.Sent.Reset();
			Mesh.Changed.Reset();
			Mesh.Moving.Reset();
		});
	}
	if (Boxes != nullptr)
	{
		Boxes->ClearInstances();
	}
	BoxPieces.Reset();
	Awake.Reset();
	Machines.Reset();
	SetActorTickEnabled(false);
}

void AAAMachineRenderer::PlaceMachine(FMachine& Machine)
{
	FModelSet& Set = *Machine.Set;
	const FBox Size = Set.Model->Size;
	Machine.Middle = Machine.Whole.TransformPosition(Size.GetCenter() * AAMachine::CellCm);
	Machine.RadiusCm = Size.GetExtent().Size() * AAMachine::CellCm;

	const UWorld* World = GetWorld();
	const double RunSeconds = AAMachineMotion::RunSeconds(World ? World->GetTimeSeconds() : 0.0, Machine.Numbers.Run, Machine.Numbers.Phase);
	Set.Body.Place(Machine.Slot, Machine.Whole);
	for (int32 Index = 0; Index < Set.Parts.Num(); ++Index)
	{
		Set.Parts[Index].Place(Machine.Slot, AAMachine::PartTransform(Set.Model->Parts[Index], RunSeconds, Machine.Numbers.Run, Machine.Level) * Machine.Whole);
	}
	Machine.bIce = AAFrost::ShowsIce(Machine.Numbers.Frost);
	if (Set.Ice.IsValid())
	{
		Set.Ice.Place(Machine.Slot, Machine.bIce ? Machine.Whole : EmptyMachineSlot(Machine.Whole));
	}
}

// ---------------------------------------------------------------------------------------------------
// Look
// ---------------------------------------------------------------------------------------------------

bool AAAMachineRenderer::StepMachine(int32 PieceId, const FAAMachineState& State, double SimSeconds)
{
	FMachine* Machine = Machines.Find(PieceId);
	if (Machine == nullptr)
	{
		return false;
	}
	Machine->Numbers.Heat = AAFrost::Glow(State.HearthCelsius);
	Machine->Numbers.Frost = AAFrost::Step(Machine->Numbers.Frost, State.BodyCelsius, SimSeconds);
	// A machine that only just turns still turns: its lamps are lit.
	Machine->RunTarget = State.Speed > 0.0 ? FMath::Clamp(FMath::GridSnap(State.Speed, MachineSpeedStep), MachineSpeedStep, 1.0) : 0.0;
	Machine->LevelTarget = FMath::Clamp(State.Level, 0.0, 1.0);

	if (SimSeconds >= SettledSeconds)
	{
		FAAMachineNumbers Settled = Machine->Numbers;
		const double WorldSeconds = GetWorld()->GetTimeSeconds();
		Settled.Phase = AAMachineMotion::RunSeconds(WorldSeconds, Settled.Run, Settled.Phase) - Machine->RunTarget * WorldSeconds;
		Settled.Run = Machine->RunTarget;
		Machine->Level = Machine->LevelTarget;
		return SetNumbers(PieceId, Settled);
	}

	if (Machine->Numbers.Run != Machine->RunTarget || Machine->Level != Machine->LevelTarget || MachineNumbersNeedSending(Machine->Numbers, Machine->SentNumbers))
	{
		Wake(*Machine);
	}
	return true;
}

bool AAAMachineRenderer::SetNumbers(int32 PieceId, const FAAMachineNumbers& Numbers)
{
	FMachine* Machine = Machines.Find(PieceId);
	if (Machine == nullptr)
	{
		return false;
	}
	Machine->Numbers = Numbers;
	Machine->RunTarget = Numbers.Run;
	PlaceMachine(*Machine);
	SendNumbers(*Machine);
	if (Numbers.Run > 0.0)
	{
		Wake(*Machine);
	}
	return true;
}

bool AAAMachineRenderer::GetNumbers(int32 PieceId, FAAMachineNumbers& OutNumbers) const
{
	const FMachine* Machine = Machines.Find(PieceId);
	if (Machine == nullptr)
	{
		return false;
	}
	OutNumbers = Machine->Numbers;
	return true;
}

bool AAAMachineRenderer::SetLevel(int32 PieceId, double Level)
{
	FMachine* Machine = Machines.Find(PieceId);
	if (Machine == nullptr)
	{
		return false;
	}
	Machine->Level = Machine->LevelTarget = FMath::Clamp(Level, 0.0, 1.0);
	PlaceMachine(*Machine);
	return true;
}

void AAAMachineRenderer::SendNumbers(FMachine& Machine)
{
	const float Values[MachineNumberCount] = {
		static_cast<float>(Machine.Numbers.Heat), static_cast<float>(Machine.Numbers.Frost),
		static_cast<float>(Machine.Numbers.Run), static_cast<float>(Machine.Numbers.Phase),
	};
	const int32 Slot = Machine.Slot;
	Machine.Set->ForEachMesh([Slot, &Values](FMeshSet& Mesh)
	{
		Mesh.Component->SetCustomData(Slot, MakeArrayView(Values, MachineNumberCount));
	});
	Machine.SentNumbers = Machine.Numbers;

	const bool bIce = AAFrost::ShowsIce(Machine.Numbers.Frost);
	if (bIce != Machine.bIce)
	{
		Machine.bIce = bIce;
		if (Machine.Set->Ice.IsValid())
		{
			Machine.Set->Ice.Place(Slot, bIce ? Machine.Whole : EmptyMachineSlot(Machine.Whole));
		}
	}
}

int32 AAAMachineRenderer::GetPieceFromHit(const FHitResult& Hit) const
{
	return Boxes != nullptr && Hit.GetComponent() == Boxes && BoxPieces.IsValidIndex(Hit.Item) ? BoxPieces[Hit.Item] : 0;
}

// ---------------------------------------------------------------------------------------------------
// Every frame
// ---------------------------------------------------------------------------------------------------

void AAAMachineRenderer::Wake(FMachine& Machine)
{
	if (!Machine.bAwake)
	{
		Machine.bAwake = true;
		Awake.Add(Machine.PieceId);
		SetActorTickEnabled(true);
	}
}

AAAMachineRenderer::FEye AAAMachineRenderer::FindEye() const
{
	FEye Eye;
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (Controller != nullptr && Controller->PlayerCameraManager != nullptr)
	{
		FRotator Rotation;
		Controller->GetPlayerViewPoint(Eye.Location, Rotation);
		Eye.Forward = Rotation.Vector();
		// Half the angle from corner to corner of a 16:9 view, which is wider than from side to side.
		const double Side = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Controller->PlayerCameraManager->GetFOVAngle(), 5.0f, 170.0f) * 0.5));
		const double Corner = FMath::Atan(Side * 1.1474);
		Eye.CosHalfAngle = FMath::Cos(FMath::Min(Corner + FMath::DegreesToRadians(MachineViewMarginDegrees), UE_DOUBLE_PI));
		Eye.bValid = true;
	}
	return Eye;
}

bool AAAMachineRenderer::TickMachine(FMachine& Machine, double DeltaSeconds, double WorldSeconds, const FEye& Eye)
{
	// Up to speed, or down. The seconds it has run go on without a jump, whatever the speed does.
	FAAMachineNumbers& Numbers = Machine.Numbers;
	const double RunBefore = Numbers.Run;
	const double RunSecondsBefore = AAMachineMotion::RunSeconds(WorldSeconds - DeltaSeconds, RunBefore, Numbers.Phase);
	if (RunBefore != Machine.RunTarget)
	{
		Numbers.Run = AAFrost::StepRun(RunBefore, Machine.RunTarget, DeltaSeconds);
		Numbers.Phase = RunSecondsBefore + 0.5 * (RunBefore + Numbers.Run) * DeltaSeconds - Numbers.Run * WorldSeconds;
	}
	const double LevelBefore = Machine.Level;
	Machine.Level = FMath::FInterpConstantTo(LevelBefore, Machine.LevelTarget, DeltaSeconds, 1.0 / MachineSecondsToFill);
	if (MachineNumbersNeedSending(Numbers, Machine.SentNumbers))
	{
		SendNumbers(Machine);
	}

	// Can anybody see its parts move?
	const bool bRunChanged = Numbers.Run != RunBefore;
	const bool bLevelChanged = Machine.Level != LevelBefore;
	const bool bGoesRound = Numbers.Run > 0.0 || bRunChanged;
	double DistanceCm = 0.0;
	bool bInView = true;
	if (Eye.bValid)
	{
		const FVector To = Machine.Middle - Eye.Location;
		const double Length = To.Size();
		DistanceCm = FMath::Max(0.0, Length - Machine.RadiusCm);
		bInView = DistanceCm < MachineAlwaysMovedCm || (To | Eye.Forward) >= Eye.CosHalfAngle * Length - Machine.RadiusCm;
	}

	const double RunSeconds = AAMachineMotion::RunSeconds(WorldSeconds, Numbers.Run, Numbers.Phase);
	FModelSet& Set = *Machine.Set;
	for (int32 Index = 0; Index < Set.Parts.Num(); ++Index)
	{
		FMeshSet& Mesh = Set.Parts[Index];
		const FAAMachinePart& Part = Set.Model->Parts[Index];
		// What the game sets moves seldom, so it moves wherever it is. What goes round, only where it is seen.
		const bool bMoves = AAMachineMotion::GoesRound(Part.Motion.Kind) ? bGoesRound && bInView && DistanceCm < Mesh.SeenFromCm
			: Part.Motion.Kind == EAAMotionKind::Level ? bLevelChanged
			: Part.Motion.Kind != EAAMotionKind::Run && bRunChanged;
		if (bMoves)
		{
			Mesh.Move(Machine.Slot, AAMachine::PartTransform(Part, RunSeconds, Numbers.Run, Machine.Level) * Machine.Whole);
			if (Part.Motion.Kind == EAAMotionKind::Loop)
			{
				// It begins again without anybody seeing it, so the motion blur must not see it either.
				Mesh.Sent[Machine.Slot] = AAMachine::PartTransformBefore(Part, RunSecondsBefore, RunSeconds) * Machine.Whole;
			}
			++MovedParts;
		}
	}
	return Numbers.Run > 0.0 || Numbers.Run != Machine.RunTarget || Machine.Level != Machine.LevelTarget;
}

void AAAMachineRenderer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const uint64 Start = FPlatformTime::Cycles64();
	MovedParts = 0;

	const double WorldSeconds = GetWorld()->GetTimeSeconds();
	const FEye Eye = FindEye();
	for (int32 Index = Awake.Num() - 1; Index >= 0; --Index)
	{
		FMachine& Machine = Machines.FindChecked(Awake[Index]);
		if (!TickMachine(Machine, DeltaSeconds, WorldSeconds, Eye))
		{
			Machine.bAwake = false;
			Awake.RemoveAtSwap(Index);
		}
	}

	bool bStillMoving = false;
	for (const TUniquePtr<FModelSet>& Set : Sets)
	{
		for (FMeshSet& Mesh : Set->Parts)
		{
			Mesh.Send(ScratchNow, ScratchBefore);
			bStillMoving |= Mesh.Moving.Contains(true);
		}
	}
	// One more frame after the last part has stopped, to take its speed away.
	if (Awake.Num() == 0 && !bStillMoving)
	{
		SetActorTickEnabled(false);
	}

	++Ticks;
	TickMsSum += FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start);
}

// ---------------------------------------------------------------------------------------------------
// For tests and measurements
// ---------------------------------------------------------------------------------------------------

void AAAMachineRenderer::GetDrawnMeshes(int32 PieceId, TArray<FAAMachineMesh>& OutMeshes) const
{
	OutMeshes.Reset();
	const FMachine* Machine = Machines.Find(PieceId);
	if (Machine == nullptr)
	{
		return;
	}
	const int32 Slot = Machine->Slot;
	Machine->Set->ForEachMesh([Slot, &OutMeshes](const FMeshSet& Mesh)
	{
		FTransform Transform;
		if (Mesh.Component->GetInstanceTransform(Slot, Transform, /*bWorldSpace*/ true) && !Transform.GetScale3D().IsNearlyZero())
		{
			OutMeshes.Add({ FSoftObjectPath(Mesh.Component->GetStaticMesh()), Transform });
		}
	});
}

bool AAAMachineRenderer::GetDrawnNumbers(int32 PieceId, int32 MeshIndex, float (&OutNumbers)[4]) const
{
	const FMachine* Machine = Machines.Find(PieceId);
	if (Machine == nullptr || MeshIndex < 0 || MeshIndex > Machine->Set->Parts.Num())
	{
		return false;
	}
	const FMeshSet& Mesh = MeshIndex == 0 ? Machine->Set->Body : Machine->Set->Parts[MeshIndex - 1];
	const int32 First = Machine->Slot * MachineNumberCount;
	if (!Mesh.Component->PerInstanceSMCustomData.IsValidIndex(First + MachineNumberCount - 1))
	{
		return false;
	}
	for (int32 Index = 0; Index < MachineNumberCount; ++Index)
	{
		OutNumbers[Index] = Mesh.Component->PerInstanceSMCustomData[First + Index];
	}
	return true;
}

int32 AAAMachineRenderer::CountInstances(bool bDrawn) const
{
	int32 Count = 0;
	for (const TUniquePtr<FModelSet>& Set : Sets)
	{
		Set->ForEachMesh([&Count, bDrawn](const FMeshSet& Mesh)
		{
			for (int32 Slot = 0; Slot < Mesh.Component->GetInstanceCount(); ++Slot)
			{
				FTransform Transform;
				Mesh.Component->GetInstanceTransform(Slot, Transform);
				Count += Transform.GetScale3D().IsNearlyZero() != bDrawn ? 1 : 0;
			}
		});
	}
	return Count;
}

void AAAMachineRenderer::ResetStats()
{
	Ticks = 0;
	TickMsSum = 0.0;
}
