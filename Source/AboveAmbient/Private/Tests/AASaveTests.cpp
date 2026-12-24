#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAPieceYard.h"
#include "AAPlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Misc/Paths.h"

namespace
{
	/** Type, place, rotation and door of every piece, in order: what a save must bring back. */
	FString DescribePieces(const UAABuildSubsystem* Build)
	{
		FString Text;
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			Text += FString::Printf(TEXT("%s@%d,%d,%d r%d %s; "), AABuild::TypeId(Piece.Type), Piece.Origin.X, Piece.Origin.Y, Piece.Origin.Z,
				static_cast<int32>(Piece.Rotation), Piece.bDoorOpen ? TEXT("open") : TEXT("shut"));
		}
		return Text;
	}

	FAAPiece SaveTestPiece(EAAPieceType Type, const FIntVector& Origin, uint8 Rotation)
	{
		FAAPiece Piece;
		Piece.Type = Type;
		Piece.Origin = Origin;
		Piece.Rotation = Rotation;
		return Piece;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveRoundTripTest, "AboveAmbient.Save.PiecesRoundTrip", AATests::Flags)
bool FAASaveRoundTripTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build) || !TestNotNull(TEXT("Heat bridge"), Heat) || !TestTrue(TEXT("Heat bridge ready"), Heat->IsReady()))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);

	// A base: the hut with its door open, a bloomery beside it, and walls in all four rotations.
	TestEqual(TEXT("Hut pieces"), FAAPieceYard::PlaceStoveHut(*Build, FIntVector(-4, -4, 0)), 17);
	int32 DoorId = 0;
	for (const FAAPiece& Piece : Build->GetPieces())
	{
		DoorId = Piece.Type == EAAPieceType::DoorWall ? Piece.Id : DoorId;
	}
	TestTrue(TEXT("The hut's door opens"), Build->SetDoorOpen(DoorId, true));
	TestTrue(TEXT("Bloomery placed"), Build->PlacePiece(SaveTestPiece(EAAPieceType::Bloomery, FIntVector(12, 0, 0), 0)) != 0);
	for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
	{
		TestTrue(TEXT("Wall placed"), Build->PlacePiece(SaveTestPiece(EAAPieceType::Wall, FIntVector(20 + 8 * Rotation, 20, 0), Rotation)) != 0);
	}
	TestTrue(TEXT("A foundation at the edge of the build area"), Build->PlacePiece(SaveTestPiece(EAAPieceType::Foundation, FIntVector(-64, 60, 0), 0)) != 0);
	const int32 PieceCount = Build->GetPieces().Num();
	TestEqual(TEXT("Pieces in the base"), PieceCount, 23);
	const FString Before = DescribePieces(Build);
	const FAAPiece DoorBefore = *Build->FindPiece(DoorId);
	const FAAGridBox Doorway = AABuild::GetOpeningFaces(DoorBefore).Cells;
	const FIntVector StoveCell(1, -2, 0);
	const FString StoveMaterial = Heat->GetCellMaterialName(StoveCell);
	TestFalse(TEXT("Before: the stove's cell is not air"), Heat->IsAirCell(StoveCell));
	TestTrue(TEXT("Before: the open doorway is air"), Heat->IsAirCell(Doorway.Min));

	// Save.
	const FString Saved = Build->SavePiecesToString();
	AddInfo(FString::Printf(TEXT("A save of %d pieces is %d characters"), PieceCount, Saved.Len()));
	TestTrue(TEXT("The save says what it is"), Saved.Contains(TEXT("\"format\": \"AboveAmbient pieces\"")));
	TestTrue(TEXT("The save carries its version"), Saved.Contains(FString::Printf(TEXT("\"version\": %d"), UAABuildSubsystem::SaveVersion)));
	TestEqual(TEXT("Saving twice gives the same text"), Build->SavePiecesToString(), Saved);

	// Change the base, then load: the saved base is back, piece for piece.
	Build->RemoveAllPieces();
	TestEqual(TEXT("Emptied"), Build->GetPieces().Num(), 0);
	TestTrue(TEXT("Emptied: the stove's cell is air"), Heat->IsAirCell(StoveCell));
	TestTrue(TEXT("Something else built meanwhile"), Build->PlacePiece(SaveTestPiece(EAAPieceType::Stove, FIntVector(0, 0, 0), 0)) != 0);
	FString Error;
	int32 Skipped = -1;
	TestTrue(TEXT("The save loads"), Build->LoadPiecesFromString(Saved, Error, &Skipped));
	TestEqual(TEXT("No error text"), Error, FString());
	TestEqual(TEXT("Nothing left out"), Skipped, 0);
	TestEqual(TEXT("Piece count after loading"), Build->GetPieces().Num(), PieceCount);
	TestEqual(TEXT("Every piece is back: type, place, rotation, door"), DescribePieces(Build), Before);

	// The sim sees the loaded base as it saw the built one.
	TestEqual(TEXT("After: the stove's cell material"), Heat->GetCellMaterialName(StoveCell), StoveMaterial);
	TestTrue(TEXT("After: the open doorway is air"), Heat->IsAirCell(Doorway.Min));
	TestFalse(TEXT("After: the wall beside the doorway is solid"), Heat->IsAirCell(AABuild::GetCells(DoorBefore).Min));
	TestFalse(TEXT("After: the bloomery's cells are solid"), Heat->IsAirCell(FIntVector(12, 0, 0)));
	Heat->AdvanceSim(30.0, false, 300, 30.0);
	TestTrue(TEXT("After: the loaded stove heats"), Heat->GetCellCelsius(StoveCell) > Heat->GetAmbientCelsius() + 5.0);

	// Loading the same save again changes nothing; saving again gives the same text.
	TestTrue(TEXT("Loads a second time"), Build->LoadPiecesFromString(Saved, Error, &Skipped));
	TestEqual(TEXT("Same pieces"), DescribePieces(Build), Before);
	TestEqual(TEXT("Same save text"), Build->SavePiecesToString(), Saved);

	// Through a file.
	const FString Path = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("AATests"), TEXT("pieces-roundtrip.json"));
	TestTrue(TEXT("Saved to a file"), Build->SavePiecesToFile(Path, Error));
	Build->RemoveAllPieces();
	TestTrue(TEXT("Loaded from the file"), Build->LoadPiecesFromFile(Path, Error, &Skipped));
	TestEqual(TEXT("Same pieces from the file"), DescribePieces(Build), Before);
	IFileManager::Get().Delete(*Path);
	TestFalse(TEXT("A missing file does not load"), Build->LoadPiecesFromFile(Path, Error, &Skipped));
	TestTrue(TEXT("...and says so"), Error.Contains(TEXT("could not read")));
	TestEqual(TEXT("...and leaves the base alone"), DescribePieces(Build), Before);

	// An empty base saves and loads too.
	Build->RemoveAllPieces();
	const FString Empty = Build->SavePiecesToString();
	TestTrue(TEXT("Something placed"), Build->PlacePiece(SaveTestPiece(EAAPieceType::Stove, FIntVector(0, 0, 0), 0)) != 0);
	TestTrue(TEXT("The empty save loads"), Build->LoadPiecesFromString(Empty, Error, &Skipped));
	TestEqual(TEXT("...to an empty base"), Build->GetPieces().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveRefusesDamageTest, "AboveAmbient.Save.DamagedSavesAreRefused", AATests::Flags)
bool FAASaveRefusesDamageTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}
	Build->SetVisualsEnabled(false);
	TestEqual(TEXT("Hut pieces"), Build->PlaceSmallHut(FIntVector(0, 0, 0)) > 0, true);
	const FString Before = DescribePieces(Build);

	const TCHAR* Head = TEXT("{ \"format\": \"AboveAmbient pieces\", \"version\": 1, \"pieces\": [");
	const TCHAR* Good = TEXT("{ \"type\": \"Stove\", \"x\": 30, \"y\": 30, \"z\": 0, \"rotation\": 0, \"doorOpen\": false }");

	struct FCase
	{
		const TCHAR* What;
		FString Text;
		const TCHAR* ErrorPart;
	};
	const FCase Cases[] = {
		{ TEXT("empty text"), TEXT(""), TEXT("not JSON") },
		{ TEXT("not JSON"), TEXT("pieces: many"), TEXT("not JSON") },
		{ TEXT("cut off in the middle"), FString(Head) + Good + TEXT(", { \"type\": \"Wa"), TEXT("not JSON") },
		{ TEXT("some other JSON"), TEXT("{ \"hello\": 1 }"), TEXT("not a save file of placed pieces") },
		{ TEXT("another format name"), TEXT("{ \"format\": \"something else\", \"version\": 1, \"pieces\": [] }"), TEXT("not a save file of placed pieces") },
		{ TEXT("no version"), TEXT("{ \"format\": \"AboveAmbient pieces\", \"pieces\": [] }"), TEXT("no version") },
		{ TEXT("a newer version"), TEXT("{ \"format\": \"AboveAmbient pieces\", \"version\": 2, \"pieces\": [] }"), TEXT("version 2") },
		{ TEXT("version 0"), TEXT("{ \"format\": \"AboveAmbient pieces\", \"version\": 0, \"pieces\": [] }"), TEXT("version 0") },
		{ TEXT("no list of pieces"), TEXT("{ \"format\": \"AboveAmbient pieces\", \"version\": 1 }"), TEXT("no list of pieces") },
		{ TEXT("pieces is not a list"), TEXT("{ \"format\": \"AboveAmbient pieces\", \"version\": 1, \"pieces\": 5 }"), TEXT("no list of pieces") },
		{ TEXT("a piece that is a number"), FString(Head) + Good + TEXT(", 7 ] }"), TEXT("piece 2 is not an object") },
		{ TEXT("an unknown type"), FString(Head) + TEXT("{ \"type\": \"Castle\", \"x\": 0, \"y\": 0, \"z\": 0, \"rotation\": 0, \"doorOpen\": false } ] }"), TEXT("piece 1 has an unknown type") },
		{ TEXT("a type in the wrong case"), FString(Head) + TEXT("{ \"type\": \"stove\", \"x\": 0, \"y\": 0, \"z\": 0, \"rotation\": 0, \"doorOpen\": false } ] }"), TEXT("unknown type") },
		{ TEXT("no type"), FString(Head) + TEXT("{ \"x\": 0, \"y\": 0, \"z\": 0, \"rotation\": 0, \"doorOpen\": false } ] }"), TEXT("unknown type") },
		{ TEXT("a missing coordinate"), FString(Head) + TEXT("{ \"type\": \"Stove\", \"x\": 0, \"z\": 0, \"rotation\": 0, \"doorOpen\": false } ] }"), TEXT("no usable position") },
		{ TEXT("half a metre"), FString(Head) + TEXT("{ \"type\": \"Stove\", \"x\": 0.5, \"y\": 0, \"z\": 0, \"rotation\": 0, \"doorOpen\": false } ] }"), TEXT("no usable position") },
		{ TEXT("a coordinate as text"), FString(Head) + TEXT("{ \"type\": \"Stove\", \"x\": \"three\", \"y\": 0, \"z\": 0, \"rotation\": 0, \"doorOpen\": false } ] }"), TEXT("no usable position") },
		{ TEXT("a coordinate far too large"), FString(Head) + TEXT("{ \"type\": \"Stove\", \"x\": 1e30, \"y\": 0, \"z\": 0, \"rotation\": 0, \"doorOpen\": false } ] }"), TEXT("no usable position") },
		{ TEXT("rotation 4"), FString(Head) + TEXT("{ \"type\": \"Wall\", \"x\": 0, \"y\": 0, \"z\": 0, \"rotation\": 4, \"doorOpen\": false } ] }"), TEXT("no usable rotation") },
		{ TEXT("rotation -1"), FString(Head) + TEXT("{ \"type\": \"Wall\", \"x\": 0, \"y\": 0, \"z\": 0, \"rotation\": -1, \"doorOpen\": false } ] }"), TEXT("no usable rotation") },
		{ TEXT("no door state"), FString(Head) + TEXT("{ \"type\": \"Wall\", \"x\": 0, \"y\": 0, \"z\": 0, \"rotation\": 1 } ] }"), TEXT("door") },
		{ TEXT("a good piece and then a bad one"), FString(Head) + Good + TEXT(", { \"type\": \"Wall\", \"x\": 0, \"y\": 0, \"z\": 0, \"rotation\": 9, \"doorOpen\": false } ] }"), TEXT("piece 2 has no usable rotation") },
	};
	for (const FCase& Case : Cases)
	{
		FString Error;
		int32 Skipped = -1;
		const bool bLoaded = Build->LoadPiecesFromString(Case.Text, Error, &Skipped);
		TestFalse(FString::Printf(TEXT("Refused: %s"), Case.What), bLoaded);
		TestTrue(FString::Printf(TEXT("%s: the reason mentions \"%s\" (it says \"%s\")"), Case.What, Case.ErrorPart, *Error), Error.Contains(Case.ErrorPart));
		TestEqual(FString::Printf(TEXT("%s: the base is untouched"), Case.What), DescribePieces(Build), Before);
	}
	AddInfo(FString::Printf(TEXT("%d damaged saves refused, each leaving the base untouched"), static_cast<int32>(UE_ARRAY_COUNT(Cases))));

	// Well-formed pieces that do not fit are left out and counted; the rest load.
	const FString Misfits = FString(Head) + Good
		+ TEXT(", { \"type\": \"Stove\", \"x\": 30, \"y\": 30, \"z\": 0, \"rotation\": 0, \"doorOpen\": false }")       // on top of the first
		+ TEXT(", { \"type\": \"Stove\", \"x\": 500, \"y\": 0, \"z\": 0, \"rotation\": 0, \"doorOpen\": false }")       // outside the build area
		+ TEXT(", { \"type\": \"DoorWall\", \"x\": 40, \"y\": 40, \"z\": 0, \"rotation\": 2, \"doorOpen\": true }")
		+ TEXT(", { \"type\": \"Stove\", \"x\": 34, \"y\": 30, \"z\": 0, \"rotation\": 0, \"doorOpen\": true } ] }");   // a stove has no door: ignored
	FString Error;
	int32 Skipped = -1;
	TestTrue(TEXT("A save with two misfits loads"), Build->LoadPiecesFromString(Misfits, Error, &Skipped));
	TestEqual(TEXT("Two pieces left out"), Skipped, 2);
	TestEqual(TEXT("Three pieces loaded"), Build->GetPieces().Num(), 3);
	TestEqual(TEXT("What loaded"), DescribePieces(Build), FString(TEXT("Stove@30,30,0 r0 shut; DoorWall@40,40,0 r2 open; Stove@34,30,0 r0 shut; ")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveKeysTest, "AboveAmbient.Save.Keys", AATests::Flags)
bool FAASaveKeysTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	AAAPlayerController* Controller = World->SpawnActor<AAAPlayerController>();
	if (!TestNotNull(TEXT("Controller"), Controller))
	{
		return false;
	}
	const UInputMappingContext* Context = Controller->GetMappingContext();
	if (!TestNotNull(TEXT("Mapping context"), Context))
	{
		return false;
	}
	auto ActionOf = [Context](const FKey& Key) -> FString
	{
		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			if (Mapping.Key == Key && Mapping.Action)
			{
				return Mapping.Action->GetName();
			}
		}
		return FString();
	};
	TestEqual(TEXT("F6"), ActionOf(EKeys::F6), FString(TEXT("IA_QuickSave")));
	TestEqual(TEXT("F7"), ActionOf(EKeys::F7), FString(TEXT("IA_QuickLoad")));
	TestTrue(TEXT("The quick save is under the project's Saved folder"),
		UAABuildSubsystem::GetQuickSavePath().StartsWith(FPaths::ProjectSavedDir()) && UAABuildSubsystem::GetQuickSavePath().EndsWith(TEXT("SaveGames/pieces.json")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveLargeBaseTest, "AboveAmbient.Save.LargeBaseLoadsQuickly", AATests::Flags)
bool FAASaveLargeBaseTest::RunTest(const FString& Parameters)
{
	// With the pieces drawn, as in the game: every other test of saving switches the drawing off.
	AATests::FTestWorld World(false);
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}
	// 400 foundations in a 20 x 20 square, a stove on each, and a wall on every second one: 1,000 pieces.
	int32 Asked = 0;
	const double BuildStart = FPlatformTime::Seconds();
	for (int32 Row = 0; Row < 20; ++Row)
	{
		for (int32 Column = 0; Column < 20; ++Column)
		{
			const FIntVector At(-40 + 4 * Column, -40 + 4 * Row, 0);
			Build->PlacePiece(SaveTestPiece(EAAPieceType::Foundation, At, 0));
			Build->PlacePiece(SaveTestPiece(EAAPieceType::Stove, At + FIntVector(1, 1, 0), 0));
			Asked += 2;
			if ((Row + Column) % 2 == 0)
			{
				Build->PlacePiece(SaveTestPiece(EAAPieceType::Wall, At + FIntVector(4, 0, 0), 0));
				++Asked;
			}
		}
	}
	const double BuildSeconds = FPlatformTime::Seconds() - BuildStart;
	const int32 PieceCount = Build->GetPieces().Num();
	TestEqual(TEXT("Pieces in the large base"), PieceCount, 1000);
	TestEqual(TEXT("Every piece asked for was placed"), PieceCount, Asked);
	const FString Before = DescribePieces(Build);
	const FString Saved = Build->SavePiecesToString();

	FString Error;
	int32 Skipped = -1;
	const double LoadStart = FPlatformTime::Seconds();
	const bool bLoaded = Build->LoadPiecesFromString(Saved, Error, &Skipped);
	const double LoadSeconds = FPlatformTime::Seconds() - LoadStart;
	AddInfo(FString::Printf(TEXT("1,000 pieces, drawn: placed one by one in %.2f s, loaded from a save of %d characters in %.2f s"), BuildSeconds, Saved.Len(), LoadSeconds));
	TestTrue(TEXT("The large save loads"), bLoaded);
	TestEqual(TEXT("Nothing left out"), Skipped, 0);
	TestEqual(TEXT("Every piece is back"), DescribePieces(Build), Before);
	TestTrue(FString::Printf(TEXT("Loading 1,000 pieces takes under 2 s (%.2f s)"), LoadSeconds), LoadSeconds < 2.0);
	return true;
}

#endif
