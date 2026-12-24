#include "AAHUD.h"

#include "AABuildToolComponent.h"
#include "AAGameSettings.h"
#include "AAGameWindows.h"
#include "AAHudPainter.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAPlayerController.h"
#include "AAPlayerCharacter.h"
#include "AAThermalVisorComponent.h"
#include "AATimeOfDaySubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/App.h"

AAAHUD::AAAHUD()
{
	PrimaryActorTick.bCanEverTick = true;
}

FString AAAHUD::FormatClock(double Hours)
{
	double Wrapped = FMath::Fmod(Hours, 24.0);
	if (Wrapped < 0.0)
	{
		Wrapped += 24.0;
	}
	int32 TotalMinutes = FMath::FloorToInt32(Wrapped * 60.0 + 1.0e-6);
	TotalMinutes = FMath::Clamp(TotalMinutes, 0, 24 * 60 - 1);
	return FString::Printf(TEXT("%02d:%02d"), TotalMinutes / 60, TotalMinutes % 60);
}

bool AAAHUD::GetCrosshairCelsius(double& OutCelsius) const
{
	const UWorld* World = GetWorld();
	const UAAHeatBridgeSubsystem* Heat = World ? World->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	const AAAPlayerCharacter* Player = Cast<AAAPlayerCharacter>(GetOwningPawn());
	if (Heat == nullptr || !Heat->IsReady() || Player == nullptr)
	{
		return false;
	}
	FVector Start;
	FVector Direction;
	Player->GetAim(Start, Direction);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AACrosshair), false, Player);
	if (World->LineTraceSingleByChannel(Hit, Start, Start + Direction * 50000.0, ECC_Visibility, Params))
	{
		// The surface under the crosshair, read the way the visor colours it.
		OutCelsius = Heat->GetSurfaceCelsius(Hit.ImpactPoint, Hit.ImpactNormal);
	}
	else
	{
		// Nothing within 500 m: the sky, at ambient.
		OutCelsius = Heat->GetAmbientCelsius();
	}
	return true;
}

void AAAHUD::BuildReadout(TArray<FString>& OutLines)
{
	OutLines.Reset();

	// Frame time: real seconds between frames, smoothed so the number can be read.
	const double FrameMs = FApp::GetDeltaTime() * 1000.0;
	SmoothedFrameMs = SmoothedFrameMs <= 0.0 ? FrameMs : FMath::Lerp(SmoothedFrameMs, FrameMs, 0.1);
	OutLines.Add(FString::Printf(TEXT("frame %5.2f ms"), SmoothedFrameMs));

	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (Heat && Heat->IsReady())
	{
		const FAAHeatBridgeStats Stats = Heat->GetStats();
		OutLines.Add(FString::Printf(TEXT("sim   %5.2f ms/tick"), Stats.MeanStepMs));
		if (Stats.FramesBehind > 0)
		{
			OutLines.Add(FString::Printf(TEXT("sim   behind %llu x"), Stats.FramesBehind));
		}
	}
	else
	{
		OutLines.Add(TEXT("sim   off"));
	}

	if (const UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr)
	{
		OutLines.Add(FString::Printf(TEXT("time  %s"), *FormatClock(Clock->GetHours())));
		OutLines.Add(FString::Printf(TEXT("air   %+.1f C"), Clock->GetAmbientCelsius()));
	}
	else
	{
		OutLines.Add(TEXT("time  --:--"));
	}

	double Celsius = 0.0;
	if (GetCrosshairCelsius(Celsius))
	{
		OutLines.Add(FString::Printf(TEXT("aim   %+.1f C"), Celsius));
	}
	else
	{
		OutLines.Add(TEXT("aim   n/a"));
	}
}

