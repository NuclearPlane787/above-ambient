#include "AABuildToolComponent.h"

#include "AABuildSubsystem.h"
#include "AAEconomySubsystem.h"
#include "AAGameSettings.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAMachineModels.h"
#include "AAPanels.h"
#include "AAPieceRenderer.h"
#include "AAPlayerCharacter.h"
#include "AAPlayerController.h"
#include "Algo/Count.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

// Snapping. Everything here is in grid metres and looks only at the placed pieces, so that it can be tested
// without a player.
namespace AAPlacing
{
	/** How close to a foundation's footprint the crosshair must be for a wall or a roof to take it. */
	constexpr double EdgeSnapReach = 0.5;
	/** The same for a wall where the edge has none yet. */
	constexpr double WallSnapReach = 1.5;
	/** How far past a place where a foundation joins another one the crosshair may be and still mean it. */
	constexpr double FloorSnapReach = 1.5;
	/** The surface of a machine's model may lie this far above its cells: a flue, the head of a lift. */
	constexpr double ModelOverhead = 1.2;
	/** A hit counts as "on top" if its normal is steeper than this. */
	constexpr double TopNormal = 0.7;

	using FPieces = TArray<FAAPiece>;

	bool SamePlace(const FAAPiece& A, const FAAPiece& B)
	{
		return A.Type == B.Type && A.Origin == B.Origin && A.Rotation == B.Rotation;
	}

	/** Has a front, and is turned by R: a machine or a store. */
	bool HasFront(EAAPieceType Type)
	{
		return AABuild::IsMachine(Type) || Type == EAAPieceType::Store;
	}

	/** Distance in the ground plane from a point to the footprint of a foundation or roof; 0 inside it. */
	double DistanceToSlab(const FAAPiece& Slab, const FVector& P)
	{
		const double DX = FMath::Max3(Slab.Origin.X - P.X, 0.0, P.X - (Slab.Origin.X + AABuild::FoundationSize));
		const double DY = FMath::Max3(Slab.Origin.Y - P.Y, 0.0, P.Y - (Slab.Origin.Y + AABuild::FoundationSize));
		return FMath::Sqrt(DX * DX + DY * DY);
	}

	/** Metres between two foundations on one level: 0 if they touch along an edge or at a corner, less than 0 if one lies in the other. A great many for anything else. */
	int32 FloorsApart(const FAAPiece& A, const FAAPiece& B)
	{
		return A.Type == EAAPieceType::Foundation && B.Type == EAAPieceType::Foundation && A.Origin.Z == B.Origin.Z
			? FMath::Max(FMath::Abs(A.Origin.X - B.Origin.X), FMath::Abs(A.Origin.Y - B.Origin.Y)) - AABuild::FoundationSize : MAX_int32;
	}

	/** The edge of a foundation or roof that one means by a point in the ground plane: inside it the nearest, beside it the one before which it lies. */
	uint8 EdgeAt(const FAAPiece& Slab, const FVector& P)
	{
		// How far the point is beyond each edge; negative on the slab's side of it.
		const FVector Far = FVector(Slab.Origin) + FVector(AABuild::FoundationSize);
		const double Beyond[4] = { P.X - Far.X, P.Y - Far.Y, Slab.Origin.X - P.X, Slab.Origin.Y - P.Y };
		uint8 Best = 0;
		for (uint8 Edge = 1; Edge < 4; ++Edge)
		{
			Best = Beyond[Edge] > Beyond[Best] ? Edge : Best;
		}
		return Best;
	}

	/** The foundation, or with bRoofs also the roof, of a level that is nearest to a point and no farther than Reach. */
	const FAAPiece* FindSlab(const FPieces& Pieces, const FVector& P, int32 Level, double Reach, bool bRoofs = false)
	{
		const FAAPiece* Best = nullptr;
		double BestDistance = Reach;
		for (const FAAPiece& Piece : Pieces)
		{
			if (Piece.Origin.Z != Level || !(Piece.Type == EAAPieceType::Foundation || (bRoofs && AABuild::IsRoof(Piece.Type))))
			{
				continue;
			}
			const double Distance = DistanceToSlab(Piece, P);
			if (Distance < BestDistance || (Distance <= BestDistance && Best == nullptr))
			{
				BestDistance = Distance;
				Best = &Piece;
			}
		}
		return Best;
	}

	/** The level of the foundation beneath a point; 0, the ground, if there is none. */
	int32 FloorBeneath(const FPieces& Pieces, const FVector& P)
	{
		int32 Level = 0;
		for (const FAAPiece& Piece : Pieces)
		{
			if (Piece.Type == EAAPieceType::Foundation && Piece.Origin.Z <= P.Z && DistanceToSlab(Piece, P) <= 0.0)
			{
				Level = FMath::Max(Level, Piece.Origin.Z);
			}
		}
		return Level;
	}

	/** The wall on one edge of a foundation or roof, facing outwards. The edges are numbered as Rotation: 0 = +X, 1 = +Y, 2 = -X, 3 = -Y. */
	FAAPiece WallOnEdge(EAAPieceType Type, const FIntVector& Slab, uint8 Edge)
	{
		const int32 F = AABuild::FoundationSize;
		return FAAPiece(Type, Slab + FIntVector(Edge == 0 ? F : 0, Edge == 1 ? F : 0, 0), Edge);
	}

	/** Whether a wall stands, at least in part, where another one would. Which way they face does not matter. */
	bool CoversWall(const FAAPiece& Wall, const FAAPiece& Place)
	{
		if (!AABuild::IsWall(Wall.Type) || (Wall.Rotation & 1) != (Place.Rotation & 1) || Wall.Origin.Z != Place.Origin.Z)
		{
			return false;
		}
		const int32 Across = Wall.Rotation & 1;
		return Wall.Origin[Across] == Place.Origin[Across] && FMath::Abs(Wall.Origin[1 - Across] - Place.Origin[1 - Across]) < AABuild::WallWidth;
	}

	/**
	 * The height of a roof over a foundation: where the walls around it end, each with what is stacked on it.
	 * If they end at different heights, the one that most have, of two the lower. Without a wall it is the
	 * height of a roof beside it, else that of one wall.
	 */
	int32 RoofHeight(const FPieces& Pieces, const FAAPiece& Foundation)
	{
		TArray<int32, TInlineAllocator<4>> Tops;
		for (uint8 Edge = 0; Edge < 4; ++Edge)
		{
			FAAPiece Place = WallOnEdge(EAAPieceType::Wall, Foundation.Origin, Edge);
			while (Pieces.ContainsByPredicate([&Place](const FAAPiece& Piece) { return CoversWall(Piece, Place); }))
			{
				Place.Origin.Z += AABuild::WallHeight;
			}
			if (Place.Origin.Z > Foundation.Origin.Z)
			{
				Tops.Add(Place.Origin.Z);
			}
		}
		Tops.Sort();
		int32 Best = 0;
		int32 BestCount = 0;
		for (const int32 Top : Tops)
		{
			const int32 Count = Algo::Count(Tops, Top);
			if (Count > BestCount)
			{
				Best = Top;
				BestCount = Count;
			}
		}
		if (BestCount > 0)
		{
			return Best;
		}
		for (const FAAPiece& Piece : Pieces)
		{
			const int32 DX = FMath::Abs(Piece.Origin.X - Foundation.Origin.X);
			const int32 DY = FMath::Abs(Piece.Origin.Y - Foundation.Origin.Y);
			if (AABuild::IsRoof(Piece.Type) && Piece.Origin.Z > Foundation.Origin.Z && DX + DY <= AABuild::FoundationSize)
			{
				return Piece.Origin.Z;
			}
		}
		return Foundation.Origin.Z + AABuild::WallHeight;
	}

	/** The side of a machine's cells through which a ray comes to it. Its surface itself looks every way. */
	FVector SideLookedAt(const FAAPiece& Machine, const FVector& From, const FVector& Along)
	{
		const FAAGridBox Cells = AABuild::GetCells(Machine);
		const FBox Box(FVector(Cells.Min), FVector(Cells.Max) + FVector(0.0, 0.0, ModelOverhead));
		// The last of the near sides that it passes. From inside, that is the one at his back: then where he looks counts.
		int32 Axis = 2;
		double Last = 0.0;
		for (int32 Each = 0; Each < 3; ++Each)
		{
			const double Way = Along[Each];
			const double T = FMath::Abs(Way) < 1.0e-9 ? -1.0 : ((Way > 0.0 ? Box.Min : Box.Max)[Each] - From[Each]) / Way;
			if (T > Last)
			{
				Last = T;
				Axis = Each;
			}
		}
		if (Last <= 0.0)
		{
			Axis = FMath::Abs(Along.X) >= FMath::Abs(Along.Y) ? 0 : 1;
		}
		FVector Side = FVector::ZeroVector;
		Side[Axis] = Along[Axis] > 0.0 ? -1.0 : 1.0;
		return Side;
	}

