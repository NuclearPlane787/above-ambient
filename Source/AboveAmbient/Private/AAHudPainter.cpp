#include "AAHudPainter.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"

namespace
{
	/** The engine's own Roboto. The canvas draws text only with a font asset, not with Slate's built-in style. */
	const UFont* GameFont()
	{
		static TWeakObjectPtr<UFont> Font;
		if (!Font.IsValid())
		{
			Font = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
			if (!Font.IsValid() && GEngine)
			{
				Font = GEngine->GetMediumFont();
			}
		}
		return Font.Get();
	}

	FSlateFontInfo FontOf(double Pixels, bool bBold)
	{
		// Slate counts sizes in points at 96 dpi: 0.75 points are one pixel.
		return FSlateFontInfo(GameFont(), static_cast<float>(FMath::Max(4.0, Pixels * 0.75)), bBold ? TEXT("Bold") : TEXT("Regular"));
	}

	/** Width and height of a line in real pixels. Without Slate (a headless test) a rough guess. */
	FVector2D MeasurePixels(const FText& Text, double Pixels, bool bBold)
	{
		if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
		{
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			return FVector2D(Measure->Measure(Text, FontOf(Pixels, bBold)));
		}
		return FVector2D(Text.ToString().Len() * Pixels * 0.52, Pixels * 1.2);
	}

	/** Text on a key is a little smaller than the text beside it, but never below 15. */
	double KeyTextSize(double Size) { return FMath::Max(15.0, Size * 0.86); }

	/**
	 * The canvas takes a colour as linear light and makes a display colour of it (0.45 comes out as 0.70).
	 * The painter is given display colours, so it turns them round first.
	 */
	FLinearColor ToCanvasColor(const FLinearColor& Display)
	{
		auto Linear = [](float C) { return C <= 0.04045f ? C / 12.92f : FMath::Pow((C + 0.055f) / 1.055f, 2.4f); };
		return FLinearColor(Linear(Display.R), Linear(Display.G), Linear(Display.B), Display.A);
	}
}

FAAHudPainter::FAAHudPainter(UCanvas& InCanvas)
	: Canvas(&InCanvas)
{
	Scale = FMath::Max(0.1, static_cast<double>(Canvas->ClipY) / 1080.0);
	UnitsWide = static_cast<double>(Canvas->ClipX) / Scale;
}

FAAHudPainter::FAAHudPainter(double PixelsWide, double PixelsHigh)
{
	Scale = FMath::Max(0.1, PixelsHigh / 1080.0);
	UnitsWide = PixelsWide / Scale;
}

void FAAHudPainter::Remember(const FVector2D& Min, const FVector2D& Max, const FString& InText, double TextSize, const FLinearColor& TextColor)
{
	FMark& Mark = Marks.AddDefaulted_GetRef();
	Mark.Area = FBox2D(Min, Max);
	Mark.Text = InText;
	Mark.TextSize = TextSize;
	Mark.TextColor = TextColor;
}

