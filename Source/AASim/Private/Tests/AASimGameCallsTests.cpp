#include "AASimProcess.h"
#include "AASimProcessTestCommon.h"
#include "AASimRoomTestCommon.h"
#include "AASimWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

// The sim driven as the game drives it (spec 004, part A): pieces of the build menu's sizes put down and
// taken away anywhere, machines with fires, recipes and stores, doors, goods by hand, the clock's cold,
// saves in the middle. Everything is checked against sums that this file keeps by itself.

namespace AASimGameCalls
{
	using namespace AASimTests;

	constexpr int32 FloorZ = 2;        // the cells that stand on a foundation: the game's z = 0
	constexpr float StepSeconds = 0.1f;
	constexpr double ClockSpeed = 36.0;
	constexpr double StoreReach = 14.0;  // metres. The game's 40 would reach everything there is here.
	constexpr double Kelvin0 = 273.15;

	/** The outdoor temperature by the game's clock: -20 C at 05:00, -4 C at 14:00, a cosine up and one down. */
	inline double OutdoorCelsius(double Hour)
	{
		const double Since = FMath::Fmod(Hour + 24.0 - 5.0, 24.0);
		return Since <= 9.0 ? -20.0 + 8.0 * (1.0 - FMath::Cos(UE_DOUBLE_PI * Since / 9.0)) : -4.0 - 8.0 * (1.0 - FMath::Cos(UE_DOUBLE_PI * (Since - 9.0) / 15.0));
	}

	enum class EPiece : uint8 { Foundation, Wall, BrickWall, DoorWall, WallVent, Roof, RoofVent, Machine, Store };

	struct FFaces
	{
		FAACellBox Cells;
		EAAAxis Axis = EAAAxis::Z;
	};

	/** A piece as the game places it, in sim cells. */
	struct FPiece
	{
		int32 Id = 0;
		EPiece Type = EPiece::Foundation;
		FIntVector Origin = FIntVector::ZeroValue;
		int32 Turn = 0;
		int32 Building = -1;
		FIntVector Size = FIntVector::ZeroValue;  // of a machine or a store, turned
		bool bOpen = false;
		int32 Index = -1;  // of its opening, machine or store in the sim

		bool IsWall() const { return Type >= EPiece::Wall && Type <= EPiece::WallVent; }
		bool IsRoof() const { return Type == EPiece::Roof || Type == EPiece::RoofVent; }
		bool HasOpening() const { return Type == EPiece::DoorWall || Type == EPiece::WallVent || Type == EPiece::RoofVent; }
		FIntVector Along() const { return (Turn & 1) == 0 ? FIntVector(0, 1, 0) : FIntVector(1, 0, 0); }

