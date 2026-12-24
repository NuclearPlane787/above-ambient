#include "AAInputProbe.h"

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAGameUserSettings.h"
#include "AAHands.h"
#include "AAHudWindow.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AASaveSubsystem.h"
#include "AAThermalVisorComponent.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputMappingContext.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

// Not an unnamed namespace: several files are compiled as one, and names in it would be in each other's way.
namespace AAInputProbeParts
{
	/**
	 * What is still to be checked, and what it waits for (spec 004). input-check.ps1 shows the list. Whoever
	 * brings one of these in writes its check here and takes the line out.
	 */
	const TCHAR* const StillToCheck[] = {
		TEXT("the key of a tile and a click on a tile take that piece into the hand, and no number picks a tool behind the window (AABuildMenu.cpp)"),
		TEXT("a recipe chosen by its key and by a click, and the machine's switch, reach the bridge (AAMachineWindow.cpp)"),
		TEXT("the store's own window opens at a store, and its goods are in it (AAMachineWindow.cpp)"),
		TEXT("F lets go by itself when a machine stops, and has to be pressed again (AAFastTime.cpp)"),
		TEXT("F7 brings goods, crates, the machines' orders, the clock and the player back too (AASaveSubsystem.cpp)"),
		TEXT("the button held down lays a row (AABuildToolComponent.cpp)"),
	};

	/** Keys of the game that are coming and have no check yet: F3 shows numbers for developers. */
	const FKey KeysStillToCheck[] = { EKeys::F3 };

	constexpr double MaxProbeSeconds = 90.0;
	/** Frames that a key is down for a tap, and frames for the game to do what it does then. */
	constexpr int32 TapFrames = 3;

	class FInputProbe
	{
	public:
		FInputProbe(UWorld* InWorld, const FString& InOutPath) : World(InWorld), OutPath(InOutPath) {}

		/** One frame. True once all is done. */
		bool Tick()
		{
			if (bDone)
			{
				return true;
			}
			if (Avatar() == nullptr || Build() == nullptr || Clock() == nullptr)
			{
				Finish(TEXT("there is no player, or nothing to build with, in this world"));
				return true;
			}
			if (FCString::Stristr(FCommandLine::Get(), TEXT("AAQuickSave=")) == nullptr)
			{
				Finish(TEXT("it saves and loads, and needs a file of its own for that: -AAQuickSave=<path>"));
				return true;
			}
			const double Now = FPlatformTime::Seconds();
			if (Steps.Num() == 0)
			{
				Started = Now;
				AddAllSteps();
			}
			if (Now - Started > MaxProbeSeconds)
			{
				Finish(FString::Printf(TEXT("the sequence took longer than %.0f s"), MaxProbeSeconds));
				return true;
			}
			Fingers.Hold(FApp::GetDeltaTime());

			if (StepIndex >= 0)
			{
				const FStep& Step = Steps[StepIndex];
				++StepFrames;
				if (Step.EachFrame)
				{
					Step.EachFrame();
				}
				LastFrames = StepFrames;
				LastSeconds = Now - StepStarted;
				if (StepFrames < Step.Frames || LastSeconds < Step.Seconds)
				{
					return false;
				}
			}
			// Steps that take no time follow in the same frame.
			while (++StepIndex < Steps.Num())
			{
				StepStarted = Now;
				StepFrames = 0;
				if (Steps[StepIndex].Do)
				{
					Steps[StepIndex].Do();
				}
				if (Steps[StepIndex].Frames > 0 || Steps[StepIndex].Seconds > 0.0)
				{
					return false;
				}
			}
			Finish(FString());
			return true;
		}

	private:
		// ---- Whom it asks ----

		AAAPlayerController* Player() const { return World.IsValid() ? Cast<AAAPlayerController>(World->GetFirstPlayerController()) : nullptr; }
		AAAPlayerCharacter* Avatar() const { return Player() ? Cast<AAAPlayerCharacter>(Player()->GetPawn()) : nullptr; }
		UAABuildSubsystem* Build() const { return World.IsValid() ? World->GetSubsystem<UAABuildSubsystem>() : nullptr; }
		UAATimeOfDaySubsystem* Clock() const { return World.IsValid() ? World->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr; }
		UAABuildToolComponent* Tool() const { return Player()->GetBuildTool(); }
		FAAWindows& Windows() const { return Player()->GetWindows(); }

