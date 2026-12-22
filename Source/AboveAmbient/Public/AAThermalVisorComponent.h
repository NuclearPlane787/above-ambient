#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AAThermalVisorComponent.generated.h"

class UCameraComponent;
class UMaterialInstanceDynamic;
class UVolumeTexture;

/** Numbers about the visor's texture updates, for tests and the report. Wall-clock milliseconds. */
struct FAAVisorStats
{
	uint64 Passes = 0;               // complete read-and-upload passes over the sim box
	int32 LastPassChunks = 0;        // chunks uploaded by the last complete pass (of 128)
	uint64 ChunksUploaded = 0;       // chunks uploaded since the start
	double LastPassMs = 0.0;         // game-thread time of the last pass, summed over its frames
	int32 LastPassFrames = 0;        // frames the last pass was spread over
	double MaxFrameMs = 0.0;         // the most game-thread time one frame spent on the visor
	double MeanFrameMs = 0.0;        // mean over the frames that did any work
};

/**
 * The thermal visor (key V): a thermal-camera view in which every surface is coloured by the heat
 * sim's temperature.
 *
 * How it works: the sim box (128 x 128 x 32 cells) is kept in a volume texture of kelvin values.
 * The component reads the sim through the heat bridge a few layers per frame, within a time budget,
 * and uploads only the 16 x 16 x 16 chunks whose temperatures changed. A post-process material on
 * the player's camera (Content/Materials/M_AA_ThermalVisor) colours each pixel from the texture at
 * that pixel's world position, with the inferno palette from VisorMinCelsius to VisorMaxCelsius
 * (-30 to 60 by default). The HUD draws the legend.
 */
UCLASS()
class ABOVEAMBIENT_API UAAThermalVisorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAAThermalVisorComponent();

	void Toggle() { SetVisorEnabled(!bVisorEnabled); }
	void SetVisorEnabled(bool bEnabled);
	bool IsVisorEnabled() const { return bVisorEnabled; }

	/** Palette: inferno, ten stops. T is 0 (coldest) to 1 (hottest). Returned as a display (sRGB) colour, 0 to 1 per channel. */
	static FLinearColor PaletteDisplayColor(double T);
	static constexpr int32 NumPaletteStops = 10;
	/** Where a temperature sits on the scale: 0 at VisorMinCelsius, 1 at VisorMaxCelsius, clamped. */
	static double ScaleOfCelsius(double Celsius);

	/**
	 * Does up to BudgetMs of update work now: reads layers of the sim and uploads changed chunks.
	 * TickComponent calls it every frame. Returns true if this call finished a pass.
	 */
	bool UpdateTexture(double BudgetMs);

	/** Runs passes until the texture matches the sim (at most MaxPasses). For tests and captures. */
	void UpdateTextureNow(int32 MaxPasses = 2);

	UVolumeTexture* GetVolumeTexture() const { return VolumeTexture; }
	UMaterialInstanceDynamic* GetVisorMaterial() const { return VisorMaterial; }
	/** The kelvin values as last uploaded: 128 x 128 x 32, x innermost, then y, then z. */
	const TArray<float>& GetUploadedKelvin() const { return Uploaded; }
	/** Index into GetUploadedKelvin for a grid cell, or -1 outside the sim box. */
	static int32 IndexOfCell(const FIntVector& GridCell);

	const FAAVisorStats& GetStats() const { return Stats; }
	void ResetStats() { Stats = FAAVisorStats(); FramesWithWork = 0; TotalFrameMs = 0.0; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void EnsureResources();
	void AttachToCamera();
	void ApplyBlendWeight();
	void UploadChunk(int32 ChunkX, int32 ChunkY, int32 ChunkZ);

	bool bVisorEnabled = false;

	UPROPERTY(Transient)
	TObjectPtr<UVolumeTexture> VolumeTexture;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VisorMaterial;

	TWeakObjectPtr<UCameraComponent> Camera;

	/** What the texture holds, and the freshest values read from the sim. */
	TArray<float> Uploaded;
	TArray<float> Latest;
	TArray<float> LayerScratch;
	TBitArray<> DirtyChunks;

	// The pass in progress.
	bool bPassActive = false;
	int32 PassLayer = 0;
	int32 PassChunks = 0;
	double PassMs = 0.0;
	int32 PassFrames = 0;
	uint64 SimStepAtLastPass = MAX_uint64;

	FAAVisorStats Stats;
	uint64 FramesWithWork = 0;
	double TotalFrameMs = 0.0;
};
