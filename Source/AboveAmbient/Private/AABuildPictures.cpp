#include "AABuildMenu.h"

#include "AAHudPainter.h"

// The pieces as small solid pictures, in metres, with the colours of the real models. The eye is above and
// between +X and +Y, so of a box one sees its top, its +X side (to the right) and its +Y side (to the left,
// a machine's front). Shapes are drawn in the order given: from the back to the front, from the ground up.
namespace AABuildPictures
{
	namespace
	{
		const FLinearColor Timber(0.66f, 0.49f, 0.32f);
		const FLinearColor TimberDark(0.56f, 0.41f, 0.26f);
		const FLinearColor DoorWood(0.36f, 0.25f, 0.16f);
		const FLinearColor Brick(0.80f, 0.53f, 0.40f);
		const FLinearColor BrickDark(0.70f, 0.44f, 0.33f);
		const FLinearColor Stone(0.72f, 0.71f, 0.68f);
		const FLinearColor Green(0.15f, 0.47f, 0.30f);
		const FLinearColor Blue(0.18f, 0.38f, 0.68f);
		const FLinearColor Purple(0.45f, 0.29f, 0.56f);
		const FLinearColor Cream(0.92f, 0.88f, 0.75f);
		const FLinearColor Iron(0.27f, 0.28f, 0.30f);
		const FLinearColor Steel(0.62f, 0.64f, 0.67f);
		const FLinearColor Slate(0.46f, 0.52f, 0.60f);
		const FLinearColor Copper(0.86f, 0.52f, 0.32f);
		const FLinearColor Ore(0.60f, 0.30f, 0.23f);
		const FLinearColor Glow(1.00f, 0.60f, 0.22f);
		const FLinearColor Dark(0.07f, 0.07f, 0.08f);
		/** What a roof lies on, only hinted at. */
		const FLinearColor Hint(0.36f, 0.38f, 0.41f, 0.45f);

		/** A flat piece of surface: its corners in order, and which way it looks. */
		struct FFace
		{
			TArray<FVector, TInlineAllocator<16>> Corners;
			FVector Normal = FVector::UpVector;
			FLinearColor Color;
		};

		FVector2D ToScreen(const FVector& P)
		{
			return FVector2D((P.X - P.Y) * 0.866, (P.X + P.Y) * 0.5 - P.Z);
		}

		struct FModel
		{
			TArray<FFace> Faces;

			/** Only the three sides that the eye sees. One without area is left out, so a flat box is a mark on a surface. */
			void Box(const FVector& Min, const FVector& Max, const FLinearColor& Color)
			{
				if (Max.X > Min.X && Max.Z > Min.Z)
				{
					Faces.Add({ { { Min.X, Max.Y, Min.Z }, { Max.X, Max.Y, Min.Z }, { Max.X, Max.Y, Max.Z }, { Min.X, Max.Y, Max.Z } }, FVector(0.0, 1.0, 0.0), Color });
				}
				if (Max.Y > Min.Y && Max.Z > Min.Z)
				{
					Faces.Add({ { { Max.X, Min.Y, Min.Z }, { Max.X, Max.Y, Min.Z }, { Max.X, Max.Y, Max.Z }, { Max.X, Min.Y, Max.Z } }, FVector(1.0, 0.0, 0.0), Color });
				}
				if (Max.X > Min.X && Max.Y > Min.Y)
				{
					Faces.Add({ { { Min.X, Min.Y, Max.Z }, { Max.X, Min.Y, Max.Z }, { Max.X, Max.Y, Max.Z }, { Min.X, Max.Y, Max.Z } }, FVector::UpVector, Color });
				}
			}