		/** The keys and buttons the game listens to. */
		TArray<FKey> KeysOfTheGame() const
		{
			TArray<FKey> Keys;
			for (const FEnhancedActionKeyMapping& Mapping : Player()->GetMappingContext()->GetMappings())
			{
				if (!Mapping.Key.IsAnalog())
				{
					Keys.AddUnique(Mapping.Key);
				}
			}
			return Keys;
		}

		/** The game viewport's view mode (lit, unlit, ...): the engine's own debug keys change it. */
		static int32 ViewMode() { return GEngine && GEngine->GameViewport ? GEngine->GameViewport->ViewModeIndex : -1; }

		FString OpenWindow() const { return Windows().IsOpen() ? Windows().Get()->GetId().ToString() : FString(TEXT("none")); }

		/** Everything that stands, in an order of its own: two bases are the same if this is. */
		FString Base() const
		{
			TArray<FString> Lines;
			for (const FAAPiece& Piece : Build()->GetPieces())
			{
				Lines.Add(FString::Printf(TEXT("%s %s %d %d"), AABuild::TypeId(Piece.Type), *Piece.Origin.ToString(), Piece.Rotation, Piece.bDoorOpen ? 1 : 0));
			}
			Lines.Sort();
			return FString::Join(Lines, TEXT("; "));
		}

		// ---- Steps ----

		struct FStep
		{
			TFunction<void()> Do;
			/** The next step comes after at least so many frames and so many seconds. */
			int32 Frames = 0;
			double Seconds = 0.0;
			TFunction<void()> EachFrame;
		};

		void Do(TFunction<void()> What, int32 Frames = 0, double Seconds = 0.0)
		{
			FStep& Step = Steps.AddDefaulted_GetRef();
			Step.Do = MoveTemp(What);
			Step.Frames = Frames;
			Step.Seconds = Seconds;
		}

		void Wait(double Seconds) { Do(nullptr, 1, Seconds); }

		void EveryFrame(TFunction<void()> What, int32 Frames, double Seconds = 0.0)
		{
			Do(nullptr, Frames, Seconds);
			Steps.Last().EachFrame = MoveTemp(What);
		}

		void Hold(const FKey& Key, double Seconds)
		{
			Tried.AddUnique(Key);
			Do([this, Key]() { Fingers.Press({ Key }); }, TapFrames, Seconds);
			Do([this, Key]() { Fingers.Release({ Key }); }, TapFrames);
		}
		void Tap(const FKey& Key) { Hold(Key, 0.0); }

		/** Moves the mouse by so many counts in each of so many frames. */
		void Mouse(const FIntPoint& Counts, int32 Frames)
		{
			EveryFrame([Counts]() { FAAFingers::MoveMouse(Counts); }, Frames);
			Do(nullptr, TapFrames);
		}

		/** Looks at what the steps before have done, and says in OutSaw what it was. */
		void Check(const FString& Name, TFunction<bool(FString& /*OutSaw*/)> Look)
		{
			Do([this, Name, Look = MoveTemp(Look)]()
			{
				FResult& Result = Results.AddDefaulted_GetRef();
				Result.Name = Name;
				Result.bOk = Look(Result.Saw);
			});
		}

		/** Puts the player at a place on the ground and turns his view to another (metres). */
		void Go(double X, double Y, const FVector& LookAt)
		{
			Do([this, X, Y]() { Avatar()->SetActorLocation(FVector(X * 100.0, Y * 100.0, 100.0), false, nullptr, ETeleportType::TeleportPhysics); }, 3, 0.3);
			Do([this, LookAt]() { Player()->SetControlRotation((LookAt * 100.0 - Avatar()->GetFirstPersonCamera()->GetComponentLocation()).Rotation()); }, TapFrames);
		}

		// ---- Where the player is, compared with before ----

