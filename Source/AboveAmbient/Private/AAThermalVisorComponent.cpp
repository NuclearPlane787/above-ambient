#include "AAThermalVisorComponent.h"

#include "AAGameSettings.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAPlayerCharacter.h"
#include "Camera/CameraComponent.h"
#include "Engine/VolumeTexture.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "RHICommandList.h"
#include "RenderingThread.h"
#include "TextureResource.h"

namespace
{
	constexpr int32 ChunkCells = UAAHeatBridgeSubsystem::ChunkCells;
	constexpr int32 CellsPerChunk = UAAHeatBridgeSubsystem::CellsPerChunk;

	/**
	 * A chunk is uploaded again when one of its cells has moved this far from what the texture holds.
	 * The palette's steps are 0.35 K wide.
	 */
	constexpr float ChangeThresholdKelvin = 0.02f;

	/** Game-thread milliseconds per frame the visor may spend reading the sim: while it shows, and while it is off (so it is not stale when switched on). */
	constexpr double BudgetMsOn = 1.5;
	constexpr double BudgetMsOff = 0.4;

	// Inferno, ten evenly spaced stops, as display (sRGB) colours. The same numbers are in the
	// visor material (Tools/harness/make_materials.py).
	const FLinearColor InfernoStops[UAAThermalVisorComponent::NumPaletteStops] = {
		FLinearColor(0.000f, 0.000f, 0.016f), FLinearColor(0.106f, 0.047f, 0.259f), FLinearColor(0.294f, 0.047f, 0.420f),
		FLinearColor(0.471f, 0.110f, 0.427f), FLinearColor(0.647f, 0.173f, 0.376f), FLinearColor(0.812f, 0.267f, 0.275f),
		FLinearColor(0.929f, 0.412f, 0.145f), FLinearColor(0.984f, 0.604f, 0.024f), FLinearColor(0.969f, 0.816f, 0.235f),
		FLinearColor(0.988f, 1.000f, 0.643f) };
}

UAAThermalVisorComponent::UAAThermalVisorComponent()
{
	// Ticks to keep the texture fresh: drawing, not simulation.
	PrimaryComponentTick.bCanEverTick = true;
}

FLinearColor UAAThermalVisorComponent::PaletteDisplayColor(double T)
{
	const double Scaled = FMath::Clamp(T, 0.0, 1.0) * (NumPaletteStops - 1);
	const int32 Index = FMath::Min(FMath::FloorToInt32(Scaled), NumPaletteStops - 2);
	const float Alpha = static_cast<float>(Scaled - Index);
	const FLinearColor& A = InfernoStops[Index];
	const FLinearColor& B = InfernoStops[Index + 1];
	return FLinearColor(FMath::Lerp(A.R, B.R, Alpha), FMath::Lerp(A.G, B.G, Alpha), FMath::Lerp(A.B, B.B, Alpha), 1.0f);
}

double UAAThermalVisorComponent::ScaleOfCelsius(double Celsius)
{
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	const double Range = FMath::Max(0.001, static_cast<double>(Settings.VisorMaxCelsius) - Settings.VisorMinCelsius);
	return FMath::Clamp((Celsius - Settings.VisorMinCelsius) / Range, 0.0, 1.0);
}

namespace
{
	/** Place of a grid cell among the uploaded values, or -1 outside the sim box. */
	int32 IndexOfCell(const FIntVector& GridCell)
	{
		const FAAGridBox Box = UAAHeatBridgeSubsystem::GetSimBox();
		if (!Box.ContainsCell(GridCell))
		{
			return -1;
		}
		const FIntVector Local = GridCell - Box.Min;
		const FIntVector Chunk(Local.X / ChunkCells, Local.Y / ChunkCells, Local.Z / ChunkCells);
		const FIntVector In = Local - Chunk * ChunkCells;
		const FIntVector Count = UAAHeatBridgeSubsystem::GetChunkCount();
		return CellsPerChunk * (Chunk.X + Count.X * (Chunk.Y + Count.Y * Chunk.Z)) + In.X + ChunkCells * (In.Y + ChunkCells * In.Z);
	}
}

