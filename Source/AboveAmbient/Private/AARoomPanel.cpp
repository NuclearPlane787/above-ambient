#include "AAGameWindows.h"

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudPainter.h"
#include "AAPanels.h"
#include "AAPlayerController.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

// The room round the player, top right: how warm it is and what brings and takes the heat. Under a roof
// that is not closed in, the gap is marked in the world. Outside of any room the card also says if a warm one stands open.

namespace AARoomPanelParts
{
	using namespace AAPanels;

	/** One line of the panel: what brings heat into the room or takes it out, kW. */
	struct FFlow { FText Name; double Kilowatts; };

	TArray<FFlow> FlowsOf(const FAARoomView& View)
	{
		TArray<FFlow> Flows;
		if (View.Kind == FAARoomView::EKind::Room)
		{
			Flows.Add({ NSLOCTEXT("AboveAmbient", "Room_Machines", "Machines"), View.FromMachines });
			Flows.Add({ NSLOCTEXT("AboveAmbient", "Room_Walls", "Walls and roof"), View.ThroughWalls });
			Flows.Add({ NSLOCTEXT("AboveAmbient", "Room_Floor", "Floor"), View.ThroughFloor });
			if (View.Openings > 0)
			{
				Flows.Add({ NSLOCTEXT("AboveAmbient", "Room_Openings", "Doors and vents"), View.ThroughOpenings });
			}
		}
		return Flows;
	}

	/** The largest of them, whichever way it goes, kW. */
	double LargestOf(const FAARoomView& View)
	{
		double Largest = 0.0;
		for (const FFlow& Flow : FlowsOf(View))
		{
			Largest = FMath::Max(Largest, FMath::IsFinite(Flow.Kilowatts) ? FMath::Abs(Flow.Kilowatts) : 0.0);
		}
		return Largest;
	}

	/** The part of a line that lies on the screen. False if none of it does. */
	bool ClipToScreen(const FAAHudPainter& Painter, FVector2D& A, FVector2D& B)
	{
		double From = 0.0;
		double To = 1.0;
		const FVector2D Step = B - A;
		const double Moves[] = { -Step.X, Step.X, -Step.Y, Step.Y };
		const double Room[] = { A.X, Painter.Width() - A.X, A.Y, Painter.Height() - A.Y };
		for (int32 Side = 0; Side < 4; ++Side)
		{
			if (FMath::IsNearlyZero(Moves[Side]))
			{
				if (Room[Side] < 0.0)
				{
					return false;
				}
				continue;
			}
			const double At = Room[Side] / Moves[Side];
			(Moves[Side] < 0.0 ? From : To) = Moves[Side] < 0.0 ? FMath::Max(From, At) : FMath::Min(To, At);
		}
		if (From > To)
		{
			return false;
		}
		const FVector2D Start = A;
		A = Start + Step * From;
		B = Start + Step * To;
		return true;
	}

	FVector MiddleOf(const FIntVector& Cell) { return FVector(Cell) + FVector(0.5); }