		void Mark()
		{
			MarkPlace = Avatar()->GetActorLocation();
			MarkView = Player()->GetControlRotation();
			MarkCursor = Windows().GetCursor();
		}
		/** Centimetres since Mark, as the player looked then: forward, to the right, up. */
		FVector Moved() const { return FRotator(0.0, MarkView.Yaw, 0.0).UnrotateVector(Avatar()->GetActorLocation() - MarkPlace); }
		/** Degrees since Mark: to the right and up. */
		FVector2D Turned() const { return FVector2D(FRotator::NormalizeAxis(Player()->GetControlRotation().Yaw - MarkView.Yaw), FRotator::NormalizeAxis(Player()->GetControlRotation().Pitch - MarkView.Pitch)); }

		// ---- The sequence ----

		void AddAllSteps()
		{
			AddWalking();
			AddTools();
			AddWindows();
			AddUsing();
			AddFastTime();
			AddSaving();
			Go(-19.0, 9.0, FVector(-11.0, 19.0, 1.0));  // for the picture at the end

			Check(TEXT("No key does something of the engine's too"), [this, Before = ViewMode()](FString& Saw)
			{
				// F5 would switch the view mode.
				Saw = FString::Printf(TEXT("view mode %d before, %d after"), Before, ViewMode());
				return ViewMode() == Before;
			});
			Check(TEXT("Every key of the game was tried"), [this](FString& Saw)
			{
				FString Forgotten;
				int32 Count = 0;
				for (const FKey& Key : KeysOfTheGame())
				{
					++Count;
					if (!Tried.Contains(Key))
					{
						(MakeArrayView(KeysStillToCheck).Contains(Key) ? NotTried : Forgotten) += TEXT(" ") + Key.ToString();
					}
				}
				Saw = Forgotten.IsEmpty() ? FString::Printf(TEXT("%d keys and buttons"), Count) : TEXT("not") + Forgotten;
				return Forgotten.IsEmpty();
			});
			Check(TEXT("The settings' limit of the frame rate"), [this](FString& Saw)
			{
				// The limit of the settings must be the one that the engine keeps to.
				UAAGameUserSettings* Settings = Cast<UAAGameUserSettings>(GEngine->GetGameUserSettings());
				Limit = GEngine->GetMaxFPS();
				Saw = FString::Printf(TEXT("%.0f frames a second, limit %.0f"), FramesPerSecond, Limit);
				return Settings && Limit == Settings->GetEffectiveFrameRateLimit() && (Limit <= 0.0f || FramesPerSecond < Limit * 1.05);
			});
		}