void AAAHUD::DrawHUD()
{
	Super::DrawHUD();
	if (Canvas == nullptr)
	{
		return;
	}

	const float CenterX = Canvas->ClipX * 0.5f;
	const float CenterY = Canvas->ClipY * 0.5f;
	const float UiScale = FMath::Max(1.0f, Canvas->ClipY / 1080.0f);

	// Crosshair: four short bars with a gap, a dark outline under a light line.
	const float Gap = 4.0f * UiScale;
	const float Length = 8.0f * UiScale;
	const FLinearColor Dark(0.0f, 0.0f, 0.0f, 0.6f);
	const FLinearColor Light(1.0f, 1.0f, 1.0f, 0.9f);
	const float Thick = 4.0f * UiScale;
	const float Thin = 2.0f * UiScale;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const FLinearColor& Color = Pass == 0 ? Dark : Light;
		const float Width = Pass == 0 ? Thick : Thin;
		const float Extra = Pass == 0 ? UiScale : 0.0f;
		DrawRect(Color, CenterX - Gap - Length - Extra, CenterY - Width * 0.5f, Length + 2.0f * Extra, Width);
		DrawRect(Color, CenterX + Gap - Extra, CenterY - Width * 0.5f, Length + 2.0f * Extra, Width);
		DrawRect(Color, CenterX - Width * 0.5f, CenterY - Gap - Length - Extra, Width, Length + 2.0f * Extra);
		DrawRect(Color, CenterX - Width * 0.5f, CenterY + Gap - Extra, Width, Length + 2.0f * Extra);
	}

	// Readout, top left.
	TArray<FString> Lines;
	BuildReadout(Lines);
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	const float TextScale = 1.25f * UiScale;
	const float LineHeight = 18.0f * UiScale;
	const float Left = 16.0f * UiScale;
	const float Top = 14.0f * UiScale;
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.45f), Left - 8.0f * UiScale, Top - 6.0f * UiScale,
		170.0f * UiScale, LineHeight * Lines.Num() + 12.0f * UiScale);
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		DrawText(Lines[Index], FLinearColor::White, Left, Top + LineHeight * Index, Font, TextScale);
	}

	// A short notice under the readout: "Saved 17 pieces".
	if (const AAAPlayerController* NoticeOwner = Cast<AAAPlayerController>(GetOwningPlayerController()))
	{
		const FString NoticeText = NoticeOwner->GetNotice();
		if (!NoticeText.IsEmpty())
		{
			const float NoticeTop = Top + LineHeight * Lines.Num() + 14.0f * UiScale;
			DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.45f), Left - 8.0f * UiScale, NoticeTop - 6.0f * UiScale,
				(16.0f + 8.5f * NoticeText.Len()) * UiScale, LineHeight + 12.0f * UiScale);
			DrawText(NoticeText, FLinearColor::White, Left, NoticeTop, Font, TextScale);
		}
	}

	DrawBuildMenu(UiScale);
	DrawVisorLegend(UiScale);
	DrawVisorGhostOutline(UiScale);

	// The game's panels and windows, each in a file of its own (AAGameWindows.h).
	if (AAAPlayerController* Controller = Cast<AAAPlayerController>(GetOwningPlayerController()))
	{
		FAAHudPainter Painter(*Canvas);
		AAGameWindows::DrawStatusPanel(*Controller, Painter);
		AAGameWindows::DrawRoomPanel(*Controller, Painter);
		AAGameWindows::DrawToolLine(*Controller, Painter);
		Controller->GetWindows().Draw(Painter);
	}
}

