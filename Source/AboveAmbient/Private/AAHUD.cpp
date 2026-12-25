#include "AAHUD.h"

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAFastTime.h"
#include "AAGameSettings.h"
#include "AAGameWindows.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AAMachineModels.h"
#include "AANightSubsystem.h"
#include "AAPanels.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "AAThermalVisorComponent.h"
#include "AATimeOfDaySubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace AAHudParts
{
	/** Real seconds the line of keys stays after the start. */
	constexpr double KeysStaySeconds = 25.0;

	FText KeyText(const TCHAR* Key) { return FText::FromString(Key); }

	/** The list of all keys, in the middle of the screen. The controller closes it: H, E, Q or Escape. */
	class FKeyListWindow final : public FAAHudWindow
	{
	public:
		virtual FName GetId() const override { return TEXT("Keys"); }
		virtual void Draw(FAAHudPainter& Painter, const FVector2D& /*Cursor*/) override { Area = AAPanels::DrawKeyList(Painter); }
		virtual bool Click(const FVector2D& At) override { return Area.bIsValid && Area.IsInside(At); }

	private:
		FBox2D Area = FBox2D(ForceInit);
	};

	/** Above this stands nothing that belongs to the thing in the hand. */
	constexpr double HandTop = 864.0;

	/**
	 * How to build the models, if whoever runs the game from its source has not done it: bottom right, where nothing
	 * else is, and on a narrow screen, where the line of the tools reaches that far, above that line.
	 */
	void DrawMissingModels(FAAHudPainter& Painter)
	{
		const FText Missing = FAAMachineModels::Get().GetMissingText();
		if (Missing.IsEmpty())
		{
			return;
		}
		constexpr double Wide = 380.0;
		constexpr double Tall = 82.0;
		const double X = Painter.Width() - 20.0 - Wide;
		const double Y = (AAPanels::HasPlaceBesideWindow(Painter.Width()) ? Painter.Height() - 20.0 : HandTop - 8.0) - Tall;
		Painter.Box(X, Y, Wide, Tall, FAAHudPainter::Fade(FAAHudPainter::Panel(), 0.72));
		Painter.Paragraph(X + 12.0, Y + 8.0, Wide - 24.0, Missing, 15.0, FAAHudPainter::Ink());
	}
}

