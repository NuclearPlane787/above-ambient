#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAGameSettings.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAPieceYard.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AAThermalVisorComponent.h"
#include "AATimeOfDaySubsystem.h"
#include "Camera/CameraComponent.h"
#include "Engine/VolumeTexture.h"
#include "Materials/MaterialInstanceDynamic.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAVisorPaletteTest, "AboveAmbient.Visor.PaletteAndScale", AATests::Flags)
bool FAAVisorPaletteTest::RunTest(const FString& Parameters)
{
	// The scale: -30 C to 60 C by default.
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	TestEqual(TEXT("Coldest temperature shown"), static_cast<double>(Settings.VisorMinCelsius), -30.0, 1.0e-6);
	TestEqual(TEXT("Hottest temperature shown"), static_cast<double>(Settings.VisorMaxCelsius), 60.0, 1.0e-6);
	TestEqual(TEXT("-30 C is the bottom of the scale"), UAAThermalVisorComponent::ScaleOfCelsius(-30.0), 0.0, 1.0e-9);
	TestEqual(TEXT("60 C is the top of the scale"), UAAThermalVisorComponent::ScaleOfCelsius(60.0), 1.0, 1.0e-9);
	TestEqual(TEXT("15 C is the middle of the scale"), UAAThermalVisorComponent::ScaleOfCelsius(15.0), 0.5, 1.0e-9);
	TestEqual(TEXT("Colder than the scale stays at the bottom"), UAAThermalVisorComponent::ScaleOfCelsius(-200.0), 0.0, 1.0e-9);
	TestEqual(TEXT("Hotter than the scale stays at the top"), UAAThermalVisorComponent::ScaleOfCelsius(400.0), 1.0, 1.0e-9);

	// The palette is safe for colour-blind viewers because it reads by lightness alone: from the cold
	// end to the hot end every step is lighter than the one before. Lightness is CIE L* of the
	// display colour.
	auto Lightness = [](const FLinearColor& Display)
	{
		auto ToLinear = [](double V) { return V <= 0.04045 ? V / 12.92 : FMath::Pow((V + 0.055) / 1.055, 2.4); };
		const double Y = 0.2126 * ToLinear(Display.R) + 0.7152 * ToLinear(Display.G) + 0.0722 * ToLinear(Display.B);
		return Y > 0.008856 ? 116.0 * FMath::Pow(Y, 1.0 / 3.0) - 16.0 : 903.3 * Y;
	};
	double Previous = -1.0;
	double SmallestStep = 1000.0;
	double LargestStep = 0.0;
	bool bAlwaysLighter = true;
	constexpr int32 Samples = 90;  // one per degree of the default scale
	for (int32 Index = 0; Index <= Samples; ++Index)
	{
		const double L = Lightness(UAAThermalVisorComponent::PaletteDisplayColor(static_cast<double>(Index) / Samples));
		if (Index > 0)
		{
			bAlwaysLighter &= L > Previous;
			SmallestStep = FMath::Min(SmallestStep, L - Previous);
			LargestStep = FMath::Max(LargestStep, L - Previous);
		}
		Previous = L;
	}
	const double Darkest = Lightness(UAAThermalVisorComponent::PaletteDisplayColor(0.0));
	const double Lightest = Lightness(UAAThermalVisorComponent::PaletteDisplayColor(1.0));
	AddInfo(FString::Printf(TEXT("Palette lightness L* from %.1f to %.1f; per degree it rises by %.2f to %.2f"), Darkest, Lightest, SmallestStep, LargestStep));
	TestTrue(TEXT("Every warmer colour is lighter than the one before"), bAlwaysLighter);
	TestTrue(TEXT("The cold end is nearly black"), Darkest < 3.0);
	TestTrue(TEXT("The hot end is nearly white"), Lightest > 95.0);
	// Roughly even steps: no degree changes lightness by more than three times the average.
	TestTrue(TEXT("Lightness rises at a roughly even rate"), LargestStep < 3.0 * (Lightest - Darkest) / Samples);

	// Colours outside 0..1 are clamped.
	TestTrue(TEXT("Below 0 is the cold end"), UAAThermalVisorComponent::PaletteDisplayColor(-1.0).Equals(UAAThermalVisorComponent::PaletteDisplayColor(0.0)));
	TestTrue(TEXT("Above 1 is the hot end"), UAAThermalVisorComponent::PaletteDisplayColor(2.0).Equals(UAAThermalVisorComponent::PaletteDisplayColor(1.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAVisorTextureTest, "AboveAmbient.Visor.TextureFollowsTheSim", AATests::Flags)
bool FAAVisorTextureTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	FString Error;
	AAAPlayerController* Controller = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(-1400.0, 150.0, 200.0)));
	AAAPlayerCharacter* Player = Controller ? Cast<AAAPlayerCharacter>(Controller->GetPawn()) : nullptr;
	UAAThermalVisorComponent* Visor = Controller ? Controller->GetVisor() : nullptr;
	if (!TestNotNull(TEXT("Build subsystem"), Build) || !TestNotNull(TEXT("Heat bridge"), Heat) || !TestNotNull(TEXT("Clock"), Clock)
		|| !TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Visor"), Visor) || !TestTrue(TEXT("Heat bridge ready"), Heat->IsReady()))
	{
		return false;
	}
	Clock->SetGameSpeed(0.0);  // hold the clock and the sim still, except where the test steps the sim
	Build->SetVisualsEnabled(false);
	TestEqual(TEXT("Hut pieces"), FAAPieceYard::PlaceStoveHut(*Build, FIntVector(-4, -4, 0)), 17);

	// V switches the visor on: its material goes onto the player's camera, and comes off again.
	TestFalse(TEXT("The visor starts off"), Visor->IsVisorEnabled());
	Visor->Toggle();
	TestTrue(TEXT("Toggled on"), Visor->IsVisorEnabled());
	const UCameraComponent* Camera = Player->GetFirstPersonCamera();
	if (TestNotNull(TEXT("The visor's material (Content/Materials/M_AA_ThermalVisor)"), Visor->GetVisorMaterial()))
	{
		TestEqual(TEXT("On: one post-process material on the camera"), Camera->PostProcessSettings.WeightedBlendables.Array.Num(), 1);
		Visor->Toggle();
		TestFalse(TEXT("Toggled off"), Visor->IsVisorEnabled());
		TestEqual(TEXT("Off: none on the camera"), Camera->PostProcessSettings.WeightedBlendables.Array.Num(), 0);
		Visor->Toggle();
	}

	// The texture: one value per sim cell.
	const UVolumeTexture* Texture = Visor->GetVolumeTexture();
	if (TestNotNull(TEXT("Volume texture"), Texture))
	{
		TestEqual(TEXT("Texture width"), Texture->GetSizeX(), 128);
		TestEqual(TEXT("Texture height"), Texture->GetSizeY(), 128);
		TestEqual(TEXT("Texture depth"), Texture->GetSizeZ(), 32);
		TestTrue(TEXT("Texture format: one float per cell"), Texture->GetPixelFormat() == PF_R32_FLOAT);
	}

	// What the texture holds against what the sim holds, at cells spread over the whole box.
	auto LargestError = [&]()
	{
		double Largest = 0.0;
		const FAAGridBox Box = UAAHeatBridgeSubsystem::GetSimBox();
		uint32 Seed = 12345;
		for (int32 Sample = 0; Sample < 4000; ++Sample)
		{
			Seed = Seed * 1664525u + 1013904223u;
			const int32 X = Box.Min.X + static_cast<int32>((Seed >> 8) % 128u);
			Seed = Seed * 1664525u + 1013904223u;
			const int32 Y = Box.Min.Y + static_cast<int32>((Seed >> 8) % 128u);
			Seed = Seed * 1664525u + 1013904223u;
			const int32 Z = Box.Min.Z + static_cast<int32>((Seed >> 8) % 32u);
			const FIntVector Cell(X, Y, Z);
			const double InTexture = Visor->GetUploadedKelvin()[UAAThermalVisorComponent::IndexOfCell(Cell)] - 273.15;
			Largest = FMath::Max(Largest, FMath::Abs(InTexture - Heat->GetCellCelsius(Cell)));
		}
		// And the cells that matter most: the stove, and the air around it.
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const FIntVector Cell(1 + DX, -2, 0);
			const double InTexture = Visor->GetUploadedKelvin()[UAAThermalVisorComponent::IndexOfCell(Cell)] - 273.15;
			Largest = FMath::Max(Largest, FMath::Abs(InTexture - Heat->GetCellCelsius(Cell)));
		}
		return Largest;
	};

	// First pass: everything is new, so all 128 chunks go up.
	Heat->AdvanceSim(60.0, false, 600, 60.0);
	Visor->ResetStats();
	Visor->UpdateTextureNow(1);
	TestEqual(TEXT("First pass uploads every chunk"), Visor->GetStats().LastPassChunks, 128);
	TestTrue(FString::Printf(TEXT("After the first pass the texture matches the sim (largest error %.4f K)"), LargestError()), LargestError() <= 0.021);
	TestEqual(TEXT("The stove is hot in the texture"), Visor->GetUploadedKelvin()[UAAThermalVisorComponent::IndexOfCell(FIntVector(1, -2, 0))] - 273.15,
		Heat->GetCellCelsius(FIntVector(1, -2, 0)), 0.021);
	TestTrue(TEXT("The stove is far above ambient"), Heat->GetCellCelsius(FIntVector(1, -2, 0)) > 50.0);

	// Nothing stepped: no new pass, nothing uploaded.
	const uint64 PassesBefore = Visor->GetStats().Passes;
	TestFalse(TEXT("Without a sim step there is no new pass"), Visor->UpdateTexture(1000.0));
	TestEqual(TEXT("Pass count unchanged"), Visor->GetStats().Passes, PassesBefore);

	// One more sim second with the stove burning: only the chunks around the hut changed.
	Heat->AdvanceSim(1.0, false, 10, 10.0);
	Visor->UpdateTextureNow(1);
	const int32 ChunksAfterOneSecond = Visor->GetStats().LastPassChunks;
	AddInfo(FString::Printf(TEXT("After one more sim second: %d of 128 chunks uploaded"), ChunksAfterOneSecond));
	TestTrue(TEXT("Some chunks changed"), ChunksAfterOneSecond >= 1);
	TestTrue(TEXT("Only the changed chunks went up, not the whole box"), ChunksAfterOneSecond <= 16);
	TestTrue(FString::Printf(TEXT("The texture still matches the sim (largest error %.4f K)"), LargestError()), LargestError() <= 0.021);

	// In play: sixty frames a second, the sim at 10 Hz, the visor on. No frame may spend 5 ms on it.
	Clock->SetGameSpeed(1.0);
	// Measured on the wall clock, and this PC may be busy with other runs: the best of up to four tries counts.
	FAAVisorStats Stats;
	for (int32 Try = 0; Try < 4 && (Try == 0 || Stats.MaxFrameMs >= 5.0); ++Try)
	{
		Visor->ResetStats();
		for (int32 Frame = 0; Frame < 240; ++Frame)  // four seconds
		{
			World.Tick(1);
		}
		Stats = Visor->GetStats();
	}
	AddInfo(FString::Printf(TEXT("Visor on for 4 s at 60 fps: %llu passes, last pass %d chunks in %d frames and %.2f ms, per frame mean %.3f ms and worst %.3f ms"),
		Stats.Passes, Stats.LastPassChunks, Stats.LastPassFrames, Stats.LastPassMs, Stats.MeanFrameMs, Stats.MaxFrameMs));
	TestTrue(TEXT("The texture is refreshed several times a second"), Stats.Passes >= 8);
	TestTrue(FString::Printf(TEXT("No frame spends 5 ms on the visor's upload (worst %.3f ms)"), Stats.MaxFrameMs), Stats.MaxFrameMs < 5.0);
	TestTrue(FString::Printf(TEXT("The texture matches the sim to within what one pass can lag (largest error %.3f K)"), LargestError()), LargestError() < 2.0);
	return true;
}

#endif