		void AddWalking()
		{
			Tried.Add(EKeys::W);
			Do([this]() { Mark(); Fingers.Press({ EKeys::W }); }, 1, 1.0);
			Do([this]() { FramesPerSecond = LastFrames / FMath::Max(1.0e-6, LastSeconds); Fingers.Release({ EKeys::W }); }, 1, 0.5);
			Do([this]() { WalkedForward = Moved().X; }, 1, 0.3);
			Check(TEXT("W for 1 s"), [this](FString& Saw)
			{
				const double More = FMath::Abs(Moved().X - WalkedForward);
				Saw = FString::Printf(TEXT("%.0f cm forward, %.0f cm sideways, %.1f cm more after it was let go"), WalkedForward, Moved().Y, More);
				return WalkedForward > 150.0 && FMath::Abs(Moved().Y) < 20.0 && More < 5.0;
			});

			Do([this]() { Mark(); });
			Hold(EKeys::S, 1.0);
			Wait(0.5);
			Check(TEXT("S for 1 s"), [this](FString& Saw)
			{
				Saw = FString::Printf(TEXT("%.0f cm back"), -Moved().X);
				return Moved().X < -150.0 && FMath::Abs(Moved().Y) < 20.0;
			});

			Do([this]() { Mark(); });
			Hold(EKeys::A, 0.5);
			Wait(0.5);
			Do([this]() { WalkedLeft = -Moved().Y; Mark(); });
			Hold(EKeys::D, 0.5);
			Wait(0.5);
			Check(TEXT("A, then D, for 0.5 s"), [this](FString& Saw)
			{
				Saw = FString::Printf(TEXT("%.0f cm to the left, %.0f cm to the right"), WalkedLeft, Moved().Y);
				return WalkedLeft > 60.0 && Moved().Y > 60.0;
			});

			Do([this]() { Mark(); Fingers.Press({ EKeys::LeftShift }); }, TapFrames);
			Tried.Add(EKeys::LeftShift);
			Hold(EKeys::W, 1.0);
			Do([this]() { Fingers.Release({ EKeys::LeftShift }); }, 1, 0.5);
			Check(TEXT("Shift and W for 1 s"), [this](FString& Saw)
			{
				Saw = FString::Printf(TEXT("%.0f cm forward"), Moved().X);
				return Moved().X > WalkedForward * 1.2;
			});

			Do([this]() { Mark(); });
			Mouse(FIntPoint(10, -5), 20);
			Check(TEXT("Mouse 200 counts right, 100 up"), [this](FString& Saw)
			{
				const double Asked = 200.0 * 90.0 / FAAHands::GetCountsPerQuarterTurn();
				Saw = FString::Printf(TEXT("the view turned %.1f degrees right, %.1f up"), Turned().X, Turned().Y);
				return FMath::IsNearlyEqual(Turned().X, Asked, Asked * 0.03) && FMath::IsNearlyEqual(Turned().Y, Asked * 0.5, Asked * 0.03);
			});

			Do([this]() { Mark(); Highest = 0.0; });
			Tap(EKeys::SpaceBar);
			EveryFrame([this]() { Highest = FMath::Max(Highest, Moved().Z); }, 1, 1.2);
			Check(TEXT("Space"), [this](FString& Saw)
			{
				Saw = FString::Printf(TEXT("jumped %.0f cm, back on the ground: %s"), Highest, FMath::Abs(Moved().Z) < 5.0 ? TEXT("yes") : TEXT("no"));
				return Highest > 50.0 && FMath::Abs(Moved().Z) < 5.0;
			});

			Do([this]() { bVisorBefore = Player()->GetVisor()->IsVisorEnabled(); });
			Tap(EKeys::V);
			Do([this]() { bVisorBetween = Player()->GetVisor()->IsVisorEnabled(); });
			Tap(EKeys::V);
			Check(TEXT("V, then V again"), [this](FString& Saw)
			{
				auto Word = [](bool bOn) { return bOn ? TEXT("on") : TEXT("off"); };
				const bool bAfter = Player()->GetVisor()->IsVisorEnabled();
				Saw = FString::Printf(TEXT("the visor is %s, %s, %s"), Word(bVisorBefore), Word(bVisorBetween), Word(bAfter));
				return bVisorBetween != bVisorBefore && bAfter == bVisorBefore;
			});
		}

		void AddTools()
		{
			const FKey Numbers[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven };
			static_assert(UE_ARRAY_COUNT(Numbers) == UAABuildToolComponent::NumSlots);
			for (const FKey& Number : Numbers)
			{
				Tap(Number);
				Do([this]() { Slots += FString::Printf(TEXT("%d "), Tool()->GetSlot()); });
			}
			Tap(EKeys::Q);
			Check(TEXT("1 to 7, then Q"), [this](FString& Saw)
			{
				Saw = FString::Printf(TEXT("tool %sthen %d"), *Slots, Tool()->GetSlot());
				return Slots == TEXT("1 2 3 4 5 6 7 ") && Tool()->GetSlot() == 0;
			});

			// A stove on the snow west of everything, turned, and taken away again. It comes in a crate: nothing is
			// built for free, and there may be no store near.
			Go(-20.0, 1.5, StoveSpot);
			Do([this]()
			{
				PiecesBefore = Build()->GetPieces().Num();
				World->GetSubsystem<UAAEconomySubsystem>()->AddCrates(EAAPieceType::Stove, 1);
			});
			Tap(EKeys::Five);
			Do([this]()
			{
				TurnBefore = Tool()->GetRotation();
				WhyBlocked = Tool()->IsCandidateValid() ? FString() : FString::Printf(TEXT("; before the click it was blocked: '%s'"), *Tool()->GetBlockedReason());
			});
			Tap(EKeys::R);
			Tap(EKeys::LeftMouseButton);
			Check(TEXT("5, R and a click"), [this](FString& Saw)
			{
				if (Build()->GetPieces().Num() == 0)
				{
					Saw = TEXT("nothing stands");
					return false;
				}
				const FAAPiece& Last = Build()->GetPieces().Last();
				Saw = FString::Printf(TEXT("%d pieces, then %d; the last: %s, turned from %d to %d"), PiecesBefore, Build()->GetPieces().Num(), AABuild::TypeName(Last.Type), TurnBefore, Last.Rotation) + WhyBlocked;
				return WhyBlocked.IsEmpty() && Build()->GetPieces().Num() == PiecesBefore + 1 && Last.Type == EAAPieceType::Stove && Last.Rotation == ((TurnBefore + 1) & 3);
			});
			Go(-20.0, 1.5, StoveSpot + FVector(0.0, 0.0, 0.4));
			Tap(EKeys::Seven);
			Tap(EKeys::LeftMouseButton);
			Check(TEXT("7 and a click"), [this](FString& Saw)
			{
				Saw = FString::Printf(TEXT("%d pieces"), Build()->GetPieces().Num());
				return Build()->GetPieces().Num() == PiecesBefore;
			});
		}

