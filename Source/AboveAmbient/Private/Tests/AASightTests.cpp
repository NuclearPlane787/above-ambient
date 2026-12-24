#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAGameSettings.h"
#include "AAMachineModels.h"
#include "AAMachineRenderer.h"
#include "AAPlayerController.h"
#include "Engine/StaticMesh.h"
#include "HAL/PlatformTime.h"
#if WITH_EDITOR
#include "MeshDescription.h"
#endif

// What the crosshair is on, held against the picture itself: the triangles of the meshes as they were modelled,
// gone through one by one. That is slow and simple, and shares nothing with the way the game does it.
namespace AASightTest
{
	struct FTriangle
	{
		FVector A;
		FVector B;
		FVector C;
	};

	struct FDrawn
	{
		int32 PieceId = 0;
		FBox Box = FBox(ForceInit);
		TArray<FTriangle> Triangles;
	};

	/** The models of all machines as they stand there, world centimetres. */
	struct FPicture
	{
		TArray<FDrawn> Meshes;
		int32 Triangles = 0;

		explicit FPicture(const UAABuildSubsystem& Build)
		{
#if WITH_EDITOR
			const AAAMachineRenderer* Renderer = Build.GetMachineRenderer();  // none while Content/Machines is not built
			for (const FAAPiece& Piece : Build.GetPieces())
			{
				TArray<FAAMachineMesh> Drawn;
				if (Renderer != nullptr)
				{
					Renderer->GetDrawnMeshes(Piece.Id, Drawn);
				}
				for (const FAAMachineMesh& Mesh : Drawn)
				{
					const UStaticMesh* Asset = Cast<UStaticMesh>(Mesh.Mesh.ResolveObject());
					const FMeshDescription* Source = Asset ? Asset->GetMeshDescription(0) : nullptr;
					if (Source == nullptr)
					{
						continue;
					}
					FDrawn& One = Meshes.AddDefaulted_GetRef();
					One.PieceId = Piece.Id;
					const TVertexAttributesRef<const FVector3f> Places = Source->GetVertexPositions();
					for (const FTriangleID Id : Source->Triangles().GetElementIDs())
					{
						const TArrayView<const FVertexID> Corners = Source->GetTriangleVertices(Id);
						FTriangle& Triangle = One.Triangles.AddDefaulted_GetRef();
						Triangle.A = Mesh.Transform.TransformPosition(FVector(Places[Corners[0]]));
						Triangle.B = Mesh.Transform.TransformPosition(FVector(Places[Corners[1]]));
						Triangle.C = Mesh.Transform.TransformPosition(FVector(Places[Corners[2]]));
						One.Box += Triangle.A;
						One.Box += Triangle.B;
						One.Box += Triangle.C;
					}
					Triangles += One.Triangles.Num();
				}
			}
#endif
		}

		/** The first triangle along a ray, whichever way it faces. Returns its machine, or 0. */
		int32 Look(const FVector& Start, const FVector& Along, double& InOutDistance, int32 OnlyId = 0) const
		{
			int32 Seen = 0;
			for (const FDrawn& Mesh : Meshes)
			{
				if ((OnlyId != 0 && Mesh.PieceId != OnlyId) || !FMath::LineBoxIntersection(Mesh.Box.ExpandBy(1.0), Start, Start + Along * InOutDistance, Along * InOutDistance))
				{
					continue;
				}
				for (const FTriangle& Triangle : Mesh.Triangles)
				{
					// Moeller and Trumbore.
					const FVector AB = Triangle.B - Triangle.A;
					const FVector AC = Triangle.C - Triangle.A;
					const FVector P = Along ^ AC;
					const double Det = AB | P;
					if (FMath::Abs(Det) < 1.0e-12)
					{
						continue;
					}
					const FVector T = Start - Triangle.A;
					const double U = (T | P) / Det;
					const FVector Q = T ^ AB;
					const double V = (Along | Q) / Det;
					const double Distance = (AC | Q) / Det;
					if (U >= 0.0 && V >= 0.0 && U + V <= 1.0 && Distance > 0.0 && Distance < InOutDistance)
					{
						InOutDistance = Distance;
						Seen = Mesh.PieceId;
					}
				}
			}
			return Seen;
		}

