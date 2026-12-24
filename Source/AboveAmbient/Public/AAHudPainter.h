#pragma once

#include "CoreMinimal.h"

class UCanvas;

enum class EAAAlign : uint8
{
	Left,
	Center,
	Right,
};

/**
 * Draws the HUD and the windows on the canvas, in one look. Everything is given in units of a screen
 * 1,080 units high, whatever the real resolution; the width follows from its shape. Boxes and text land
 * on whole pixels. Text uses the engine's own runtime font, so it is sharp at every size and has Korean.
 */
class ABOVEAMBIENT_API FAAHudPainter
{
public:
	explicit FAAHudPainter(UCanvas& InCanvas);
	/**
	 * A painter without a canvas, for tests: a screen of this many pixels. It draws nothing and writes
	 * down what it was asked to draw (GetMarks).
	 */
	FAAHudPainter(double PixelsWide, double PixelsHigh);

	double Width() const { return UnitsWide; }
	double Height() const { return 1080.0; }

	void Box(double X, double Y, double W, double H, const FLinearColor& Color);
	/** The outline of a box, drawn inside it. */
	void Frame(double X, double Y, double W, double H, double Thickness, const FLinearColor& Color);
	void Line(const FVector2D& From, const FVector2D& To, double Thickness, const FLinearColor& Color);
	/** A filled triangle. */
	void Triangle(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color);

	/** One line of text; Y is its top. X is its left, middle or right by Align. Returns its width. */
	double Text(double X, double Y, const FText& Text, double Size, const FLinearColor& Color, EAAAlign Align = EAAAlign::Left, bool bBold = false);
	/** The same, never wider than MaxWidth: set a little smaller if need be, and cut off with "..." if that is not enough. */
	double TextIn(double X, double Y, double MaxWidth, const FText& Text, double Size, const FLinearColor& Color, EAAAlign Align = EAAAlign::Left, bool bBold = false);
	/** Text broken into lines no wider than MaxWidth. Returns the height it took. */
	double Paragraph(double X, double Y, double MaxWidth, const FText& Text, double Size, const FLinearColor& Color, bool bBold = false);
	FVector2D Measure(const FText& Text, double Size, bool bBold = false) const;
	/** From the top of one line of text of this size to the next. */
	static double LineHeight(double Size) { return Size * 1.45; }

	/** A key as it looks on the keyboard, beside text of this size whose top is at Y. Returns its width. */
	double KeyCap(double X, double Y, const FText& Key, double Size);
	/** The width KeyCap will take. */
	double KeyCapWidth(const FText& Key, double Size) const;

	/** Where a place in the world (cm) is on the screen, in units. False if it is behind the camera. */
	bool Project(const FVector& WorldCm, FVector2D& Out) const;

	/** The canvas itself, for what the painter cannot do. There is none in a test. */
	UCanvas& GetCanvas() const { check(Canvas); return *Canvas; }
	/** Real pixels per unit. */
	double GetScale() const { return Scale; }

	// ---- For tests ----

	/** One thing the painter without a canvas was asked to draw. */
	struct FMark
	{
		FBox2D Area = FBox2D(ForceInit);  // in units
		FString Text;                     // empty for boxes, lines and triangles
		double TextSize = 0.0;
		FLinearColor TextColor = FLinearColor::Transparent;
	};
	const TArray<FMark>& GetMarks() const { return Marks; }
	/** Stands in for the camera of a painter without a canvas: a place in cm to units, false if behind. */
	void SetProjection(TFunction<bool(const FVector&, FVector2D&)> InProjection) { Projection = MoveTemp(InProjection); }

	// ---- The colours all windows share. Every colour given to the painter is a display colour: it is on the screen as it is written here ----
	static FLinearColor Panel() { return FLinearColor(0.035f, 0.040f, 0.050f, 0.86f); }   // behind windows
	static FLinearColor Shade() { return FLinearColor(0.0f, 0.0f, 0.0f, 0.45f); }          // behind text in the open
	static FLinearColor Ink() { return FLinearColor(0.93f, 0.93f, 0.90f, 1.0f); }
	static FLinearColor Dim() { return FLinearColor(0.62f, 0.64f, 0.66f, 1.0f); }
	static FLinearColor Accent() { return FLinearColor(0.95f, 0.66f, 0.27f, 1.0f); }       // chosen, active
	static FLinearColor Good() { return FLinearColor(0.45f, 0.80f, 0.50f, 1.0f); }
	static FLinearColor Cold() { return FLinearColor(0.45f, 0.72f, 0.98f, 1.0f); }
	static FLinearColor Hot() { return FLinearColor(0.98f, 0.42f, 0.30f, 1.0f); }
	/** A colour with another opacity. */
	static FLinearColor Fade(const FLinearColor& Color, double Alpha) { return FLinearColor(Color.R, Color.G, Color.B, static_cast<float>(Alpha)); }

private:
	void Remember(const FVector2D& Min, const FVector2D& Max, const FString& Text = FString(), double TextSize = 0.0, const FLinearColor& TextColor = FLinearColor::Transparent);

	UCanvas* Canvas = nullptr;
	double Scale = 1.0;
	double UnitsWide = 1920.0;

	TArray<FMark> Marks;
	TFunction<bool(const FVector&, FVector2D&)> Projection;
};
