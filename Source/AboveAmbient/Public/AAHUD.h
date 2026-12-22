#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AAHUD.generated.h"

/**
 * Canvas HUD, no assets: a crosshair and a small readout of frame time, sim milliseconds per
 * tick, time of day and the temperature at the crosshair in degrees Celsius.
 */
UCLASS()
class ABOVEAMBIENT_API AAAHUD : public AHUD
{
	GENERATED_BODY()

public:
	AAAHUD();
	virtual void DrawHUD() override;

	/** The readout as text lines, as drawn. Public so tests can read it without a canvas. */
	void BuildReadout(TArray<FString>& OutLines);

	/** Formats 16.5 as "16:30". */
	static FString FormatClock(double Hours);

private:
	/** Temperature under the crosshair in degrees Celsius; false if there is no heat sim or player. */
	bool GetCrosshairCelsius(double& OutCelsius) const;

	void DrawBuildMenu(float UiScale);
	void DrawVisorLegend(float UiScale);
	/** While the visor is on: the build preview as outlines, since the visor replaces the whole picture. */
	void DrawVisorGhostOutline(float UiScale);

	double SmoothedFrameMs = 0.0;
};
