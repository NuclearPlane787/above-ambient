#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAFastTime.h"
#include "AAGameWindows.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAMachineRenderer.h"
#include "AAPieceYard.h"
#include "AAPlayerController.h"
#include "AASaveSubsystem.h"
#include "AASimWorld.h"
#include "AATimeOfDaySubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformTime.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Misc/ScopeLock.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include <limits>

// Saving, version 2 (spec 004, B7): F6 and F7 bring back the whole game, or change nothing.

namespace AASaveTest
{
	/** Number, type, place, turn and door of every piece, in order: what a save must bring back. */
	FString DescribePieces(const UAABuildSubsystem* Build)
	{
		FString Text;
		for (const FAAPiece& Piece : Build->GetPieces())
		{
			Text += FString::Printf(TEXT("%d %s@%d,%d,%d r%d %s; "), Piece.Id, AABuild::TypeId(Piece.Type), Piece.Origin.X, Piece.Origin.Y, Piece.Origin.Z,
				static_cast<int32>(Piece.Rotation), Piece.bDoorOpen ? TEXT("open") : TEXT("shut"));
		}
		return Text;
	}

	FAAPiece Piece(EAAPieceType Type, const FIntVector& Origin, uint8 Rotation = 0)
	{
		FAAPiece Out;
		Out.Type = Type;
		Out.Origin = Origin;
		Out.Rotation = Rotation;
		return Out;
	}

	/** A world with everything that is saved in it. */
	struct FGame
	{
		explicit FGame(bool bVisuals = false)
			: World(false)
			, Build(World->GetSubsystem<UAABuildSubsystem>())
			, Heat(World->GetSubsystem<UAAHeatBridgeSubsystem>())
			, Clock(World->GetSubsystem<UAATimeOfDaySubsystem>())
			, Saves(World->GetSubsystem<UAASaveSubsystem>())
		{
			if (Build)
			{
				Build->SetVisualsEnabled(bVisuals);
			}
		}
		bool IsReady() const { return Build && Heat && Heat->IsReady() && Clock && Saves; }

		/** The first door wall (or the first piece of another type). */
		int32 Find(EAAPieceType Type) const
		{
			const FAAPiece* Found = Build->GetPieces().FindByPredicate([Type](const FAAPiece& Each) { return Each.Type == Type; });
			return Found ? Found->Id : 0;
		}

		AATests::FTestWorld World;
		UAABuildSubsystem* Build;
		UAAHeatBridgeSubsystem* Heat;
		UAATimeOfDaySubsystem* Clock;
		UAASaveSubsystem* Saves;
	};

	/** The hut with its stove and its door open, a bloomery, walls in all four turns and the field station. */
	void BuildBase(FAutomationTestBase& Test, FGame& Game)
	{
		Test.TestEqual(TEXT("Hut pieces"), FAAPieceYard::PlaceStoveHut(*Game.Build, FIntVector(-4, -4, 0)), FAAPieceYard::StoveHutPieces);
		Test.TestTrue(TEXT("The hut's door opens"), Game.Build->SetDoorOpen(Game.Find(EAAPieceType::DoorWall), true));
		Test.TestTrue(TEXT("Bloomery placed"), Game.Build->PlacePiece(Piece(EAAPieceType::Bloomery, FIntVector(12, 0, 0))) != 0);
		for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
		{
			Test.TestTrue(TEXT("Wall placed"), Game.Build->PlacePiece(Piece(EAAPieceType::Wall, FIntVector(20 + 8 * Rotation, 20, 0), Rotation)) != 0);
		}
		Test.TestTrue(TEXT("A foundation at the edge of the build area"), Game.Build->PlacePiece(Piece(EAAPieceType::Foundation, FIntVector(-64, 60, 0))) != 0);
		Test.TestEqual(TEXT("Station pieces"), Game.Build->PlaceFieldStation(FIntVector(-24, -4, 0)), 8);
	}

	/** Reads a save, lets Change at one of its parts, and writes it again. */
	FString Damage(const FString& Text, const TCHAR* Part, TFunctionRef<void(FJsonObject&)> Change)
	{
		TSharedPtr<FJsonObject> Root;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root);
		Change(Part ? *Root->GetObjectField(Part) : *Root);
		FString Out;
		FJsonSerializer::Serialize(Root.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
		return Out;
	}
	/** Keeps what the game writes into its log while this lives. */
	class FLogKept : public FOutputDevice
	{
	public:
		FLogKept() { GLog->AddOutputDevice(this); }
		virtual ~FLogKept() override { GLog->RemoveOutputDevice(this); }
		virtual void Serialize(const TCHAR* Line, ELogVerbosity::Type, const FName& Category) override
		{
			static const FName Ours(TEXT("LogAboveAmbient"));
			if (Category == Ours)
			{
				FScopeLock Lock(&Section);
				Text += FString(Line) + TEXT("\n");
			}
		}
		virtual bool CanBeUsedOnAnyThread() const override { return true; }
		virtual bool CanBeUsedOnMultipleThreads() const override { return true; }
		FString Read() const
		{
			GLog->FlushThreadedLogs();
			FScopeLock Lock(&Section);
			return Text;
		}

	private:
		mutable FCriticalSection Section;
		FString Text;
	};

	/** A number in the entry of a piece in a save, or -1 if there is none. */
	double NumberOfPiece(const FString& Saved, int32 Id, const TCHAR* Field)
	{
		double Number = -1.0;
		Damage(Saved, TEXT("pieces"), [&](FJsonObject& Part)
		{
			for (const TSharedPtr<FJsonValue>& Each : Part.GetArrayField(TEXT("list")))
			{
				const TSharedPtr<FJsonObject> Entry = Each->AsObject();
				if (static_cast<int32>(Entry->GetNumberField(TEXT("id"))) == Id && !Entry->TryGetNumberField(Field, Number))
				{
					Number = -1.0;
				}
			}
		});
		return Number;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveRoundTripTest, "AboveAmbient.Save.PiecesRoundTrip", AATests::Flags)
bool FAASaveRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace AASaveTest;
	FGame Game;
	if (!TestTrue(TEXT("Subsystems"), Game.IsReady()))
	{
		return false;
	}
	UAABuildSubsystem* Build = Game.Build;
	UAAHeatBridgeSubsystem* Heat = Game.Heat;
	BuildBase(*this, Game);
	// A gap in the numbers: a piece built and removed again. The next number is not one more than the last in the list.
	TestTrue(TEXT("Built and removed"), Build->RemovePiece(Build->PlacePiece(Piece(EAAPieceType::Stove, FIntVector(40, -20, 0)))));
	const int32 PieceCount = Build->GetPieces().Num();
	TestEqual(TEXT("Pieces in the base"), PieceCount, 32);
	const FString Before = DescribePieces(Build);
	const int32 Store = Build->GetStationStore();
	const int32 Board = Build->GetStationBoard();
	TestTrue(TEXT("The station has its store and board"), Store != 0 && Board != 0);
	const FAAPiece DoorBefore = *Build->FindPiece(Game.Find(EAAPieceType::DoorWall));
	const FIntVector StoveCell(1, -2, 0);
	bool bOpen = false;
	TestTrue(TEXT("Before: the stove stands in its cell"), Heat->IsMachineCell(StoveCell));
	TestTrue(TEXT("Before: the door is open in the sim"), Heat->GetOpeningState(DoorBefore.Id, bOpen) && bOpen);

	// Save.
	const FString Saved = Game.Saves->SaveToString();
	AddInfo(FString::Printf(TEXT("A save of %d pieces is %d kB"), PieceCount, Saved.Len() / 1024));
	TestTrue(TEXT("The save says what it is"), Saved.Contains(TEXT("\"format\": \"AboveAmbient game\"")));
	TestTrue(TEXT("The save carries its version"), Saved.Contains(FString::Printf(TEXT("\"version\": %d"), UAASaveSubsystem::SaveVersion)));
	TestTrue(TEXT("Saving twice gives the same text"), Game.Saves->SaveToString() == Saved);
	TestNull(TEXT("Nothing is in hand outside a load"), Game.Saves->FindSectionInHand(TEXT("pieces")));