void AAAHUD::DrawBuildMenu(float UiScale)
{
	const AAAPlayerController* Controller = Cast<AAAPlayerController>(GetOwningPlayerController());
	const UAABuildToolComponent* Tool = Controller ? Controller->GetBuildTool() : nullptr;
	if (Tool == nullptr)
	{
		return;
	}
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	const float TextScale = 1.15f * UiScale;
	const float SlotWidth = 128.0f * UiScale;
	const float SlotHeight = 28.0f * UiScale;
	const float Gap = 6.0f * UiScale;
	const int32 Count = UAABuildToolComponent::NumSlots;
	const float Total = Count * SlotWidth + (Count - 1) * Gap;
	const float Left = (Canvas->ClipX - Total) * 0.5f;
	const float Top = Canvas->ClipY - 52.0f * UiScale;

	// One box per slot, the selected one light.
	for (int32 Slot = 1; Slot <= Count; ++Slot)
	{
		const bool bSelected = Tool->GetSlot() == Slot;
		const float X = Left + (Slot - 1) * (SlotWidth + Gap);
		DrawRect(bSelected ? FLinearColor(0.92f, 0.92f, 0.92f, 0.9f) : FLinearColor(0.0f, 0.0f, 0.0f, 0.45f), X, Top, SlotWidth, SlotHeight);
		DrawText(FString::Printf(TEXT("%d  %s"), Slot, UAABuildToolComponent::SlotName(Slot)),
			bSelected ? FLinearColor::Black : FLinearColor::White, X + 8.0f * UiScale, Top + 6.0f * UiScale, Font, TextScale);
	}

	// A line of help above the menu while a slot is selected.
	FString Hint;
	FLinearColor HintColor = FLinearColor::White;
	if (Tool->GetSlot() == UAABuildToolComponent::RemoveSlot)
	{
		Hint = Tool->GetRemoveTargetId() != 0 ? TEXT("Left mouse: remove     Q: put away") : TEXT("Aim at a piece to remove it     Q: put away");
	}
	else if (Tool->GetSlot() != 0)
	{
		if (!Tool->HasCandidate())
		{
			Hint = TEXT("Aim at the ground or at a piece within reach     Q: put away");
		}
		else if (Tool->IsCandidateValid())
		{
			Hint = TEXT("Left mouse: place     R: rotate     Q: put away");
		}
		else
		{
			Hint = FString::Printf(TEXT("Blocked: %s"), *Tool->GetBlockedReason());
			HintColor = FLinearColor(1.0f, 0.45f, 0.35f);
		}
	}
	if (!Hint.IsEmpty())
	{
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.45f), Left, Top - 30.0f * UiScale, Total, 24.0f * UiScale);
		DrawText(Hint, HintColor, Left + 8.0f * UiScale, Top - 26.0f * UiScale, Font, TextScale);
	}
}

void AAAHUD::DrawVisorLegend(float UiScale)
{
	const AAAPlayerController* Controller = Cast<AAAPlayerController>(GetOwningPlayerController());
	const UAAThermalVisorComponent* Visor = Controller ? Controller->GetVisor() : nullptr;
	if (Visor == nullptr || !Visor->IsVisorEnabled())
	{
		return;
	}
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	const float TextScale = 1.15f * UiScale;

	// A vertical bar on the right: the palette from the coldest to the hottest temperature shown.
	const float BarWidth = 18.0f * UiScale;
	const float BarHeight = 300.0f * UiScale;
	const float BarLeft = Canvas->ClipX - 86.0f * UiScale;
	const float BarTop = (Canvas->ClipY - BarHeight) * 0.5f;
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.55f), BarLeft - 10.0f * UiScale, BarTop - 30.0f * UiScale, 88.0f * UiScale, BarHeight + 44.0f * UiScale);
	DrawText(TEXT("deg C"), FLinearColor::White, BarLeft - 2.0f * UiScale, BarTop - 26.0f * UiScale, Font, TextScale);
	constexpr int32 Segments = 60;
	for (int32 Index = 0; Index < Segments; ++Index)
	{
		// The palette's colours are display colours, and the canvas draws a colour as it is given.
		const FLinearColor Display = UAAThermalVisorComponent::PaletteDisplayColor((Index + 0.5) / Segments);
		const float Y = BarTop + BarHeight * (1.0f - static_cast<float>(Index + 1) / Segments);
		DrawRect(Display, BarLeft, Y, BarWidth, BarHeight / Segments + 1.0f);
	}

	// A label every 30 degrees, and at both ends.
	const double MinC = Settings.VisorMinCelsius;
	const double MaxC = Settings.VisorMaxCelsius;
	for (double Label = MinC; Label <= MaxC + 0.5; Label += 30.0)
	{
		const float Y = BarTop + BarHeight * static_cast<float>(1.0 - UAAThermalVisorComponent::ScaleOfCelsius(Label));
		DrawRect(FLinearColor::White, BarLeft + BarWidth, Y - 1.0f, 5.0f * UiScale, 2.0f);
		DrawText(FString::Printf(TEXT("%+.0f"), Label), FLinearColor::White, BarLeft + BarWidth + 8.0f * UiScale, Y - 8.0f * UiScale, Font, TextScale);
	}

	// A marker at the temperature under the crosshair.
	double Celsius = 0.0;
	if (GetCrosshairCelsius(Celsius))
	{
		const float Y = BarTop + BarHeight * static_cast<float>(1.0 - UAAThermalVisorComponent::ScaleOfCelsius(Celsius));
		DrawRect(FLinearColor::White, BarLeft - 8.0f * UiScale, Y - 1.5f * UiScale, 8.0f * UiScale + BarWidth, 3.0f * UiScale);
	}
}