			/** A round thing along an axis (0 = x, 1 = y, 2 = z), from radius R0 at Base to R1 at Base + Length. Four corners make a square one. */
			void Round(int32 Axis, const FVector& Base, double Length, double R0, double R1, const FLinearColor& Color, int32 Corners = 16)
			{
				const int32 A = (Axis + 1) % 3;
				const int32 B = (Axis + 2) % 3;
				auto At = [&](int32 Index, double Along, double Radius)
				{
					const double Angle = (Index + 0.5) * UE_DOUBLE_TWO_PI / Corners;
					FVector P = Base;
					P[Axis] += Along;
					P[A] += Radius * FMath::Cos(Angle);
					P[B] += Radius * FMath::Sin(Angle);
					return P;
				};
				const FVector Eye(1.0, 1.0, 0.82);
				FFace Cap;
				for (int32 Index = 0; Index < Corners; ++Index)
				{
					FFace Side;
					Side.Corners = { At(Index, 0.0, R0), At(Index + 1, 0.0, R0), At(Index + 1, Length, R1), At(Index, Length, R1) };
					const double Angle = (Index + 1.0) * UE_DOUBLE_TWO_PI / Corners;
					Side.Normal = FVector::ZeroVector;
					Side.Normal[A] = FMath::Cos(Angle) * Length;
					Side.Normal[B] = FMath::Sin(Angle) * Length;
					Side.Normal[Axis] = R0 - R1;
					Side.Normal.Normalize();
					Side.Color = Color;
					if (FVector::DotProduct(Side.Normal, Eye) > 0.0)
					{
						Faces.Add(Side);
					}
					Cap.Corners.Add(At(Index, Length, R1));
				}
				Cap.Normal = FVector::ZeroVector;
				Cap.Normal[Axis] = 1.0;
				Cap.Color = Color;
				Faces.Add(Cap);
			}

			/** Boards side by side: along x, standing up to a wall or lying as a floor. */
			void Boards(const FVector& Min, const FVector& Max, int32 Count)
			{
				const double Step = (Max.X - Min.X) / Count;
				for (int32 Index = 0; Index < Count; ++Index)
				{
					Box(FVector(Min.X + Step * Index, Min.Y, Min.Z), FVector(Min.X + Step * (Index + 1), Max.Y, Max.Z), (Index & 1) ? TimberDark : Timber);
				}
			}
		};

		void TimberWall(FModel& Model)
		{
			Model.Boards(FVector(0.0, 0.0, 0.0), FVector(4.0, 0.25, 4.0), 8);
		}

		/** A vent: slats over a dark hole. */
		void WallSlats(FModel& Model, double X0, double X1, double Y, double Z0, double Z1)
		{
			Model.Box(FVector(X0, Y, Z0), FVector(X1, Y, Z1), Dark);
			for (int32 Slat = 0; Slat < 3; ++Slat)
			{
				const double Z = FMath::Lerp(Z0, Z1, (Slat + 0.25) / 3.0);
				Model.Box(FVector(X0, Y, Z), FVector(X1, Y + 0.05, Z + (Z1 - Z0) * 0.17), Slate);
			}
		}

