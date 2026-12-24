#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

/** One thing the hands do, read from text by FAAHands::Parse. */
struct FAAHandsAction
{
	enum class EKind : uint8
	{
		/** Hold Keys for Seconds; a tap if Seconds is 0. */
		Keys,
		/** Press Keys and leave them down. */
		KeyDown,
		/** Let go of Keys, or of everything that is down if there are none. */
		KeyUp,
		/** Move the mouse by Counts, taking Seconds; as quickly as a hand does if Seconds is 0. */
		Mouse,
		/** Turn the mouse wheel by Notches, away from the player. */
		Wheel,
		/** Let Seconds pass. */
		Wait,
		/** Only take a picture. */
		Picture,
	};

	EKind Kind = EKind::Picture;
	TArray<FKey> Keys;
	/** Seconds of the game's time. */
	double Seconds = 0.0;
	/** To the right and towards the player, as a mouse counts. */
	FIntPoint Counts = FIntPoint::ZeroValue;
	int32 Notches = 0;
	/** The action as it was written, for the answer. */
	FString Text;
};

/**
 * Fingers on a keyboard and a hand on a mouse, for the hands below and for FAAInputProbe. What they do goes in
 * where the messages of Windows do (FSlateApplication's message handler), so all that comes after is the real
 * road: Slate's focus and mouse capture, the game viewport, the player controller, Enhanced Input. No window is
 * needed, and nothing ever reaches the desktop.
 */
class FAAFingers
{
public:
	/** Presses those keys and mouse buttons that aren't down yet, Shift and its like first. */
	void Press(const TArray<FKey>& Keys);
	/** Lets go of those that are down. */
	void Release(const TArray<FKey>& Keys);
	const TArray<FKey>& GetDown() const { return Down; }
	/** To be called every frame: a key that stays down is repeated after half a second, as Windows does. */
	void Hold(double DeltaSeconds);

	/** Counts of a mouse: to the right and towards the player. */
	static void MoveMouse(const FIntPoint& Counts);
	/** One notch, away from the player if Notches is above 0. */
	static void TurnWheel(int32 Notches);

private:
	void Send(const FKey& Key, bool bPressed, bool bRepeat) const;

	TArray<FKey> Down;
	FKey Repeating;
	double RepeatIn = 0.0;
};

/**
 * A pair of hands for somebody who can't sit at this PC (Tools/harness/hands.ps1): takes keys and
 * mouse movements from a file, does them in the running game, and answers with a picture after each.
 *
 *   -AAHands=<folder>             turns it on, with the folder of the session
 *   -AAHandsIdleMinutes=20        the game ends after so many minutes without an action
 *   -AAHandsTotalMinutes=180      the game ends after so many minutes in all
 *
 * All they do, they do with FAAFingers. Nothing here reaches past that: no value of the game is set, and the
 * answers say nothing that isn't in the picture.
 *
 * Between actions the whole world stands still, and while an action runs it goes on in fixed steps of
 * a thirtieth of a second, as fast as the PC can. The files of a session, all in its folder:
 *
 *   ready.txt     the answer to the start: the first picture
 *   do-1.txt      the first line of actions, written by the script; do-2.txt the next, and so on
 *   answer-1.txt  a line for each action as it is done, and at the end one that starts with #
 *   001.png       the pictures, numbered through
 *   stop.txt      written by the script: the game ends
 */
class FAAHands
{
public:
	/** Steps of the world per second of the game's time. */
	static constexpr int32 StepsPerSecond = 30;

	/** Starts the hands if -AAHands is on the command line. Ends them by itself when the engine does. */
	static void StartIfRequested();

	/**
	 * Reads a line of actions, separated with ; or line breaks. False, with the reason and all that there
	 * is, if one of them can't be read: then nothing of the line is to be done.
	 */
	static bool Parse(const FString& Line, TArray<FAAHandsAction>& OutActions, FString& OutError);

	/** The words and keys there are, as shown after a word that isn't one. */
	static FString GetHelp();

	/** Splits a movement of the mouse into whole counts for each step. They add up to exactly Counts. */
	static TArray<FIntPoint> SplitCounts(const FIntPoint& Counts, double Seconds);

	/** Counts of the mouse that turn the view by 90 degrees with the present settings. */
	static double GetCountsPerQuarterTurn();

	/** How far one count moves the cursor of an open window, in units of a screen 1,080 high. */
	static double GetCursorUnitsPerCount();
};
