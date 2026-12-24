#include "AABridgeRig.h"

#if WITH_DEV_AUTOMATION_TESTS

// Part B, point 6 of spec 004: the game with pieces gives what the simulation gives by itself. This file sets
// up bare simulations to compare with, so it is the one test file of the game that includes the sim's headers.
#include "AASimWorld.h"

#include "AAEconomySubsystem.h"
#include "AAGameSettings.h"
#include "AAPieceYard.h"

namespace AABridgeProof
{
	/** The world of the bridge's tests, and a look into its sim. */
	struct FGame : AATests::FBridgeRig
	{
		using FBridgeRig::FBridgeRig;
		const FAASimWorld& Sim() const { return *Heat->GetSimForTests(); }
	};

	/** Cells of two worlds, over the whole box, whose temperature is not the same to the last bit; and the largest difference. */
	int32 CountDifferent(const FAASimWorld& A, const FAASimWorld& B, float& OutLargest)
	{
		int32 Different = 0;
		OutLargest = 0.0f;
		const FIntVector Size = UAAHeatBridgeSubsystem::GetSimBox().Max - UAAHeatBridgeSubsystem::GetSimBox().Min;
		TArray<float> InA;
		TArray<float> InB;
		for (int32 Z = 0; Z < Size.Z; ++Z)
		{
			A.Heat.CopySlice(Z, 0, 0, Size.X, Size.Y, InA);
			B.Heat.CopySlice(Z, 0, 0, Size.X, Size.Y, InB);
			if (InA.Num() != InB.Num())
			{
				return MAX_int32;
			}
			for (int32 Index = 0; Index < InA.Num(); ++Index)
			{
				Different += InA[Index] != InB[Index] ? 1 : 0;
				OutLargest = FMath::Max(OutLargest, FMath::Abs(InA[Index] - InB[Index]));
			}
		}
		return Different;
	}

	/** Everything the two books of the sim keep track of: see FProcessBooks in the sim's own tests. */
	struct FBooks
	{
		double Kg = 0.0;      // in stores, in machines, gone as gas and gone as smoke
		double Joules = 0.0;  // in cells, walls, goods and hearths, gone outdoors, with gas, with smoke and up the flue, less what fuel, recipes, building and new hearths gave

		explicit FBooks(const FAASimWorld& Sim)
		{
			const FAAProcessSystem& P = Sim.Processes;
			Kg = P.GetMassInStores() + P.GetMassInBuffers() + P.GetMassVented() + P.GetMassBurnt();
			Joules = Sim.Heat.GetTotalEnergy() + Sim.Heat.GetEnergyLostToAmbient() - Sim.Heat.GetBooks().FromBuilding + P.GetEnergyInStores() + P.GetEnergyInBuffers()
				+ P.GetHearthJoules() - P.GetHearthJoulesAdded() + P.GetEnergyVented() + P.GetFlueJoules() - P.GetFuelJoules() - P.GetRecipeJoules();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProofTableTest, "AboveAmbient.Proof.TheHutOfTable4FromPieces", AATests::Flags)
bool FAAProofTableTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeProof;
	// The hut of table 4 with one bloomery, as a player builds it, with the steady heat of the table in its
	// machines. Its numbers with a bloomery's hearth, which the table leaves out and which takes a part of the
	// first hours' heat, come from the reference program with that hearth added (4,000 J/K behind 15.6 W/K).
	struct FRow
	{
		const TCHAR* Name;
		bool bDoor;
		double Table[4];
		double WithHearth[4];
	};
	const FRow Rows[] = {
		{ TEXT("shut"), false, { 7.68, 27.93, 28.23, 36.43 }, { 7.16, 26.56, 27.80, 36.33 } },
		{ TEXT("door opened"), true, { 3.79, 7.05, -0.40, 13.79 }, { 3.44, 6.60, -0.45, 13.75 } } };
	const double Until[4] = { 18.0, 22.0, 29.0, 38.0 };
	const TCHAR* Names[4] = { TEXT("18:00"), TEXT("22:00"), TEXT("05:00"), TEXT("14:00") };

