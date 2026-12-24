#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class AAAPlayerController;
class FAAHudPainter;

/**
 * A window over the game: the build menu, a machine's panel, the notice board. The game goes on behind
 * it and the player can still walk; the mouse moves the window's cursor instead of the view.
 * Places are in the painter's units (a screen 1,080 units high).
 */
class ABOVEAMBIENT_API FAAHudWindow
{
public:
	virtual ~FAAHudWindow() = default;

	/** Which window this is: "Build", "Machine", "Board". */
	virtual FName GetId() const = 0;
	/** Draws it. Called every frame while it is open. Remember here where things are, for Click. */
	virtual void Draw(FAAHudPainter& Painter, const FVector2D& Cursor) = 0;
	/** A key was pressed while it is open. True: it was meant for the window and goes no further. */
	virtual bool Key(const FKey& /*Key*/) { return false; }
	/** The left mouse button was pressed. True: used (a click beside the window closes it otherwise). */
	virtual bool Click(const FVector2D& /*At*/) { return false; }
	/** Asked before every frame: true closes the window (its machine is gone, say). */
	virtual bool WantsToClose() const { return false; }
};

/**
 * The windows of one player, at most one open at a time, and the game's own cursor. It is drawn by
 * the game and moved by the mouse's counts, so it works the same on the screen, offscreen and in a
 * test. Owned by the player controller; the HUD draws it.
 */
class ABOVEAMBIENT_API FAAWindows
{
public:
	/** Opens a window; one that is open closes. */
	void Open(const TSharedRef<FAAHudWindow>& Window);
	void Close();
	bool IsOpen() const { return Current.IsValid(); }
	bool IsOpen(FName Id) const { return Current.IsValid() && Current->GetId() == Id; }
	FAAHudWindow* Get() const { return Current.Get(); }

	/** Handed on by the controller. True if the open window took it. */
	bool Key(const FKey& Key);
	/** A click at the cursor. True while a window is open: it never reaches the build tool. */
	bool Click();
	/** Moves the cursor by mouse counts: right and up are positive, as Mouse2D gives them. */
	void MoveCursor(const FVector2D& Counts);
	void SetCursor(const FVector2D& Units);
	FVector2D GetCursor() const { return Cursor; }

	/** Draws the open window and the cursor. */
	void Draw(FAAHudPainter& Painter);

private:
	TSharedPtr<FAAHudWindow> Current;
	FVector2D Cursor = FVector2D(960.0, 540.0);
	double ScreenWide = 1920.0;
};
