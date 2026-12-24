#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AAGameSettings.h"
#include "AAGameUserSettings.h"
#include "Dom/JsonObject.h"
#include "GameMapsSettings.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// What a packaged game (Tools/harness/package.ps1) needs to have in it, checked without making one. The game
// loads its assets by path, which the cooker cannot see: it takes only the folders that the config names.

namespace
{
	/** The paths in one list of the packaging settings, whose lines look like (Path="...") or (FilePath="..."). */
	TArray<FString> PackagingList(const TCHAR* Key)
	{
		TArray<FString> Lines;
		GConfig->GetArray(TEXT("/Script/UnrealEd.ProjectPackagingSettings"), Key, Lines, GGameIni);
		TArray<FString> Paths;
		for (const FString& Line : Lines)
		{
			FString Path;
			if (FParse::Value(*Line, TEXT("FilePath="), Path) || FParse::Value(*Line, TEXT("Path="), Path))
			{
				Paths.Add(Path);
			}
		}
		return Paths;
	}

	bool IsCooked(const FString& Package)
	{
		for (const FString& Folder : PackagingList(TEXT("DirectoriesToAlwaysCook")))
		{
			if (Package.StartsWith(Folder + TEXT("/")))
			{
				return true;
			}
		}
		return PackagingList(TEXT("MapsToCook")).Contains(Package);
	}

	/** Every "/Game/..." and "/Engine/..." string in the project's code (not the tests), with the file it is in. */
	TMap<FString, FString> AssetStringsInCode()
	{
		TArray<FString> Files;
		IFileManager::Get().FindFilesRecursive(Files, *FPaths::GameSourceDir(), TEXT("*.cpp"), true, false, false);
		IFileManager::Get().FindFilesRecursive(Files, *FPaths::GameSourceDir(), TEXT("*.h"), true, false, false);
		TMap<FString, FString> Found;
		for (const FString& File : Files)
		{
			FString Code;
			if (File.Contains(TEXT("/Tests/")) || !FFileHelper::LoadFileToString(Code, *File))
			{
				continue;
			}
			for (const TCHAR* Start : { TEXT("\"/Game/"), TEXT("\"/Engine/") })
			{
				for (int32 At = Code.Find(Start, ESearchCase::CaseSensitive); At != INDEX_NONE; At = Code.Find(Start, ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 1))
				{
					const int32 End = Code.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 1);
					if (End != INDEX_NONE)
					{
						Found.Add(Code.Mid(At + 1, End - At - 1), FPaths::GetCleanFilename(File));
					}
				}
			}
		}
		return Found;
	}

	/** Content/Machines is built on each PC and not in the repository: false if this checkout has none. */
	bool HasMachines()
	{
		TArray<FString> Assets;
		IFileManager::Get().FindFilesRecursive(Assets, *(FPaths::ProjectContentDir() / TEXT("Machines")), TEXT("*.uasset"), true, false);
		return Assets.Num() > 0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPackageAssetPathsTest, "AboveAmbient.Package.AssetPaths", AATests::Flags)