		/** Whether a machine comes at least as near as this to a ray, by rings of rays about it. */
		bool IsBeside(const FVector& Start, const FVector& Along, double Until, int32 Id, double Cm) const
		{
			FVector Right;
			FVector Up;
			Along.FindBestAxisVectors(Right, Up);
			for (int32 Step = 0; Step < 48; ++Step)
			{
				const double Angle = UE_DOUBLE_TWO_PI * (Step % 16) / 16.0;
				const double Off = Cm * (1 + Step / 16) / 3.0;
				double Distance = Until;
				if (Look(Start + (Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle)) * Off, Along, Distance, Id) == Id)
				{
					return true;
				}
			}
			return false;
		}

		/** Whether a machine is there to the left of a ray and to the right, about level with it, and no farther than this from it. */
		bool IsAround(const FVector& Start, const FVector& Along, double Until, int32 Id, double Cm) const
		{
			const FVector Right = (Along ^ FVector::UpVector).GetSafeNormal();
			int32 Sides = 0;
			for (const double Side : { 1.0, -1.0 })
			{
				bool bThere = false;
				for (double Off = 2.5; Off <= Cm && !bThere; Off += 2.5)
				{
					for (const double Up : { 0.0, 7.0, -7.0, 14.0, -14.0 })
					{
						double Distance = Until;
						bThere |= Look(Start + Right * (Side * Off) + FVector(0.0, 0.0, Up), Along, Distance, Id) == Id;
					}
				}
				Sides += bThere ? 1 : 0;
			}
			return Sides == 2;
		}
	};

	/** The machine whose boxes come first, those that stop a player: what the crosshair went by before. */
	int32 FirstBox(const UAABuildSubsystem& Build, const FVector& Start, const FVector& Along)
	{
		int32 First = 0;
		double Nearest = 1200.0;
		TArray<FAAPiecePart> Parts;
		for (const FAAPiece& Piece : Build.GetPieces())
		{
			AABuild::GetParts(Piece, Parts);
			for (const FAAPiecePart& Part : Parts)
			{
				FVector Point;
				FVector Normal;
				float Share = 0.0f;
				if (FMath::LineExtentBoxIntersection(FBox(AABuild::GridToWorld(Part.Min), AABuild::GridToWorld(Part.Max)), Start, Start + Along * Nearest, FVector::ZeroVector, Point, Normal, Share)
					&& FVector::Dist(Start, Point) < Nearest)
				{
					Nearest = FVector::Dist(Start, Point);
					First = AABuild::IsMachine(Piece.Type) || Piece.Type == EAAPieceType::Store ? Piece.Id : 0;
				}
			}
		}
		return First;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASightModelsTest, "AboveAmbient.Build.TheCrosshairIsOnWhatOneSees", AATests::Flags)