const TArray<AAPanels::FKeyLine>& AAPanels::AllKeys()
{
	using AAHudParts::KeyText;
	static const TArray<FKeyLine> Lines = {
		{ {}, NSLOCTEXT("AboveAmbient", "Keys_OnFoot", "On foot") },
		{ { KeyText(TEXT("W")), KeyText(TEXT("A")), KeyText(TEXT("S")), KeyText(TEXT("D")) }, NSLOCTEXT("AboveAmbient", "Keys_Walk", "Walk") },
		{ { NSLOCTEXT("AboveAmbient", "Key_Mouse", "Mouse") }, NSLOCTEXT("AboveAmbient", "Keys_Look", "Look round; in a window, move its cursor") },
		{ { NSLOCTEXT("AboveAmbient", "Key_Shift", "Shift") }, NSLOCTEXT("AboveAmbient", "Keys_Run", "Held: run") },
		{ { NSLOCTEXT("AboveAmbient", "Key_Space", "Space") }, NSLOCTEXT("AboveAmbient", "Keys_Jump", "Jump") },
		{ { KeyText(TEXT("E")) }, NSLOCTEXT("AboveAmbient", "Keys_Use", "Use a machine, a store, the notice board, a door, a vent") },
		{ { KeyText(TEXT("V")) }, NSLOCTEXT("AboveAmbient", "Keys_Visor", "See heat instead of light, and back") },
		{ { KeyText(TEXT("F")) }, NSLOCTEXT("AboveAmbient", "Keys_Fast", "Held: time runs up to 8 times as fast") },
		{ {}, NSLOCTEXT("AboveAmbient", "Keys_Building", "Building") },
		{ { KeyText(TEXT("B")) }, NSLOCTEXT("AboveAmbient", "Keys_Menu", "All pieces and machines, with their prices") },
		{ { KeyText(TEXT("1")), KeyText(TEXT("0")) }, NSLOCTEXT("AboveAmbient", "Keys_Slots", "Take the piece with that number; 7 removes") },
		{ { KeyText(TEXT("Z")), KeyText(TEXT("X")), KeyText(TEXT("C")), KeyText(TEXT("T")), KeyText(TEXT("G")) }, NSLOCTEXT("AboveAmbient", "Keys_Letters", "Take a kiln, crusher, press, assembler or store") },
		{ { NSLOCTEXT("AboveAmbient", "Key_LeftMouse", "Left mouse") }, NSLOCTEXT("AboveAmbient", "Keys_Place", "Place the piece, or remove the one under the crosshair") },
		{ { NSLOCTEXT("AboveAmbient", "Key_LeftMouse", "Left mouse") }, NSLOCTEXT("AboveAmbient", "Keys_Row", "Held: a row of foundations, walls or roofs") },
		{ { KeyText(TEXT("R")) }, NSLOCTEXT("AboveAmbient", "Keys_Turn", "Turn the piece; a machine works facing any way") },
		{ { KeyText(TEXT("Q")) }, NSLOCTEXT("AboveAmbient", "Keys_Away", "Put the piece away") },
		{ {}, NSLOCTEXT("AboveAmbient", "Keys_Game", "The game") },
		{ { KeyText(TEXT("F6")) }, NSLOCTEXT("AboveAmbient", "Keys_Save", "Save") },
		{ { KeyText(TEXT("F7")) }, NSLOCTEXT("AboveAmbient", "Keys_Load", "Load what F6 saved") },
		{ { NSLOCTEXT("AboveAmbient", "Key_Escape", "Esc") }, NSLOCTEXT("AboveAmbient", "Keys_Close", "Close a window") },
		{ { KeyText(TEXT("H")) }, NSLOCTEXT("AboveAmbient", "Keys_List", "This list") },
		{ { KeyText(TEXT("F3")) }, NSLOCTEXT("AboveAmbient", "Keys_Developer", "Frame and sim times, for developers") },
	};
	return Lines;
}

FBox2D AAPanels::DrawKeyList(FAAHudPainter& Painter)
{
	const TArray<FKeyLine>& Lines = AllKeys();
	// Between the messages at the top and where the line of the hand is as soon as the list is closed.
	constexpr double RowHeight = 29.0;
	constexpr double HeadingHeight = 37.0;
	double H = 84.0;
	for (const FKeyLine& Line : Lines)
	{
		H += Line.Keys.Num() == 0 ? HeadingHeight : RowHeight;
	}
	constexpr double W = 760.0;
	constexpr double KeyColumn = 176.0;
	const double X = (Painter.Width() - W) * 0.5;
	const double Left = X + 28.0;
	const double Right = X + W - 28.0;
	double Y = FMath::Min((Painter.Height() - H) * 0.5, AAHudParts::HandTop - H);
	const FBox2D Area(FVector2D(X, Y), FVector2D(X + W, Y + H));
	Painter.Box(X, Y, W, H, FAAHudPainter::Panel());
	Painter.Frame(X, Y, W, H, 1.0, FAAHudPainter::Fade(FAAHudPainter::Ink(), 0.22));
	Painter.Text(Left, Y + 16.0, NSLOCTEXT("AboveAmbient", "Keys_Title", "Keys"), 30.0, FAAHudPainter::Ink(), EAAAlign::Left, true);
	DrawClose(Painter, Right, Y + 25.0, TEXT("H"));
	Y += 62.0;
	for (const FKeyLine& Line : Lines)
	{
		if (Line.Keys.Num() == 0)
		{
			Painter.Box(Left, Y + 8.0, Right - Left, 1.0, FAAHudPainter::Fade(FAAHudPainter::Ink(), 0.16));
			Painter.Text(Left, Y + 15.0, Line.Does, 18.0, FAAHudPainter::Dim(), EAAAlign::Left, true);
			Y += HeadingHeight;
			continue;
		}
		double At = Left;
		for (int32 Index = 0; Index < Line.Keys.Num(); ++Index)
		{
			// Two keys are the ends of a row on the keyboard: "1 to 0".
			if (Index == 1 && Line.Keys.Num() == 2)
			{
				At += Painter.Text(At + 2.0, Y + 4.0, NSLOCTEXT("AboveAmbient", "Keys_To", "to"), 16.0, FAAHudPainter::Dim()) + 10.0;
			}
			At += Painter.KeyCap(At, Y + 4.0, Line.Keys[Index], 16.0) + 6.0;
		}
		Painter.TextIn(Left + KeyColumn, Y + 2.0, Right - Left - KeyColumn, Line.Does, 18.0, FAAHudPainter::Ink());
		Y += RowHeight;
	}
	return Area;
}