	/** The placed piece whose surface is at a point, or null. */
	const FAAPiece* PieceAt(const FPieces& Pieces, const FVector& Surface)
	{
		constexpr double Near = 8.0;  // no piece reaches farther than this from its origin
		TArray<FAAPiecePart> Parts;
		const FAAPiece* InCells = nullptr;
		for (const FAAPiece& Piece : Pieces)
		{
			if (FMath::Abs(Piece.Origin.X - Surface.X) > Near || FMath::Abs(Piece.Origin.Y - Surface.Y) > Near)
			{
				continue;
			}
			AABuild::GetParts(Piece, Parts);
			for (const FAAPiecePart& Part : Parts)
			{
				if (FBox(Part.Min, Part.Max).ExpandBy(0.03).IsInsideOrOn(Surface))
				{
					return &Piece;
				}
			}
			// A machine is drawn by its model, whose surface may be anywhere in its cells.
			if (HasFront(Piece.Type) && InCells == nullptr)
			{
				const FAAGridBox Cells = AABuild::GetCells(Piece);
				if (FBox(FVector(Cells.Min), FVector(Cells.Max) + FVector(0.0, 0.0, ModelOverhead)).ExpandBy(0.03).IsInsideOrOn(Surface))
				{
					InCells = &Piece;
				}
			}
		}
		return InCells;
	}

	/** Whether two pieces of a kind take the same place. Which way a wall faces does not matter. */
	bool IsInPlaceOf(const FAAPiece& A, const FAAPiece& B)
	{
		return A.Type == B.Type && A.Origin == B.Origin && (A.Rotation & 1) == (B.Rotation & 1);
	}

	/** Whether somebody still looks the same way from the same place, but for what a hand trembles. */
	bool IsSameView(const FRay& A, const FRay& B)
	{
		return FVector::Dist(A.Origin, B.Origin) < 25.0 && (A.Direction | B.Direction) > FMath::Cos(FMath::DegreesToRadians(2.0));
	}

	/** The level (grid z) on which something stands that is aimed at this surface. P is a centimetre in front of it. */
	int32 LevelAt(const FPieces& Pieces, const FAAPiece* Under, const FVector& P, const FVector& Normal)
	{
		const bool bOnTop = Normal.Z > TopNormal;
		if (Under == nullptr)
		{
			return FMath::Max(0, bOnTop ? FMath::RoundToInt32(P.Z) : FMath::FloorToInt32(P.Z));
		}
		if (AABuild::IsRoof(Under->Type) && !bOnTop)
		{
			return FloorBeneath(Pieces, P);  // looked at from the room below
		}
		if (AABuild::IsWall(Under->Type) && bOnTop)
		{
			return Under->Origin.Z + AABuild::WallHeight;
		}
		return Under->Origin.Z;
	}

	/** Where what was hit ends on the grid, on the side that was hit. */
	int32 SideOf(const FAAPiece* Under, int32 Axis, bool bHighSide, double Surface)
	{
		if (Under && HasFront(Under->Type))
		{
			const FAAGridBox Cells = AABuild::GetCells(*Under);
			return bHighSide ? Cells.Max[Axis] : Cells.Min[Axis];
		}
		if (Under && AABuild::IsWall(Under->Type) && AABuild::WallAlong(Under->Rotation)[Axis] == 0)
		{
			return Under->Origin[Axis];  // a wall is thick, but what stands against it stands at its plane
		}
		return bHighSide ? FMath::FloorToInt32(Surface + 0.01) : FMath::CeilToInt32(Surface - 0.01);
	}

	bool PlaceFoundation(const FPieces& Pieces, const FVector& P, int32 Level, FAAPiece& Out)
	{
		const int32 F = AABuild::FoundationSize;
		Out.Origin = FIntVector(FMath::RoundToInt32(P.X - F * 0.5), FMath::RoundToInt32(P.Y - F * 0.5), Level);
		double Nearest = F;
		for (const FAAPiece& Next : Pieces)
		{
			// In the 4 m squares of the nearest foundation, if the crosshair is in one of those around it.
			const FVector FromCorner = P - FVector(Next.Origin);
			const double Outside = FMath::Max3(FMath::Max(-FromCorner.X, FromCorner.X - F), FMath::Max(-FromCorner.Y, FromCorner.Y - F), 0.0);
			if (Next.Type == EAAPieceType::Foundation && Next.Origin.Z == Level && Outside < Nearest)
			{
				Nearest = Outside;
				Out.Origin.X = Next.Origin.X + F * FMath::FloorToInt32(FromCorner.X / F);
				Out.Origin.Y = Next.Origin.Y + F * FMath::FloorToInt32(FromCorner.Y / F);
			}
		}
		// A little past those one still means them: the nearest place along the edge of a foundation, else at a corner.
		for (const bool bCorners : { false, true })
		{
			double Best = Nearest < F ? 0.0 : FloorSnapReach;
			for (const FAAPiece& Next : Pieces)
			{
				if (Next.Type != EAAPieceType::Foundation || Next.Origin.Z != Level)
				{
					continue;
				}
				for (int32 Around = 0; Around < 9; ++Around)
				{
					const FIntVector Step(Around % 3 - 1, Around / 3 - 1, 0);
					const FAAPiece Place(EAAPieceType::Foundation, Next.Origin + Step * F);
					const double Distance = DistanceToSlab(Place, P);
					if (Step.X * Step.X + Step.Y * Step.Y == (bCorners ? 2 : 1) && Distance < Best
						&& !Pieces.ContainsByPredicate([&Place](const FAAPiece& Piece) { return FloorsApart(Piece, Place) < 0; }))
					{
						Best = Distance;
						Nearest = 0.0;
						Out.Origin = Place.Origin;
					}
				}
			}
		}
		return true;
	}

	bool PlaceRoof(const FPieces& Pieces, const FAAPiece* Under, const FVector& P, bool bOnTop, FAAPiece& Out)
	{
		const FAAPiece* Foundation = nullptr;
		double Best = EdgeSnapReach;
		for (const FAAPiece& Piece : Pieces)
		{
			if (Piece.Type == EAAPieceType::Foundation && Piece.Origin.Z <= P.Z)
			{
				// The highest of those beneath the crosshair, else the nearest beside it.
				const double Distance = DistanceToSlab(Piece, P);
				if (Distance < Best || (Distance <= Best && (Foundation == nullptr || Piece.Origin.Z > Foundation->Origin.Z)))
				{
					Best = Distance;
					Foundation = &Piece;
				}
			}
		}
		const bool bAtWall = Under && AABuild::IsWall(Under->Type);
		const bool bAtRoof = Under && AABuild::IsRoof(Under->Type);
		if (bAtRoof && !(bOnTop && Foundation))
		{
			Out.Origin = Under->Origin;  // its own place; from above it may be the floor of the storey that is to get one
			return true;
		}
		if (Foundation)
		{
			Out.Origin = FIntVector(Foundation->Origin.X, Foundation->Origin.Y,
				bAtWall && bOnTop ? Under->Origin.Z + AABuild::WallHeight : RoofHeight(Pieces, *Foundation));
			return true;
		}
		if (bAtWall)
		{
			// A wall in the open: behind it, on its top.
			const FIntVector Normal = AABuild::WallNormal(Under->Rotation);
			Out.Origin = Under->Origin + FIntVector(0, 0, AABuild::WallHeight);
			Out.Origin.X -= Normal.X > 0 ? AABuild::FoundationSize : 0;
			Out.Origin.Y -= Normal.Y > 0 ? AABuild::FoundationSize : 0;
			return true;
		}
		return false;
	}

	bool PlaceWall(const FPieces& Pieces, const FAAPiece* Under, const FVector& P, int32 Level, bool bOnTop, FAAPiece& Out)
	{
		if (Under && AABuild::IsWall(Under->Type))
		{
			// On top of a wall: exactly on it. At its side: in its place, where one of another kind gives way. At
			// its narrow end one means the place beside it, if there is a floor.
			const int32 Lengthways = AABuild::WallAlong(Under->Rotation).X != 0 ? 0 : 1;
			const double FromEnd = P[Lengthways] - Under->Origin[Lengthways];
			if (bOnTop || (FromEnd > 0.0 && FromEnd < AABuild::WallWidth) || FindSlab(Pieces, P, Level, EdgeSnapReach, /*bRoofs*/ true) == nullptr)
			{
				Out.Origin = FIntVector(Under->Origin.X, Under->Origin.Y, Level);
				Out.Rotation = Under->Rotation;
				return true;
			}
		}
		// At a foundation, or on a roof: the nearest edge, facing outwards. From the ground a little before it as well,
		// if no wall stands there yet: one a metre before the edge leaves a gap that is easily overlooked.
		if (const FAAPiece* Slab = FindSlab(Pieces, P, Level, WallSnapReach, /*bRoofs*/ true))
		{
			const FAAPiece AtEdge = WallOnEdge(Out.Type, Slab->Origin, EdgeAt(*Slab, P));
			if (DistanceToSlab(*Slab, P) <= EdgeSnapReach || !Pieces.ContainsByPredicate([&AtEdge](const FAAPiece& Piece) { return CoversWall(Piece, AtEdge); }))
			{
				Out = AtEdge;
				return true;
			}
		}
		// Anywhere else: on the nearest grid line (a cell face), centred on the crosshair.
		const double Half = AABuild::WallWidth * 0.5;
		const bool bAlongY = (Out.Rotation & 1) == 0;
		Out.Origin = FIntVector(FMath::RoundToInt32(P.X - (bAlongY ? 0.0 : Half)), FMath::RoundToInt32(P.Y - (bAlongY ? Half : 0.0)), Level);
		return true;
	}

