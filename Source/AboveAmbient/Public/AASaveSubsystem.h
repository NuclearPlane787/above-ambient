#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AASaveSubsystem.generated.h"

class FJsonObject;

/**
 * One part of a saved game, such as "clock" or "orders". Each feature registers its own, so that saving
 * does not know what it saves. Sections load in the order of Order, then in the order they were added.
 */
struct FAASaveSection
{
	FName Name;
	int32 Order = 0;
	/** What the section saves. */
	TFunction<TSharedRef<FJsonObject>()> Save;
	/**
	 * Looks a saved section over without changing anything: false, with the reason, if it can't be
	 * loaded. Every section is checked before any is loaded, so a bad file changes nothing.
	 */
	TFunction<bool(const FJsonObject& /*Saved*/, FString& /*OutError*/)> Check;
	/** Replaces the present state by the saved one, which has passed Check. */
	TFunction<void(const FJsonObject& /*Saved*/)> Load;
};

/**
 * Saves and loads the whole game (F6, F7): version 2, one JSON file with a section for each part of
 * the game: pieces, sim, stores and prices, night and orders, clock, player.
 */
UCLASS()
class ABOVEAMBIENT_API UAASaveSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Version written into save files. Load refuses anything else. */
	static constexpr int32 SaveVersion = 2;

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

	/** Registers a section (replacing one of the same name). Call it from Initialize or BeginPlay of the feature. */
	void AddSection(const FAASaveSection& Section);
	void RemoveSection(FName Name);

	FString SaveToString() const;
	/** False, changing nothing, if the text is no save of this version, a section is missing or a check fails. */
	bool LoadFromString(const FString& Text, FString& OutError);
	bool SaveToFile(const FString& Path, FString& OutError) const;
	bool LoadFromFile(const FString& Path, FString& OutError);

	/** Where F6 saves and F7 loads: <project>/Saved/SaveGames/quick.json, or the path given with -AAQuickSave=. */
	static FString GetQuickSavePath();

private:
	TArray<FAASaveSection> Sections;
};