		void AddWindows()
		{
			// With a stove in the hand, looking down the valley.
			Go(-20.0, 6.0, FVector(-60.0, 6.0, 1.0));
			Tap(EKeys::Five);
			Tap(EKeys::B);
			Check(TEXT("B"), [this](FString& Saw)
			{
				Saw = TEXT("window: ") + OpenWindow();
				return Windows().IsOpen(TEXT("Build"));
			});

			Do([this]() { Mark(); });
			Hold(EKeys::W, 0.5);
			Wait(0.4);
			Check(TEXT("W for 0.5 s with a window open"), [this](FString& Saw)
			{
				Saw = FString::Printf(TEXT("%.0f cm forward, window: %s"), Moved().X, *OpenWindow());
				return Moved().X > 60.0 && Windows().IsOpen(TEXT("Build"));
			});
			Do([this]() { Mark(); });
			Mouse(FIntPoint(10, -5), 20);
			Check(TEXT("Mouse 200 counts right, 100 up, there"), [this](FString& Saw)
			{
				const FVector2D Way = Windows().GetCursor() - MarkCursor;
				Saw = FString::Printf(TEXT("the cursor went %.0f of the screen's 1,080 units right, %.0f up; the view turned %.1f degrees"), Way.X, -Way.Y, Turned().Size());
				return Way.X > 5.0 && Way.Y < -2.5 && FMath::IsNearlyEqual(Way.X, -2.0 * Way.Y, 0.1 * Way.X) && Turned().Size() < 0.001;
			});

			auto CheckClosed = [this](const TCHAR* Name)
			{
				Check(Name, [this](FString& Saw)
				{
					Saw = FString::Printf(TEXT("window: %s; still in the hand: tool %d; %d pieces"), *OpenWindow(), Tool()->GetSlot(), Build()->GetPieces().Num());
					return !Windows().IsOpen() && Tool()->GetSlot() == 5 && Build()->GetPieces().Num() == PiecesBefore;
				});
			};
			Tap(EKeys::B);
			CheckClosed(TEXT("B again"));
			Tap(EKeys::B);
			Tap(EKeys::Escape);
			CheckClosed(TEXT("B, then Escape"));
			Tap(EKeys::B);
			Tap(EKeys::Q);
			CheckClosed(TEXT("B, then Q"));
			Tap(EKeys::B);
			Mouse(FIntPoint(-4000, 0), 5);  // to the left edge of the screen
			Tap(EKeys::LeftMouseButton);
			CheckClosed(TEXT("B, then a click beside"));
			Tap(EKeys::Q);

			if (KeysOfTheGame().Contains(EKeys::H))
			{
				Tap(EKeys::H);
				Do([this]() { WindowBetween = OpenWindow(); });
				Tap(EKeys::H);
				Check(TEXT("H, then H again"), [this](FString& Saw)
				{
					Saw = FString::Printf(TEXT("window: %s, then %s"), *WindowBetween, *OpenWindow());
					return WindowBetween == TEXT("Keys") && !Windows().IsOpen();
				});
			}
		}