	bool PlaceMachine(const FAAPiece* Under, const FVector& P, const FVector& Normal, int32 Level, FAAPiece& Out)
	{
		FIntVector Size = AABuild::MachineCells(Out.Type);
		if ((Out.Rotation & 1) != 0)
		{
			Swap(Size.X, Size.Y);
		}
		Out.Origin = FIntVector(FMath::RoundToInt32(P.X - Size.X * 0.5), FMath::RoundToInt32(P.Y - Size.Y * 0.5), Level);
		if (FMath::Abs(Normal.Z) < 1.0 - TopNormal)
		{
			// Aimed at something upright: right in front of it, not half inside it.
			const int32 Axis = FMath::Abs(Normal.X) >= FMath::Abs(Normal.Y) ? 0 : 1;
			const bool bHighSide = Normal[Axis] > 0.0;
			const int32 Side = SideOf(Under, Axis, bHighSide, P[Axis] - Normal[Axis] * 0.01);
			Out.Origin[Axis] = bHighSide ? Side : Side - Size[Axis];
		}
		return true;
	}

	/**
	 * A machine that would stand half inside something goes beside it: to the nearest free place that still holds
	 * the point one aims at. So it stands right against a wall, or in a corner, without aiming to the decimetre.
	 * If there is no such place, it stays where it was aimed, and the reason it can't stand there is shown.
	 */
	void MoveClear(const UAABuildSubsystem& Build, const FVector& P, FAAPiece& Piece)
	{
		if (Build.CanPlace(Piece))
		{
			return;
		}
		const FAAPiece Aimed = Piece;
		const FAAGridBox At = AABuild::GetCells(Aimed);
		// Of what is upright, the foot: the point itself may lie a little inside its cells.
		const FVector2D Held(FMath::Clamp(P.X, double(At.Min.X), double(At.Max.X)), FMath::Clamp(P.Y, double(At.Min.Y), double(At.Max.Y)));
		const FVector2D Half((At.Max.X - At.Min.X) * 0.5, (At.Max.Y - At.Min.Y) * 0.5);
		double Nearest = TNumericLimits<double>::Max();
		for (int32 X = -1; X <= 1; ++X)
		{
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				const FVector2D Off = Held - FVector2D(At.Min.X + X, At.Min.Y + Y) - Half;
				FAAPiece Moved = Aimed;
				Moved.Origin += FIntVector(X, Y, 0);
				if (FMath::Abs(Off.X) <= Half.X && FMath::Abs(Off.Y) <= Half.Y && Off.SizeSquared() < Nearest && Build.CanPlace(Moved))
				{
					Nearest = Off.SizeSquared();
					Piece = Moved;
				}
			}
		}
	}

	/** What a machine or store stands on, if that is not the floor alone. On the snow it is in nobody's way (bOutIdle); over the floor's edge it stands where the wall would go. */
	FText GroundText(const FPieces& Pieces, const FAAPiece& Machine, bool& bOutIdle)
	{
		const FAAGridBox Cells = AABuild::GetCells(Machine);
		auto CellsOf = [](const FIntVector& Min, const FIntVector& Max) { return FMath::Max(0, Max.X - Min.X) * FMath::Max(0, Max.Y - Min.Y); };
		int32 OnFloor = 0;
		for (const FAAPiece& Slab : Pieces)
		{
			if (Slab.Type == EAAPieceType::Foundation && Slab.Origin.Z == Machine.Origin.Z)
			{
				const FAAGridBox Floor = AABuild::GetCells(Slab);
				OnFloor += CellsOf(FIntVector(FMath::Max(Cells.Min.X, Floor.Min.X), FMath::Max(Cells.Min.Y, Floor.Min.Y), 0),
					FIntVector(FMath::Min(Cells.Max.X, Floor.Max.X), FMath::Min(Cells.Max.Y, Floor.Max.Y), 0));
			}
		}
		bOutIdle = OnFloor == 0;
		return OnFloor == 0 ? NSLOCTEXT("AboveAmbient", "Tool_OnTheSnow", "on the snow")
			: OnFloor < CellsOf(Cells.Min, Cells.Max) ? NSLOCTEXT("AboveAmbient", "Tool_OverTheEdge", "over the edge of the floor, no wall fits there")
			: FText::GetEmpty();
	}

	/**
	 * How a foundation misses the floor near it. Nothing is said if it has an edge in common with another one, or if two
	 * would fit between. From where one fits between he sees it, and may well want it so (bOutIdle).
	 */
	FText JoinText(const FPieces& Pieces, const FAAPiece& Foundation, bool& bOutIdle)
	{
		int32 Apart = MAX_int32;
		for (const FAAPiece& Next : Pieces)
		{
			const int32 Metres = FloorsApart(Next, Foundation);
			if (Metres == 0 && (FMath::Abs(Next.Origin.X - Foundation.Origin.X) < AABuild::FoundationSize || FMath::Abs(Next.Origin.Y - Foundation.Origin.Y) < AABuild::FoundationSize))
			{
				return FText::GetEmpty();
			}
			Apart = FMath::Min(Apart, Metres);
		}
		bOutIdle = Apart > AABuild::FoundationSize;
		return Apart >= AABuild::FoundationSize * 2 ? FText::GetEmpty()
			: Apart > 0 ? FText::Format(NSLOCTEXT("AboveAmbient", "Tool_NotJoined", "not joined: {0} m from the next floor"), Apart)
			: NSLOCTEXT("AboveAmbient", "Tool_JoinedAtCorner", "joined only at a corner");
	}

	/** A room that is no more than this many degrees warmer than what lies beside it loses nothing worth a word. */
	constexpr double WarmerByDegrees = 5.0;

	/** What happens to a warm room when a wall, a roof or its floor is taken away. Empty if there is none beside the piece. */
	FText OpensText(const UAAHeatBridgeSubsystem& Heat, const FAAPiece& Piece)
	{
		FAARoomView Warm;
		FAARoomView Cold;
		if (!Heat.GetAirsBeside(Piece, Warm, Cold) || Warm.Kind != FAARoomView::EKind::Room || Warm.Celsius - Cold.Celsius < WarmerByDegrees)
		{
			return FText::GetEmpty();
		}
		return Cold.Kind == FAARoomView::EKind::Room
			? FText::Format(NSLOCTEXT("AboveAmbient", "Tool_OpensToRoom", "Opens the room ({0}) to the next one ({1})"), AAPanels::Degrees(Warm.Celsius), AAPanels::Degrees(Cold.Celsius))
			: FText::Format(NSLOCTEXT("AboveAmbient", "Tool_OpensOutside", "Opens the room ({0}) to the outside"), AAPanels::Degrees(Warm.Celsius));
	}

	/** Whether a foundation lies under all of a roof, or at the foot of all of a wall. */
	bool HasFoundation(const FPieces& Pieces, const FAAPiece& Piece)
	{
		return Pieces.ContainsByPredicate([&Piece](const FAAPiece& Slab)
		{
			if (Slab.Type != EAAPieceType::Foundation)
			{
				return false;
			}
			if (AABuild::IsRoof(Piece.Type))
			{
				return Slab.Origin.X == Piece.Origin.X && Slab.Origin.Y == Piece.Origin.Y && Slab.Origin.Z < Piece.Origin.Z;
			}
			for (uint8 Edge = 0; Edge < 4; ++Edge)
			{
				const FAAPiece Wall = WallOnEdge(Piece.Type, Slab.Origin, Edge);
				if (Wall.Origin == Piece.Origin && (Wall.Rotation & 1) == (Piece.Rotation & 1))
				{
					return true;
				}
			}
			return false;
		});
	}

	/**
	 * The first outer edge of a floor without a wall that a ray crosses, no farther than Until, where one on it
	 * would be hit. So a wall can be put up by looking where it will stand, from inside and from outside, without
	 * having to find the floor's edge on the ground.
	 */
	bool FindEdgeOnTheWay(const FPieces& Pieces, EAAPieceType Type, const FVector& From, const FVector& Direction, double Until, FAAPiece& Out)
	{
		bool bFound = false;
		double Best = Until;
		for (const FAAPiece& Slab : Pieces)
		{
			if (Slab.Type != EAAPieceType::Foundation)
			{
				continue;
			}
			for (uint8 Edge = 0; Edge < 4; ++Edge)
			{
				const FAAPiece Wall = WallOnEdge(Type, Slab.Origin, Edge);
				const int32 Across = Edge & 1;
				if (FMath::Abs(Direction[Across]) < 1.0e-9)
				{
					continue;
				}
				const double Distance = (Wall.Origin[Across] - From[Across]) / Direction[Across];
				if (Distance <= 0.0 || Distance >= Best)
				{
					continue;
				}
				const FVector At = From + Direction * Distance;
				const double Along = At[1 - Across] - Wall.Origin[1 - Across];
				const double Up = At.Z - Wall.Origin.Z;
				if (Along < 0.0 || Along >= AABuild::WallWidth || Up < 0.0 || Up > AABuild::WallHeight)
				{
					continue;
				}
				// Not between two foundations: there the floor goes on. Nor where he looks through an open door.
				const FVector Beyond = UAAEconomySubsystem::FootprintMiddle(Wall) + FVector(AABuild::WallNormal(Edge)) * 0.5;
				const FAAPiece* Neighbour = FindSlab(Pieces, Beyond, Slab.Origin.Z, 0.0);
				if (Neighbour == nullptr && !Pieces.ContainsByPredicate([&Wall](const FAAPiece& Piece) { return CoversWall(Piece, Wall); }))
				{
					Best = Distance;
					Out = Wall;
					bFound = true;
				}
			}
		}
		return bFound;
	}

	/** The first foundation over which a ray crosses the height of its roof, no farther than Until: looking up to where the roof will be. */
	bool FindRoofOnTheWay(const FPieces& Pieces, EAAPieceType Type, const FVector& From, const FVector& Direction, double Until, FAAPiece& Out)
	{
		bool bFound = false;
		double Best = Until;
		if (FMath::Abs(Direction.Z) < 1.0e-9)
		{
			return false;
		}
		for (const FAAPiece& Slab : Pieces)
		{
			// Most foundations are nowhere near the ray; only for the others the walls around them are looked up.
			if (Slab.Type != EAAPieceType::Foundation || DistanceToSlab(Slab, From) > Until)
			{
				continue;
			}
			const int32 Height = RoofHeight(Pieces, Slab);
			const double Distance = (Height - From.Z) / Direction.Z;
			if (Distance > 0.0 && Distance < Best && DistanceToSlab(Slab, From + Direction * Distance) <= 0.0)
			{
				Best = Distance;
				Out = FAAPiece(Type, FIntVector(Slab.Origin.X, Slab.Origin.Y, Height));
				bFound = true;
			}
		}
		return bFound;
	}

	/**
	 * Whether any of a roof's place is in the picture and neither a wall nor another roof is before it; doors and
	 * vents count as shut. All in metres. Half is half the picture's width and height at a distance of one metre.
	 */
	bool IsRoofInView(const FPieces& Pieces, const FAAPiece& Roof, const FVector& Eye, const FVector& Direction, const FVector2D& Half)
	{
		TArray<FAAPiecePart> Parts;
		AABuild::GetParts(Roof, Parts);
		FBox Whole(ForceInit);
		for (const FAAPiecePart& Part : Parts)
		{
			Whole += FBox(Part.Min, Part.Max);
		}
		// Only what stands in the box round the eye and the place can be before it: of a large base that is little.
		TArray<const FAAPiece*> Near;
		for (const FAAPiece& Piece : Pieces)
		{
			const FAAGridBox Area = AABuild::GetCells(Piece);
			if ((AABuild::IsWall(Piece.Type) || AABuild::IsRoof(Piece.Type)) && (Whole + Eye).Intersect(FBox(FVector(Area.Min), FVector(Area.Max))))
			{
				Near.Add(&Piece);
			}
		}
		const FMatrix View = FRotationMatrix::MakeFromX(Direction);
		auto IsInPicture = [&](const FVector& Point)
		{
			const FVector Off = Point - Eye;
			const double Ahead = Off | View.GetScaledAxis(EAxis::X);
			return Ahead > 0.0 && FMath::Abs(Off | View.GetScaledAxis(EAxis::Y)) <= Ahead * Half.X && FMath::Abs(Off | View.GetScaledAxis(EAxis::Z)) <= Ahead * Half.Y;
		};
		auto IsHidden = [&](const FVector& Point)
		{
			return Near.ContainsByPredicate([&](const FAAPiece* Piece)
			{
				// Where the look passes the piece's plane.
				const int32 Across = AABuild::IsRoof(Piece->Type) ? 2 : (Piece->Rotation & 1);
				const double From = Eye[Across] - Piece->Origin[Across];
				const double To = Point[Across] - Piece->Origin[Across];
				if (From * To >= 0.0)
				{
					return false;
				}
				FVector At = Eye + (Point - Eye) * (From / (From - To));
				At[Across] = Piece->Origin[Across];
				const FAAGridBox Area = AABuild::GetCells(*Piece);
				return FBox(FVector(Area.Min), FVector(Area.Max)).IsInsideOrOn(At);
			});
		};
		constexpr int32 Steps = 12;
		for (int32 X = 0; X <= Steps; ++X)
		{
			for (int32 Y = 0; Y <= Steps; ++Y)
			{
				for (const double Z : { Whole.Min.Z, Whole.Max.Z })
				{
					const FVector Point(FMath::Lerp(Whole.Min.X, Whole.Max.X, double(X) / Steps), FMath::Lerp(Whole.Min.Y, Whole.Max.Y, double(Y) / Steps), Z);
					if (IsInPicture(Point) && !IsHidden(Point))
					{
						return true;
					}
				}
			}
		}
		return false;
	}

	/** A point of an unturned machine, measured from its lowest corner, after it was turned. */
	FVector Turned(const FVector& P, const FIntVector& Cells, uint8 Rotation)
	{
		switch (Rotation & 3)
		{
		case 0: return P;
		case 1: return FVector(Cells.Y - P.Y, P.X, P.Z);
		case 2: return FVector(Cells.X - P.X, Cells.Y - P.Y, P.Z);
		default: return FVector(P.Y, Cells.X - P.X, P.Z);
		}
	}

	/** An arrow on the floor, out of the front of a machine: a shaft and two slanted strips, as transforms of a 1 m cube. */
	void GetFrontArrow(const FAAPiece& Piece, TArray<FTransform>& Out)
	{
		const FIntVector Cells = AABuild::MachineCells(Piece.Type);
		auto Strip = [&](double X, double Y, double Length, double Yaw)
		{
			const FVector At = Turned(FVector(Cells.X * 0.5 + X, Cells.Y + Y, 0.09), Cells, Piece.Rotation) + FVector(Piece.Origin);
			Out.Add(FTransform(FRotator(0.0, Yaw + 90.0 * Piece.Rotation, 0.0), AABuild::GridToWorld(At), FVector(0.13, Length, 0.04)));
		};
		Out.Reset();
		Strip(0.0, 0.45, 0.70, 0.0);
		Strip(0.19, 0.66, 0.64, 45.0);
		Strip(-0.19, 0.66, 0.64, -45.0);
	}

	/** Just beyond the arrow's tip. */
	FVector FrontMark(const FAAPiece& Piece)
	{
		const FIntVector Cells = AABuild::MachineCells(Piece.Type);
		return AABuild::GridToWorld(Turned(FVector(Cells.X * 0.5, Cells.Y + 1.15, 0.09), Cells, Piece.Rotation) + FVector(Piece.Origin));
	}
}