		void Make(EAAPieceType Type, FModel& Model)
		{
			switch (Type)
			{
			case EAAPieceType::Foundation:
				Model.Boards(FVector(0.0, 0.0, 0.0), FVector(4.0, 4.0, 0.35), 6);
				break;

			case EAAPieceType::Wall:
				TimberWall(Model);
				break;

			case EAAPieceType::DoorWall:
				TimberWall(Model);
				Model.Box(FVector(1.0, 0.25, 0.0), FVector(2.0, 0.33, 2.1), DoorWood);
				Model.Box(FVector(1.72, 0.33, 0.95), FVector(1.86, 0.40, 1.15), Cream);
				break;

			case EAAPieceType::WallVent:
				TimberWall(Model);
				WallSlats(Model, 2.0, 3.0, 0.25, 0.05, 1.05);
				break;

			case EAAPieceType::BrickWall:
				Model.Box(FVector(0.0, 0.0, 0.0), FVector(4.0, 0.3, 4.0), Stone);
				for (int32 Row = 0; Row < 8; ++Row)
				{
					for (int32 Index = 0; Index < 5; ++Index)
					{
						const double X = Index * 1.0 - ((Row & 1) ? 0.5 : 0.0);
						const double X0 = FMath::Max(0.0, X + 0.04);
						const double X1 = FMath::Min(4.0, X + 0.96);
						if (X1 > X0)
						{
							Model.Box(FVector(X0, 0.3, Row * 0.5 + 0.04), FVector(X1, 0.3, Row * 0.5 + 0.46), ((Row * 3 + Index) % 4) == 0 ? BrickDark : Brick);
						}
					}
				}
				break;

			case EAAPieceType::Roof:
			case EAAPieceType::RoofVent:
				Model.Box(FVector(0.15, 0.15, 0.0), FVector(3.85, 3.85, 2.6), Hint);
				Model.Boards(FVector(0.0, 0.0, 2.6), FVector(4.0, 4.0, 2.95), 6);
				if (Type == EAAPieceType::RoofVent)
				{
					Model.Box(FVector(1.0, 1.4, 2.95), FVector(3.0, 2.6, 2.95), Dark);
					for (int32 Slat = 0; Slat < 3; ++Slat)
					{
						Model.Box(FVector(1.0, 1.45 + 0.4 * Slat, 2.95), FVector(3.0, 1.66 + 0.4 * Slat, 3.12), Slate);
					}
				}
				break;

			case EAAPieceType::Stove:
				Model.Box(FVector(0.0, 0.0, 0.0), FVector(1.0, 1.0, 0.04), Iron);
				Model.Box(FVector(0.12, 0.12, 0.12), FVector(0.88, 0.88, 0.72), Green);
				Model.Box(FVector(0.26, 0.88, 0.24), FVector(0.74, 0.88, 0.60), Iron);
				Model.Box(FVector(0.32, 0.88, 0.30), FVector(0.68, 0.88, 0.50), Glow);
				Model.Box(FVector(0.07, 0.07, 0.72), FVector(0.93, 0.93, 0.80), Iron);
				Model.Round(2, FVector(0.36, 0.36, 0.80), 0.80, 0.10, 0.10, Green);
				Model.Round(2, FVector(0.36, 0.36, 1.60), 0.10, 0.17, 0.02, Green);
				break;

			case EAAPieceType::Kiln:
				Model.Box(FVector(0.05, 0.05, 0.0), FVector(0.60, 0.60, 3.3), Brick);
				Model.Box(FVector(0.0, 0.0, 3.3), FVector(0.65, 0.65, 3.45), Stone);
				Model.Round(2, FVector(1.7, 1.7, 0.0), 0.35, 1.3, 1.3, Stone);
				Model.Round(2, FVector(1.7, 1.7, 0.35), 0.70, 1.25, 1.15, Brick);
				Model.Round(2, FVector(1.7, 1.7, 1.05), 0.12, 1.20, 1.18, Green);
				Model.Round(2, FVector(1.7, 1.7, 1.17), 0.45, 1.12, 0.80, Brick);
				Model.Round(2, FVector(1.7, 1.7, 1.62), 0.25, 0.80, 0.45, Brick);
				Model.Round(2, FVector(1.7, 1.7, 1.87), 0.35, 0.40, 0.55, Green);
				Model.Box(FVector(1.55, 3.05, 0.0), FVector(2.35, 3.05, 1.05), Stone);
				Model.Box(FVector(1.70, 3.06, 0.0), FVector(2.20, 3.06, 0.85), Dark);
				Model.Box(FVector(1.78, 3.07, 0.05), FVector(2.12, 3.07, 0.40), Glow);
				break;

			case EAAPieceType::Bloomery:
				Model.Box(FVector(0.0, 0.0, 0.0), FVector(2.0, 2.0, 0.35), Stone);
				Model.Round(2, FVector(1.0, 1.0, 0.35), 0.85, 0.88, 0.78, Brick);
				Model.Round(2, FVector(1.0, 1.0, 1.20), 0.10, 0.82, 0.80, Green);
				Model.Round(2, FVector(1.0, 1.0, 1.30), 0.80, 0.77, 0.66, Brick);
				Model.Round(2, FVector(1.0, 1.0, 2.10), 0.10, 0.70, 0.68, Green);
				Model.Round(2, FVector(1.0, 1.0, 2.20), 0.55, 0.62, 0.92, Green);
				Model.Round(2, FVector(1.0, 1.0, 2.76), 0.0, 0.74, 0.74, Dark);
				Model.Box(FVector(0.85, 1.93, 0.35), FVector(1.55, 1.93, 1.10), Stone);
				Model.Box(FVector(0.97, 1.94, 0.35), FVector(1.43, 1.94, 0.95), Dark);
				Model.Box(FVector(1.04, 1.95, 0.38), FVector(1.36, 1.95, 0.62), Glow);
				break;

			case EAAPieceType::Crusher:
				Model.Box(FVector(0.1, 0.2, 0.0), FVector(1.9, 0.5, 0.22), TimberDark);
				Model.Box(FVector(0.1, 2.1, 0.0), FVector(1.9, 2.4, 0.22), TimberDark);
				Model.Round(0, FVector(0.12, 1.2, 1.35), 0.14, 0.72, 0.72, Cream);
				Model.Box(FVector(0.35, 0.4, 0.22), FVector(1.55, 2.1, 1.55), Blue);
				Model.Box(FVector(0.55, 2.1, 0.35), FVector(1.35, 2.1, 1.15), Dark);
				Model.Box(FVector(0.60, 2.11, 0.35), FVector(1.30, 2.11, 0.85), Ore);
				Model.Round(2, FVector(0.95, 1.25, 1.55), 0.60, 0.65, 1.15, Steel, 4);
				Model.Round(2, FVector(0.95, 1.25, 2.16), 0.0, 0.95, 0.95, Ore, 4);
				Model.Round(0, FVector(1.62, 1.2, 1.35), 0.14, 0.72, 0.72, Cream);
				Model.Round(0, FVector(1.77, 1.2, 1.35), 0.0, 0.54, 0.54, Blue);
				Model.Round(0, FVector(1.78, 1.2, 1.35), 0.04, 0.16, 0.16, Cream);
				Model.Box(FVector(0.55, 2.1, 0.22), FVector(1.35, 2.95, 0.36), Blue);
				break;

			case EAAPieceType::Press:
				Model.Box(FVector(0.1, 0.1, 0.0), FVector(1.9, 1.9, 0.25), Purple);
				Model.Box(FVector(0.12, 0.6, 0.25), FVector(0.50, 1.4, 2.2), Purple);
				Model.Box(FVector(0.60, 0.65, 0.25), FVector(1.40, 1.35, 0.62), Iron);
				Model.Box(FVector(0.70, 0.75, 0.62), FVector(1.30, 1.25, 0.72), Glow);
				Model.Box(FVector(0.62, 0.68, 1.05), FVector(1.38, 1.32, 1.45), Cream);
				Model.Round(2, FVector(1.0, 1.0, 1.45), 0.75, 0.13, 0.13, Steel);
				Model.Box(FVector(1.50, 0.6, 0.25), FVector(1.88, 1.4, 2.2), Purple);
				Model.Box(FVector(0.08, 0.5, 2.2), FVector(1.92, 1.5, 2.55), Purple);
				Model.Round(2, FVector(1.0, 1.0, 2.55), 0.20, 0.12, 0.12, Steel);
				Model.Round(2, FVector(1.0, 1.0, 2.75), 0.16, 0.90, 0.90, Cream);
				Model.Round(2, FVector(1.0, 1.0, 2.92), 0.0, 0.66, 0.66, Iron);
				Model.Round(2, FVector(1.0, 1.0, 2.92), 0.05, 0.22, 0.22, Cream);
				break;

			case EAAPieceType::Assembler:
				Model.Box(FVector(0.0, 0.0, 0.0), FVector(3.0, 3.0, 0.18), Purple);
				Model.Round(2, FVector(0.5, 0.5, 0.18), 2.6, 0.17, 0.14, Purple);
				Model.Box(FVector(0.35, 0.40, 2.45), FVector(2.35, 0.60, 2.70), Purple);
				Model.Box(FVector(2.02, 0.46, 1.75), FVector(2.08, 0.54, 2.45), Steel);
				Model.Box(FVector(1.80, 0.40, 1.35), FVector(2.30, 0.60, 1.75), Steel);
				Model.Box(FVector(2.15, 0.9, 0.18), FVector(2.85, 1.0, 0.95), Purple);
				Model.Box(FVector(2.15, 2.4, 0.18), FVector(2.85, 2.5, 0.95), Purple);
				Model.Box(FVector(2.05, 0.8, 0.95), FVector(2.95, 2.6, 1.08), Slate);
				Model.Round(1, FVector(2.5, 1.1, 1.36), 0.55, 0.27, 0.27, Copper);
				Model.Round(2, FVector(1.15, 1.75, 0.18), 0.22, 0.75, 0.75, Cream);
				Model.Box(FVector(0.85, 1.45, 0.40), FVector(1.45, 2.05, 0.95), Iron);
				Model.Round(1, FVector(1.15, 2.05, 0.68), 0.14, 0.24, 0.24, Copper);
				break;

			case EAAPieceType::Store:
				for (const FVector2D& Leg : { FVector2D(0.1, 0.1), FVector2D(1.75, 0.1), FVector2D(0.1, 1.75) })
				{
					Model.Box(FVector(Leg.X, Leg.Y, 0.0), FVector(Leg.X + 0.15, Leg.Y + 0.15, 0.75), Slate);
				}
				Model.Round(2, FVector(1.0, 1.0, 0.30), 0.45, 0.35, 1.0, TimberDark, 4);
				Model.Box(FVector(1.75, 1.75, 0.0), FVector(1.90, 1.90, 0.75), Slate);
				for (int32 Board = 0; Board < 4; ++Board)
				{
					Model.Box(FVector(0.12, 0.12, 0.72 + 0.3 * Board), FVector(1.88, 1.88, 1.02 + 0.3 * Board), (Board & 1) ? TimberDark : Timber);
				}
				Model.Box(FVector(0.25, 0.25, 1.92), FVector(1.75, 1.75, 1.92), Ore);
				Model.Box(FVector(0.08, 1.88, 0.72), FVector(0.24, 1.92, 1.95), Slate);
				Model.Box(FVector(1.76, 1.88, 0.72), FVector(1.92, 1.92, 1.95), Slate);
				Model.Box(FVector(1.88, 0.08, 0.72), FVector(1.92, 0.24, 1.95), Slate);
				break;

			default:
				break;
			}
		}

