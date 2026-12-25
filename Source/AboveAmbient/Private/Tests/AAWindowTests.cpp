#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildTypes.h"
#include "AAGoods.h"
#include "AAHudWindow.h"
#include "AAPlayerController.h"
#include "AASaveSubsystem.h"
#include "Dom/JsonObject.h"

#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAGoodsListTest, "AboveAmbient.Goods.ListsAddUpAndRead", AATests::Flags)
bool FAAGoodsListTest::RunTest(const FString& Parameters)
{
	FAAGoods Goods = { { TEXT("brick"), 27.0 }, { TEXT("clay"), 40.0 }, { TEXT("iron_rod"), 1.0 } };
	TestEqual(TEXT("read as a price"), Goods.ToText().ToString(), FString(TEXT("27 bricks, 40 kg clay, 1 rod")));
	Goods.Add(TEXT("clay"), -40.0);
	TestEqual(TEXT("a line that comes to nothing goes"), Goods.Lines.Num(), 2);
	Goods.Add(Goods);
	TestEqual(TEXT("adding a list to itself doubles it"), Goods.Count(TEXT("brick")), 54.0);
	Goods.Add(TEXT("brick"), std::numeric_limits<double>::quiet_NaN());
	TestEqual(TEXT("a quantity that is no number is left out"), Goods.Count(TEXT("brick")), 54.0);
	TestEqual(TEXT("small amounts keep a digit"), AAGoods::AmountText(TEXT("quicklime"), 0.4).ToString(), FString(TEXT("0.4 kg quicklime")));

	// Pieces are whole things. Machines keep the part of one that is over, and a store may get it from them.
	const FAAGoods Rest = { { TEXT("iron_bloom"), 0.01 }, { TEXT("wrought_iron_bar"), 1.03 }, { TEXT("iron_rod"), 4.999999 }, { TEXT("clay"), 0.4 } };
	TestEqual(TEXT("a part of a piece is not told of"), Rest.ToText().ToString(), FString(TEXT("1 iron bar, 5 rods, 0.4 kg clay")));
	TestTrue(TEXT("only a part of one: no text at all"), FAAGoods({ { TEXT("iron_bloom"), 0.99 } }).ToText().IsEmpty());
	TestTrue(TEXT("what can be handed out"), Rest.Whole().Lines.Num() == 3 && Rest.Whole().Count(TEXT("iron_rod")) == 5.0 && Rest.Whole().Count(TEXT("clay")) == 0.4);
	TestEqual(TEXT("asked and there"), AAGoods::AmountOfText(TEXT("iron_rod"), 1.0, 1.98).ToString(), FString(TEXT("1 of 1 rod")));
	const FAAGoods Price = { { TEXT("wrought_iron_bar"), 3.0 }, { TEXT("iron_bloom"), 1.0 }, { TEXT("iron_rod"), 5.0 }, { TEXT("clay"), 1.0 } };
	TestEqual(TEXT("what is missing are whole pieces, too"), Rest.Lacks(Price).ToText().ToString(), FString(TEXT("2 iron bars, 1 bloom, 0.6 kg clay")));
	TestEqual(TEXT("to the number"), Rest.Lacks(Price).Count(TEXT("wrought_iron_bar")), 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAPieceTypesTest, "AboveAmbient.Build.EveryTypeIsComplete", AATests::Flags)
bool FAAPieceTypesTest::RunTest(const FString& Parameters)
{
	for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
	{
		const EAAPieceType Type = static_cast<EAAPieceType>(Index);
		const FString Id = AABuild::TypeId(Type);
		EAAPieceType Back = EAAPieceType::Count;
		TestTrue(FString::Printf(TEXT("%s: its id reads back"), *Id), !Id.IsEmpty() && AABuild::TypeFromId(Id, Back) && Back == Type);
		TestFalse(FString::Printf(TEXT("%s has a name"), *Id), AABuild::DisplayName(Type).IsEmpty());
		for (uint8 Rotation = 0; Rotation < 4; ++Rotation)
		{
			const FAAPiece Piece(Type, FIntVector(8, 8, 0), Rotation);
			const bool bOnFaces = AABuild::IsWall(Type) || AABuild::IsRoof(Type);
			const FAAFaceBox Faces = AABuild::GetFaces(Piece);
			TestEqual(FString::Printf(TEXT("%s turned %d fills cells unless it lies on faces"), *Id, Rotation), AABuild::GetCells(Piece).IsEmpty(), bOnFaces);
			TestEqual(FString::Printf(TEXT("%s turned %d lies on faces if it is a wall or a roof"), *Id, Rotation), Faces.Num(), bOnFaces ? 16 : 0);
			const FAAFaceBox Opening = AABuild::GetOpeningFaces(Piece);
			TestEqual(FString::Printf(TEXT("%s turned %d: an opening if it has a door or vent"), *Id, Rotation), !Opening.IsEmpty(), AABuild::HasOpening(Type));
			TestTrue(FString::Printf(TEXT("%s turned %d: the opening lies in the piece"), *Id, Rotation), Opening.IsEmpty() || (Opening.Axis == Faces.Axis && Faces.Cells.Contains(Opening.Cells)));
			TArray<FAAPiecePart> Parts;
			AABuild::GetParts(Piece, Parts);
			TestTrue(FString::Printf(TEXT("%s turned %d has a shape"), *Id, Rotation), Parts.Num() > 0);
		}
	}
	return true;
}

namespace
{
	/** A window that writes down what reaches it. */
	class FAARecorder final : public FAAHudWindow
	{
	public:
		virtual FName GetId() const override { return TEXT("Recorder"); }
		virtual void Draw(FAAHudPainter& /*Painter*/, const FVector2D& /*Cursor*/) override {}
		virtual bool Key(const FKey& InKey) override { Keys.Add(InKey); return InKey == EKeys::One; }
		virtual bool Click(const FVector2D& At) override { Clicks.Add(At); return At.X < 1000.0; }
		TArray<FKey> Keys;
		TArray<FVector2D> Clicks;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAWindowsTest, "AboveAmbient.Windows.KeysClicksAndCursor", AATests::Flags)
bool FAAWindowsTest::RunTest(const FString& Parameters)
{
	FAAWindows Windows;
	TestFalse(TEXT("nothing open: a click goes to the game"), Windows.Click());
	const TSharedRef<FAARecorder> Window = MakeShared<FAARecorder>();
	Windows.Open(Window);
	TestTrue(TEXT("open"), Windows.IsOpen(TEXT("Recorder")));
	TestTrue(TEXT("a key it wants stops there"), Windows.Key(EKeys::One));
	TestFalse(TEXT("another key goes on"), Windows.Key(EKeys::W));
	Windows.SetCursor(FVector2D(100.0, 100.0));
	Windows.MoveCursor(FVector2D(10.0, 10.0));
	TestTrue(TEXT("the mouse to the right and up moves the cursor there"), Windows.GetCursor().X > 100.0 && Windows.GetCursor().Y < 100.0);
	TestTrue(TEXT("a click in the window"), Windows.Click() && Windows.IsOpen());
	Windows.SetCursor(FVector2D(5000.0, -50.0));
	TestTrue(TEXT("the cursor stays on the screen"), Windows.GetCursor().X <= 1920.0 && Windows.GetCursor().Y == 0.0);
	TestTrue(TEXT("a click beside the window closes it and goes no further"), Windows.Click() && !Windows.IsOpen());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASaveSectionsTest, "AboveAmbient.Save.SectionsAreCheckedBeforeAnyLoads", AATests::Flags)
bool FAASaveSectionsTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	UAASaveSubsystem* Saves = World->GetSubsystem<UAASaveSubsystem>();
	if (!TestNotNull(TEXT("the save subsystem"), Saves))
	{
		return false;
	}
	int32 First = 1;
	int32 Second = 2;
	auto Add = [Saves](FName Name, int32 Order, int32& Value)
	{
		FAASaveSection Section;
		Section.Name = Name;
		Section.Order = Order;
		Section.Save = [&Value]() { const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>(); Object->SetNumberField(TEXT("v"), Value); return Object; };
		Section.Check = [](const FJsonObject& Saved, FString& OutError, FText&) { double V = 0.0; OutError = TEXT("too big"); return Saved.TryGetNumberField(TEXT("v"), V) && V < 100.0; };
		Section.Load = [&Value](const FJsonObject& Saved) { Value = static_cast<int32>(Saved.GetNumberField(TEXT("v"))); };
		Saves->AddSection(Section);
	};
	Add(TEXT("test_b"), 1002, Second);
	Add(TEXT("test_a"), 1001, First);
	const FString Good = Saves->SaveToString();
	First = 10;
	Second = 20;
	FString Error;
	TestTrue(TEXT("loads"), Saves->LoadFromString(Good, Error));
	TestTrue(TEXT("both parts are back"), First == 1 && Second == 2);
	Second = 500;
	const FString Bad = Saves->SaveToString();
	First = 11;
	Second = 21;
	TestFalse(TEXT("one bad part refuses the whole"), Saves->LoadFromString(Bad, Error));
	TestTrue(TEXT("and nothing has changed"), First == 11 && Second == 21);
	TestTrue(TEXT("the reason names the part"), Error.Contains(TEXT("test_b")));
	TestFalse(TEXT("not JSON"), Saves->LoadFromString(TEXT("{"), Error));
	TestFalse(TEXT("another version"), Saves->LoadFromString(Good.Replace(TEXT("\"version\": 2"), TEXT("\"version\": 3")).Replace(TEXT("\"version\":2"), TEXT("\"version\":3")), Error));
	Saves->RemoveSection(TEXT("test_a"));
	Saves->RemoveSection(TEXT("test_b"));
	return true;
}

#endif