namespace
{
	/** The button must be down this long before a piece becomes a row: a click is one piece. */
	constexpr double RowDelaySeconds = 0.25;
	/** Longest row. Reach is 12 m, so there are never that many. */
	constexpr int32 MaxRowPieces = 16;
	/** For so long after a piece was removed a click removes nothing: of a double click the second would take what stood behind. */
	constexpr double RemovePauseSeconds = 1.0 / 3.0;
	/** For so long after a machine was placed a click in the same look places nothing: the second would put another one in front of it. */
	constexpr double PlacePauseSeconds = RemovePauseSeconds;
}

UAABuildToolComponent::UAABuildToolComponent()
{
	// Ticks only to follow the crosshair and move the ghost: drawing, not simulation.
	PrimaryComponentTick.bCanEverTick = true;
}

// ---------------------------------------------------------------------------------------------
// What is in the hand
// ---------------------------------------------------------------------------------------------

const TCHAR* UAABuildToolComponent::SlotName(int32 InSlot)
{
	EAAPieceType Type;
	if (SlotPieceType(InSlot, Type))
	{
		return AABuild::TypeName(Type);
	}
	return InSlot == RemoveSlot ? TEXT("Remove") : TEXT("");
}

bool UAABuildToolComponent::SlotPieceType(int32 InSlot, EAAPieceType& OutType)
{
	switch (InSlot)
	{
	case 1: OutType = EAAPieceType::Foundation; return true;
	case 2: OutType = EAAPieceType::Wall; return true;
	case 3: OutType = EAAPieceType::DoorWall; return true;
	case 4: OutType = EAAPieceType::Roof; return true;
	case 5: OutType = EAAPieceType::Stove; return true;
	case 6: OutType = EAAPieceType::Bloomery; return true;
	default: return false;
	}
}