	for (const FRow& Row : Rows)
	{
		FGame Game(17.0);
		if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
		{
			return false;
		}
		for (const FAAPiece& Piece : FAAPieceYard::GetWorkshop(FIntVector(0, 0, 0)))
		{
			TestTrue(FString::Printf(TEXT("%s placed"), AABuild::TypeId(Piece.Type)), Game.Build->PlacePiece(Piece) != 0);
		}
		const TPair<EAAPieceType, double> Heaters[] = { { EAAPieceType::Bloomery, 18000.0 }, { EAAPieceType::Crusher, 750.0 }, { EAAPieceType::Press, 4800.0 }, { EAAPieceType::Assembler, 1200.0 } };
		for (const TPair<EAAPieceType, double>& Heater : Heaters)
		{
			const int32 Machine = Game.Find(Heater.Key);
			TestTrue(TEXT("Steady heat"), Game.Heat->SetRecipes(Machine, {}) && Game.Heat->SetSteadyHeat(Machine, Heater.Value));
		}
		if (Row.bDoor)
		{
			TestTrue(TEXT("The door opens"), Game.Build->SetDoorOpen(Game.Find(EAAPieceType::DoorWall), true));
		}
		const FVector Middle = AABuild::GridToWorld(FVector(3.5, 6.5, 1.5));
		double Hours = 17.0;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			// The clock's hour is 100 s of the sim at 40 minutes a day.
			Game.Heat->AdvanceSim((Until[Index] - Hours) * UAAGameSettings::Get().DayLengthMinutes * 60.0 / 24.0, /*bAdvanceClock*/ true);
			Hours = Until[Index];
			FAARoomView Room;
			TestTrue(TEXT("The hut is a room"), Game.Heat->GetRoomView(Middle, Room) && Room.Kind == FAARoomView::EKind::Room);
			TestEqual(TEXT("The clock"), Game.Clock->GetHours(), FMath::Fmod(Hours, 24.0), 0.002);
			AddInfo(FString::Printf(TEXT("%s at %s: %.2f C, reference with a hearth %.2f, table %.2f"), Row.Name, Names[Index], Room.Celsius, Row.WithHearth[Index], Row.Table[Index]));
			TestEqual(FString::Printf(TEXT("%s at %s"), Row.Name, Names[Index]), Room.Celsius, Row.WithHearth[Index], 0.3);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProofBareSimTest, "AboveAmbient.Proof.PiecesGiveWhatTheSimGivesAlone", AATests::Flags)
bool FAAProofBareSimTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeProof;
	// The workshop from pieces in the game, and the same hut set up in a simulation by hand: at work on real ore
	// and charcoal, side by side for 6,000 steps, through an opened door and an opened vent.
	FGame Game(17.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	FAAGoods Goods = { { TEXT("hematite_ore"), 200.0 }, { TEXT("crushed_hematite"), 80.0 }, { TEXT("charcoal"), 150.0 }, { TEXT("iron_plate"), 6.0 }, { TEXT("iron_rod"), 14.0 } };
	for (const FAAPiece& Piece : FAAPieceYard::GetWorkshop(FIntVector(-3, 2, 0)))
	{
		TestTrue(FString::Printf(TEXT("%s placed"), AABuild::TypeId(Piece.Type)), Game.Build->PlacePiece(Piece) != 0);
	}
	TestTrue(TEXT("Goods"), Game.Heat->PutGoods(Game.Find(EAAPieceType::Store), Goods));

	FAAMaterialTable Materials;
	FAAWallTable Walls;
	FAAComponentTable Components;
	FAAItemTable Items;
	FAABuildingTable Buildings;
	FAARecipeTable Recipes;
	FString Error;
	if (!TestTrue(TEXT("The data loads"), Materials.LoadDefault(Error) && Walls.LoadDefault(Error) && Components.LoadDefault(Error)
		&& Items.LoadDefault(Components, Error) && Buildings.LoadDefault(Error) && Recipes.LoadDefault(Components, Items, Buildings, Error)))
	{
		AddError(Error);
		return false;
	}
	FAAHeatParams Params;
	Params.bRooms = true;
	Params.AmbientTemperature = Game.Sim().Heat.GetParams().AmbientTemperature;
	Params.DeepGroundTemperature = static_cast<float>(-12.0 + 273.15);
	FAASimWorld Alone;
	TestTrue(TEXT("A simulation by itself"), Alone.Heat.Init(Materials, Params) && Alone.Heat.SetWallTypes(Walls) && Alone.Processes.Init(Components, Items, Buildings, Recipes));
	const int32 Timber = Walls.Find(TEXT("timber_plank"));
	// The corner (-3, 2, 0) of the build grid is cell (61, 66, 2) of the sim: 64, 64 and 2 further.
	const FIntVector O(61, 66, 2);
	auto At = [&O](int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1) { return FAACellBox(O + FIntVector(X0, Y0, Z0), O + FIntVector(X1, Y1, Z1)); };
	Alone.Heat.AddFoundation(At(0, 0, -1, 8, 12, 0));
	// Four walls and a roof, on the low faces of these cells. The floor is the foundation's own.
	Alone.Heat.SetWalls(At(0, 0, 0, 1, 12, 4), EAAAxis::X, Timber);
	Alone.Heat.SetWalls(At(8, 0, 0, 9, 12, 4), EAAAxis::X, Timber);
	Alone.Heat.SetWalls(At(0, 0, 0, 8, 1, 4), EAAAxis::Y, Timber);
	Alone.Heat.SetWalls(At(0, 12, 0, 8, 13, 4), EAAAxis::Y, Timber);
	Alone.Heat.SetWalls(At(0, 0, 4, 8, 12, 5), EAAAxis::Z, Timber);
	const FAAPiece* DoorPiece = Game.Build->FindPiece(Game.Find(EAAPieceType::DoorWall));
	const FAAPiece* VentPiece = Game.Build->FindPiece(Game.Find(EAAPieceType::RoofVent));
	const FIntVector Shift = O - FIntVector(-3, 2, 0);
	auto Hole = [&Shift](const FAAPiece& Piece)
	{
		const FAAFaceBox Faces = AABuild::GetOpeningFaces(Piece);
		return FAACellBox(Faces.Cells.Min + Shift, Faces.Cells.Max + Shift);
	};
	const int32 Door = Alone.Heat.AddOpening(FAAOpening::OnFaces(Hole(*DoorPiece), EAAAxis::X, Timber));
	const int32 Vent = Alone.Heat.AddOpening(FAAOpening::OnFaces(Hole(*VentPiece), EAAAxis::Z, Timber));
	const int32 Store = Alone.Processes.AddStore();
	auto AddMachine = [&](const TCHAR* Building, const FAACellBox& Cells, std::initializer_list<const TCHAR*> List)
	{
		const int32 Machine = Alone.Processes.AddMachine(Alone.Heat, Buildings.Find(Building), Cells);
		TArray<int32> Numbers;
		for (const TCHAR* Name : List)
		{
			Numbers.Add(Recipes.Find(Name));
		}
		TestTrue(TEXT("A machine by hand"), Machine >= 0 && Alone.Processes.LinkStore(Machine, Store) && Alone.Processes.SetRecipes(Machine, Numbers));
	};
	AddMachine(TEXT("shaft_furnace"), At(0, 0, 0, 2, 2, 3), { TEXT("iron_bloom") });
	AddMachine(TEXT("crusher"), At(6, 0, 0, 8, 3, 2), { TEXT("crushed_ore") });
	AddMachine(TEXT("press"), At(0, 9, 0, 2, 11, 3), { TEXT("iron_plate_and_rod"), TEXT("wrought_iron"), TEXT("copper_wire") });
	AddMachine(TEXT("assembler"), At(5, 9, 0, 8, 12, 2), { TEXT("frame"), TEXT("coil") });
	TestTrue(TEXT("A door and a vent by hand"), Door >= 0 && Vent >= 0);
	for (const FAAGoodsLine& Line : Goods.Lines)
	{
		FAALot Lot = Items.MakeLot(Items.Find(*Line.Item.ToString()), Line.Quantity, Params.AmbientTemperature);
		Alone.Processes.Put(Store, Lot);
	}

	// Step by step, with the outdoors the game's clock gives.
	int32 FirstDifferent = -1;
	int32 Steps = 0;
	float Largest = 0.0f;
	const FDelegateHandle Handle = Game.Heat->OnSimStepped.AddLambda([&](double Seconds)
	{
		Alone.Heat.SetAmbientTemperature(Game.Sim().Heat.GetParams().AmbientTemperature);
		Alone.Step(static_cast<float>(Seconds));
		++Steps;
		if (FirstDifferent < 0 && Steps % 100 == 0 && CountDifferent(Game.Sim(), Alone, Largest) > 0)
		{
			FirstDifferent = Steps;
		}
	});
	Game.Heat->AdvanceSim(400.0, true);
	Game.Build->SetDoorOpen(DoorPiece->Id, true);
	Alone.Heat.SetOpeningOpen(Door, true);
	Game.Heat->AdvanceSim(100.0, true);
	Game.Build->SetDoorOpen(VentPiece->Id, true);
	Alone.Heat.SetOpeningOpen(Vent, true);
	Game.Heat->AdvanceSim(100.0, true);
	Game.Heat->OnSimStepped.Remove(Handle);
	TestEqual(TEXT("Steps side by side"), Steps, 6000);
	TestEqual(FString::Printf(TEXT("The first step after which a cell differed in the last bit (by up to %g K); -1 for never"), Largest), FirstDifferent, -1);

	// And the machines have done the same work.
	const FAAProcessSystem& Mine = Game.Sim().Processes;
	TestEqual(TEXT("As many machines"), Mine.NumMachines(), Alone.Processes.NumMachines());
	for (int32 Index = 0; Index < FMath::Min(Mine.NumMachines(), Alone.Processes.NumMachines()); ++Index)
	{
		const FAAProcessMachine& A = Mine.GetMachine(Index);
		const FAAProcessMachine& B = Alone.Processes.GetMachine(Index);
		TestTrue(FString::Printf(TEXT("%s: the same batches (%lld), progress (%.3f) and hearth"), *Buildings[A.Building].Name, A.Batches, A.Progress),
			A.Building == B.Building && A.Batches == B.Batches && A.Progress == B.Progress && A.HearthJoules == B.HearthJoules && A.State == B.State);
	}
	TestTrue(TEXT("Iron was made"), Mine.GetTotalBatches(Recipes.Find(TEXT("iron_bloom"))) > 0);
	TestTrue(TEXT("The two have the same goods"), Mine.GetMassInStores() == Alone.Processes.GetMassInStores() && Mine.GetEnergyInStores() == Alone.Processes.GetEnergyInStores());
	FAARoomView Room;
	Game.Heat->GetRoomView(AABuild::GridToWorld(FVector(0.5, 8.5, 1.5)), Room);
	AddInfo(FString::Printf(TEXT("After 6 hours at work, the last two with the door open: %.2f C inside, %.2f C outdoors; machines %.1f kW, walls %.1f kW, floor %.1f kW, openings %.1f kW"),
		Room.Celsius, Game.Heat->GetAmbientCelsius(), Room.FromMachines, Room.ThroughWalls, Room.ThroughFloor, Room.ThroughOpenings));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProofOrderTest, "AboveAmbient.Proof.AnyOrderOfBuildingIsTheSame", AATests::Flags)
bool FAAProofOrderTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeProof;
	// The workshop and a stove hut beside it, built in ten orders, in some of which pieces are taken away and
	// put back: everything is as if it had been built at once.
	TArray<FAAPiece> Wanted = FAAPieceYard::GetWorkshop(FIntVector(0, 0, 0));
	Wanted.Add(FAAPiece(EAAPieceType::Foundation, FIntVector(-8, 0, 0)));
	Wanted.Add(FAAPiece(EAAPieceType::DoorWall, FIntVector(-8, 0, 0), 2));
	Wanted.Add(FAAPiece(EAAPieceType::BrickWall, FIntVector(-4, 0, 0), 0));
	Wanted.Add(FAAPiece(EAAPieceType::WallVent, FIntVector(-8, 0, 0), 3));
	Wanted.Add(FAAPiece(EAAPieceType::Wall, FIntVector(-8, 4, 0), 1));
	Wanted.Add(FAAPiece(EAAPieceType::Roof, FIntVector(-8, 0, AABuild::WallHeight)));
	Wanted.Add(FAAPiece(EAAPieceType::Stove, FIntVector(-6, 1, 0)));
	Wanted.Add(FAAPiece(EAAPieceType::Store, FIntVector(-12, 6, 0)));

