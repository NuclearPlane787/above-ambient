#include "AABuildMenu.h"

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAGameWindows.h"
#include "AAGoods.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AAPanels.h"
#include "AAPlayerController.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

// The build menu (B) and the line at the bottom of the screen that says what is in the hand.

// ---------------------------------------------------------------------------------------------
// The menu's layout
// ---------------------------------------------------------------------------------------------

FAABuildMenuLayout::FAABuildMenuLayout(double ScreenWide, double FirstWords, double SecondWords)
{
	constexpr double Padding = 26.0;
	constexpr double Gap = 12.0;
	constexpr double GroupGap = 34.0;
	constexpr double TitleHeight = 52.0;
	constexpr double HeadingHeight = 32.0;
	constexpr double RemoveHeight = 48.0;
	constexpr double RemoveWidth = 392.0;  // what it says needs that
	constexpr int32 Columns = 7;

	const double Tile = FMath::Min(226.0, (ScreenWide - 40.0 - 2.0 * Padding - GroupGap - (Columns - 2) * Gap) / Columns);
	const double Inside = Columns * Tile + (Columns - 2) * Gap + GroupGap;
	bNarrow = Tile < 215.0;

	// A tile: the key and the size, the picture, the words. What the words need they get; the pictures have the rest.
	constexpr double KeyRow = 46.0;
	constexpr double TileFoot = 8.0;
	constexpr double PictureHighest = 90.0;
	constexpr double PictureLowest = 40.0;
	constexpr double BesidePicture = KeyRow + WordsBelow + TileFoot;
	constexpr double Pointer = 540.0;  // the mouse pointer starts in the middle of the screen: between the rows, on no tile
	constexpr double Lowest = 1080.0 - 24.0;
	const double AboveFirst = Padding + TitleHeight + HeadingHeight;
	const double Between = Gap + HeadingHeight;
	const double BelowSecond = Gap + 4.0 + RemoveHeight + Padding;
	auto PictureTall = [](double Room) { return FMath::Clamp(Room, PictureLowest, PictureHighest); };

	const double FirstPicture = PictureTall(Pointer - 1.0 - AAPanels::WindowTop - AboveFirst - BesidePicture - FirstWords);
	const double FirstRow = BesidePicture + FirstPicture + FirstWords;
	const double Top = FMath::Max(Pointer + 1.0 - Between - FirstRow - AboveFirst, AAPanels::WindowTop);
	const double SecondTop = Top + AboveFirst + FirstRow + Between;
	const double SecondPicture = PictureTall(Lowest - BelowSecond - SecondTop - BesidePicture - SecondWords);
	const double SecondRow = BesidePicture + SecondPicture + SecondWords;
	const double Left = (ScreenWide - Inside) * 0.5;
	Panel = FBox2D(FVector2D(Left - Padding, Top), FVector2D(Left + Inside + Padding, SecondTop + SecondRow + BelowSecond));

	double X = Left;
	double Y = Top + Padding + TitleHeight;
	auto Group = [&](const FText& Heading, std::initializer_list<TPair<EAAPieceType, FKey>> Pieces, int32 Row, double Apart)
	{
		Headings.Add({ Heading, FVector2D(X, Y) });
		for (const TPair<EAAPieceType, FKey>& Piece : Pieces)
		{
			const FVector2D Corner(X, Y + HeadingHeight);
			const FBox2D Picture(Corner + FVector2D(TileMargin, KeyRow), Corner + FVector2D(Tile - TileMargin, KeyRow + (Row == 0 ? FirstPicture : SecondPicture)));
			Tiles.Add({ Piece.Key, Piece.Value, FBox2D(Corner, Corner + FVector2D(Tile, Row == 0 ? FirstRow : SecondRow)), Picture, Row });
			X += Tile + Apart;
		}
		X += GroupGap - Apart;
	};
	// They work without the menu too: AAAPlayerController::BuildInputAssets. No key the player walks or acts with.
	Group(NSLOCTEXT("AboveAmbient", "Menu_Walls", "Ground and walls"), {
		{ EAAPieceType::Foundation, EKeys::One }, { EAAPieceType::Wall, EKeys::Two }, { EAAPieceType::DoorWall, EKeys::Three },
		{ EAAPieceType::WallVent, EKeys::Eight }, { EAAPieceType::BrickWall, EKeys::Nine } }, 0, Gap);
	Group(NSLOCTEXT("AboveAmbient", "Menu_Roofs", "Roofs"), {
		{ EAAPieceType::Roof, EKeys::Four }, { EAAPieceType::RoofVent, EKeys::Zero } }, 0, Gap);
	X = Left;
	Y += HeadingHeight + FirstRow + Gap;
	Group(NSLOCTEXT("AboveAmbient", "Menu_Machines", "Machines and store"), {
		{ EAAPieceType::Stove, EKeys::Five }, { EAAPieceType::Bloomery, EKeys::Six }, { EAAPieceType::Kiln, EKeys::Z },
		{ EAAPieceType::Crusher, EKeys::X }, { EAAPieceType::Press, EKeys::C }, { EAAPieceType::Assembler, EKeys::T },
		{ EAAPieceType::Store, EKeys::G } }, 1, (Inside - Columns * Tile) / (Columns - 1));
	Y += HeadingHeight + SecondRow + Gap + 4.0;
	Tiles.Add({ EAAPieceType::Count, EKeys::Seven, FBox2D(FVector2D(Left, Y), FVector2D(Left + FMath::Max(RemoveWidth, 2.0 * Tile + Gap), Y + RemoveHeight)), FBox2D(ForceInit), 2 });
}