bool UAABuildToolComponent::GoesInRows(EAAPieceType Type)
{
	return Type == EAAPieceType::Foundation || ((AABuild::IsWall(Type) || AABuild::IsRoof(Type)) && !AABuild::HasOpening(Type));
}

int32 UAABuildToolComponent::GetSlot() const
{
	if (IsAway())
	{
		return 0;
	}
	for (int32 Slot = 1; Slot <= NumSlots; ++Slot)
	{
		EAAPieceType Type;
		if (bRemoving ? Slot == RemoveSlot : (SlotPieceType(Slot, Type) && Type == Selected))
		{
			return Slot;
		}
	}
	return MenuSlot;
}

void UAABuildToolComponent::SelectSlot(int32 InSlot)
{
	EAAPieceType Type;
	if (InSlot == GetSlot())
	{
		PutAway();
	}
	else if (SlotPieceType(InSlot, Type))
	{
		SelectPiece(Type);
	}
	else if (InSlot == RemoveSlot)
	{
		SelectRemove();
	}
	else
	{
		PutAway();
	}
}

void UAABuildToolComponent::SelectPiece(EAAPieceType Type)
{
	PutAway();
	if (!UAAEconomySubsystem::CanBeBuilt(Type))
	{
		return;
	}
	Selected = Type;
	FVector Start;
	FVector Direction;
	if ((AABuild::IsWall(Type) || AAPlacing::HasFront(Type)) && GetViewRay(Start, Direction))
	{
		// The quarter in which he looks, from +X on: a wall's outer side looks the same way, a front back at him.
		const int32 Quarter = FMath::RoundToInt32(Direction.Rotation().Yaw / 90.0);
		Rotation = static_cast<uint8>((AABuild::IsWall(Type) ? Quarter : Quarter + 1) & 3);
	}
}

void UAABuildToolComponent::TogglePiece(EAAPieceType Type)
{
	if (!IsAway() && Type == GetSelected())
	{
		PutAway();
	}
	else
	{
		SelectPiece(Type);
	}
}

void UAABuildToolComponent::SelectRemove()
{
	PutAway();
	bRemoving = true;
}

void UAABuildToolComponent::PutAway()
{
	Selected = EAAPieceType::Count;
	bRemoving = false;
	NextRemovalAt = 0.0;
	NextPlacingAt = 0.0;
	LastPlaced = FAAPiece();
	EndRow();
	ClearAim();
	HideGhost();
}

void UAABuildToolComponent::Rotate()
{
	Rotation = (Rotation + 1) & 3;
	LastPlaced = FAAPiece();  // he asks where another one would go
	NextPlacingAt = 0.0;
	EndRow();
}

void UAABuildToolComponent::ClearAim()
{
	bHasCandidate = false;
	bCandidateValid = false;
	bOnLastPlaced = false;
	bCanTurn = false;
	BlockedReason.Reset();
	Remark = FText::GetEmpty();
	bRemarkIdle = false;
	Payment = FAAPayment();
	RemoveTargetId = 0;
	Refund = FAARefund();
}

// ---------------------------------------------------------------------------------------------
// Aiming
// ---------------------------------------------------------------------------------------------

bool UAABuildToolComponent::ComputePlacement(EAAPieceType Type, uint8 InRotation, const FVector& HitPointCm, const FVector& HitNormal,
	const UAABuildSubsystem* Build, FAAPiece& OutPiece, int32 HitId)
{
	using namespace AAPlacing;
	const FVector Normal = HitNormal.GetSafeNormal();
	if (Normal.IsNearlyZero() || Type >= EAAPieceType::Count || HitPointCm.ContainsNaN())
	{
		return false;
	}
	// One centimetre out of the surface, so a point on a face falls into the cell in front of it.
	const FVector P = AABuild::WorldToGrid(HitPointCm + Normal);
	const bool bOnTop = Normal.Z > TopNormal;
	static const FPieces NoPieces;
	const FPieces& Pieces = Build ? Build->GetPieces() : NoPieces;
	const FAAPiece* Under = Build && HitId != 0 ? Build->FindPiece(HitId) : PieceAt(Pieces, AABuild::WorldToGrid(HitPointCm));
	if (Under && AABuild::IsWall(Under->Type) && bOnTop && P.Z < Under->Origin.Z + 1.0)
	{
		Under = nullptr;  // not the wall's top but the ground right at its foot
	}
	const int32 Level = LevelAt(Pieces, Under, P, Normal);

	// Foundations and roofs have no direction.
	const bool bFlat = Type == EAAPieceType::Foundation || AABuild::IsRoof(Type);
	OutPiece = FAAPiece(Type, FIntVector(0, 0, Level), bFlat ? 0 : InRotation);
	if (Type == EAAPieceType::Foundation)
	{
		return PlaceFoundation(Pieces, P, Level, OutPiece);
	}
	if (AABuild::IsRoof(Type))
	{
		return PlaceRoof(Pieces, Under, P, bOnTop, OutPiece);
	}
	if (AABuild::IsWall(Type))
	{
		return PlaceWall(Pieces, Under, P, Level, bOnTop, OutPiece);
	}
	PlaceMachine(Under, P, Normal, Level, OutPiece);
	if (Build)
	{
		MoveClear(*Build, P, OutPiece);
	}
	return true;
}

bool UAABuildToolComponent::GetViewRay(FVector& OutStart, FVector& OutDirection) const
{
	const AController* Controller = Cast<AController>(GetOwner());
	const APawn* Pawn = Controller ? Controller->GetPawn<APawn>() : Cast<APawn>(GetOwner());
	if (const AAAPlayerCharacter* Player = Cast<AAAPlayerCharacter>(Pawn))
	{
		Player->GetAim(OutStart, OutDirection);
		return true;
	}
	return false;
}

bool UAABuildToolComponent::TraceAim(const FVector& Start, const FVector& Direction, FAASight& OutSight) const
{
	const UAABuildSubsystem* Build = GetWorld()->GetSubsystem<UAABuildSubsystem>();
	const AController* Controller = Cast<AController>(GetOwner());
	if (!Build->See(Start, Direction, UAAGameSettings::Get().ReachDistance, OutSight, Controller ? Controller->GetPawn<AActor>() : nullptr))
	{
		return false;
	}
	if (const FAAPiece* Machine = OutSight.MachineId != 0 ? Build->FindPiece(OutSight.MachineId) : nullptr)
	{
		OutSight.Normal = AAPlacing::SideLookedAt(*Machine, AABuild::WorldToGrid(Start), Direction.GetSafeNormal());
	}
	return true;
}

bool UAABuildToolComponent::FindPlacement(EAAPieceType Type, uint8 InRotation, const FVector& Start, const FVector& Direction, const FAASight* Hit, FAAPiece& OutPiece) const
{
	const UAABuildSubsystem* Build = GetWorld()->GetSubsystem<UAABuildSubsystem>();
	const TArray<FAAPiece>& Pieces = Build->GetPieces();
	const FAAPiece* Under = Hit == nullptr ? nullptr : Hit->MachineId != 0 ? Build->FindPiece(Hit->MachineId) : AAPlacing::PieceAt(Pieces, AABuild::WorldToGrid(Hit->Point));
	const bool bAtFloor = Under && Under->Type == EAAPieceType::Foundation;
	if (!bAtFloor)
	{
		// Not at a floor but over or past it: a wall or a roof goes where the view passes its place.
		const FVector From = AABuild::WorldToGrid(Start);
		const FVector Along = Direction.GetSafeNormal();
		const double Until = (Hit ? Hit->DistanceCm : UAAGameSettings::Get().ReachDistance) / AABuild::CellCm;
		if ((AABuild::IsWall(Type) && AAPlacing::FindEdgeOnTheWay(Pieces, Type, From, Along, Until, OutPiece))
			|| (AABuild::IsRoof(Type) && AAPlacing::FindRoofOnTheWay(Pieces, Type, From, Along, Until, OutPiece)))
		{
			return true;
		}
	}
	return Hit && ComputePlacement(Type, InRotation, Hit->Point, Hit->Normal, Build, OutPiece, Hit->MachineId);
}