	auto Raise = [&](FGame& Game, int32 Seed)
	{
		FRandomStream Random(Seed);
		TArray<FAAPiece> ToPlace = Wanted;
		if (Seed != 0)
		{
			for (int32 Index = ToPlace.Num() - 1; Index > 0; --Index)
			{
				ToPlace.Swap(Index, Random.RandRange(0, Index));
			}
		}
		int32 Removed = 0;
		for (int32 Turn = 0; Turn < 400 && ToPlace.Num() > 0; ++Turn)
		{
			const FAAPiece Next = ToPlace[0];
			ToPlace.RemoveAt(0);
			TestTrue(FString::Printf(TEXT("Order %d: %s placed"), Seed, AABuild::TypeId(Next.Type)), Game.Build->PlacePiece(Next) != 0);
			if (Seed != 0 && Turn < 60 && Random.FRand() < 0.4f)
			{
				// One of those that stand already goes, and is put back later.
				const FAAPiece Gone = Game.Build->GetPieces()[Random.RandRange(0, Game.Build->GetPieces().Num() - 1)];
				Game.Build->RemovePiece(Gone.Id);
				ToPlace.Add(FAAPiece(Gone.Type, Gone.Origin, Gone.Rotation));
				++Removed;
			}
			if (Seed != 0 && Random.FRand() < 0.2f)
			{
				// A door is opened and shut again in passing.
				if (const int32 Door = Game.Find(EAAPieceType::DoorWall))
				{
					Game.Build->SetDoorOpen(Door, true);
					Game.Build->SetDoorOpen(Door, false);
				}
			}
		}
		TestEqual(FString::Printf(TEXT("Order %d: all is there"), Seed), Game.Build->GetPieces().Num(), Wanted.Num());
		for (const FAAPiece& Piece : Game.Build->GetPieces())
		{
			if (Piece.Type == EAAPieceType::Store && Piece.Origin.X > 0)
			{
				Game.Heat->PutGoods(Piece.Id, { { TEXT("crushed_hematite"), 80.0 }, { TEXT("charcoal"), 100.0 }, { TEXT("soft_copper"), 10.0 } });
			}
			else if (Piece.Type == EAAPieceType::Store)
			{
				Game.Heat->PutGoods(Piece.Id, { { TEXT("timber"), 50.0 } });
			}
			else if (Piece.Type == EAAPieceType::Stove)
			{
				Game.Heat->SetMachineOn(Piece.Id, true);
			}
		}
		return Removed;
	};
	auto Run = [](FGame& Game)
	{
		Game.Heat->AdvanceSim(100.0, true);
		Game.Build->SetDoorOpen(Game.Build->GetPieces().FindByPredicate([](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::DoorWall && Piece.Origin.X == 0; })->Id, true);
		Game.Heat->AdvanceSim(100.0, true);
	};
	FGame First(18.0);
	if (!TestTrue(TEXT("The bridge is ready"), First.Heat->IsReady()))
	{
		return false;
	}
	Raise(First, 0);
	Run(First);
	TestTrue(TEXT("There was heat"), First.See(First.Find(EAAPieceType::Bloomery)).HearthCelsius > 1000.0 && First.See(First.Find(EAAPieceType::Stove)).FireKilowatts > 5.0);
	int32 Removed = 0;
	for (int32 Seed = 1; Seed <= 10; ++Seed)
	{
		FGame Game(18.0);
		Removed += Raise(Game, Seed);
		Run(Game);
		float Largest = 0.0f;
		const int32 Different = CountDifferent(First.Sim(), Game.Sim(), Largest);
		TestEqual(FString::Printf(TEXT("Order %d: cells that differ in the last bit (by up to %g K)"), Seed, Largest), Different, 0);
	}
	AddInfo(FString::Printf(TEXT("Ten orders of %d pieces, %d pieces taken away and put back"), Wanted.Num(), Removed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProofSwapTest, "AboveAmbient.Proof.AWallSwappedKeepsTheAirInside", AATests::Flags)
bool FAAProofSwapTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeProof;
	// What is taken away and put in its place between two steps of the sim is one change: no hole, no draught.
	// Whoever swaps a wall for one with a vent on a cold night must not lose the warm air by it.
	FGame Game(0.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	FAAPieceYard::PlaceWorkshop(*Game.Build, FIntVector::ZeroValue);
	Game.Heat->AdvanceSim(600.0, false);
	const FIntVector Middle(4, 6, 1);
	const double Outdoors = Game.Heat->GetAmbientCelsius();
	auto At = [&Game](EAAPieceType Type, const FIntVector& Origin)
	{
		const FAAPiece* Found = Game.Build->GetPieces().FindByPredicate([&](const FAAPiece& Piece) { return Piece.Type == Type && Piece.Origin == Origin; });
		return Found ? Found->Id : 0;
	};
	struct FSwap
	{
		EAAPieceType Old;
		EAAPieceType New;
		FIntVector Origin;
		uint8 Rotation;
	};
	const FSwap Swaps[] = {
		{ EAAPieceType::Wall, EAAPieceType::WallVent, FIntVector(8, 4, 0), 0 },
		{ EAAPieceType::WallVent, EAAPieceType::BrickWall, FIntVector(8, 4, 0), 0 },
		{ EAAPieceType::DoorWall, EAAPieceType::Wall, FIntVector(0, 4, 0), 2 },
		{ EAAPieceType::Wall, EAAPieceType::DoorWall, FIntVector(0, 4, 0), 2 },
		{ EAAPieceType::Roof, EAAPieceType::RoofVent, FIntVector(0, 0, AABuild::WallHeight), 0 },
	};
	for (const FSwap& Swap : Swaps)
	{
		const FString What = FString::Printf(TEXT("%s for %s"), AABuild::TypeId(Swap.New), AABuild::TypeId(Swap.Old));
		const double Before = Game.Room(Middle).Celsius;
		TestTrue(FString::Printf(TEXT("%s: %.2f C before, %.2f outdoors"), *What, Before, Outdoors), Before > Outdoors + 25.0);
		TestTrue(What + TEXT(": taken away"), Game.Build->RemovePiece(At(Swap.Old, Swap.Origin)));
		TestTrue(What + TEXT(": put in its place"), Game.Build->PlacePiece(FAAPiece(Swap.New, Swap.Origin, Swap.Rotation)) != 0);
		Game.Heat->AdvanceSim(0.1, false);
		const FAARoomView Room = Game.Room(Middle);
		TestTrue(FString::Printf(TEXT("%s: %.2f C a step later"), *What, Room.Celsius), Room.Kind == FAARoomView::EKind::Room && FMath::Abs(Room.Celsius - Before) < 0.2);
	}

	// With a step in between it is a hole of 4 x 4 m, and the warm air is gone.
	Game.Build->RemovePiece(At(EAAPieceType::BrickWall, FIntVector(8, 4, 0)));
	Game.Heat->AdvanceSim(0.1, false);
	Game.Build->PlacePiece(FAAPiece(EAAPieceType::Wall, FIntVector(8, 4, 0), 0));
	Game.Heat->AdvanceSim(0.1, false);
	const double After = Game.Room(Middle).Celsius;
	TestTrue(FString::Printf(TEXT("With a step in between: %.2f C"), After), After < Outdoors + 5.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProofBooksTest, "AboveAmbient.Proof.NothingIsLostInAnHourOfBuilding", AATests::Flags)
bool FAAProofBooksTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeProof;
	// An hour of the sim, a day and a half by the clock, in which a workshop is at work and changed all the
	// time: machines go in the middle of their batches and come back elsewhere, walls and roofs too, and the
	// store everything comes from is taken away. Every kilogram, every piece and every joule stays in the books.
	FGame Game(16.5);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	for (const FAAPiece& Piece : FAAPieceYard::GetWorkshop(FIntVector(0, 0, 0)))
	{
		Game.Build->PlacePiece(Piece);
	}
	const int32 Kiln = Game.Place(EAAPieceType::Kiln, 12, 2);
	const int32 Stove = Game.Place(EAAPieceType::Stove, 3, 5);
	const int32 Yard = Game.Place(EAAPieceType::Store, 14, 8);
	TestTrue(TEXT("More pieces"), Kiln != 0 && Stove != 0 && Yard != 0);
	TestTrue(TEXT("The kiln burns charcoal of timber"), Game.Heat->SetRecipes(Kiln, { TEXT("charcoal"), TEXT("bricks") }) && Game.Heat->SetMachineOn(Stove, true));
	const FAAGoods Start = { { TEXT("timber"), 4000.0 }, { TEXT("hematite_ore"), 1500.0 }, { TEXT("charcoal"), 900.0 }, { TEXT("clay"), 200.0 }, { TEXT("soft_copper"), 12.0 } };
	TestTrue(TEXT("Goods in one store"), Game.Heat->PutGoods(Game.Find(EAAPieceType::Store), Start));

	auto CountAll = [&Game](FName Item)
	{
		double Sum = 0.0;
		for (const FAAPiece& Piece : Game.Build->GetPieces())
		{
			Sum += Piece.Type == EAAPieceType::Store ? Game.Heat->CountGoods(Piece.Id, Item) : AABuild::IsMachine(Piece.Type) ? Game.See(Piece.Id).Inside.Count(Item) : 0.0;
		}
		return Sum;
	};
	FBooks Before(Game.Sim());
	// The sledge comes at 07:30 with goods as warm as the outdoors.
	FAAGoods Came = Start;
	const FDelegateHandle Sledge = Game.World->GetSubsystem<UAAEconomySubsystem>()->OnSledge.AddLambda([&](const FAAGoods& Goods)
	{
		const FAAItemTable& Items = Game.Sim().Processes.GetItems();
		for (const FAAGoodsLine& Line : Goods.Lines)
		{
			const FAALot Lot = Items.MakeLot(Items.Find(*Line.Item.ToString()), Line.Quantity, Game.Sim().Heat.GetParams().AmbientTemperature);
			Before.Kg += Items.MassOf(Lot);
			Before.Joules += Lot.Energy;
		}
		Came.Add(Goods);
	});
	double WorstKg = 0.0;
	double WorstJoules = 0.0;
	double WorstMove = 0.0;
	int32 MidBatch = 0;
	int32 MachinesMoved = 0;
	int32 StoresMoved = 0;
	int32 PanelsMoved = 0;
	FRandomStream Random(20261225);
	const double Total = FMath::Abs(Before.Joules);
	auto LookIntoTheBooks = [&]()
	{
		const FBooks Now(Game.Sim());
		WorstKg = FMath::Max(WorstKg, FMath::Abs(Now.Kg - Before.Kg));
		WorstJoules = FMath::Max(WorstJoules, FMath::Abs(Now.Joules - Before.Joules) / Total);
	};
	for (int32 Round = 0; Round < 180; ++Round)
	{
		Game.Heat->AdvanceSim(20.0, true);
		LookIntoTheBooks();

		// Every second time a machine, else any piece.
		TArray<FAAPiece> Pieces = Game.Build->GetPieces();
		if (Random.FRand() < 0.5f)
		{
			Pieces.RemoveAll([](const FAAPiece& Piece) { return !AABuild::IsMachine(Piece.Type); });
		}
		const FAAPiece Chosen = Pieces[Random.RandRange(0, Pieces.Num() - 1)];
		if (Chosen.Type == EAAPieceType::Store && Random.FRand() < 0.5f)
		{
			continue;
		}
		const bool bMachine = AABuild::IsMachine(Chosen.Type);
		const FAAMachineView View = bMachine ? Game.See(Chosen.Id) : FAAMachineView();
		const double Charcoal = CountAll(TEXT("charcoal"));
		const double Ore = CountAll(TEXT("crushed_hematite"));
		TestTrue(TEXT("Taken away"), Game.Build->RemovePiece(Chosen.Id));
		WorstMove = FMath::Max3(WorstMove, FMath::Abs(CountAll(TEXT("charcoal")) - Charcoal), FMath::Abs(CountAll(TEXT("crushed_hematite")) - Ore));
		MidBatch += !View.Recipe.IsNone() && View.Progress > 0.0 ? 1 : 0;
		(bMachine ? MachinesMoved : Chosen.Type == EAAPieceType::Store ? StoresMoved : PanelsMoved) += 1;
		LookIntoTheBooks();
		if (Random.FRand() < 0.5f)
		{
			Game.Heat->AdvanceSim(3.0, true);
			LookIntoTheBooks();
		}
		FAAPiece Back(Chosen.Type, Chosen.Origin, Chosen.Rotation);
		if (bMachine && Random.FRand() < 0.5f)
		{
			// Some metres further, outdoors.
			Back.Origin = FIntVector(-12 + Random.RandRange(0, 3), Random.RandRange(-12, 12), 0);
			Back.Origin = Game.Build->CanPlace(Back) ? Back.Origin : Chosen.Origin;
		}
		const int32 Id = Game.Build->PlacePiece(Back);
		TestTrue(FString::Printf(TEXT("%s put back"), AABuild::TypeId(Chosen.Type)), Id != 0);
		if (bMachine)
		{
			Game.Heat->SetRecipes(Id, View.Recipes);
			Game.Heat->SetMachineOn(Id, true);
		}
		if (AABuild::HasOpening(Chosen.Type))
		{
			Game.Build->SetDoorOpen(Id, Random.FRand() < 0.5f);
		}
		LookIntoTheBooks();
	}
	Game.World->GetSubsystem<UAAEconomySubsystem>()->OnSledge.Remove(Sledge);
	const FAAProcessSystem& P = Game.Sim().Processes;
	AddInfo(FString::Printf(TEXT("%d machines (%d in the middle of a batch), %d stores and %d other pieces moved in %.0f s; off by at most %.2g kg of %.0f, %.2g of the heat; moving goods changed their number by at most %.2g"),
		MachinesMoved, MidBatch, StoresMoved, PanelsMoved, Game.Heat->GetStepCount() * 0.1, WorstKg, Before.Kg, WorstJoules, WorstMove));
	TestTrue(TEXT("Machines were taken away at work, and stores with goods in them"), MidBatch >= 10 && StoresMoved >= 3 && PanelsMoved >= 30);
	TestTrue(FString::Printf(TEXT("Every kilogram is there (off by %.2g kg)"), WorstKg), WorstKg <= 1.0e-6);
	TestTrue(FString::Printf(TEXT("Every joule is there (off by %.2g of all)"), WorstJoules), WorstJoules <= 1.0e-9);
	TestTrue(FString::Printf(TEXT("Taking pieces away leaves the number of things alone (off by %.2g)"), WorstMove), WorstMove <= 1.0e-6);

	// Item by item: what came, less what batches used, and what they made. Used is exact. How much is made
	// follows from what is in the goods, so the table's round number stands for it: a bloom may be 1.02.
	double Burnt = 0.0;
	double MadeOff = 0.0;
	for (int32 Index = 0; Index < P.GetItems().Num(); ++Index)
	{
		const FAAItem& Item = P.GetItems()[Index];
		double Should = Came.Count(FName(*Item.Name));
		double Made = 0.0;
		for (int32 Recipe = 0; Recipe < P.GetRecipes().Num(); ++Recipe)
		{
			const double Batches = static_cast<double>(P.GetTotalBatches(Recipe));
			for (const FAARecipeInput& Input : P.GetRecipes()[Recipe].Inputs)
			{
				Should -= Input.Item == Index ? Batches * Input.Amount : 0.0;
			}
			for (const FAARecipeOutput& Output : P.GetRecipes()[Recipe].Outputs)
			{
				Made += Output.Item == Index ? Batches * Output.Amount : 0.0;
			}
		}
		Should += Made;
		const double Is = CountAll(FName(*Item.Name));
		const double Off = Made > 0.0 ? 0.05 * Made + 1.0e-6 : 1.0e-6;
		if (Item.FuelHeat > 0.0)
		{
			TestTrue(FString::Printf(TEXT("%s: none came from nowhere (%.6f of %.6f)"), *Item.Name, Is, Should), Is <= Should + Off);
			Burnt += Should - Is;
			MadeOff += Off;
		}
		else
		{
			TestEqual(FString::Printf(TEXT("%s: as many as came and were made, less those used"), *Item.Name), Is, Should, Off);
		}
	}
	TestEqual(TEXT("Timber and charcoal that are gone were burnt"), Burnt, P.GetMassBurnt(), MadeOff);
	TestTrue(FString::Printf(TEXT("Work was done: %.0f blooms, %.0f bars, %.0f kg of charcoal"), Game.Heat->GetMadeSoFar(TEXT("iron_bloom")), Game.Heat->GetMadeSoFar(TEXT("wrought_iron_bar")), Game.Heat->GetMadeSoFar(TEXT("charcoal"))),
		Game.Heat->GetMadeSoFar(TEXT("iron_bloom")) >= 2.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProofLinksTest, "AboveAmbient.Proof.MachinesWorkFromTheNearestStore", AATests::Flags)
bool FAAProofLinksTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeProof;
	FGame Game;
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	// The press's middle is (1, 1), a store's a metre in from its corner.
	const int32 Press = Game.Place(EAAPieceType::Press, 0, 0);
	TestEqual(TEXT("No store: none"), Game.See(Press).StorePieceId, 0);
	TestTrue(TEXT("and that is what keeps it"), Game.See(Press).Work == EAAWork::NoStore);
	const int32 TooFar = Game.Place(EAAPieceType::Store, 40, 1);  // 40.01 m
	TestEqual(TEXT("40.01 m are too far"), Game.See(Press).StorePieceId, 0);
	const int32 Far = Game.Place(EAAPieceType::Store, 24, 32);    // 40 m to the millimetre
	TestEqual(TEXT("40 m are not"), Game.See(Press).StorePieceId, Far);
	const int32 Near = Game.Place(EAAPieceType::Store, -10, 0);
	TestEqual(TEXT("A nearer one takes over"), Game.See(Press).StorePieceId, Near);
	const int32 AsNear = Game.Place(EAAPieceType::Store, 10, 0);
	TestEqual(TEXT("Of two at the same distance the older one"), Game.See(Press).StorePieceId, Near);

	// The bars it has taken go back into the store it had them from, and it goes on with the next store's.
	Game.Heat->PutGoods(Near, { { TEXT("wrought_iron_bar"), 3.0 } });
	Game.Heat->AdvanceSim(5.0, false);
	TestTrue(TEXT("It works, with a bar in hand"), Game.See(Press).Work == EAAWork::Working && Game.See(Press).Inside.Count(TEXT("wrought_iron_bar")) == 1.0);
	TestTrue(TEXT("The store goes"), Game.Build->RemovePiece(Near));
	TestEqual(TEXT("The next one is found"), Game.See(Press).StorePieceId, AsNear);
	TestEqual(TEXT("What was in the old one is in the nearest"), Game.Heat->CountGoods(AsNear, TEXT("wrought_iron_bar")) + Game.See(Press).Inside.Count(TEXT("wrought_iron_bar")), 3.0);
	TestTrue(TEXT("The batch in hand goes on"), Game.See(Press).Recipe == TEXT("iron_plate_and_rod"));
	Game.Build->RemovePiece(AsNear);
	Game.Build->RemovePiece(Far);
	TestEqual(TEXT("Without one in reach: none"), Game.See(Press).StorePieceId, 0);
	TestEqual(TEXT("and the goods are in the one that is left, however far"), Game.Heat->CountGoods(TooFar, TEXT("wrought_iron_bar")) + Game.See(Press).Inside.Count(TEXT("wrought_iron_bar")), 3.0);
	// The machine too gives back what it holds.
	Game.Build->RemovePiece(Press);
	TestEqual(TEXT("The press gone: all three bars are back"), Game.Heat->CountGoods(TooFar, TEXT("wrought_iron_bar")), 3.0);
	const int32 Again = Game.Place(EAAPieceType::Press, 4, 4);
	TestEqual(TEXT("A machine placed later finds its store at once"), Game.See(Again).StorePieceId, TooFar);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProofBudgetTest, "AboveAmbient.Proof.FortyMachinesFitTheFrame", AATests::Flags)
bool FAAProofBudgetTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeProof;
	// Ten workshops at work: forty machines in ten huts, each with a store. What a frame costs, at normal speed
	// and at fast time's eight. On a PC busy with other runs: the best of several tries counts.
	FGame Game(20.0);
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady()))
	{
		return false;
	}
	const double Began = FPlatformTime::Seconds();
	for (int32 Hut = 0; Hut < 10; ++Hut)
	{
		FAAPieceYard::PlaceWorkshop(*Game.Build, FIntVector(-60 + 12 * (Hut % 5), -30 + 16 * (Hut / 5), 0));
	}
	const double BuildMs = (FPlatformTime::Seconds() - Began) * 1000.0;
	TestEqual(TEXT("Machines"), Game.Heat->GetStats().Machines, 40);
	Game.Heat->AdvanceSim(120.0, true);
	TestTrue(TEXT("They work"), Game.Heat->IsIronBeingMade());
	Game.Heat->SetPaused(false);
	for (const double Speed : { 1.0, 8.0 })
	{
		Game.Clock->SetGameSpeed(Speed);
		double StepMs = 1000.0;
		double FrameMs = 1000.0;
		double Dropped = 1000.0;
		for (int32 Try = 0; Try < 5; ++Try)
		{
			Game.Heat->ResetStats();
			for (int32 Frame = 0; Frame < 120; ++Frame)
			{
				Game.World.Tick(1);
			}
			const FAAHeatBridgeStats Stats = Game.Heat->GetStats();
			StepMs = FMath::Min(StepMs, Stats.MeanStepMs);
			FrameMs = FMath::Min(FrameMs, Stats.MeanStepMs * Stats.Steps / FMath::Max<uint64>(1, Stats.Frames));
			Dropped = FMath::Min(Dropped, Stats.SimSecondsDropped);
		}
		AddInfo(FString::Printf(TEXT("Speed %.0f: %.3f ms a step, %.3f ms of sim a frame at 60 frames a second, budget %.1f ms (%d pieces, placed in %.0f ms)"),
			Speed, StepMs, FrameMs, UAAGameSettings::Get().SimBudgetMsPerFrame, Game.Build->GetPieces().Num(), BuildMs));
		TestTrue(FString::Printf(TEXT("Speed %.0f: inside the budget"), Speed), FrameMs < UAAGameSettings::Get().SimBudgetMsPerFrame);
		TestEqual(FString::Printf(TEXT("Speed %.0f: no time is lost"), Speed), Dropped, 0.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAProofGivesWayTest, "AboveAmbient.Proof.AWallGivesWayInAWarmHut", AATests::Flags)
bool FAAProofGivesWayTest::RunTest(const FString& /*Parameters*/)
{
	using namespace AABridgeProof;
	// The same as a player does it, with the price: 45 degrees in the hut, 15 below zero outdoors, the press at
	// work, and one wall after another gives way to one of another kind.
	FGame Game(22.0);
	UAAEconomySubsystem* Economy = Game.World->GetSubsystem<UAAEconomySubsystem>();
	if (!TestTrue(TEXT("The bridge is ready"), Game.Heat->IsReady() && Economy))
	{
		return false;
	}
	for (double Hours = 22.0; Hours < 24.0 && Game.Heat->GetAmbientCelsius() > -15.0; Hours += 0.05)
	{
		Game.SetHours(Hours);
	}
	const double Outdoors = Game.Heat->GetAmbientCelsius();
	TestEqual(TEXT("Outdoors"), Outdoors, -15.0, 0.2);
	FAAPieceYard::PlaceWorkshop(*Game.Build, FIntVector::ZeroValue);
	const int32 Store = Game.Find(EAAPieceType::Store);
	const int32 Press = Game.Find(EAAPieceType::Press);
	Game.Heat->PutGoods(Store, { { TEXT("timber"), 900.0 }, { TEXT("brick"), 40.0 }, { TEXT("quicklime"), 60.0 }, { TEXT("iron_rod"), 30.0 }, { TEXT("iron_bloom"), 60.0 } });
	// Heat out of nowhere warms the hut up. It is off while the book is looked at, which does not know of it.
	const FIntVector Middle(4, 6, 1);
	auto WarmUp = [&]()
	{
		const int32 Heater = Game.Find(EAAPieceType::Bloomery);
		Game.Heat->SetSteadyHeat(Heater, 60000.0);
		for (int32 Index = 0; Index < 2000 && Game.Room(Middle).Celsius < 45.0; ++Index)
		{
			Game.Heat->AdvanceSim(1.0, false);
		}
		Game.Heat->SetSteadyHeat(Heater, 0.0);
		Game.Heat->AdvanceSim(0.1, false);
	};
	WarmUp();
	AddInfo(FString::Printf(TEXT("%.2f C in the hut, %.2f C outdoors, the press at %.0f %%"), Game.Room(Middle).Celsius, Outdoors, Game.See(Press).Speed * 100.0));

	struct FSwap
	{
		EAAPieceType New;
		FIntVector Origin;
		uint8 Rotation;
	};
	const FSwap Swaps[] = {
		{ EAAPieceType::WallVent, FIntVector(8, 4, 0), 0 },
		{ EAAPieceType::BrickWall, FIntVector(8, 4, 0), 2 },
		{ EAAPieceType::DoorWall, FIntVector(8, 4, 0), 0 },
		{ EAAPieceType::Wall, FIntVector(8, 4, 0), 0 },
		{ EAAPieceType::BrickWall, FIntVector(0, 4, 0), 2 },
		{ EAAPieceType::RoofVent, FIntVector(0, 0, AABuild::WallHeight), 0 },
		{ EAAPieceType::Roof, FIntVector(4, 4, AABuild::WallHeight), 0 },
	};
	const FAASimWorld& Sim = Game.Sim();
	const int32 Pieces = Game.Build->GetPieces().Num();
	for (const FSwap& Swap : Swaps)
	{
		const FAAPiece Piece(Swap.New, Swap.Origin, Swap.Rotation);
		const FAAPiece* Old = Game.Build->FindReplaced(Piece);
		const FString What = FString::Printf(TEXT("%s for %s"), AABuild::TypeId(Swap.New), Old ? AABuild::TypeId(Old->Type) : TEXT("nothing"));
		const FAARoomView Before = Game.Room(Middle);
		const FAAMachineView PressBefore = Game.See(Press);
		TestTrue(FString::Printf(TEXT("%s: %.2f C before"), *What, Before.Celsius), Before.Kind == FAARoomView::EKind::Room && Before.Celsius > 44.0);
		TestTrue(What + TEXT(": the press works"), PressBefore.Work == EAAWork::Working && PressBefore.Speed > 0.99);

		const double InStores = Sim.Processes.GetEnergyInStores();
		const FBooks Began(Sim);
		FText Why;
		TestTrue(What + TEXT(": it stands"), Old && Economy->Build(Piece, &Why) != 0 && Game.Build->GetPieces().Num() == Pieces);
		const double Paid = Sim.Processes.GetEnergyInStores() - InStores;  // the price goes with its heat, what is left over comes with its own
		Game.Heat->AdvanceSim(0.1, false);

		const FAARoomView After = Game.Room(Middle);
		const FAAMachineView PressAfter = Game.See(Press);
		TestTrue(FString::Printf(TEXT("%s: %.2f C before, %.2f C a step later"), *What, Before.Celsius, After.Celsius), After.Kind == FAARoomView::EKind::Room && FMath::Abs(After.Celsius - Before.Celsius) < 1.0);
		TestEqual(What + TEXT(": the same air"), After.AirCubicMetres, Before.AirCubicMetres);
		TestTrue(What + TEXT(": the press works on as fast"), PressAfter.Work == EAAWork::Working && PressAfter.Speed == PressBefore.Speed && PressAfter.Progress > PressBefore.Progress);
		const FBooks Now(Sim);
		const double Off = FMath::Abs(Now.Joules - Began.Joules - Paid) / FMath::Abs(Sim.Heat.GetTotalEnergy());
		TestTrue(FString::Printf(TEXT("%s: the book of heat is off by %.1e of what there is"), *What, Off), Off < 1.0e-6);
		AddInfo(FString::Printf(TEXT("%s: %.2f C before, %.2f C a step later; the book is off by %.1e"), *What, Before.Celsius, After.Celsius, Off));
		WarmUp();
	}
	return true;
}

#endif
