#pragma once

#include "CoreMinimal.h"

/**
 * A very small JSON reader for the text data in Data/ (materials, fluids, components).
 *
 * AASim may depend on Core only, and the engine's Json module is not part of Core, so the sim
 * carries its own reader. It covers what the data files use: objects, arrays, strings, numbers,
 * true, false and null. It is not meant for anything large or untrusted.
 */
struct AASIM_API FAAJsonValue
{
	enum class EType : uint8 { Null, Bool, Number, String, Array, Object };

	EType Type = EType::Null;
	bool bValue = false;
	double Number = 0.0;
	FString String;
	TArray<FAAJsonValue> Items;                    // Array elements, or Object values
	TArray<FString> Keys;                          // Object keys, parallel to Items

	bool IsObject() const { return Type == EType::Object; }
	bool IsArray() const { return Type == EType::Array; }
	bool IsNumber() const { return Type == EType::Number; }
	bool IsString() const { return Type == EType::String; }
	bool IsBool() const { return Type == EType::Bool; }

	/** Member of an object by key, or nullptr. */
	const FAAJsonValue* Find(const TCHAR* Key) const;

	/** Typed member lookups. They return false and leave Out alone if the key is missing or has the wrong type. */
	bool GetNumber(const TCHAR* Key, double& Out) const;
	bool GetString(const TCHAR* Key, FString& Out) const;
	bool GetBool(const TCHAR* Key, bool& Out) const;

	/** Parses Text. On failure returns false and describes the problem (with a character offset) in OutError. */
	static bool Parse(const FString& Text, FAAJsonValue& OutValue, FString& OutError);
};

namespace AASim
{
	/** The project's Data/ folder (text game data). */
	AASIM_API FString GetDataDir();

	/** Loads and parses one JSON file. */
	AASIM_API bool LoadJsonFile(const FString& Path, FAAJsonValue& OutValue, FString& OutError);

	/**
	 * The one number that puts heat on the game's clock (spec 004, A1): how many times faster than in
	 * the real world time runs. It is <project>/Data/scale.json, { "time": 36 }: a day of 24 hours
	 * passes in 40 real minutes.
	 *
	 * Conductivities, walls and watts are real numbers. Whatever stores heat (specific heats, latent
	 * heats, a wall's stored heat) and the heat of a recipe are divided by this number when they are
	 * loaded, so everything warms and cools 36 times faster than it really would. No other data file
	 * has a scale of its own.
	 *
	 * The game's clock must agree: minutes a day lasts x this number = 1,440.
	 * False, with the reason in OutError and OutTimeScale left alone, if the file is missing or the
	 * number is not one from AALimits::MinTimeScale to MaxTimeScale.
	 */
	AASIM_API bool LoadTimeScale(double& OutTimeScale, FString& OutError);
	/** The same from text like that file's. */
	AASIM_API bool ParseTimeScale(const FString& Json, double& OutTimeScale, FString& OutError);
	/**
	 * Whether a thing in a table may be called this: 1 to 128 plain characters (space to ~). The data
	 * uses nothing else, and only such a name is sure to come back from a save as it was.
	 */
	bool NameIsUsable(const FString& Name);
	/** Whether a table may be loaded with this time scale: a number from AALimits::MinTimeScale to MaxTimeScale. */
	AASIM_API bool TimeScaleIsUsable(double TimeScale);
	/**
	 * For the loaders of the tables: false, with OutError set, if the time scale is not usable or the
	 * text still has a "scale" block of its own, as it did before spec 004. (Reading such a file as if
	 * the block were not there would give numbers that are off by a hundred.)
	 */
	bool CheckScale(const FAAJsonValue& Root, double TimeScale, const TCHAR* What, FString& OutError);
}
