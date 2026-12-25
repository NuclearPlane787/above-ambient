#pragma once

#include "CoreMinimal.h"
#include "AAFuel.h"
#include "AAGameViews.h"
#include "AAGoods.h"

class AAAPlayerController;
class FAAHudPainter;
class FAAHudWindow;
class UWorld;

/**
 * What the panels say and how they are drawn, from plain views (AAGameViews.h): nothing here asks the
 * game or the sim, except where a function says so. So the same code draws the running game, the
 * made-up states of -AAShowView (AAShowView.cpp) and those of the tests.
 *
 * Texts say what is, with its numbers, and never what to do about it.
 */
namespace AAPanels
{
	// ---- Words and numbers (AAPanels.cpp) ----

	/** "-14 °C", "1,150 °C". Whole degrees, never "-0". */
	FText Degrees(double Celsius);
	/** The same for a temperature that has not reached a limit: with a digit more where whole degrees would say it had. */
	FText DegreesShortOf(double Celsius, double Limit);
	/** "79 %". Rounded down, so that 79.9 % is not 80 %, but at least 1 % of anything that moves at all. */
	FText Percent(double Share);
	/** "19 kW", "0.8 kW"; bSigned: "+19 kW". */
	FText Kilowatts(double Kilowatts, bool bSigned = false);
	/** "09:42" */
	FText ClockText(double Hours);
	/**
	 * Hours of the game's clock in which the sim goes on by this many seconds. The recipes and the sim count in
	 * seconds of play, the player reads the clock: every time and every rate in a window goes through here or
	 * the next one, so that all of them are in the clock's time.
	 */
	double ClockHours(double SimSeconds);
	/** What is used up in a minute of the sim, by the hour of the clock. */
	double PerClockHour(double PerSimMinute);
	/** How long something takes on the clock: "12 min", "2 h 24 min", "3 h", "17 h", "2.5 days". */
	FText ClockSpan(double Hours);

	/** Which way a machine that works is held back by the air it feels. */
	enum class EHeldBack : uint8 { No, Cold, Heat };
	EHeldBack HeldBack(const FAAMachineView& View);

	/** What a machine feels: with a digit more where whole degrees would put it at a limit of its scale that it is only near to. */
	FText FeltText(const FAAMachineView& View);
	/** What a machine does, or why it is slow or stands still, in one line with its number: "Too cold: -14 °C. Stops at -20 °C." */
	FText WorkLine(const FAAMachineView& View);
	/** The colour that goes with it. */
	FLinearColor WorkColor(const FAAMachineView& View);
	/** What a kind of machine is for, in a few words. */
	FText Purpose(EAAPieceType Type);

	/**
	 * What one wants to know of a kind of machine before it stands: the heat it gives at work, how long a cold hearth takes
	 * to get hot, and between which temperatures it works. A few words each: "gives 8 kW of heat", "hot after 43 min",
	 * "full speed from -5 to 70 °C, stops at -20 and 90 °C". Every number is the data's. None for what is no machine.
	 */
	TArray<FText> KindLines(EAAPieceType Type, const TArray<FAARecipeView>& Recipes, const FAAFireView& Fire, const FAALimitsView& Limits, double OutdoorCelsius);

	/** What a kind of machine can burn, first choice first. None for a machine without a fire. */
	const TArray<FName>& FuelsOf(EAAPieceType Type);
	/** What a machine is set to make when it is placed (CONTRACT, decision 8), first choice first. Empty for a kiln: that waits to be told. */
	const TArray<FName>& OwnHabit(EAAPieceType Type);

	/**
	 * "Charcoal lasts 17 h, until 10:12.", "Timber for both fires lasts 2.5 days.", "Charcoal lasts 1.2 days, with what the kiln makes."
	 * And of goods: "Crushed ore for both bloomeries lasts 14 h, until 05:21, with what the crusher makes." Empty if the fire uses none.
	 */
	FText LastsText(const AAFuel::FForecast& Forecast, double NowHours);

	// ---- Windows (AAMachineWindow.cpp) ----