FBox2D AAPanels::DrawTop(FAAHudPainter& Painter, const FTopScene& Scene)
{
	double Middle = Painter.Width() * 0.5;
	// What the panels in the corners leave, or as much as it can have.
	const double Room = FMath::Min(1000.0, Painter.Width() - 2.0 * (CornerMargin + (Scene.bCorners ? CornerWidth(Painter.Width(), 404.0) + 16.0 : 0.0)));
	constexpr double Padding = 18.0;
	double Y = 20.0;
	FBox2D Area(ForceInit);
	auto Plate = [&](double W, double H)
	{
		Painter.Box(Middle - W * 0.5, Y, W, H, FAAHudPainter::Fade(FAAHudPainter::Panel(), 0.72));
		Area += FBox2D(FVector2D(Middle - W * 0.5, Y), FVector2D(Middle + W * 0.5, Y + H));
	};

	double MessageRoom = Room;

	// How fast time runs: what the PC really manages, and what was asked for if that is more.
	if (Scene.bFast)
	{
		const bool bKeepsUp = Scene.Real >= Scene.Asked * 0.97;
		FNumberFormattingOptions OneDigit;
		OneDigit.MinimumFractionalDigits = OneDigit.MaximumFractionalDigits = 1;
		const FText Asked = FText::AsNumber(FMath::RoundToInt32(Scene.Asked));
		const FText Number = FText::Format(NSLOCTEXT("AboveAmbient", "Fast_Times", "{0}x"), bKeepsUp ? Asked : FText::AsNumber(Scene.Real, &OneDigit));
		const FText Of = bKeepsUp ? FText::GetEmpty() : FText::Format(NSLOCTEXT("AboveAmbient", "Fast_Of", "of {0}x: this PC's limit"), Asked);
		constexpr double Arrows = 48.0;
		const double NumberWide = Painter.Measure(Number, 30.0, true).X;
		const double W = Padding + Arrows + NumberWide + (Of.IsEmpty() ? 0.0 : 12.0 + Painter.Measure(Of, 18.0).X) + Padding;
		const bool bBeside = Scene.bWindow && !Scene.Message.IsEmpty();
		constexpr double Apart = 8.0;
		if (bBeside)
		{
			MessageRoom = Room - W - Apart;
			Middle -= (Apart + FMath::Min(MessageRoom, Painter.Measure(Scene.Message, 20.0).X + 2.0 * Padding)) * 0.5;
		}
		Plate(W, 46.0);
		const double X = Middle - W * 0.5 + Padding;
		for (const double Arrow : { X, X + 18.0 })
		{
			Painter.Triangle(FVector2D(Arrow, Y + 13.0), FVector2D(Arrow + 17.0, Y + 23.0), FVector2D(Arrow, Y + 33.0), FAAHudPainter::Accent());
		}
		Painter.Text(X + Arrows, Y + 4.0, Number, 30.0, FAAHudPainter::Accent(), EAAAlign::Left, true);
		Painter.Text(X + Arrows + NumberWide + 12.0, Y + 14.0, Of, 18.0, FAAHudPainter::Ink());
		if (bBeside)
		{
			Middle = Painter.Width() * 0.5 + (W + Apart) * 0.5;
		}
		else
		{
			Y += 54.0;
		}
	}

	if (!Scene.Message.IsEmpty())
	{
		const double Wide = FMath::Min(MessageRoom - 2.0 * Padding, Painter.Measure(Scene.Message, 20.0).X);
		Plate(Wide + 2.0 * Padding, 42.0);
		Painter.TextIn(Middle, Y + 8.0, Wide + 1.0, Scene.Message, 20.0, FAAHudPainter::Ink(), EAAAlign::Center);
	}
	else if (Scene.bKeys && !Scene.bFast)
	{
		// The first keys to know.
		const TPair<const TCHAR*, FText> Keys[] = {
			{ TEXT("B"), NSLOCTEXT("AboveAmbient", "Start_Build", "Build") },
			{ TEXT("E"), NSLOCTEXT("AboveAmbient", "Start_Use", "Use") },
			{ TEXT("F"), NSLOCTEXT("AboveAmbient", "Start_Fast", "Fast time") },
			{ TEXT("V"), NSLOCTEXT("AboveAmbient", "Start_Visor", "See heat") },
			{ TEXT("F6"), NSLOCTEXT("AboveAmbient", "Start_Save", "Save") },
			{ TEXT("F7"), NSLOCTEXT("AboveAmbient", "Start_Load", "Load") },
			{ TEXT("H"), NSLOCTEXT("AboveAmbient", "Start_List", "All keys") },
		};
		constexpr double Between = 26.0;
		constexpr double RowTall = 34.0;
		// In one row; between the corners of a narrow screen in two.
		TArray<double> Rows = { -Between };
		TArray<int32> RowOf;
		for (const TPair<const TCHAR*, FText>& Key : Keys)
		{
			const double Wide = Between + Painter.KeyCapWidth(FText::FromString(Key.Key), 18.0) + 8.0 + Painter.Measure(Key.Value, 18.0).X;
			if (Rows.Last() > 0.0 && Rows.Last() + Wide > Room - 2.0 * Padding)
			{
				Rows.Add(-Between);
			}
			Rows.Last() += Wide;
			RowOf.Add(Rows.Num() - 1);
		}
		Plate(FMath::Max(Rows) + 2.0 * Padding, 42.0 + RowTall * (Rows.Num() - 1));
		double X = 0.0;
		for (int32 Index = 0; Index < RowOf.Num(); ++Index)
		{
			const int32 Row = RowOf[Index];
			X = Index == 0 || RowOf[Index - 1] != Row ? Middle - Rows[Row] * 0.5 : X;
			X += Painter.KeyCap(X, Y + 10.0 + RowTall * Row, FText::FromString(Keys[Index].Key), 18.0) + 8.0;
			X += Painter.Text(X, Y + 9.0 + RowTall * Row, Keys[Index].Value, 18.0, FAAHudPainter::Ink()) + Between;
		}
	}
	return Area;
}