const FAABuildMenuLayout::FTile* FAABuildMenuLayout::FindTile(const FVector2D& At) const
{
	return Tiles.FindByPredicate([&At](const FTile& Tile) { return Tile.Box.IsInsideOrOn(At); });
}

const FAABuildMenuLayout::FTile* FAABuildMenuLayout::FindTile(const FKey& Key) const
{
	return Tiles.FindByPredicate([&Key](const FTile& Tile) { return Tile.Key == Key; });
}

namespace AABuildMenuParts
{
	/** How large a piece is, in metres. */
	FText SizeText(EAAPieceType Type, bool bShort)
	{
		if (AABuild::IsWall(Type) && !bShort)
		{
			return FText::Format(NSLOCTEXT("AboveAmbient", "Menu_WallSize", "{0} m wide, {1} m high"), AABuild::WallWidth, AABuild::WallHeight);
		}
		if (Type == EAAPieceType::Foundation || AABuild::IsRoof(Type) || AABuild::IsWall(Type))
		{
			return FText::Format(NSLOCTEXT("AboveAmbient", "Menu_FlatSize", "{0} x {0} m"), AABuild::FoundationSize);
		}
		const FIntVector Cells = AABuild::MachineCells(Type);
		return FText::Format(bShort ? NSLOCTEXT("AboveAmbient", "Menu_ShortSize", "{0} x {1} x {2} m") : NSLOCTEXT("AboveAmbient", "Menu_MachineSize", "{0} x {1} m, {2} m high"),
			Cells.X, Cells.Y, Cells.Z);
	}

	/** What a machine makes, and of what. */
	FText MakesText(EAAPieceType Type)
	{
		switch (Type)
		{
		case EAAPieceType::Stove: return NSLOCTEXT("AboveAmbient", "Menu_StoveMakes", "burns timber, charcoal or coal");
		case EAAPieceType::Bloomery: return NSLOCTEXT("AboveAmbient", "Menu_BloomeryMakes", "makes blooms of iron from crushed ore and charcoal");
		case EAAPieceType::Kiln: return NSLOCTEXT("AboveAmbient", "Menu_KilnMakes", "makes charcoal from timber, bricks from clay, quicklime from limestone, soft copper from copper");
		case EAAPieceType::Crusher: return NSLOCTEXT("AboveAmbient", "Menu_CrusherMakes", "makes crushed ore from ore");
		case EAAPieceType::Press: return NSLOCTEXT("AboveAmbient", "Menu_PressMakes", "makes bars from blooms, plates and rods from bars, wire from soft copper");
		case EAAPieceType::Assembler: return NSLOCTEXT("AboveAmbient", "Menu_AssemblerMakes", "makes frames from plates and rods, coils from wire and plates");
		default: return FText::GetEmpty();
		}
	}

	/** What it is for, or what opens on it, in a few words. What is, never what to do about cold or heat. */
	FText UseText(EAAPieceType Type)
	{
		switch (Type)
		{
		case EAAPieceType::DoorWall: return NSLOCTEXT("AboveAmbient", "Menu_DoorUse", "opens with E");
		case EAAPieceType::WallVent: return NSLOCTEXT("AboveAmbient", "Menu_WallVentUse", "1 x 1 m, opens with E");
		case EAAPieceType::RoofVent: return NSLOCTEXT("AboveAmbient", "Menu_RoofVentUse", "2 x 1 m, opens with E");
		case EAAPieceType::Stove: return NSLOCTEXT("AboveAmbient", "Menu_StoveUse", "burns fuel, gives heat");
		case EAAPieceType::Bloomery: return NSLOCTEXT("AboveAmbient", "Menu_BloomeryUse", "smelts ore into iron");
		case EAAPieceType::Kiln: return NSLOCTEXT("AboveAmbient", "Menu_KilnUse", "makes charcoal, bricks, quicklime and soft copper");
		case EAAPieceType::Crusher: return NSLOCTEXT("AboveAmbient", "Menu_CrusherUse", "breaks ore");
		case EAAPieceType::Press: return NSLOCTEXT("AboveAmbient", "Menu_PressUse", "makes bars, plates, rods and wire");
		case EAAPieceType::Assembler: return NSLOCTEXT("AboveAmbient", "Menu_AssemblerUse", "makes frames and coils");
		case EAAPieceType::Store: return NSLOCTEXT("AboveAmbient", "Menu_StoreUse", "holds goods for 40 m around it");
		default: return FText::GetEmpty();
		}
	}