	/** Everything the window of a machine shows. */
	struct FMachineScene
	{
		FText Name;
		FAAMachineView View;
		TArray<FAARecipeView> Recipes;    // all it can make
		FAAGoods Store;                   // what lies in its store
		double StoreMetres = 0.0;
		AAFuel::FForecast Lasts;          // how long its fuel lasts for all the fires that use it
		AAFuel::FForecast OreLasts;       // a bloomery: how long its crushed ore lasts for all that take it
		double HotSeconds = -1.0;         // while its hearth heats up: until it is hot, at normal speed; else -1
		AAFuel::FHeld Held;               // where its hearth is held for what it makes
		double ClockHours = 0.0;
		int32 AskedRow = INDEX_NONE;      // a choice that would give the batch in hand back: its row says so, and waits for a second press
		bool bAskedByClick = false;
	};

	/** Everything the window of a store shows. */
	struct FStoreScene
	{
		FText Name;
		FAAGoods Goods;
		struct FUser { FText Name; FAAMachineView View; };
		TArray<FUser> Users;
		bool bSledge = false;             // the station's store: the morning sledge comes here
		TArray<FName> NoUse;              // of its goods, those that nothing in the game takes yet
	};

	/** A place in a window that does something when it is clicked. */
	struct FButton
	{
		FBox2D Area = FBox2D(ForceInit);
		int32 Action = 0;
	};
	/** Actions of a machine's window: a row of the list from 0 up, or the switch. */
	constexpr int32 SwitchAction = 100;

	/** The rows a player can choose from: a machine with habits has "by itself" first, then each recipe. */
	struct FChoice
	{
		FText Name;
		FText Detail;                     // goods in and out, or what it does by itself
		TArray<FName> Recipes;            // what choosing it hands to SetRecipes
		double BatchSeconds = 0.0;        // 0: the row is not one recipe
		int32 GoodsFor = -1;              // batches the store has goods for; -1: not one recipe, or no store
		bool bChosen = false;
	};
	TArray<FChoice> ChoicesOf(const FMachineScene& Scene);

	/** A batch that has got no farther than this may go back without a question: there is nothing to lose. */
	constexpr double HardlyBegun = 0.05;
	/** So long a choice waits for its second press: as long as one needs to read what it would do, and to make up one's mind. */
	constexpr double AskedSeconds = 8.0;
	/**
	 * Whether a choice gives the batch in hand back, unfinished: the sim does so if its recipe is not in the new list
	 * (FAAProcessSystem::SetRecipes). Two players lost a batch at 90 and at 98 % that way, with one key each: both had
	 * thought that it would be finished first.
	 */
	bool GivesBatchBack(const FMachineScene& Scene, const FChoice& Choice);
	/** What that row says then: "4 again stops the charcoal at 90 % and gives back 100 kg timber." */
	FText AskedText(const FMachineScene& Scene, int32 Row);

	/** Draw a window in the middle of the screen. They return the area it covers and add its buttons. */
	FBox2D DrawMachine(FAAHudPainter& Painter, const FMachineScene& Scene, const FVector2D& Cursor, TArray<FButton>& OutButtons);
	FBox2D DrawStore(FAAHudPainter& Painter, const FStoreScene& Scene);
	/** "E Close" at the right edge of a window. Returns how wide it is. */
	double DrawClose(FAAHudPainter& Painter, double Right, double Y, const TCHAR* Key = TEXT("E"));
	/** A plain picture of what a machine does, in a square of this size. */
	void DrawSign(FAAHudPainter& Painter, EAAPieceType Type, double X, double Y, double Size);

	/** A window that shows a made-up scene, for pictures and tests. Its buttons and keys change the scene. */
	TSharedRef<FAAHudWindow> MakeWindow(const FMachineScene& Scene);
	TSharedRef<FAAHudWindow> MakeWindow(const FStoreScene& Scene);

