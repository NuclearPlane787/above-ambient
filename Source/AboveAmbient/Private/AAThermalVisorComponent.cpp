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
	// The sim box in cells; must match UAAHeatBridgeSubsystem::GetSimBox (checked in EnsureResources).
	constexpr int32 VisorSizeX = 128;
	constexpr int32 VisorSizeY = 128;
	constexpr int32 VisorSizeZ = 32;
	constexpr int32 VisorChunkCells = 16;
	constexpr int32 VisorChunksX = VisorSizeX / VisorChunkCells;
	constexpr int32 VisorChunksY = VisorSizeY / VisorChunkCells;
	constexpr int32 VisorChunksZ = VisorSizeZ / VisorChunkCells;
	constexpr int32 VisorLayerCells = VisorSizeX * VisorSizeY;

	/** A chunk is uploaded again when one of its cells has moved this far from what the texture holds. The palette's steps are 0.35 K wide. */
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

int32 UAAThermalVisorComponent::IndexOfCell(const FIntVector& GridCell)
{
	const FAAGridBox Box = UAAHeatBridgeSubsystem::GetSimBox();
	if (!Box.ContainsCell(GridCell))
	{
		return -1;
	}
	const FIntVector Local = GridCell - Box.Min;
	return Local.X + VisorSizeX * (Local.Y + VisorSizeY * Local.Z);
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
	if (Uploaded.Num() == 0)
	{
		const FAAGridBox Box = UAAHeatBridgeSubsystem::GetSimBox();
		check(Box.Max.X - Box.Min.X == VisorSizeX && Box.Max.Y - Box.Min.Y == VisorSizeY && Box.Max.Z - Box.Min.Z == VisorSizeZ);
		// 0 K everywhere: the first pass finds every chunk changed and uploads it.
		Uploaded.Init(0.0f, VisorLayerCells * VisorSizeZ);
		Latest.Init(0.0f, VisorLayerCells * VisorSizeZ);
		DirtyChunks.Init(false, VisorChunksX * VisorChunksY * VisorChunksZ);
	}

	if (VolumeTexture == nullptr)
	{
		// One 32-bit float per sim cell, in kelvin. 2 MB.
		VolumeTexture = UVolumeTexture::CreateTransient(VisorSizeX, VisorSizeY, VisorSizeZ, PF_R32_FLOAT);
		if (VolumeTexture)
		{
			VolumeTexture->SRGB = false;
			VolumeTexture->Filter = TF_Bilinear;
			VolumeTexture->NeverStream = true;
			FTexture2DMipMap& Mip = VolumeTexture->GetPlatformData()->Mips[0];
			float* Data = static_cast<float*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
			FMemory::Memzero(Data, sizeof(float) * VisorLayerCells * VisorSizeZ);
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

void UAAThermalVisorComponent::UploadChunk(int32 ChunkX, int32 ChunkY, int32 ChunkZ)
{
	// Copy the chunk from Latest into Uploaded, and the same values into a block for the GPU.
	TArray<float> Block;
	Block.SetNumUninitialized(VisorChunkCells * VisorChunkCells * VisorChunkCells);
	float* Out = Block.GetData();
	for (int32 Z = 0; Z < VisorChunkCells; ++Z)
	{
		for (int32 Y = 0; Y < VisorChunkCells; ++Y)
		{
			const int32 Row = ChunkX * VisorChunkCells + VisorSizeX * ((ChunkY * VisorChunkCells + Y) + VisorSizeY * (ChunkZ * VisorChunkCells + Z));
			FMemory::Memcpy(Uploaded.GetData() + Row, Latest.GetData() + Row, sizeof(float) * VisorChunkCells);
			FMemory::Memcpy(Out, Latest.GetData() + Row, sizeof(float) * VisorChunkCells);
			Out += VisorChunkCells;
		}
	}
	++PassChunks;
	++Stats.ChunksUploaded;

	FTextureResource* Resource = VolumeTexture ? VolumeTexture->GetResource() : nullptr;
	if (Resource == nullptr || !FApp::CanEverRender())
	{
		return;  // headless: the values above are still kept, so tests can check them
	}
	const FUpdateTextureRegion3D Region(ChunkX * VisorChunkCells, ChunkY * VisorChunkCells, ChunkZ * VisorChunkCells, 0, 0, 0, VisorChunkCells, VisorChunkCells, VisorChunkCells);
	ENQUEUE_RENDER_COMMAND(AAVisorUploadChunk)(
		[Resource, Region, Block = MoveTemp(Block)](FRHICommandListImmediate& RHICmdList)
		{
			if (FRHITexture* Texture = Resource->GetTexture3DRHI())
			{
				RHICmdList.UpdateTexture3D(Texture, 0, Region, VisorChunkCells * sizeof(float), VisorChunkCells * VisorChunkCells * sizeof(float),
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

	// A new pass starts when the sim has stepped since the last one began.
	if (!bPassActive)
	{
		if (Heat->GetStepCount() == SimStepAtLastPass)
		{
			return false;
		}
		SimStepAtLastPass = Heat->GetStepCount();
		bPassActive = true;
		PassLayer = 0;
		PassChunks = 0;
		PassMs = 0.0;
		PassFrames = 0;
		DirtyChunks.Init(false, VisorChunksX * VisorChunksY * VisorChunksZ);
	}

	const double Start = FPlatformTime::Seconds();
	const FAAGridBox Box = UAAHeatBridgeSubsystem::GetSimBox();
	bool bFinished = false;
	// Count cap: at most one whole pass per call. Time cap: the budget (one layer is always read).
	for (int32 Guard = 0; Guard < VisorSizeZ; ++Guard)
	{
		// Read one horizontal layer and note which chunks of it changed.
		Heat->CopyLayerKelvin(Box.Min.Z + PassLayer, LayerScratch);
		if (LayerScratch.Num() == VisorLayerCells)
		{
			float* LatestLayer = Latest.GetData() + VisorLayerCells * PassLayer;
			const float* UploadedLayer = Uploaded.GetData() + VisorLayerCells * PassLayer;
			FMemory::Memcpy(LatestLayer, LayerScratch.GetData(), sizeof(float) * VisorLayerCells);
			const int32 ChunkZ = PassLayer / VisorChunkCells;
			for (int32 ChunkY = 0; ChunkY < VisorChunksY; ++ChunkY)
			{
				for (int32 ChunkX = 0; ChunkX < VisorChunksX; ++ChunkX)
				{
					const int32 ChunkIndex = ChunkX + VisorChunksX * (ChunkY + VisorChunksY * ChunkZ);
					if (DirtyChunks[ChunkIndex])
					{
						continue;
					}
					bool bChanged = false;
					for (int32 Y = 0; Y < VisorChunkCells && !bChanged; ++Y)
					{
						const int32 Row = ChunkX * VisorChunkCells + VisorSizeX * (ChunkY * VisorChunkCells + Y);
						for (int32 X = 0; X < VisorChunkCells; ++X)
						{
							if (FMath::Abs(LatestLayer[Row + X] - UploadedLayer[Row + X]) > ChangeThresholdKelvin)
							{
								bChanged = true;
								break;
							}
						}
					}
					if (bChanged)
					{
						DirtyChunks[ChunkIndex] = true;
					}
				}
			}
		}
		++PassLayer;

		// A slab of chunks is complete: upload the ones that changed.
		if (PassLayer % VisorChunkCells == 0)
		{
			const int32 ChunkZ = PassLayer / VisorChunkCells - 1;
			for (int32 ChunkY = 0; ChunkY < VisorChunksY; ++ChunkY)
			{
				for (int32 ChunkX = 0; ChunkX < VisorChunksX; ++ChunkX)
				{
					if (DirtyChunks[ChunkX + VisorChunksX * (ChunkY + VisorChunksY * ChunkZ)])
					{
						UploadChunk(ChunkX, ChunkY, ChunkZ);
					}
				}
			}
		}
		if (PassLayer >= VisorSizeZ)
		{
			bFinished = true;
			break;
		}
		if ((FPlatformTime::Seconds() - Start) * 1000.0 >= BudgetMs)
		{
			break;
		}
	}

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
		Stats.LastPassChunks = PassChunks;
		Stats.LastPassMs = PassMs;
		Stats.LastPassFrames = PassFrames;
	}
	return bFinished;
}

void UAAThermalVisorComponent::UpdateTextureNow(int32 MaxPasses)
{
	// A pass in progress may have read some layers before the sim's last step: finish it, then run
	// a fresh one. Caps: MaxPasses passes, each at most one call per layer.
	for (int32 Pass = 0; Pass < FMath::Clamp(MaxPasses, 1, 8); ++Pass)
	{
		if (!bPassActive)
		{
			SimStepAtLastPass = MAX_uint64;  // force a new pass even if the sim has not stepped
		}
		for (int32 Call = 0; Call < VisorSizeZ && !UpdateTexture(1000.0); ++Call)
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
				// Everything outside the sim box, the sky included, shows at the ambient temperature.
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