	// Change the base, then load: the saved base is back, piece for piece.
	Build->RemoveAllPieces();
	TestEqual(TEXT("Emptied"), Build->GetPieces().Num(), 0);
	TestTrue(TEXT("Emptied: the stove's cell is air"), Heat->IsAirCell(StoveCell));
	TestTrue(TEXT("Something else built meanwhile"), Build->PlacePiece(Piece(EAAPieceType::Stove, FIntVector(0, 0, 0))) != 0);
	FString Error;
	TestTrue(TEXT("The save loads"), Game.Saves->LoadFromString(Saved, Error));
	TestEqual(TEXT("No error text"), Error, FString());
	TestFalse(TEXT("The loading is over"), Build->IsLoading());
	TestEqual(TEXT("Every piece is back: number, type, place, turn, door"), DescribePieces(Build), Before);
	TestEqual(TEXT("The station's store is known again"), Build->GetStationStore(), Store);
	TestEqual(TEXT("The station's board is known again"), Build->GetStationBoard(), Board);

	// The sim sees the loaded base as it saw the built one.
	TestTrue(TEXT("After: the stove stands in its cell"), Heat->IsMachineCell(StoveCell));
	TestTrue(TEXT("After: what was built meanwhile is gone"), Heat->IsAirCell(FIntVector(0, 0, 0)));
	bOpen = false;
	TestTrue(TEXT("After: the door is open"), Heat->GetOpeningState(DoorBefore.Id, bOpen) && bOpen);
	TestFalse(TEXT("After: the wall beside the doorway is there"), Heat->GetWallTypeName(AABuild::GetFaces(DoorBefore).Cells.Min, AABuild::GetFaces(DoorBefore).Axis).IsEmpty());
	TestTrue(TEXT("After: the bloomery stands in its cells"), Heat->IsMachineCell(FIntVector(12, 0, 0)));
	TestTrue(TEXT("Loads a second time, and saves the same text"), Game.Saves->LoadFromString(Saved, Error) && Game.Saves->SaveToString() == Saved);
	Heat->AdvanceSim(30.0, false, 300, 30.0);
	TestTrue(TEXT("After: the loaded stove heats"), Heat->GetCellCelsius(StoveCell) > Heat->GetAmbientCelsius() + 5.0);
	// The door still belongs to its opening.
	TestTrue(TEXT("After: the door shuts"), Build->SetDoorOpen(DoorBefore.Id, false) && Heat->GetOpeningState(DoorBefore.Id, bOpen) && !bOpen);
	// New numbers go on after the saved ones: none is given twice, not even that of a piece long gone.
	const int32 Next = Build->PlacePiece(Piece(EAAPieceType::Stove, FIntVector(40, 0, 0)));
	TestEqual(TEXT("The next piece gets the next number"), Next, PieceCount + 2);

	// Into another game, through a file.
	const FString Path = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("AATests"), TEXT("roundtrip.json"));
	TestTrue(TEXT("Loads"), Game.Saves->LoadFromString(Saved, Error));
	TestTrue(TEXT("Saved to a file"), Game.Saves->SaveToFile(Path, Error));
	TestFalse(TEXT("No half-written file is left"), IFileManager::Get().FileExists(*(Path + TEXT(".tmp"))));
	{
		FGame Other;
		Other.Build->PlaceFieldStation(FIntVector(0, 0, 0));
		TestTrue(TEXT("Loaded from the file"), Other.Saves->LoadFromFile(Path, Error));
		TestEqual(TEXT("Same pieces from the file"), DescribePieces(Other.Build), Before);
		TestTrue(TEXT("Same everything"), Other.Saves->SaveToString() == Saved);
		TestEqual(TEXT("...and the same station"), Other.Build->GetStationStore(), Store);
	}
	IFileManager::Get().Delete(*Path);
	TestFalse(TEXT("A missing file does not load"), Game.Saves->LoadFromFile(Path, Error));
	TestTrue(TEXT("...and says so"), Error.Contains(TEXT("could not read")));
	TestTrue(TEXT("...and leaves the game alone"), Game.Saves->SaveToString() == Saved);

	// An empty world saves and loads too, and knows no station.
	Build->RemoveAllPieces();
	const FString Empty = Game.Saves->SaveToString();
	TestTrue(TEXT("The station again"), Game.Saves->LoadFromString(Saved, Error) && Build->GetStationStore() == Store);
	TestTrue(TEXT("The empty save loads"), Game.Saves->LoadFromString(Empty, Error));
	TestEqual(TEXT("...to an empty world"), Build->GetPieces().Num(), 0);
	TestTrue(TEXT("...without a station"), Build->GetStationStore() == 0 && Build->GetStationBoard() == 0);
	TestTrue(TEXT("...and without machines"), Heat->GetStats().Machines == 0 && Heat->IsAirCell(StoveCell));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveGoesOnTest, "AboveAmbient.Save.ALoadedGameGoesOnAsTheSavedOne", AATests::Flags)