	FText CratesText(int32 Crates)
	{
		return Crates <= 0 ? NSLOCTEXT("AboveAmbient", "Menu_NoCrate", "no crate left")
			: Crates == 1 ? NSLOCTEXT("AboveAmbient", "Menu_OneCrate", "1 crate left: free")
			: FText::Format(NSLOCTEXT("AboveAmbient", "Menu_Crates", "{0} crates left: free"), Crates);
	}

	/** Goods as a list that is broken into lines only between two of them, never within "40 kg clay". */
	FText GoodsText(const FAAGoods& Goods)
	{
		TArray<FString> Amounts;
		for (const FAAGoodsLine& Line : Goods.Lines)
		{
			Amounts.Add(AAGoods::AmountText(Line.Item, Line.Quantity).ToString().Replace(TEXT(" "), TEXT("\u00A0")));
		}
		return FText::FromString(FString::Join(Amounts, TEXT(", ")));
	}

	/** Of a store's goods, those that pieces are paid with. */
	FAAGoods BuildingGoods(const FAAGoods& All)
	{
		FAAGoods Asked;
		for (uint8 Index = 0; Index < static_cast<uint8>(EAAPieceType::Count); ++Index)
		{
			Asked.Add(UAAEconomySubsystem::PriceOf(static_cast<EAAPieceType>(Index)));
		}
		FAAGoods Goods;
		for (const FName Item : AAGoods::AllItems())
		{
			if (Asked.Count(Item) > 0.0 && All.Count(Item) > AAGoods::Tolerance)
			{
				Goods.Add(Item, All.Count(Item));
			}
		}
		return Goods;
	}

	/** Where the player is, in grid metres: what he could pay for is judged from there. */
	FVector PlayerPlace(const APlayerController& Player)
	{
		const APawn* Pawn = Player.GetPawn();
		return Pawn ? AABuild::WorldToGrid(Pawn->GetActorLocation()) : FVector::ZeroVector;
	}

// ---------------------------------------------------------------------------------------------
// The menu
// ---------------------------------------------------------------------------------------------

class FAABuildMenu final : public FAAHudWindow
{
public:
	explicit FAABuildMenu(AAAPlayerController& InPlayer)
		: Player(&InPlayer)
		, Layout(1920.0)
	{
	}

	virtual FName GetId() const override { return TEXT("Build"); }
	virtual bool WantsToClose() const override { return !Player.IsValid() || Player->GetBuildTool() == nullptr; }

	virtual bool Key(const FKey& Key) override
	{
		if (Key == EKeys::E)
		{
			Player->GetWindows().Close();
			return true;
		}
		return Choose(Layout.FindTile(Key));
	}

	virtual bool Click(const FVector2D& At) override
	{
		return Choose(Layout.FindTile(At)) || Layout.Panel.IsInsideOrOn(At);
	}

	virtual void Draw(FAAHudPainter& Painter, const FVector2D& Cursor) override
	{
		Layout = MeasureLayout(Painter);
		const FBox2D& Panel = Layout.Panel;
		const FVector2D Size = Panel.GetSize();
		// Nearly solid: what lies behind must not show through the small print.
		Painter.Box(Panel.Min.X, Panel.Min.Y, Size.X, Size.Y, FAAHudPainter::Fade(FAAHudPainter::Panel(), 0.97));
		DrawTitle(Painter);
		for (const FAABuildMenuLayout::FHeading& Heading : Layout.Headings)
		{
			Painter.Text(Heading.At.X, Heading.At.Y, Heading.Text, 18.0, FAAHudPainter::Dim());
		}
		const FAABuildMenuLayout::FTile* Hovered = Layout.FindTile(Cursor);
		for (const FAABuildMenuLayout::FTile& Tile : Layout.Tiles)
		{
			const FVector2D& At = Tile.Box.Min;
			const FVector2D Box = Tile.Box.GetSize();
			Painter.Box(At.X, At.Y, Box.X, Box.Y, &Tile == Hovered ? FLinearColor(0.19f, 0.21f, 0.24f, 1.0f) : FLinearColor(0.105f, 0.115f, 0.13f, 1.0f));
			if (&Tile == Hovered)
			{
				Painter.Frame(At.X, At.Y, Box.X, Box.Y, 2.0, FAAHudPainter::Accent());
			}
			if (Tile.Type == EAAPieceType::Count)
			{
				DrawRemove(Painter, Tile, Hovered);
			}
			else
			{
				DrawPiece(Painter, Tile);
			}
		}
	}

	const FAABuildMenuLayout& GetLayout() const { return Layout; }

private:
	/**
	 * The layout with the words as they are now. As long as the menu is open its rows only get higher and never
	 * lower again: a tile shall not move away from under the pointer because goods have come.
	 */
	FAABuildMenuLayout MeasureLayout(const FAAHudPainter& Painter)
	{
		if (!FMath::IsNearlyEqual(MeasuredWide, Painter.Width()))
		{
			MeasuredWide = Painter.Width();
			WordsTall[0] = WordsTall[1] = 0.0;
			Layout = FAABuildMenuLayout(MeasuredWide);
		}
		FAAHudPainter Unseen(Painter.Width() * Painter.GetScale(), Painter.Height() * Painter.GetScale());
		for (const FAABuildMenuLayout::FTile& Tile : Layout.Tiles)
		{
			if (Tile.Row < UE_ARRAY_COUNT(WordsTall))
			{
				WordsTall[Tile.Row] = FMath::Max(WordsTall[Tile.Row], DrawWords(Unseen, Tile, 0.0));
			}
		}
		return FAABuildMenuLayout(MeasuredWide, WordsTall[0], WordsTall[1]);
	}

