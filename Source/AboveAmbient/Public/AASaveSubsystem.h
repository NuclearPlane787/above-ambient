#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AASaveSubsystem.generated.h"

class FJsonObject;

/**
 * Reading numbers from a saved section: false if the field is missing, no number, not finite, or out of range.
 */
namespace AASaved
{
	ABOVEAMBIENT_API bool ReadNumber(const FJsonObject& From, const TCHAR* Field, double Min, double Max, double& Out);
	/** Whole numbers only: 0.5 is refused, not rounded. */
	ABOVEAMBIENT_API bool ReadWhole(const FJsonObject& From, const TCHAR* Field, int32 Min, int32 Max, int32& Out);
}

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
	 * OutError is the exact reason, in English, for the log. OutToPlayer is what the screen says in its place: a few
	 * plain words from NSLOCTEXT, to stand after "Not loaded:". Left empty, that is "the save is damaged".
	 */
	TFunction<bool(const FJsonObject& /*Saved*/, FString& /*OutError*/, FText& /*OutToPlayer*/)> Check;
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

	// Why something could not be done is told twice: OutError is the exact reason, in English, for the log. OutToPlayer
	// (optional) is the same for the screen, in a few plain words that can be translated. If all goes well, OutError is
	// emptied and OutToPlayer stays as it was.

	FString SaveToString() const;
	/** False, changing nothing, if the text is no save of this version, a section is missing or a check fails. */
	bool LoadFromString(const FString& Text, FString& OutError, FText* OutToPlayer = nullptr);
	/**
	 * False if the file can't be written, or if what would be written could not be loaded again: then an
	 * older file stays as it is.
	 */
	bool SaveToFile(const FString& Path, FString& OutError, FText* OutToPlayer = nullptr);
	bool LoadFromFile(const FString& Path, FString& OutError, FText* OutToPlayer = nullptr);

	/**
	 * While a saved game is looked over or loaded: its section of this name, else null. For a section that
	 * speaks of another's things, as the sim does of pieces. A section of lower Order has passed its check.
	 */
	const FJsonObject* FindSectionInHand(FName Name) const;

	/** Where F6 saves and F7 loads: <project>/Saved/SaveGames/quick.json, or the path given with -AAQuickSave=. */
	static FString GetQuickSavePath();

private:
	/** Reads the text and checks every section. Leaves the root in InHand if all is well. */
	bool ReadAndCheck(const FString& Text, FString& OutError, FText* OutToPlayer);

	TArray<FAASaveSection> Sections;
	TSharedPtr<FJsonObject> InHand;
};