bool UAABuildToolComponent::OverlapsPlayer(const FAAPiece& Piece) const
{
	const AController* Controller = Cast<AController>(GetOwner());
	const ACharacter* Player = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
	if (Player == nullptr || Piece.Type == EAAPieceType::Foundation)
	{
		return false;  // a foundation goes under the player's feet
	}
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	const FVector Center = AABuild::WorldToGrid(Player->GetActorLocation());
	// Bricks are a little thicker than the timber wall he may be leaning on. That much he is moved.
	const double Radius = Capsule->GetScaledCapsuleRadius() / AABuild::CellCm - (Payment.ReplacedId != 0 ? 0.05 : 0.0);
	const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight() / AABuild::CellCm;
	const FBox Body(Center - FVector(Radius, Radius, HalfHeight - 0.06), Center + FVector(Radius, Radius, HalfHeight));

	TArray<FAAPiecePart> Parts;
	AABuild::GetParts(Piece, Parts);
	for (const FAAPiecePart& Part : Parts)
	{
		if (FBox(Part.Min, Part.Max).Intersect(Body))
		{
			return true;
		}
	}
	return false;
}

void UAABuildToolComponent::JudgeCandidate(const TMap<int32, FAAGoods>* Promised)
{
	const UAABuildSubsystem* Build = GetWorld()->GetSubsystem<UAABuildSubsystem>();
	const UAAEconomySubsystem* Economy = GetWorld()->GetSubsystem<UAAEconomySubsystem>();
	Payment = Economy ? Economy->PlanPayment(Candidate, Promised) : FAAPayment();
	const FAAPiece* Replaced = Payment.ReplacedId != 0 ? Build->FindPiece(Payment.ReplacedId) : nullptr;
	Remark = Replaced ? AABuild::InPlaceOfText(Replaced->Type) : FText::GetEmpty();
	bRemarkIdle = false;
	BlockedReason.Reset();
	if (Build->CanPlace(Candidate, &BlockedReason))
	{
		if (AAPlacing::HasFront(Candidate.Type))
		{
			Remark = AAPlacing::GroundText(Build->GetPieces(), Candidate, bRemarkIdle);
		}
		else if (Candidate.Type == EAAPieceType::Foundation)
		{
			Remark = AAPlacing::JoinText(Build->GetPieces(), Candidate, bRemarkIdle);
		}
		BlockedReason = OverlapsPlayer(Candidate) ? NSLOCTEXT("AboveAmbient", "Tool_StandingThere", "You are standing there").ToString() : Payment.Why.ToString();
	}
	bCandidateValid = BlockedReason.IsEmpty() && Payment.bPossible;
}

void UAABuildToolComponent::RemarkIfOutOfView()
{
	const UAABuildSubsystem* Build = GetWorld()->GetSubsystem<UAABuildSubsystem>();
	if (!bHasCandidate || !AABuild::IsRoof(Candidate.Type))
	{
		return;
	}
	// As the engine does it for screens of any shape: the angle from top to bottom stays that of a 16:9 picture.
	constexpr double Wide = 16.0 / 9.0;
	const APlayerController* Player = Cast<APlayerController>(GetOwner());
	int32 X = 0;
	int32 Y = 0;
	if (Player)
	{
		Player->GetViewportSize(X, Y);
	}
	const double Degrees = Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetFOVAngle() : 90.0;
	const double Up = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Degrees, 5.0, 170.0) * 0.5)) / Wide;
	const FVector Eye = AABuild::WorldToGrid(View.Origin);
	if (AAPlacing::IsRoofInView(Build->GetPieces(), Candidate, Eye, View.Direction, FVector2D(Up * (X > 0 && Y > 0 ? double(X) / Y : Wide), Up)))
	{
		return;
	}
	const bool bAbove = Candidate.Origin.Z > Eye.Z;
	const FText Where = IsOnLastPlaced()
		? (bAbove ? NSLOCTEXT("AboveAmbient", "Tool_PlacedAbove", "placed above, out of view") : NSLOCTEXT("AboveAmbient", "Tool_PlacedOutOfView", "placed, out of view"))
		: (bAbove ? NSLOCTEXT("AboveAmbient", "Tool_Above", "above, out of view") : NSLOCTEXT("AboveAmbient", "Tool_OutOfView", "out of view"));
	Remark = Remark.IsEmpty() ? Where : FText::Format(NSLOCTEXT("AboveAmbient", "Tool_TwoRemarks", "{0}, {1}"), Remark, Where);
}

void UAABuildToolComponent::UpdateAim(const FVector& Start, const FVector& Direction)
{
	ClearAim();
	View = FRay(Start, Direction);
	UWorld* World = GetWorld();
	const UAABuildSubsystem* Build = World ? World->GetSubsystem<UAABuildSubsystem>() : nullptr;
	const UAAEconomySubsystem* Economy = World ? World->GetSubsystem<UAAEconomySubsystem>() : nullptr;
	if (IsAway() || Build == nullptr || Economy == nullptr)
	{
		return;
	}
	if (bRemoving)
	{
		RemoveTargetId = Build->PickPiece(Start, Direction, UAAGameSettings::Get().ReachDistance);
		if (RemoveTargetId != 0)
		{
			Refund = Economy->PlanRefund(RemoveTargetId);
			BlockedReason = Refund.Why.ToString();
			const UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
			if (Refund.bPossible && Heat)
			{
				Remark = AAPlacing::OpensText(*Heat, *Build->FindPiece(RemoveTargetId));
			}
		}
		return;
	}

	FAASight Sight;
	const FAASight* Found = TraceAim(Start, Direction, Sight) ? &Sight : nullptr;
	bHasCandidate = FindPlacement(Selected, Rotation, Start, Direction, Found, Candidate);
	// The place of the piece just placed is taken, of course. That is news again once the aim has left it: the view
	// has moved, the crosshair is neither on it nor between its parts, and another one would go somewhere else.
	bOnLastPlaced = LastPlaced.Id != 0
		&& (AAPlacing::IsSameView(View, LastPlacedView)
			|| (bHasCandidate && AAPlacing::IsInPlaceOf(Candidate, LastPlaced))
			|| (Found && AAPlacing::PieceAt({ LastPlaced }, AABuild::WorldToGrid(Found->Point)))
			|| Build->PickPiece(Start, Direction, UAAGameSettings::Get().ReachDistance) == LastPlaced.Id);
	if (!bOnLastPlaced)
	{
		LastPlaced = FAAPiece();
	}
	if (!bHasCandidate)
	{
		Payment = Economy->PlanPayment(Selected, AABuild::WorldToGrid(Start));
		BlockedReason = Found && AABuild::IsRoof(Selected)
			? NSLOCTEXT("AboveAmbient", "Tool_NoRoofThere", "No foundation or wall there").ToString()
			: NSLOCTEXT("AboveAmbient", "Tool_OutOfReach", "Nothing within reach").ToString();
		return;
	}
	JudgeCandidate();
	RemarkIfOutOfView();
	FAAPiece Other;
	bCanTurn = AAPlacing::HasFront(Selected)
		|| (FindPlacement(Selected, Rotation + 1, Start, Direction, Found, Other) && !AAPlacing::SamePlace(Candidate, Other));
}

// ---------------------------------------------------------------------------------------------
// Placing and removing
// ---------------------------------------------------------------------------------------------

bool UAABuildToolComponent::PlaceCandidate()
{
	UAAEconomySubsystem* Economy = GetWorld()->GetSubsystem<UAAEconomySubsystem>();
	FText Why;
	const int32 Id = Economy ? Economy->Build(Candidate, &Why) : 0;
	// Either way the candidate no longer fits as it is: its place is taken, or something was in the way.
	bCandidateValid = false;
	if (Id == 0)
	{
		BlockedReason = Why.ToString();
		return false;
	}
	LastPlaced = Candidate;
	LastPlaced.Id = Id;
	LastPlacedView = View;
	bOnLastPlaced = true;
	return true;
}