	/** Puts what a tile shows into the hand and closes the menu. False without a tile. */
	bool Choose(const FAABuildMenuLayout::FTile* Tile)
	{
		UAABuildToolComponent* Tool = Player.IsValid() ? Player->GetBuildTool() : nullptr;
		if (Tile == nullptr || Tool == nullptr)
		{
			return false;
		}
		if (Tile->Type == EAAPieceType::Count)
		{
			Tool->SelectRemove();
		}
		else
		{
			Tool->SelectPiece(Tile->Type);
		}
		Player->GetWindows().Close();
		return true;
	}

	const UAAEconomySubsystem* GetEconomy() const { return Player->GetWorld()->GetSubsystem<UAAEconomySubsystem>(); }

	/** The name of the window, and what there is to build with: in the nearest store that has any of it. */
	void DrawTitle(FAAHudPainter& Painter) const
	{
		const double Left = Layout.Headings[0].At.X;
		const double Right = Layout.Panel.Max.X - (Left - Layout.Panel.Min.X);
		const double Top = Layout.Panel.Min.Y + 20.0;
		const double Wide = Painter.Text(Left, Top, NSLOCTEXT("AboveAmbient", "Menu_Title", "Build"), 30.0, FAAHudPainter::Ink(), EAAAlign::Left, true);

		const UWorld* World = Player->GetWorld();
		const UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
		const UAABuildSubsystem* Pieces = World->GetSubsystem<UAABuildSubsystem>();
		const FVector Here = PlayerPlace(*Player);
		const TArray<int32> Stores = GetEconomy()->StoresNear(Here);
		FText Text = Stores.Num() == 0 ? NSLOCTEXT("AboveAmbient", "Pay_NoStore", "No store within 40 m")
			: Stores.Num() == 1 ? NSLOCTEXT("AboveAmbient", "Menu_StoreEmpty", "Nothing to build with in the store")
			: NSLOCTEXT("AboveAmbient", "Menu_StoresEmpty", "Nothing to build with in the stores");
		for (const int32 StoreId : Stores)
		{
			FAAGoods Goods;
			Heat->GetStoreGoods(StoreId, Goods);
			Goods = BuildingGoods(Goods).Whole();
			const FAAPiece* Store = Pieces->FindPiece(StoreId);
			if (Store && !Goods.IsEmpty())
			{
				const int32 Metres = FMath::RoundToInt32(FVector::Dist2D(UAAEconomySubsystem::FootprintMiddle(*Store), Here));
				Text = FText::Format(NSLOCTEXT("AboveAmbient", "Menu_Store", "Store, {0} m away: {1}"), Metres, Goods.ToText());
				break;
			}
		}
		Painter.TextIn(Right, Top + 10.0, Right - Left - Wide - 40.0, Text, 20.0, Stores.Num() > 0 ? FAAHudPainter::Ink() : FAAHudPainter::Hot(), EAAAlign::Right);
	}

	void DrawPiece(FAAHudPainter& Painter, const FAABuildMenuLayout::FTile& Tile) const
	{
		const double Left = Tile.Picture.Min.X;
		const double Right = Tile.Picture.Max.X;
		const double Top = Tile.Box.Min.Y;
		const double KeyWide = Painter.KeyCap(Left, Top + 13.0, Tile.Key.GetDisplayName(false), 19.0);
		Painter.TextIn(Right, Top + 15.0, Right - Left - KeyWide - 10.0, SizeText(Tile.Type, Layout.bNarrow), 16.0, FAAHudPainter::Dim(), EAAAlign::Right);
		AABuildPictures::Draw(Painter, Tile.Type, Tile.Picture);
		DrawWords(Painter, Tile, Tile.Picture.Max.Y + FAABuildMenuLayout::WordsBelow);
	}