		/** The cells it fills. For a wall or a roof a flat box: where it lies. */
		FAACellBox Box() const
		{
			if (Type == EPiece::Foundation)
			{
				return FAACellBox(Origin - FIntVector(0, 0, 1), Origin + FIntVector(4, 4, 0));
			}
			return FAACellBox(Origin, Origin + (IsRoof() ? FIntVector(4, 4, 0) : IsWall() ? Along() * 4 + FIntVector(0, 0, 4) : Size));
		}
		/** The faces of a wall or a roof, its door or vent among them. */
		FFaces AllFaces() const
		{
			if (IsRoof())
			{
				return FFaces{ FAACellBox(Origin, Origin + FIntVector(4, 4, 1)), EAAAxis::Z };
			}
			const FIntVector A = Along();
			return FFaces{ FAACellBox(Origin, Origin + A * 4 + FIntVector(A.Y, A.X, 4)), A.X != 0 ? EAAAxis::Y : EAAAxis::X };
		}
		FFaces OpeningFaces() const
		{
			FFaces Faces = AllFaces();
			Faces.Cells.Min = Origin + (Type == EPiece::RoofVent ? FIntVector(1, 1, 0) : Along() * (Type == EPiece::DoorWall ? 1 : 2));
			Faces.Cells.Max = Faces.Cells.Min + (Type == EPiece::RoofVent ? FIntVector(2, 1, 1) : FIntVector(1, 1, Type == EPiece::DoorWall ? 2 : 1));
			return Faces;
		}
		/** The faces that never open, as one to four boxes. */
		TArray<FFaces> ShutFaces() const
		{
			FFaces Rest = AllFaces();
			if (!HasOpening())
			{
				return { Rest };
			}
			TArray<FFaces> Out;
			const FFaces Hole = OpeningFaces();
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				if (Axis == static_cast<int32>(Rest.Axis))
				{
					continue;
				}
				FFaces Before = Rest;
				FFaces Behind = Rest;
				Before.Cells.Max[Axis] = Hole.Cells.Min[Axis];
				Behind.Cells.Min[Axis] = Hole.Cells.Max[Axis];
				for (const FFaces& Strip : { Before, Behind })
				{
					if (!Strip.Cells.IsEmpty())
					{
						Out.Add(Strip);
					}
				}
				Rest.Cells.Min[Axis] = Hole.Cells.Min[Axis];
				Rest.Cells.Max[Axis] = Hole.Cells.Max[Axis];
			}
			return Out;
		}
	};

	inline bool Meet(const FAACellBox& A, const FAACellBox& B)
	{
		return A.Min.X < B.Max.X && B.Min.X < A.Max.X && A.Min.Y < B.Max.Y && B.Min.Y < A.Max.Y && A.Min.Z < B.Max.Z && B.Min.Z < A.Max.Z;
	}

	/** The tables of the game, and what one batch of each recipe takes and makes of fresh goods. */
	struct FTables
	{
		FProcessData Data;
		FAAMaterialTable Materials;
		FAAWallTable Walls;
		int32 Timber = -1;
		int32 Brick = -1;

		bool Load(FAutomationTestBase& Test)
		{
			FString Error;
			if (!Data.Load(Test) || !Materials.LoadDefault(Error) || !Walls.LoadDefault(Error))
			{
				Test.AddError(FString::Printf(TEXT("the data did not load: %s"), *Error));
				return false;
			}
			Timber = Walls.Find(TEXT("timber_plank"));
			Brick = Walls.Find(TEXT("brick"));
			return true;
		}
		int32 Item(const TCHAR* Name) const { return Data.Items.Find(Name); }
		int32 Building(const TCHAR* Name) const { return Data.Buildings.Find(Name); }
		int32 Recipe(const TCHAR* Name) const { return Data.Recipes.Find(Name); }
	};

	/** How often things happened, to show that a random run did more than build huts. */
	struct FSeen
	{
		int64 Steps = 0;
		int32 Changes = 0;
		int32 Checks = 0;
		int32 MostRooms = 0;
		int32 Trips = 0;
		int32 Freezes = 0;
		int32 Saves = 0;
		int32 CopiesKept = 0;
		int32 WaysOut = 0;
		int32 Compared = 0;            // moments at which a world without sleep was held against the first
		int64 Parts = 0;               // huts and other things that pass heat to each other, counted at each check
		int64 PartsAsleep = 0;         // those of them that slept
		double WorstAsleep = 0.0;      // kelvin between the two: air and slabs
		double WorstBodyAsleep = 0.0;  // machines
		TArray<int64> Batches;
		double Burnt = 0.0;
		double Hottest = 0.0;
		double PulledBelow = 0.0;
		double WorstHeat = 0.0;
		double WorstJoined = 0.0;
		double WorstKg = 0.0;
		double WorstRoom = 0.0;
		double WorstHearth = 0.0;
	};

	/** One place, built and run by the calls the game makes, in several worlds at once that must stay the same. */
	struct FGame
	{
		FAutomationTestBase& Test;
		const FTables& T;
		FSeen& Seen;
		int32 Seed;
		FRandomStream Random;
		FAACellBox Region = FAACellBox(FIntVector(0, 0, 0), FIntVector(28, 28, 12));
		TArray<FPiece> Pieces;
		int32 NextId = 1;
		TArray<TUniquePtr<FAASimWorld>> Worlds;  // one thread; many threads; loaded from a save of the first
		/** The second world is one in which nothing ever sleeps. It must stay close to the first, not be the same. */
		const bool bAwake;
		bool bApart = false;  // a machine stopped in one of the two and not in the other: from then on they may differ
		double Hour = 17.0;
		int32 StillSteps = 0;  // so long the clock stands

		/** Places read as the visor does it: a copy, and the number that says how long it is good. */
		struct FCopy
		{
			FIntVector Chunk = FIntVector::ZeroValue;
			uint32 Revision = 0;
			TArray<float> Kelvin;
		};
		TArray<FCopy> Copies;

		// What was put in by hand, less what was taken out.
		TArray<double> KgIn;     // of each component
		TArray<double> GoodsIn;  // of each item
		double JoulesIn = 0.0;

		float Coldest = 1.0e6f;   // what cells may be cooled by: outdoors, the ground, and bodies round a cold hearth
		float Outside = 1.0e6f;   // the first two of these
		float Hottest = 0.0f;
		bool bFailed = false;

		FGame(FAutomationTestBase& InTest, const FTables& InTables, FSeen& InSeen, int32 InSeed, bool bInAwake) : Test(InTest), T(InTables), Seen(InSeen), Seed(InSeed), Random(InSeed), bAwake(bInAwake) {}

		FAASimWorld& First() const { return *Worlds[0]; }
		FAAProcessSystem& P() const { return Worlds[0]->Processes; }

		bool Fail(const FString& What)
		{
			if (!bFailed)
			{
				Test.AddError(FString::Printf(TEXT("seed %d, change %d, step %lld: %s"), Seed, Seen.Changes, Seen.Steps, *What));
			}
			bFailed = true;
			return false;
		}

		bool Init(double StartHour)
		{
			Hour = StartHour;
			KgIn.SetNumZeroed(T.Data.Components.Num());
			GoodsIn.SetNumZeroed(T.Data.Items.Num());
			Seen.Batches.SetNumZeroed(T.Data.Recipes.Num());
			for (int32 Index = 0; Index < 2; ++Index)
			{
				FAAHeatParams Params = AASimRoomTests::RoomParams(OutdoorCelsius(Hour));
				Params.bParallel = Index == 1 && !bAwake;
				Params.bEnableSleeping = Index == 0 || !bAwake;
				Worlds.Add(MakeUnique<FAASimWorld>());
				FAASimWorld& W = *Worlds.Last();
				if (!W.Heat.Init(T.Materials, Params) || !W.Heat.SetWallTypes(T.Walls) || !W.Processes.Init(T.Data.Components, T.Data.Items, T.Data.Buildings, T.Data.Recipes))
				{
					return Fail(TEXT("the world was not set up"));
				}
			}
			Bound();
			return true;
		}

		/** The same call to every world, with the same answer. */
		template <typename FuncType>
		int32 InAll(const TCHAR* What, FuncType&& Func)
		{
			const int32 Answer = Func(First());
			for (int32 Index = 1; Index < Worlds.Num(); ++Index)
			{
				const int32 Other = Func(*Worlds[Index]);
				if (Other != Answer && !(bAwake && Index == 1))
				{
					Fail(FString::Printf(TEXT("%s: %d in the first world, %d in world %d"), What, Answer, Other, Index));
				}
			}
			return Answer;
		}

		// ---- Pieces ----

		bool CanPlace(const FPiece& Piece) const
		{
			const FAACellBox Box = Piece.Box();
			const bool bFlat = Piece.IsWall() || Piece.IsRoof();
			FAACellBox Needed = Box;
			if (bFlat)
			{
				Needed = Piece.AllFaces().Cells;
				Needed.Min[static_cast<int32>(Piece.AllFaces().Axis)] -= 1;
			}
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				if (Needed.Min[Axis] < Region.Min[Axis] + (Axis == 2 ? 1 : 0) || Needed.Max[Axis] > Region.Max[Axis])
				{
					return false;
				}
			}
			for (const FPiece& Other : Pieces)
			{
				const bool bOtherFlat = Other.IsWall() || Other.IsRoof();
				if (bFlat && bOtherFlat && Piece.AllFaces().Axis == Other.AllFaces().Axis && Meet(Piece.AllFaces().Cells, Other.AllFaces().Cells))
				{
					return false;
				}
				if (!(Piece.IsWall() && Other.IsWall()) && Meet(Box, Other.Box()))
				{
					return false;
				}
			}
			return true;
		}

		static FVector Middle(const FPiece& Piece)
		{
			const FAACellBox Box = Piece.Box();
			return FVector(0.5 * (Box.Min.X + Box.Max.X), 0.5 * (Box.Min.Y + Box.Max.Y), Piece.Origin.Z);
		}

		/** The nearest store within reach, the one with the lower number of two; -1 without any. */
		int32 NearestStore(const FPiece& From, double Reach) const
		{
			int32 Best = -1;
			double Least = Reach;
			for (const FPiece& Piece : Pieces)
			{
				if (Piece.Type == EPiece::Store && Piece.Id != From.Id)
				{
					const double Distance = FVector::Dist(Middle(Piece), Middle(From));
					if (Distance < Least || (Best < 0 && Distance <= Least))
					{
						Best = Piece.Index;
						Least = Distance;
					}
				}
			}
			return Best;
		}

		void Link(const FPiece& Machine)
		{
			const int32 Store = NearestStore(Machine, StoreReach);
			InAll(TEXT("LinkStore"), [&](FAASimWorld& W) { return W.Processes.GetMachine(Machine.Index).Store == Store || W.Processes.LinkStore(Machine.Index, Store) ? 1 : 0; });
		}
		void LinkAll()
		{
			for (const FPiece& Piece : Pieces)
			{
				if (Piece.Type == EPiece::Machine)
				{
					Link(Piece);
				}
			}
		}

		bool Place(FPiece Piece)
		{
			if (!CanPlace(Piece))
			{
				return false;
			}
			Piece.Id = NextId++;
			++Seen.Changes;
			bool bDone = true;
			if (Piece.Type == EPiece::Foundation)
			{
				bDone = InAll(TEXT("AddFoundation"), [&](FAASimWorld& W) { return W.Heat.AddFoundation(Piece.Box()); }) == 16;
			}
			else if (Piece.IsWall() || Piece.IsRoof())
			{
				int32 Faces = 0;
				for (const FFaces& Shut : Piece.ShutFaces())
				{
					Faces += InAll(TEXT("SetWalls"), [&](FAASimWorld& W) { return W.Heat.SetWalls(Shut.Cells, Shut.Axis, Piece.Type == EPiece::BrickWall ? T.Brick : T.Timber); });
				}
				if (Piece.HasOpening())
				{
					const FFaces Hole = Piece.OpeningFaces();
					Piece.Index = InAll(TEXT("AddOpening"), [&](FAASimWorld& W) { return W.Heat.AddOpening(FAAOpening::OnFaces(Hole.Cells, Hole.Axis, T.Timber, Piece.bOpen)); });
					Faces += static_cast<int32>(Hole.Cells.NumCells());
					bDone = Piece.Index >= 0;
				}
				bDone &= Faces == 16;
			}
			else if (Piece.Type == EPiece::Machine)
			{
				Piece.Index = InAll(TEXT("AddMachine"), [&](FAASimWorld& W) { return W.Processes.AddMachine(W.Heat, Piece.Building, Piece.Box()); });
				bDone = Piece.Index >= 0;
				if (bDone && Piece.Building == T.Building(TEXT("stove")))
				{
					InAll(TEXT("SetMachineOn"), [&](FAASimWorld& W) { return W.Processes.SetMachineOn(W.Heat, Piece.Index, false) ? 1 : 0; });
				}
				if (bDone)
				{
					Pieces.Add(Piece);
					Link(Piece);
				}
			}
			else
			{
				Piece.Index = InAll(TEXT("AddStore"), [&](FAASimWorld& W) { return W.Processes.AddStore(); });
				bDone = Piece.Index >= 0;
				Pieces.Add(Piece);
				LinkAll();
			}
			if (Piece.Type != EPiece::Machine && Piece.Type != EPiece::Store)
			{
				Pieces.Add(Piece);
			}
			return bDone || Fail(FString::Printf(TEXT("the sim refused piece type %d"), static_cast<int32>(Piece.Type)));
		}

		/** Goods that came out of something go into a store, or are lost. */
		void PutAway(TArray<TArray<FAALot>>& Lots, int32 Store)
		{
			for (FAALot& Lot : Lots[0])
			{
				if (Store < 0)
				{
					Book(Lot, -1.0);
				}
			}
			for (int32 Index = 0; Store >= 0 && Index < Worlds.Num(); ++Index)
			{
				for (FAALot& Lot : Lots[Index])
				{
					if (Lot.Quantity > 0.0 && (!(Worlds[Index]->Processes.Put(Store, Lot) > 0.0) || Lot.Quantity != 0.0))
					{
						Fail(TEXT("a store refused goods"));
					}
				}
			}
		}

		void Remove(int32 At)
		{
			const FPiece Piece = Pieces[At];
			Pieces.RemoveAt(At);
			++Seen.Changes;
			bool bDone = true;
			if (Piece.Type == EPiece::Foundation)
			{
				bDone = InAll(TEXT("RemoveFoundation"), [&](FAASimWorld& W) { return W.Heat.RemoveFoundation(Piece.Box()); }) == 16;
			}
			else if (Piece.IsWall() || Piece.IsRoof())
			{
				int32 Expected = 16;
				if (Piece.HasOpening())
				{
					InAll(TEXT("RemoveOpening"), [&](FAASimWorld& W) { W.Heat.RemoveOpening(Piece.Index); return 0; });
					Expected -= static_cast<int32>(Piece.OpeningFaces().Cells.NumCells());
				}
				bDone = InAll(TEXT("ClearWalls"), [&](FAASimWorld& W) { return W.Heat.ClearWalls(Piece.AllFaces().Cells, Piece.AllFaces().Axis); }) == Expected;
			}
			else if (Piece.Type == EPiece::Machine)
			{
				Seen.Trips += First().Heat.GetMachine(P().GetMachine(Piece.Index).HeatMachine).TripCount;
				Seen.Freezes += First().Heat.GetMachine(P().GetMachine(Piece.Index).HeatMachine).FreezeCount;
				const int32 Linked = P().GetMachine(Piece.Index).Store;
				TArray<TArray<FAALot>> Lots;
				InAll(TEXT("RemoveMachine"), [&](FAASimWorld& W) { return W.Processes.RemoveMachine(W.Heat, Piece.Index, Lots.AddDefaulted_GetRef()) ? 1 : 0; });
				PutAway(Lots, Linked >= 0 ? Linked : NearestStore(Piece, 1.0e9));
			}
			else
			{
				// The game moves the goods to another store first; what is left comes out with the store.
				const int32 Other = NearestStore(Piece, 1.0e9);
				if (Other >= 0 && Random.RandRange(0, 3) > 0)
				{
					InAll(TEXT("moving all goods"), [&](FAASimWorld& W)
					{
						const TArray<FAALot> All = W.Processes.GetStore(Piece.Index).Lots;
						for (const FAALot& Lot : All)
						{
							FAALot Moved = W.Processes.Take(Piece.Index, Lot.Item, Lot.Quantity);
							W.Processes.Put(Other, Moved);
						}
						return W.Processes.GetStore(Piece.Index).Lots.Num();
					});
				}
				TArray<TArray<FAALot>> Lots;
				InAll(TEXT("RemoveStore"), [&](FAASimWorld& W) { return W.Processes.RemoveStore(Piece.Index, Lots.AddDefaulted_GetRef()) ? 1 : 0; });
				LinkAll();
				PutAway(Lots, Other);
			}
			if (!bDone)
			{
				Fail(FString::Printf(TEXT("the sim did not take away all of a piece of type %d"), static_cast<int32>(Piece.Type)));
			}
		}

		// ---- Goods ----

		void Book(const FAALot& Lot, double Sign)
		{
			if (Lot.Quantity > 0.0)
			{
				for (const FAACompositionPart& Part : Lot.Composition.Parts)
				{
					KgIn[Part.Component] += Sign * T.Data.Items.MassOf(Lot) * Part.Fraction;
				}
				GoodsIn[Lot.Item] += Sign * Lot.Quantity;
				JoulesIn += Sign * Lot.Energy;
			}
		}
		void Put(int32 Store, int32 Item, double Quantity)
		{
			const FAALot New = T.Data.Items.MakeLot(Item, Quantity, First().Heat.GetParams().AmbientTemperature);
			Book(New, 1.0);
			InAll(TEXT("Put"), [&](FAASimWorld& W) { FAALot Lot = New; return W.Processes.Put(Store, Lot) == Quantity ? 1 : 0; });
		}
		void Take(int32 Store, int32 Item, double Quantity)
		{
			FAALot Taken;
			InAll(TEXT("Take"), [&](FAASimWorld& W) { Taken = W.Processes.Take(Store, Item, Quantity); return FMath::RoundToInt32(Taken.Quantity * 1000.0); });
			Book(Taken, -1.0);
		}

		// ---- Time ----

		/**
		 * Whoever asks a world with a change behind it, or saves it, makes it work out its rooms at that moment; a room
		 * closes in outdoor air as cold as it is then. So all worlds have to be asked at the same moment.
		 */
		void WorkOutRooms()
		{
			for (const TUniquePtr<FAASimWorld>& W : Worlds)
			{
				W->Heat.NumRooms();
			}
		}

		void Bound()
		{
			const FAAHeatWorld& Heat = First().Heat;
			Outside = FMath::Min3(Outside, Heat.GetParams().AmbientTemperature, Heat.GetParams().DeepGroundTemperature);
			Coldest = FMath::Min(Coldest, Outside);
			Hottest = FMath::Max3(Hottest, Heat.GetParams().AmbientTemperature, Heat.GetParams().DeepGroundTemperature);
			for (const FPiece& Piece : Pieces)
			{
				if (Piece.Type == EPiece::Machine)
				{
					// A hearth takes and gives the same to and from every cell of its machine, whatever they have: one that is
					// colder than the mean of them may pull the coldest a little below what is round it.
					const bool bHearth = T.Data.Buildings[Piece.Building].Fire.HasHearth();
					const FAACellBox Box = Piece.Box();
					for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
					{
						for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
						{
							for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
							{
								const float Kelvin = Heat.GetTemperature(FIntVector(X, Y, Z));
								Hottest = FMath::Max(Hottest, Kelvin);
								if (bHearth && Kelvin > Outside - 2.0f)
								{
									Coldest = FMath::Min(Coldest, Kelvin);
									Seen.PulledBelow = FMath::Max(Seen.PulledBelow, static_cast<double>(Outside - Kelvin));
								}
							}
						}
					}
				}
			}
		}

		/** What the room's cells hold, its machines among them: joules. */
		double RoomJoules(const FAARoom& Room, int32 Index) const
		{
			const FAAHeatWorld& Heat = First().Heat;
			double Sum = 0.0;
			for (int32 Z = Room.Bounds.Min.Z; Z < Room.Bounds.Max.Z; ++Z)
			{
				for (int32 Y = Room.Bounds.Min.Y; Y < Room.Bounds.Max.Y; ++Y)
				{
					for (int32 X = Room.Bounds.Min.X; X < Room.Bounds.Max.X; ++X)
					{
						Sum += Heat.GetRoomAt(FIntVector(X, Y, Z)) == Index ? Heat.GetEnergy(FIntVector(X, Y, Z)) : 0.0;
					}
				}
			}
			return Sum;
		}

		bool Run(int32 Steps)
		{
			for (int32 Step = 0; Step < Steps && !bFailed; ++Step)
			{
				Hour += StillSteps-- > 0 ? 0.0 : StepSeconds * ClockSpeed / 3600.0;
				const float Outdoors = static_cast<float>(OutdoorCelsius(Hour) + Kelvin0);
				// Once in a while: what a room says about the step is what its cells gained and lost.
				const bool bWeigh = Step == Steps - 1;
				TArray<double> Before;
				TArray<double> Given;
				if (bWeigh)
				{
					WorkOutRooms();
					for (int32 Room = 0; Room < First().Heat.NumRooms(); ++Room)
					{
						Before.Add(First().Heat.GetRoom(Room).bAlive ? RoomJoules(First().Heat.GetRoom(Room), Room) : 0.0);
					}
					for (int32 Index = 0; Index < P().NumMachines(); ++Index)
					{
						Given.Add(P().GetMachine(Index).LotHeatJoules);
					}
				}
				const bool bStepped = InAll(TEXT("Step"), [&](FAASimWorld& W) { W.Heat.SetAmbientTemperature(Outdoors); return W.Step(StepSeconds) ? 1 : 0; }) == 1;
				++Seen.Steps;
				if (!bStepped)
				{
					return Fail(TEXT("a step was refused"));
				}
				if (Step % 5 == 0 || bWeigh)
				{
					Bound();
				}
				if (bWeigh)
				{
					Weigh(Before, Given);
				}
			}
			return !bFailed;
		}

		void Weigh(const TArray<double>& Before, const TArray<double>& LotHeat)
		{
			const FAAHeatWorld& Heat = First().Heat;
			for (int32 Room = 0; Room < Before.Num(); ++Room)
			{
				const FAARoom& Info = Heat.GetRoom(Room);
				if (!Info.bAlive)
				{
					continue;
				}
				double FromMachines = 0.0;
				for (const FPiece& Piece : Pieces)
				{
					if (Piece.Type == EPiece::Machine && Heat.GetRoomAt(Piece.Origin) == Room)
					{
						const FAAProcessMachine& M = P().GetMachine(Piece.Index);
						FromMachines += M.BodyWatts * StepSeconds + (M.HearthStartJoules != 0.0 ? 0.0 : M.LotHeatJoules - LotHeat[Piece.Index]);
					}
				}
				const double After = RoomJoules(Info, Room);
				const double Says = (Info.WattsThroughWalls + Info.WattsThroughFloor + Info.WattsThroughOpenings) * static_cast<double>(StepSeconds) + FromMachines;
				const double Off = FMath::Abs(After - Before[Room] - Says) / FMath::Max(After, 1.0);
				// A room that sleeps keeps the numbers of its last step, and there no cell moved by more than the threshold.
				const bool bSleeps = After == Before[Room] && Heat.GetStats().NumAsleep > 0;
				Seen.WorstRoom = FMath::Max(Seen.WorstRoom, bSleeps ? 0.0 : Off);
				if (!(Off < (bSleeps ? Heat.GetParams().SleepThreshold / 250.0 : 1.0e-10)))
				{
					Fail(FString::Printf(TEXT("room %d of %d cells gained %.6f J and says %.6f"), Room, Info.NumAirCells, After - Before[Room], Says));
				}
			}
		}

		// ---- Checks ----

		bool Check()
		{
			if (bFailed)
			{
				return false;
			}
			++Seen.Checks;
			const FAASimWorld& W = First();
			FString What;
			if (!AASimRoomTests::SameRooms(W.Heat, Region, What) || !ProcessesOk(W.Processes, What))
			{
				return Fail(What);
			}
			const uint64 Hash = W.ComputeStateHash();
			for (int32 Index = bAwake ? 2 : 1; Index < Worlds.Num(); ++Index)
			{
				if (Worlds[Index]->ComputeStateHash() != Hash)
				{
					return Fail(FString::Printf(TEXT("world %d (%s) is not the same any more"), Index, Index == 1 ? TEXT("many threads") : TEXT("loaded")));
				}
			}
			if (bAwake)
			{
				CompareAwake();
			}
			CheckTemperatures();
			CheckHeat();
			CheckGoods();
			int32 Living = 0;
			for (int32 Room = 0; Room < W.Heat.NumRooms(); ++Room)
			{
				Living += W.Heat.GetRoom(Room).bAlive ? 1 : 0;
			}
			Seen.MostRooms = FMath::Max(Seen.MostRooms, Living);
			const FAAHeatStats Stats = W.Heat.GetStats();
			Seen.Parts += Stats.NumAwake + Stats.NumAsleep;
			Seen.PartsAsleep += Stats.NumAsleep;
			Seen.Hottest = FMath::Max(Seen.Hottest, static_cast<double>(Hottest) - Kelvin0);
			return !bFailed;
		}

		/**
		 * Sleep may cost a little: outdoors may move by 0.05 K before what sleeps hears of it. So no air, wall or slab may
		 * be further off than that and some rounding. Machines whose speed goes by the air finish a batch a step sooner
		 * or later, and with it get the heat of the goods: theirs is allowed more.
		 */
		void CompareAwake()
		{
			const FAAHeatWorld& Heat = First().Heat;
			const FAAHeatWorld& Awake = Worlds[1]->Heat;
			for (int32 Index = 0; Index < Heat.NumMachines(); ++Index)
			{
				const FAAMachine& A = Heat.GetMachine(Index);
				const FAAMachine& B = Awake.GetMachine(Index);
				bApart |= A.State != B.State || A.TripCount != B.TripCount || A.FreezeCount != B.FreezeCount;
			}
			if (bApart)
			{
				return;
			}
			++Seen.Compared;
			for (int32 Z = Region.Min.Z; Z < Region.Max.Z; ++Z)
			{
				for (int32 Y = Region.Min.Y; Y < Region.Max.Y; ++Y)
				{
					for (int32 X = Region.Min.X; X < Region.Max.X; ++X)
					{
						const FIntVector Cell(X, Y, Z);
						const double Off = FMath::Abs(static_cast<double>(Heat.GetTemperature(Cell)) - Awake.GetTemperature(Cell));
						const bool bBody = Heat.GetMaterial(Cell) != 0 && !Heat.IsFoundation(Cell);
						double& Worst = bBody ? Seen.WorstBodyAsleep : Seen.WorstAsleep;
						Worst = FMath::Max(Worst, Off);
						if (!(Off <= (bBody ? 1.5 : 0.15)))
						{
							Fail(FString::Printf(TEXT("cell %s is at %.3f C, and at %.3f where nothing sleeps"), *Cell.ToString(), Heat.GetTemperature(Cell) - Kelvin0, Awake.GetTemperature(Cell) - Kelvin0));
							return;
						}
					}
				}
			}
		}

		void CheckTemperatures()
		{
			const FAAHeatWorld& Heat = First().Heat;
			constexpr float Slack = 0.01f;
			for (int32 Z = Region.Min.Z; Z < Region.Max.Z; ++Z)
			{
				for (int32 Y = Region.Min.Y; Y < Region.Max.Y; ++Y)
				{
					for (int32 X = Region.Min.X; X < Region.Max.X; ++X)
					{
						const FIntVector Cell(X, Y, Z);
						const float Kelvin = Heat.GetTemperature(Cell);
						if (!(Kelvin >= Coldest - Slack && Kelvin <= Hottest + 1.0f))
						{
							Fail(FString::Printf(TEXT("cell %s (material %d) at %.3f C, with nothing colder than %.3f or hotter than %.3f"), *Cell.ToString(), Heat.GetMaterial(Cell), Kelvin - Kelvin0, Coldest - Kelvin0, Hottest - Kelvin0));
							return;
						}
						for (int32 Axis = 0; Axis < 3; ++Axis)
						{
							for (const bool bHigh : { false, true })
							{
								float Face = 0.0f;
								if (Heat.GetWallFaceTemperature(Cell, static_cast<EAAAxis>(Axis), bHigh, Face) && !(Face >= Coldest - Slack && Face <= Hottest + 1.0f))
								{
									Fail(FString::Printf(TEXT("a wall's surface at %s at %.3f C, with nothing colder than %.3f or hotter than %.3f"), *Cell.ToString(), Face - Kelvin0, Coldest - Kelvin0, Hottest - Kelvin0));
									return;
								}
							}
						}
					}
				}
			}
			for (int32 Index = 0; Index < P().NumMachines(); ++Index)
			{
				const double Hearth = P().GetHearthKelvin(Index);
				if (Hearth != 0.0 && !(Hearth >= Coldest - Slack && Hearth <= 1600.0))
				{
					Fail(FString::Printf(TEXT("a hearth at %.1f C"), Hearth - Kelvin0));
				}
			}
			for (int32 Index = 0; Index < P().NumStores(); ++Index)
			{
				for (const FAALot& Lot : P().GetStore(Index).Lots)
				{
					const double Kelvin = T.Data.Items.TemperatureOf(Lot);
					if (!(Kelvin >= Coldest - Slack && Kelvin <= Hottest + 1.0))
					{
						Fail(FString::Printf(TEXT("%s in a store at %.2f C"), *T.Data.Items[Lot.Item].Name, Kelvin - Kelvin0));
					}
				}
			}
		}

		void CheckHeat()
		{
			const FAAHeatWorld& Heat = First().Heat;
			const FAAHeatBooks Books = Heat.GetBooks();
			const double Holds = Heat.GetTotalEnergy();
			const double Says = Books.FromMachines + Books.FromBodies + Books.FromBuilding - Books.Lost();
			const double Scale = FMath::Max(FMath::Abs(Books.FromBuilding) + FMath::Abs(Books.FromMachines) + FMath::Abs(Books.Lost()), 1.0);
			Seen.WorstHeat = FMath::Max(Seen.WorstHeat, FMath::Abs(Holds - Says) / Scale);
			if (!(FMath::Abs(Holds - Says) <= 1.0e-10 * Scale))
			{
				Fail(FString::Printf(TEXT("the heat world holds %.3f J, its books say %.3f"), Holds, Says));
			}
			// Everything together: cells, walls, goods, hearths, smoke, gas, flue, less what fire, recipes, building and hands brought.
			const FProcessBooks All(First());
			const double Should = JoulesIn + P().GetHearthJoulesAdded();
			const double Largest = FMath::Max(Scale + P().GetFuelJoules() + FMath::Abs(P().GetRecipeJoules()) + FMath::Abs(JoulesIn), 1.0);
			Seen.WorstJoined = FMath::Max(Seen.WorstJoined, FMath::Abs(All.Energy - Should) / Largest);
			if (!(FMath::Abs(All.Energy - Should) <= 1.0e-10 * Largest))
			{
				Fail(FString::Printf(TEXT("%.3f J in all books together, %.3f J came in by hand and with hearths"), All.Energy, Should));
			}
			for (int32 Index = 0; Index < P().NumMachines(); ++Index)
			{
				if (P().IsMachine(Index))
				{
					const double Off = HearthBooksError(P().GetMachine(Index));
					Seen.WorstHearth = FMath::Max(Seen.WorstHearth, Off);
					if (T.Data.Buildings[P().GetMachine(Index).Building].Fire.Exists() && !(Off <= 1.0e-9))
					{
						Fail(FString::Printf(TEXT("the books of the fire in machine %d are off by %.2e"), Index, Off));
					}
				}
			}
		}

		/** Every kilogram of every component, and every piece, from the lots themselves. */
		void CheckGoods()
		{
			const FAAComponentTable& Components = T.Data.Components;
			TArray<double> Now;
			TArray<double> Goods;
			Now.SetNumZeroed(Components.Num());
			Goods.SetNumZeroed(T.Data.Items.Num());
			double Total = 1.0;
			const auto Count = [&](const TArray<FAALot>& Lots)
			{
				for (const FAALot& Lot : Lots)
				{
					if (Lot.Quantity > 0.0)
					{
						const double Kilograms = T.Data.Items.MassOf(Lot);
						Total += Kilograms;
						Goods[Lot.Item] += Lot.Quantity;
						for (const FAACompositionPart& Part : Lot.Composition.Parts)
						{
							Now[Part.Component] += Kilograms * Part.Fraction;
						}
					}
				}
			};
			for (int32 Index = 0; Index < P().NumStores(); ++Index)
			{
				Count(P().GetStore(Index).Lots);
			}
			for (int32 Index = 0; Index < P().NumMachines(); ++Index)
			{
				const FAAProcessMachine& M = P().GetMachine(Index);
				for (const TArray<FAALot>* Lots : { &M.Batch, &M.Inputs, &M.Outputs, &M.Firebox })
				{
					Count(*Lots);
				}
			}
			TArray<double> Change;  // of each component since the start: only reactions can cause any
			for (int32 Index = 0; Index < Components.Num(); ++Index)
			{
				Total += P().GetVented(Index) + P().GetSmoke(Index);
				Change.Add(Now[Index] + P().GetVented(Index) + P().GetSmoke(Index) - KgIn[Index]);
			}
			// Each reaction has one component that no other uses up: from what is gone of it follows all the rest.
			for (int32 Recipe = 0; Recipe < T.Data.Recipes.Num(); ++Recipe)
			{
				for (const FAARecipeReaction& Reaction : T.Data.Recipes[Recipe].Reactions)
				{
					const FAACompositionPart& Key = Reaction.From[0].Component == Components.Find(TEXT("carbon")) ? Reaction.From[1] : Reaction.From[0];
					double From = 0.0;
					double To = 0.0;
					for (const FAACompositionPart& Part : Reaction.From) { From += Part.Fraction; }
					for (const FAACompositionPart& Part : Reaction.To) { To += Part.Fraction; }
					const double Times = -Change[Key.Component] / Key.Fraction;
					if (!(Times >= -1.0e-9 * Total))
					{
						Fail(FString::Printf(TEXT("%.6f kg of %s from nothing"), Change[Key.Component], *Components[Key.Component].Name));
					}
					for (const FAACompositionPart& Part : Reaction.From) { Change[Part.Component] += Times * Part.Fraction; }
					for (const FAACompositionPart& Part : Reaction.To) { Change[Part.Component] -= Times * Part.Fraction * From / To; }
				}
			}
			for (int32 Index = 0; Index < Change.Num(); ++Index)
			{
				Seen.WorstKg = FMath::Max(Seen.WorstKg, FMath::Abs(Change[Index]) / Total);
				if (!(FMath::Abs(Change[Index]) <= 1.0e-10 * Total))
				{
					Fail(FString::Printf(TEXT("%.9f kg of %s from nowhere"), Change[Index], *Components[Index].Name));
				}
			}
			// What went through no recipe at all: fuel is burnt, the rest is used batch by batch.
			for (int32 Item = 0; Item < Goods.Num(); ++Item)
			{
				double Used = 0.0;
				double Batches = 0.0;
				bool bMade = false;
				bool bFuel = T.Data.Items[Item].FuelHeat > 0.0;
				for (int32 Recipe = 0; Recipe < T.Data.Recipes.Num(); ++Recipe)
				{
					const double Done = static_cast<double>(P().GetTotalBatches(Recipe));
					for (const FAARecipeInput& Input : T.Data.Recipes[Recipe].Inputs)
					{
						Used += Input.Item == Item ? Done * Input.Amount : 0.0;
						Batches += Input.Item == Item ? Done : 0.0;
					}
					for (const FAARecipeOutput& Output : T.Data.Recipes[Recipe].Outputs)
					{
						bMade |= Output.Item == Item;
					}
				}
				const double Left = GoodsIn[Item] - Goods[Item] - Used;
				if (!bMade && !(bFuel ? Left >= -1.0e-6 * (Batches + 1.0) : FMath::Abs(Left) <= 1.0e-6 * (Batches + 1.0)))
				{
					Fail(FString::Printf(TEXT("%s: %.9f came in, %.9f are there and %.9f were used"), *T.Data.Items[Item].Name, GoodsIn[Item], Goods[Item], Used));
				}
			}
		}

		/** The first world is saved. A loaded one is the same, and goes on beside the others. */
		void SaveAndLoad()
		{
			WorkOutRooms();
			TArray<uint8> Bytes;
			FString Error;
			if (Worlds.Num() < 3)
			{
				Worlds.Add(MakeUnique<FAASimWorld>());
			}
			++Seen.Saves;
			const uint64 Before = First().ComputeStateHash();
			if (!First().Save(Bytes) || !Worlds[2]->Load(Bytes, Error))
			{
				Fail(FString::Printf(TEXT("it does not save and load: %s"), *Error));
				Worlds.SetNum(2);
				return;
			}
			if (First().ComputeStateHash() != Before || Worlds[2]->ComputeStateHash() != Before)
			{
				Fail(TEXT("saving changed something, or what was loaded is not what was saved"));
			}
		}

		/** Nothing but air and machines above this cell. */
		bool SeesSky(FIntVector Cell) const
		{
			for (++Cell.Z; Cell.Z <= Region.Max.Z; ++Cell.Z)
			{
				if (First().Heat.IsFoundation(Cell) || First().Heat.GetWall(Cell, EAAAxis::Z) >= 0)
				{
					return false;
				}
			}
			return true;
		}

		/** Steps from a cell to the nearest one under open sky, found the plainest way: -1 if there is none. */
		int32 StepsOut(const FIntVector& From) const
		{
			const FAAHeatWorld& Heat = First().Heat;
			const FAACellBox All(Region.Min - FIntVector(5, 5, 3), Region.Max + FIntVector(5, 5, 1));
			TMap<FIntVector, int32> Steps;
			TArray<FIntVector> Queue = { From };
			Steps.Add(From, 0);
			for (int32 Head = 0; Head < Queue.Num(); ++Head)
			{
				const FIntVector Cell = Queue[Head];
				const int32 Here = Steps[Cell];
				if (SeesSky(Cell))
				{
					return Here;
				}
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					for (const int32 Side : { -1, 1 })
					{
						FIntVector Next = Cell;
						Next[Axis] += Side;
						if (Next.X >= All.Min.X && Next.Y >= All.Min.Y && Next.Z >= All.Min.Z && Next.X < All.Max.X && Next.Y < All.Max.Y && Next.Z < All.Max.Z &&
							!Steps.Contains(Next) && !Heat.IsFoundation(Next) && Heat.GetWall(Side > 0 ? Next : Cell, static_cast<EAAAxis>(Axis)) < 0)
						{
							Steps.Add(Next, Here + 1);
							Queue.Add(Next);
						}
					}
				}
			}
			return -1;
		}

		/** What the game reads between two steps, from the first world only: the others show that reading changes nothing. */
		void Read()
		{
			FAAHeatWorld& Heat = First().Heat;
			for (int32 Many = 0; Many < 8; ++Many)
			{
				const FIntVector Cell(Random.RandRange(-3, 31), Random.RandRange(-3, 31), Random.RandRange(FloorZ - 1, 8));
				TArray<FIntVector> Way;
				FIntVector Gap;
				EAAAxis Axis = EAAAxis::X;
				if (Heat.GetRoomAt(Cell) < 0 && !Heat.IsFoundation(Cell))
				{
					if (!Heat.FindWayOut(Cell, Way) || Way.Num() == 0 || Way[0] != Cell)
					{
						Fail(FString::Printf(TEXT("no way out from %s, which is in no room"), *Cell.ToString()));
						return;
					}
					for (int32 Index = 1; Index < Way.Num(); ++Index)
					{
						const FIntVector Moved = Way[Index] - Way[Index - 1];
						const int32 Along = Moved.X != 0 ? 0 : (Moved.Y != 0 ? 1 : 2);
						const FIntVector Owner = Moved[Along] > 0 ? Way[Index] : Way[Index - 1];
						if (FMath::Abs(Moved.X) + FMath::Abs(Moved.Y) + FMath::Abs(Moved.Z) != 1 || Heat.GetWall(Owner, static_cast<EAAAxis>(Along)) >= 0 || Heat.IsFoundation(Way[Index]) || Heat.GetRoomAt(Way[Index]) >= 0)
						{
							Fail(FString::Printf(TEXT("the way out from %s goes through a wall at step %d"), *Cell.ToString(), Index));
							return;
						}
					}
					Heat.FindGap(Way, Gap, Axis);
					if (Way.Num() > 1 || Many == 0)
					{
						// The first cell under open sky is one of the nearest. If that is a yard, the way goes on straight up.
						++Seen.WaysOut;
						const int32 Shortest = StepsOut(Cell);
						int32 Index = 0;
						while (Index < Way.Num() && !SeesSky(Way[Index]))
						{
							++Index;
						}
						bool bUp = Index == Shortest;
						for (int32 Rest = Index + 1; Rest < Way.Num(); ++Rest)
						{
							bUp &= Way[Rest] == Way[Rest - 1] + FIntVector(0, 0, 1);
						}
						if (!bUp)
						{
							Fail(FString::Printf(TEXT("a way out from %s that is under the sky after %d steps of %d, and there is one in %d"), *Cell.ToString(), Index, Way.Num() - 1, Shortest));
							return;
						}
					}
				}
				else if (Heat.FindWayOut(Cell, Way))
				{
					Fail(FString::Printf(TEXT("a way out from %s, which is in a room or a foundation"), *Cell.ToString()));
				}
				TArray<float> Kelvin;
				Kelvin.SetNumUninitialized(FAAHeatWorld::CellsPerChunk);
				if (!Heat.CopyChunk(FAAHeatWorld::ChunkOfCell(Cell), Kelvin) || Kelvin[(Cell.X & 15) + 16 * ((Cell.Y & 15) + 16 * (Cell.Z & 15))] != Heat.GetTemperature(Cell))
				{
					Fail(FString::Printf(TEXT("the copy of a chunk is wrong at %s"), *Cell.ToString()));
				}
				Heat.GetStats();
			}
			ReadCopies();
		}

		/** As the visor reads: a copy is made anew only when the chunk's number has changed, and must be good to 0.04 K until then. */
		void ReadCopies()
		{
			const FAAHeatWorld& Heat = First().Heat;
			if (Copies.Num() == 0)
			{
				for (int32 Index = 0; Index < 9; ++Index)
				{
					Copies.Add_GetRef(FCopy()).Chunk = FIntVector(Index % 3 - (Index == 8 ? 3 : 0), Index / 3, 0);
				}
			}
			TArray<float> Now;
			Now.SetNumUninitialized(FAAHeatWorld::CellsPerChunk);
			for (FCopy& Copy : Copies)
			{
				const uint32 Revision = Heat.GetChunkRevision(Copy.Chunk);
				Heat.CopyChunk(Copy.Chunk, Now);
				if (Copy.Kelvin.Num() > 0 && Copy.Revision == Revision)
				{
					for (int32 Index = 0; Index < Now.Num(); ++Index)
					{
						if (!(FMath::Abs(Now[Index] - Copy.Kelvin[Index]) <= 0.0402f))
						{
							Fail(FString::Printf(TEXT("a cell of chunk %s has moved by %.4f K and the chunk's number has not"), *Copy.Chunk.ToString(), Now[Index] - Copy.Kelvin[Index]));
							return;
						}
					}
					++Seen.CopiesKept;
				}
				else if (Copy.Kelvin.Num() > 0 && static_cast<int32>(Revision - Copy.Revision) <= 0)
				{
					Fail(TEXT("a chunk's number went back"));
				}
				else
				{
					Copy.Kelvin = Now;
					Copy.Revision = Revision;
				}
			}
		}

		// ---- Doing things at random ----

		int32 PickPiece(TFunctionRef<bool(const FPiece&)> Fits)
		{
			TArray<int32> Of;
			for (int32 Index = 0; Index < Pieces.Num(); ++Index)
			{
				if (Fits(Pieces[Index]))
				{
					Of.Add(Index);
				}
			}
			return Of.Num() > 0 ? Of[Random.RandRange(0, Of.Num() - 1)] : -1;
		}

		FPiece Make(EPiece Type, const FIntVector& Origin, int32 Turn = 0, bool bOpen = false) const
		{
			FPiece Piece;
			Piece.Type = Type;
			Piece.Origin = Origin;
			Piece.Turn = Turn & 3;
			Piece.bOpen = bOpen;
			return Piece;
		}
		FPiece MakeMachine(int32 Building, const FIntVector& Origin, int32 Turn) const
		{
			FPiece Piece = Make(EPiece::Machine, Origin, Turn);
			Piece.Building = Building;
			const FIntVector Size = FSteadyRoom::SizeOf(T.Data.Buildings[Building].Name);
			Piece.Size = (Turn & 1) == 0 ? Size : FIntVector(Size.Y, Size.X, Size.Z);
			return Piece;
		}
		FPiece MakeStore(const FIntVector& Origin) const
		{
			FPiece Piece = Make(EPiece::Store, Origin);
			Piece.Size = FIntVector(2, 2, 2);
			return Piece;
		}

		FIntVector AnyPlace(int32 Z) { return FIntVector(Random.RandRange(0, 27), Random.RandRange(0, 27), Z); }

		/** Foundations, walls and roofs of a hut of so many pieces each way, in any order; now and then with a gap. */
		void PlaceHut(const FIntVector& Corner, int32 Wide, int32 Deep, bool bWhole)
		{
			const bool bBrick = Random.RandRange(0, 2) == 0;
			const int32 High = Random.RandRange(0, 4) == 0 ? Random.RandRange(1, 3) : 4;
			TArray<FPiece> Hut;
			const auto Side = [&](const FIntVector& Origin, int32 Turn)
			{
				const int32 Kind = Random.RandRange(0, 9);
				Hut.Add(Make(Kind < 2 ? EPiece::DoorWall : Kind < 4 ? EPiece::WallVent : bBrick || Kind == 4 ? EPiece::BrickWall : EPiece::Wall, Origin, Turn, Random.RandRange(0, 3) == 0));
			};
			for (int32 Y = 0; Y < Deep; ++Y)
			{
				for (int32 X = 0; X < Wide; ++X)
				{
					Hut.Add(Make(EPiece::Foundation, Corner + FIntVector(4 * X, 4 * Y, 0)));
					Hut.Add(Make(Random.RandRange(0, 2) == 0 ? EPiece::RoofVent : EPiece::Roof, Corner + FIntVector(4 * X, 4 * Y, High), 0, Random.RandRange(0, 2) == 0));
				}
				Side(Corner + FIntVector(0, 4 * Y, 0), 2);
				Side(Corner + FIntVector(4 * Wide, 4 * Y, 0), 0);
			}
			for (int32 X = 0; X < Wide; ++X)
			{
				Side(Corner + FIntVector(4 * X, 0, 0), 3);
				Side(Corner + FIntVector(4 * X, 4 * Deep, 0), 1);
			}
			while (Hut.Num() > 0)
			{
				const int32 At = Random.RandRange(0, Hut.Num() - 1);
				if (bWhole || Random.RandRange(0, 19) > 0)
				{
					Place(Hut[At]);
				}
				Hut.RemoveAt(At);
				if (Random.RandRange(0, 5) == 0)
				{
					Run(1);
				}
			}
		}

		void SetList(const FPiece& Machine)
		{
			TArray<int32> All = T.Data.Recipes.FindByBuilding(Machine.Building);
			TArray<int32> List;
			while (All.Num() > 0 && Random.RandRange(0, 4) > 0)
			{
				const int32 At = Random.RandRange(0, All.Num() - 1);
				List.Add(All[At]);
				All.RemoveAt(At);
			}
			InAll(TEXT("SetRecipes"), [&](FAASimWorld& W) { return W.Processes.SetRecipes(Machine.Index, List) ? 1 : 0; });
			if (P().GetMachine(Machine.Index).Recipes != List)
			{
				Fail(TEXT("a machine did not take its list"));
			}
		}

		void PlaceMachine(const FIntVector& Near, int32 Spread)
		{
			const int32 Building = Random.RandRange(0, 3) == 0 ? T.Building(TEXT("stove")) : Random.RandRange(0, T.Data.Buildings.Num() - 1);
			const FPiece Piece = MakeMachine(Building, FIntVector(Near.X + Random.RandRange(0, Spread), Near.Y + Random.RandRange(0, Spread), FloorZ), Random.RandRange(0, 3));
			if (Place(Piece))
			{
				if (Random.RandRange(0, 5) > 0)
				{
					InAll(TEXT("SetMachineOn"), [&](FAASimWorld& W) { return W.Processes.SetMachineOn(W.Heat, Pieces.Last().Index, true) ? 1 : 0; });
				}
				SetList(Pieces.Last());
			}
		}

		void DeliverGoods()
		{
			struct FOffer
			{
				const TCHAR* Name;
				int32 Least, Most;
			};
			static const FOffer Offers[] = { { TEXT("timber"), 20, 400 }, { TEXT("timber"), 20, 400 }, { TEXT("charcoal"), 10, 150 }, { TEXT("charcoal"), 10, 150 }, { TEXT("clay"), 20, 120 }, { TEXT("limestone"), 30, 200 },
				{ TEXT("hematite_ore"), 30, 250 }, { TEXT("crushed_hematite"), 20, 200 }, { TEXT("iron_bloom"), 1, 4 }, { TEXT("wrought_iron_bar"), 1, 5 }, { TEXT("iron_plate"), 1, 8 }, { TEXT("iron_rod"), 3, 24 },
				{ TEXT("native_copper"), 10, 60 }, { TEXT("soft_copper"), 1, 6 }, { TEXT("copper_wire"), 2, 12 }, { TEXT("coal"), 5, 60 } };
			// Mostly what some machine is waiting for: the goods of one of its recipes, and something to burn.
			const int32 For = Random.RandRange(0, 9) < 7 ? PickPiece([this](const FPiece& Piece) { return Piece.Type == EPiece::Machine && P().GetMachine(Piece.Index).Store >= 0; }) : -1;
			if (For >= 0)
			{
				const FAAProcessMachine& M = P().GetMachine(Pieces[For].Index);
				const int32 Store = M.Store;
				const TConstArrayView<int32> Fuels = P().GetFuels(M.Building);
				if (M.Recipes.Num() > 0)
				{
					const int32 Times = Random.RandRange(1, 4);
					for (const FAARecipeInput& Input : T.Data.Recipes[M.Recipes[Random.RandRange(0, M.Recipes.Num() - 1)]].Inputs)
					{
						Put(Store, Input.Item, Input.Amount * Times);
					}
				}
				if (Fuels.Num() > 0 && P().Count(Store, Fuels[0]) < 100.0)
				{
					Put(Store, Fuels[Random.RandRange(0, Fuels.Num() - 1)], Random.RandRange(5, 60));
				}
				return;
			}
			const int32 At = PickPiece([](const FPiece& Piece) { return Piece.Type == EPiece::Store; });
			if (At >= 0)
			{
				const FOffer& Offer = Offers[Random.RandRange(0, UE_ARRAY_COUNT(Offers) - 1)];
				const int32 Item = T.Item(Offer.Name);
				double Quantity = Random.RandRange(Offer.Least, Offer.Most);
				if (T.Data.Items[Item].Kind == EAAItemKind::Bulk && Random.RandRange(0, 1) == 0)
				{
					Quantity += Random.FRand();
				}
				Put(Pieces[At].Index, Item, Quantity);
			}
		}

		void DoOne()
		{
			const int32 What = Random.RandRange(0, 99);
			if (What < 7)
			{
				PlaceHut(FIntVector(Random.RandRange(1, 18), Random.RandRange(1, 18), FloorZ), Random.RandRange(1, 2), Random.RandRange(1, 2), Random.RandRange(0, 3) > 0);
			}
			else if (What < 17)
			{
				// A single piece, anywhere near what stands.
				static const EPiece Kinds[] = { EPiece::Foundation, EPiece::Wall, EPiece::BrickWall, EPiece::DoorWall, EPiece::WallVent, EPiece::Roof, EPiece::RoofVent };
				const EPiece Kind = Kinds[Random.RandRange(0, 6)];
				FPiece Piece = Make(Kind, AnyPlace(FloorZ), Random.RandRange(0, 3), Random.RandRange(0, 1) == 0);
				const int32 Near = PickPiece([](const FPiece& Other) { return Other.Type != EPiece::Machine && Other.Type != EPiece::Store; });
				if (Near >= 0 && Random.RandRange(0, 4) > 0)
				{
					Piece.Origin = Pieces[Near].Origin + FIntVector(Random.RandRange(-4, 4), Random.RandRange(-4, 4), 0);
				}
				Piece.Origin.Z = Kind == EPiece::Foundation ? FloorZ : FloorZ + (Piece.IsRoof() ? Random.RandRange(1, 5) : (Random.RandRange(0, 3) > 0 ? 0 : Random.RandRange(1, 4)));
				Place(Piece);
			}
			else if (What < 32)
			{
				const int32 Near = PickPiece([](const FPiece& Other) { return Other.Type == EPiece::Foundation; });
				PlaceMachine(Near >= 0 && Random.RandRange(0, 9) > 0 ? Pieces[Near].Origin : AnyPlace(FloorZ), 3);
			}
			else if (What < 37)
			{
				const int32 Near = PickPiece([](const FPiece& Other) { return Other.Type == EPiece::Foundation; });
				Place(MakeStore(Near >= 0 ? Pieces[Near].Origin + FIntVector(Random.RandRange(-6, 6), Random.RandRange(-6, 6), 0) : AnyPlace(FloorZ)));
			}
			else if (What < 47)
			{
				const int32 At = PickPiece([](const FPiece&) { return true; });
				if (At >= 0)
				{
					Remove(At);
				}
			}
			else if (What < 50)
			{
				const int32 At = PickPiece([](const FPiece& Piece) { return Piece.Type == EPiece::Machine || Piece.Type == EPiece::Store; });
				if (At >= 0)
				{
					Remove(At);
				}
			}
			else if (What < 60)
			{
				const int32 At = PickPiece([](const FPiece& Piece) { return Piece.HasOpening(); });
				if (At >= 0)
				{
					FPiece& Piece = Pieces[At];
					Piece.bOpen = !Piece.bOpen;
					InAll(TEXT("SetOpeningOpen"), [&](FAASimWorld& W) { W.Heat.SetOpeningOpen(Piece.Index, Piece.bOpen); return W.Heat.GetOpening(Piece.Index).bOpen ? 1 : 0; });
				}
			}
			else if (What < 80)
			{
				DeliverGoods();
				DeliverGoods();
			}
			else if (What < 85)
			{
				const int32 At = bAwake ? -1 : PickPiece([](const FPiece& Piece) { return Piece.Type == EPiece::Store; });
				if (At >= 0 && P().GetStore(Pieces[At].Index).Lots.Num() > 0)
				{
					const TArray<FAALot>& Lots = P().GetStore(Pieces[At].Index).Lots;
					const FAALot& Lot = Lots[Random.RandRange(0, Lots.Num() - 1)];
					const double Half = 0.5 * Lot.Quantity;
					Take(Pieces[At].Index, Lot.Item, T.Data.Items[Lot.Item].Kind == EAAItemKind::Part ? FMath::Max(FMath::RoundToDouble(Half), 1.0) : FMath::Max(Half, 0.01));
				}
			}
			else if (What < 93)
			{
				const int32 At = PickPiece([](const FPiece& Piece) { return Piece.Type == EPiece::Machine; });
				if (At >= 0)
				{
					SetList(Pieces[At]);
				}
			}
			else
			{
				const int32 At = PickPiece([](const FPiece& Piece) { return Piece.Type == EPiece::Machine; });
				if (At >= 0)
				{
					InAll(TEXT("SetMachineOn"), [&](FAASimWorld& W) { return W.Processes.SetMachineOn(W.Heat, Pieces[At].Index, !W.Processes.IsMachineOn(W.Heat, Pieces[At].Index)) ? 1 : 0; });
				}
			}
		}

		/** A shut hut of 4 x 8 m with a crusher between stoves, timber and ore: hot enough to stop the crusher within an hour or two. */
		void PlaceHotHut(const FIntVector& Corner)
		{
			for (int32 Y = 0; Y < 2; ++Y)
			{
				const FIntVector At = Corner + FIntVector(0, 4 * Y, 0);
				Place(Make(EPiece::Foundation, At));
				Place(Make(EPiece::Roof, At + FIntVector(0, 0, 4)));
				Place(Make(Y == 0 ? EPiece::DoorWall : EPiece::Wall, At, 2));
				Place(Make(EPiece::Wall, At + FIntVector(4, 0, 0), 0));
			}
			Place(Make(EPiece::Wall, Corner, 3));
			Place(Make(EPiece::Wall, Corner + FIntVector(0, 8, 0), 1));
			Place(MakeStore(Corner + FIntVector(2, 0, 0)));
			const int32 Store = Pieces.Last().Index;
			for (const FIntVector& At : { FIntVector(0, 4, 0), FIntVector(3, 4, 0), FIntVector(0, 7, 0), FIntVector(3, 7, 0) })
			{
				if (Place(MakeMachine(T.Building(TEXT("stove")), Corner + At, 0)))
				{
					InAll(TEXT("SetMachineOn"), [&](FAASimWorld& W) { return W.Processes.SetMachineOn(W.Heat, Pieces.Last().Index, true) ? 1 : 0; });
				}
			}
			if (Place(MakeMachine(T.Building(TEXT("crusher")), Corner + FIntVector(1, 4, 0), 0)))
			{
				InAll(TEXT("SetRecipes"), [&](FAASimWorld& W) { return W.Processes.SetRecipes(Pieces.Last().Index, { T.Recipe(TEXT("crushed_ore")) }) ? 1 : 0; });
			}
			Put(Store, T.Item(TEXT("timber")), 300.0);
			Put(Store, T.Item(TEXT("hematite_ore")), 1500.0);
		}

		/** Takes everything away again. Then nothing may be left, and the books must still close. */
		void TearDown()
		{
			for (int32 Recipe = 0; Recipe < Seen.Batches.Num(); ++Recipe)
			{
				Seen.Batches[Recipe] += P().GetTotalBatches(Recipe);
			}
			Seen.Burnt += P().GetMassBurnt();
			while (Pieces.Num() > 0 && !bFailed)
			{
				Remove(Random.RandRange(0, Pieces.Num() - 1));
				if (Random.RandRange(0, 9) == 0)
				{
					Run(1);
				}
			}
			if (Check())
			{
				const FAAHeatStats Stats = First().Heat.GetStats();
				if (First().Heat.GetTotalEnergy() != 0.0 || First().Heat.NumWallFaces() != 0 || Stats.NumChunks != 0 || Stats.NumMachines != 0 || Stats.NumRooms != 0 || Stats.NumOpenings != 0 || P().GetMassInBuffers() + P().GetMassInStores() != 0.0)
				{
					Fail(FString::Printf(TEXT("something is left of a world without pieces: %.3f J, %d places"), First().Heat.GetTotalEnergy(), Stats.NumChunks));
				}
			}
		}
	};
}