	/** The two cells of the way between which the gap lies, by where their shared face is. INDEX_NONE if none is near. */
	int32 GapStep(const FAARoomView& View)
	{
		int32 Best = INDEX_NONE;
		double Nearest = 0.6;
		for (int32 Index = 0; Index + 1 < View.WayOut.Num(); ++Index)
		{
			const double Distance = FVector::Distance((MiddleOf(View.WayOut[Index]) + MiddleOf(View.WayOut[Index + 1])) * 0.5, View.Gap);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Best = Index;
			}
		}
		return Best;
	}

	/**
	 * Where a word of this size stands on the outline of the gap: on the middle of its upper edge, or as near to that as it can
	 * without leaving the screen or lying on something else there. Not valid if the outline is too small to hold it, reaches
	 * behind the eye, or has no free place. bPointer: the pointer towards the gap stands beside the crosshair.
	 */
	FBox2D PlaceOnOutline(const FAAHudPainter& Painter, const FVector (&Corners)[4], const FVector2D& Size, bool bPointer)
	{
		FVector2D On[4];
		FBox2D Outline(ForceInit);
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			if (!Painter.Project(AABuild::GridToWorld(Corners[Corner]), On[Corner]))
			{
				return FBox2D(ForceInit);
			}
			Outline += On[Corner];
		}
		if (Outline.GetSize().X < Size.X * 1.5 || Outline.GetSize().Y < Size.Y)
		{
			return FBox2D(ForceInit);
		}

		// Its upper edge as one sees it, from A to B, and the one across from it: a gap in a roof lies flat over one's head.
		int32 Upper = 0;
		for (int32 Edge = 1; Edge < 4; ++Edge)
		{
			Upper = On[Edge].Y + On[(Edge + 1) % 4].Y < On[Upper].Y + On[(Upper + 1) % 4].Y ? Edge : Upper;
		}
		const FVector2D A = On[Upper];
		const FVector2D B = On[(Upper + 1) % 4];
		const FVector2D UnderB = On[(Upper + 2) % 4];
		const FVector2D UnderA = On[(Upper + 3) % 4];

		// What else stands on the screen, or may at any moment: this is drawn first, and lies under all of it.
		const double Wide = Painter.Width();
		const double Middle = Wide * 0.5;
		const double Corner = CornerMargin + CornerWidth(Wide, 404.0) + 6.0;
		const double Round = bPointer ? 162.0 : 24.0;
		const FBox2D Taken[] = {
			FBox2D(FVector2D(Middle - Round, 540.0 - Round), FVector2D(Middle + Round, 540.0 + Round)),  // the crosshair, and the pointer
			FBox2D(FVector2D(Middle - 200.0, 564.0), FVector2D(Middle + 200.0, 620.0)),   // what E does
			FBox2D(FVector2D(0.0, 0.0), FVector2D(Wide, 124.0)),                          // messages, and how fast time runs
			FBox2D(FVector2D(0.0, 0.0), FVector2D(Corner, 560.0)),                        // the clock, and three messages of the survey
			FBox2D(FVector2D(Wide - Corner, 0.0), FVector2D(Wide, 170.0)),                // the card of this place
			FBox2D(FVector2D(Wide - 194.0, 364.0), FVector2D(Wide, 716.0)),               // the visor's scale
			FBox2D(FVector2D(0.0, 858.0), FVector2D(Wide, Painter.Height())),             // the piece in the hand, and the tools
		};
		const FBox2D Screen(FVector2D(8.0, 8.0), FVector2D(Wide - 8.0, Painter.Height() - 8.0));
		FBox2D Best(ForceInit);
		double Nearest = TNumericLimits<double>::Max();
		FVector2D Wanted(FVector2D::ZeroVector);
		for (int32 Row = 0; Row < 6; ++Row)
		{
			for (const double Along : { 0.5, 0.4, 0.6, 0.3, 0.7, 0.2, 0.8, 0.1, 0.9 })
			{
				// The first row stands on the edge, the others hang from it, lower and lower.
				const double Down = FMath::Max(0.0, (Row - 1) * 0.2);
				const FVector2D At = FMath::Lerp(FMath::Lerp(A, B, Along), FMath::Lerp(UnderA, UnderB, Along), Down);
				const double Slope = FMath::Abs(B.Y - A.Y) / FMath::Max(1.0, FMath::Abs(B.X - A.X));
				const double Clear = 4.0 + FMath::Min(Slope, 1.0) * Size.X * 0.5;
				const FVector2D Centre(At.X, At.Y + (Row == 0 ? -1.0 : 1.0) * (Clear + Size.Y * 0.5));
				Wanted = Row == 0 && Along == 0.5 ? Centre : Wanted;
				const FBox2D Place(Centre - Size * 0.5, Centre + Size * 0.5);
				const double Distance = FVector2D::DistSquared(Centre, Wanted);
				bool bFree = Distance < Nearest && Screen.IsInside(Place);
				for (const FBox2D& Other : Taken)
				{
					bFree = bFree && !Place.Intersect(Other);
				}
				if (bFree)
				{
					Best = Place;
					Nearest = Distance;
				}
			}
		}
		return Best;
	}
}