	/** What stands below the picture, from this height on. Returns where it ends. */
	double DrawWords(FAAHudPainter& Painter, const FAABuildMenuLayout::FTile& Tile, double Y) const
	{
		const double Left = Tile.Picture.Min.X;
		const double Wide = Tile.Picture.GetSize().X;
		Y += Painter.Paragraph(Left, Y, Wide, AABuild::DisplayName(Tile.Type), 20.0, FAAHudPainter::Ink(), true);
		if (AABuild::IsMachine(Tile.Type) && !Layout.bNarrow)
		{
			Y += Painter.Paragraph(Left, Y, Wide, MakesText(Tile.Type), 16.0, FAAHudPainter::Ink());
			for (const FText& Line : KindLinesOf(Tile.Type))
			{
				Y += Painter.Paragraph(Left, Y, Wide, Line, 16.0, FAAHudPainter::Dim());
			}
			Y += 3.0;
		}
		else if (const FText Use = UseText(Tile.Type); !Use.IsEmpty())
		{
			Y += Painter.Paragraph(Left, Y, Wide, Use, 16.0, FAAHudPainter::Dim()) + 3.0;
		}
		// What it costs: a crate, or goods, and what of them is not there.
		const UAAEconomySubsystem* Economy = GetEconomy();
		const int32 Crates = Economy->GetCrates(Tile.Type);
		if (AABuild::IsMachine(Tile.Type))
		{
			Painter.TextIn(Left, Y, Wide, CratesText(Crates), 18.0, Crates > 0 ? FAAHudPainter::Good() : FAAHudPainter::Dim());
			Y += FAAHudPainter::LineHeight(18.0);
		}
		const FAAPayment Payment = Economy->PlanPayment(Tile.Type, PlayerPlace(*Player));
		const FText Price = GoodsText(UAAEconomySubsystem::PriceOf(Tile.Type));
		const FText Missing = GoodsText(Payment.Missing);
		if (!Missing.EqualTo(Price))  // where all of it is missing it is said once
		{
			Y += Painter.Paragraph(Left, Y, Wide, Crates > 0 ? FText::Format(NSLOCTEXT("AboveAmbient", "Menu_AfterCrates", "then {0}"), Price) : Price,
				18.0, Crates > 0 ? FAAHudPainter::Dim() : FAAHudPainter::Ink());
		}
		if (!Missing.IsEmpty())
		{
			Y += Painter.Paragraph(Left, Y, Wide, FText::Format(NSLOCTEXT("AboveAmbient", "Pay_Missing", "{0} missing"), Missing), 18.0, FAAHudPainter::Hot());
		}
		return Y;
	}

	/** What a machine gives, needs and bears: by the data, and from the cold that is outside now. */
	TArray<FText> KindLinesOf(EAAPieceType Type) const
	{
		const UWorld& World = *Player->GetWorld();
		const UAAHeatBridgeSubsystem* Heat = World.GetSubsystem<UAAHeatBridgeSubsystem>();
		return AAPanels::KindLines(Type, AAPanels::RecipesOf(World, Type), AAPanels::FireOf(World, Type), AAPanels::LimitsOf(World, Type), Heat ? Heat->GetAmbientCelsius() : 0.0);
	}

	void DrawRemove(FAAHudPainter& Painter, const FAABuildMenuLayout::FTile& Tile, const FAABuildMenuLayout::FTile* Hovered) const
	{
		const double Left = Tile.Box.Min.X + 12.0;
		const double Y = Tile.Box.Min.Y + 11.0;
		double X = Left + Painter.KeyCap(Left, Y, Tile.Key.GetDisplayName(false), 19.0) + 14.0;
		X += Painter.Text(X, Y - 1.0, NSLOCTEXT("AboveAmbient", "Menu_Remove", "Remove"), 20.0, FAAHudPainter::Ink(), EAAAlign::Left, true) + 14.0;
		Painter.TextIn(X, Y + 2.0, Tile.Box.Max.X - 12.0 - X, NSLOCTEXT("AboveAmbient", "Menu_RemoveUse", "gives back what you paid for it"), 17.0, FAAHudPainter::Dim());

		const double Right = Layout.Panel.Max.X - (Tile.Box.Min.X - Layout.Panel.Min.X);
		if (Layout.bNarrow && Hovered && AABuild::IsMachine(Hovered->Type))
		{
			// The tiles of a narrow screen have no room for all of it: here for the one under the pointer.
			TArray<FText> Words = KindLinesOf(Hovered->Type);
			Words.Insert(MakesText(Hovered->Type), 0);
			Painter.Paragraph(Tile.Box.Max.X + 30.0, Tile.Box.Min.Y + 1.0, Right - Tile.Box.Max.X - 30.0, FText::Join(FText::FromString(TEXT(", ")), Words), 16.0, FAAHudPainter::Ink());
			return;
		}

		// Beside it: how the menu works.
		Painter.TextIn(Right, Y + 1.0, Right - Tile.Box.Max.X - 30.0,
			NSLOCTEXT("AboveAmbient", "Menu_Help", "Click a tile or press its key to take a piece into the hand. B closes the menu."), 17.0, FAAHudPainter::Dim(), EAAAlign::Right);
	}

	TWeakObjectPtr<AAAPlayerController> Player;
	FAABuildMenuLayout Layout;
	/** How high the words of the two rows have been since the menu was opened, on a screen of this width. */
	double WordsTall[2] = { 0.0, 0.0 };
	double MeasuredWide = 0.0;
};
}

const FAABuildMenuLayout* AABuildMenu::GetOpenLayout(const FAAWindows& Windows)
{
	return Windows.IsOpen(TEXT("Build")) ? &static_cast<const AABuildMenuParts::FAABuildMenu*>(Windows.Get())->GetLayout() : nullptr;
}

TSharedRef<FAAHudWindow> AAGameWindows::MakeBuildMenu(AAAPlayerController& Player)
{
	return MakeShared<AABuildMenuParts::FAABuildMenu>(Player);
}

// ---------------------------------------------------------------------------------------------
// The line at the bottom
// ---------------------------------------------------------------------------------------------