bool FAASaveGoesOnTest::RunTest(const FString& Parameters)
{
	using namespace AASaveTest;
	// In the evening, with fires, open vents and a door, a batch in the bloomery, and time running at uneven
	// frames: everything that may differ between a game and its copy.
	FGame Game;
	FGame Copy;
	if (!TestTrue(TEXT("Subsystems"), Game.IsReady() && Copy.IsReady()))
	{
		return false;
	}
	auto Frames = [](FGame& On, int32 Count, int32 Seed)
	{
		FRandomStream Random(Seed);
		for (int32 Frame = 0; Frame < Count; ++Frame)
		{
			On.World.Tick(1, Random.FRandRange(0.004f, 0.05f));
		}
	};
	const AATests::FSimBudget Budget(1000.0f);  // no step is lost to a busy PC: that would be a difference of the PC, not of the game
	Game.Clock->SetHours(19.3);
	BuildBase(*this, Game);
	// A hut with a vent in every wall and in the roof.
	for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
	{
		TestTrue(TEXT("Vent wall placed"), Game.Build->PlacePiece(Piece(EAAPieceType::WallVent, FIntVector(-40 + (Rotation == 0 ? 4 : 0), 20 + (Rotation == 1 ? 4 : 0), 0), Rotation)) != 0);
	}
	TestTrue(TEXT("Vent roof placed"), Game.Build->PlacePiece(Piece(EAAPieceType::RoofVent, FIntVector(-40, 20, AABuild::WallHeight))) != 0);
	TArray<int32> Vents;
	for (const FAAPiece& Each : Game.Build->GetPieces())
	{
		if (Each.Type == EAAPieceType::WallVent || Each.Type == EAAPieceType::RoofVent)
		{
			Vents.Insert(Each.Id, 0);  // the last first
		}
	}
	Game.Clock->SetGameSpeed(8.0);
	Copy.Clock->SetGameSpeed(8.0);
	Game.Heat->PutGoods(Game.Find(EAAPieceType::Store), { { TEXT("crushed_hematite"), 80.0 }, { TEXT("charcoal"), 150.0 } });  // the hut's, nearest to the bloomery
	Frames(Game, 500, 1);
	for (const int32 Vent : Vents)
	{
		TestTrue(TEXT("Vent opened"), Game.Build->SetDoorOpen(Vent, true));
		Frames(Game, 7, Vent);
	}
	Game.Heat->PutGoods(Game.Build->GetStationStore(), { { TEXT("brick"), 27.0 }, { TEXT("clay"), 40.123456 } });
	TestTrue(TEXT("Recipes set"), Game.Heat->SetRecipes(Game.Find(EAAPieceType::Bloomery), { TEXT("iron_bloom") }));
	TestTrue(TEXT("The stove is switched off"), Game.Heat->SetMachineOn(Game.Find(EAAPieceType::Stove), false));
	FAAMachineView InTheGame;
	TestTrue(TEXT("There is a batch in the bloomery, and fuel in its fire or a hearth hot enough"), Game.Heat->GetMachineView(Game.Find(EAAPieceType::Bloomery), InTheGame)
		&& InTheGame.Recipe == TEXT("iron_bloom") && InTheGame.Progress > 0.0 && InTheGame.HearthCelsius > 1000.0);

	// In the middle of a step.
	const FString Saved = Game.Saves->SaveToString();
	TestTrue(TEXT("Part of a step is owed"), Game.Clock->GetDrawnHours() != Game.Clock->GetHours());
	Copy.Build->PlaceFieldStation(FIntVector(8, 8, 0));
	Frames(Copy, 50, 5);
	FString Error;
	if (!TestTrue(TEXT("Loads into another game"), Copy.Saves->LoadFromString(Saved, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("The same step"), Copy.Heat->GetStepCount(), Game.Heat->GetStepCount());
	TestTrue(TEXT("The same time, to the last bit"), Copy.Clock->GetHours() == Game.Clock->GetHours() && Copy.Clock->GetDrawnHours() == Game.Clock->GetDrawnHours() && Copy.Clock->GetDay() == Game.Clock->GetDay());
	FAAGoods Goods;
	TestTrue(TEXT("The same goods"), Copy.Heat->GetStoreGoods(Copy.Build->GetStationStore(), Goods) && Goods.Count(TEXT("clay")) == 40.123456 && Goods.Count(TEXT("brick")) == 27.0);
	FAAMachineView View;
	TestTrue(TEXT("The same recipes"), Copy.Heat->GetMachineView(Copy.Find(EAAPieceType::Bloomery), View) && View.Recipes == TArray<FName>({ TEXT("iron_bloom") }) && View.bOn);
	TestTrue(TEXT("The same batch, as far on, and as hot"), View.Recipe == InTheGame.Recipe && View.Progress == InTheGame.Progress && View.HearthCelsius == InTheGame.HearthCelsius && View.Inside.Lines.Num() == InTheGame.Inside.Lines.Num()
		&& !View.Inside.Lines.ContainsByPredicate([&InTheGame](const FAAGoodsLine& Line) { return InTheGame.Inside.Count(Line.Item) != Line.Quantity; }));
	TestTrue(TEXT("The stove is off"), Copy.Heat->GetMachineView(Copy.Find(EAAPieceType::Stove), View) && !View.bOn);

	// Both go on through the same frames, and through the same changes.
	const uint64 StepsThen = Game.Heat->GetStepCount();
	for (FGame* Each : { &Game, &Copy })
	{
		Frames(*Each, 400, 11);
		Each->Build->SetDoorOpen(Vents[1], false);
		Each->Build->PlacePiece(Piece(EAAPieceType::Stove, FIntVector(-39, 21, 0)));
		Each->Build->RemovePiece(Each->Find(EAAPieceType::Bloomery));
		Frames(*Each, 400, 12);
	}
	TestTrue(FString::Printf(TEXT("A thousand steps on (%llu)"), Game.Heat->GetStepCount() - StepsThen), Game.Heat->GetStepCount() - StepsThen > 1000);
	int32 Different = 0;
	TArray<float> Mine;
	TArray<float> Theirs;
	const FAAGridBox Box = UAAHeatBridgeSubsystem::GetSimBox();
	for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
	{
		Game.Heat->CopyLayerKelvin(Z, Mine);
		Copy.Heat->CopyLayerKelvin(Z, Theirs);
		for (int32 Index = 0; Index < Mine.Num() && Index < Theirs.Num(); ++Index)
		{
			Different += Mine[Index] != Theirs[Index] ? 1 : 0;
		}
		Different += Mine.Num() != Theirs.Num() ? 1 : 0;
	}
	TestEqual(TEXT("Cells whose temperature differs in the last bit"), Different, 0);
	TestTrue(TEXT("All that is saved is the same, to the last bit"), Game.Saves->SaveToString() == Copy.Saves->SaveToString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveFrostTest, "AboveAmbient.Save.FrostAndGlowGoOnWhereTheyWere", AATests::Flags)
/**
 * Frost and the glow of a fire come and go in sim time (spec 004, B2), so a save holds how far they have come (B7): a
 * stove that was lit a moment ago is still white after F7 and only begins to glow, and a press put up a moment ago is
 * still clear. Once with the machines drawn, and once without a picture, where only the save tells.
 */
bool FAASaveFrostTest::RunTest(const FString& Parameters)
{
	using namespace AASaveTest;
	for (const bool bDrawn : { true, false })
	{
		if (bDrawn && !AAAMachineRenderer::IsAvailable())
		{
			AddInfo(TEXT("Content/Machines is not built: no machine is drawn"));
			continue;
		}
		FGame Game(bDrawn);
		FGame Copy(bDrawn);
		if (!TestTrue(TEXT("Subsystems"), Game.IsReady() && Copy.IsReady()))
		{
			return false;
		}
		const FString How = bDrawn ? TEXT("drawn: ") : TEXT("without a picture: ");
		// The frost and the heat number that one sees, or else what is saved for them.
		auto See = [bDrawn](const FGame& In, int32 Id)
		{
			FAAMachineNumbers Numbers;
			Numbers.Frost = Numbers.Heat = -1.0;
			if (bDrawn && In.Build->GetMachineRenderer())
			{
				In.Build->GetMachineRenderer()->GetNumbers(Id, Numbers);
			}
			else if (!bDrawn)
			{
				const FString Text = In.Saves->SaveToString();
				Numbers.Frost = NumberOfPiece(Text, Id, TEXT("frost"));
				Numbers.Heat = NumberOfPiece(Text, Id, TEXT("fire"));
			}
			return Numbers;
		};
		auto SameIn = [&](const TCHAR* When, const FGame& A, const FGame& B, std::initializer_list<int32> Ids)
		{
			for (const int32 Id : Ids)
			{
				const FAAMachineNumbers Mine = See(A, Id);
				const FAAMachineNumbers Theirs = See(B, Id);
				TestTrue(FString::Printf(TEXT("%s%s: piece %d has frost %.17g and %.17g, glow %.17g and %.17g"), *How, When, Id, Mine.Frost, Theirs.Frost, Mine.Heat, Theirs.Heat),
					Mine.Frost >= 0.0 && Mine.Frost == Theirs.Frost && Mine.Heat == Theirs.Heat);
			}
		};

		// The coldest hour. A stove has stood in it for two minutes, without a fire.
		Game.Clock->SetHours(4.0);
		Game.Heat->AdvanceSim(1.0, true);
		const int32 Store = Game.Build->PlacePiece(Piece(EAAPieceType::Store, FIntVector(10, 10, 0)));
		const int32 Stove = Game.Build->PlacePiece(Piece(EAAPieceType::Stove, FIntVector(14, 10, 0)));
		Game.Heat->PutGoods(Store, { { TEXT("timber"), 300.0 } });
		Game.Heat->SetMachineOn(Stove, false);
		Game.Heat->AdvanceSim(120.0, true);
		TestEqual(How + TEXT("the stove is white"), See(Game, Stove).Frost, 1.0);
		TestEqual(How + TEXT("and dark"), See(Game, Stove).Heat, 0.0);

		// It is lit, a press is put up beside it, and six seconds later the game is saved.
		Game.Heat->SetMachineOn(Stove, true);
		const int32 Press = Game.Build->PlacePiece(Piece(EAAPieceType::Press, FIntVector(18, 10, 0)));
		Game.Heat->AdvanceSim(6.0, true);
		FAAMachineLook Look;
		TestTrue(How + TEXT("the stove burns, and its body is warm already"), Game.Heat->GetMachineLook(Stove, Look) && Look.Fire > 0.9 && Look.BodyCelsius > 5.0);
		const FAAMachineNumbers StoveThen = See(Game, Stove);
		const FAAMachineNumbers PressThen = See(Game, Press);
		TestTrue(FString::Printf(TEXT("%sit is still white (%.3f) and begins to glow (%.3f)"), *How, StoveThen.Frost, StoveThen.Heat), StoveThen.Frost > 0.6 && StoveThen.Frost < 0.95 && StoveThen.Heat > 0.2 && StoveThen.Heat < 0.75);
		TestTrue(FString::Printf(TEXT("%sthe press is still clear (%.3f)"), *How, PressThen.Frost), PressThen.Frost > 0.03 && PressThen.Frost < 0.1);
		const FString Saved = Game.Saves->SaveToString();

		// Loaded into another game, both go on alike, also for what is built before the next step.
		FString Error;
		if (!TestTrue(How + TEXT("loads"), Copy.Saves->LoadFromString(Saved, Error)))
		{
			AddError(Error);
			return false;
		}
		TestTrue(How + TEXT("saved again it is the same"), Copy.Saves->SaveToString() == Saved);
		int32 Crusher = 0;
		for (FGame* Each : { &Game, &Copy })
		{
			Crusher = Each->Build->PlacePiece(Piece(EAAPieceType::Crusher, FIntVector(24, 10, 0)));
			Each->Heat->AdvanceSim(0.1, true);
		}
		SameIn(TEXT("a step later"), Game, Copy, { Store, Stove, Press, Crusher });
		TestTrue(How + TEXT("the stove is as white as it was"), FMath::Abs(See(Copy, Stove).Frost - StoveThen.Frost) < 0.005);
		TestTrue(How + TEXT("and glows no more than it did"), FMath::Abs(See(Copy, Stove).Heat - StoveThen.Heat) < 0.015);
		TestTrue(How + TEXT("the press is as clear as it was"), FMath::Abs(See(Copy, Press).Frost - PressThen.Frost) < 0.005);
		for (FGame* Each : { &Game, &Copy })
		{
			Each->Heat->AdvanceSim(10.0, true);
		}
		SameIn(TEXT("ten seconds later"), Game, Copy, { Store, Stove, Press, Crusher });
		TestTrue(How + TEXT("and all else"), Game.Saves->SaveToString() == Copy.Saves->SaveToString());

		// F7 in the game itself, when all that is over.
		Game.Heat->AdvanceSim(120.0, true);
		TestTrue(How + TEXT("the stove is clear now, and the press white"), See(Game, Stove).Frost == 0.0 && See(Game, Press).Frost == 1.0);
		TestTrue(How + TEXT("the older game loads"), Game.Saves->LoadFromString(Saved, Error));
		Game.Heat->AdvanceSim(0.1, true);
		TestTrue(How + TEXT("the stove is white again"), FMath::Abs(See(Game, Stove).Frost - StoveThen.Frost) < 0.005 && FMath::Abs(See(Game, Stove).Heat - StoveThen.Heat) < 0.015);
		TestTrue(How + TEXT("and the press clear"), FMath::Abs(See(Game, Press).Frost - PressThen.Frost) < 0.005);

		// A save from before these numbers: every machine looks at once as its temperature and its fire call for.
		const FString Old = Damage(Saved, TEXT("pieces"), [](FJsonObject& Part)
		{
			for (const TSharedPtr<FJsonValue>& Each : Part.GetArrayField(TEXT("list")))
			{
				Each->AsObject()->RemoveField(TEXT("frost"));
				Each->AsObject()->RemoveField(TEXT("fire"));
			}
		});
		TestTrue(How + TEXT("an older save loads"), Copy.Saves->LoadFromString(Old, Error));
		TestTrue(How + TEXT("and is saved as it came"), Copy.Saves->SaveToString() == Old);
		Copy.Heat->AdvanceSim(0.1, true);
		for (const int32 Id : { Store, Stove, Press })
		{
			TestTrue(TEXT("a look"), Copy.Heat->GetMachineLook(Id, Look));
			TestEqual(FString::Printf(TEXT("%spiece %d has its frost at once"), *How, Id), See(Copy, Id).Frost, AAFrost::Target(Look.BodyCelsius), 1.0e-12);
		}
		TestTrue(How + TEXT("and the stove its glow"), See(Copy, Stove).Heat > 0.75);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveRefusesDamageTest, "AboveAmbient.Save.DamagedSavesAreRefused", AATests::Flags)
bool FAASaveRefusesDamageTest::RunTest(const FString& Parameters)
{
	using namespace AASaveTest;
	FGame Game;
	if (!TestTrue(TEXT("Subsystems"), Game.IsReady()))
	{
		return false;
	}
	BuildBase(*this, Game);
	Game.Heat->AdvanceSim(1.0, true);
	Game.Heat->PutGoods(Game.Build->GetStationStore(), { { TEXT("clay"), 40.0 } });
	const FString Good = Game.Saves->SaveToString();

	// Something else has happened since, and stays if a file is refused.
	TestTrue(TEXT("One more stove"), Game.Build->PlacePiece(Piece(EAAPieceType::Stove, FIntVector(40, 0, 0))) != 0);
	Game.Heat->AdvanceSim(1.0, true);
	const FString Before = Game.Saves->SaveToString();
	const uint32 Revision = Game.Build->GetRevision();
	int32 Refused = 0;
	auto Refuse = [&](const TCHAR* What, const FString& Text, const TCHAR* ErrorPart)
	{
		FString Error;
		TestFalse(FString::Printf(TEXT("Refused: %s"), What), Game.Saves->LoadFromString(Text, Error));
		TestTrue(FString::Printf(TEXT("%s: the reason mentions \"%s\" (it says \"%s\")"), What, ErrorPart, *Error), Error.Contains(ErrorPart));
		TestEqual(FString::Printf(TEXT("%s: no piece was touched"), What), Game.Build->GetRevision(), Revision);
		TestTrue(FString::Printf(TEXT("%s: the game is untouched"), What), Game.Saves->SaveToString() == Before);
		++Refused;
	};
	auto Number = [](double Value) { return MakeShared<FJsonValueNumber>(Value); };

	Refuse(TEXT("empty text"), TEXT(""), TEXT("not JSON"));
	Refuse(TEXT("not JSON"), TEXT("pieces: many"), TEXT("not JSON"));
	Refuse(TEXT("cut off in the middle"), Good.Left(Good.Len() / 2), TEXT("not JSON"));
	Refuse(TEXT("some other JSON"), TEXT("{ \"hello\": 1 }"), TEXT("not a saved game"));
	Refuse(TEXT("the old save of pieces"), TEXT("{ \"format\": \"AboveAmbient pieces\", \"version\": 1, \"pieces\": [] }"), TEXT("not a saved game"));
	Refuse(TEXT("a newer version"), Damage(Good, nullptr, [&](FJsonObject& Root) { Root.SetNumberField(TEXT("version"), 3); }), TEXT("version 3"));
	for (const TCHAR* Part : { TEXT("pieces"), TEXT("sim"), TEXT("clock") })
	{
		Refuse(Part, Damage(Good, nullptr, [&](FJsonObject& Root) { Root.RemoveField(Part); }), TEXT("no part named"));
		Refuse(Part, Damage(Good, nullptr, [&](FJsonObject& Root) { Root.SetObjectField(Part, MakeShared<FJsonObject>()); }), Part);
	}

	// Pieces.
	auto InPiece = [&](const TCHAR* What, int32 Index, TFunctionRef<void(FJsonObject&)> Change, const TCHAR* ErrorPart)
	{
		Refuse(What, Damage(Good, TEXT("pieces"), [&](FJsonObject& Part) { Change(*Part.GetArrayField(TEXT("list"))[Index]->AsObject()); }), ErrorPart);
	};
	int32 DoorAt = 0;
	int32 StoveAt = 0;
	for (int32 Index = 0; Index < Game.Build->GetPieces().Num(); ++Index)
	{
		DoorAt = Game.Build->GetPieces()[Index].Id == Game.Find(EAAPieceType::DoorWall) ? Index : DoorAt;
		StoveAt = Game.Build->GetPieces()[Index].Id == Game.Find(EAAPieceType::Stove) ? Index : StoveAt;
	}
	const FString StoveName = FString::Printf(TEXT("piece %d "), StoveAt + 1);
	InPiece(TEXT("an unknown type"), StoveAt, [&](FJsonObject& P) { P.SetStringField(TEXT("type"), TEXT("Castle")); }, *(StoveName + TEXT("has an unknown type")));
	InPiece(TEXT("a type in the wrong case"), StoveAt, [&](FJsonObject& P) { P.SetStringField(TEXT("type"), TEXT("stove")); }, TEXT("unknown type"));
	InPiece(TEXT("no type"), StoveAt, [&](FJsonObject& P) { P.RemoveField(TEXT("type")); }, TEXT("unknown type"));
	InPiece(TEXT("no number"), StoveAt, [&](FJsonObject& P) { P.RemoveField(TEXT("id")); }, TEXT("no number of its own"));
	InPiece(TEXT("number 0"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("id"), 0); }, TEXT("no number of its own"));
	InPiece(TEXT("the number of another"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("id"), 1); }, TEXT("no number of its own"));
	InPiece(TEXT("a number still to be given"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("id"), 5000); }, TEXT("no number of its own"));
	InPiece(TEXT("a missing coordinate"), StoveAt, [&](FJsonObject& P) { P.RemoveField(TEXT("y")); }, TEXT("no usable position"));
	InPiece(TEXT("half a metre"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("x"), 0.5); }, TEXT("no usable position"));
	InPiece(TEXT("a coordinate as text"), StoveAt, [&](FJsonObject& P) { P.SetStringField(TEXT("x"), TEXT("3")); }, TEXT("no usable position"));
	InPiece(TEXT("a coordinate far too large"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("x"), 1.0e30); }, TEXT("no usable position"));
	InPiece(TEXT("turn 4"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("turn"), 4); }, TEXT("no usable turn"));
	InPiece(TEXT("turn -1"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("turn"), -1); }, TEXT("no usable turn"));
	InPiece(TEXT("frost as text"), StoveAt, [&](FJsonObject& P) { P.SetStringField(TEXT("frost"), TEXT("0.5")); }, *(StoveName + TEXT("has no usable frost")));
	InPiece(TEXT("less than no frost"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("frost"), -0.01); }, TEXT("no usable frost"));
	InPiece(TEXT("more than all of it"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("frost"), 1.01); }, TEXT("no usable frost"));
	InPiece(TEXT("frost that is null"), StoveAt, [&](FJsonObject& P) { P.SetField(TEXT("frost"), MakeShared<FJsonValueNull>()); }, TEXT("no usable frost"));
	InPiece(TEXT("a fire that burns backwards"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("fire"), -1.0); }, TEXT("no usable frost"));
	InPiece(TEXT("a fire as high as the sky"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("fire"), 1.0e30); }, TEXT("no usable frost"));
	InPiece(TEXT("frost, and nothing about the fire"), StoveAt, [&](FJsonObject& P) { P.RemoveField(TEXT("fire")); }, TEXT("no usable frost"));
	InPiece(TEXT("frost that is not a number"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("frost"), std::numeric_limits<double>::quiet_NaN()); }, TEXT("no usable frost"));
	InPiece(TEXT("a door that is neither open nor shut"), DoorAt, [&](FJsonObject& P) { P.RemoveField(TEXT("open")); }, TEXT("whether it is open"));
	InPiece(TEXT("a stove outside the area"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("x"), 500); }, TEXT("does not fit"));
	InPiece(TEXT("a stove in the air"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("z"), 7); }, TEXT("does not fit"));
	InPiece(TEXT("a stove in the bloomery"), StoveAt + 1, [&](FJsonObject& P) { P.SetNumberField(TEXT("x"), 0); P.SetNumberField(TEXT("y"), -3); }, TEXT("does not fit"));
	Refuse(TEXT("pieces is not a list"), Damage(Good, TEXT("pieces"), [&](FJsonObject& P) { P.SetNumberField(TEXT("list"), 5); }), TEXT("no list of pieces"));
	Refuse(TEXT("a piece that is a number"), Damage(Good, TEXT("pieces"), [&](FJsonObject& P) { P.SetArrayField(TEXT("list"), { Number(7) }); }), TEXT("piece 1 is not an object"));
	Refuse(TEXT("no next number"), Damage(Good, TEXT("pieces"), [&](FJsonObject& P) { P.RemoveField(TEXT("next_id")); }), TEXT("no usable number"));
	Refuse(TEXT("a station store that is a wall"), Damage(Good, TEXT("pieces"), [&](FJsonObject& P) { P.SetNumberField(TEXT("station_store"), 2); }), TEXT("station's store"));
	Refuse(TEXT("a station board that is gone"), Damage(Good, TEXT("pieces"), [&](FJsonObject& P) { P.SetNumberField(TEXT("station_board"), 4000); }), TEXT("station's store or board"));

	// The clock.
	auto InClock = [&](const TCHAR* What, TFunctionRef<void(FJsonObject&)> Change) { Refuse(What, Damage(Good, TEXT("clock"), Change), TEXT("clock: ")); };
	InClock(TEXT("24 o'clock"), [&](FJsonObject& P) { P.SetNumberField(TEXT("hours"), 24.0); });
	InClock(TEXT("before midnight"), [&](FJsonObject& P) { P.SetNumberField(TEXT("hours"), -0.1); });
	InClock(TEXT("half a day"), [&](FJsonObject& P) { P.SetNumberField(TEXT("day"), 1.5); });
	InClock(TEXT("an hour as text"), [&](FJsonObject& P) { P.SetStringField(TEXT("hours"), TEXT("9")); });

	// The sim.
	auto InSim = [&](const TCHAR* What, TFunctionRef<void(FJsonObject&)> Change, const TCHAR* ErrorPart) { Refuse(What, Damage(Good, TEXT("sim"), Change), ErrorPart); };
	const FString Stove = FString::FromInt(Game.Find(EAAPieceType::Stove));
	const FString Bloomery = FString::FromInt(Game.Find(EAAPieceType::Bloomery));
	const FString Wall = FString::FromInt(Game.Find(EAAPieceType::Wall));
	const FString Store = FString::FromInt(Game.Build->GetStationStore());
	const FString Door = FString::FromInt(Game.Find(EAAPieceType::DoorWall));
	const FAAPiece* Loose = Game.Build->GetPieces().FindByPredicate([](const FAAPiece& Each) { return Each.Type == EAAPieceType::Wall && Each.Origin == FIntVector(20, 20, 0); });
	const FString LooseWall = Loose ? FString::FromInt(Loose->Id) : FString();
	InSim(TEXT("no data"), [&](FJsonObject& P) { P.SetStringField(TEXT("world"), TEXT("")); }, TEXT("damaged"));
	InSim(TEXT("data that is no text of bytes"), [&](FJsonObject& P) { P.SetStringField(TEXT("world"), TEXT("***")); }, TEXT("damaged"));
	InSim(TEXT("one letter changed"), [&](FJsonObject& P)
	{
		FString World = P.GetStringField(TEXT("world"));
		World[World.Len() / 2] = World[World.Len() / 2] == TEXT('A') ? TEXT('B') : TEXT('A');
		P.SetStringField(TEXT("world"), World);
	}, TEXT("damaged"));
	InSim(TEXT("data cut short"), [&](FJsonObject& P) { P.SetStringField(TEXT("world"), P.GetStringField(TEXT("world")).Left(4000)); }, TEXT("damaged"));
	InSim(TEXT("another size"), [&](FJsonObject& P) { P.SetNumberField(TEXT("world_bytes"), 1000); }, TEXT("damaged"));
	InSim(TEXT("an absurd size"), [&](FJsonObject& P) { P.SetNumberField(TEXT("world_bytes"), 2.0e9); }, TEXT("missing"));
	InSim(TEXT("another count of steps"), [&](FJsonObject& P) { P.SetNumberField(TEXT("steps"), 11); }, TEXT("count of steps"));
	InSim(TEXT("ten steps owed"), [&](FJsonObject& P) { P.SetNumberField(TEXT("seconds_owed"), 1.1); }, TEXT("next step"));
	InSim(TEXT("a machine missing"), [&](FJsonObject& P) { P.GetObjectField(TEXT("machines"))->RemoveField(Stove); }, TEXT("machines"));
	InSim(TEXT("a machine that is not there"), [&](FJsonObject& P) { P.GetObjectField(TEXT("machines"))->SetNumberField(Stove, 77); }, TEXT("machines"));
	InSim(TEXT("two machines changed about"), [&](FJsonObject& P)
	{
		const TSharedPtr<FJsonObject> Machines = P.GetObjectField(TEXT("machines"));
		const double One = Machines->GetNumberField(Stove);
		Machines->SetNumberField(Stove, Machines->GetNumberField(Bloomery));
		Machines->SetNumberField(Bloomery, One);
	}, TEXT("machines"));
	InSim(TEXT("a wall as a machine"), [&](FJsonObject& P) { P.GetObjectField(TEXT("machines"))->SetNumberField(Wall, 0); }, TEXT("machines"));
	InSim(TEXT("a store missing"), [&](FJsonObject& P) { P.GetObjectField(TEXT("stores"))->RemoveField(Store); }, TEXT("stores"));
	InSim(TEXT("a store that is not there"), [&](FJsonObject& P) { P.GetObjectField(TEXT("stores"))->SetNumberField(Store, 9); }, TEXT("stores"));
	InSim(TEXT("two pieces with one store"), [&](FJsonObject& P)
	{
		for (auto& Each : P.GetObjectField(TEXT("stores"))->Values)
		{
			Each.Value = Number(0);
		}
	}, TEXT("stores"));
	InSim(TEXT("a wall as a store"), [&](FJsonObject& P) { P.GetObjectField(TEXT("stores"))->SetNumberField(Wall, 0); }, TEXT("stores"));
	InSim(TEXT("a door missing"), [&](FJsonObject& P) { P.GetObjectField(TEXT("openings"))->RemoveField(Door); }, TEXT("doors"));
	InSim(TEXT("half a machine"), [&](FJsonObject& P) { P.GetObjectField(TEXT("machines"))->SetNumberField(Stove, 0.5); }, TEXT("machines"));
	InSim(TEXT("no list of stores"), [&](FJsonObject& P) { P.RemoveField(TEXT("stores")); }, TEXT("stores"));
	// The sim of one save with the pieces of another: the stove stands elsewhere.
	InPiece(TEXT("a stove moved by hand"), StoveAt, [&](FJsonObject& P) { P.SetNumberField(TEXT("x"), 40); P.SetNumberField(TEXT("y"), -40); }, TEXT("sim: its machines"));
	InPiece(TEXT("a door shut by hand"), DoorAt, [&](FJsonObject& P) { P.SetBoolField(TEXT("open"), false); }, TEXT("sim: its doors"));
	Refuse(TEXT("a wall taken away by hand"), Damage(Good, TEXT("pieces"), [&](FJsonObject& P)
	{
		TArray<TSharedPtr<FJsonValue>> List = P.GetArrayField(TEXT("list"));
		List.RemoveAll([&](const TSharedPtr<FJsonValue>& Each) { return FString::FromInt(static_cast<int32>(Each->AsObject()->GetNumberField(TEXT("id")))) == LooseWall; });
		P.SetArrayField(TEXT("list"), List);
	}), TEXT("sim: its walls"));
	AddInfo(FString::Printf(TEXT("%d damaged saves refused, each leaving the game untouched"), Refused));

	// What was refused did not stick anywhere: the good one still loads.
	FString Error;
	TestTrue(TEXT("The good save loads"), Game.Saves->LoadFromString(Good, Error));
	TestTrue(TEXT("...and is what it was"), Game.Saves->SaveToString() == Good);

	// A save that could not be loaded again never takes the place of one that can.
	const FString Path = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("AATests"), TEXT("kept.json"));
	TestTrue(TEXT("A good file"), Game.Saves->SaveToFile(Path, Error));
	FAASaveSection Bad;
	Bad.Name = TEXT("bad");
	Bad.Save = []() { return MakeShared<FJsonObject>(); };
	Bad.Check = [](const FJsonObject&, FString& OutError, FText&) { OutError = TEXT("never right"); return false; };
	Bad.Load = [](const FJsonObject&) {};
	Game.Saves->AddSection(Bad);
	TestFalse(TEXT("A bad one is not written"), Game.Saves->SaveToFile(Path, Error));
	TestTrue(FString::Printf(TEXT("...and the reason is told (%s)"), *Error), Error.Contains(TEXT("bad: never right")));
	Game.Saves->RemoveSection(TEXT("bad"));
	TestTrue(TEXT("The good file is still there"), Game.Saves->LoadFromFile(Path, Error));
	IFileManager::Get().Delete(*Path);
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
		UAASaveSubsystem::GetQuickSavePath().StartsWith(FPaths::ProjectSavedDir()) && UAASaveSubsystem::GetQuickSavePath().EndsWith(TEXT("SaveGames/quick.json")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveWholeGameTest, "AboveAmbient.Save.F6AndF7BringTheGameBack", AATests::Flags)