void AAPanels::DrawWorldLine(FAAHudPainter& Painter, const FVector& From, const FVector& To, double Thickness, const FLinearColor& Color)
{
	FVector2D A;
	FVector2D B;
	const bool bFrom = Painter.Project(AABuild::GridToWorld(From), A);
	const bool bTo = Painter.Project(AABuild::GridToWorld(To), B);
	if (!bFrom && !bTo)
	{
		return;
	}
	if (bFrom != bTo)
	{
		// One end is behind the camera: bring it to just in front.
		FVector Front = bFrom ? From : To;
		FVector Behind = bFrom ? To : From;
		for (int32 Step = 0; Step < 10; ++Step)
		{
			const FVector Middle = (Front + Behind) * 0.5;
			FVector2D Unused;
			(Painter.Project(AABuild::GridToWorld(Middle), Unused) ? Front : Behind) = Middle;
		}
		Painter.Project(AABuild::GridToWorld(Front), bFrom ? B : A);
	}
	if (AARoomPanelParts::ClipToScreen(Painter, A, B))
	{
		Painter.Line(A, B, Thickness + 3.0, FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
		Painter.Line(A, B, Thickness, Color);
	}
}

double AAPanels::FullBarFor(const FAARoomView& View)
{
	return FullBarFor(AARoomPanelParts::LargestOf(View));
}

double AAPanels::FullBarFor(double Largest)
{
	// 30 kW is a hut with a bloomery or a few stoves. From there on each is twice the one before, or a little more.
	for (double Decade = 10.0; Decade < 1.0e9; Decade *= 10.0)
	{
		for (const double Head : { 3.0, 6.0, 12.0 })
		{
			if (Head * Decade >= Largest)
			{
				return Head * Decade;
			}
		}
	}
	return Largest;
}

double AAPanels::FBarScale::Look(double Kilowatts, double NowSeconds)
{
	// A smaller scale is enough once the largest flow leaves a tenth of it free: one that hovers about a step stays on one side.
	const double Full = FMath::Max(FullBarFor(Kilowatts), FMath::Min(FullBarFor(Kilowatts * 1.1), Get()));
	Needed.RemoveAll([Full, NowSeconds](const FNeed& Before) { return Before.Full <= Full || !(FMath::Abs(NowSeconds - Before.Seconds) < SecondsKept); });
	Needed.Add({ Full, NowSeconds });
	return Get();
}

FBox2D AAPanels::DrawRoom(FAAHudPainter& Painter, const FAARoomView& View, double GapMetres, double FullBar)
{
	using namespace AARoomPanelParts;
	const bool bRoom = View.Kind == FAARoomView::EKind::Room;
	constexpr double Wanted = 404.0;
	const double W = CornerWidth(Painter.Width(), Wanted);
	const double Less = Wanted - W;  // what a narrow screen takes off comes off the bars
	constexpr double RowHeight = 27.0;
	const TArray<FFlow> Flows = FlowsOf(View);
	constexpr double SmallHeight = 24.0;
	const int32 SmallPrint = bRoom && View.Openings > 0 ? (View.bNoDraught ? 2 : 1) : 0;
	const bool bOpenRoom = !bRoom && View.OpenRoom.Room >= 0;
	const double H = 72.0 + (bRoom ? 10.0 + RowHeight * Flows.Num() + SmallHeight * SmallPrint + 8.0 : 0.0)
		+ (bOpenRoom ? 10.0 + SmallHeight * (View.OtherOpenRooms > 0 ? 2 : 1) + 8.0 : 0.0);
	const double X = Painter.Width() - CornerMargin - W;
	constexpr double Y = CornerMargin;
	Painter.Box(X, Y, W, H, FAAHudPainter::Fade(FAAHudPainter::Panel(), 0.72));

	// The temperature, big; what this place is beside it.
	const double Left = X + 18.0;
	const double Right = X + W - 18.0;
	const double Wide = Painter.Text(Left, Y + 7.0, Degrees(View.Celsius), 44.0, FAAHudPainter::Ink(), EAAAlign::Left, true);
	const double Beside = Right - Left - Wide - 20.0;
	if (bRoom)
	{
		Painter.TextIn(Right, Y + 12.0, Beside, NSLOCTEXT("AboveAmbient", "Room_Room", "Room"), 20.0, FAAHudPainter::Ink(), EAAAlign::Right, true);
		FNumberFormattingOptions Whole;
		Whole.MaximumFractionalDigits = 0;
		const FText Air = FText::AsNumber(View.AirCubicMetres, &Whole);
		// What the big number is: beside a fire it is hotter, and a machine there feels that.
		const FText Average = FText::Format(NSLOCTEXT("AboveAmbient", "Room_Average", "average of {0} m³ of air"), Air);
		Painter.TextIn(Right, Y + 39.0, Beside, Painter.Measure(Average, 16.0).X <= Beside ? Average : FText::Format(NSLOCTEXT("AboveAmbient", "Room_AverageShort", "average of {0} m³"), Air),
			16.0, FAAHudPainter::Dim(), EAAAlign::Right);
	}
	else if (View.Kind == FAARoomView::EKind::UnderRoof)
	{
		Painter.TextIn(Right, Y + 12.0, Beside, NSLOCTEXT("AboveAmbient", "Room_NotClosed", "Not closed in"), 20.0, FAAHudPainter::Accent(), EAAAlign::Right, true);
		if (View.WayOut.Num() > 0)
		{
			Painter.TextIn(Right, Y + 39.0, Beside, FText::Format(NSLOCTEXT("AboveAmbient", "Room_GapAway", "gap {0} m away"), FText::AsNumber(FMath::Max(1, FMath::RoundToInt32(GapMetres)))), 16.0, FAAHudPainter::Dim(), EAAAlign::Right);
		}
	}
	else
	{
		Painter.TextIn(Right, Y + 24.0, Beside, NSLOCTEXT("AboveAmbient", "Room_Outdoors", "Outdoors"), 20.0, FAAHudPainter::Ink(), EAAAlign::Right, true);
	}
	if (bOpenRoom)
	{
		// Out here nothing else tells of the door. Without any colour: it may be meant to stand open. Vents always are, and bring no line.
		const double Line = Y + 72.0;
		Painter.Box(X + 18.0, Line, W - 36.0, 1.0, FAAHudPainter::Fade(FAAHudPainter::Ink(), 0.16));
		Painter.TextIn(Left, Line + 9.0, W - 36.0, FText::Format(NSLOCTEXT("AboveAmbient", "Room_DoorOpen", "A room {0} m away, door open: {1}"),
			FText::AsNumber(FMath::Max(1, FMath::RoundToInt32(View.OpenRoom.Metres))), Degrees(View.OpenRoom.Celsius)), 17.0, FAAHudPainter::Ink());
		if (View.OtherOpenRooms > 0)
		{
			// Two texts, and not one with |plural(): that goes by the locale of the PC, which need not be the text's.
			Painter.TextIn(Left, Line + 9.0 + SmallHeight, W - 36.0, View.OtherOpenRooms == 1 ? NSLOCTEXT("AboveAmbient", "Room_OneMoreOpen", "1 other stands open too")
				: FText::Format(NSLOCTEXT("AboveAmbient", "Room_MoreOpen", "{0} others stand open too"), FText::AsNumber(View.OtherOpenRooms)), 16.0, FAAHudPainter::Dim());
		}
	}
	if (!bRoom)
	{
		return FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H));
	}

	// What brings heat (to the right, warm) and what takes it (to the left, cold).
	const double Full = FMath::Max(FullBar, FullBarFor(View));
	const double Middle = X + 232.0 - Less * 0.5;
	const double HalfBar = 80.0 - Less * 0.5;
	double Top = Y + 78.0;
	Painter.Box(X + 18.0, Top - 6.0, W - 36.0, 1.0, FAAHudPainter::Fade(FAAHudPainter::Ink(), 0.16));
	Painter.Box(Middle - 0.5, Top + 2.0, 1.0, RowHeight * Flows.Num() - 4.0, FAAHudPainter::Fade(FAAHudPainter::Ink(), 0.45));
	for (const FFlow& Flow : Flows)
	{
		Painter.TextIn(Left, Top + 2.0, 126.0, Flow.Name, 17.0, FAAHudPainter::Ink());
		const double Length = HalfBar * FMath::Clamp(FMath::Abs(Flow.Kilowatts) / Full, 0.0, 1.0);
		if (Length >= 0.5)
		{
			const bool bIn = Flow.Kilowatts > 0.0;
			Painter.Box(bIn ? Middle + 1.0 : Middle - 1.0 - Length, Top + 6.0, Length, 13.0, bIn ? FAAHudPainter::Hot() : FAAHudPainter::Cold());
		}
		Painter.TextIn(Right, Top + 2.0, 78.0, AAPanels::Kilowatts(Flow.Kilowatts, /*bSigned*/ true), 17.0, FAAHudPainter::Ink(), EAAAlign::Right, true);
		Top += RowHeight;
	}
	if (View.Openings > 0)
	{
		Painter.TextIn(Left, Top + 1.0, W - 36.0, FText::Format(NSLOCTEXT("AboveAmbient", "Room_OpeningsOpen", "{0} of {1} open"), FText::AsNumber(View.OpeningsOpen), FText::AsNumber(View.Openings)),
			16.0, View.OpeningsOpen > 0 ? FAAHudPainter::Accent() : FAAHudPainter::Dim());
		if (View.bNoDraught)
		{
			Painter.TextIn(Left, Top + 1.0 + SmallHeight, W - 36.0, NSLOCTEXT("AboveAmbient", "Room_NoDraught", "No draught: nothing is open lower down."), 16.0, FAAHudPainter::Ink());
		}
	}
	return FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H));
}

