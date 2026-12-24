#include "AAHands.h"

#include "AAFastTime.h"
#include "AAGameSettings.h"
#include "AAHarnessScenario.h"
#include "AAHudWindow.h"
#include "AAPlayerController.h"
#include "AboveAmbient.h"
#include "AssetCompilingManager.h"
#include "Camera/PlayerCameraManager.h"
#include "ContentStreaming.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/ThreadHeartBeat.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Not an unnamed namespace: several files are compiled as one, and a constant here would be in the way of
// every variable of the same name in the files after it.
namespace AAHandsParts
{
	constexpr int32 MaxActionsPerLine = 50;
	/** Half an hour of play: a whole night is 25 minutes. */
	constexpr double MaxHandsSeconds = 1800.0;
	constexpr int32 MaxMouseCounts = 20000;
	constexpr int32 MaxWheelNotches = 20;

	// ---- Reading a line ----

	/** The names people use for keys, where the engine's own are longer. */
	struct FKeyWord
	{
		const TCHAR* Word;
		FKey Key;
	};

	const TArray<FKeyWord>& GetKeyWords()
	{
		static const TArray<FKeyWord> Words = {
			{ TEXT("click"), EKeys::LeftMouseButton }, { TEXT("leftclick"), EKeys::LeftMouseButton },
			{ TEXT("rightclick"), EKeys::RightMouseButton }, { TEXT("middleclick"), EKeys::MiddleMouseButton },
			{ TEXT("shift"), EKeys::LeftShift }, { TEXT("ctrl"), EKeys::LeftControl }, { TEXT("control"), EKeys::LeftControl },
			{ TEXT("alt"), EKeys::LeftAlt }, { TEXT("space"), EKeys::SpaceBar }, { TEXT("esc"), EKeys::Escape },
			{ TEXT("return"), EKeys::Enter }, { TEXT("del"), EKeys::Delete }, { TEXT("minus"), EKeys::Hyphen },
			{ TEXT("0"), EKeys::Zero }, { TEXT("1"), EKeys::One }, { TEXT("2"), EKeys::Two }, { TEXT("3"), EKeys::Three },
			{ TEXT("4"), EKeys::Four }, { TEXT("5"), EKeys::Five }, { TEXT("6"), EKeys::Six }, { TEXT("7"), EKeys::Seven },
			{ TEXT("8"), EKeys::Eight }, { TEXT("9"), EKeys::Nine },
		};
		return Words;
	}

	/** True for the keys of a keyboard and the buttons of a mouse: what a person has in front of them. */
	bool IsWithinReach(const FKey& Key)
	{
		if (Key.IsMouseButton())
		{
			return !Key.IsButtonAxis() && !Key.IsAnalog();  // the wheel and the movement have words of their own
		}
		const uint32* KeyCode = nullptr;
		const uint32* CharCode = nullptr;
		FInputKeyManager::Get().GetCodesFromKey(Key, KeyCode, CharCode);
		return KeyCode != nullptr || CharCode != nullptr;
	}

	bool FindKey(const FString& Word, FKey& OutKey)
	{
		for (const FKeyWord& Entry : GetKeyWords())
		{
			if (Word.Equals(Entry.Word, ESearchCase::IgnoreCase))
			{
				OutKey = Entry.Key;
				return true;
			}
		}
		TArray<FKey> All;
		EKeys::GetAllKeys(All);
		for (const FKey& Key : All)
		{
			if (Word.Equals(Key.ToString(), ESearchCase::IgnoreCase) && IsWithinReach(Key))
			{
				OutKey = Key;
				return true;
			}
		}
		return false;
	}

	/** Reads W or W+Shift. */
	bool ReadKeys(const FString& Word, TArray<FKey>& OutKeys, FString& OutWhy)
	{
		TArray<FString> Names;
		Word.ParseIntoArray(Names, TEXT("+"), /*InCullEmpty*/ false);
		for (const FString& Name : Names)
		{
			FKey Key;
			if (!FindKey(Name, Key))
			{
				OutWhy = FString::Printf(TEXT("'%s' is no key and no action"), *Name);
				return false;
			}
			if (Key == EKeys::Tilde)
			{
				OutWhy = TEXT("the engine's console is not part of the game");
				return false;
			}
			if (Key == EKeys::F11)
			{
				OutWhy = TEXT("there is no window here that could fill the screen");
				return false;
			}
			OutKeys.AddUnique(Key);
		}
		if (OutKeys.Contains(EKeys::Enter) && (OutKeys.Contains(EKeys::LeftAlt) || OutKeys.Contains(EKeys::RightAlt)))
		{
			OutWhy = TEXT("there is no window here that could fill the screen");
			return false;
		}
		return OutKeys.Num() > 0;
	}

	/** Reads 1.5, or 1.5s. */
	bool ReadNumber(const FString& Word, double& OutNumber)
	{
		const FString Digits = Word.EndsWith(TEXT("s"), ESearchCase::IgnoreCase) ? Word.LeftChop(1) : Word;
		if (Digits.IsEmpty() || !Digits.IsNumeric())
		{
			return false;
		}
		OutNumber = FCString::Atod(*Digits);
		return true;
	}