bool UAABuildToolComponent::PrimaryAction()
{
	EndRow();
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Build == nullptr || IsAway())
	{
		return false;
	}
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (bRemoving)
	{
		UAAEconomySubsystem* Economy = GetWorld()->GetSubsystem<UAAEconomySubsystem>();
		if (Now < NextRemovalAt || RemoveTargetId == 0 || Economy == nullptr || !Economy->Remove(RemoveTargetId))
		{
			return false;
		}
		RemoveTargetId = 0;
		NextRemovalAt = Now + RemovePauseSeconds;
		return true;
	}
	const FAAPiece* Replaced = Build->FindPiece(Payment.ReplacedId);
	const EAAPieceType GaveWay = Replaced ? Replaced->Type : EAAPieceType::Count;
	const FAAPayment Paid = Payment;
	if (!IsCandidateValid() || (Now < NextPlacingAt && AAPlacing::IsSameView(View, LastPlacedView)) || !PlaceCandidate())
	{
		return false;
	}
	NextPlacingAt = Now + PlacePauseSeconds;
	if (GoesInRows(Selected))
	{
		bRow = true;
		RowFirst = Candidate;
		RowReplaces = GaveWay;
		bRowOnFoundation = Selected != EAAPieceType::Foundation && AAPlacing::HasFoundation(Build->GetPieces(), Candidate);
		return true;
	}
	// Nothing left for another one: an empty hand shows what was just placed, a red ghost would cover it. In place
	// of a wall or a roof one costs only the difference, so it is enough if that is there once more.
	const UAAEconomySubsystem* Economy = GetWorld()->GetSubsystem<UAAEconomySubsystem>();
	const UAAHeatBridgeSubsystem* Heat = GetWorld()->GetSubsystem<UAAHeatBridgeSubsystem>();
	FAAGoods Left;
	const bool bSameAgain = GaveWay != EAAPieceType::Count && Heat && Heat->GetStoreGoods(Paid.StoreId, Left) && Left.Lacks(Paid.Price).IsEmpty();
	if (!bSameAgain && Economy && !Economy->PlanPayment(Selected, UAAEconomySubsystem::FootprintMiddle(Candidate)).bPossible)
	{
		PutAway();
	}
	return true;
}

void UAABuildToolComponent::EndRow()
{
	bRow = false;
	Row.Reset();
	RowSeconds = 0.0;
}

bool UAABuildToolComponent::FindRowOffset(const FVector& Start, const FVector& Direction, FIntVector& OutPieces) const
{
	const FVector From = AABuild::WorldToGrid(Start);
	const FVector Along = Direction.GetSafeNormal();
	const int32 Size = AABuild::FoundationSize;
	if (AABuild::IsRoof(RowFirst.Type))
	{
		// Where a roof would go now, if that is at the same height and in the same squares.
		FAASight Sight;
		FAAPiece Aimed;
		if (!FindPlacement(RowFirst.Type, 0, Start, Direction, TraceAim(Start, Direction, Sight) ? &Sight : nullptr, Aimed))
		{
			return false;
		}
		const FIntVector Offset = Aimed.Origin - RowFirst.Origin;
		OutPieces = FIntVector(Offset.X / Size, Offset.Y / Size, 0);
		return Offset.Z == 0 && Offset.X % Size == 0 && Offset.Y % Size == 0;
	}
	// Where the view crosses the plane of the row: the ground, or the walls' own plane. What stands in front
	// of it, such as the wall just placed, does not matter. Farther than the arm reaches, the row ends there.
	const int32 Across = AABuild::IsWall(RowFirst.Type) ? (RowFirst.Rotation & 1) : 2;
	const double Distance = FMath::Abs(Along[Across]) < 1.0e-6 ? -1.0 : (RowFirst.Origin[Across] - From[Across]) / Along[Across];
	if (Distance <= 0.0)
	{
		return false;
	}
	const FVector At = From + Along * FMath::Min(Distance, UAAGameSettings::Get().ReachDistance / AABuild::CellCm);
	OutPieces = FIntVector::ZeroValue;
	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		OutPieces[Axis] = Axis == Across ? 0 : FMath::FloorToInt32((At[Axis] - RowFirst.Origin[Axis]) / Size);
	}
	return true;
}

void UAABuildToolComponent::ContinueRow(const FVector& Start, const FVector& Direction)
{
	const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	FIntVector Offset;
	View = FRay(Start, Direction);
	if (!bRow || Build == nullptr || !FindRowOffset(Start, Direction, Offset))
	{
		return;
	}
	// In the direction in which the crosshair is farther away.
	const int32 Axis = FMath::Abs(Offset.X) >= FMath::Abs(Offset.Y) ? 0 : 1;
	FIntVector Step = FIntVector::ZeroValue;
	Step[Axis] = Offset[Axis] >= 0 ? AABuild::FoundationSize : -AABuild::FoundationSize;

	Row.Reset();
	ClearAim();
	RowCost = FAAPayment();
	TMap<int32, FAAGoods> Promised;
	FAAGoods Balance;
	int32 GivingWay = 0;
	for (int32 Index = 1; Index <= FMath::Min(FMath::Abs(Offset[Axis]), MaxRowPieces); ++Index)
	{
		FAAPiece Next = RowFirst;
		Next.Origin += Step * Index;
		if (bRowOnFoundation && !AAPlacing::HasFoundation(Build->GetPieces(), Next))
		{
			break;  // the floor ends here
		}
		const FAAPiece* Replaced = Build->FindReplaced(Next);
		if (Replaced && Replaced->Type != RowReplaces)
		{
			continue;
		}
		Candidate = Next;
		bHasCandidate = true;
		JudgeCandidate(&Promised);
		if (!Payment.bPossible)
		{
			return;  // the goods end here: this one is shown in red, and says what is missing
		}
		if (bCandidateValid)
		{
			for (FAAGoods* Goods : { &Promised.FindOrAdd(Payment.StoreId), &Balance })
			{
				Goods->Add(Payment.Price);
				Goods->Add(Payment.GivenBack, -1.0);
			}
			// Where two stores pay it together there is no one stock to hold the whole price against.
			const bool bOneStore = Row.Num() == 0 || RowCost.StoreId == Payment.StoreId;
			Row.Add(Next);
			GivingWay += Replaced ? 1 : 0;
			RowCost = Payment;
			RowCost.StoreId = bOneStore ? Payment.StoreId : 0;
			RowCost.SetBalance(Balance);
		}
	}
	// The candidate is the last piece of the row; without any it is the first, which stands already.
	Candidate = Row.Num() > 0 ? Row.Last() : RowFirst;
	bHasCandidate = true;
	bOnLastPlaced = Row.Num() == 0;
	JudgeCandidate();
	Remark = GivingWay > 0 ? AABuild::InPlaceOfText(RowReplaces, GivingWay) : FText::GetEmpty();
	RemarkIfOutOfView();
}

int32 UAABuildToolComponent::FinishRow()
{
	const TArray<FAAPiece> Pieces = MoveTemp(Row);
	EndRow();
	int32 Placed = 0;
	for (const FAAPiece& Piece : Pieces)
	{
		Candidate = Piece;
		if (!PlaceCandidate())
		{
			break;
		}
		++Placed;
	}
	return Placed;
}

bool UAABuildToolComponent::Interact(const FVector& Start, const FVector& Direction)
{
	UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
	if (Build == nullptr)
	{
		return false;
	}
	const int32 Id = Build->PickForUse(Start, Direction, UAAGameSettings::Get().ReachDistance * 0.5);
	const FAAPiece* Piece = Id != 0 ? Build->FindPiece(Id) : nullptr;
	if (Piece == nullptr || !AABuild::HasOpening(Piece->Type))
	{
		return false;
	}
	return Build->SetDoorOpen(Id, !Piece->bDoorOpen);
}

// ---------------------------------------------------------------------------------------------
// Every frame
// ---------------------------------------------------------------------------------------------

bool UAABuildToolComponent::IsButtonDown() const
{
	const APlayerController* Player = Cast<APlayerController>(GetOwner());
	return Player && Player->IsInputKeyDown(EKeys::LeftMouseButton);
}

void UAABuildToolComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (IsAway())
	{
		return;
	}
	AAAPlayerController* Player = Cast<AAAPlayerController>(GetOwner());
	if (bRow && Player && Player->GetWindows().IsOpen())
	{
		EndRow();
	}
	else if (bRow && !IsButtonDown())
	{
		FinishRow();
	}
	FVector Start;
	FVector Direction;
	if (GetViewRay(Start, Direction))
	{
		RowSeconds += bRow ? DeltaTime : 0.0;
		if (bRow && RowSeconds >= RowDelaySeconds)
		{
			ContinueRow(Start, Direction);
		}
		else
		{
			UpdateAim(Start, Direction);
		}
	}
	UpdateGhost();
}

void UAABuildToolComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GhostActor)
	{
		GhostActor->Destroy();
		GhostActor = nullptr;
	}
	GhostParts.Reset();
	FrontParts.Reset();
	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------------------------
// The ghost
// ---------------------------------------------------------------------------------------------

namespace AAPlacing
{
	/** The ghost of a model is this much larger than the machine, so that it does not flicker against one it covers. */
	constexpr double GhostScale = 1.01;