void AAPanels::DrawWayOut(FAAHudPainter& Painter, const FAARoomView& View, const FVector& EyeCm, const FRotator& Looking, bool bWithWord)
{
	using namespace AARoomPanelParts;
	if (View.Kind != FAARoomView::EKind::UnderRoof || View.WayOut.Num() == 0)
	{
		return;
	}
	const FLinearColor Color = FAAHudPainter::Accent();
	const FVector Eye = AABuild::WorldToGrid(EyeCm);

	// The way: dots half a metre apart, from the player's cell to the gap. None right before the eye.
	const int32 Step = GapStep(View);
	TArray<FVector> Way;
	for (int32 Index = 0; Index < View.WayOut.Num() && (Step == INDEX_NONE || Index <= Step); ++Index)
	{
		Way.Add(MiddleOf(View.WayOut[Index]));
	}
	Way.Add(View.Gap);
	double Ahead = 0.0;  // along the way, to the next dot
	int32 Dots = 0;
	for (int32 Index = 0; Index + 1 < Way.Num() && Dots < 400; ++Index)
	{
		const double Length = FVector::Distance(Way[Index], Way[Index + 1]);
		for (; Ahead < Length && Dots < 400; Ahead += 0.5, ++Dots)
		{
			const FVector At = FMath::Lerp(Way[Index], Way[Index + 1], Ahead / Length);
			const double Distance = FVector::Distance(At, Eye);
			FVector2D Screen;
			if (Distance < 1.2 || !Painter.Project(AABuild::GridToWorld(At), Screen))
			{
				continue;
			}
			// Smaller with distance, but always to be seen.
			const double Size = FMath::Clamp(26.0 / Distance, 4.0, 11.0);
			if (Screen.X > Size && Screen.Y > Size && Screen.X < Painter.Width() - Size && Screen.Y < Painter.Height() - Size)
			{
				Painter.Box(Screen.X - Size * 0.5 - 1.5, Screen.Y - Size * 0.5 - 1.5, Size + 3.0, Size + 3.0, FLinearColor(0.0f, 0.0f, 0.0f, 0.5f));
				Painter.Box(Screen.X - Size * 0.5, Screen.Y - Size * 0.5, Size, Size, Color);
			}
		}
		Ahead -= Length;
	}

	// The gap: the open face between the last cell under the roof and the first outside, 1 m square.
	FVector Through(1.0, 0.0, 0.0);
	if (Step != INDEX_NONE)
	{
		Through = FVector(View.WayOut[Step + 1] - View.WayOut[Step]);
	}
	const FVector Side = FMath::Abs(Through.Z) > 0.5 ? FVector(1.0, 0.0, 0.0) : FVector(Through.Y, Through.X, 0.0).GetAbs();
	const FVector Up = FMath::Abs(Through.Z) > 0.5 ? FVector(0.0, 1.0, 0.0) : FVector(0.0, 0.0, 1.0);
	const FVector Corners[] = { View.Gap - (Side + Up) * 0.5, View.Gap + (Side - Up) * 0.5, View.Gap + (Side + Up) * 0.5, View.Gap + (Up - Side) * 0.5 };
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		DrawWorldLine(Painter, Corners[Corner], Corners[(Corner + 1) % 4], 3.0, Color);
	}
	FVector2D Seen;
	const bool bAhead = Painter.Project(AABuild::GridToWorld(View.Gap), Seen);
	const bool bOutOfSight = !bAhead || Seen.X < 0.0 || Seen.Y < 0.0 || Seen.X > Painter.Width() || Seen.Y > Painter.Height();
	if (bWithWord)
	{
		const FText Word = NSLOCTEXT("AboveAmbient", "Room_Gap", "gap");
		constexpr double WordSize = 18.0;
		const FBox2D Plate = PlaceOnOutline(Painter, Corners, FVector2D(Painter.Measure(Word, WordSize, true).X + 14.0, 27.0), bOutOfSight);
		if (Plate.bIsValid)
		{
			Painter.Box(Plate.Min.X, Plate.Min.Y, Plate.GetSize().X, Plate.GetSize().Y, FAAHudPainter::Panel());
			Painter.Text(Plate.GetCenter().X, Plate.Min.Y + 2.0, Word, WordSize, Color, EAAAlign::Center, true);
		}
	}

	// Out of sight: a pointer near the middle of the screen shows which way to turn.
	if (bOutOfSight)
	{
		const FVector Local = Looking.UnrotateVector(View.Gap - Eye);  // forward, right, up
		FVector2D Towards(Local.Y, -Local.Z);
		if (!bAhead && FMath::Abs(Towards.X) < 0.05)
		{
			Towards.X = 1.0;  // right behind: turn either way
		}
		if (Towards.Normalize())
		{
			const FVector2D Across(-Towards.Y, Towards.X);
			const FVector2D Tip = FVector2D(Painter.Width() * 0.5, 540.0) + Towards * 150.0;
			auto Pointer = [&](double Grow, const FLinearColor& With)
			{
				Painter.Triangle(Tip + Towards * Grow * 1.6, Tip - Towards * (24.0 + Grow) + Across * (13.0 + Grow * 1.4), Tip - Towards * (24.0 + Grow) - Across * (13.0 + Grow * 1.4), With);
			};
			Pointer(3.0, FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
			Pointer(0.0, Color);
		}
	}
}

