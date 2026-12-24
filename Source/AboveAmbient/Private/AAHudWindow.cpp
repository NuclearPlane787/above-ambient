#include "AAHudWindow.h"

#include "AAHudPainter.h"

namespace
{
	/** Units the cursor moves for 1 on the mouse axes. They give 0.07 a count of the mouse (Config/DefaultInput.ini),
		so this is 1.4 units a count. PLACEHOLDER: a full sweep of a common mouse crosses the screen. */
	constexpr double UnitsPerAxis = 20.0;
}

void FAAWindows::Open(const TSharedRef<FAAHudWindow>& Window)
{
	if (!Current.IsValid())
	{
		Cursor = FVector2D(ScreenWide * 0.5, 540.0);
	}
	Current = Window;
}

void FAAWindows::Close()
{
	Current.Reset();
}

bool FAAWindows::Key(const FKey& Key)
{
	// Held here: the window may close itself (or open another) while it handles the key.
	const TSharedPtr<FAAHudWindow> Window = Current;
	return Window.IsValid() && Window->Key(Key);
}

bool FAAWindows::Click()
{
	const TSharedPtr<FAAHudWindow> Window = Current;
	if (!Window.IsValid())
	{
		return false;
	}
	if (!Window->Click(Cursor) && Current == Window)
	{
		Close();
	}
	return true;
}

void FAAWindows::MoveCursor(const FVector2D& Counts)
{
	SetCursor(Cursor + FVector2D(Counts.X, -Counts.Y) * UnitsPerAxis);
}

void FAAWindows::SetCursor(const FVector2D& Units)
{
	Cursor.X = FMath::Clamp(Units.X, 0.0, ScreenWide);
	Cursor.Y = FMath::Clamp(Units.Y, 0.0, 1080.0);
}

void FAAWindows::Draw(FAAHudPainter& Painter)
{
	ScreenWide = Painter.Width();
	SetCursor(Cursor);
	if (Current.IsValid() && Current->WantsToClose())
	{
		Close();
	}
	const TSharedPtr<FAAHudWindow> Window = Current;
	if (!Window.IsValid())
	{
		return;
	}
	Window->Draw(Painter, Cursor);

	// The cursor: a light arrow with a dark edge. At the edge of the screen it is cut off, as any cursor.
	auto Arrow = [&Painter, this](double Grow, const FLinearColor& Color)
	{
		const FVector2D Tip = Cursor + FVector2D(-Grow * 0.8, -Grow * 2.0);
		const FVector2D Down = Cursor + FVector2D(-Grow * 0.8, 23.0 + Grow * 1.6);
		const FVector2D Notch = Cursor + FVector2D(5.0, 18.0 + Grow);
		const FVector2D Side = Cursor + FVector2D(16.0 + Grow * 1.8, 16.0 + Grow * 0.8);
		Painter.Triangle(Tip, Notch, Down, Color);
		Painter.Triangle(Tip, Side, Notch, Color);
	};
	Arrow(1.7, FLinearColor(0.02f, 0.02f, 0.02f, 1.0f));
	Arrow(0.0, FLinearColor::White);
}