		/** Pieces to try E on, north of where the game begins, where nothing else stands. */
		void AddUsing()
		{
			auto Place = [this](EAAPieceType Type, const FIntVector& Origin, uint8 Rotation)
			{
				FString Why;
				const int32 Id = Build()->PlacePiece(FAAPiece(Type, Origin, Rotation), &Why);
				if (Id == 0)
				{
					NotPlaced += FString::Printf(TEXT(" %s (%s)"), AABuild::TypeName(Type), *Why);
				}
				return Id;
			};
			Do([this, Place]()
			{
				Place(EAAPieceType::Foundation, FIntVector(-16, 14, 0), 0);
				DoorId = Place(EAAPieceType::DoorWall, FIntVector(-16, 14, 0), 3);     // its door: x -15 to -14
				WallVentId = Place(EAAPieceType::WallVent, FIntVector(-12, 14, 0), 0);  // its vent: y 16 to 17, at the foot
				RoofVentId = Place(EAAPieceType::RoofVent, FIntVector(-16, 14, 4), 0);  // its vent: x -15 to -13, y 15 to 16
				Place(EAAPieceType::Press, FIntVector(-10, 22, 0), 0);
				Place(EAAPieceType::Store, FIntVector(-6, 22, 0), 0);
				Place(EAAPieceType::Board, FIntVector(-2, 22, 0), 0);
			}, 2);
			Check(TEXT("Pieces to try E on"), [this](FString& Saw)
			{
				Saw = NotPlaced.IsEmpty() ? FString::Printf(TEXT("%d pieces stand"), Build()->GetPieces().Num()) : TEXT("no place for") + NotPlaced;
				return NotPlaced.IsEmpty();
			});

			auto TryOpening = [this](const TCHAR* Name, const int32* Id, double X, double Y, const FVector& LookAt)
			{
				auto IsPieceOpen = [this, Id]()
				{
					const FAAPiece* Piece = Build()->FindPiece(*Id);
					return Piece && Piece->bDoorOpen;
				};
				Go(X, Y, LookAt);
				Tap(EKeys::E);
				Do([this, IsPieceOpen]() { bOpenBetween = IsPieceOpen(); });
				Tap(EKeys::E);
				Check(Name, [this, IsPieceOpen](FString& Saw)
				{
					Saw = FString::Printf(TEXT("%s, then %s"), bOpenBetween ? TEXT("open") : TEXT("shut"), IsPieceOpen() ? TEXT("open") : TEXT("shut"));
					return bOpenBetween && !IsPieceOpen();
				});
			};
			TryOpening(TEXT("E, then E again, at a door"), &DoorId, -14.5, 11.0, FVector(-14.5, 14.0, 1.0));
			TryOpening(TEXT("E, then E again, at a wall's vent"), &WallVentId, -9.0, 16.5, FVector(-12.0, 16.5, 0.5));
			TryOpening(TEXT("E, then E again, below a roof's vent"), &RoofVentId, -14.0, 17.0, FVector(-14.0, 15.5, 4.1));

			auto TryWindow = [this](const TCHAR* Name, FName Window, double X, const FVector& LookAt)
			{
				Go(X, 19.5, LookAt);
				Tap(EKeys::E);
				Do([this]() { WindowBetween = OpenWindow(); });
				Tap(EKeys::E);
				Check(Name, [this, Window](FString& Saw)
				{
					Saw = FString::Printf(TEXT("window: %s, then %s"), *WindowBetween, *OpenWindow());
					return WindowBetween == Window.ToString() && !Windows().IsOpen();
				});
			};
			TryWindow(TEXT("E, then E again, at a press"), TEXT("Machine"), -9.0, FVector(-9.0, 23.0, 1.2));
			TryWindow(TEXT("E, then E again, at a store"), TEXT("Machine"), -5.0, FVector(-5.0, 23.0, 1.2));
			TryWindow(TEXT("E, then E again, at the board"), TEXT("Board"), -1.5, FVector(-1.5, 22.5, 1.4));
		}