bool FAAPackageAssetPathsTest::RunTest(const FString& Parameters)
{
	const TMap<FString, FString> Strings = AssetStringsInCode();
	// The cube, the cylinder, their material and the game's three: if they are not found, the search is broken.
	TestTrue(FString::Printf(TEXT("At least 6 asset paths are in the code (found %d)"), Strings.Num()), Strings.Num() >= 6);

	const bool bMachines = HasMachines();
	for (const TPair<FString, FString>& String : Strings)
	{
		FString Package = String.Key;
		int32 Percent = INDEX_NONE;
		if (Package.FindChar(TEXT('%'), Percent))
		{
			// Put together while the game runs, such as "/Game/Machines/%s/%s": the folder is what can be checked.
			TestTrue(FString::Printf(TEXT("%s (%s) is in a folder that is cooked: see DirectoriesToAlwaysCook in Config/DefaultGame.ini"), *Package, *String.Value),
				IsCooked(Package.Left(Percent)));
			continue;
		}
		FString Object = Package;
		Package.Split(TEXT("."), &Package, nullptr);
		if (Object == Package)
		{
			Object = Package + TEXT(".") + FPaths::GetBaseFilename(Package);
		}
		TestTrue(FString::Printf(TEXT("%s (%s) is cooked: see DirectoriesToAlwaysCook in Config/DefaultGame.ini"), *Package, *String.Value), IsCooked(Package));
		if (bMachines || !Package.StartsWith(TEXT("/Game/Machines/")))
		{
			TestNotNull(FString::Printf(TEXT("%s (%s) loads"), *Object, *String.Value), StaticLoadObject(UObject::StaticClass(), nullptr, *Object));
		}
	}

	// The maps: the one that the game starts with, and every other one of the project.
	const FString StartMap = UGameMapsSettings::GetGameDefaultMap();
	FString StartPackage = StartMap;
	StartMap.Split(TEXT("."), &StartPackage, nullptr);
	TestTrue(FString::Printf(TEXT("The first map %s is cooked"), *StartPackage), IsCooked(StartPackage));
	TArray<FString> Maps;
	IFileManager::Get().FindFiles(Maps, *(FPaths::ProjectContentDir() / TEXT("Maps/*.umap")), true, false);
	TestTrue(TEXT("There are maps"), Maps.Num() > 0);
	for (const FString& Map : Maps)
	{
		TestTrue(FString::Printf(TEXT("Map %s is cooked: see MapsToCook in Config/DefaultGame.ini"), *Map), IsCooked(TEXT("/Game/Maps/") + FPaths::GetBaseFilename(Map)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPackagePlainFilesTest, "AboveAmbient.Package.PlainFiles", AATests::Flags)
bool FAAPackagePlainFilesTest::RunTest(const FString& Parameters)
{
	// Data/ and the machines' descriptions are read with ordinary file calls, so they must lie beside the pak.
	TArray<FString> Folders;
	for (const FString& Folder : PackagingList(TEXT("DirectoriesToAlwaysStageAsNonUFS")))
	{
		FString Full = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / Folder);
		FPaths::CollapseRelativeDirectories(Full);
		Folders.Add(Full);
	}
	const FString Data = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data"));
	const FString Descriptions = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Machines/Json"));
	TestTrue(TEXT("Data/ goes into the package as plain files"), Folders.Contains(Data));
	TestTrue(TEXT("Content/Machines/Json goes into the package as plain files"), Folders.Contains(Descriptions));
	TestTrue(TEXT("Data/materials.json is there"), IFileManager::Get().FileExists(*(Data / TEXT("materials.json"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPackageMachinesTest, "AboveAmbient.Package.Machines", AATests::Flags)
bool FAAPackageMachinesTest::RunTest(const FString& Parameters)
{
	if (!HasMachines())
	{
		AddInfo(TEXT("Content/Machines is empty here (Art/machines/build.ps1 -Unreal builds it): nothing to check"));
		return true;
	}
	const FString Folder = FPaths::ProjectContentDir() / TEXT("Machines/Json");
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.json")), true, false);
	TestTrue(FString::Printf(TEXT("Machines come with their descriptions (%d in %s)"), Files.Num(), *Folder), Files.Num() > 0);

	// Each description names one mesh for the body and one for each moving part: all of them must be there.
	for (const FString& File : Files)
	{
		FString Text;
		TSharedPtr<FJsonObject> Machine;
		if (!FFileHelper::LoadFileToString(Text, *(Folder / File))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Machine) || !Machine.IsValid())
		{
			AddError(FString::Printf(TEXT("%s cannot be read"), *File));
			continue;
		}
		TArray<FString> Meshes;
		Meshes.Add(Machine->GetStringField(TEXT("body")));
		const TArray<TSharedPtr<FJsonValue>>* Moving = nullptr;
		if (Machine->TryGetArrayField(TEXT("moving"), Moving))
		{
			for (const TSharedPtr<FJsonValue>& Part : *Moving)
			{
				Meshes.Add(Part->AsObject()->GetStringField(TEXT("mesh")));
			}
		}
		for (const FString& Mesh : Meshes)
		{
			const FString Package = TEXT("/Game/Machines/") + FPaths::GetBaseFilename(File) / Mesh;
			if (!FPackageName::DoesPackageExist(Package))
			{
				AddError(FString::Printf(TEXT("%s names %s, which is not there"), *File, *Package));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAFrameRateLimitTest, "AboveAmbient.Settings.FrameRateLimit", AATests::Flags)
bool FAAFrameRateLimitTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("The game is limited to 120 frames a second by default"), UAAGameSettings::Get().FrameRateLimit, 120.0f);

	UAAGameUserSettings* Settings = GEngine ? Cast<UAAGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
	TestNotNull(TEXT("The engine uses the game's own class of user settings"), Settings);
	if (Settings)
	{
		TestEqual(TEXT("The limit of this very process is in force, as in every editor and game"), GEngine->GetMaxFPS(), Settings->GetEffectiveFrameRateLimit());
	}

	// A player's own limit is in a file that the engine writes anew when it saves settings.
	TArray<FString> KeptSections;
	GConfig->GetArray(TEXT("SectionsToSave"), TEXT("Section"), KeptSections, GGameIni);
	TestTrue(TEXT("The engine keeps a player's own values of the game's settings"), KeptSections.Contains(UAAGameSettings::StaticClass()->GetPathName()));

	TestEqual(TEXT("Without anything else the game's limit holds"), UAAGameUserSettings::ChooseFrameRateLimit(TEXT(""), 0.0f, 120.0f), 120.0f);
	TestEqual(TEXT("A limit that the player set in the engine's settings beats it"), UAAGameUserSettings::ChooseFrameRateLimit(TEXT(""), 60.0f, 120.0f), 60.0f);
	TestEqual(TEXT("0 in the game's settings is no limit"), UAAGameUserSettings::ChooseFrameRateLimit(TEXT(""), 0.0f, 0.0f), 0.0f);
	TestEqual(TEXT("The switch beats both"), UAAGameUserSettings::ChooseFrameRateLimit(TEXT("Game.exe -AAFrameLimit=200 -nosound"), 60.0f, 120.0f), 200.0f);
	TestEqual(TEXT("The switch can turn it off"), UAAGameUserSettings::ChooseFrameRateLimit(TEXT("Game.exe -AAFrameLimit=0"), 60.0f, 120.0f), 0.0f);
	TestEqual(TEXT("A limit below nothing is none"), UAAGameUserSettings::ChooseFrameRateLimit(TEXT("-AAFrameLimit=-5"), 0.0f, 120.0f), 0.0f);
	return true;
}

#endif