		/** Light from above, a little from the left. */
		FLinearColor Lit(const FLinearColor& Color, const FVector& Normal)
		{
			const FVector Light = FVector(0.10, 0.58, 0.81);
			const double Share = 0.55 + 0.50 * FMath::Max(0.0, FVector::DotProduct(Normal, Light));
			return FLinearColor(
				static_cast<float>(FMath::Min(1.0, Color.R * Share)), static_cast<float>(FMath::Min(1.0, Color.G * Share)), static_cast<float>(FMath::Min(1.0, Color.B * Share)), Color.A);
		}
	}

	void Draw(FAAHudPainter& Painter, EAAPieceType Type, const FBox2D& Into)
	{
		FModel Model;
		Make(Type, Model);
		FBox2D Bounds(ForceInit);
		for (const FFace& Face : Model.Faces)
		{
			for (const FVector& Corner : Face.Corners)
			{
				Bounds += ToScreen(Corner);
			}
		}
		if (!Bounds.bIsValid)
		{
			return;
		}
		const FVector2D Size = Bounds.GetSize();
		const double Scale = FMath::Min(Into.GetSize().X / Size.X, Into.GetSize().Y / Size.Y);
		auto Place = [&](const FVector& P) { return Into.GetCenter() + (ToScreen(P) - Bounds.GetCenter()) * Scale; };
		for (const FFace& Face : Model.Faces)
		{
			const FLinearColor Color = Lit(Face.Color, Face.Normal);
			const FVector2D First = Place(Face.Corners[0]);
			for (int32 Index = 1; Index + 1 < Face.Corners.Num(); ++Index)
			{
				Painter.Triangle(First, Place(Face.Corners[Index]), Place(Face.Corners[Index + 1]), Color);
			}
		}
	}
}
