#include "AASaveSubsystem.h"

#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	const TCHAR* SaveFormatName = TEXT("AboveAmbient game");
}

bool UAASaveSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAASaveSubsystem::Deinitialize()
{
	Sections.Reset();
	Super::Deinitialize();
}

void UAASaveSubsystem::AddSection(const FAASaveSection& Section)
{
	if (Section.Name.IsNone() || !Section.Save || !Section.Check || !Section.Load)
	{
		ensureMsgf(false, TEXT("A save section needs a name and its three functions"));
		return;
	}
	RemoveSection(Section.Name);
	Sections.Add(Section);
	Sections.StableSort([](const FAASaveSection& A, const FAASaveSection& B) { return A.Order < B.Order; });
}

void UAASaveSubsystem::RemoveSection(FName Name)
{
	Sections.RemoveAll([Name](const FAASaveSection& Section) { return Section.Name == Name; });
}

FString UAASaveSubsystem::SaveToString() const
{
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("format"), SaveFormatName);
	Root->SetNumberField(TEXT("version"), SaveVersion);
	for (const FAASaveSection& Section : Sections)
	{
		Root->SetObjectField(Section.Name.ToString(), Section.Save());
	}
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root, Writer);
	return Text;
}

bool UAASaveSubsystem::LoadFromString(const FString& Text, FString& OutError)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("not a save file: the text is not JSON");
		return false;
	}
	FString Format;
	double Version = 0.0;
	if (!Root->TryGetStringField(TEXT("format"), Format) || Format != SaveFormatName || !Root->TryGetNumberField(TEXT("version"), Version))
	{
		OutError = TEXT("not a saved game");
		return false;
	}
	if (Version != SaveVersion)
	{
		OutError = FString::Printf(TEXT("the save is version %g; this build reads version %d"), Version, SaveVersion);
		return false;
	}
	TArray<TSharedPtr<FJsonObject>> Saved;
	for (const FAASaveSection& Section : Sections)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Root->TryGetObjectField(Section.Name.ToString(), Object) || Object == nullptr || !Object->IsValid())
		{
			OutError = FString::Printf(TEXT("the save has no part named %s"), *Section.Name.ToString());
			return false;
		}
		FString Why;
		if (!Section.Check(**Object, Why))
		{
			OutError = FString::Printf(TEXT("%s: %s"), *Section.Name.ToString(), *Why);
			return false;
		}
		Saved.Add(*Object);
	}
	// By value: loading a section may add or remove one.
	const TArray<FAASaveSection> ToLoad = Sections;
	for (int32 Index = 0; Index < ToLoad.Num(); ++Index)
	{
		ToLoad[Index].Load(*Saved[Index]);
	}
	OutError.Reset();
	return true;
}

bool UAASaveSubsystem::SaveToFile(const FString& Path, FString& OutError) const
{
	// To a second file first, then in one move: a crash or a full disk never costs the older save.
	const FString Temporary = Path + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(SaveToString(), *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
		|| !IFileManager::Get().Move(*Path, *Temporary, /*bReplace*/ true))
	{
		OutError = FString::Printf(TEXT("could not write %s"), *Path);
		return false;
	}
	OutError.Reset();
	return true;
}

bool UAASaveSubsystem::LoadFromFile(const FString& Path, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("could not read %s"), *Path);
		return false;
	}
	return LoadFromString(Text, OutError);
}

FString UAASaveSubsystem::GetQuickSavePath()
{
	// Harness runs keep away from the player's own file: -AAQuickSave=<path>.
	FString Override;
	if (FParse::Value(FCommandLine::Get(), TEXT("AAQuickSave="), Override) && !Override.IsEmpty())
	{
		return FPaths::ConvertRelativePathToFull(Override);
	}
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), TEXT("quick.json"));
}
