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
}

FAAHudPainter::FAAHudPainter(UCanvas& InCanvas)
	: Canvas(InCanvas)
{
	Scale = FMath::Max(0.1, static_cast<double>(Canvas.ClipY) / 1080.0);
	UnitsWide = static_cast<double>(Canvas.ClipX) / Scale;
}

void FAAHudPainter::Box(double X, double Y, double W, double H, const FLinearColor& Color)
{
	if (W <= 0.0 || H <= 0.0)
	{
		return;
	}
	FCanvasTileItem Item(FVector2D(X, Y) * Scale, FVector2D(W, H) * Scale, Color);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas.DrawItem(Item);
}

void FAAHudPainter::Frame(double X, double Y, double W, double H, double Thickness, const FLinearColor& Color)
{
	Box(X, Y, W, Thickness, Color);
	Box(X, Y + H - Thickness, W, Thickness, Color);
	Box(X, Y + Thickness, Thickness, H - 2.0 * Thickness, Color);
	Box(X + W - Thickness, Y + Thickness, Thickness, H - 2.0 * Thickness, Color);
}

void FAAHudPainter::Line(const FVector2D& From, const FVector2D& To, double Thickness, const FLinearColor& Color)
{
	FCanvasLineItem Item(From * Scale, To * Scale);
	Item.SetColor(Color);
	Item.LineThickness = static_cast<float>(FMath::Max(1.0, Thickness * Scale));
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas.DrawItem(Item);
}

double FAAHudPainter::Text(double X, double Y, const FText& Text, double Size, const FLinearColor& Color, EAAAlign Align, bool bBold)
{
	if (Text.IsEmpty() || GameFont() == nullptr)
	{
		return 0.0;
	}
	const double Pixels = Size * Scale;
	const double WidthPixels = MeasurePixels(Text, Pixels, bBold).X;
	double Left = X * Scale;
	if (Align != EAAAlign::Left)
	{
		Left -= Align == EAAAlign::Center ? WidthPixels * 0.5 : WidthPixels;
	}
	// Whole pixels: text drawn between two pixels is blurred.
	FCanvasTextItem Item(FVector2D(FMath::RoundToDouble(Left), FMath::RoundToDouble(Y * Scale)), Text, FontOf(Pixels, bBold), Color);  // its blend mode stays: a glyph is alpha only
	Canvas.DrawItem(Item);
	return WidthPixels / Scale;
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

FVector2D FAAHudPainter::Measure(const FText& Text, double Size, bool bBold) const
{
	return MeasurePixels(Text, Size * Scale, bBold) / Scale;
}

bool FAAHudPainter::Project(const FVector& WorldCm, FVector2D& Out) const
{
	const FVector Screen = Canvas.Project(WorldCm, /*bClampToNearPlane*/ false);
	Out = FVector2D(Screen.X, Screen.Y) / Scale;
	return Screen.Z > 0.0;
}