namespace AAToolLine
{
	/** Words and keys side by side. */
	struct FBit
	{
		FText Text;
		FLinearColor Color;
		bool bBold = false;
		bool bKey = false;
		/** Space behind it. */
		double After = 8.0;
	};
	using FRow = TArray<FBit>;

	double Width(const FAAHudPainter& Painter, const FRow& Row, double Size)
	{
		double Wide = 0.0;
		for (int32 Index = 0; Index < Row.Num(); ++Index)
		{
			const FBit& Bit = Row[Index];
			Wide += Bit.bKey ? Painter.KeyCapWidth(Bit.Text, Size) : Painter.Measure(Bit.Text, Size, Bit.bBold).X;
			Wide += Index + 1 < Row.Num() ? Bit.After : 0.0;
		}
		return Wide;
	}

	void Draw(FAAHudPainter& Painter, const FRow& Row, double Size, double X, double Y)
	{
		for (const FBit& Bit : Row)
		{
			X += Bit.bKey ? Painter.KeyCap(X, Y, Bit.Text, Size) : Painter.Text(X, Y, Bit.Text, Size, Bit.Color, EAAAlign::Left, Bit.bBold);
			X += Bit.After;
		}
	}

	/** The same words in as many rows as it takes: none wider than this, and what is too long for a row of its own goes on in the next. */
	TArray<FRow> Break(const FAAHudPainter& Painter, const FRow& Row, double Size, double MostWide)
	{
		TArray<FRow> Rows;
		Rows.AddDefaulted();
		auto Fits = [&](const FBit& Bit)
		{
			FRow Longer = Rows.Last();
			Longer.Add(Bit);
			return Width(Painter, Longer, Size) <= MostWide;
		};
		for (const FBit& Bit : Row)
		{
			if (Fits(Bit) || Width(Painter, { Bit }, Size) <= MostWide)
			{
				if (!Fits(Bit))
				{
					Rows.AddDefaulted();
				}
				Rows.Last().Add(Bit);
				continue;
			}
			TArray<FString> Words;
			Bit.Text.ToString().ParseIntoArray(Words, TEXT(" "));
			FBit Part = Bit;
			Part.Text = FText::GetEmpty();
			for (const FString& Word : Words)
			{
				FBit Longer = Part;
				Longer.Text = FText::FromString(Part.Text.IsEmpty() ? Word : Part.Text.ToString() + TEXT(" ") + Word);
				if (Fits(Longer) || (Part.Text.IsEmpty() && Rows.Last().Num() == 0))
				{
					Part = Longer;
					continue;
				}
				if (!Part.Text.IsEmpty())
				{
					Rows.Last().Add(Part);
				}
				Rows.AddDefaulted();
				Part.Text = FText::FromString(Word);
			}
			Rows.Last().Add(Part);
		}
		return Rows;
	}

	void AddKey(FRow& Row, const FText& Key, const FText& Does)
	{
		Row.Add({ Key, FAAHudPainter::Ink(), true, true, 7.0 });
		Row.Add({ Does, FAAHudPainter::Dim(), false, false, 22.0 });
	}

	/** What it costs, each good with what the store has of it: "48 of 1,000 kg timber"; in red "27 bricks (6 there)". Then what comes back. */
	void AddCost(FRow& Row, const UWorld* World, const FAAPayment& Payment, EAAPieceType Type)
	{
		if (Payment.bFromCrate)
		{
			Row.Add({ AABuildMenuParts::CratesText(World->GetSubsystem<UAAEconomySubsystem>()->GetCrates(Type)), FAAHudPainter::Good() });
			return;
		}
		const UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
		for (const FAAGoodsLine& Line : Payment.Price.Lines)
		{
			const double Asked = Line.Quantity;
			if (Payment.StoreId == 0)
			{
				Row.Add({ AAGoods::AmountText(Line.Item, Asked), FAAHudPainter::Ink(), false, false, 18.0 });
				continue;
			}
			const double There = Heat->CountGoods(Payment.StoreId, Line.Item);
			if (There < Asked - AAGoods::Tolerance)
			{
				Row.Add({ FText::Format(NSLOCTEXT("AboveAmbient", "Tool_OnlyThere", "{0} ({1} there)"), AAGoods::AmountText(Line.Item, Asked),
					FText::AsNumber(FMath::FloorToInt32(There + AAGoods::Tolerance))), FAAHudPainter::Hot(), false, false, 18.0 });
			}
			else
			{
				Row.Add({ AAGoods::AmountOfText(Line.Item, Asked, There), FAAHudPainter::Ink(), false, false, 18.0 });
			}
		}
		if (!Payment.GivenBack.IsEmpty())
		{
			Row.Add({ FText::Format(NSLOCTEXT("AboveAmbient", "Tool_GivesBack", "gives back {0}"), Payment.GivenBack.ToText()), FAAHudPainter::Good() });
		}
	}

