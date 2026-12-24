#include "AAHudWindow.h"

#include "AAHudPainter.h"

namespace
{
	/** Units the cursor moves per mouse count. PLACEHOLDER: a full sweep of a common mouse crosses the screen. */
	constexpr double UnitsPerCount = 1.4;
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
	SetCursor(Cursor + FVector2D(Counts.X, -Counts.Y) * UnitsPerCount);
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

	// The cursor: an arrow of three lines, dark under light.
	const FVector2D Tip = Cursor;
	const FVector2D Down = Cursor + FVector2D(0.0, 22.0);
	const FVector2D Side = Cursor + FVector2D(15.0, 15.0);
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const FLinearColor Color = Pass == 0 ? FLinearColor(0.0f, 0.0f, 0.0f, 0.9f) : FLinearColor::White;
		const double Thickness = Pass == 0 ? 6.0 : 2.5;
		Painter.Line(Tip, Down, Thickness, Color);
		Painter.Line(Tip, Side, Thickness, Color);
		Painter.Line(Down, Side, Thickness, Color);
	}
}