void AAPanels::FRoomWatch::PickOpenRoom(TConstArrayView<FAAOpenRoomView> Open, double OutdoorCelsius, FAARoomView& Out)
{
	TArray<int32> Warm;
	double Most = 0.0;
	for (const FAAOpenRoomView& Room : Open)
	{
		const double Warmer = Room.Celsius - OutdoorCelsius;
		if (!(Warmer >= WarmerByDegrees - (WarmRooms.Contains(Room.Room) ? 1.0 : 0.0)))
		{
			continue;
		}
		// What it loses goes with the air that comes in and by how much that is colder.
		const double Loses = Room.AirPerSecond * Warmer * (Room.Room == NamedRoom ? 1.25 : 1.0);
		if (Warm.Num() == 0 || Loses > Most)
		{
			Most = Loses;
			Out.OpenRoom = Room;
		}
		Warm.Add(Room.Room);
	}
	Out.OtherOpenRooms = FMath::Max(0, Warm.Num() - 1);
	WarmRooms = MoveTemp(Warm);
	NamedRoom = Out.OpenRoom.Room;
}

const FAARoomView* AAPanels::FRoomWatch::Look(const UWorld& World, const FVector& WorldCm, double NowSeconds)
{
	if (bPretend)
	{
		return &Seen;
	}
	const UAAHeatBridgeSubsystem* Heat = World.GetSubsystem<UAAHeatBridgeSubsystem>();
	const UAABuildSubsystem* Build = World.GetSubsystem<UAABuildSubsystem>();
	const uint32 Revision = Build ? Build->GetRevision() : 0;
	const bool bDue = TimesAsked == 0 || NowSeconds - LastSeconds >= SecondsBetween || NowSeconds < LastSeconds || Revision != LastRevision;
	if (Heat && bDue)
	{
		++TimesAsked;
		// Another room has another number, but so has the same one after a piece was placed: that is no reason to change its scale.
		const bool bStays = Seen.Kind == FAARoomView::EKind::Room && Revision != LastRevision;
		LastSeconds = NowSeconds;
		LastRevision = Revision;
		bKnown = Heat->GetRoomView(WorldCm, Seen, /*bWithWayOut*/ true);
		if (bKnown && Seen.Kind == FAARoomView::EKind::Room)
		{
			if (!bStays && Seen.Room != BarRoom)
			{
				Bars.Reset();
			}
			Bars.Look(AARoomPanelParts::LargestOf(Seen), NowSeconds);
			BarRoom = Seen.Room;
		}
		else if (bKnown)
		{
			TArray<FAAOpenRoomView> Open;
			Heat->GetOpenRooms(WorldCm, Open);
			PickOpenRoom(Open, Seen.Celsius, Seen);
		}
	}
	return Heat && bKnown ? &Seen : nullptr;
}