bool FAASaveWholeGameTest::RunTest(const FString& Parameters)
{
	using namespace AASaveTest;
	// Never into the player's own file.
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("AATests"), TEXT("quick.json")));
	const FString CommandLine = FCommandLine::Get();
	FCommandLine::Set(*(CommandLine + FString::Printf(TEXT(" -AAQuickSave=\"%s\""), *Path)));
	ON_SCOPE_EXIT
	{
		FCommandLine::Set(*CommandLine);
		IFileManager::Get().Delete(*Path);
	};
	IFileManager::Get().Delete(*Path);

	AATests::FTestWorld World(true);
	FString Error;
	AAAPlayerController* Player = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(-1400.0, 150.0, 100.0)));
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAATimeOfDaySubsystem* Clock = World->GetSubsystem<UAATimeOfDaySubsystem>();
	if (!TestTrue(TEXT("A player with a body"), Player && Player->GetPawn()) || !TestTrue(TEXT("Subsystems"), Build && Heat && Heat->IsReady() && Clock))
	{
		return false;
	}
	TestEqual(TEXT("The quick save goes to the test's own file"), UAASaveSubsystem::GetQuickSavePath(), Path);
	Build->PlaceFieldStation(FIntVector(-4, -4, 0));
	Clock->SetHours(17.7);
	World.Tick(30);

	// Nothing saved yet.
	const uint32 Revision = Build->GetRevision();
	TestFalse(TEXT("F7 without a saved game"), Player->QuickLoad());
	TestEqual(TEXT("...says so"), Player->GetNotice(), FString(TEXT("There is no saved game yet")));
	TestEqual(TEXT("...and touches nothing"), Build->GetRevision(), Revision);

	// Saved with a look at something, then all is changed.
	const FRotator View(-12.5, 47.25, 0.0);
	Player->SetControlRotation(View);
	const FVector At = Player->GetPawn()->GetActorLocation();
	const double Hours = Clock->GetHours();
	const FString Pieces = DescribePieces(Build);
	TestTrue(TEXT("F6"), Player->QuickSave());
	TestEqual(TEXT("...says so"), Player->GetNotice(), FString(TEXT("Game saved")));
	TestTrue(TEXT("...and there is a file"), IFileManager::Get().FileExists(*Path));

	Player->GetPawn()->SetActorLocation(At + FVector(700.0, -900.0, 400.0));
	Player->SetControlRotation(FRotator(30.0, -100.0, 0.0));
	Player->GetBuildTool()->SelectSlot(5);
	Player->GetWindows().Open(AAGameWindows::MakeBuildMenu(*Player));
	TestTrue(TEXT("A tool in hand and a window open"), Player->GetBuildTool()->GetSlot() == 5 && Player->GetWindows().IsOpen());
	Build->PlacePiece(Piece(EAAPieceType::Stove, FIntVector(4, 4, 0)));
	Clock->SetHours(3.0);
	World.Tick(60);

	TestTrue(TEXT("F7"), Player->QuickLoad());
	TestEqual(TEXT("...says so"), Player->GetNotice(), FString(TEXT("Game loaded")));
	TestEqual(TEXT("The pieces are back"), DescribePieces(Build), Pieces);
	TestTrue(TEXT("The clock is back, to the last bit"), Clock->GetHours() == Hours);
	TestTrue(TEXT("The player stands where he stood"), Player->GetPawn()->GetActorLocation().Equals(At, 1.0e-6));
	TestTrue(TEXT("...and looks where he looked"), Player->GetControlRotation().Equals(View, 1.0e-6));
	TestEqual(TEXT("...and does not fall on"), Player->GetPawn()->GetVelocity().Size(), 0.0);
	TestEqual(TEXT("The tool is put away"), Player->GetBuildTool()->GetSlot(), 0);
	TestFalse(TEXT("The window is closed"), Player->GetWindows().IsOpen());
	World.Tick(30);
	TestTrue(TEXT("Half a second later he still stands there"), Player->GetPawn()->GetActorLocation().Equals(At, 0.5));

	// A damaged file changes nothing, and the reason is on the screen.
	FString Text;
	TestTrue(TEXT("The file reads"), FFileHelper::LoadFileToString(Text, *Path));
	FFileHelper::SaveStringToFile(Damage(Text, TEXT("player"), [](FJsonObject& Part) { Part.SetNumberField(TEXT("z"), 1.0e9); }), *Path);
	const FVector Then = Player->GetPawn()->GetActorLocation();
	const uint32 RevisionThen = Build->GetRevision();
	TestFalse(TEXT("F7 with a player ten thousand km up"), Player->QuickLoad());
	TestEqual(TEXT("...says why"), Player->GetNotice(), FString(TEXT("Not loaded: the save is damaged")));
	TestFalse(TEXT("...and the exact reason"), World->GetSubsystem<UAASaveSubsystem>()->LoadFromFile(Path, Error));
	TestEqual(TEXT("...is there for the log"), Error, FString(TEXT("player: there is no usable place and view")));
	TestTrue(TEXT("...and touches nothing"), Build->GetRevision() == RevisionThen && Player->GetPawn()->GetActorLocation() == Then);

	// The machines that fast time has told of as slow stand in it only if there are any. A list that is none is damage, too.
	UAASaveSubsystem* Saves = World->GetSubsystem<UAASaveSubsystem>();
	TestFalse(TEXT("No machine was told of"), Text.Contains(TEXT("told_slow")));
	auto WithList = [&Text](const TCHAR* List) { return Text.Replace(TEXT("\"has_body\""), *FString::Printf(TEXT("\"told_slow\": %s, \"has_body\""), List)); };
	for (const TCHAR* Bad : { TEXT("5"), TEXT("null"), TEXT("{}"), TEXT("[ 5 ]"), TEXT("[ {} ]"), TEXT("[ { \"id\": 1 } ]"), TEXT("[ { \"id\": 0, \"speeds\": 1 } ]"), TEXT("[ { \"id\": 1.5, \"speeds\": 1 } ]"),
		TEXT("[ { \"id\": 1, \"speeds\": 0 } ]"), TEXT("[ { \"id\": 1, \"speeds\": 3 } ]"), TEXT("[ { \"id\": 1, \"speeds\": \"two\" } ]"), TEXT("[ { \"id\": 1, \"speeds\": 1 }, { \"id\": 1, \"speeds\": 2 } ]") })
	{
		TestFalse(FString::Printf(TEXT("Refused: %s"), Bad), Saves->LoadFromString(WithList(Bad), Error));
		TestEqual(FString::Printf(TEXT("Why: %s"), Bad), Error, FString(TEXT("player: the list of machines that were told of as slow is not usable")));
	}
	TestTrue(TEXT("Still nothing is touched"), Build->GetRevision() == RevisionThen && Player->GetPawn()->GetActorLocation() == Then);
	TestTrue(TEXT("A list that is one"), Saves->LoadFromString(WithList(TEXT("[ { \"id\": 3, \"speeds\": 2 }, { \"id\": 1, \"speeds\": 1 } ]")), Error));
	const TMap<int32, int32>& Told = Player->GetFastTime()->GetToldSlow();
	TestTrue(TEXT("...is what fast time knows then"), Told.Num() == 2 && Told.FindRef(3) == 2 && Told.FindRef(1) == 1);
	TestTrue(TEXT("...until the next game is loaded"), Saves->LoadFromString(Text, Error) && Player->GetFastTime()->GetToldSlow().Num() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASavePlainWordsTest, "AboveAmbient.Save.WhyInPlainWords", AATests::Flags)