void AAAHUD::DrawVisorGhostOutline(float UiScale)
{
	// The visor replaces the whole picture, the translucent build preview included. While it is on,
	// the preview is drawn here instead, as the outlines of its boxes: green fits, red is blocked or
	// marked for removal. The outlines are not hidden by what stands in front of them.
	const AAAPlayerController* Controller = Cast<AAAPlayerController>(GetOwningPlayerController());
	const UAAThermalVisorComponent* Visor = Controller ? Controller->GetVisor() : nullptr;
	const UAABuildToolComponent* Tool = Controller ? Controller->GetBuildTool() : nullptr;
	if (Canvas == nullptr || Visor == nullptr || Tool == nullptr || !Visor->IsVisorEnabled() || Tool->GetSlot() == 0)
	{
		return;
	}

	TArray<FAAPiecePart> Parts;
	bool bFits = false;
	if (Tool->GetSlot() == UAABuildToolComponent::RemoveSlot)
	{
		const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
		const FAAPiece* Target = Build ? Build->FindPiece(Tool->GetRemoveTargetId()) : nullptr;
		if (Target == nullptr)
		{
			return;
		}
		AABuild::GetParts(*Target, Parts);
	}
	else
	{
		if (!Tool->HasCandidate())
		{
			return;
		}
		AABuild::GetParts(Tool->GetCandidate(), Parts);
		bFits = Tool->IsCandidateValid();
	}

	// PLACEHOLDER colours, as display colours: the ghost's green and red, made light enough to stand
	// out from the visor's palette.
	const FLinearColor Color = bFits ? FLinearColor(0.25f, 1.0f, 0.35f, 1.0f) : FLinearColor(1.0f, 0.3f, 0.25f, 1.0f);
	const float Thickness = 2.0f * UiScale;
	static const int32 Edges[12][2] = {
		{0, 1}, {1, 3}, {3, 2}, {2, 0},   // bottom
		{4, 5}, {5, 7}, {7, 6}, {6, 4},   // top
		{0, 4}, {1, 5}, {2, 6}, {3, 7},   // uprights
	};
	for (const FAAPiecePart& Part : Parts)
	{
		FVector Screen[8];
		bool bInFront[8];
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Metres((Corner & 1) ? Part.Max.X : Part.Min.X, (Corner & 2) ? Part.Max.Y : Part.Min.Y, (Corner & 4) ? Part.Max.Z : Part.Min.Z);
			Screen[Corner] = Canvas->Project(AABuild::GridToWorld(Metres), /*bClampToNearPlane*/ false);
			bInFront[Corner] = Screen[Corner].Z > 0.0;
		}
		for (const int32* Edge : Edges)
		{
			// An edge with an end behind the camera is left out: its projection means nothing.
			if (bInFront[Edge[0]] && bInFront[Edge[1]])
			{
				DrawLine(Screen[Edge[0]].X, Screen[Edge[0]].Y, Screen[Edge[1]].X, Screen[Edge[1]].Y, Color, Thickness);
			}
		}
	}
}