void FAAHudPainter::Box(double X, double Y, double W, double H, const FLinearColor& Color)
{
	if (W <= 0.0 || H <= 0.0)
	{
		return;
	}
	if (Canvas == nullptr)
	{
		Remember(FVector2D(X, Y), FVector2D(X + W, Y + H));
		return;
	}
	// Whole pixels, so that edges are sharp and boxes that touch neither overlap nor leave a gap. At least one pixel.
	const FVector2D From(FMath::RoundToDouble(X * Scale), FMath::RoundToDouble(Y * Scale));
	const FVector2D To(FMath::Max(From.X + 1.0, FMath::RoundToDouble((X + W) * Scale)), FMath::Max(From.Y + 1.0, FMath::RoundToDouble((Y + H) * Scale)));
	FCanvasTileItem Item(From, To - From, ToCanvasColor(Color));
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void FAAHudPainter::Frame(double X, double Y, double W, double H, double Thickness, const FLinearColor& Color)
{
	// As thick on every side: whole pixels, whatever the sides land on.
	const double T = FMath::Max(1.0, FMath::RoundToDouble(Thickness * Scale)) / Scale;
	Box(X, Y, W, T, Color);
	Box(X, Y + H - T, W, T, Color);
	Box(X, Y + T, T, H - 2.0 * T, Color);
	Box(X + W - T, Y + T, T, H - 2.0 * T, Color);
}

void FAAHudPainter::Line(const FVector2D& From, const FVector2D& To, double Thickness, const FLinearColor& Color)
{
	if (Canvas == nullptr)
	{
		Remember(FVector2D::Min(From, To), FVector2D::Max(From, To));
		return;
	}
	// A strip of two triangles: the canvas's own lines ignore opacity and have hard steps.
	FVector2D Along = To - From;
	if (!Along.Normalize())
	{
		return;
	}
	const FVector2D Side(-Along.Y, Along.X);
	auto Strip = [&](double HalfPixels, const FLinearColor& With)
	{
		const FVector2D Out = Side * HalfPixels / Scale;
		Triangle(From + Out, To + Out, To - Out, With);
		Triangle(From + Out, To - Out, From - Out, With);
	};
	const double Half = FMath::Max(1.0, Thickness * Scale) * 0.5;
	Strip(Half + 0.6, Fade(Color, Color.A * 0.35));  // a faint seam softens the edge
	Strip(FMath::Max(0.5, Half - 0.1), Color);
}

void FAAHudPainter::Triangle(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Color)
{
	if (Canvas == nullptr)
	{
		Remember(FVector2D::Min(A, FVector2D::Min(B, C)), FVector2D::Max(A, FVector2D::Max(B, C)));
		return;
	}
	FCanvasTriangleItem Item(A * Scale, B * Scale, C * Scale, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Item.SetColor(ToCanvasColor(Color));
	Canvas->DrawItem(Item);
}

double FAAHudPainter::Text(double X, double Y, const FText& InText, double Size, const FLinearColor& Color, EAAAlign Align, bool bBold)
{
	if (InText.IsEmpty() || GameFont() == nullptr)
	{
		return 0.0;
	}
	const double Pixels = Size * Scale;
	const FVector2D Extent = MeasurePixels(InText, Pixels, bBold);
	double Left = X * Scale;
	if (Align != EAAAlign::Left)
	{
		Left -= Align == EAAAlign::Center ? Extent.X * 0.5 : Extent.X;
	}
	// Whole pixels: text drawn between two pixels is blurred.
	const FVector2D At(FMath::RoundToDouble(Left), FMath::RoundToDouble(Y * Scale));
	if (Canvas == nullptr)
	{
		Remember(At / Scale, (At + Extent) / Scale, InText.ToString(), Size, Color);
		return Extent.X / Scale;
	}
	FCanvasTextItem Item(At, InText, FontOf(Pixels, bBold), ToCanvasColor(Color));  // its blend mode stays: a glyph is alpha only
	Canvas->DrawItem(Item);
	return Extent.X / Scale;
}

double FAAHudPainter::TextIn(double X, double Y, double MaxWidth, const FText& InText, double Size, const FLinearColor& Color, EAAAlign Align, bool bBold)
{
	const double Wide = Measure(InText, Size, bBold).X;
	if (Wide <= MaxWidth || Wide <= 0.0)
	{
		return Text(X, Y, InText, Size, Color, Align, bBold);
	}
	// Smaller, but never below what can be read; it stays on the same line of writing.
	const double Smaller = FMath::Max3(15.0, Size * 0.8, FMath::FloorToDouble(Size * MaxWidth / Wide));
	const double Top = Y + (Size - Smaller) * 0.9;
	if (Smaller < Size && Measure(InText, Smaller, bBold).X <= MaxWidth)
	{
		return Text(X, Top, InText, Smaller, Color, Align, bBold);
	}
	const FString Whole = InText.ToString();
	int32 Fits = 0;
	int32 TooLong = Whole.Len();
	while (TooLong - Fits > 1)
	{
		const int32 Middle = (Fits + TooLong) / 2;
		const bool bOk = Measure(FText::FromString(Whole.Left(Middle).TrimEnd() + TEXT("...")), Smaller, bBold).X <= MaxWidth;
		(bOk ? Fits : TooLong) = Middle;
	}
	return Fits > 0 ? Text(X, Top, FText::FromString(Whole.Left(Fits).TrimEnd() + TEXT("...")), Smaller, Color, Align, bBold) : 0.0;
}

double FAAHudPainter::Paragraph(double X, double Y, double MaxWidth, const FText& InText, double Size, const FLinearColor& Color, bool bBold)
{
	TArray<FString> Words;
	double Top = Y;
	TArray<FString> Lines;
	InText.ToString().ParseIntoArrayLines(Lines, /*bCullEmpty*/ false);
	for (const FString& Source : Lines)
	{
		Source.ParseIntoArray(Words, TEXT(" "));
		FString Current;
		for (const FString& Word : Words)
		{
			const FString Longer = Current.IsEmpty() ? Word : Current + TEXT(" ") + Word;
			if (!Current.IsEmpty() && Measure(FText::FromString(Longer), Size, bBold).X > MaxWidth)
			{
				Text(X, Top, FText::FromString(Current), Size, Color, EAAAlign::Left, bBold);
				Top += LineHeight(Size);
				Current = Word;
			}
			else
			{
				Current = Longer;
			}
		}
		Text(X, Top, FText::FromString(Current), Size, Color, EAAAlign::Left, bBold);
		Top += LineHeight(Size);
	}
	return Top - Y;
}

FVector2D FAAHudPainter::Measure(const FText& InText, double Size, bool bBold) const
{
	return MeasurePixels(InText, Size * Scale, bBold) / Scale;
}

double FAAHudPainter::KeyCapWidth(const FText& Key, double Size) const
{
	return FMath::Max(Size * 1.45, Measure(Key, KeyTextSize(Size), true).X + Size * 0.8);
}

double FAAHudPainter::KeyCap(double X, double Y, const FText& Key, double Size)
{
	const double W = KeyCapWidth(Key, Size);
	const double H = Size * 1.45;
	const double Top = Y - Size * 0.13;
	Box(X, Top, W, H, FLinearColor(0.80f, 0.81f, 0.80f, 1.0f));
	Box(X, Top + H - Size * 0.16, W, Size * 0.16, FLinearColor(0.50f, 0.51f, 0.52f, 1.0f));  // the key's front edge
	Text(X + W * 0.5, Top + Size * 0.66 - KeyTextSize(Size) * 0.6, Key, KeyTextSize(Size), FLinearColor(0.06f, 0.07f, 0.08f, 1.0f), EAAAlign::Center, true);
	return W;
}

bool FAAHudPainter::Project(const FVector& WorldCm, FVector2D& Out) const
{
	if (Canvas == nullptr)
	{
		return Projection && Projection(WorldCm, Out);
	}
	const FVector Screen = Canvas->Project(WorldCm, /*bClampToNearPlane*/ false);
	Out = FVector2D(Screen.X, Screen.Y) / Scale;
	return Screen.Z > 0.0;
}