/** Whatever is wrong with a saved game, the screen says it in a few plain words that can be translated; the exact reason goes to the log. */
bool FAASavePlainWordsTest::RunTest(const FString& Parameters)
{
	using namespace AASaveTest;
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("AATests")));
	const FString Path = FPaths::Combine(Folder, TEXT("words.json"));
	const FString CommandLine = FCommandLine::Get();
	auto SaveThere = [&CommandLine](const FString& Where) { FCommandLine::Set(*(CommandLine + FString::Printf(TEXT(" -AAQuickSave=\"%s\""), *Where))); };
	SaveThere(Path);
	ON_SCOPE_EXIT
	{
		FCommandLine::Set(*CommandLine);
		IFileManager::Get().Delete(*Path);
	};

	AATests::FTestWorld World(true);
	FString Error;
	AAAPlayerController* Player = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(-1400.0, 150.0, 100.0)));
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAASaveSubsystem* Saves = World->GetSubsystem<UAASaveSubsystem>();
	if (!TestTrue(TEXT("A player in a world"), Player && Build && Saves))
	{
		return false;
	}
	Build->PlaceFieldStation(FIntVector(-4, -4, 0));
	World.Tick(10);
	const FString Good = Saves->SaveToString();
	const uint32 Revision = Build->GetRevision();

	auto NotLoaded = [&](const TCHAR* What, const FString& Text, const TCHAR* Words, const TCHAR* Exactly)
	{
		FFileHelper::SaveStringToFile(Text, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		{
			const FLogKept Log;
			TestFalse(FString::Printf(TEXT("%s: F7"), What), Player->QuickLoad());
			TestTrue(FString::Printf(TEXT("%s: \"%s\" is in the log"), What, Exactly), Log.Read().Contains(Exactly));
		}
		TestEqual(FString::Printf(TEXT("%s: on the screen"), What), Player->GetNotice(), FString::Printf(TEXT("Not loaded: %s"), Words));
		FText ToPlayer;
		TestTrue(FString::Printf(TEXT("%s: refused"), What), !Saves->LoadFromFile(Path, Error, &ToPlayer));
		TestTrue(FString::Printf(TEXT("%s: the exact reason, \"%s\", has \"%s\" in it"), What, *Error, Exactly), Error.Contains(Exactly));
		TestTrue(FString::Printf(TEXT("%s: the words can be translated"), What), FTextInspector::GetNamespace(ToPlayer).Get(FString()) == TEXT("AboveAmbient") && !FTextInspector::GetKey(ToPlayer).Get(FString()).IsEmpty());
		TestEqual(FString::Printf(TEXT("%s: nothing is touched"), What), Build->GetRevision(), Revision);
	};
	auto Change = [&Good](const TCHAR* Part, TFunctionRef<void(FJsonObject&)> How) { return Damage(Good, Part, How); };
	NotLoaded(TEXT("cut off in the middle"), Good.Left(Good.Len() / 2), TEXT("the file is damaged"), TEXT("not JSON"));
	NotLoaded(TEXT("empty"), FString(), TEXT("the file is damaged"), TEXT("not JSON"));
	NotLoaded(TEXT("some other file"), TEXT("{ \"hello\": 1 }"), TEXT("the file is not a saved game"), TEXT("not a saved game"));
	NotLoaded(TEXT("the next version"), Change(nullptr, [](FJsonObject& Root) { Root.SetNumberField(TEXT("version"), 3); }), TEXT("the save is from a newer game"), TEXT("version 3"));
	NotLoaded(TEXT("the first version"), Change(nullptr, [](FJsonObject& Root) { Root.SetNumberField(TEXT("version"), 1); }), TEXT("the save is from an older game"), TEXT("version 1"));
	NotLoaded(TEXT("without a clock"), Change(nullptr, [](FJsonObject& Root) { Root.RemoveField(TEXT("clock")); }), TEXT("a part of the save is missing"), TEXT("no part named clock"));
	NotLoaded(TEXT("24 o'clock"), Change(TEXT("clock"), [](FJsonObject& Part) { Part.SetNumberField(TEXT("hours"), 24.0); }), TEXT("the save is damaged"), TEXT("clock: there is no usable day and hour"));
	NotLoaded(TEXT("a machine that is not there"), Change(TEXT("sim"), [](FJsonObject& Part) { Part.GetObjectField(TEXT("machines"))->SetNumberField(TEXT("7"), 77); }), TEXT("the save is damaged"), TEXT("sim: its machines"));
	NotLoaded(TEXT("one letter of the sim changed"), Change(TEXT("sim"), [](FJsonObject& Part) { Part.SetStringField(TEXT("world"), Part.GetStringField(TEXT("world")).Reverse()); }), TEXT("the save is damaged"), TEXT("sim: its data is damaged"));
	NotLoaded(TEXT("a piece of a later game"), Change(TEXT("pieces"), [](FJsonObject& Part) { Part.GetArrayField(TEXT("list"))[1]->AsObject()->SetStringField(TEXT("type"), TEXT("Castle")); }),
		TEXT("the save has a piece that this game does not know"), TEXT("piece 2 has an unknown type"));

	// The sim's bytes are whole, but written by a game with another kind of sim, or with other tables.
	auto WithSim = [&Change](TFunctionRef<void(TArray<uint8>&)> Alter)
	{
		FAASimWorld Empty;
		TArray<uint8> Raw;
		Empty.Save(Raw);
		Alter(Raw);
		int64 Bytes = 0;
		FCompression::CompressMemoryBound(NAME_Zlib, Bytes, static_cast<int64>(Raw.Num()));
		TArray<uint8> Packed;
		Packed.SetNumZeroed(static_cast<int32>(Bytes));
		FCompression::CompressMemory(NAME_Zlib, Packed.GetData(), Bytes, Raw.GetData(), static_cast<int64>(Raw.Num()));
		return Change(TEXT("sim"), [&](FJsonObject& Part)
		{
			Part.SetStringField(TEXT("world"), FBase64::Encode(Packed.GetData(), static_cast<uint32>(Bytes)));
			Part.SetNumberField(TEXT("world_bytes"), Raw.Num());
			Part.SetNumberField(TEXT("world_check"), FCrc::MemCrc32(Packed.GetData(), static_cast<int32>(Bytes), static_cast<uint32>(Raw.Num())));
			Part.SetNumberField(TEXT("steps"), 0);
		});
	};
	NotLoaded(TEXT("other tables"), WithSim([](TArray<uint8>&) {}), TEXT("the save was made with other materials, goods or recipes"), TEXT("sim: it was made with other"));
	NotLoaded(TEXT("another kind of sim"), WithSim([](TArray<uint8>& Raw) { ++Raw[4]; }), TEXT("the save is from another version of the game"), TEXT("is not supported"));

	// A file that another program holds open, and a place where no file can be.
	FFileHelper::SaveStringToFile(Good, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	{
		const TUniquePtr<IFileHandle> Held(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, /*bAppend*/ true, /*bAllowRead*/ false));
		TestTrue(TEXT("held: F7"), Held.IsValid() && !Player->QuickLoad());
		TestEqual(TEXT("held: on the screen"), Player->GetNotice(), FString(TEXT("Not loaded: the file can't be read")));
	}
	SaveThere(FPaths::Combine(Path, TEXT("quick.json")));
	{
		const FLogKept Log;
		TestFalse(TEXT("in a file as if it were a folder: F6"), Player->QuickSave());
		TestTrue(TEXT("in a file as if it were a folder: the log says which file"), Log.Read().Contains(TEXT("could not write ") + UAASaveSubsystem::GetQuickSavePath()));
	}
	TestEqual(TEXT("in a file as if it were a folder: on the screen"), Player->GetNotice(), FString(TEXT("Not saved: the file can't be written")));
	SaveThere(Path);
	TestTrue(TEXT("The good one still loads"), Player->QuickLoad());

	// A part that spoils every save.
	FAASaveSection Bad;
	Bad.Name = TEXT("bad");
	Bad.Save = []() { return MakeShared<FJsonObject>(); };
	Bad.Check = [](const FJsonObject&, FString& OutError, FText&) { OutError = TEXT("never right"); return false; };
	Bad.Load = [](const FJsonObject&) {};
	Saves->AddSection(Bad);
	TestFalse(TEXT("spoilt: F6"), Player->QuickSave());
	TestEqual(TEXT("spoilt: on the screen"), Player->GetNotice(), FString(TEXT("Not saved: it could not be loaded again")));
	Saves->RemoveSection(TEXT("bad"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveLargeBaseTest, "AboveAmbient.Save.LargeBaseLoadsQuickly", AATests::Flags)
bool FAASaveLargeBaseTest::RunTest(const FString& Parameters)
{
	using namespace AASaveTest;
	// With the pieces drawn, as in the game: every other test of saving switches the drawing off.
	FGame Game(/*bVisuals*/ true);
	if (!TestTrue(TEXT("Subsystems"), Game.IsReady()))
	{
		return false;
	}
	UAABuildSubsystem* Build = Game.Build;
	// 400 foundations in a 20 x 20 square, a stove on each, and a wall on every second one: 1,000 pieces.
	int32 Asked = 0;
	const double BuildStart = FPlatformTime::Seconds();
	for (int32 Row = 0; Row < 20; ++Row)
	{
		for (int32 Column = 0; Column < 20; ++Column)
		{
			const FIntVector At(-40 + 4 * Column, -40 + 4 * Row, 0);
			Build->PlacePiece(Piece(EAAPieceType::Foundation, At));
			Game.Heat->SetSteadyHeat(Build->PlacePiece(Piece(EAAPieceType::Stove, At + FIntVector(1, 1, 0))), 1000.0 + 7.0 * (Row * 20 + Column));
			Asked += 2;
			if ((Row + Column) % 2 == 0)
			{
				Build->PlacePiece(Piece(EAAPieceType::Wall, At + FIntVector(4, 0, 0)));
				++Asked;
			}
		}
	}
	const double BuildSeconds = FPlatformTime::Seconds() - BuildStart;
	const int32 PieceCount = Build->GetPieces().Num();
	TestEqual(TEXT("Pieces in the large base"), PieceCount, 1000);
	TestEqual(TEXT("Every piece asked for was placed"), PieceCount, Asked);
	const FString Before = DescribePieces(Build);
	// With heat in every stove for a while, in each a little more: a sim that is all alike packs too well.
	Game.Heat->AdvanceSim(20.0, true, 200, 60.0);

	const FString Path = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("AATests"), TEXT("large.json"));
	FString Error;
	const double SaveStart = FPlatformTime::Seconds();
	TestTrue(TEXT("The large base saves"), Game.Saves->SaveToFile(Path, Error));
	const double SaveSeconds = FPlatformTime::Seconds() - SaveStart;
	const int64 FileBytes = IFileManager::Get().FileSize(*Path);
	const double LoadStart = FPlatformTime::Seconds();
	const bool bLoaded = Game.Saves->LoadFromFile(Path, Error);
	const double LoadSeconds = FPlatformTime::Seconds() - LoadStart;
	AddInfo(FString::Printf(TEXT("1,000 pieces, drawn: placed one by one in %.2f s, saved in %.2f s (%lld kB), loaded in %.2f s"), BuildSeconds, SaveSeconds, FileBytes / 1024, LoadSeconds));
	TestTrue(TEXT("The large save loads"), bLoaded);
	TestEqual(TEXT("Every piece is back"), DescribePieces(Build), Before);
	TestTrue(FString::Printf(TEXT("Saving 1,000 pieces takes under 2 s (%.2f s)"), SaveSeconds), SaveSeconds < 2.0);
	TestTrue(FString::Printf(TEXT("Loading 1,000 pieces takes under 2 s (%.2f s)"), LoadSeconds), LoadSeconds < 2.0);
	IFileManager::Get().Delete(*Path);
	return true;
}

#endif