	/** The seven slots with their keys: there, but quiet. */
	void DrawSlots(FAAHudPainter& Painter, const UAABuildToolComponent& Tool, double Y)
	{
		const FText Names[] = {
			NSLOCTEXT("AboveAmbient", "Slot_Foundation", "Foundation"), NSLOCTEXT("AboveAmbient", "Slot_Wall", "Wall"), NSLOCTEXT("AboveAmbient", "Slot_Door", "Door"),
			NSLOCTEXT("AboveAmbient", "Slot_Roof", "Roof"), NSLOCTEXT("AboveAmbient", "Slot_Stove", "Stove"), NSLOCTEXT("AboveAmbient", "Slot_Bloomery", "Bloomery"),
			NSLOCTEXT("AboveAmbient", "Slot_Remove", "Remove"), NSLOCTEXT("AboveAmbient", "Slot_All", "All pieces") };
		constexpr int32 Count = UE_ARRAY_COUNT(Names);
		static_assert(Count == UAABuildToolComponent::NumSlots + 1);
		constexpr double Size = 17.0;
		constexpr double KeySize = 24.0;
		constexpr double Between = 24.0;
		double Wide = (Count - 1) * Between;
		for (const FText& Name : Names)
		{
			Wide += KeySize + 7.0 + Painter.Measure(Name, Size).X;
		}
		double X = (Painter.Width() - Wide) * 0.5;
		Painter.Box(X - 16.0, Y - 6.0, Wide + 32.0, KeySize + 12.0, FAAHudPainter::Shade());
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const bool bChosen = Tool.GetSlot() == Index + 1;
			const FLinearColor Color = bChosen ? FAAHudPainter::Accent() : FAAHudPainter::Fade(FAAHudPainter::Ink(), 0.78);
			Painter.Frame(X, Y, KeySize, KeySize, bChosen ? 2.0 : 1.0, bChosen ? Color : FAAHudPainter::Fade(Color, 0.7));
			Painter.Text(X + KeySize * 0.5, Y + 2.0, Index < UAABuildToolComponent::NumSlots ? FText::AsNumber(Index + 1) : EKeys::B.GetDisplayName(false), Size, Color, EAAAlign::Center, bChosen);
			X += KeySize + 7.0;
			X += Painter.Text(X, Y + 2.0, Names[Index], Size, Color) + Between;
		}
	}

	/** What is in the hand: its name, what it costs or gives back, its keys, and above them in red why it can't be placed, or what a removal opens. Returns its box. */
	FBox2D DrawHand(FAAHudPainter& Painter, const UAABuildToolComponent& Tool, const UWorld* World, double Bottom)
	{
		FRow Main;
		FRow Keys;
		if (Tool.IsRemoving())
		{
			const UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
			const FAAPiece* Target = Build->FindPiece(Tool.GetRemoveTargetId());
			const FAARefund& Refund = Tool.GetRefund();
			Main.Add({ NSLOCTEXT("AboveAmbient", "Menu_Remove", "Remove"), FAAHudPainter::Ink(), true, false, 18.0 });
			if (Target == nullptr)
			{
				Main.Add({ NSLOCTEXT("AboveAmbient", "Tool_NoTarget", "no piece under the crosshair"), FAAHudPainter::Dim() });
			}
			else
			{
				Main.Add({ AABuild::DisplayName(Target->Type), FAAHudPainter::Ink(), false, false, 18.0 });
				if (Refund.bPossible)
				{
					Main.Add({ Refund.bToCrate ? NSLOCTEXT("AboveAmbient", "Tool_ToCrate", "goes back into its crate")
						: Refund.Paid.IsEmpty() ? NSLOCTEXT("AboveAmbient", "Tool_NothingBack", "gives nothing back")
						: FText::Format(NSLOCTEXT("AboveAmbient", "Tool_GivesBack", "gives back {0}"), Refund.Paid.ToText()),
						Refund.bToCrate || !Refund.Paid.IsEmpty() ? FAAHudPainter::Good() : FAAHudPainter::Dim(), false, false, 18.0 });
					if (const FText Inside = Refund.Inside.ToText(); !Inside.IsEmpty())
					{
						Main.Add({ FText::Format(NSLOCTEXT("AboveAmbient", "Tool_Inside", "and from inside {0}"), Inside), FAAHudPainter::Good() });
					}
					AddKey(Keys, NSLOCTEXT("AboveAmbient", "Key_Click", "Click"), NSLOCTEXT("AboveAmbient", "Tool_Removes", "removes it"));
				}
			}
		}
		else
		{
			const EAAPieceType Type = Tool.GetSelected();
			const int32 More = Tool.GetRow().Num();
			Main.Add({ More > 0 ? FText::Format(NSLOCTEXT("AboveAmbient", "Tool_More", "{0} more: {1}"), More, AABuild::DisplayName(Type)) : AABuild::DisplayName(Type),
				FAAHudPainter::Ink(), true, false, 18.0 });
			if (!Tool.GetRemark().IsEmpty())
			{
				Main.Add({ Tool.GetRemark(), Tool.IsRemarkIdle() ? FAAHudPainter::Dim() : FAAHudPainter::Accent(), false, false, 18.0 });
			}
			AddCost(Main, World, Tool.GetCost(), Type);
			if (More > 0)
			{
				Keys.Add({ More == 1 ? NSLOCTEXT("AboveAmbient", "Tool_LetGoOne", "Letting go of the button builds it") : NSLOCTEXT("AboveAmbient", "Tool_LetGo", "Letting go of the button builds them"),
					FAAHudPainter::Dim(), false, false, 22.0 });
			}
			else
			{
				AddKey(Keys, NSLOCTEXT("AboveAmbient", "Key_Click", "Click"), NSLOCTEXT("AboveAmbient", "Tool_Places", "places one"));
				if (UAABuildToolComponent::GoesInRows(Type))
				{
					AddKey(Keys, NSLOCTEXT("AboveAmbient", "Key_Hold", "Hold"), NSLOCTEXT("AboveAmbient", "Tool_Row", "and move: a row"));
				}
				if (Tool.CanTurn())
				{
					// The arrow at its front looks as if something hung on it.
					AddKey(Keys, EKeys::R.GetDisplayName(false), AABuild::IsMachine(Type) || Type == EAAPieceType::Store
						? NSLOCTEXT("AboveAmbient", "Tool_TurnsAnyWay", "turns it: it works facing any way") : NSLOCTEXT("AboveAmbient", "Tool_Turns", "turns it"));
				}
			}
		}
		AddKey(Keys, EKeys::Q.GetDisplayName(false), NSLOCTEXT("AboveAmbient", "Tool_PutsAway", "puts it away"));
		FRow Reason;
		if (!Tool.GetBlockedReason().IsEmpty() && !Tool.IsOnLastPlaced())
		{
			Reason.Add({ FText::FromString(Tool.GetBlockedReason()), FAAHudPainter::Hot(), true });
		}
		else if (Tool.IsRemoving() && !Tool.GetRemark().IsEmpty())
		{
			Reason.Add({ Tool.GetRemark(), FAAHudPainter::Accent(), true });
		}

		constexpr double MainSize = 21.0;
		constexpr double KeysSize = 18.0;
		constexpr double RowTall = 34.0;
		// A store that is taken down lists all that was in it.
		const double MostWide = FMath::Min(Painter.Width() - 40.0, 1400.0) - 44.0;
		TArray<FRow> Rows;
		if (Reason.Num() > 0)
		{
			Rows = Break(Painter, Reason, MainSize, MostWide);
		}
		Rows.Append(Break(Painter, Main, MainSize, MostWide));
		double Wide = Width(Painter, Keys, KeysSize);
		for (const FRow& Row : Rows)
		{
			Wide = FMath::Max(Wide, Width(Painter, Row, MainSize));
		}
		Wide += 44.0;
		const double Tall = 80.0 + (Rows.Num() - 1) * RowTall;
		const double Middle = Painter.Width() * 0.5;
		double Y = Bottom - Tall;
		const FBox2D Area(FVector2D(Middle - Wide * 0.5, Y), FVector2D(Middle + Wide * 0.5, Bottom));
		Painter.Box(Area.Min.X, Y, Wide, Tall, FAAHudPainter::Panel());
		Y += 11.0;
		for (const FRow& Row : Rows)
		{
			Draw(Painter, Row, MainSize, Middle - Width(Painter, Row, MainSize) * 0.5, Y);
			Y += RowTall;
		}
		Draw(Painter, Keys, KeysSize, Middle - Width(Painter, Keys, KeysSize) * 0.5, Y + 2.0);
		return Area;
	}
}