TSharedRef<FAAHudWindow> AAPanels::MakeKeyList()
{
	return MakeShared<AAHudParts::FKeyListWindow>();
}

AAAHUD::AAAHUD()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AAAHUD::BeginPlay()
{
	Super::BeginPlay();
	bDeveloperBox = FParse::Param(FCommandLine::Get(), TEXT("AADevHud"));
}

FString AAAHUD::FormatClock(double Hours)
{
	double Wrapped = FMath::Fmod(Hours, 24.0);
	if (Wrapped < 0.0)
	{
		Wrapped += 24.0;
	}
	int32 TotalMinutes = FMath::FloorToInt32(Wrapped * 60.0 + 1.0e-6);
	TotalMinutes = FMath::Clamp(TotalMinutes, 0, 24 * 60 - 1);
	return FString::Printf(TEXT("%02d:%02d"), TotalMinutes / 60, TotalMinutes % 60);
}

bool AAAHUD::GetCrosshairCelsius(double& OutCelsius) const
{
	const UWorld* World = GetWorld();
	const UAAHeatBridgeSubsystem* Heat = World ? World->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	const AAAPlayerCharacter* Player = Cast<AAAPlayerCharacter>(GetOwningPawn());
	if (Heat == nullptr || !Heat->IsReady() || Player == nullptr)
	{
		return false;
	}
	FVector Start;
	FVector Direction;
	Player->GetAim(Start, Direction);
	const UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	FAASight Sight;
	if (Build && Build->See(Start, Direction, 50000.0, Sight, Player))
	{
		// The surface under the crosshair, read the way the visor colours it.
		OutCelsius = Heat->GetSurfaceCelsius(Sight.Point, Sight.Normal);
	}
	else
	{
		// Nothing within 500 m: the sky, at ambient.
		OutCelsius = Heat->GetAmbientCelsius();
	}
	return true;
}