namespace AASimGameCalls
{
	/**
	 * Plays so many places with the seeds from First on, no longer than Seconds, and says what happened. For a long search
	 * the environment variables AA_GAME_FIRST_SEED, AA_GAME_SEEDS and AA_GAME_SECONDS ask for other places and more time.
	 */
	bool Play(FAutomationTestBase& Test, bool bAwake, int32 FirstSeed, int32 Seeds, double Seconds)
	{
		FTables Tables;
		if (!Tables.Load(Test))
		{
			return false;
		}
		const auto Setting = [](const TCHAR* Name, double Otherwise)
		{
			const FString Value = FPlatformMisc::GetEnvironmentVariable(Name);
			return Value.IsEmpty() ? Otherwise : FCString::Atod(*Value);
		};
		Seeds = static_cast<int32>(Setting(TEXT("AA_GAME_SEEDS"), Seeds));
		FirstSeed = static_cast<int32>(Setting(TEXT("AA_GAME_FIRST_SEED"), FirstSeed));
		Seconds = Setting(TEXT("AA_GAME_SECONDS"), Seconds);
		FSeen Seen;
		const double Start = FPlatformTime::Seconds();
		int32 Failed = 0;
		int32 Done = 0;
		for (int32 Seed = FirstSeed; Seed < FirstSeed + Seeds && FPlatformTime::Seconds() - Start < Seconds; ++Seed)
		{
			FGame Game(Test, Tables, Seen, Seed, bAwake);
			// While the clock runs hardly anything ever comes to rest. So beside a world without sleep it stands for a
			// while at half past nine, when outdoors is as cold as the ground: then what isn't heated sleeps.
			if (!Game.Init(bAwake ? 9.5 : FMath::Fmod(17.0 + 5.0 * Seed, 24.0)))
			{
				return false;
			}
			Game.StillSteps = bAwake ? 6000 : 0;
			// Every other place is a quiet one, where a hot hut stands for some hours before much is done to it.
			const bool bQuiet = Seed % 2 == 0;
			if (bQuiet)
			{
				Game.PlaceHotHut(FIntVector(4, 4, FloorZ));
			}
			else
			{
				Game.PlaceHut(FIntVector(4, 4, FloorZ), 2, 2, true);
				Game.Place(Game.MakeStore(FIntVector(10, 10, FloorZ)));
			}
			int32 Left = 9000;  // steps
			for (int32 Round = 0; Round < 160 && Left > 0 && !Game.bFailed; ++Round)
			{
				for (int32 Many = bQuiet ? Game.Random.RandRange(0, 1) : Game.Random.RandRange(1, 4); Many > 0; --Many)
				{
					Game.DoOne();
				}
				const int32 Kind = Game.Random.RandRange(bQuiet ? 3 : 0, bQuiet ? 10 : 9);
				const int32 Steps = FMath::Min(Left, Kind < 4 ? Game.Random.RandRange(1, 10) : (Kind < 9 ? Game.Random.RandRange(20, 100) : Game.Random.RandRange(200, 700)));
				if (Game.Random.RandRange(0, 12) == 0)
				{
					Game.SaveAndLoad();  // in the middle of a change
				}
				Game.Run(Steps);
				Left -= Steps;
				Game.Read();
				if (Game.Random.RandRange(0, 12) == 0)
				{
					Game.SaveAndLoad();
				}
				Game.Check();
			}
			if (!Game.bFailed)
			{
				Game.TearDown();
			}
			Failed += Game.bFailed ? 1 : 0;
			++Done;
		}
		FString Batches;
		for (int32 Recipe = 0; Recipe < Seen.Batches.Num(); ++Recipe)
		{
			Batches += FString::Printf(TEXT("%s %lld, "), *Tables.Data.Recipes[Recipe].Name, Seen.Batches[Recipe]);
		}
		Test.AddInfo(FString::Printf(TEXT("%d places, %d changes, %lld steps, %d checks, %d saves in %.1f s; up to %d rooms; %strips %d, freezes %d; %.0f kg burnt; hottest cell %.0f C, a body %.2f K colder than all outside; %d copies still good, %d ways out"),
			Done, Seen.Changes, Seen.Steps, Seen.Checks, Seen.Saves, FPlatformTime::Seconds() - Start, Seen.MostRooms, *Batches, Seen.Trips, Seen.Freezes, Seen.Burnt, Seen.Hottest, Seen.PulledBelow, Seen.CopiesKept, Seen.WaysOut));
		Test.AddInfo(FString::Printf(TEXT("huts and other things asleep: %lld of %lld, counted at the checks"), Seen.PartsAsleep, Seen.Parts));
		Test.AddInfo(FString::Printf(TEXT("worst: heat world %.1e, everything together %.1e, a room's watts %.1e, a hearth %.1e, a component's kilograms %.1e"), Seen.WorstHeat, Seen.WorstJoined, Seen.WorstRoom, Seen.WorstHearth, Seen.WorstKg));
		if (bAwake)
		{
			Test.AddInfo(FString::Printf(TEXT("against a world without sleep, %d times: air and slabs %.4f K, machines %.4f K"), Seen.Compared, Seen.WorstAsleep, Seen.WorstBodyAsleep));
			Test.TestTrue(TEXT("At least a tenth of all there was slept"), Seen.PartsAsleep * 10 >= Seen.Parts);
		}
		Test.TestEqual(TEXT("Places where something was wrong"), Failed, 0);
		return true;
	}
}