void AAGameWindows::DrawToolLine(AAAPlayerController& Player, FAAHudPainter& Painter)
{
	const UAABuildToolComponent* Tool = Player.GetBuildTool();
	if (Tool == nullptr || Player.GetWindows().IsOpen(TEXT("Build")) || Player.GetWindows().IsOpen(TEXT("Board")))
	{
		return;  // the menu shows all of it, and the notice board reaches down here
	}
	constexpr double SlotsTop = 1036.0;
	AAToolLine::DrawSlots(Painter, *Tool, SlotsTop);
	if (Tool->IsAway() || Player.GetWindows().IsOpen())
	{
		return;  // a click belongs to the open window: it neither places nor removes anything now
	}
	const FBox2D Hand = AAToolLine::DrawHand(Painter, *Tool, Player.GetWorld(), SlotsTop - 16.0);

	// The word at the arrow that points out of a machine's front, unless it would lie over the lines above.
	FVector Mark;
	FVector2D At;
	if (Tool->GetFrontMark(Mark) && Painter.Project(Mark, At))
	{
		const FText Front = NSLOCTEXT("AboveAmbient", "Tool_Front", "front");
		const FVector2D Size = Painter.Measure(Front, 18.0);
		const FBox2D Plate(FVector2D(At.X - Size.X * 0.5 - 7.0, At.Y - 13.0), FVector2D(At.X + Size.X * 0.5 + 7.0, At.Y + 14.0));
		if (!Plate.Intersect(Hand) && Plate.Max.Y < Hand.Max.Y)
		{
			Painter.Box(Plate.Min.X, Plate.Min.Y, Plate.GetSize().X, Plate.GetSize().Y, FAAHudPainter::Fade(FAAHudPainter::Panel(), 0.7));
			Painter.Text(At.X, At.Y - 11.0, Front, 18.0, FAAHudPainter::Ink(), EAAAlign::Center);
		}
	}
}