	/** Asks the game for a scene. False if the piece is gone or is no machine (no store). */
	bool GatherMachine(const UWorld& World, int32 PieceId, FMachineScene& Out, bool bWithForecast = true);
	/** What HotSeconds is for a scene of which the rest is known: -1 also when the fuel or the ore is gone before the hearth is hot. */
	double SecondsUntilHot(const UWorld& World, const FMachineScene& Scene);
	/** What Held is for a scene of which the rest is known. */
	AAFuel::FHeld HeldIn(const UWorld& World, const FMachineScene& Scene);
	bool GatherStore(const UWorld& World, int32 PieceId, FStoreScene& Out);
	/** Of these goods, those that nothing in the game takes yet: no recipe, no fire, no price of a piece, no order of the survey. */
	TArray<FName> NoUseOf(const UWorld& World, const FAAGoods& Goods);
	/** "Press", or "Press 2" for the second one that was placed. Asks the game. */
	FText MachineName(const UWorld& World, int32 PieceId);

	/**
	 * A machine's scene for a window that stays open: anew in every picture, but for how long the fuel lasts. That plays on
	 * every fire of the store for up to ten days, and the more of them were lit at different times, the more there is
	 * to play: 2 ms for two dozen. It is worked out four times a second, and at once when a piece, what the machine
	 * does or what it was told has changed. In between the hour at which the fuel is gone stands still.
	 */
	class FMachineWatch
	{
	public:
		static constexpr double SecondsBetween = 0.25;
		/** As GatherMachine. NowSeconds is real time. */
		bool Look(const UWorld& World, int32 PieceId, double NowSeconds, FMachineScene& Out);
		int32 GetTimesForetold() const { return TimesForetold; }

	private:
		FMachineScene Then;               // when it was worked out last
		double ThenSeconds = 0.0;
		double ThenSim = 0.0;
		uint32 ThenRevision = 0;
		int32 TimesForetold = 0;
	};
	/** Every recipe of a kind of machine, what its fire is like and what it bears. They ask the bridge once and remember. */
	const TArray<FAARecipeView>& RecipesOf(const UWorld& World, EAAPieceType Type);
	const FAAFireView& FireOf(const UWorld& World, EAAPieceType Type);
	const FAALimitsView& LimitsOf(const UWorld& World, EAAPieceType Type);

	// ---- The room (AARoomPanel.cpp) ----

	/** A room that is no more than this many degrees warmer than what lies beside it loses nothing worth a word. */
	constexpr double WarmerByDegrees = 5.0;

	/** What a whole bar of the room's panel stands for, kW, so that the largest flow has room: one of a few round numbers far apart. */
	double FullBarFor(const FAARoomView& View);
	/** The same for a largest flow of so many kW. */
	double FullBarFor(double Kilowatts);

	/**
	 * The scale of the bars while one looks at a room: the largest that was needed in the last SecondsKept. So it grows at once,
	 * and comes down only when a smaller one has been enough for that long without a break, to the one that was. With a scale
	 * of its own for every moment, 14 kW were once drawn as long as 26 kW a little later; with one that only grew, a door
	 * that had stood open for a moment made a stub of 42 kW for the rest of the night.
	 */
	class FBarScale
	{
	public:
		static constexpr double SecondsKept = 8.0;
		/** The largest flow at this moment, kW. NowSeconds is real time, so that fast time doesn't hurry it. Returns what a whole bar stands for. */
		double Look(double Kilowatts, double NowSeconds);
		/** Another room: nothing that was needed before counts. */
		void Reset() { Needed.Reset(); }
		double Get() const { return Needed.Num() > 0 ? Needed[0].Full : 0.0; }

	private:
		struct FNeed { double Full; double Seconds; };
		TArray<FNeed> Needed;             // and when last. Each is smaller than the one before it, which was needed earlier
	};
	/** The panel in the top right corner. FullBar: what a whole bar stands for, kW; by itself as much as this view needs. Returns the area it covers. */
	FBox2D DrawRoom(FAAHudPainter& Painter, const FAARoomView& View, double GapMetres, double FullBar = 0.0);
	/** A line between two places in the world (grid metres), light with a dark edge, over whatever stands before it. */
	void DrawWorldLine(FAAHudPainter& Painter, const FVector& From, const FVector& To, double Thickness, const FLinearColor& Color);
	/**
	 * The gap of a place under a roof that is not closed in: its outline, and a dotted way there. Seen through walls. bWithWord:
	 * the card's word for it stands on the outline, so that nobody takes that for the piece in the hand.
	 */
	void DrawWayOut(FAAHudPainter& Painter, const FAARoomView& View, const FVector& EyeCm, const FRotator& Looking, bool bWithWord = true);