/**
 * The game's calls in random order. Eight places, each with a seed of its own: huts of one to four floor pieces,
 * walls, vents and roofs anywhere, machines of every kind also turned, half on a foundation or in the open, stores near
 * and out of reach, lists of recipes, fires, doors, goods brought and taken, everything taken away in the middle
 * of a batch, saves, and between the changes a second to some minutes of the game. In every other place
 * less is done, so that a crusher gets too hot between stoves, stops, and runs again.
 *
 * After every stretch: the rooms are those of a plain flood fill; no cell, wall, hearth or lot is colder or
 * hotter than what could have made it so; every joule and every kilogram of every component is where the
 * books say; each room's own watts are what its cells gained; one thread, many threads and a loaded save
 * are the same to the bit; reading changes nothing; the way out is the shortest; and a chunk whose number stays
 * has hardly changed. At the end all of it is taken down and nothing is left.
 * Caps: a number of changes and steps per place, and 12 seconds in all.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAGameCallsRandomTest, "AASim.GameCalls.AtRandom", AASimTests::Flags)
bool FAAGameCallsRandomTest::RunTest(const FString& Parameters)
{
	return AASimGameCalls::Play(*this, false, 1, 8, 12.0);
}

/**
 * The same, beside a world in which nothing ever sleeps. The clock stands first, so that what isn't heated comes to rest
 * and sleeps, and then runs. A stove that is lit in a sleeping hut, goods that are worked there, or a night that gets
 * warmer must wake it: a hut that slept on would be colder than its twin. (A warm hut never sleeps in the game: every
 * fire and every machine at work wakes it at each step. That a door wakes it is held by AASim.Rooms.Sleeping.)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAGameCallsSleepTest, "AASim.GameCalls.SleepHidesNothing", AASimTests::Flags)
bool FAAGameCallsSleepTest::RunTest(const FString& Parameters)
{
	return AASimGameCalls::Play(*this, true, 101, 4, 6.0);
}

#endif // WITH_DEV_AUTOMATION_TESTS