bool FAASightModelsTest::RunTest(const FString& Parameters)
{
	using namespace AASightTest;
	if (!AAAMachineRenderer::IsAvailable())
	{
		AddInfo(TEXT("Content/Machines is not there: the machines are gray boxes, and those are looked at by another test"));
		return true;
	}
	AATests::FTestWorld World;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	if (!TestNotNull(TEXT("Build subsystem"), Build))
	{
		return false;
	}

	// Every machine there is, close together as in a hut, with a wall behind them.
	const int32 StoreId = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(-6, 4, 0), 0));
	const int32 StoveId = Build->PlacePiece(FAAPiece(EAAPieceType::Stove, FIntVector(-4, 5, 0), 0));
	const int32 PressId = Build->PlacePiece(FAAPiece(EAAPieceType::Press, FIntVector(-3, 4, 0), 0));
	const int32 AssemblerId = Build->PlacePiece(FAAPiece(EAAPieceType::Assembler, FIntVector(-1, 3, 0), 0));
	const int32 BloomeryId = Build->PlacePiece(FAAPiece(EAAPieceType::Bloomery, FIntVector(-3, 7, 0), 0));
	const int32 CrusherId = Build->PlacePiece(FAAPiece(EAAPieceType::Crusher, FIntVector(2, 4, 0), 0));
	const int32 KilnId = Build->PlacePiece(FAAPiece(EAAPieceType::Kiln, FIntVector(4, 4, 0), 0));
	Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(-1, 9, 0), 1));
	Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(3, 9, 0), 1));
	for (const int32 Id : { StoreId, StoveId, PressId, AssemblerId, BloomeryId, CrusherId, KilnId })
	{
		TestTrue(FString::Printf(TEXT("piece %d stands there and has its triangles"), Id), Id != 0 && Build->GetMachineRenderer() && Build->GetMachineRenderer()->HasTriangles(Id));
	}
	const FPicture Picture(*Build);
	if (!TestTrue(TEXT("The meshes as modelled can be read"), Picture.Triangles > 50000))
	{
		return false;
	}

	// From where a player stands, all over the machines and past them.
	FRandomStream Random(20261225);
	constexpr double Reach = 1200.0;
	int32 Rays = 0;
	int32 OnMachine = 0;
	int32 Wrong = 0;
	int32 WrongBefore = 0;
	int32 Beside = 0;
	int32 Around = 0;
	int32 AroundChecked = 0;
	TArray<double> Off;
	double SeeSeconds = 0.0;
	double UseSeconds = 0.0;
	for (; Rays < 4000; ++Rays)
	{
		const FVector Start(Random.FRandRange(-800.0, 900.0), Random.FRandRange(-250.0, 230.0), 165.0);
		const FVector At(Random.FRandRange(-650.0, 750.0), Random.FRandRange(300.0, 800.0), Random.FRandRange(0.0, 320.0));
		const FVector Along = (At - Start).GetSafeNormal();
		// The machines from the picture; the ground and the walls are plain enough to ask the game.
		double Distance = Reach;
		int32 Expected = Picture.Look(Start, Along, Distance);
		const double Ground = Along.Z < 0.0 ? -Start.Z / Along.Z : Reach;
		if (Expected == 0 || Ground < Distance)
		{
			Expected = 0;
		}
		FAASight Sight;
		double Then = FPlatformTime::Seconds();
		const bool bSees = Build->See(Start, Along, Reach, Sight);
		SeeSeconds += FPlatformTime::Seconds() - Then;
		Then = FPlatformTime::Seconds();
		const int32 ForUse = Build->PickForUse(Start, Along, Reach);
		UseSeconds += FPlatformTime::Seconds() - Then;
		OnMachine += Expected != 0 ? 1 : 0;
		if (Expected != 0 && Sight.MachineId == Expected)
		{
			Off.Add(FMath::Abs(Sight.DistanceCm - Distance));
			TestTrue(TEXT("the surface looks back at the eye"), bSees && (Sight.Normal | Along) <= 0.0);
			TestEqual(TEXT("E means what one sees"), ForUse, Expected);
			TestEqual(TEXT("so does the remover"), Build->PickPiece(Start, Along, Reach), Expected);
		}
		Wrong += Sight.MachineId != Expected ? 1 : 0;
		WrongBefore += FirstBox(*Build, Start, Along) != Expected ? 1 : 0;

		// Where one sees none: what is a hand's breadth beside the crosshair, or to both sides of it, and nothing else.
		if (Expected == 0 && Sight.MachineId == 0 && Beside + Around < 150)
		{
			const double Until = FMath::Min(Ground, Sight.DistanceCm);
			if (ForUse != 0)
			{
				// The game's rays are as wide there as a hand, and so reach that much farther too.
				const bool bBeside = Picture.IsBeside(Start, Along, Until + 16.0, ForUse, 16.0);
				const bool bAround = !bBeside && Picture.IsAround(Start, Along, Until + 16.0, ForUse, 135.0);
				Beside += bBeside ? 1 : 0;
				Around += bAround ? 1 : 0;
				TestTrue(FString::Printf(TEXT("ray %d from %s along %s: nothing there, but %s near"), Rays, *Start.ToString(), *Along.ToString(), AABuild::TypeId(Build->FindPiece(ForUse)->Type)), bBeside || bAround);
			}
			else if (AroundChecked < 60)
			{
				++AroundChecked;
				for (const int32 Id : { StoreId, StoveId, PressId, AssemblerId, BloomeryId, CrusherId, KilnId })
				{
					TestFalse(FString::Printf(TEXT("ray %d from %s along %s: no answer, though it is a finger's breadth beside %d"), Rays, *Start.ToString(), *Along.ToString(), Id), Picture.IsBeside(Start, Along, Until - 30.0, Id, 4.0));
				}
			}
		}
	}
	Off.Sort();
	const double Half = Off[Off.Num() / 2];
	const double Most = Off[FMath::FloorToInt32(Off.Num() * 0.99)];
	AddInfo(FString::Printf(TEXT("%d rays, %d on a machine by its %d triangles; %d go wrong (%.1f %%), by the boxes it would be %d (%.1f %%). Depth off by %.2f cm in the middle, %.1f cm at 99 %%. On none, E means one beside the crosshair %d times, one around it %d times"),
		Rays, OnMachine, Picture.Triangles, Wrong, 100.0 * Wrong / Rays, WrongBefore, 100.0 * WrongBefore / Rays, Half, Most, Beside, Around));
	AddInfo(FString::Printf(TEXT("One look %.1f us, one question what E means %.1f us"), 1.0e6 * SeeSeconds / Rays, 1.0e6 * UseSeconds / Rays));
	TestTrue(TEXT("many rays on machines"), OnMachine > 1500);
	TestTrue(FString::Printf(TEXT("nearly all name what is there: %d of %d don't"), Wrong, Rays), Wrong < Rays * 0.02);
	TestTrue(TEXT("and where it is"), Half < 1.0);
	TestTrue(TEXT("some are only near it, some in the middle of it"), Beside > 20 && Around > 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAASightToolTest, "AboveAmbient.Tool.OneBuildsPastAMachine", AATests::Flags)
