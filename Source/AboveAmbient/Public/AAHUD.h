#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "AAHUD.generated.h"

class AAAPlayerController;
class FAAHudPainter;

/**
 * Everything on the screen over the world, drawn on the canvas with FAAHudPainter, without assets: the
 * crosshair and what E does there, the thermal visor's scale, fast time and messages in the top middle, and the
 * panels and windows, each in a file of its own (AAGameWindows.h).
 *
 * Who draws where: top left the night (AAStatusPanel), top right the room (AARoomPanel), bottom middle
 * the tool in hand (AABuildMenu), the middle a window; top middle, the right edge and bottom left this class.
 */
UCLASS()
class ABOVEAMBIENT_API AAAHUD : public AHUD
{
	GENERATED_BODY()

public:
	AAAHUD();
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;
	/** Draws all of it with this painter. DrawHUD calls it; tests call it with a painter that has no canvas. */
	void DrawAll(FAAHudPainter& Painter);

	/** Frame and sim times for developers, bottom left: on with F3 or -AADevHud. */
	void ToggleDeveloperBox() { bDeveloperBox = !bDeveloperBox; }
	bool ShowsDeveloperBox() const { return bDeveloperBox; }
	/** What that box says, line by line. Public so tests can read it without a canvas. */
	void BuildReadout(TArray<FString>& OutLines);

	/**
	 * What E does with the thing under the crosshair: "Bloomery", "Open". Empty if nothing is within reach. With the remover
	 * in the hand a machine is named only if it is the piece that would be removed.
	 */
	FText GetUseHint() const;
	/** Why E does nothing for somebody who stands still in a doorway. Empty anywhere else, and for one who walks through. */
	FText GetDoorwayHint() const;

	/** For pictures and tests: shows fast time as if it ran like this, with this message. Asked 1 is normal speed. */
	void PretendFast(double Asked, double Real, const FText& Message);

	/** Formats 16.5 as "16:30". */
	static FString FormatClock(double Hours);

private:
	/** Temperature under the crosshair in degrees Celsius; false if there is no heat sim or player. */
	bool GetCrosshairCelsius(double& OutCelsius) const;

	void DrawCrosshair(FAAHudPainter& Painter);
	void DrawTopMiddle(FAAHudPainter& Painter, AAAPlayerController& Controller, bool bCorners);
	void DrawDeveloperBox(FAAHudPainter& Painter);
	void DrawVisorScale(FAAHudPainter& Painter, const AAAPlayerController& Controller);
	/** While the visor is on: the build preview as outlines, since the visor replaces the whole picture. */
	void DrawVisorGhost(FAAHudPainter& Painter, const AAAPlayerController& Controller);

	double SmoothedFrameMs = 0.0;
	bool bDeveloperBox = false;
	/** When the first frame was drawn, in real seconds: the line of keys is there for a while after that. */
	double FirstDrawn = -1.0;
	bool bKeysSeen = false;

	bool bPretend = false;
	double PretendAsked = 1.0;
	double PretendReal = 1.0;
	FText PretendMessage;
};