double UAAThermalVisorComponent::GetShownCelsius(const FIntVector& GridCell, int32 Axis) const
{
	const int32 Index = IndexOfCell(GridCell);
	if (Uploaded.IsValidIndex(Index) && Uploaded[Index].W > 0.0f)
	{
		const FVector4f& Cell = Uploaded[Index];
		const bool bMachineItself = Axis < 0 && UAAHeatBridgeSubsystem::IsMachineZone(FMath::FloorToInt32(Cell.W));
		return (bMachineItself ? FMath::Frac(Cell.W) * UAAHeatBridgeSubsystem::KelvinPerZone : Cell[FMath::Clamp(Axis, 0, 2)]) - 273.15;
	}
	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	return Heat ? Heat->GetAmbientCelsius() : 0.0;
}

int32 UAAThermalVisorComponent::GetShownZone(const FIntVector& GridCell) const
{
	const int32 Index = IndexOfCell(GridCell);
	return Uploaded.IsValidIndex(Index) ? FMath::FloorToInt32(Uploaded[Index].W) : 0;
}

void UAAThermalVisorComponent::SetVisorEnabled(bool bEnabled)
{
	bVisorEnabled = bEnabled;
	if (bEnabled)
	{
		EnsureResources();
		AttachToCamera();
	}
	ApplyBlendWeight();
}

void UAAThermalVisorComponent::EnsureResources()
{
	const FIntVector Count = UAAHeatBridgeSubsystem::GetChunkCount();
	const int32 Chunks = Count.X * Count.Y * Count.Z;
	if (Uploaded.Num() == 0)
	{
		// 0 K and outdoors, as the texture is made; no chunk has revision 0, so the first round copies them all.
		Uploaded.Init(FVector4f(0.0f, 0.0f, 0.0f, 0.0f), Chunks * CellsPerChunk);
		Revisions.Init(0, Chunks);
		Scratch.SetNumZeroed(CellsPerChunk);
	}

	if (VolumeTexture == nullptr)
	{
		// Four 32-bit floats per sim cell: three times kelvin, and the zone. 8 MB. The material reads single
		// texels: no filter.
		VolumeTexture = UVolumeTexture::CreateTransient(Count.X * ChunkCells, Count.Y * ChunkCells, Count.Z * ChunkCells, PF_A32B32G32R32F);
		if (VolumeTexture)
		{
			VolumeTexture->SRGB = false;
			VolumeTexture->Filter = TF_Nearest;
			VolumeTexture->NeverStream = true;
			FTexture2DMipMap& Mip = VolumeTexture->GetPlatformData()->Mips[0];
			void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
			FMemory::Memzero(Data, sizeof(FVector4f) * Uploaded.Num());
			Mip.BulkData.Unlock();
			VolumeTexture->UpdateResource();
		}
	}

	if (VisorMaterial == nullptr)
	{
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_AA_ThermalVisor.M_AA_ThermalVisor"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			const UAAGameSettings& Settings = UAAGameSettings::Get();
			const FAAGridBox Box = UAAHeatBridgeSubsystem::GetSimBox();
			const FVector Min = AABuild::GridToWorld(FVector(Box.Min));
			const FVector Size = AABuild::GridToWorld(FVector(Box.Max - Box.Min));
			VisorMaterial = UMaterialInstanceDynamic::Create(Base, this);
			VisorMaterial->SetTextureParameterValue(TEXT("HeatVolume"), VolumeTexture);
			VisorMaterial->SetVectorParameterValue(TEXT("BoxMin"), FLinearColor(Min.X, Min.Y, Min.Z, 0.0f));
			VisorMaterial->SetVectorParameterValue(TEXT("BoxSize"), FLinearColor(Size.X, Size.Y, Size.Z, 0.0f));
			VisorMaterial->SetScalarParameterValue(TEXT("CellSize"), static_cast<float>(AABuild::CellCm));
			VisorMaterial->SetScalarParameterValue(TEXT("MinKelvin"), Settings.VisorMinCelsius + 273.15f);
			VisorMaterial->SetScalarParameterValue(TEXT("MaxKelvin"), Settings.VisorMaxCelsius + 273.15f);
		}
	}
}