bool FAASightToolTest::RunTest(const FString& Parameters)
{
	using namespace AASightTest;
	AATests::FTestWorld World;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	FString Error;
	const AAAPlayerController* Controller = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(-2000.0, -2000.0, 200.0)));
	UAABuildToolComponent* Tool = Controller ? Controller->GetBuildTool() : nullptr;
	if (!TestTrue(TEXT("A player with a build tool"), Build && Tool))
	{
		return false;
	}
	World.Tick(2);
	Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(-20, -20, 0)));
	const int32 PressId = Build->PlacePiece(FAAPiece(EAAPieceType::Press, FIntVector(0, 0, 0)));
	const bool bModels = Build->GetMachineRenderer() && Build->GetMachineRenderer()->HasTriangles(PressId);
	const FPicture Picture(*Build);

	// Over and past a press to the ground behind it, from in front of it.
	const FVector Eye(130.0, -260.0, 165.0);
	Tool->SelectPiece(EAAPieceType::Foundation);
	int32 Past = 0;
	int32 ThroughItsBox = 0;
	for (double X = -150.0; X <= 350.0; X += 10.0)
	{
		for (double Y = 260.0; Y <= 600.0; Y += 20.0)
		{
			const FVector Ground(X, Y, 0.0);
			const FVector Along = (Ground - Eye).GetSafeNormal();
			double Distance = FVector::Dist(Eye, Ground);
			const bool bFree = bModels ? Picture.Look(Eye, Along, Distance) == 0 : FirstBox(*Build, Eye, Along) == 0;
			if (!bFree)
			{
				continue;
			}
			Tool->UpdateAim(Eye, Along);
			const FVector2D Corner = FVector2D(Tool->GetCandidate().Origin.X, Tool->GetCandidate().Origin.Y) * AABuild::CellCm;
			++Past;
			ThroughItsBox += FirstBox(*Build, Eye, Along) != 0 ? 1 : 0;
			TestTrue(FString::Printf(TEXT("A foundation lies where one looks, at %.0f %.0f"), X, Y), Tool->HasCandidate() && X >= Corner.X - 51.0 && X <= Corner.X + 451.0 && Y >= Corner.Y - 51.0 && Y <= Corner.Y + 451.0);
		}
	}
	AddInfo(FString::Printf(TEXT("%d places behind the press seen, %d of them through the box that stops a player"), Past, ThroughItsBox));
	TestTrue(TEXT("Many places behind it are seen"), Past > 100 && (!bModels || ThroughItsBox > 10));

	// A stove aimed at the press stands right before it, whichever way the surface looks that one sees there.
	Tool->SelectPiece(EAAPieceType::Stove);
	for (double X = 20.0; X <= 180.0; X += 10.0)
	{
		for (double Z = 20.0; Z <= 150.0; Z += 10.0)
		{
			const FVector Along = (FVector(X, 100.0, Z) - Eye).GetSafeNormal();
			FAASight Sight;
			if (Build->See(Eye, Along, 1200.0, Sight) && Sight.MachineId == PressId)
			{
				Tool->UpdateAim(Eye, Along);
				TestTrue(FString::Printf(TEXT("A stove before the press, aimed at %.0f %.0f: %s"), X, Z, *Tool->GetBlockedReason()), Tool->HasCandidate() && Tool->GetCandidate().Origin.Y == -1 && Build->CanPlace(Tool->GetCandidate()));
			}
		}
	}
	return true;
}

#endif  // WITH_DEV_AUTOMATION_TESTS