	/**
	 * The room round the player, asked for four times a second and at once when a piece has changed: looking
	 * for the way out takes the bridge longer than the rest. For a place outside of any room it also picks the one that
	 * stands open of which the card speaks.
	 */
	class FRoomWatch
	{
	public:
		static constexpr double SecondsBetween = 0.25;
		/** Null while the bridge has nothing to say. */
		const FAARoomView* Look(const UWorld& World, const FVector& WorldCm, double NowSeconds);
		/** Shows this from now on, whatever the bridge says: for pictures. */
		void Pretend(const FAARoomView& View) { Seen = View; bPretend = true; bKnown = true; }
		int32 GetTimesAsked() const { return TimesAsked; }
		/** What a whole bar stands for, kW. It goes on where it was when one goes out for a moment and comes in again. */
		double GetFullBar() const { return Bars.Get(); }
		/**
		 * Of the rooms with an open door the one that loses the most, and how many others there are; none that is hardly warmer than
		 * the outdoors. Whoever leaves a door open on purpose has this before him all night, so it keeps still: the one
		 * named stays until another loses a quarter more, and a warm one counts as warm until it is a degree below that.
		 */
		void PickOpenRoom(TConstArrayView<FAAOpenRoomView> Open, double OutdoorCelsius, FAARoomView& Out);

	private:
		TArray<int32> WarmRooms;          // that stood open when it was last asked, by the sim's numbers
		int32 NamedRoom = -1;             // the one the card spoke of
		FAARoomView Seen;
		FBarScale Bars;
		int32 BarRoom = -1;               // the room that is for: the one that one is in, or was in last
		bool bKnown = false;
		bool bPretend = false;
		double LastSeconds = 0.0;
		uint32 LastRevision = 0;
		int32 TimesAsked = 0;
	};
	/** The watch that belongs to this player. */
	FRoomWatch& RoomWatchOf(const AAAPlayerController& Player);

	// ---- Where things stand (AAPanels.cpp) ----

	/** A machine's window and a store's: in the middle of the screen, so many units wide. */
	constexpr double WindowWidth = 980.0;
	/** From the edge of the screen to a panel in one of its corners. */
	constexpr double CornerMargin = 20.0;
	/** How wide a panel in a corner is: as wide as it wants to be, on a screen of 16:10 only as wide as the place beside a window. */
	double CornerWidth(double ScreenWidth, double Wanted);
	/** False on a screen narrower than 16:10: there is no such place, and the panels in the corners are away while a window is open. */
	bool HasPlaceBesideWindow(double ScreenWidth);
	/** No window reaches higher than this: above it is the line in the top middle. */
	constexpr double WindowTop = 74.0;

	// ---- The rest of the HUD (AAHUD.cpp) ----

	/** What stands in the top middle: how fast time runs, and a message or the first keys to know. */
	struct FTopScene
	{
		bool bFast = false;
		double Asked = 1.0;     // times normal speed
		double Real = 1.0;      // what the PC manages
		FText Message;
		bool bKeys = false;     // shown only when there is no message
		bool bWindow = false;   // a window is open, and it may begin right below: the message stands beside the speed
		bool bCorners = true;   // the panels in the corners are there
	};
	/** Returns the area it covers; not valid if there is nothing to say. */
	FBox2D DrawTop(FAAHudPainter& Painter, const FTopScene& Scene);

	/** Keys and what they do. A line without keys is a heading. */
	struct FKeyLine
	{
		TArray<FText> Keys;
		FText Does;
	};
	/** Every key of the game, for the list that H shows. */
	const TArray<FKeyLine>& AllKeys();
	/** Draws that list in the middle of the screen. Returns the area it covers. */
	FBox2D DrawKeyList(FAAHudPainter& Painter);
	/** The window with it. */
	TSharedRef<FAAHudWindow> MakeKeyList();
}