void AAAHUD::BuildReadout(TArray<FString>& OutLines)
{
	OutLines.Reset();

	// Frame time: real seconds between frames, smoothed so the number can be read.
	const double FrameMs = FApp::GetDeltaTime() * 1000.0;
	SmoothedFrameMs = SmoothedFrameMs <= 0.0 ? FrameMs : FMath::Lerp(SmoothedFrameMs, FrameMs, 0.1);
	OutLines.Add(FString::Printf(TEXT("frame %5.2f ms"), SmoothedFrameMs));

	const UAAHeatBridgeSubsystem* Heat = GetWorld() ? GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>() : nullptr;
	if (Heat && Heat->IsReady())
	{
		const FAAHeatBridgeStats Stats = Heat->GetStats();
		OutLines.Add(FString::Printf(TEXT("sim   %5.2f ms/tick"), Stats.MeanStepMs));
		if (Stats.FramesBehind > 0)
		{
			OutLines.Add(FString::Printf(TEXT("sim   behind %llu x"), Stats.FramesBehind));
		}
	}
	else
	{
		OutLines.Add(TEXT("sim   off"));
	}

	if (const UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr)
	{
		OutLines.Add(FString::Printf(TEXT("time  %s"), *FormatClock(Clock->GetHours())));
		OutLines.Add(FString::Printf(TEXT("air   %+.1f C"), Clock->GetAmbientCelsius()));
	}
	else
	{
		OutLines.Add(TEXT("time  --:--"));
	}

	double Celsius = 0.0;
	if (GetCrosshairCelsius(Celsius))
	{
		OutLines.Add(FString::Printf(TEXT("aim   %+.1f C"), Celsius));
	}
	else
	{
		OutLines.Add(TEXT("aim   n/a"));
	}
}

FText AAAHUD::GetUseHint() const
{
	const AAAPlayerController* Controller = Cast<AAAPlayerController>(GetOwningPlayerController());
	const FAAPiece* Piece = Controller ? Controller->PickForUse() : nullptr;
	if (Piece == nullptr)
	{
		return FText::GetEmpty();
	}
	if (AABuild::HasOpening(Piece->Type))
	{
		return Piece->bDoorOpen ? NSLOCTEXT("AboveAmbient", "Hint_Shut", "Shut") : NSLOCTEXT("AboveAmbient", "Hint_Open", "Open");
	}
	// E reaches for a machine beside the crosshair, too. With the remover in the hand the line below names the piece in the
	// crosshair, or says that there is none: "E Press" would be a second name for what a click takes away.
	const UAABuildToolComponent* Tool = Controller->GetBuildTool();
	if (Tool && Tool->IsRemoving() && Tool->GetRemoveTargetId() != Piece->Id)
	{
		return FText::GetEmpty();
	}
	if (!AABuild::IsMachine(Piece->Type))
	{
		return AABuild::DisplayName(Piece->Type);
	}
	const FText Name = AAPanels::MachineName(*GetWorld(), Piece->Id);
	// A kiln waits to be told what to make, and nothing else shows it. A stove makes nothing but heat.
	const UAAHeatBridgeSubsystem* Heat = GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>();
	FAAMachineView View;
	return Piece->Type != EAAPieceType::Stove && Heat && Heat->GetMachineView(Piece->Id, View) && View.Work == EAAWork::NoRecipe
		? FText::Format(NSLOCTEXT("AboveAmbient", "Hint_NothingChosen", "{0}: nothing chosen to make"), Name) : Name;
}

FText AAAHUD::GetDoorwayHint() const
{
	const AAAPlayerController* Controller = Cast<AAAPlayerController>(GetOwningPlayerController());
	const APawn* Body = Controller ? Controller->GetPawn() : nullptr;
	constexpr double Slow = 50.0;  // cm/s: whoever walks through a door doesn't want to read
	return Body && Body->GetVelocity().SizeSquared2D() < FMath::Square(Slow) && Controller->GetDoorwayStoodIn() && Controller->PickForUse() == nullptr
		? NSLOCTEXT("AboveAmbient", "Hint_InDoorway", "The door can't shut: you stand in it") : FText::GetEmpty();
}