void UAAThermalVisorComponent::AttachToCamera()
{
	const AController* Controller = Cast<AController>(GetOwner());
	const AAAPlayerCharacter* Player = Controller ? Controller->GetPawn<AAAPlayerCharacter>() : Cast<AAAPlayerCharacter>(GetOwner());
	UCameraComponent* Wanted = Player ? Player->GetFirstPersonCamera() : nullptr;
	if (Wanted == Camera.Get() || VisorMaterial == nullptr)
	{
		return;
	}
	if (UCameraComponent* Old = Camera.Get())
	{
		Old->PostProcessSettings.RemoveBlendable(VisorMaterial);
	}
	Camera = Wanted;
	ApplyBlendWeight();
}

void UAAThermalVisorComponent::ApplyBlendWeight()
{
	UCameraComponent* Target = Camera.Get();
	if (Target == nullptr || VisorMaterial == nullptr)
	{
		return;
	}
	// The material is on the camera only while the visor is on, so it costs nothing while off.
	Target->PostProcessSettings.RemoveBlendable(VisorMaterial);
	if (bVisorEnabled)
	{
		Target->PostProcessSettings.AddBlendable(VisorMaterial, 1.0f);
	}
}

void UAAThermalVisorComponent::RefreshChunk(const UAAHeatBridgeSubsystem& Heat, const FIntVector& Chunk)
{
	if (!Heat.CopyChunk(Chunk, Scratch))
	{
		return;
	}
	++PassCopied;
	++Stats.ChunksCopied;

	// Outdoors the material shows the clock's temperature, whatever was uploaded: only the rest can look different.
	const FIntVector Count = UAAHeatBridgeSubsystem::GetChunkCount();
	FVector4f* Held = Uploaded.GetData() + CellsPerChunk * (Chunk.X + Count.X * (Chunk.Y + Count.Y * Chunk.Z));
	bool bDifferent = false;
	for (int32 Index = 0; Index < CellsPerChunk && !bDifferent; ++Index)
	{
		const FVector4f& Old = Held[Index];
		const FVector4f& New = Scratch[Index];
		// W is the zone and, in what it has beyond that, a machine's temperature, in steps of an eighth of a kelvin.
		bDifferent = Old.W != New.W || (New.W > 0.0f && (FMath::Abs(Old.X - New.X) > ChangeThresholdKelvin
			|| FMath::Abs(Old.Y - New.Y) > ChangeThresholdKelvin || FMath::Abs(Old.Z - New.Z) > ChangeThresholdKelvin));
	}
	if (!bDifferent)
	{
		return;
	}
	FMemory::Memcpy(Held, Scratch.GetData(), sizeof(FVector4f) * CellsPerChunk);
	++PassUploaded;
	++Stats.ChunksUploaded;

	FTextureResource* Resource = VolumeTexture ? VolumeTexture->GetResource() : nullptr;
	if (Resource == nullptr || !FApp::CanEverRender())
	{
		return;  // headless: the values above are still kept, so tests can check them
	}
	const FUpdateTextureRegion3D Region(Chunk.X * ChunkCells, Chunk.Y * ChunkCells, Chunk.Z * ChunkCells, 0, 0, 0, ChunkCells, ChunkCells, ChunkCells);
	ENQUEUE_RENDER_COMMAND(AAVisorUploadChunk)(
		[Resource, Region, Block = TArray<FVector4f>(Held, CellsPerChunk)](FRHICommandListImmediate& RHICmdList)
		{
			if (FRHITexture* Texture = Resource->GetTexture3DRHI())
			{
				RHICmdList.UpdateTexture3D(Texture, 0, Region, ChunkCells * sizeof(FVector4f), ChunkCells * ChunkCells * sizeof(FVector4f),
					reinterpret_cast<const uint8*>(Block.GetData()));
			}
		});
}