		void AddFastTime()
		{
			// Seconds of the clock for each second that passes for the player.
			auto Watch = [this](double* OutRate)
			{
				Do([this]() { ClockFrom = Clock()->GetDay() * 24.0 + Clock()->GetHours(); }, 1, 0.7);
				Do([this, OutRate]() { *OutRate = (Clock()->GetDay() * 24.0 + Clock()->GetHours() - ClockFrom) * 3600.0 / FMath::Max(1.0e-6, LastSeconds); });
			};
			Watch(&ClockBefore);
			Tried.Add(EKeys::F);
			Do([this]() { Fingers.Press({ EKeys::F }); }, 1, 1.3);  // it may take a second to rise
			Watch(&ClockFast);
			Do([this]() { SpeedFast = Clock()->GetGameSpeed(); Fingers.Release({ EKeys::F }); }, TapFrames);
			Watch(&ClockAfter);
			Check(TEXT("F for 2 s"), [this](FString& Saw)
			{
				const double Speed = Clock()->GetGameSpeed();
				Saw = FString::Printf(TEXT("speed %.0f while held, then %.0f; the clock went %.0f, %.0f, %.0f s a second"), SpeedFast, Speed, ClockBefore, ClockFast, ClockAfter);
				return SpeedFast > 1.0 && Speed == 1.0 && ClockFast > ClockBefore * 2.0 && ClockAfter < ClockBefore * 1.5;
			});
		}

		void AddSaving()
		{
			// Saved with an open door. Then the door is shut and a stove more stands there, and F7 brings all back.
			Go(-14.5, 11.0, FVector(-14.5, 14.0, 1.0));
			Tap(EKeys::E);
			Do([this]()
			{
				IFileManager::Get().Delete(*UAASaveSubsystem::GetQuickSavePath());
				BaseSaved = Base();
				PiecesBefore = Build()->GetPieces().Num();
			});
			Tap(EKeys::F6);
			Check(TEXT("F6"), [this](FString& Saw)
			{
				const bool bWritten = IFileManager::Get().FileExists(*UAASaveSubsystem::GetQuickSavePath());
				Saw = FString::Printf(TEXT("%s; the game says '%s'"), bWritten ? TEXT("saved") : TEXT("no file"), *Player()->GetNotice());
				return bWritten && !Player()->GetNotice().IsEmpty();
			});
			Tap(EKeys::E);
			Go(-20.0, 1.5, StoveSpot);
			Tap(EKeys::Five);
			Tap(EKeys::LeftMouseButton);
			Do([this]() { BaseChanged = Base(); PiecesBetween = Build()->GetPieces().Num(); });
			Tap(EKeys::F7);
			Check(TEXT("A door shut, a stove more, then F7"), [this](FString& Saw)
			{
				Saw = FString::Printf(TEXT("%d pieces, then %d, then %d, %s; the game says '%s'"), PiecesBefore, PiecesBetween, Build()->GetPieces().Num(),
					Base() == BaseSaved ? TEXT("all as before") : TEXT("NOT as before"), *Player()->GetNotice());
				return PiecesBetween == PiecesBefore + 1 && BaseChanged != BaseSaved && Base() == BaseSaved && !Player()->GetNotice().IsEmpty();
			});
			Tap(EKeys::Q);
		}

		// ---- The end ----