void AAAHUD::PretendFast(double Asked, double Real, const FText& Message)
{
	bPretend = true;
	PretendAsked = Asked;
	PretendReal = Real;
	PretendMessage = Message;
}

void AAAHUD::DrawHUD()
{
	Super::DrawHUD();
	if (Canvas)
	{
		FAAHudPainter Painter(*Canvas);
		DrawAll(Painter);
	}
}

void AAAHUD::DrawAll(FAAHudPainter& Painter)
{
	AAAPlayerController* Controller = Cast<AAAPlayerController>(GetOwningPlayerController());
	if (Controller == nullptr)
	{
		return;
	}
	if (FirstDrawn < 0.0)
	{
		FirstDrawn = GetWorld()->GetRealTimeSeconds();
	}
	const bool bWindow = Controller->GetWindows().IsOpen();
	bKeysSeen |= Controller->GetWindows().IsOpen(TEXT("Keys"));

	// What is marked in the world comes first and lies under everything else.
	DrawVisorGhost(Painter, *Controller);
	// The build menu and the notice board reach into the corners, on a narrow screen every window does: the panels there
	// would stick out from under them, cut in half.
	const bool bCorners = !bWindow || (!Controller->GetWindows().IsOpen(TEXT("Build")) && !Controller->GetWindows().IsOpen(TEXT("Board"))
		&& AAPanels::HasPlaceBesideWindow(Painter.Width()));
	if (UAANightSubsystem* Night = GetWorld()->GetSubsystem<UAANightSubsystem>())
	{
		Night->SetNewsShown(bCorners);  // what the survey says waits until it can be seen
	}
	if (bCorners)
	{
		AAGameWindows::DrawRoomPanel(*Controller, Painter);
	}
	if (!bWindow)
	{
		DrawCrosshair(Painter);
	}
	if (bCorners)
	{
		DrawVisorScale(Painter, *Controller);
		AAGameWindows::DrawStatusPanel(*Controller, Painter);
		AAHudParts::DrawMissingModels(Painter);
	}
	AAGameWindows::DrawToolLine(*Controller, Painter);
	DrawTopMiddle(Painter, *Controller, bCorners);
	if (bDeveloperBox)
	{
		DrawDeveloperBox(Painter);
	}
	Controller->GetWindows().Draw(Painter);
}