bool UAAThermalVisorComponent::UpdateTexture(double BudgetMs)
{
	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (Heat == nullptr || !Heat->IsReady())
	{
		return false;
	}
	EnsureResources();

	// A new round starts when something has happened in the sim since the last one began.
	if (!bPassActive)
	{
		if (Heat->GetStateNumber() == StateAtLastPass)
		{
			return false;
		}
		StateAtLastPass = Heat->GetStateNumber();
		bPassActive = true;
		PassChunk = 0;
		PassCopied = 0;
		PassUploaded = 0;
		PassMs = 0.0;
		PassFrames = 0;
	}

	// Count cap: at most one round per call. Time cap: the budget (one chunk is always looked at).
	const double Start = FPlatformTime::Seconds();
	const FIntVector Count = UAAHeatBridgeSubsystem::GetChunkCount();
	do
	{
		const FIntVector Chunk(PassChunk % Count.X, (PassChunk / Count.X) % Count.Y, PassChunk / (Count.X * Count.Y));
		const uint32 Revision = Heat->GetChunkRevision(Chunk);
		if (Revision != Revisions[PassChunk])
		{
			Revisions[PassChunk] = Revision;
			RefreshChunk(*Heat, Chunk);
		}
		++PassChunk;
	}
	while (PassChunk < Revisions.Num() && (FPlatformTime::Seconds() - Start) * 1000.0 < BudgetMs);
	const bool bFinished = PassChunk >= Revisions.Num();

	const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
	PassMs += Ms;
	++PassFrames;
	Stats.MaxFrameMs = FMath::Max(Stats.MaxFrameMs, Ms);
	TotalFrameMs += Ms;
	++FramesWithWork;
	Stats.MeanFrameMs = TotalFrameMs / static_cast<double>(FramesWithWork);

	if (bFinished)
	{
		bPassActive = false;
		++Stats.Passes;
		Stats.LastPassCopied = PassCopied;
		Stats.LastPassChunks = PassUploaded;
		Stats.LastPassMs = PassMs;
		Stats.LastPassFrames = PassFrames;
	}
	return bFinished;
}

void UAAThermalVisorComponent::UpdateTextureNow(int32 MaxPasses)
{
	// A round in progress may have passed some chunks before the sim's last step: finish it, then run a
	// fresh one. Caps: MaxPasses rounds, each at most one call per chunk.
	for (int32 Pass = 0; Pass < FMath::Clamp(MaxPasses, 1, 8); ++Pass)
	{
		if (!bPassActive)
		{
			StateAtLastPass = 0;  // force a new round even if nothing has happened
		}
		for (int32 Call = 0; Call < FMath::Max(1, Revisions.Num()) && !UpdateTexture(1000.0); ++Call)
		{
		}
	}
}

void UAAThermalVisorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateTexture(bVisorEnabled ? BudgetMsOn : BudgetMsOff);

	if (bVisorEnabled)
	{
		AttachToCamera();
		if (VisorMaterial)
		{
			if (const UAAHeatBridgeSubsystem* Heat = GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>())
			{
				// Everything outdoors, the sky included, shows the clock's temperature.
				VisorMaterial->SetScalarParameterValue(TEXT("AmbientKelvin"), static_cast<float>(Heat->GetAmbientCelsius() + 273.15));
			}
		}
	}
}

void UAAThermalVisorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UCameraComponent* Target = Camera.Get())
	{
		if (VisorMaterial)
		{
			Target->PostProcessSettings.RemoveBlendable(VisorMaterial);
		}
	}
	Super::EndPlay(EndPlayReason);
}