AAPanels::FRoomWatch& AAPanels::RoomWatchOf(const AAAPlayerController& Player)
{
	// There is one player at a time. A new one (another map, another test) starts anew.
	static TWeakObjectPtr<const AAAPlayerController> Owner;
	static FRoomWatch Watch;
	if (Owner.Get() != &Player)
	{
		Owner = &Player;
		Watch = FRoomWatch();
	}
	return Watch;
}

void AAGameWindows::DrawRoomPanel(AAAPlayerController& Player, FAAHudPainter& Painter)
{
	const UWorld* World = Player.GetWorld();
	const APawn* Pawn = Player.GetPawn();
	if (World == nullptr || Pawn == nullptr)
	{
		return;
	}
	// From the middle of the body: the way out then runs below the eyes and is seen from above.
	AAPanels::FRoomWatch& Watch = AAPanels::RoomWatchOf(Player);
	const FAARoomView* View = Watch.Look(*World, Pawn->GetActorLocation(), World->GetRealTimeSeconds());
	if (View == nullptr)
	{
		return;
	}
	FVector Eye;
	FRotator Looking;
	Player.GetPlayerViewPoint(Eye, Looking);
	AAPanels::DrawWayOut(Painter, *View, Eye, Looking, /*bWithWord*/ !Player.GetWindows().IsOpen());
	AAPanels::DrawRoom(Painter, *View, FVector::Distance(AABuild::GridToWorld(View->Gap), Pawn->GetActorLocation()) / AABuild::CellCm, Watch.GetFullBar());
}