	bool ReadCount(const FString& Word, int32 Limit, int32& OutNumber)
	{
		double Number = 0.0;
		if (!Word.IsNumeric() || !ReadNumber(Word, Number) || Number != FMath::RoundToDouble(Number) || FMath::Abs(Number) > Limit)
		{
			return false;
		}
		OutNumber = FMath::RoundToInt32(Number);
		return true;
	}

	bool ReadSeconds(const FString& Word, double& OutSeconds, FString& OutWhy)
	{
		if (!ReadNumber(Word, OutSeconds) || OutSeconds <= 0.0 || OutSeconds > MaxHandsSeconds)
		{
			OutWhy = FString::Printf(TEXT("'%s' is no number of seconds from 0 to %.0f"), *Word, MaxHandsSeconds);
			return false;
		}
		return true;
	}

	bool ReadAction(const FString& Text, FAAHandsAction& Out, FString& OutWhy)
	{
		using EKind = FAAHandsAction::EKind;
		Out.Text = Text;

		TArray<FString> Words;
		Text.ParseIntoArrayWS(Words);
		const FString First = Words[0].ToLower();

		if (First == TEXT("mouse"))
		{
			Out.Kind = EKind::Mouse;
			TArray<FString> Numbers;
			Text.Mid(Words[0].Len()).Replace(TEXT(","), TEXT(" ")).ParseIntoArrayWS(Numbers);
			if (Numbers.Num() < 2 || Numbers.Num() > 3 || !ReadCount(Numbers[0], MaxMouseCounts, Out.Counts.X) || !ReadCount(Numbers[1], MaxMouseCounts, Out.Counts.Y))
			{
				OutWhy = FString::Printf(TEXT("the mouse needs two whole numbers up to %d, counts to the right and down, as in mouse 300 -40"), MaxMouseCounts);
				return false;
			}
			return Numbers.Num() == 2 || ReadSeconds(Numbers[2], Out.Seconds, OutWhy);
		}
		if (First == TEXT("wheel"))
		{
			Out.Kind = EKind::Wheel;
			if (Words.Num() != 2 || !ReadCount(Words[1], MaxWheelNotches, Out.Notches) || Out.Notches == 0)
			{
				OutWhy = FString::Printf(TEXT("the wheel needs a whole number of notches up to %d, as in wheel 1 or wheel -1"), MaxWheelNotches);
				return false;
			}
			return true;
		}
		if (First == TEXT("wait"))
		{
			Out.Kind = EKind::Wait;
			if (Words.Num() != 2)
			{
				OutWhy = TEXT("wait needs the seconds, as in wait 5");
				return false;
			}
			return ReadSeconds(Words[1], Out.Seconds, OutWhy);
		}
		if (First == TEXT("picture"))
		{
			Out.Kind = EKind::Picture;
			if (Words.Num() != 1)
			{
				OutWhy = TEXT("picture stands alone");
				return false;
			}
			return true;
		}

		// All the rest is keys. W + Shift is W+Shift.
		FString Joined = Text;
		for (int32 Round = 0; Round < 100 && (Joined.Contains(TEXT(" +")) || Joined.Contains(TEXT("+ "))); ++Round)
		{
			Joined = Joined.Replace(TEXT(" +"), TEXT("+")).Replace(TEXT("+ "), TEXT("+"));
		}
		Joined.ParseIntoArrayWS(Words);
		if (Joined.Contains(TEXT(",")))
		{
			OutWhy = TEXT("actions are separated with ;");
			return false;
		}
		if (First == TEXT("keydown") || First == TEXT("keyup"))
		{
			Out.Kind = First == TEXT("keydown") ? EKind::KeyDown : EKind::KeyUp;
			if (Out.Kind == EKind::KeyUp && (Words.Num() == 1 || (Words.Num() == 2 && Words[1].Equals(TEXT("all"), ESearchCase::IgnoreCase))))
			{
				return true;
			}
			if (Words.Num() != 2)
			{
				OutWhy = FString::Printf(TEXT("%s needs one key, or several as in %s W+Shift"), *First, *First);
				return false;
			}
			return ReadKeys(Words[1], Out.Keys, OutWhy);
		}

		Out.Kind = EKind::Keys;
		const bool bHold = First == TEXT("hold");
		if (bHold || First == TEXT("tap") || First == TEXT("press"))
		{
			Words.RemoveAt(0);
			if (bHold && Words.Num() != 2)
			{
				OutWhy = TEXT("hold needs a key and the seconds, as in hold click 1");
				return false;
			}
		}
		if (Words.Num() == 0 || Words.Num() > 2)
		{
			OutWhy = TEXT("an action is a key, and the seconds to hold it if it is no tap; actions are separated with ;");
			return false;
		}
		return ReadKeys(Words[0], Out.Keys, OutWhy) && (Words.Num() == 1 || ReadSeconds(Words[1], Out.Seconds, OutWhy));
	}

	// ---- The session ----