		void Finish(const FString& Problem)
		{
			bDone = true;
			Fingers.Release(TArray<FKey>(Fingers.GetDown()));
			bool bOk = Problem.IsEmpty();
			const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
			TArray<TSharedPtr<FJsonValue>> Checks;
			for (const FResult& Result : Results)
			{
				bOk &= Result.bOk;
				const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
				Entry->SetStringField(TEXT("name"), Result.Name);
				Entry->SetBoolField(TEXT("ok"), Result.bOk);
				Entry->SetStringField(TEXT("saw"), Result.Saw);
				Checks.Add(MakeShared<FJsonValueObject>(Entry));
				if (!Result.bOk)
				{
					UE_LOG(LogAboveAmbient, Error, TEXT("AAInput: FAILED %s: %s"), *Result.Name, *Result.Saw);
				}
			}
			TArray<TSharedPtr<FJsonValue>> Missing;
			for (const TCHAR* Text : StillToCheck)
			{
				Missing.Add(MakeShared<FJsonValueString>(Text));
			}
			if (!NotTried.IsEmpty())
			{
				Missing.Add(MakeShared<FJsonValueString>(TEXT("keys of the game without a check:") + NotTried));
			}
			Root->SetBoolField(TEXT("ok"), bOk);
			Root->SetStringField(TEXT("problem"), Problem);
			Root->SetNumberField(TEXT("frame_rate_limit"), Limit);
			Root->SetNumberField(TEXT("frames_per_second"), FramesPerSecond);
			Root->SetArrayField(TEXT("checks"), Checks);
			Root->SetArrayField(TEXT("still_to_check"), Missing);
			FString Json;
			FJsonSerializer::Serialize(Root, TJsonWriterFactory<>::Create(&Json));
			FFileHelper::SaveStringToFile(Json, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			if (!Problem.IsEmpty())
			{
				UE_LOG(LogAboveAmbient, Error, TEXT("AAInput: FAILED %s"), *Problem);
			}
			UE_LOG(LogAboveAmbient, Display, TEXT("AAInput: %s, %d checks in %.0f s -> %s"), bOk ? TEXT("OK") : TEXT("not OK"), Results.Num(), FPlatformTime::Seconds() - Started, *OutPath);
		}

		struct FResult
		{
			FString Name;
			bool bOk = false;
			FString Saw;
		};

		TWeakObjectPtr<UWorld> World;
		const FString OutPath;
		bool bDone = false;
		double Started = 0.0;

		FAAFingers Fingers;
		TArray<FKey> Tried;
		TArray<FStep> Steps;
		int32 StepIndex = -1;
		int32 StepFrames = 0;
		double StepStarted = 0.0;
		/** How long the last step took. */
		int32 LastFrames = 0;
		double LastSeconds = 0.0;
		TArray<FResult> Results;

		// What one step remembers for a later one.
		FVector MarkPlace = FVector::ZeroVector;
		FRotator MarkView = FRotator::ZeroRotator;
		FVector2D MarkCursor = FVector2D::ZeroVector;
		double FramesPerSecond = 0.0;
		float Limit = 0.0f;
		double WalkedForward = 0.0;
		double WalkedLeft = 0.0;
		double Highest = 0.0;
		bool bVisorBefore = false;
		bool bVisorBetween = false;
		FString Slots;
		int32 PiecesBefore = 0;
		int32 PiecesBetween = 0;
		uint8 TurnBefore = 0;
		FString WhyBlocked;
		FString NotPlaced;
		int32 DoorId = 0;
		int32 WallVentId = 0;
		int32 RoofVentId = 0;
		bool bOpenBetween = false;
		FString WindowBetween;
		double ClockFrom = 0.0;
		double ClockBefore = 0.0;
		double ClockFast = 0.0;
		double ClockAfter = 0.0;
		double SpeedFast = 0.0;
		FString BaseSaved;
		FString BaseChanged;
		FString NotTried;

		/** Metres; the middle of a cell on the snow. */
		const FVector StoveSpot = FVector(-22.5, 1.5, 0.0);
	};

	TUniquePtr<FInputProbe> GInputProbe;
}

bool FAAInputProbe::IsRequested()
{
	return FCString::Stristr(FCommandLine::Get(), TEXT("AAInputProbeOut=")) != nullptr;
}

bool FAAInputProbe::Tick(UWorld* World)
{
	if (!IsRequested() || World == nullptr)
	{
		return true;
	}
	using namespace AAInputProbeParts;
	if (!GInputProbe.IsValid())
	{
		FString OutPath;
		FParse::Value(FCommandLine::Get(), TEXT("AAInputProbeOut="), OutPath);
		GInputProbe = MakeUnique<FInputProbe>(World, FPaths::ConvertRelativePathToFull(OutPath));
	}
	return GInputProbe->Tick();
}
