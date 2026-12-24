#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "AAGameUserSettings.generated.h"

/**
 * The engine's own user settings (window, screen size, quality) with one difference: they use the game's
 * frame-rate limit, UAAGameSettings::FrameRateLimit. The engine asks for the limit every time it applies
 * the settings: when the game or the editor starts (so "Play" in the editor has it too) and again after
 * Alt+Enter, so it cannot get lost on the way. Named as the class to use in Config/DefaultEngine.ini.
 *
 *   -AAFrameLimit=N   for this run N frames a second, 0 = no limit (measurements: Tools/harness/perf.ps1)
 */
UCLASS()
class ABOVEAMBIENT_API UAAGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	/**
	 * Which limit holds, in frames a second, 0 = none: that of the switch in CommandLine, or else the one
	 * in the engine's user settings if the player has set one there, or else the game's.
	 */
	static float ChooseFrameRateLimit(const TCHAR* CommandLine, float UserLimit, float GameLimit);

	/** The limit of this run, from the real command line and settings. */
	virtual float GetEffectiveFrameRateLimit() override;
};