void AAAHUD::DrawCrosshair(FAAHudPainter& Painter)
{
	// Four short bars round a gap, light with a dark edge. In whole pixels round the middle of the screen, so that
	// both halves are the same at every size.
	const double Scale = Painter.GetScale();
	const double MiddleX = FMath::RoundToDouble(Painter.Width() * 0.5 * Scale);
	const double MiddleY = FMath::RoundToDouble(540.0 * Scale);
	const double Half = FMath::Max(1.0, FMath::RoundToDouble(Scale));
	const double Edge = FMath::Max(1.0, FMath::RoundToDouble(Scale * 0.8));
	const double Gap = FMath::RoundToDouble(4.0 * Scale) + 1.0;
	const double Length = FMath::RoundToDouble(8.0 * Scale);
	auto Bars = [&](double Grow, const FLinearColor& Color)
	{
		const double Thick = (Half + Grow) * 2.0;
		const double Long = Length + Grow * 2.0;
		auto Box = [&](double X, double Y, double W, double H) { Painter.Box(X / Scale, Y / Scale, W / Scale, H / Scale, Color); };
		Box(MiddleX - Gap - Length - Grow, MiddleY - Half - Grow, Long, Thick);
		Box(MiddleX + Gap - Grow, MiddleY - Half - Grow, Long, Thick);
		Box(MiddleX - Half - Grow, MiddleY - Gap - Length - Grow, Thick, Long);
		Box(MiddleX - Half - Grow, MiddleY + Gap - Grow, Thick, Long);
	};
	Bars(Edge, FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
	Bars(0.0, FLinearColor(1.0f, 1.0f, 1.0f, 0.95f));

	// What E does with the thing in view, or why it does nothing.
	const FText Use = GetUseHint();
	const FText Hint = Use.IsEmpty() ? GetDoorwayHint() : Use;
	if (!Hint.IsEmpty())
	{
		const FText Key = FText::FromString(TEXT("E"));
		const double KeyWide = Use.IsEmpty() ? 0.0 : Painter.KeyCapWidth(Key, 18.0) + 9.0;
		const double Left = Use.IsEmpty() ? 12.0 : 8.0;
		const double W = Left + KeyWide + Painter.Measure(Hint, 18.0).X + 12.0;
		const double X = (Painter.Width() - W) * 0.5;
		constexpr double Y = 574.0;
		Painter.Box(X, Y, W, 36.0, FAAHudPainter::Fade(FAAHudPainter::Panel(), 0.62));
		if (!Use.IsEmpty())
		{
			Painter.KeyCap(X + Left, Y + 7.0, Key, 18.0);
		}
		Painter.Text(X + Left + KeyWide, Y + 6.0, Hint, 18.0, FAAHudPainter::Ink());
	}
}

void AAAHUD::DrawTopMiddle(FAAHudPainter& Painter, AAAPlayerController& Controller, bool bCorners)
{
	const UAAFastTimeComponent* Fast = Controller.GetFastTime();
	AAPanels::FTopScene Scene;
	Scene.bFast = Fast && Fast->IsFast();
	Scene.Asked = Fast ? Fast->GetAskedSpeed() : 1.0;
	Scene.Real = Fast ? Fast->GetRealSpeed() : 1.0;
	// Why time let go by itself stays as long as the key is down; everything else for a few seconds, and before it:
	// it was said later.
	const FString Notice = Controller.GetNotice();
	Scene.Message = Fast && Notice.IsEmpty() ? Fast->GetStopText() : FText::FromString(Notice);
	Scene.bKeys = !bKeysSeen && !Controller.GetWindows().IsOpen() && GetWorld()->GetRealTimeSeconds() - FirstDrawn < AAHudParts::KeysStaySeconds;
	Scene.bWindow = Controller.GetWindows().IsOpen();
	Scene.bCorners = bCorners;
	if (bPretend)
	{
		Scene.bFast = PretendAsked > 1.0;
		Scene.Asked = PretendAsked;
		Scene.Real = PretendReal;
		Scene.Message = PretendMessage;
	}
	AAPanels::DrawTop(Painter, Scene);
}

void AAAHUD::DrawDeveloperBox(FAAHudPainter& Painter)
{
	TArray<FString> Lines;
	BuildReadout(Lines);
	constexpr double RowHeight = 21.0;
	const double H = RowHeight * Lines.Num() + 16.0;
	const double Y = Painter.Height() - 20.0 - H;
	Painter.Box(20.0, Y, 200.0, H, FAAHudPainter::Fade(FAAHudPainter::Panel(), 0.72));
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		Painter.TextIn(32.0, Y + 8.0 + RowHeight * Index, 178.0, FText::FromString(Lines[Index]), 15.0, FAAHudPainter::Ink());
	}
}