	/** A key is held this many steps for a tap: a tenth of a second, as a finger does. */
	constexpr int32 TapSteps = 3;
	/** After an action the world goes on until the player stands still, for at most this many steps. */
	constexpr int32 MaxRestSteps = 45;
	/** And at least this many: after a click so long that the next one is not taken for the second half of a double click. */
	constexpr int32 MinRestSteps = 2;
	constexpr int32 MinRestStepsAfterClick = 9;
	/** With the world standing still, frames until the picture is clean (temporal anti-aliasing and light build up). */
	constexpr int32 SettleFrames = 16;
	/** The same for the first picture, and after steps that were not drawn: indirect light follows the sun slowly. */
	constexpr int32 LongSettleFrames = 150;
	/** Only the last steps of a long action are drawn in full: nobody sees the ones before. */
	constexpr int32 DrawnSteps = 60;
	constexpr double StepSeconds = 1.0 / FAAHands::StepsPerSecond;
	/** Windows repeats the key pressed last after half a second, some 30 times a second. */
	constexpr double RepeatAfterSeconds = 0.5;
	constexpr double RepeatEverySeconds = 1.0 / 30.0;

	class FHandsSession
	{
	public:
		FHandsSession(const FString& InFolder, double InIdleSeconds, double InTotalSeconds)
			: Folder(InFolder), AnswerPath(FPaths::Combine(InFolder, TEXT("ready.txt")))
			, IdleSeconds(InIdleSeconds), TotalSeconds(InTotalSeconds), Started(FPlatformTime::Seconds())
		{
			TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FHandsSession::Tick));
		}

		~FHandsSession()
		{
			FTSTicker::RemoveTicker(TickHandle);
			UGameViewportClient::OnScreenshotCaptured().Remove(CapturedHandle);
		}

	private:
		enum class EPhase : uint8
		{
			/** The map loads. */
			Loading,
			/** An action runs, and the world with it. */
			Acting,
			/** The world goes on until the player stands. */
			Resting,
			/** The world stands still; the picture becomes clean. */
			Settling,
			/** The picture is on its way. */
			Picturing,
			/** Keys that had to stay down for the picture have come up, and the world goes on until the player stands. */
			LettingGo,
			/** Nothing goes on at all until the next line comes. */
			Waiting,
			Leaving,
		};

		static double Now() { return FPlatformTime::Seconds(); }

		void Enter(EPhase NewPhase)
		{
			Phase = NewPhase;
			Frames = 0;
			PhaseStarted = Now();
		}

		/** Called at the end of every frame of the engine. */
		bool Tick(float /*DeltaSeconds*/)
		{
			UGameViewportClient* View = GEngine ? GEngine->GameViewport.Get() : nullptr;
			UWorld* World = View ? View->GetWorld() : nullptr;
			if (Phase == EPhase::Leaving)
			{
				return true;
			}
			if (Now() - Started > TotalSeconds)
			{
				Leave(FString::Printf(TEXT("the time for a whole session, %.0f minutes, was over"), TotalSeconds / 60.0));
				return true;
			}
			if (View == nullptr || View->Viewport == nullptr || World == nullptr || !World->HasBegunPlay())
			{
				return true;
			}
			++Frames;

			switch (Phase)
			{
			case EPhase::Loading:
			{
				const APlayerController* Controller = World->GetFirstPlayerController();
				if (Controller == nullptr || Controller->GetPawn() == nullptr)
				{
					Frames = 0;
				}
				else if (Frames == 5)
				{
					FAAHarnessScenario::Apply(World);
				}
				else if (Frames > 8)
				{
					// What Windows does when the game's window comes up in front.
					if (!FSlateApplication::Get().GetUserFocusedWidget(FSlateApplication::Get().GetUserIndexForKeyboard()).IsValid())
					{
						UE_LOG(LogAboveAmbient, Display, TEXT("AAHands: the viewport had no focus; it has now"));
						FSlateApplication::Get().SetAllUserFocusToGameViewport();
					}
					Enter(EPhase::Resting);
				}
				break;
			}

			case EPhase::Acting:
				GoOn(*View, *World);
				break;

			case EPhase::Resting:
			case EPhase::LettingGo:
				Fingers.Hold(StepSeconds);
				if (Frames >= (Actions.IsValidIndex(ActionIndex) && Actions[ActionIndex].Keys.Contains(EKeys::LeftMouseButton) ? MinRestStepsAfterClick : MinRestSteps)
					&& (Fingers.GetDown().Num() > 0 || Frames >= MaxRestSteps || IsAtRest(*World)))
				{
					World->SetShouldTick(false);
					if (Phase == EPhase::LettingGo)
					{
						AnswerAction(*World);
						break;
					}
					Enter(EPhase::Settling);
				}
				break;

			case EPhase::Settling:
				World->SetShouldTick(false);
				if (Frames >= (PictureCount == 0 || bUndrawnSteps ? LongSettleFrames : SettleFrames) && (!IsStillLoading() || Now() - PhaseStarted > (PictureCount == 0 ? 300.0 : 20.0)))
				{
					bPictureDone = false;
					PicturePath = FPaths::Combine(Folder, FString::Printf(TEXT("%03d.png"), PictureCount + 1));
					CapturedHandle = UGameViewportClient::OnScreenshotCaptured().AddRaw(this, &FHandsSession::OnCaptured);
					// The name is unused (the delegate receives the picture) but must not be empty.
					FScreenshotRequest::RequestScreenshot(PicturePath, /*bInShowUI*/ false, /*bAddFilenameSuffix*/ false);
					Enter(EPhase::Picturing);
				}
				break;

			case EPhase::Picturing:
				if (bPictureDone || Now() - PhaseStarted > 30.0)
				{
					UGameViewportClient::OnScreenshotCaptured().Remove(CapturedHandle);
					CapturedHandle.Reset();
					if (KeysAfterPicture.Num() > 0)
					{
						Fingers.Release(KeysAfterPicture);
						KeysAfterPicture.Reset();
						World->SetShouldTick(true);
						Enter(EPhase::LettingGo);
						break;
					}
					AnswerAction(*World);
				}
				break;

			default:
				break;
			}

			if (Phase == EPhase::Waiting)
			{
				WaitForLine(*World);
			}
			return true;
		}

		// ---- Lines ----

		/** Stands still, taking nothing of the PC, until a line comes that can be read, or an end. */
		void WaitForLine(UWorld& World)
		{
			if (GLog)
			{
				GLog->Flush();
			}
			FSlowHeartBeatScope NoHangDetection;
			const double WaitStarted = Now();
			while (true)
			{
				const FString LinePath = FPaths::Combine(Folder, FString::Printf(TEXT("do-%d.txt"), LineCount + 1));
				FString Text;
				// In the moment the file gets its name it is there, but whoever gave it still holds it. Then it is read
				// at the next look: taken for an empty line it would be refused.
				if (IFileManager::Get().FileExists(*LinePath) && FFileHelper::LoadFileToString(Text, *LinePath) && !Text.IsEmpty())
				{
					++LineCount;
					if (BeginLine(World, Text))
					{
						return;
					}
				}
				if (IsToldToStop())
				{
					Leave(TEXT("it was told to stop"));
					return;
				}
				if (Now() - WaitStarted > IdleSeconds)
				{
					Leave(FString::Printf(TEXT("there was no action for %.0f minutes"), IdleSeconds / 60.0));
					return;
				}
				if (Now() - Started > TotalSeconds)
				{
					Leave(FString::Printf(TEXT("the time for a whole session, %.0f minutes, was over"), TotalSeconds / 60.0));
					return;
				}
				FPlatformProcess::Sleep(0.015f);
			}
		}

		bool IsToldToStop() const
		{
			return IFileManager::Get().FileExists(*FPaths::Combine(Folder, TEXT("stop.txt")));
		}

		/** Starts on the first action of a line. False if the line is refused: the answer says why. */
		bool BeginLine(UWorld& World, const FString& Text)
		{
			AnswerPath = FPaths::Combine(Folder, FString::Printf(TEXT("answer-%d.txt"), LineCount));
			// The first line of the file is the script's: how many seconds of the PC's time all of it may take.
			FString Cap;
			FString Line;
			if (!Text.Split(TEXT("\n"), &Cap, &Line) || !FParse::Value(*Cap, TEXT("cap="), LineSeconds))
			{
				Line = Text;
				LineSeconds = 100.0;
			}
			LineStarted = Now();
			FString Why;
			if (!FAAHands::Parse(Line, Actions, Why))
			{
				UE_LOG(LogAboveAmbient, Display, TEXT("AAHands: refused: %s"), *Why);
				Answer(FString::Printf(TEXT("Refused, nothing was done. %s\n%s"), *Why, *FAAHands::GetHelp()));
				Answer(TEXT("#refused"));
				return false;
			}
			ActionIndex = 0;
			BeginAction(World);
			return true;
		}

		void Answer(const FString& Line) const
		{
			// Another program may hold the file for a moment, a virus scanner for one, and the script waits for every line.
			for (int32 Try = 0; Try < 50; ++Try)
			{
				if (FFileHelper::SaveStringToFile(Line + TEXT("\n"), *AnswerPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
					&IFileManager::Get(), FILEWRITE_Append | FILEWRITE_AllowRead))
				{
					return;
				}
				FPlatformProcess::Sleep(0.02f);
			}
			UE_LOG(LogAboveAmbient, Warning, TEXT("AAHands: can't write to %s: %s"), *AnswerPath, *Line);
		}

		// ---- Actions ----

		void BeginAction(UWorld& World)
		{
			using EKind = FAAHandsAction::EKind;
			const FAAHandsAction& Action = Actions[ActionIndex];
			UE_LOG(LogAboveAmbient, Display, TEXT("AAHands: %03d %s"), PictureCount + 1, *Action.Text);
			ActionSteps = FMath::RoundToInt32(Action.Seconds * FAAHands::StepsPerSecond);
			MouseSteps.Reset();
			CutAfterSeconds = -1.0;
			CutWhy.Reset();
			bHadLetGo = HasTimeLetGo(World);
			if (Action.Kind == EKind::Picture)
			{
				Enter(EPhase::Settling);
				return;
			}
			World.SetShouldTick(true);
			Enter(EPhase::Acting);
			switch (Action.Kind)
			{
			case EKind::Keys:
				ActionSteps = FMath::Max(TapSteps, ActionSteps);
				Fingers.Press(Action.Keys);
				break;
			case EKind::KeyDown:
				Fingers.Press(Action.Keys);
				break;
			case EKind::KeyUp:
				Fingers.Release(Action.Keys.Num() > 0 ? Action.Keys : TArray<FKey>(Fingers.GetDown()));
				break;
			case EKind::Mouse:
				MouseSteps = FAAHands::SplitCounts(Action.Counts, Action.Seconds);
				ActionSteps = MouseSteps.Num();
				Fingers.MoveMouse(MouseSteps[0]);
				break;
			case EKind::Wheel:
				// A notch every second step.
				ActionSteps = 2 * FMath::Abs(Action.Notches);
				Fingers.TurnWheel(Action.Notches);
				break;
			default:
				break;
			}
		}

		/**
		 * True from the moment the game lets go of fast time by itself, because of something the player should see,
		 * until the key comes up. For that long it says what it was.
		 */
		static bool HasTimeLetGo(const UWorld& World)
		{
			const AAAPlayerController* Controller = Cast<AAAPlayerController>(World.GetFirstPlayerController());
			const UAAFastTimeComponent* Fast = Controller ? Controller->GetFastTime() : nullptr;
			return Fast && !Fast->GetStopText().IsEmpty();
		}

		/** One step of the world has gone by since the last call. */
		void GoOn(UGameViewportClient& View, const UWorld& World)
		{
			using EKind = FAAHandsAction::EKind;
			const FAAHandsAction& Action = Actions[ActionIndex];
			// A person looks up then. Whoever sees only the picture at the end of the action would learn of it a
			// minute later, or never: what the game says is gone as soon as the key is.
			const bool bLetGo = !bHadLetGo && HasTimeLetGo(World);
			if (Frames < ActionSteps && !bLetGo && Now() - LineStarted <= LineSeconds && !((Frames & 31) == 0 && IsToldToStop()))
			{
				Fingers.Hold(StepSeconds);
				if (Action.Kind == EKind::Mouse)
				{
					Fingers.MoveMouse(MouseSteps[Frames]);
				}
				else if (Action.Kind == EKind::Wheel && (Frames & 1) == 0)
				{
					Fingers.TurnWheel(Action.Notches);
				}
				// A 3D picture of every step would make a long wait ten times as long.
				View.bDisableWorldRendering = ActionSteps - Frames > DrawnSteps;
				bUndrawnSteps |= View.bDisableWorldRendering;
				return;
			}
			View.bDisableWorldRendering = false;
			if (Frames < ActionSteps)
			{
				CutAfterSeconds = static_cast<double>(Frames) / FAAHands::StepsPerSecond;
				CutWhy = bLetGo ? FString(TEXT("the game has let go of fast time by itself; the picture shows what it says"))
					: FString::Printf(TEXT("the time of this line, %.0f s, is over"), LineSeconds);
			}
			if (Action.Kind == EKind::Keys)
			{
				if (bLetGo)
				{
					KeysAfterPicture = Action.Keys;
				}
				else
				{
					Fingers.Release(Action.Keys);
				}
			}
			Enter(EPhase::Resting);
		}

		/** The picture after an action is there: says so, and goes on with the next one or waits. */
		void AnswerAction(UWorld& World)
		{
			++PictureCount;
			bUndrawnSteps = false;
			const bool bStart = PictureCount == 1;
			FString Line = FString::Printf(TEXT("%03d  %s"), PictureCount, bStart ? TEXT("start") : *Actions[ActionIndex].Text);
			if (CutAfterSeconds >= 0.0)
			{
				Line += FString::Printf(TEXT("  (only %.1f s of it: %s)"), CutAfterSeconds, *CutWhy);
			}
			if (Fingers.GetDown().Num() > 0)
			{
				Line += TEXT("  (still down:");
				for (const FKey& Key : Fingers.GetDown())
				{
					Line += TEXT(" ") + Key.ToString();
				}
				Line += TEXT(")");
			}
			Answer(Line + TEXT("  ") + (bPictureDone ? PicturePath : FString(TEXT("no picture: it could not be taken or written"))));
			if (bStart)
			{
				AnswerMouse(World);
				Answer(TEXT("#ready"));
				Enter(EPhase::Waiting);
				return;
			}
			++ActionIndex;
			const bool bTimeOver = Now() - LineStarted > LineSeconds;
			// What comes after a cut action was thought up for a game in which nothing has happened: it is left undone.
			const bool bCut = CutAfterSeconds >= 0.0 || bTimeOver;
			if (ActionIndex < Actions.Num() && !bCut)
			{
				BeginAction(World);
				return;
			}
			if (ActionIndex < Actions.Num())
			{
				FString Left;
				for (; ActionIndex < Actions.Num(); ++ActionIndex)
				{
					Left += (Left.IsEmpty() ? TEXT("") : TEXT("; ")) + Actions[ActionIndex].Text;
				}
				Answer(TEXT("Not done any more: ") + Left + (bTimeOver ? TEXT("  (the time of this line is over)") : TEXT("")));
			}
			Answer(bCut ? TEXT("#cut") : TEXT("#done"));
			Enter(EPhase::Waiting);
		}

		/** What a person feels in the first seconds with a mouse: how far a movement goes. */
		void AnswerMouse(const UWorld& World) const
		{
			const UGameViewportClient* View = World.GetGameViewport();
			const APlayerController* Controller = World.GetFirstPlayerController();
			if (View == nullptr || View->Viewport == nullptr || Controller == nullptr || Controller->PlayerCameraManager == nullptr)
			{
				return;
			}
			const FIntPoint Size = View->Viewport->GetSizeXY();
			const double CountsPerDegree = FAAHands::GetCountsPerQuarterTurn() / 90.0;
			// In the middle of a picture, a pixel is this many degrees; towards the edges it is less.
			const double DegreesPerPixel = FMath::RadiansToDegrees(2.0 * FMath::Tan(FMath::DegreesToRadians(Controller->PlayerCameraManager->GetFOVAngle() * 0.5)) / FMath::Max(1, Size.X));
			Answer(FString::Printf(TEXT("The mouse: %.0f counts turn the view by 90 degrees. To aim at something near the middle of the picture: %.1f counts for each pixel ")
				TEXT("(%.1f halfway to the edge). While a window is open, 100 counts move its cursor by %.1f pixels."),
				FAAHands::GetCountsPerQuarterTurn(), DegreesPerPixel * CountsPerDegree, CountsPerDegree * FMath::RadiansToDegrees(FMath::Atan(FMath::DegreesToRadians(DegreesPerPixel * Size.X * 0.25))) / (Size.X * 0.25),
				100.0 * FAAHands::GetCursorUnitsPerCount() * Size.Y / 1080.0));
		}

		static bool IsAtRest(const UWorld& World)
		{
			const APlayerController* Controller = World.GetFirstPlayerController();
			const ACharacter* Avatar = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
			return Avatar == nullptr || (Avatar->GetVelocity().Size() < 1.0 && Avatar->GetCharacterMovement()->IsMovingOnGround());
		}

		/** True while the editor's build still makes shaders and textures, or textures are on their way. */
		static bool IsStillLoading()
		{
#if WITH_EDITOR
			if (FAssetCompilingManager::Get().GetNumRemainingAssets() > 0)
			{
				return true;
			}
#endif
			return IStreamingManager::Get().GetNumWantingResources() > 0;
		}

		void OnCaptured(int32 Width, int32 Height, const TArray<FColor>& Colors)
		{
			if (Phase != EPhase::Picturing || bPictureDone || Width <= 0 || Height <= 0 || Colors.Num() != Width * Height)
			{
				return;
			}
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Colors.GetData(), Colors.Num()), Png);
			bPictureDone = Png.Num() > 0 && FFileHelper::SaveArrayToFile(Png, *PicturePath);
		}

		void Leave(const FString& Reason)
		{
			UE_LOG(LogAboveAmbient, Display, TEXT("AAHands: the game ends: %s"), *Reason);
			FFileHelper::SaveStringToFile(Reason, *FPaths::Combine(Folder, TEXT("ended.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			if (Phase != EPhase::Waiting)
			{
				Answer(TEXT("#ended"));
			}
			Enter(EPhase::Leaving);
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}

		const FString Folder;
		FString AnswerPath;
		const double IdleSeconds;
		const double TotalSeconds;
		const double Started;
		FTSTicker::FDelegateHandle TickHandle;
		FDelegateHandle CapturedHandle;

		EPhase Phase = EPhase::Loading;
		/** Frames of the engine in this phase; while the world goes on, also its steps. */
		int32 Frames = 0;
		double PhaseStarted = 0.0;

		int32 PictureCount = 0;
		FString PicturePath;
		bool bPictureDone = false;
		/** Steps of the world went by since the last picture that were not drawn. */
		bool bUndrawnSteps = false;

		int32 LineCount = 0;
		double LineSeconds = 0.0;
		double LineStarted = 0.0;
		TArray<FAAHandsAction> Actions;
		int32 ActionIndex = 0;
		int32 ActionSteps = 0;
		TArray<FIntPoint> MouseSteps;
		/** Seconds of the action that were done when it was cut short, and why; below 0 if it was done to the end. */
		double CutAfterSeconds = -1.0;
		FString CutWhy;
		/** The game had let go of fast time before the action began. */
		bool bHadLetGo = false;
		/** Keys of the action that stay down until its picture is taken. */
		TArray<FKey> KeysAfterPicture;

		FAAFingers Fingers;
	};

	TUniquePtr<FHandsSession> GHands;
}

// ---- Fingers ----

void FAAFingers::Send(const FKey& Key, bool bPressed, bool bRepeat) const
{
	FSlateApplication& Slate = FSlateApplication::Get();
	if (Key.IsMouseButton())
	{
		const EMouseButtons::Type Button = Key == EKeys::LeftMouseButton ? EMouseButtons::Left : Key == EKeys::RightMouseButton ? EMouseButtons::Right
			: Key == EKeys::MiddleMouseButton ? EMouseButtons::Middle : Key == EKeys::ThumbMouseButton ? EMouseButtons::Thumb01 : EMouseButtons::Thumb02;
		if (bPressed)
		{
			Slate.OnMouseDown(TSharedPtr<FGenericWindow>(), Button);
		}
		else
		{
			Slate.OnMouseUp(Button);
		}
		return;
	}
	// Not Slate's OnKeyDown: that asks the window's application for the modifier keys, and offscreen there is no window.
	auto IsDown = [this](const FKey& Modifier) { return Down.Contains(Modifier); };
	const FModifierKeysState Modifiers(IsDown(EKeys::LeftShift), IsDown(EKeys::RightShift), IsDown(EKeys::LeftControl), IsDown(EKeys::RightControl),
		IsDown(EKeys::LeftAlt), IsDown(EKeys::RightAlt), false, false, false);
	const uint32* KeyCode = nullptr;
	const uint32* CharCode = nullptr;
	FInputKeyManager::Get().GetCodesFromKey(Key, KeyCode, CharCode);
	const FKeyEvent Event(Key, Modifiers, Slate.GetUserIndexForKeyboard(), bRepeat, CharCode ? *CharCode : 0, KeyCode ? *KeyCode : 0);
	if (bPressed)
	{
		Slate.ProcessKeyDownEvent(Event);
	}
	else
	{
		Slate.ProcessKeyUpEvent(Event);
	}
}

void FAAFingers::Press(const TArray<FKey>& Keys)
{
	// Shift and its like first: W+Shift is meant as Shift and W.
	TArray<FKey> InOrder = Keys;
	InOrder.StableSort([](const FKey& A, const FKey& B) { return A.IsModifierKey() && !B.IsModifierKey(); });
	for (const FKey& Key : InOrder)
	{
		if (Down.Contains(Key))
		{
			continue;
		}
		Down.Add(Key);
		Send(Key, true, false);
		if (!Key.IsMouseButton())
		{
			Repeating = Key;
			RepeatIn = AAHandsParts::RepeatAfterSeconds;
		}
	}
}

void FAAFingers::Release(const TArray<FKey>& Keys)
{
	for (int32 Index = Keys.Num() - 1; Index >= 0; --Index)
	{
		if (Down.Remove(Keys[Index]) == 0)
		{
			continue;
		}
		Send(Keys[Index], false, false);
		if (Repeating == Keys[Index])
		{
			Repeating = FKey();
		}
	}
}

void FAAFingers::Hold(double DeltaSeconds)
{
	if (!Repeating.IsValid())
	{
		return;
	}
	RepeatIn -= DeltaSeconds;
	if (RepeatIn <= 0.0)
	{
		// One a frame at most: with long frames a real keyboard's repeats would pile up, and nobody needs that here.
		RepeatIn = FMath::Max(0.0, RepeatIn + AAHandsParts::RepeatEverySeconds);
		Send(Repeating, true, true);
	}
}

void FAAFingers::MoveMouse(const FIntPoint& Counts)
{
	FSlateApplication::Get().OnRawMouseMove(Counts.X, Counts.Y);
}

void FAAFingers::TurnWheel(int32 Notches)
{
	FSlateApplication::Get().OnMouseWheel(Notches > 0 ? 1.0f : -1.0f);
}

// ---- Hands ----

FString FAAHands::GetHelp()
{
	return FString(
		TEXT("What there is, separated with ;\n")
		TEXT("  W 1.5           holds a key for so many seconds of the game's time; several at once: W+Shift 2\n")
		TEXT("  B               taps a key\n")
		TEXT("  click           taps the left mouse button; also rightclick and middleclick; hold click 1 holds it\n")
		TEXT("  mouse 300 -40   moves the mouse by counts: to the right (left with -) and down (up with -);\n")
		TEXT("                  a third number is the seconds it takes\n")
		TEXT("  wheel 1         turns the mouse wheel by notches, away from you (towards you with -)\n")
		TEXT("  wait 5          lets seconds pass\n")
		TEXT("  keydown W       presses a key and leaves it down; keyup W lets go of it, keyup all of everything\n")
		TEXT("  picture         only takes a picture\n")
		TEXT("Keys: A to Z, 0 to 9, F1 to F12, Space, Shift, Ctrl, Alt, Tab, Enter, Escape, Backspace, Up, Down, Left,\n")
		TEXT("Right, and all others of a keyboard by the engine's names (LeftBracket, NumPadOne, ...)."));
}

bool FAAHands::Parse(const FString& Line, TArray<FAAHandsAction>& OutActions, FString& OutError)
{
	OutActions.Reset();
	OutError.Reset();
	TArray<FString> Parts;
	Line.Replace(TEXT("\r"), TEXT(";")).Replace(TEXT("\n"), TEXT(";")).Replace(TEXT("\t"), TEXT(" ")).ParseIntoArray(Parts, TEXT(";"));
	for (const FString& Part : Parts)
	{
		const FString Text = Part.TrimStartAndEnd();
		if (Text.IsEmpty())
		{
			continue;
		}
		FAAHandsAction Action;
		FString Why;
		if (!AAHandsParts::ReadAction(Text, Action, Why))
		{
			OutActions.Reset();
			OutError = FString::Printf(TEXT("'%s': %s."), *Text, *Why);
			return false;
		}
		OutActions.Add(MoveTemp(Action));
	}
	constexpr int32 Limit = AAHandsParts::MaxActionsPerLine;
	if (OutActions.Num() == 0 || OutActions.Num() > Limit)
	{
		OutError = OutActions.Num() == 0 ? FString(TEXT("There is no action in it.")) : FString::Printf(TEXT("These are %d actions; the limit is %d."), OutActions.Num(), Limit);
		OutActions.Reset();
		return false;
	}
	return true;
}

TArray<FIntPoint> FAAHands::SplitCounts(const FIntPoint& Counts, double Seconds)
{
	// A hand takes a tenth of a second for a small movement and half a second for a wide one.
	const int32 Longest = FMath::Max(FMath::Abs(Counts.X), FMath::Abs(Counts.Y));
	const int32 Steps = Seconds > 0.0 ? FMath::Max(1, FMath::RoundToInt32(Seconds * StepsPerSecond)) : FMath::Clamp(Longest / 150, 3, 15);
	TArray<FIntPoint> Result;
	FIntPoint Before = FIntPoint::ZeroValue;
	for (int32 Step = 1; Step <= Steps; ++Step)
	{
		const double Part = static_cast<double>(Step) / Steps;
		const FIntPoint Now(FMath::RoundToInt32(Counts.X * Part), FMath::RoundToInt32(Counts.Y * Part));
		Result.Add(Now - Before);
		Before = Now;
	}
	return Result;
}

namespace AAHandsParts
{
	/** The engine scales the mouse before the game sees it (0.07, in BaseInput.ini). */
	double GetMouseScale()
	{
		for (const FInputAxisConfigEntry& Entry : GetDefault<UInputSettings>()->AxisConfig)
		{
			if (Entry.AxisKeyName == EKeys::MouseX.GetFName())
			{
				return Entry.AxisProperties.Sensitivity;
			}
		}
		return 1.0;
	}

	/** An empty window, to see how far its cursor moves. */
	class FEmptyWindow final : public FAAHudWindow
	{
	public:
		virtual FName GetId() const override { return TEXT("HandsEmpty"); }
		virtual void Draw(FAAHudPainter& /*Painter*/, const FVector2D& /*Cursor*/) override {}
	};
}

double FAAHands::GetCountsPerQuarterTurn()
{
	return 90.0 / FMath::Max(1.0e-6, AAHandsParts::GetMouseScale() * UAAGameSettings::Get().LookSensitivity);
}

double FAAHands::GetCursorUnitsPerCount()
{
	FAAWindows Windows;
	Windows.Open(MakeShared<AAHandsParts::FEmptyWindow>());
	const FVector2D Before = Windows.GetCursor();
	constexpr double Counts = 100.0;  // few enough to stay on the screen
	Windows.MoveCursor(FVector2D(Counts * AAHandsParts::GetMouseScale(), 0.0));
	return (Windows.GetCursor().X - Before.X) / Counts;
}

void FAAHands::StartIfRequested()
{
	FString Folder;
	if (AAHandsParts::GHands.IsValid() || !FParse::Value(FCommandLine::Get(), TEXT("AAHands="), Folder) || Folder.IsEmpty())
	{
		return;
	}
	if (IsRunningCommandlet() || GIsEditor || !FApp::CanEverRender())
	{
		UE_LOG(LogAboveAmbient, Error, TEXT("AAHands: needs a rendering game process (-game, no -nullrhi)."));
		FPlatformMisc::RequestExitWithStatus(false, 1);
		return;
	}
	Folder = FPaths::ConvertRelativePathToFull(Folder);
	double IdleMinutes = 20.0;
	double TotalMinutes = 180.0;
	FParse::Value(FCommandLine::Get(), TEXT("AAHandsIdleMinutes="), IdleMinutes);
	FParse::Value(FCommandLine::Get(), TEXT("AAHandsTotalMinutes="), TotalMinutes);
	IdleMinutes = FMath::Clamp(IdleMinutes, 0.1, 180.0);
	TotalMinutes = FMath::Clamp(TotalMinutes, 0.1, 180.0);

	// Every frame is the same thirtieth of a second for the game, however long the PC takes for it.
	FApp::SetUseFixedTimeStep(true);
	FApp::SetFixedDeltaTime(1.0 / StepsPerSecond);
	// The heat sim gives up steps that don't fit into a frame's time. Here nobody waits for a frame.
	GetMutableDefault<UAAGameSettings>()->SimBudgetMsPerFrame = 1000.0f;

	UE_LOG(LogAboveAmbient, Display, TEXT("AAHands: session in %s; ends after %.1f minutes without an action and %.1f in all"), *Folder, IdleMinutes, TotalMinutes);
	AAHandsParts::GHands = MakeUnique<AAHandsParts::FHandsSession>(Folder, IdleMinutes * 60.0, TotalMinutes * 60.0);
	FCoreDelegates::OnEnginePreExit.AddLambda([]() { AAHandsParts::GHands.Reset(); });
}
