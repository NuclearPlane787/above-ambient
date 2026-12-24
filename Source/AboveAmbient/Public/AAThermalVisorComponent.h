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
	uint64 Passes = 0;               // complete rounds over the chunks of the sim box
	int32 LastPassCopied = 0;        // chunks copied from the sim in the last round (of 128): those with a new revision
	int32 LastPassChunks = 0;        // chunks uploaded in the last round: those of them that look different now
	uint64 ChunksCopied = 0;
	uint64 ChunksUploaded = 0;       // since the start
	double LastPassMs = 0.0;         // game-thread time of the last round, summed over its frames
	int32 LastPassFrames = 0;        // frames the last round was spread over
	double MaxFrameMs = 0.0;         // the most game-thread time one frame spent on the visor
	double MeanFrameMs = 0.0;        // mean over the frames that did any work
};

/**
 * The thermal visor (key V): a thermal-camera view in which every surface is coloured by the heat
 * sim's temperature. Outdoors that is the clock's. Faint outlines of the normal picture stay, so that
 * one finds the way with it on.
 *
 * How it works: the sim box (128 x 128 x 32 cells) is kept in a volume texture, one texel per cell with
 * its zone and what a surface shows that one looks at from this cell, in kelvin, one number for each of
 * the three ways it can face (UAAHeatBridgeSubsystem::CopyChunk). The component goes round
 * the 128 chunks of 16 x 16 x 16 cells within a time budget per frame, copies those whose revision has
 * changed, and uploads those that look different. A post-process material on the player's camera
 * (Content/Materials/M_AA_ThermalVisor) colours each pixel from the texture at that pixel's world
 * position, with the inferno palette from VisorMinCelsius to VisorMaxCelsius (-30 to 120 by default),
 * and draws the outlines. The HUD draws the legend.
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
	 * Does up to BudgetMs of update work now: copies and uploads chunks that changed. TickComponent calls it
	 * every frame. Returns true if this call finished a round.
	 */
	bool UpdateTexture(double BudgetMs);

	/** Runs rounds until the texture matches the sim (at most MaxPasses). For tests and captures. */
	void UpdateTextureNow(int32 MaxPasses = 2);

	UVolumeTexture* GetVolumeTexture() const { return VolumeTexture; }
	UMaterialInstanceDynamic* GetVisorMaterial() const { return VisorMaterial; }
	/**
	 * What the visor shows of a surface across an axis (0 = x, 1 = y, 2 = z) that one looks at from a grid
	 * cell, in degrees Celsius, by the values last uploaded: the clock's temperature for zone 0 and outside
	 * the sim box. With INDEX_NONE for the axis, in a machine's cell: the machine itself.
	 */
	double GetShownCelsius(const FIntVector& GridCell, int32 Axis) const;
	/** The zone of a grid cell as last uploaded; 0 outside the sim box. */
	int32 GetShownZone(const FIntVector& GridCell) const;

	const FAAVisorStats& GetStats() const { return Stats; }
	void ResetStats() { Stats = FAAVisorStats(); FramesWithWork = 0; TotalFrameMs = 0.0; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void EnsureResources();
	void AttachToCamera();
	void ApplyBlendWeight();
	/** Copies a chunk from the bridge and uploads it if it looks different from what the texture holds. */
	void RefreshChunk(const class UAAHeatBridgeSubsystem& Heat, const FIntVector& Chunk);

	bool bVisorEnabled = false;

	UPROPERTY(Transient)
	TObjectPtr<UVolumeTexture> VolumeTexture;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VisorMaterial;

	TWeakObjectPtr<UCameraComponent> Camera;

	/** What the texture holds, chunk after chunk (x innermost, then y, then z, inside a chunk and among them): three times kelvin, and the zone. */
	TArray<FVector4f> Uploaded;
	/** The revision of each chunk when it was last copied. */
	TArray<uint32> Revisions;
	TArray<FVector4f> Scratch;

	// The round in progress.
	bool bPassActive = false;
	int32 PassChunk = 0;
	int32 PassCopied = 0;
	int32 PassUploaded = 0;
	double PassMs = 0.0;
	int32 PassFrames = 0;
	uint64 StateAtLastPass = 0;

	FAAVisorStats Stats;
	uint64 FramesWithWork = 0;
	double TotalFrameMs = 0.0;
};
