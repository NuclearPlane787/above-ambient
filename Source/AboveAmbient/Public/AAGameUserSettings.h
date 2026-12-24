#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AAGameUserSettings.generated.h"

/**
 * The engine's own user settings (window, screen size, quality) with one difference: they use the game's
 * frame-rate limit, UAAGameSettings::FrameRateLimit. The engine asks for the limit every time it applies
 * the settings, at the start and again after Alt+Enter, so it cannot get lost on the way.
 * Named as the class to use in Config/DefaultEngine.ini.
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

/**
 * "Play" in the editor: there the engine does not apply a game's user settings. This sets the same limit
 * while a play session runs and gives the editor its own back afterwards.
 */
UCLASS()
class UAAPlayInEditorFrameLimit : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool bCounted = false;
};
