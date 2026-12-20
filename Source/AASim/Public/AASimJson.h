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
}
