#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AAHands.h"
#include "AAPlayerController.h"
#include "InputMappingContext.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	/** Reads a line that must be fine and returns its actions. */
	TArray<FAAHandsAction> ReadGoodLine(FAutomationTestBase& Test, const TCHAR* Line)
	{
		TArray<FAAHandsAction> Actions;
		FString Error;
		Test.TestTrue(FString::Printf(TEXT("'%s' can be read (%s)"), Line, *Error), FAAHands::Parse(Line, Actions, Error));
		return Actions;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHandsReadTest, "AboveAmbient.Hands.ReadsActions", AATests::Flags)
bool FAAHandsReadTest::RunTest(const FString& Parameters)
{
	using EKind = FAAHandsAction::EKind;

	const TArray<FAAHandsAction> Line = ReadGoodLine(*this, TEXT("W 1.5; b;\r\n mouse 300 -40;hold click 1 ;W + Shift 2s; wait 5;; keydown Ctrl+F; keyup F; keyup all; wheel -2; picture"));
	if (!TestEqual(TEXT("eleven actions; empty ones don't count"), Line.Num(), 11))
	{
		return false;
	}
	TestTrue(TEXT("W for a second and a half"), Line[0].Kind == EKind::Keys && Line[0].Keys == TArray<FKey>{ EKeys::W } && Line[0].Seconds == 1.5);
	TestTrue(TEXT("a tap of B, small letters will do"), Line[1].Kind == EKind::Keys && Line[1].Keys == TArray<FKey>{ EKeys::B } && Line[1].Seconds == 0.0);
	TestTrue(TEXT("the mouse"), Line[2].Kind == EKind::Mouse && Line[2].Counts == FIntPoint(300, -40) && Line[2].Seconds == 0.0);
	TestTrue(TEXT("the mouse button held"), Line[3].Keys == TArray<FKey>{ EKeys::LeftMouseButton } && Line[3].Seconds == 1.0);
	TestTrue(TEXT("two keys, with spaces around the +"), Line[4].Keys == TArray<FKey>{ EKeys::W, EKeys::LeftShift } && Line[4].Seconds == 2.0);
	TestTrue(TEXT("wait"), Line[5].Kind == EKind::Wait && Line[5].Seconds == 5.0);
	TestTrue(TEXT("keydown"), Line[6].Kind == EKind::KeyDown && Line[6].Keys == TArray<FKey>{ EKeys::LeftControl, EKeys::F });
	TestTrue(TEXT("keyup"), Line[7].Kind == EKind::KeyUp && Line[7].Keys == TArray<FKey>{ EKeys::F });
	TestTrue(TEXT("keyup all"), Line[8].Kind == EKind::KeyUp && Line[8].Keys.Num() == 0);
	TestTrue(TEXT("the wheel"), Line[9].Kind == EKind::Wheel && Line[9].Notches == -2);
	TestTrue(TEXT("a picture"), Line[10].Kind == EKind::Picture);
	TestEqual(TEXT("the answer shows an action as it was written"), Line[3].Text, FString(TEXT("hold click 1")));

	TestTrue(TEXT("a digit is a key, and a second number the seconds"), ReadGoodLine(*this, TEXT("5 2"))[0].Keys == TArray<FKey>{ EKeys::Five });
	TestTrue(TEXT("a third number is the seconds of the movement"), ReadGoodLine(*this, TEXT("mouse 300, 0 2"))[0].Seconds == 2.0);
	TestTrue(TEXT("Up is the arrow key"), ReadGoodLine(*this, TEXT("Up 1"))[0].Keys == TArray<FKey>{ EKeys::Up });
	TestTrue(TEXT("any key by the engine's name"), ReadGoodLine(*this, TEXT("leftbracket"))[0].Keys == TArray<FKey>{ EKeys::LeftBracket });
	TestTrue(TEXT("tap and press are other words for the plain key"), ReadGoodLine(*this, TEXT("tap Space; press E"))[1].Keys == TArray<FKey>{ EKeys::E });

	// Every example in the help is one that works.
	TArray<FString> HelpLines;
	FAAHands::GetHelp().ParseIntoArrayLines(HelpLines);
	int32 Examples = 0;
	for (const FString& HelpLine : HelpLines)
	{
		const FString Example = HelpLine.StartsWith(TEXT("  ")) ? HelpLine.Mid(2, 16).TrimStartAndEnd() : FString();
		if (!Example.IsEmpty())
		{
			ReadGoodLine(*this, *Example);
			++Examples;
		}
	}
	TestTrue(TEXT("the help has examples"), Examples >= 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHandsRefuseTest, "AboveAmbient.Hands.RefusesWhatIsNoAction", AATests::Flags)
bool FAAHandsRefuseTest::RunTest(const FString& Parameters)
{
	const TCHAR* Bad[] = {
		TEXT(""), TEXT(" ; ;"), TEXT("jumpp"), TEXT("W 1.5; walk 3"), TEXT("W -1"), TEXT("W 0"), TEXT("W 5000"), TEXT("W 1 2"), TEXT("W 1, E"), TEXT("W+"), TEXT("+"),
		TEXT("mouse"), TEXT("mouse 300"), TEXT("mouse 3.5 0"), TEXT("mouse 1 2 3 4"), TEXT("mouse 999999 0"), TEXT("mouse left 3"), TEXT("wheel 0"), TEXT("wheel up"),
		TEXT("wait"), TEXT("wait long"), TEXT("hold W"), TEXT("hold"), TEXT("tap"), TEXT("keydown"), TEXT("keydown W 2"), TEXT("picture 2"), TEXT("Enter 1e3"),
		// Nothing that a keyboard and a mouse don't have.
		TEXT("Gamepad_FaceButton_Bottom"), TEXT("MouseX"), TEXT("MouseScrollUp"), TEXT("Touch1"), TEXT("AnyKey"),
		// And no way out of the game.
		TEXT("Tilde"), TEXT("F11"), TEXT("Alt+Enter"),
	};
	for (const TCHAR* Line : Bad)
	{
		TArray<FAAHandsAction> Actions;
		FString Error;
		TestFalse(FString::Printf(TEXT("'%s' is refused"), Line), FAAHands::Parse(Line, Actions, Error));
		TestTrue(FString::Printf(TEXT("'%s': nothing is left to do, and it says why"), Line), Actions.Num() == 0 && !Error.IsEmpty());
	}
	TArray<FAAHandsAction> Actions;
	FString Error;
	FAAHands::Parse(TEXT("W 1.5; walk 3"), Actions, Error);
	TestTrue(TEXT("the reason names the word"), Error.Contains(TEXT("walk")));
	FString Long;
	for (int32 Index = 0; Index < 51; ++Index)
	{
		Long += TEXT("E;");
	}
	TestFalse(TEXT("more than 50 actions in one line"), FAAHands::Parse(Long, Actions, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHandsMouseTest, "AboveAmbient.Hands.MouseCountsAddUp", AATests::Flags)
bool FAAHandsMouseTest::RunTest(const FString& Parameters)
{
	const FIntPoint Moves[] = { { 300, -40 }, { 1, 0 }, { 0, 0 }, { -7, 7 }, { 2143, 0 }, { -20000, 19999 }, { 0, -1 } };
	for (const FIntPoint& Move : Moves)
	{
		for (const double Seconds : { 0.0, 0.01, 1.0, 2.5 })
		{
			const TArray<FIntPoint> Steps = FAAHands::SplitCounts(Move, Seconds);
			FIntPoint Sum = FIntPoint::ZeroValue;
			int32 Widest = 0;
			for (const FIntPoint& Step : Steps)
			{
				Sum += Step;
				Widest = FMath::Max3(Widest, FMath::Abs(Step.X), FMath::Abs(Step.Y));
			}
			const FString What = FString::Printf(TEXT("%d, %d in %.2f s"), Move.X, Move.Y, Seconds);
			TestTrue(What + TEXT(": the steps add up"), Sum == Move);
			TestTrue(What + TEXT(": even steps"), Widest <= FMath::Max(FMath::Abs(Move.X), FMath::Abs(Move.Y)) / Steps.Num() + 1);
			if (Seconds == 0.0)
			{
				TestTrue(What + TEXT(": as long as a hand takes"), Steps.Num() >= 3 && Steps.Num() <= 15);
			}
			else
			{
				TestEqual(What + TEXT(": as long as asked for"), Steps.Num(), FMath::Max(1, FMath::RoundToInt32(Seconds * FAAHands::StepsPerSecond)));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHandsReachTest, "AboveAmbient.Hands.ReachEveryKeyOfTheGame", AATests::Flags)
bool FAAHandsReachTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World(false);
	AAAPlayerController* Controller = World->SpawnActor<AAAPlayerController>();
	const UInputMappingContext* Context = Controller ? Controller->GetMappingContext() : nullptr;
	if (!TestNotNull(TEXT("the mapping context"), Context))
	{
		return false;
	}
	int32 Keys = 0;
	for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
	{
		if (Mapping.Key.IsAnalog())
		{
			continue;  // the mouse itself
		}
		TArray<FAAHandsAction> Actions;
		FString Error;
		const bool bRead = FAAHands::Parse(Mapping.Key.ToString(), Actions, Error);
		TestTrue(FString::Printf(TEXT("%s is within reach %s"), *Mapping.Key.ToString(), *Error), bRead && Actions[0].Keys == TArray<FKey>{ Mapping.Key });
		++Keys;
	}
	TestTrue(TEXT("the game has keys"), Keys > 10);
	return true;
}

/** Whoever plays with the hands knows only the help of hands.ps1. It must tell the truth about the game. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAHandsHelpTest, "AboveAmbient.Hands.HelpOfTheScriptIsTrue", AATests::Flags)
bool FAAHandsHelpTest::RunTest(const FString& Parameters)
{
	FString Script;
	if (!TestTrue(TEXT("hands.ps1 can be read"), FFileHelper::LoadFileToString(Script, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Tools/harness/hands.ps1")))))
	{
		return false;
	}
	// One line of words, so that it does not matter where the help breaks its lines.
	auto Flat = [](const FString& Text)
	{
		TArray<FString> Words;
		Text.Replace(TEXT("\n#"), TEXT(" ")).ParseIntoArrayWS(Words);
		return FString::Join(Words, TEXT(" "));
	};
	const FString Help = Flat(Script.Replace(TEXT("\r"), TEXT("")));
	auto Says = [this, &Help](const FString& Words)
	{
		TestTrue(FString::Printf(TEXT("The help of hands.ps1 says: %s"), *Words), Help.Contains(Words));
	};
	Says(FString::Printf(TEXT("%.0f counts turn the view by 90 degrees"), FAAHands::GetCountsPerQuarterTurn()));
	Says(FString::Printf(TEXT("by %.1f pixels of a picture 720 high for 100 counts"), 100.0 * FAAHands::GetCursorUnitsPerCount() * 720.0 / 1080.0));
	// The actions, as the game itself lists them when it refuses a line.
	TArray<FString> Lines;
	FAAHands::GetHelp().ParseIntoArrayLines(Lines);
	TestTrue(TEXT("the game lists its actions"), Lines.Num() > 8);
	for (int32 Index = 1; Index < Lines.Num(); ++Index)
	{
		Says(Flat(Lines[Index]));
	}
	return true;
}

#endif
