#include "AAContentProbe.h"

#include "AboveAmbient.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	bool IsThere(const FString& How, const FString& What)
	{
		if (How == TEXT("load"))
		{
			return StaticLoadObject(UObject::StaticClass(), nullptr, *What) != nullptr;
		}
		if (How == TEXT("has"))
		{
			return FPackageName::DoesPackageExist(What);
		}
		if (How == TEXT("file"))
		{
			FString Text;
			return FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / What)) && !Text.IsEmpty();
		}
		return false;
	}
}

void FAAContentProbe::RunIfRequested()
{
	static bool bDone = false;
	FString ListFile;
	if (bDone || !FParse::Value(FCommandLine::Get(), TEXT("AAContentList="), ListFile))
	{
		return;
	}
	bDone = true;

	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *ListFile))
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AAContent: cannot read the list %s"), *ListFile);
		return;
	}

	const double Start = FPlatformTime::Seconds();
	int32 Checked = 0;
	int32 Missing = 0;
	for (const FString& Line : Lines)
	{
		FString How;
		FString What;
		if (!Line.Split(TEXT(" "), &How, &What))
		{
			continue;
		}
		++Checked;
		if (!IsThere(How, What))
		{
			++Missing;
			UE_LOG(LogAboveAmbient, Error, TEXT("AAContent: MISSING %s"), *Line);
		}
	}
	UE_LOG(LogAboveAmbient, Display, TEXT("AAContent: looked for %d things in %.1f s, not there: %d"),
		Checked, FPlatformTime::Seconds() - Start, Missing);
}