	/** The meshes and places of a piece that is drawn by a model, Lift metres above its cells; empty for boxes, and if the models are not built. */
	void GetModelMeshes(const FAAPiece& Piece, double Lift, TArray<TPair<UStaticMesh*, FTransform>>& Out)
	{
		Out.Reset();
		const FName Name = AABuild::ModelName(Piece.Type);
		const FAAMachineModels& Models = FAAMachineModels::Get();
		const FAAMachineModel* Model = Name.IsNone() || !Models.IsAvailable() ? nullptr : Models.Find(Name);
		if (Model == nullptr)
		{
			return;
		}
		TArray<FAAMachineMesh> Meshes;
		AAMachine::GetMeshes(*Model, Piece.Origin, Piece.Rotation, Meshes, Lift);
		const FAAGridBox Cells = AABuild::GetCells(Piece);
		const FVector Middle = AABuild::GridToWorld((FVector(Cells.Min) + FVector(Cells.Max)) * 0.5);
		const FTransform Larger(FQuat::Identity, Middle * (1.0 - GhostScale), FVector(GhostScale));
		for (const FAAMachineMesh& Mesh : Meshes)
		{
			UObject* Loaded = Mesh.Mesh.ResolveObject();
			UStaticMesh* Asset = Cast<UStaticMesh>(Loaded ? Loaded : Mesh.Mesh.TryLoad());
			if (Asset == nullptr)
			{
				Out.Reset();  // half a machine misleads more than boxes
				return;
			}
			Out.Emplace(Asset, Mesh.Transform * Larger);
		}
	}
}

int32 UAABuildToolComponent::GetVisibleGhostParts() const
{
	int32 Count = 0;
	for (const TObjectPtr<UStaticMeshComponent>& Part : GhostParts)
	{
		Count += Part && Part->IsVisible() ? 1 : 0;
	}
	return Count;
}

bool UAABuildToolComponent::GetFrontMark(FVector& OutAt) const
{
	if (!FrontParts.IsValidIndex(0) || !FrontParts[0] || !FrontParts[0]->IsVisible())
	{
		return false;
	}
	OutAt = AAPlacing::FrontMark(Candidate);
	return true;
}

void UAABuildToolComponent::HideGhost()
{
	for (const TArray<TObjectPtr<UStaticMeshComponent>>* List : { &GhostParts, &FrontParts })
	{
		for (const TObjectPtr<UStaticMeshComponent>& Part : *List)
		{
			if (Part)
			{
				Part->SetVisibility(false);
			}
		}
	}
}

UStaticMeshComponent* UAABuildToolComponent::GetGhostComponent(TArray<TObjectPtr<UStaticMeshComponent>>& List, int32 Index)
{
	while (!List.IsValidIndex(Index))
	{
		UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(GhostActor);
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(false);
		Component->SetForceDisableNanite(true);  // Nanite draws nothing one can see through
		Component->SetupAttachment(GhostActor->GetRootComponent());
		Component->RegisterComponent();
		List.Add(Component);
	}
	return List[Index];
}

void UAABuildToolComponent::GetGhost(TArray<FAAPiece>& OutGreen, TArray<FAAPiece>& OutRed) const
{
	// Nothing over the piece just placed, and nothing over one that can't be removed.
	OutGreen.Reset();
	OutRed.Reset();
	if (bRemoving)
	{
		const UAABuildSubsystem* Build = GetWorld() ? GetWorld()->GetSubsystem<UAABuildSubsystem>() : nullptr;
		if (const FAAPiece* Target = Build && Refund.bPossible ? Build->FindPiece(RemoveTargetId) : nullptr)
		{
			OutRed.Add(*Target);
		}
		return;
	}
	OutGreen = Row;
	if (bHasCandidate && !IsOnLastPlaced() && !(bCandidateValid && Row.Num() > 0))
	{
		(bCandidateValid ? OutGreen : OutRed).Add(Candidate);
	}
}

void UAABuildToolComponent::UpdateGhost()
{
	TArray<FAAPiece> Green;
	TArray<FAAPiece> Red;
	GetGhost(Green, Red);
	bGhostGreen = Green.Num() > 0 && Red.Num() == 0;
	if (Green.Num() + Red.Num() == 0)
	{
		HideGhost();
		return;
	}

	UWorld* World = GetWorld();
	if (GhostActor == nullptr && World)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		GhostActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (GhostActor)
		{
			USceneComponent* Root = NewObject<USceneComponent>(GhostActor, TEXT("Root"));
			Root->SetMobility(EComponentMobility::Movable);
			GhostActor->SetRootComponent(Root);
			Root->RegisterComponent();
		}
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_AA_Ghost.M_AA_Ghost"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			GreenMaterial = UMaterialInstanceDynamic::Create(Base, this);
			RedMaterial = UMaterialInstanceDynamic::Create(Base, this);
			FrontMaterial = UMaterialInstanceDynamic::Create(Base, this);
		}
	}
	if (GhostActor == nullptr)
	{
		return;
	}
	// The material takes the eye's adaptation out again: these are the colours on the screen, by day and in a dark hut.
	auto Paint = [](UMaterialInstanceDynamic* Material, const FLinearColor& Color, float Opacity)
	{
		if (Material)
		{
			Material->SetVectorParameterValue(TEXT("Color"), Color);
			Material->SetScalarParameterValue(TEXT("Opacity"), Opacity);
		}
	};
	Paint(GreenMaterial, FLinearColor(0.020f, 0.420f, 0.095f), 0.38f);
	Paint(RedMaterial, FLinearColor(0.600f, 0.026f, 0.021f), 0.42f);
	Paint(FrontMaterial, FLinearColor(0.900f, 0.490f, 0.064f), 0.90f);

	auto Show = [this](TArray<TObjectPtr<UStaticMeshComponent>>& List, int32 Index, UStaticMesh* Mesh, const FTransform& Transform, UMaterialInterface* Material)
	{
		UStaticMeshComponent* Component = GetGhostComponent(List, Index);
		Component->SetStaticMesh(Mesh);
		if (Material)
		{
			Component->SetMaterial(0, Material);
		}
		Component->SetWorldTransform(Transform);
		Component->SetVisibility(true);
	};
	int32 Used = 0;
	int32 UsedFront = 0;
	const UAABuildSubsystem* Placed = World->GetSubsystem<UAABuildSubsystem>();
	auto ShowPiece = [&](const FAAPiece& Piece, UMaterialInterface* Material)
	{
		TArray<TPair<UStaticMesh*, FTransform>> Meshes;
		AAPlacing::GetModelMeshes(Piece, Placed ? Placed->GetStandingHeight(Piece) - Piece.Origin.Z : 0.0, Meshes);
		for (const TPair<UStaticMesh*, FTransform>& Mesh : Meshes)
		{
			Show(GhostParts, Used++, Mesh.Key, Mesh.Value, Material);
		}
		TArray<FAAPiecePart> Parts;
		if (Meshes.Num() == 0)
		{
			AABuild::GetParts(Piece, Parts);
		}
		// Inside the bricks that it is to take the place of, timber could not be seen: it is shown as thick as they are.
		const FAAPiece* GivesWay = Placed && !bRemoving && AABuild::IsWall(Piece.Type) ? Placed->FindReplaced(Piece) : nullptr;
		FVector Thicker = FVector::ZeroVector;
		Thicker[Piece.Rotation & 1] = GivesWay ? FMath::Max(0.0, AABuild::GetHalfThickness(GivesWay->Type) - AABuild::GetHalfThickness(Piece.Type)) : 0.0;
		for (FAAPiecePart& Part : Parts)
		{
			// A piece that is to be placed is shown without its door leaf or vent: the hole says where they will be.
			if (Part.Moves() && !bRemoving)
			{
				continue;
			}
			Part.Min -= Thicker;
			Part.Max += Thicker;
			// A touch larger than the real part, so the ghost does not flicker against a piece it covers.
			FTransform Transform = AAAPieceRenderer::PartTransform(Part);
			Transform.SetScale3D(Transform.GetScale3D() + FVector(0.02));
			Show(GhostParts, Used++, AAAPieceRenderer::LoadPartMesh(Part.Mesh), Transform, Material);
		}
		if (!bRemoving && AAPlacing::HasFront(Piece.Type))
		{
			TArray<FTransform> Arrow;
			AAPlacing::GetFrontArrow(Piece, Arrow);
			for (const FTransform& Strip : Arrow)
			{
				Show(FrontParts, UsedFront++, AAAPieceRenderer::LoadPartMesh(EAAPartMesh::Cube), Strip, FrontMaterial);
			}
		}
	};
	for (const FAAPiece& Piece : Green)
	{
		ShowPiece(Piece, GreenMaterial);
	}
	for (const FAAPiece& Piece : Red)
	{
		ShowPiece(Piece, RedMaterial);
	}
	for (; Used < GhostParts.Num(); ++Used)
	{
		GhostParts[Used]->SetVisibility(false);
	}
	for (; UsedFront < FrontParts.Num(); ++UsedFront)
	{
		FrontParts[UsedFront]->SetVisibility(false);
	}
}