void AAAHUD::DrawVisorScale(FAAHudPainter& Painter, const AAAPlayerController& Controller)
{
	const UAAThermalVisorComponent* Visor = Controller.GetVisor();
	if (Visor == nullptr || !Visor->IsVisorEnabled())
	{
		return;
	}
	// The visor's colours from the coldest to the hottest it tells apart, and where the thing under the crosshair stands.
	constexpr double W = 166.0;
	constexpr double BarHeight = 300.0;
	constexpr double BarWidth = 22.0;
	const double X = Painter.Width() - 20.0 - W;
	constexpr double Top = 540.0 - BarHeight * 0.5;
	const double BarX = X + 88.0;
	Painter.Box(X, Top - 18.0, W, BarHeight + 36.0, FAAHudPainter::Fade(FAAHudPainter::Panel(), 0.72));
	constexpr int32 Segments = 100;
	for (int32 Index = 0; Index < Segments; ++Index)
	{
		// The visor's own display colours, so that the scale and the picture match.
		Painter.Box(BarX, Top + BarHeight * (1.0 - static_cast<double>(Index + 1) / Segments), BarWidth, BarHeight / Segments,
			UAAThermalVisorComponent::PaletteDisplayColor((Index + 0.5) / Segments));
	}
	Painter.Frame(BarX - 1.0, Top - 1.0, BarWidth + 2.0, BarHeight + 2.0, 1.0, FAAHudPainter::Fade(FAAHudPainter::Ink(), 0.5));

	// A label every 30 degrees from the lower end.
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	auto PlaceOf = [&](double Celsius) { return Top + BarHeight * (1.0 - UAAThermalVisorComponent::ScaleOfCelsius(Celsius)); };
	for (double Label = Settings.VisorMinCelsius; Label <= Settings.VisorMaxCelsius + 0.5; Label += 30.0)
	{
		Painter.Box(BarX + BarWidth, PlaceOf(Label) - 0.75, 6.0, 1.5, FAAHudPainter::Ink());
		Painter.Text(BarX + BarWidth + 10.0, PlaceOf(Label) - 10.0, FText::AsNumber(FMath::RoundToInt32(Label)), 16.0, FAAHudPainter::Ink());
	}
	double Celsius = 0.0;
	if (GetCrosshairCelsius(Celsius))
	{
		const double Y = PlaceOf(Celsius);
		Painter.Triangle(FVector2D(BarX - 12.0, Y - 7.0), FVector2D(BarX - 2.0, Y), FVector2D(BarX - 12.0, Y + 7.0), FAAHudPainter::Ink());
		Painter.TextIn(BarX - 16.0, Y - 12.0, 70.0, AAPanels::Degrees(Celsius), 18.0, FAAHudPainter::Ink(), EAAAlign::Right, true);
	}
}

void AAAHUD::DrawVisorGhost(FAAHudPainter& Painter, const AAAPlayerController& Controller)
{
	// The visor replaces the whole picture, the translucent build preview included. While it is on,
	// the preview is drawn here instead, as the outlines of its boxes: green fits, red is blocked or
	// marked for removal. The outlines are not hidden by what stands in front of them.
	const UAAThermalVisorComponent* Visor = Controller.GetVisor();
	const UAABuildToolComponent* Tool = Controller.GetBuildTool();
	if (Visor == nullptr || Tool == nullptr || !Visor->IsVisorEnabled() || Tool->GetSlot() == 0)
	{
		return;
	}

	TArray<FAAPiece> Green;
	TArray<FAAPiece> Red;
	Tool->GetGhost(Green, Red);
	static const int32 Edges[12][2] = {
		{0, 1}, {1, 3}, {3, 2}, {2, 0},   // bottom
		{4, 5}, {5, 7}, {7, 6}, {6, 4},   // top
		{0, 4}, {1, 5}, {2, 6}, {3, 7},   // uprights
	};
	TArray<FAAPiecePart> Parts;
	auto Outline = [&](const FAAPiece& Piece, const FLinearColor& Color)
	{
		AABuild::GetParts(Piece, Parts);
		for (const FAAPiecePart& Part : Parts)
		{
			auto Corner = [&Part](int32 Index)
			{
				return FVector((Index & 1) ? Part.Max.X : Part.Min.X, (Index & 2) ? Part.Max.Y : Part.Min.Y, (Index & 4) ? Part.Max.Z : Part.Min.Z);
			};
			for (const int32* Edge : Edges)
			{
				AAPanels::DrawWorldLine(Painter, Corner(Edge[0]), Corner(Edge[1]), 2.0, Color);
			}
		}
	};
	// PLACEHOLDER colours: the ghost's green and red, made light enough to stand out from the visor's palette.
	for (const FAAPiece& Piece : Green)
	{
		Outline(Piece, FLinearColor(0.25f, 1.0f, 0.35f, 1.0f));
	}
	for (const FAAPiece& Piece : Red)
	{
		Outline(Piece, FLinearColor(1.0f, 0.3f, 0.25f, 1.0f));
	}
}
