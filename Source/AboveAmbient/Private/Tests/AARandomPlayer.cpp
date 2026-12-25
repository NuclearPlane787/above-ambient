#include "AARandomPlayer.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AABuildToolComponent.h"
#include "AAEconomySubsystem.h"
#include "AAFastTime.h"
#include "AAGameWindows.h"
#include "AAHUD.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAHudPainter.h"
#include "AAHudWindow.h"
#include "AANightSubsystem.h"
#include "AAPlayerController.h"
#include "AASaveSubsystem.h"
#include "AASimWorld.h"
#include "AATimeOfDaySubsystem.h"
#include "AboveAmbient.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UObjectGlobals.h"

// Order of this file: the game; the books; the checks; what a player can do, and what he thinks of next; one
// player's run.

namespace AARandom
{
	/** Goods may be off by so much, kg. */
	constexpr double MostKgOff = 1.0e-6;
	constexpr int32 F = AABuild::FoundationSize;
	constexpr double Kelvin = 273.15;
	/** The orders of the survey: iron, ten frames, twenty more. */
	constexpr int32 NumOrders = 3;

	/** The sim's cells are the grid's, moved by this much. */
	FIntVector ToSimCell(const FIntVector& GridCell)
	{
		return GridCell - UAAHeatBridgeSubsystem::GetSimBox().Min;
	}

	const TCHAR* NameOf(EAAPieceType Type)
	{
		return AABuild::TypeId(Type);
	}

	FString Text(const FIntVector& At)
	{
		return FString::Printf(TEXT("(%d, %d, %d)"), At.X, At.Y, At.Z);
	}

	FString Text(const FAAPiece& Piece)
	{
		return FString::Printf(TEXT("%s %d at %s turned %d%s"), NameOf(Piece.Type), Piece.Id, *Text(Piece.Origin), static_cast<int32>(Piece.Rotation), Piece.bDoorOpen ? TEXT(", open") : TEXT(""));
	}

	// ---------------------------------------------------------------------------------------------
	// The game
	// ---------------------------------------------------------------------------------------------

	FGame::FGame(bool bVisuals)
		: World(true)
		, Build(World->GetSubsystem<UAABuildSubsystem>())
		, Economy(World->GetSubsystem<UAAEconomySubsystem>())
		, Heat(World->GetSubsystem<UAAHeatBridgeSubsystem>())
		, Night(World->GetSubsystem<UAANightSubsystem>())
		, Saves(World->GetSubsystem<UAASaveSubsystem>())
		, Clock(World->GetSubsystem<UAATimeOfDaySubsystem>())
	{
		if (Build)
		{
			Build->SetVisualsEnabled(bVisuals);
		}
		FString Error;
		Player = Cast<AAAPlayerController>(World.LogInPlayer(Error, FVector(-1400.0, 150.0, 100.0)));
	}

	bool FGame::IsReady() const
	{
		return Build && Economy && Heat && Heat->IsReady() && Night && Saves && Clock && Player && Player->GetPawn();
	}

	const FAASimWorld& FGame::Sim() const
	{
		return *Heat->GetSimForTests();
	}

	double FGame::Now() const
	{
		return Clock->GetDay() * 24.0 + Clock->GetHours();
	}

	bool PlaceStation(FGame& Game)
	{
		if (Game.Build->PlaceFieldStation(FIntVector(-F, -F, 0)) != 8)
		{
			return false;
		}
		Game.Economy->GiveStartingGoods(Game.Build->GetStationStore());
		return Game.Economy->GetCrates(EAAPieceType::Bloomery) == 1;
	}

	bool BuildEveningHut(FGame& Game, const FIntVector& Site)
	{
		// The layout of the evenings' player (AAEvenings.cpp): 4 m from the station, the door on the side he comes from.
		bool bAll = true;
		int32 Id = 0;
		auto Put = [&](EAAPieceType Type, int32 X, int32 Y, int32 Z = 0, uint8 Rotation = 0)
		{
			Id = Game.Economy->Build(FAAPiece(Type, Site + FIntVector(X, Y, Z), Rotation));
			bAll &= Id != 0;
		};
		for (int32 Index = 0; Index < 6; ++Index)
		{
			Put(EAAPieceType::Foundation, Index % 3 * F, Index / 3 * F);
		}
		Put(EAAPieceType::Bloomery, 1, 6, 0, 2);
		for (int32 Index = 2; Index >= 0; --Index)
		{
			Put(EAAPieceType::Wall, Index * F, 2 * F, 0, 1);
		}
		Put(EAAPieceType::Wall, 3 * F, F, 0, 0);
		Put(EAAPieceType::Wall, 3 * F, 0, 0, 0);
		for (int32 Index = 2; Index >= 0; --Index)
		{
			Put(EAAPieceType::Wall, Index * F, 0, 0, 3);
		}
		Put(EAAPieceType::Wall, 0, 0, 0, 2);
		Put(EAAPieceType::DoorWall, 0, F, 0, 2);
		for (int32 Index = 0; Index < 6; ++Index)
		{
			Put(EAAPieceType::Roof, Index % 3 * F, Index / 3 * F, F);
		}
		Put(EAAPieceType::Crusher, 0, 0);
		Put(EAAPieceType::Press, 4, 0);
		Put(EAAPieceType::Assembler, 9, 0);
		Put(EAAPieceType::Kiln, 5, 5, 0, 2);
		bAll &= Game.Heat->SetRecipes(Id, { TEXT("charcoal") });
		Put(EAAPieceType::Stove, 11, 3, 0, 1);
		return bAll;
	}

	// ---------------------------------------------------------------------------------------------
	// The books
	// ---------------------------------------------------------------------------------------------

	struct FBooks::FHand
	{
		bool bAlive = false;
		int64 Batches = 0;
		int32 Recipe = -1;
		double Progress = 0.0;
		TArray<FAALot> Batch;
		TArray<double> Burnt;
	};

	namespace
	{
		constexpr EAAPieceType MachineTypes[] = { EAAPieceType::Stove, EAAPieceType::Kiln, EAAPieceType::Bloomery, EAAPieceType::Crusher, EAAPieceType::Press, EAAPieceType::Assembler };

		/** All that lies in stores and machines, by the sim's item. False if a lot makes no sense. */
		bool CountAll(const FAAProcessSystem& Processes, TArray<double>& Out, FString& OutWhy)
		{
			Out.Reset();
			Out.SetNumZeroed(Processes.GetItems().Num());
			bool bSound = true;
			auto Count = [&](const TArray<FAALot>& Lots, const TCHAR* Where, int32 Index)
			{
				for (const FAALot& Lot : Lots)
				{
					if (Lot.Quantity == 0.0)
					{
						continue;
					}
					if (!Out.IsValidIndex(Lot.Item) || !(Lot.Quantity > 0.0) || !FMath::IsFinite(Lot.Quantity) || !FMath::IsFinite(Lot.Energy) || !Lot.Composition.IsValid())
					{
						OutWhy = FString::Printf(TEXT("%s %d holds a lot that makes no sense: item %d, %.17g, %g J"), Where, Index, Lot.Item, Lot.Quantity, Lot.Energy);
						bSound = false;
						continue;
					}
					Out[Lot.Item] += Lot.Quantity;
				}
			};
			for (int32 Index = 0; Index < Processes.NumStores(); ++Index)
			{
				if (Processes.IsStore(Index))
				{
					Count(Processes.GetStore(Index).Lots, TEXT("store"), Index);
				}
			}
			for (int32 Index = 0; Index < Processes.NumMachines(); ++Index)
			{
				if (Processes.IsMachine(Index))
				{
					const FAAProcessMachine& Machine = Processes.GetMachine(Index);
					for (const TArray<FAALot>* Lots : { &Machine.Batch, &Machine.Inputs, &Machine.Outputs, &Machine.Firebox })
					{
						Count(*Lots, TEXT("machine"), Index);
					}
				}
			}
			return bSound;
		}

		/** 1 for the first order, one more than there are when all are over, 0 before the first step. */
		int32 OrderOf(const UAANightSubsystem& Night)
		{
			return Night.GetOrder() ? Night.GetOrder()->Number : Night.GetOrders().IsDone() ? NumOrders + 1 : 0;
		}

		/** What the board says of a night against what its steps showed. A few steps may count otherwise: those in which a bloom begins or ends. */
		FString CompareNight(const FAANightResult& Told, const FBooks::FNight& Seen)
		{
			constexpr double StepHours = 0.001;
			const double Share = static_cast<double>(Seen.Iron) / FMath::Max(Seen.Steps, 1);
			const double MostOff = 3.0 / FMath::Max(Seen.Steps, 1);
			const int32 Frames = FMath::RoundToInt32(Seen.Frames);
			// The board has the slowest machine in whole percent, and takes a slot when it is over. The books take it when the machine
			// has work again, so while the night is under way the last slots of some may count on the board already, or not.
			constexpr double HalfPercent = 0.005 + 1.0e-6;
			double Lowest = Seen.Slowest;
			for (const TPair<int32, FBooks::FNight::FSlot>& Slot : Seen.Slots)
			{
				Lowest = !Told.bOver && Slot.Value.Steps > 0 ? FMath::Min(Lowest, Slot.Value.Sum / Slot.Value.Steps) : Lowest;
			}
			const bool bSlowest = Told.SlowestSpeed >= Lowest - HalfPercent && Told.SlowestSpeed <= Seen.Slowest + HalfPercent;
			const bool bPassed = Share >= AANight::IronShare && Frames >= AANight::LeastFrames && Told.SlowestSpeed >= AANight::LeastSpeed;
			const bool bClose = FMath::Abs(Share - AANight::IronShare) <= MostOff;
			if (FMath::Abs(Told.SoFarHours - Seen.Steps * StepHours) <= 1.5 * StepHours && FMath::Abs(Told.IronShare - Share) <= MostOff && Told.Frames == Frames
				&& bSlowest && (!Told.bOver || Told.bPassed == bPassed || bClose))
			{
				return FString();
			}
			return FString::Printf(TEXT("the night of day %d, as told: %.4f h, iron %.5f, %d frames, slowest %.6f, %s; as its steps showed it: %.4f h, iron %.5f, %d frames, slowest %.6f, %s; "),
				Told.Day, Told.SoFarHours, Told.IronShare, Told.Frames, Told.SlowestSpeed, !Told.bOver ? TEXT("under way") : Told.bPassed ? TEXT("passed") : TEXT("not passed"),
				Seen.Steps * StepHours, Share, Frames, Seen.Slowest, bPassed ? TEXT("passed") : TEXT("not passed"));
		}

		/** 07:30s since the first day's. */
		int32 MorningsBy(double Hours)
		{
			return FMath::Max(0, FMath::FloorToInt32((Hours - UAAEconomySubsystem::SledgeHour) / 24.0));
		}
	}

	FBooks::FBooks(FGame& InGame) : Game(InGame)
	{
		FString Why;
		CountAll(Game.Sim().Processes, Page.Items, Why);
		for (const FAAPiece& Piece : Game.Build->GetPieces())
		{
			Page.Known.Add(Piece.Id, Piece.Type);
			Page.Free.Add(Piece.Id);
		}
		for (const EAAPieceType Type : MachineTypes)
		{
			Page.Crates.Add(Type, Game.Economy->GetCrates(Type));
		}
		Page.Order = OrderOf(*Game.Night);
		Began = Game.Now();
		Page.Sledges = MorningsBy(Began);
		LookAtMachines(false);
		StepHandle = Game.Heat->OnSimStepped.AddRaw(this, &FBooks::HandleStep);
		SledgeHandle = Game.Economy->OnSledge.AddRaw(this, &FBooks::HandleSledge);
	}

	FBooks::~FBooks()
	{
		Game.Heat->OnSimStepped.Remove(StepHandle);
		Game.Economy->OnSledge.Remove(SledgeHandle);
	}

	void FBooks::Add(const FAAGoods& Goods, double Times)
	{
		const FAAItemTable& Items = Game.Sim().Processes.GetItems();
		for (const FAAGoodsLine& Line : Goods.Lines)
		{
			const int32 Item = Items.Find(*Line.Item.ToString());
			if (Page.Items.IsValidIndex(Item))
			{
				Page.Items[Item] += Line.Quantity * Times;
			}
			else
			{
				Fault = FString::Printf(TEXT("goods the sim does not know: %s"), *Line.Item.ToString());
			}
		}
	}

	void FBooks::Given(const FAAGoods& Goods)
	{
		Add(Goods, 1.0);
	}

	void FBooks::HandleSledge(const FAAGoods& Goods)
	{
		// What it should bring, not what it says it brought.
		Add({ { TEXT("timber"), 900.0 }, { TEXT("hematite_ore"), 300.0 }, { TEXT("clay"), 100.0 }, { TEXT("limestone"), 60.0 }, { TEXT("native_copper"), 40.0 } }, 1.0);
		++Page.Sledges;
	}

	void FBooks::HandleStep(double /*DtSeconds*/)
	{
		LookAtMachines(true);
		LookAtNight();
		LookAtOrders();
	}

	void FBooks::LookAtNight()
	{
		auto Close = [](FNight& Night, const FNight::FSlot& Slot)
		{
			Night.Slowest = Slot.Steps > 0 ? FMath::Min(Night.Slowest, Slot.Sum / Slot.Steps) : Night.Slowest;
		};
		// The step ended now. It is of the night if it ended after 17:30 and not after 07:30.
		const double Into = FMath::Fmod(Game.Now() - AANight::FromHour + 48.0 - 1.0e-6, 24.0);
		if (Into >= AANight::LengthHours)
		{
			if (Page.bNight)
			{
				for (const TPair<int32, FNight::FSlot>& Slot : Page.Nights.Last().Slots)
				{
					Close(Page.Nights.Last(), Slot.Value);
				}
			}
			Page.bNight = false;
			return;
		}
		if (!Page.bNight)
		{
			Page.bNight = true;
			Page.Nights.AddDefaulted();
		}
		FNight& Night = Page.Nights.Last();
		++Night.Steps;
		Night.Iron += bIron ? 1 : 0;
		Night.Frames += FramesMade;
		const int32 Now = FMath::FloorToInt32((Into - 0.0005) / AANight::SlotHours);
		for (const FAAPiece& Piece : Game.Build->GetPieces())
		{
			FAAMachineView View;
			if (AABuild::IsMachine(Piece.Type) && Game.Heat->GetMachineView(Piece.Id, View) && View.bOn && View.bHasWork)
			{
				FNight::FSlot& Slot = Night.Slots.FindOrAdd(Piece.Id);
				if (Slot.Slot != Now)
				{
					Close(Night, Slot);
					Slot = { Now };
				}
				++Slot.Steps;
				Slot.Sum += View.Speed;
			}
		}
	}

	void FBooks::LookAtMachines(bool bBook)
	{
		const FAAProcessSystem& Processes = Game.Sim().Processes;
		const FAAItemTable& Items = Processes.GetItems();
		const int32 Bloom = Items.Find(TEXT("iron_bloom"));
		const int32 Frame = Items.Find(TEXT("frame"));
		bIron = false;
		FramesMade = 0.0;
		Hands.SetNum(Processes.NumMachines());
		for (int32 Index = 0; Index < Hands.Num(); ++Index)
		{
			FHand& Hand = Hands[Index];
			const FAAProcessMachine& Machine = Processes.GetMachine(Index);
			if (!Machine.bAlive)
			{
				Hand = FHand();
				continue;
			}
			if (bBook && Hand.bAlive)
			{
				if (Machine.Batches != Hand.Batches)
				{
					FAABatchResult Result;
					if (Machine.Batches != Hand.Batches + 1 || !Processes.GetRecipes().Num() || Hand.Recipe < 0
						|| !FAARecipeTable::RunBatch(Processes.GetRecipes()[Hand.Recipe], Items, Hand.Batch, Result))
					{
						Fault = FString::Printf(TEXT("machine %d of the sim went from %lld to %lld batches in one step, with %d lots in hand"), Index, Hand.Batches, Machine.Batches, Hand.Batch.Num());
					}
					for (const FAALot& Lot : Hand.Batch)
					{
						Page.Items[Lot.Item] -= Lot.Quantity;
					}
					for (const FAALot& Lot : Result.Outputs)
					{
						if (Lot.Quantity > 0.0)
						{
							Page.Items[Lot.Item] += Lot.Quantity;
							bIron |= Lot.Item == Bloom;
							FramesMade += Lot.Item == Frame ? Lot.Quantity : 0.0;
						}
					}
				}
				else if (Machine.Progress > Hand.Progress && Machine.Recipe >= 0)
				{
					bIron |= Processes.GetRecipes()[Machine.Recipe].Outputs.ContainsByPredicate([Bloom](const FAARecipeOutput& Output) { return Output.Item == Bloom; });
				}
				const TConstArrayView<int32> Fuels = Processes.GetFuels(Machine.Building);
				for (int32 Fuel = 0; Fuel < Fuels.Num() && Fuel < Machine.BurntKg.Num() && Fuel < Hand.Burnt.Num(); ++Fuel)
				{
					Page.Items[Fuels[Fuel]] -= Items[Fuels[Fuel]].QuantityOfMass(Machine.BurntKg[Fuel] - Hand.Burnt[Fuel]);
				}
			}
			Hand.bAlive = true;
			Hand.Batches = Machine.Batches;
			Hand.Recipe = Machine.Recipe;
			Hand.Progress = Machine.Progress;
			Hand.Batch = Machine.Batch;
			Hand.Burnt = Machine.BurntKg;
		}
	}

	void FBooks::LookAtOrders()
	{
		const int32 Now = OrderOf(*Game.Night);
		if (Now == Page.Order)
		{
			return;
		}
		if (Now != Page.Order + 1)
		{
			Fault = FString::Printf(TEXT("the orders went from number %d to %d"), Page.Order, Now);
		}
		// What the survey said tells whether it was met. What it takes and sends is written down here once more.
		const bool bMet = Game.Night->GetOrders().GetLastAnswer().ToString().Contains(TEXT("received"));
		if (bMet && Page.Order == 2)
		{
			Add({ { TEXT("frame"), 10.0 } }, -1.0);
			Add({ { TEXT("timber"), 600.0 } }, 1.0);
			++Page.Crates[EAAPieceType::Bloomery];
			++Page.Crates[EAAPieceType::Press];
		}
		else if (bMet && Page.Order == 3)
		{
			Add({ { TEXT("frame"), 20.0 } }, -1.0);
			Add({ { TEXT("timber"), 600.0 }, { TEXT("iron_rod"), 40.0 } }, 1.0);
		}
		Page.Order = Now;
	}

	void FBooks::Settle()
	{
		LookAtOrders();
		for (const FAAPiece& Piece : Game.Build->GetPieces())
		{
			if (!Page.Known.Contains(Piece.Id))
			{
				Page.Known.Add(Piece.Id, Piece.Type);
				// The rule: a machine that waits in its crate is taken first, and nothing is paid.
				int32* Crates = Page.Crates.Find(Piece.Type);
				if (Crates && *Crates > 0)
				{
					--*Crates;
					Page.FromCrate.Add(Piece.Id);
				}
				else
				{
					Add(UAAEconomySubsystem::PriceOf(Piece.Type), -1.0);
				}
			}
		}
		for (auto It = Page.Known.CreateIterator(); It; ++It)
		{
			if (Game.Build->FindPiece(It.Key()) == nullptr)
			{
				if (Page.FromCrate.Remove(It.Key()) > 0)
				{
					++Page.Crates[It.Value()];
				}
				else if (Page.Free.Remove(It.Key()) == 0)
				{
					Add(UAAEconomySubsystem::PriceOf(It.Value()), 1.0);
				}
				It.RemoveCurrent();
			}
		}
		// The indices of the sim's machines may belong to others now, and a batch may have been given back.
		LookAtMachines(false);
	}

	void FBooks::PutBack(const FPage& Saved)
	{
		Page = Saved;
		LookAtMachines(false);
	}

	FString FBooks::Check() const
	{
		if (!Fault.IsEmpty())
		{
			return Fault;
		}
		const FAAProcessSystem& Processes = Game.Sim().Processes;
		const FAAItemTable& Items = Processes.GetItems();
		TArray<double> There;
		FString Why;
		if (!CountAll(Processes, There, Why))
		{
			return Why;
		}
		for (int32 Item = 0; Item < There.Num(); ++Item)
		{
			const double Kg = Items[Item].MassOf(There[Item] - Page.Items[Item]);
			WorstKg = FMath::Max(WorstKg, FMath::Abs(Kg));
			// Of 30 t in one store, a stove's few grams a step are taken with an error of a hundred-millionth of a gram: over weeks that adds up.
			if (!(FMath::Abs(Kg) <= MostKgOff + 1.0e-10 * Items[Item].MassOf(There[Item])))
			{
				Why += FString::Printf(TEXT("%s%s: %.9g there, %.9g by the books (%.3g kg %s)"), Why.IsEmpty() ? TEXT("") : TEXT("; "), *Items[Item].Name, There[Item], Page.Items[Item],
					FMath::Abs(Kg), Kg > 0.0 ? TEXT("from nothing") : TEXT("lost"));
			}
		}
		if (!Why.IsEmpty())
		{
			return Why;
		}
		for (const EAAPieceType Type : MachineTypes)
		{
			if (Game.Economy->GetCrates(Type) != Page.Crates[Type])
			{
				return FString::Printf(TEXT("%d crates of %s, %d by the books"), Game.Economy->GetCrates(Type), NameOf(Type), Page.Crates[Type]);
			}
		}
		const int32 Mornings = MorningsBy(Game.Now());
		if (Page.Sledges != Mornings)
		{
			return FString::Printf(TEXT("%d sledges came in %d mornings"), Page.Sledges, Mornings);
		}
		const int32 Judged = Game.Night->GetNightBook().CountJudged();
		if (Judged != Mornings - MorningsBy(Began))
		{
			return FString::Printf(TEXT("%d nights were judged in %d mornings"), Judged, Mornings);
		}
		// Each night of which there are still words on the board, and the one under way.
		const TArray<FAANightResult>& Told = Game.Night->GetNights();
		for (int32 Index = 0; Index < Told.Num() && Judged - Told.Num() + Index < Page.Nights.Num(); ++Index)
		{
			Why += CompareNight(Told[Index], Page.Nights[Judged - Told.Num() + Index]);
		}
		if (Page.bNight && Game.Night->GetTonight() != nullptr)
		{
			Why += CompareNight(*Game.Night->GetTonight(), Page.Nights.Last());
		}
		return Why;
	}

	// ---------------------------------------------------------------------------------------------
	// The checks
	// ---------------------------------------------------------------------------------------------

	namespace
	{
		/** No colder than the coldest hour of a day, no hotter than the hottest that any recipe may be. */
		double LowestCelsius()
		{
			static const double Lowest = []
			{
				double Low = 0.0;
				for (int32 Minute = 0; Minute < 24 * 60; ++Minute)
				{
					Low = FMath::Min(Low, UAATimeOfDaySubsystem::AmbientCelsiusAt(Minute / 60.0));
				}
				return Low - 0.01;
			}();
			return Lowest;
		}

		double HighestCelsius(const FAAProcessSystem& Processes)
		{
			double High = 0.0;
			for (int32 Recipe = 0; Recipe < Processes.GetRecipes().Num(); ++Recipe)
			{
				const double Max = Processes.GetRecipes()[Recipe].TMax;
				High = Max < 1.0e5 ? FMath::Max(High, Max - Kelvin) : High;
			}
			return High;
		}

		bool IsSensible(double Celsius, double High)
		{
			return FMath::IsFinite(Celsius) && Celsius >= LowestCelsius() && Celsius <= High;
		}

		/** What the pieces say about every cell and face of a box that holds them all, with one cell of open air round it. */
		struct FPlan
		{
			explicit FPlan(const TArray<FAAPiece>& Pieces)
			{
				FAAGridBox Box(FIntVector(0, 0, 0), FIntVector(1, 1, 1));
				for (const FAAPiece& Piece : Pieces)
				{
					const FAAGridBox Cells = AABuild::GetCells(Piece);
					for (int32 Axis = 0; Axis < 3; ++Axis)
					{
						Box.Min[Axis] = FMath::Min(Box.Min[Axis], Cells.Min[Axis]);
						Box.Max[Axis] = FMath::Max(Box.Max[Axis], Cells.Max[Axis]);
					}
				}
				Min = Box.Min - FIntVector(2, 2, 2);
				Size = Box.Max + FIntVector(2, 2, 2) - Min;
				Solid.SetNumZeroed(Size.X * Size.Y * Size.Z);
				for (TArray<uint8>& Each : Walls)
				{
					Each.SetNumZeroed(Solid.Num());
				}
				for (const FAAPiece& Piece : Pieces)
				{
					if (Piece.Type == EAAPieceType::Foundation || AABuild::IsMachine(Piece.Type))
					{
						ForEach(AABuild::GetCells(Piece), [&](const FIntVector& Cell) { Solid[At(Cell)] = Piece.Type == EAAPieceType::Foundation ? 1 : 2; });
					}
					const FAAFaceBox Faces = AABuild::GetFaces(Piece);
					if (!Faces.IsEmpty())
					{
						ForEach(Faces.Cells, [&](const FIntVector& Cell) { Walls[Faces.Axis][At(Cell)] = Piece.Type == EAAPieceType::BrickWall ? 2 : 1; });
					}
				}
			}

			int32 At(const FIntVector& Cell) const { return Cell.X - Min.X + Size.X * (Cell.Y - Min.Y + Size.Y * (Cell.Z - Min.Z)); }
			bool Has(const FIntVector& Cell) const
			{
				return Cell.X >= Min.X && Cell.Y >= Min.Y && Cell.Z >= Min.Z && Cell.X < Min.X + Size.X && Cell.Y < Min.Y + Size.Y && Cell.Z < Min.Z + Size.Z;
			}
			template <typename FuncType>
			static void ForEach(const FAAGridBox& Box, FuncType&& Func)
			{
				for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
				{
					for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
					{
						for (int32 X = Box.Min.X; X < Box.Max.X; ++X)
						{
							Func(FIntVector(X, Y, Z));
						}
					}
				}
			}
			FAAGridBox GetBox() const { return FAAGridBox(Min, Min + Size); }

			/** Which part of the air each cell belongs to: 1 for outdoors, 2 and up for rooms, 0 for a foundation. Machines are no obstacle. */
			TArray<int32> FindRooms() const
			{
				TArray<int32> Part;
				Part.SetNumZeroed(Solid.Num());
				TArray<FIntVector> Open;
				auto Fill = [&](const FIntVector& From, int32 Number)
				{
					Part[At(From)] = Number;
					Open.Add(From);
					while (Open.Num() > 0)
					{
						const FIntVector Cell = Open.Pop(EAllowShrinking::No);
						for (int32 Axis = 0; Axis < 3; ++Axis)
						{
							for (int32 Side = 0; Side < 2; ++Side)
							{
								FIntVector Next = Cell;
								Next[Axis] += Side == 0 ? -1 : 1;
								if (!Has(Next) || Part[At(Next)] != 0 || Solid[At(Next)] == 1 || Walls[Axis][At(Side == 0 ? Cell : Next)] != 0)
								{
									continue;
								}
								Part[At(Next)] = Number;
								Open.Add(Next);
							}
						}
					}
				};
				Fill(Min, 1);
				int32 Number = 1;
				ForEach(GetBox(), [&](const FIntVector& Cell)
				{
					if (Part[At(Cell)] == 0 && Solid[At(Cell)] != 1)
					{
						Fill(Cell, ++Number);
					}
				});
				return Part;
			}

			FIntVector Min;
			FIntVector Size;
			TArray<uint8> Solid;     // 1: foundation, 2: machine
			TArray<uint8> Walls[3];  // on the low face, by axis; 1: timber, 2: brick
		};
	}

	FString CheckPieces(const FGame& Game)
	{
		const FAASimWorld& Sim = Game.Sim();
		const TArray<FAAPiece>& Pieces = Game.Build->GetPieces();
		const double High = HighestCelsius(Sim.Processes);
		int32 Machines = 0;
		int32 Stores = 0;
		int32 Openings = 0;
		TSet<int32> Ids;
		for (const FAAPiece& Piece : Pieces)
		{
			auto Bad = [&Piece](const FString& What) { return Text(Piece) + TEXT(": ") + What; };
			bool bTwice = false;
			Ids.Add(Piece.Id, &bTwice);
			if (bTwice || Piece.Id <= 0)
			{
				return Bad(TEXT("its number is not its own"));
			}
			if (AABuild::HasOpening(Piece.Type))
			{
				++Openings;
				bool bOpen = false;
				if (!Game.Heat->GetOpeningState(Piece.Id, bOpen) || bOpen != Piece.bDoorOpen)
				{
					return Bad(TEXT("the sim has its door or vent otherwise"));
				}
			}
			FAAMachineLook Look;
			if (Piece.Type == EAAPieceType::Store)
			{
				++Stores;
				FAAGoods Goods;
				if (!Game.Heat->GetStoreGoods(Piece.Id, Goods) || !Game.Heat->GetMachineLook(Piece.Id, Look) || !(Look.Fill >= 0.0 && Look.Fill <= 1.0) || !IsSensible(Look.BodyCelsius, High))
				{
					return Bad(TEXT("no store, or it looks odd"));
				}
				if (Goods.Lines.ContainsByPredicate([](const FAAGoodsLine& Line) { return !(Line.Quantity > 0.0) || !AAGoods::AllItems().Contains(Line.Item); }))
				{
					return Bad(TEXT("goods that make no sense: ") + Goods.ToText().ToString());
				}
			}
			if (!AABuild::IsMachine(Piece.Type))
			{
				continue;
			}
			++Machines;
			FAAMachineView View;
			if (!Game.Heat->GetMachineView(Piece.Id, View) || !Game.Heat->GetMachineLook(Piece.Id, Look))
			{
				return Bad(TEXT("no machine to the sim"));
			}
			if (View.PieceId != Piece.Id || View.Type != Piece.Type)
			{
				return Bad(TEXT("another machine answers"));
			}
			for (const double Celsius : { View.FeltCelsius, View.BodyCelsius, Look.BodyCelsius, View.bHasHearth ? View.HearthCelsius : 0.0 })
			{
				if (!IsSensible(Celsius, High))
				{
					return Bad(FString::Printf(TEXT("feels %.6g C, is %.6g C, its hearth %.6g C"), View.FeltCelsius, View.BodyCelsius, View.HearthCelsius));
				}
			}
			for (const double Share : { View.Speed, View.Progress, Look.Speed, Look.Fire })
			{
				if (!(Share >= 0.0 && Share <= 1.0))
				{
					return Bad(FString::Printf(TEXT("speed %g, progress %g, fire %g"), View.Speed, View.Progress, Look.Fire));
				}
			}
			for (const double Number : { View.FireKilowatts, View.FlueKilowatts, View.FuelKgPerMinute })
			{
				if (!(Number >= 0.0 && Number < 1000.0))
				{
					return Bad(FString::Printf(TEXT("its fire: %g kW, %g kW up the flue, %g kg a minute"), View.FireKilowatts, View.FlueKilowatts, View.FuelKgPerMinute));
				}
			}
			if (!FMath::IsFinite(View.RoomKilowatts) || FMath::Abs(View.RoomKilowatts) > 1000.0)
			{
				return Bad(FString::Printf(TEXT("gives the room %g kW"), View.RoomKilowatts));
			}
			const TArray<int32> Near = AABuild::StoresWithin(Pieces, AABuild::GetFootprintMiddle(Piece), UAAEconomySubsystem::StoreReachMetres);
			if (View.StorePieceId != (Near.Num() > 0 ? Near[0] : 0))
			{
				return Bad(FString::Printf(TEXT("works from store %d, the nearest is %d"), View.StorePieceId, Near.Num() > 0 ? Near[0] : 0));
			}
			if ((View.Work == EAAWork::Off) == View.bOn || (View.Work == EAAWork::NoRecipe && View.Recipes.Num() > 0) || (View.Work == EAAWork::NoStore && View.StorePieceId != 0)
				|| (View.Work == EAAWork::Working && Piece.Type != EAAPieceType::Stove && !View.bHasWork))
			{
				return Bad(FString::Printf(TEXT("says it does %d with %d recipes, store %d, %s"), static_cast<int32>(View.Work), View.Recipes.Num(), View.StorePieceId, View.bOn ? TEXT("on") : TEXT("off")));
			}
			const TArray<FAARecipeView> Known = Game.Heat->GetRecipesFor(Piece.Type);
			for (const FName Recipe : View.Recipes)
			{
				if (!Known.ContainsByPredicate([Recipe](const FAARecipeView& Each) { return Each.Id == Recipe; }))
				{
					return Bad(TEXT("is to make what it cannot: ") + Recipe.ToString());
				}
			}
			if (View.Inside.Lines.ContainsByPredicate([](const FAAGoodsLine& Line) { return !(Line.Quantity > 0.0); }))
			{
				return Bad(TEXT("goods inside that make no sense: ") + View.Inside.ToText().ToString());
			}
		}

		// The sim has these and no others.
		auto Alive = [](int32 Num, auto&& IsAlive)
		{
			int32 Count = 0;
			for (int32 Index = 0; Index < Num; ++Index)
			{
				Count += IsAlive(Index) ? 1 : 0;
			}
			return Count;
		};
		const int32 SimMachines = Alive(Sim.Processes.NumMachines(), [&](int32 Index) { return Sim.Processes.IsMachine(Index); });
		const int32 SimBodies = Alive(Sim.Heat.NumMachines(), [&](int32 Index) { return Sim.Heat.GetMachine(Index).bAlive; });
		const int32 SimStores = Alive(Sim.Processes.NumStores(), [&](int32 Index) { return Sim.Processes.IsStore(Index); });
		const int32 SimOpenings = Alive(Sim.Heat.NumOpenings(), [&](int32 Index) { return Sim.Heat.GetOpening(Index).bAlive; });
		if (SimMachines != Machines || SimBodies != Machines || SimStores != Stores || SimOpenings != Openings)
		{
			return FString::Printf(TEXT("%d machines, %d stores and %d doors and vents stand; the sim has %d (%d bodies), %d and %d"), Machines, Stores, Openings, SimMachines, SimBodies, SimStores, SimOpenings);
		}
		return FString();
	}

	FString CheckCells(const FGame& Game)
	{
		const FAAHeatWorld& Heat = Game.Sim().Heat;
		const FPlan Plan(Game.Build->GetPieces());
		const int32 Timber = Heat.GetWallTypes().Find(TEXT("timber_plank"));
		const int32 Brick = Heat.GetWallTypes().Find(TEXT("brick"));
		const TArray<int32> Part = Plan.FindRooms();
		TMap<int32, int32> RoomOfPart;
		TMap<int32, int32> PartOfRoom;
		FString Wrong;
		FPlan::ForEach(Plan.GetBox(), [&](const FIntVector& Cell)
		{
			if (!Wrong.IsEmpty())
			{
				return;
			}
			const FIntVector SimCell = ToSimCell(Cell);
			const int32 At = Plan.At(Cell);
			if (Heat.IsFoundation(SimCell) != (Plan.Solid[At] == 1))
			{
				Wrong = FString::Printf(TEXT("cell %s: %s in the sim"), *Text(Cell), Plan.Solid[At] == 1 ? TEXT("no foundation") : TEXT("a foundation"));
				return;
			}
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				const int32 Wall = Heat.GetWall(SimCell, static_cast<EAAAxis>(Axis));
				const uint8 Wanted = Plan.Walls[Axis][At];
				if (Wanted == 0 ? Wall >= 0 : Wall != (Wanted == 2 ? Brick : Timber))
				{
					Wrong = FString::Printf(TEXT("the low face of cell %s, axis %d: wall %d in the sim, %s by the pieces"), *Text(Cell), Axis, Wall, Wanted == 0 ? TEXT("none") : Wanted == 2 ? TEXT("brick") : TEXT("timber"));
					return;
				}
			}
			// Rooms: worked out anew here, from the pieces alone.
			const int32 Room = Heat.GetRoomAt(SimCell);
			if ((Room >= 0) != (Part[At] >= 2))
			{
				Wrong = FString::Printf(TEXT("cell %s: %s, room %d in the sim"), *Text(Cell), Part[At] >= 2 ? TEXT("closed in") : TEXT("open to outdoors"), Room);
				return;
			}
			if (Room >= 0)
			{
				const int32* Other = RoomOfPart.Find(Part[At]);
				const int32* OtherPart = PartOfRoom.Find(Room);
				if ((Other && *Other != Room) || (OtherPart && *OtherPart != Part[At]) || !Heat.GetRoom(Room).bAlive)
				{
					Wrong = FString::Printf(TEXT("cell %s: room %d, where its air reaches from room %d"), *Text(Cell), Room, Other ? *Other : -1);
					return;
				}
				RoomOfPart.Add(Part[At], Room);
				PartOfRoom.Add(Room, Part[At]);
			}
		});
		for (int32 Room = 0; Room < Heat.NumRooms() && Wrong.IsEmpty(); ++Room)
		{
			if (Heat.GetRoom(Room).bAlive && !PartOfRoom.Contains(Room))
			{
				Wrong = FString::Printf(TEXT("the sim has a room %d where nothing is closed in"), Room);
			}
		}
		return Wrong;
	}

	FString CheckTemperatures(const FGame& Game)
	{
		const double High = HighestCelsius(Game.Sim().Processes);
		const FAAHeatWorld& Heat = Game.Sim().Heat;
		const FPlan Plan(Game.Build->GetPieces());
		const FIntVector Offset = ToSimCell(FIntVector::ZeroValue);
		const int32 Top = FMath::Min(Plan.Min.Z + Plan.Size.Z, UAAHeatBridgeSubsystem::GetSimBox().Max.Z);
		TArray<float> Layer;
		for (int32 Z = FMath::Max(Plan.Min.Z, UAAHeatBridgeSubsystem::GetSimBox().Min.Z); Z < Top; ++Z)
		{
			const FIntVector From = Plan.Min + Offset;
			Heat.CopySlice(Z + Offset.Z, From.X, From.Y, From.X + Plan.Size.X, From.Y + Plan.Size.Y, Layer);
			if (Layer.Num() != Plan.Size.X * Plan.Size.Y)
			{
				return TEXT("the sim gives no temperatures");
			}
			for (int32 Index = 0; Index < Layer.Num(); ++Index)
			{
				if (!IsSensible(Layer[Index] - Kelvin, High))
				{
					return FString::Printf(TEXT("cell %s is at %g C"), *Text(FIntVector(Plan.Min.X + Index % Plan.Size.X, Plan.Min.Y + Index / Plan.Size.X, Z)), Layer[Index] - Kelvin);
				}
			}
		}
		// Rooms as the panel shows them, and the numbers that go with them. Outdoors it tells of those with a door that stands open.
		TArray<FAAOpenRoomView> Open;
		Game.Heat->GetOpenRooms(FVector::ZeroVector, Open);
		if (const FAAOpenRoomView* None = Open.FindByPredicate([&Heat](const FAAOpenRoomView& One) { return !Heat.GetRoom(One.Room).bAlive || !(One.Metres >= 0.0); }))
		{
			return FString::Printf(TEXT("room %d, %g m away, is said to stand open, and is none"), None->Room, None->Metres);
		}
		for (int32 Index = 0; Index < Heat.NumRooms(); ++Index)
		{
			const FAARoom& Room = Heat.GetRoom(Index);
			if (!Room.bAlive)
			{
				continue;
			}
			FAARoomView View;
			const FVector Middle = AABuild::GridToWorld(FVector(Room.Cell - Offset) + FVector(0.5));
			if (!Game.Heat->GetRoomView(Middle, View) || View.Kind != FAARoomView::EKind::Room || View.Room != Index || !IsSensible(View.Celsius, High) || !(View.AirCubicMetres >= 0.0)
				|| View.OpeningsOpen > View.Openings || !(View.AirPerSecond >= 0.0))
			{
				return FString::Printf(TEXT("room %d at %s: %g C, %g m3, %d of %d openings open"), Index, *Text(Room.Cell - Offset), View.Celsius, View.AirCubicMetres, View.OpeningsOpen, View.Openings);
			}
			const int32 Told = Open.FilterByPredicate([Index](const FAAOpenRoomView& One) { return One.Room == Index; }).Num();
			// By the pieces and by what lies on the two sides of each doorway, and not by the sim's openings.
			const bool bDoorOpen = Game.Build->GetPieces().ContainsByPredicate([&Heat, Index](const FAAPiece& Piece)
			{
				if (Piece.Type != EAAPieceType::DoorWall || !Piece.bDoorOpen)
				{
					return false;
				}
				const FAAFaceBox Doorway = AABuild::GetOpeningFaces(Piece);
				FIntVector Before = Doorway.Cells.Min;
				--Before[Doorway.Axis];
				const int32 A = Heat.GetRoomAt(ToSimCell(Before));
				const int32 B = Heat.GetRoomAt(ToSimCell(Doorway.Cells.Min));
				return (A == Index && B < 0) || (B == Index && A < 0);
			});
			if (Told != (bDoorOpen ? 1 : 0))
			{
				return FString::Printf(TEXT("room %d at %s, %d of %d openings open, %s, is said to stand open %d times"), Index, *Text(Room.Cell - Offset), View.OpeningsOpen, View.Openings,
					bDoorOpen ? TEXT("a door to the outdoors among them") : TEXT("no door to the outdoors among them"), Told);
			}
			for (const double Kilowatts : { View.FromMachines, View.ThroughWalls, View.ThroughFloor, View.ThroughOpenings, View.AirPerSecond })
			{
				if (!FMath::IsFinite(Kilowatts) || FMath::Abs(Kilowatts) > 10000.0)
				{
					return FString::Printf(TEXT("room %d at %s: %g kW from machines, %g through walls, %g through the floor, %g through openings"), Index, *Text(Room.Cell - Offset),
						View.FromMachines, View.ThroughWalls, View.ThroughFloor, View.ThroughOpenings);
				}
			}
		}
		// The books: of the heat that is there, and of the hearths.
		const FAAHeatBooks Books = Heat.GetBooks();
		const double There = Heat.GetTotalEnergy();
		const double Came = Books.FromMachines + Books.FromBodies + Books.FromBuilding;
		const double Most = FMath::Max3(FMath::Abs(Books.FromMachines) + FMath::Abs(Books.FromBuilding), FMath::Abs(Books.Lost()), 1.0);
		if (!(FMath::Abs(There - (Came - Books.Lost())) <= 1.0e-9 * Most))
		{
			return FString::Printf(TEXT("%.12g J are there, %.12g J by the books (%.12g came, %.12g left)"), There, Came - Books.Lost(), Came, Books.Lost());
		}
		const FAAProcessSystem& Processes = Game.Sim().Processes;
		const double In = Processes.GetFuelJoules() + Processes.GetHearthBatchJoules() + Processes.GetHearthJoulesAdded();
		const double Out = Processes.GetShellJoules() + Processes.GetFlueJoules() + Processes.GetHearthJoules();
		if (!(FMath::Abs(In - Out) <= 1.0e-9 * (FMath::Abs(Processes.GetFuelJoules()) + FMath::Abs(Processes.GetHearthBatchJoules()) + FMath::Abs(Processes.GetShellJoules()) + Processes.GetHearthJoules() + 1.0)))
		{
			return FString::Printf(TEXT("the fires' books: %.12g J came, %.12g J went or are there"), In, Out);
		}
		return FString();
	}

	FString FVisorWatch::Check(const FGame& Game)
	{
		using UBridge = UAAHeatBridgeSubsystem;
		// Twice what may be between a copy and the numbers its revision was given for. The face of a wall may be further
		// off: a chunk's number goes by its cells and by the cold outdoors, and a stove right behind a wall warms it
		// through while the air on this side stays as it is.
		constexpr float MostOff = 0.045f;
		constexpr float MostOffWalls = 0.5f;
		const FPlan Plan(Game.Build->GetPieces());
		const TArray<int32> Part = Plan.FindRooms();
		const double High = HighestCelsius(Game.Sim().Processes);
		const FIntVector Count = UBridge::GetChunkCount();
		TArray<FVector4f> Cells;
		Cells.SetNumUninitialized(UBridge::CellsPerChunk);
		for (int32 Index = 0; Index < Count.X * Count.Y * Count.Z; ++Index)
		{
			const FIntVector Chunk(Index % Count.X, Index / Count.X % Count.Y, Index / (Count.X * Count.Y));
			const uint32 Revision = Game.Heat->GetChunkRevision(Chunk);
			if (!Game.Heat->CopyChunk(Chunk, Cells))
			{
				return FString::Printf(TEXT("the visor gets no chunk %s"), *Text(Chunk));
			}
			FCopy& Copy = Copies.FindOrAdd(Chunk);
			const bool bSame = Copy.Cells.Num() == Cells.Num() && Copy.Revision == Revision;
			for (int32 At = 0; At < Cells.Num(); ++At)
			{
				const FVector4f& Now = Cells[At];
				const int32 Zone = static_cast<int32>(Now.W);
				const FIntVector Cell = UBridge::GetSimBox().Min + Chunk * UBridge::ChunkCells
					+ FIntVector(At % UBridge::ChunkCells, At / UBridge::ChunkCells % UBridge::ChunkCells, At / (UBridge::ChunkCells * UBridge::ChunkCells));
				const bool bPlan = Plan.Has(Cell);
				const uint8 Solid = bPlan ? Plan.Solid[Plan.At(Cell)] : 0;
				const bool bRoom = bPlan && Solid == 0 && Part[Plan.At(Cell)] >= 2;
				// A machine's zone also holds that of the air it stands in.
				const int32 Air = Zone % UBridge::MachineZones;
				const bool bRoomZone = Air >= UBridge::FirstRoomZone && Air < UBridge::FirstRoomZone + UBridge::NumRoomZones;
				const bool bOutdoorZone = Air == UBridge::OutdoorZone || Air == UBridge::OutsideOfWallZone;
				const bool bRight = Solid == 1 ? Zone == UBridge::FoundationZone
					: Solid == 2 ? UBridge::IsMachineZone(Zone) && (bRoomZone || bOutdoorZone)
					: !UBridge::IsMachineZone(Zone) && (bRoom ? bRoomZone : bOutdoorZone);
				if (!bRight)
				{
					return FString::Printf(TEXT("the visor has cell %s in zone %d"), *Text(Cell), Zone);
				}
				if (Zone == UBridge::OutdoorZone)
				{
					continue;
				}
				for (int32 Axis = 0; Axis < 3; ++Axis)
				{
					if (!IsSensible(Now[Axis] - Kelvin, High))
					{
						return FString::Printf(TEXT("the visor shows cell %s at %g C"), *Text(Cell), Now[Axis] - Kelvin);
					}
					// Outdoor air beside a wall goes by the clock, whatever the number says.
					const float Off = bSame ? FMath::Abs(Now[Axis] - Copy.Cells[At][Axis]) : 0.0f;
					if (Zone != UBridge::OutsideOfWallZone && Off > MostOff && (Off > MostOffWalls || FMath::Abs(Now[Axis] - Kelvin - Game.Heat->GetCellCelsius(Cell)) < 1.0e-4))
					{
						return FString::Printf(TEXT("the visor still shows cell %s at %.4f C across axis %d, and it is %.4f C (zone %d)"), *Text(Cell), Copy.Cells[At][Axis] - Kelvin, Axis, Now[Axis] - Kelvin, Zone);
					}
				}
				// Beyond the zone a machine's own temperature, in steps of an eighth of a kelvin.
				if (bSame && (static_cast<int32>(Copy.Cells[At].W) != Zone || FMath::Abs(Copy.Cells[At].W - Now.W) * UBridge::KelvinPerZone > MostOff + 0.125f))
				{
					return FString::Printf(TEXT("the visor still has cell %s in zone %g, and it is in %g"), *Text(Cell), Copy.Cells[At].W, Now.W);
				}
			}
			if (!bSame)
			{
				Copy.Revision = Revision;
				Copy.Cells = Cells;
			}
		}
		return FString();
	}

	namespace
	{
		/** A save without the part about the player: where he stands is his own affair. */
		FString WithoutPlayer(const FString& Save)
		{
			const int32 At = Save.Find(TEXT("\"player\":"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
			return At == INDEX_NONE ? Save : Save.Left(At);
		}

		/** The names of the sections in which two saves differ. */
		FString DifferentSections(const FString& A, const FString& B)
		{
			TSharedPtr<FJsonObject> Roots[2];
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(A), Roots[0]);
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(B), Roots[1]);
			FString Names;
			if (Roots[0].IsValid() && Roots[1].IsValid())
			{
				for (const TCHAR* Name : { TEXT("pieces"), TEXT("sim"), TEXT("clock"), TEXT("economy"), TEXT("night") })
				{
					FString Texts[2];
					for (int32 Index = 0; Index < 2; ++Index)
					{
						const TSharedPtr<FJsonObject>* Section = nullptr;
						if (Roots[Index]->TryGetObjectField(FString(Name), Section) && Section)
						{
							FJsonSerializer::Serialize(Section->ToSharedRef(), TJsonWriterFactory<>::Create(&Texts[Index]));
						}
					}
					if (Texts[0] != Texts[1])
					{
						int32 At = 0;
						while (At < Texts[0].Len() && At < Texts[1].Len() && Texts[0][At] == Texts[1][At])
						{
							++At;
						}
						Names += FString::Printf(TEXT(" %s (\"%s\" against \"%s\")"), Name, *Texts[0].Mid(FMath::Max(0, At - 40), 90).ReplaceCharWithEscapedChar(), *Texts[1].Mid(FMath::Max(0, At - 40), 90).ReplaceCharWithEscapedChar());
					}
				}
			}
			return Names;
		}
	}

	FString CheckScreen(const FAAHudPainter& Painter)
	{
		TArray<const FAAHudPainter::FMark*> Texts;
		for (const FAAHudPainter::FMark& Mark : Painter.GetMarks())
		{
			if (Mark.Text.IsEmpty())
			{
				continue;
			}
			if (Mark.Area.Min.X < -0.51 || Mark.Area.Min.Y < -0.51 || Mark.Area.Max.X > Painter.Width() + 0.51 || Mark.Area.Max.Y > Painter.Height() + 0.51)
			{
				return FString::Printf(TEXT("outside the screen: '%s' at %s"), *Mark.Text, *Mark.Area.ToString());
			}
			if (Mark.TextSize < 14.99)
			{
				return FString::Printf(TEXT("too small to read: '%s' at %.1f"), *Mark.Text, Mark.TextSize);
			}
			// What a number or a text that went wrong looks like.
			TArray<FString> Words;
			Mark.Text.ParseIntoArrayWS(Words, TEXT(","));
			bool bOdd = false;
			for (int32 Index = 0; Index < Words.Num(); ++Index)
			{
				const FString& Word = Words[Index];
				bOdd |= Word.Contains(TEXT("nan(")) || Word == TEXT("nan") || Word == TEXT("-nan") || Word == TEXT("inf") || Word == TEXT("-inf");
				// A name that is none, printed ("None stands." is a sentence, and right).
				bOdd |= Word.Equals(TEXT("None"), ESearchCase::CaseSensitive) && (Index > 0 || Words.Num() == 1);
			}
			if (bOdd || Mark.Text.Contains(TEXT("{")) || Mark.Text.Contains(TEXT("}")) || Mark.Text.Contains(TEXT("<MISSING")))
			{
				return FString::Printf(TEXT("this is on the screen: '%s'"), *Mark.Text);
			}
			for (const FAAHudPainter::FMark* Other : Texts)
			{
				// A line of text reaches a little above and below its letters: only the middles must keep apart.
				const FBox2D A(Mark.Area.Min + FVector2D(1.0, Mark.Area.GetSize().Y * 0.22), Mark.Area.Max - FVector2D(1.0, Mark.Area.GetSize().Y * 0.22));
				const FBox2D B(Other->Area.Min + FVector2D(1.0, Other->Area.GetSize().Y * 0.22), Other->Area.Max - FVector2D(1.0, Other->Area.GetSize().Y * 0.22));
				if (A.Intersect(B))
				{
					return FString::Printf(TEXT("on the screen (%.0f wide) '%s' lies over '%s'"), Painter.Width(), *Mark.Text, *Other->Text);
				}
			}
			Texts.Add(&Mark);
		}
		return FString();
	}

	FString CompareGames(const FGame& A, const FGame& B)
	{
		const FString Texts[2] = { A.Saves->SaveToString(), B.Saves->SaveToString() };
		if (WithoutPlayer(Texts[0]) == WithoutPlayer(Texts[1]))
		{
			return FString();
		}
		FString Out = TEXT("a loaded game differs from the one that was saved, in") + DifferentSections(Texts[0], Texts[1]);
		// Both are kept, for whoever looks into it.
		for (int32 Index = 0; Index < 2; ++Index)
		{
			FFileHelper::SaveStringToFile(Texts[Index], *FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("AATests"), Index == 0 ? TEXT("differs-game.json") : TEXT("differs-copy.json")));
		}
		// Where it began, if it is in the sim.
		int32 Cells = 0;
		double Most = 0.0;
		FString First;
		TArray<float> Mine;
		TArray<float> Theirs;
		const FAAGridBox Box = UAAHeatBridgeSubsystem::GetSimBox();
		for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
		{
			A.Heat->CopyLayerKelvin(Z, Mine);
			B.Heat->CopyLayerKelvin(Z, Theirs);
			for (int32 Index = 0; Index < Mine.Num() && Index < Theirs.Num(); ++Index)
			{
				if (Mine[Index] != Theirs[Index])
				{
					const int32 Wide = Box.Max.X - Box.Min.X;
					First = ++Cells == 1 ? Text(Box.Min + FIntVector(Index % Wide, Index / Wide, Z - Box.Min.Z)) : First;
					Most = FMath::Max(Most, static_cast<double>(FMath::Abs(Mine[Index] - Theirs[Index])));
				}
			}
		}
		Out += FString::Printf(TEXT("; %d cells differ, by %.3g K at the most, the first %s; steps %llu and %llu"), Cells, Most, *First, A.Heat->GetStepCount(), B.Heat->GetStepCount());
		for (const FAAPiece& Piece : A.Build->GetPieces())
		{
			FAAMachineView Views[2];
			if (AABuild::IsMachine(Piece.Type) && A.Heat->GetMachineView(Piece.Id, Views[0]))
			{
				if (!B.Heat->GetMachineView(Piece.Id, Views[1]) || Views[0].Progress != Views[1].Progress || Views[0].HearthCelsius != Views[1].HearthCelsius || Views[0].BodyCelsius != Views[1].BodyCelsius
					|| Views[0].Work != Views[1].Work || Views[0].BatchesDone != Views[1].BatchesDone || Views[0].StorePieceId != Views[1].StorePieceId)
				{
					Out += FString::Printf(TEXT("; %s: does %d and %d, progress %.17g and %.17g, hearth %.17g and %.17g C, body %.17g and %.17g C, store %d and %d"), *Text(Piece),
						static_cast<int32>(Views[0].Work), static_cast<int32>(Views[1].Work), Views[0].Progress, Views[1].Progress, Views[0].HearthCelsius, Views[1].HearthCelsius,
						Views[0].BodyCelsius, Views[1].BodyCelsius, Views[0].StorePieceId, Views[1].StorePieceId);
				}
			}
		}
		return Out;
	}

	// ---------------------------------------------------------------------------------------------
	// What a player can do
	// ---------------------------------------------------------------------------------------------

	namespace
	{
		enum class EDo : uint8
		{
			Place,
			Remove,
			Open,      // or shut
			Recipes,
			Switch,
			Tool,      // the build tool, by the ray of his eyes
			Window,    // opens one, presses keys in it
			Fast,      // holds F for some seconds
			Time,      // an hour or two goes by
			Give,      // goods out of nowhere: not a thing players can do, but it lets them build
			Save,
			Load,
			Count,
		};

		/** One thing a player does, with everything about it settled, so that another game can do the same. */
		struct FAct
		{
			EDo Do = EDo::Time;
			FAAPiece Piece;             // Place, Tool
			int32 Id = 0;               // the piece it is about; Window: 0 the build menu, -1 the board, -2 the list of keys
			bool bOn = false;           // open, switched on
			TArray<FName> Recipes;
			FAAGoods Goods;
			double Seconds = 0.0;       // of the sim; Fast: real ones
			int32 Seed = 0;             // for what is decided while it is done: frames, keys, clicks
			FVector Eye = FVector::ZeroVector;    // Tool, in grid metres; Window: where he stands
			FVector Aim = FVector::ZeroVector;    // Tool: what he looks at, and
			FVector Then = FVector::ZeroVector;   // to where he pulls a row

			// What became of it in the game. A copy does the same without aiming: what is under the crosshair goes by how
			// far the machines' parts have moved and how full the stores already look, and that is in no save.
			bool bAgain = false;
			bool bDone = false;
			FString Why;
			TArray<int32> Taken;
			TArray<FAAPiece> Built;
			int32 Used = 0;             // the piece that E was for

			bool IsAimed() const { return Do == EDo::Tool || (Do == EDo::Open && !Eye.IsZero()); }
			void Note(const TArray<FAAPiece>& Before, const TArray<FAAPiece>& After)
			{
				for (const FAAPiece& Old : Before)
				{
					const FAAPiece* Now = After.FindByPredicate([&Old](const FAAPiece& Each) { return Each.Id == Old.Id; });
					if (Now == nullptr)
					{
						Taken.Add(Old.Id);
					}
					else if (Now->bDoorOpen != Old.bDoorOpen)
					{
						Used = Old.Id;
					}
				}
				for (const FAAPiece& New : After)
				{
					if (!Before.ContainsByPredicate([&New](const FAAPiece& Each) { return Each.Id == New.Id; }))
					{
						Built.Add(New);
					}
				}
			}

			FString ToString() const
			{
				switch (Do)
				{
				case EDo::Place: return TEXT("place ") + AARandom::Text(Piece);
				case EDo::Remove: return FString::Printf(TEXT("remove %d"), Id);
				case EDo::Open: return Eye.IsZero() ? FString::Printf(TEXT("%s %d"), bOn ? TEXT("open") : TEXT("shut"), Id)
					: FString::Printf(TEXT("press E at %d, from (%.2f, %.2f, %.2f) at (%.2f, %.2f, %.2f)"), Id, Eye.X, Eye.Y, Eye.Z, Aim.X, Aim.Y, Aim.Z);
				case EDo::Recipes: return FString::Printf(TEXT("tell %d to make [%s]"), Id, *FString::JoinBy(Recipes, TEXT(", "), [](FName Name) { return Name.ToString(); }));
				case EDo::Switch: return FString::Printf(TEXT("switch %d %s"), Id, bOn ? TEXT("on") : TEXT("off"));
				case EDo::Tool: return FString::Printf(TEXT("%s, from (%.2f, %.2f, %.2f) at (%.2f, %.2f, %.2f), on to (%.2f, %.2f, %.2f)"),
					bOn ? TEXT("remover") : *FString::Printf(TEXT("build tool: %s turned %d"), NameOf(Piece.Type), static_cast<int32>(Piece.Rotation)), Eye.X, Eye.Y, Eye.Z, Aim.X, Aim.Y, Aim.Z, Then.X, Then.Y, Then.Z);
				case EDo::Window: return FString::Printf(TEXT("%s %d, from (%.1f, %.1f), keys %d"), bOn ? TEXT("look at") : TEXT("window of"), Id, Eye.X, Eye.Y, Seed);
				case EDo::Fast: return FString::Printf(TEXT("hold F for %.1f s, frames %d"), Seconds, Seed);
				case EDo::Time: return FString::Printf(TEXT("wait %.1f s of the sim"), Seconds);
				case EDo::Give: return FString::Printf(TEXT("give store %d %s"), Id, *Goods.ToText().ToString());
				case EDo::Save: return TEXT("save");
				default: return TEXT("load");
				}
			}
		};

		/** Collects errors, and warnings of the game's own code, from the log. */
		class FLogWatch : public FOutputDevice
		{
		public:
			FLogWatch() { GLog->AddOutputDevice(this); }
			virtual ~FLogWatch() override { GLog->RemoveOutputDevice(this); }
			virtual void Serialize(const TCHAR* Line, ELogVerbosity::Type Verbosity, const FName& Category) override
			{
				static const FName Ours(TEXT("LogAboveAmbient"));
				static const FName Sims(TEXT("LogAASim"));
				const int32 Level = Verbosity & ELogVerbosity::VerbosityMask;
				if (Level == ELogVerbosity::Error || Level == ELogVerbosity::Fatal || (Level == ELogVerbosity::Warning && (Category == Ours || Category == Sims)))
				{
					FScopeLock Lock(&Section);
					Lines.Add(Category.ToString() + TEXT(": ") + Line);
				}
			}
			virtual bool CanBeUsedOnAnyThread() const override { return true; }
			virtual bool CanBeUsedOnMultipleThreads() const override { return true; }
			FString Take()
			{
				GLog->FlushThreadedLogs();
				FScopeLock Lock(&Section);
				const FString Out = FString::Join(Lines, TEXT(" | "));
				Lines.Reset();
				return Out;
			}

		private:
			FCriticalSection Section;
			TArray<FString> Lines;
		};

		class FPlayer
		{
		public:
			explicit FPlayer(int32 InSeed) : Random(InSeed * 7919 + 17), Seed(InSeed) {}

			/** The first things he builds. The kind of player goes by the seed. */
			bool Begin(FGame& Game, FBooks& Books, FString& OutKind);
			/** What he thinks of next. */
			FAct Choose(const FGame& Game);
			/** Does it. False if the game refused; OutFault if it did it otherwise than it should. */
			bool Do(FGame& Game, FAct& Act, FString& OutFault, FString& OutWhy);
			/** Does in a copy what an aimed act did in the game. */
			bool DoAgain(FGame& Game, const FAct& Act, FString& OutFault, FString& OutWhy);

			/** What was removed: players like to put things back. */
			TArray<FAAPiece> Gone;

		private:
			bool Chance(double Share) { return Random.FRand() < Share; }
			int32 Roll(int32 Below) { return Random.RandHelper(Below); }
			EAAPieceType SomeType();
			FAAPiece SomePiece(const FGame& Game);
			/** Every fifth player builds towers, the others no more than a second storey. */
			int32 Storey() { return Seed % 5 == 0 ? F * (1 + Roll(7)) : F; }
			/** The id of a random piece that will do, or 0. */
			template <typename FuncType>
			int32 Pick(const FGame& Game, FuncType&& Will)
			{
				TArray<int32> Ids;
				for (const FAAPiece& Piece : Game.Build->GetPieces())
				{
					if (Will(Piece))
					{
						Ids.Add(Piece.Id);
					}
				}
				return Ids.Num() > 0 ? Ids[Roll(Ids.Num())] : 0;
			}

			FRandomStream Random;
			int32 Seed = 0;
		};

		/** The air on both sides of a wall or a roof that another kind takes the place of. Nobody in there may notice. */
		class FBothSides
		{
		public:
			/** Before the player does what he does. */
			FBothSides(FGame& InGame, const FAct& Act) : Game(InGame)
			{
				if (Act.Do != EDo::Place || Game.Build->FindReplaced(Act.Piece) == nullptr)
				{
					return;
				}
				const FAAFaceBox Faces = AABuild::GetFaces(Act.Piece);
				for (int32 Side = 0; Side < 2; ++Side)
				{
					FVector At = (FVector(Faces.Cells.Min) + FVector(Faces.Cells.Max)) * 0.5;
					At[Faces.Axis] = Faces.Cells.Min[Faces.Axis] + (Side == 0 ? -0.5 : 0.5);
					Places.Add(AABuild::GridToWorld(At));
				}
				// Where a hole was made a moment ago the air goes out by itself: two steps tell how fast it changes anyway.
				for (int32 Step = 0; Step < 2; ++Step)
				{
					Game.Heat->AdvanceSim(Game.Heat->GetStepSeconds(), true);
					for (int32 Side = 0; Side < 2; ++Side)
					{
						const double Last = Before[Side].Celsius;
						Game.Heat->GetRoomView(Places[Side], Before[Side]);
						Changes[Side] = FMath::Abs(Before[Side].Celsius - Last);
					}
				}
			}
			/** After the step that follows. Empty if all is well. */
			FString Check() const
			{
				for (int32 Side = 0; Side < Places.Num(); ++Side)
				{
					FAARoomView After;
					Game.Heat->GetRoomView(Places[Side], After);
					const FAARoomView& Was = Before[Side];
					if (After.Kind != Was.Kind || (Was.Kind == FAARoomView::EKind::Room && FMath::Abs(After.Celsius - Was.Celsius) > 1.0 + Changes[Side]))
					{
						return FString::Printf(TEXT("the air beside it was %.2f C (kind %d), and a step after another wall or roof took its place it is %.2f C (kind %d)"),
							Was.Celsius, static_cast<int32>(Was.Kind), After.Celsius, static_cast<int32>(After.Kind));
					}
				}
				return FString();
			}

		private:
			FGame& Game;
			TArray<FVector> Places;
			FAARoomView Before[2];
			double Changes[2] = {};
		};

		EAAPieceType FPlayer::SomeType()
		{
			static const TPair<EAAPieceType, int32> Weights[] = { { EAAPieceType::Foundation, 12 }, { EAAPieceType::Wall, 22 }, { EAAPieceType::DoorWall, 6 }, { EAAPieceType::WallVent, 6 },
				{ EAAPieceType::BrickWall, 5 }, { EAAPieceType::Roof, 16 }, { EAAPieceType::RoofVent, 6 }, { EAAPieceType::Stove, 5 }, { EAAPieceType::Kiln, 4 }, { EAAPieceType::Bloomery, 4 },
				{ EAAPieceType::Crusher, 4 }, { EAAPieceType::Press, 4 }, { EAAPieceType::Assembler, 4 }, { EAAPieceType::Store, 4 }, { EAAPieceType::Board, 1 } };
			int32 Sum = 0;
			for (const TPair<EAAPieceType, int32>& Each : Weights)
			{
				Sum += Each.Value;
			}
			int32 At = Roll(Sum);
			for (const TPair<EAAPieceType, int32>& Each : Weights)
			{
				if ((At -= Each.Value) < 0)
				{
					return Each.Key;
				}
			}
			return EAAPieceType::Wall;
		}

		FAAPiece FPlayer::SomePiece(const FGame& Game)
		{
			const EAAPieceType Type = SomeType();
			const uint8 Turn = static_cast<uint8>(Roll(4));
			const int32 SlabId = Pick(Game, [](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Foundation; });
			const FAAPiece* Slab = Game.Build->FindPiece(SlabId);
			const double Where = Random.FRand();
			if (Where < 0.04)
			{
				// Anywhere at all, also where nothing can be.
				return FAAPiece(Type, FIntVector(Random.RandRange(-70, 70), Random.RandRange(-70, 70), Random.RandRange(-3, 32)), Turn);
			}
			if (Slab == nullptr || Where < 0.16)
			{
				return FAAPiece(Type, FIntVector(Random.RandRange(-24, 24), Random.RandRange(-24, 24), AABuild::IsRoof(Type) ? F : 0), Turn);
			}
			const FIntVector At = Slab->Origin;
			if (Type == EAAPieceType::Foundation)
			{
				const int32 Side = Roll(4);
				return FAAPiece(Type, At + FIntVector(Side == 0 ? F : Side == 1 ? -F : 0, Side == 2 ? F : Side == 3 ? -F : 0, 0) + (Chance(0.1) ? FIntVector(Roll(3) - 1, Roll(3) - 1, 0) : FIntVector::ZeroValue));
			}
			if (AABuild::IsWall(Type))
			{
				// On an edge of the floor, facing outwards; now and then a storey higher, or beside the lines.
				const FIntVector Edge(Turn == 0 ? F : 0, Turn == 1 ? F : 0, Chance(0.12) ? Storey() : 0);
				return FAAPiece(Type, At + Edge + (Chance(0.05) ? FIntVector(Roll(3), Roll(3), Roll(2)) : FIntVector::ZeroValue), Turn);
			}
			if (AABuild::IsRoof(Type))
			{
				return FAAPiece(Type, At + FIntVector(0, 0, Chance(0.85) ? F : Chance(0.6) ? F + Storey() : 1 + Roll(3)));
			}
			return FAAPiece(Type, At + FIntVector(Roll(F), Roll(F), 0), Turn);
		}

		bool FPlayer::Begin(FGame& Game, FBooks& Books, FString& OutKind)
		{
			const bool bRich = (Seed / 4) % 2 == 0;
			bool bAll = true;
			if (bRich)
			{
				const FAAGoods Goods = { { TEXT("timber"), 9000.0 }, { TEXT("brick"), 400.0 }, { TEXT("clay"), 600.0 }, { TEXT("quicklime"), 80.0 }, { TEXT("iron_rod"), 120.0 }, { TEXT("iron_plate"), 40.0 },
					{ TEXT("frame"), 24.0 }, { TEXT("coil"), 12.0 }, { TEXT("hematite_ore"), 1500.0 }, { TEXT("charcoal"), 900.0 }, { TEXT("limestone"), 200.0 }, { TEXT("native_copper"), 100.0 } };
				bAll &= Game.Heat->PutGoods(Game.Build->GetStationStore(), Goods);
				Books.Given(Goods);
			}
			auto Put = [&](EAAPieceType Type, const FIntVector& At, uint8 Turn = 0) { return Game.Economy->Build(FAAPiece(Type, At, Turn)); };
			switch (Seed % 4)
			{
			case 1:
				OutKind = TEXT("hut");
				bAll &= BuildEveningHut(Game);
				if (bRich && Seed % 16 == 9)
				{
					// Eight more of them, wall to wall: 50 machines.
					OutKind = TEXT("town");
					const FAAGoods More = { { TEXT("timber"), 9000.0 }, { TEXT("brick"), 700.0 }, { TEXT("clay"), 600.0 }, { TEXT("iron_rod"), 200.0 }, { TEXT("iron_plate"), 60.0 }, { TEXT("frame"), 70.0 }, { TEXT("coil"), 30.0 } };
					bAll &= Game.Heat->PutGoods(Game.Build->GetStationStore(), More);
					Books.Given(More);
					for (int32 Hut = 1; Hut < 9; ++Hut)
					{
						// Three rows of three, the first one of all in the middle of the first row: all of it within reach of the store.
						bAll &= BuildEveningHut(Game, FIntVector(-F + (Hut + 1) % 3 * 13 - 13, F + Hut / 3 * 9, 0));
					}
				}
				break;
			case 2:
			{
				// Two small huts beside each other on one floor: a stove in one, a kiln in the other, a vent in each roof.
				OutKind = TEXT("small huts");
				const FIntVector At(4, 4, 0);
				for (int32 Hut = 0; Hut < 2; ++Hut)
				{
					const FIntVector O = At + FIntVector(Hut * F, 0, 0);
					Put(EAAPieceType::Foundation, O);
					Put(EAAPieceType::WallVent, O, 3);
					Put(EAAPieceType::Wall, O + FIntVector(0, F, 0), 1);
					Put(Hut == 0 ? EAAPieceType::DoorWall : EAAPieceType::Wall, O, 2);
					Put(EAAPieceType::RoofVent, O + FIntVector(0, 0, F));
				}
				Put(EAAPieceType::DoorWall, At + FIntVector(2 * F, 0, 0), 0);
				const int32 Stove = Put(EAAPieceType::Stove, At + FIntVector(1, 2, 0));
				bAll &= Stove != 0 && Game.Heat->SetMachineOn(Stove, true);
				const int32 Kiln = Put(EAAPieceType::Kiln, At + FIntVector(F, 1, 0));
				bAll &= Kiln != 0 && Game.Heat->SetRecipes(Kiln, { TEXT("bricks"), TEXT("charcoal") });
				break;
			}
			case 3:
			{
				OutKind = TEXT("outdoors");
				bAll &= Put(EAAPieceType::Bloomery, FIntVector(3, -4, 0)) != 0;
				bAll &= Put(EAAPieceType::Crusher, FIntVector(6, -4, 0)) != 0;
				bAll &= Put(EAAPieceType::Press, FIntVector(9, -4, 0)) != 0;
				bAll &= Put(EAAPieceType::Assembler, FIntVector(12, -4, 0)) != 0;
				const int32 Kiln = Put(EAAPieceType::Kiln, FIntVector(3, 1, 0));
				bAll &= Kiln != 0 && Game.Heat->SetRecipes(Kiln, { TEXT("charcoal") });
				break;
			}
			default:
				OutKind = TEXT("rubble");
				if (Seed % 16 == 12)
				{
					// A hut out where the station's store does not reach, with a store of its own. (No player can carry goods there yet.)
					OutKind = TEXT("far out");
					const FAAGoods There = { { TEXT("timber"), 3000.0 }, { TEXT("brick"), 100.0 }, { TEXT("clay"), 150.0 }, { TEXT("iron_rod"), 60.0 }, { TEXT("iron_plate"), 10.0 }, { TEXT("frame"), 12.0 }, { TEXT("coil"), 6.0 },
						{ TEXT("hematite_ore"), 400.0 }, { TEXT("charcoal"), 300.0 } };
					const int32 Outpost = Put(EAAPieceType::Store, FIntVector(26, 20, 0));
					bAll &= Outpost != 0 && Game.Heat->PutGoods(Outpost, There);
					Books.Given(There);
					bAll &= BuildEveningHut(Game, FIntVector(33, 24, 0));
				}
				break;
			}
			OutKind += bRich ? TEXT(", rich") : TEXT("");
			return bAll;
		}

		FAct FPlayer::Choose(const FGame& Game)
		{
			static const TPair<EDo, int32> Weights[] = { { EDo::Place, 30 }, { EDo::Remove, 12 }, { EDo::Open, 9 }, { EDo::Recipes, 9 }, { EDo::Switch, 7 }, { EDo::Tool, 7 }, { EDo::Window, 7 },
				{ EDo::Fast, 2 }, { EDo::Time, 10 }, { EDo::Give, 2 }, { EDo::Save, 3 }, { EDo::Load, 2 } };
			FAct Act;
			int32 At = Roll(100);
			for (const TPair<EDo, int32>& Each : Weights)
			{
				if ((At -= Each.Value) < 0)
				{
					Act.Do = Each.Key;
					break;
				}
			}
			Act.Seed = Roll(1000000);
			auto Machine = [](const FAAPiece& Piece) { return AABuild::IsMachine(Piece.Type); };
			switch (Act.Do)
			{
			case EDo::Place:
				if (Gone.Num() > 0 && Chance(0.4))
				{
					// Something that stood before goes back to its place.
					const int32 Index = Roll(Gone.Num());
					Act.Piece = Gone[Index];
					Act.Piece.Id = 0;
					Gone.RemoveAt(Index);
				}
				else if (const FAAPiece* Old = Chance(0.2) ? Game.Build->FindPiece(Pick(Game, [](const FAAPiece& Piece) { return AABuild::IsWall(Piece.Type) || AABuild::IsRoof(Piece.Type); })) : nullptr)
				{
					// In the place of a wall or a roof that stands. Now and then it is the same kind again.
					static const EAAPieceType Walls[] = { EAAPieceType::Wall, EAAPieceType::DoorWall, EAAPieceType::WallVent, EAAPieceType::BrickWall };
					static const EAAPieceType Roofs[] = { EAAPieceType::Roof, EAAPieceType::RoofVent };
					const bool bWall = AABuild::IsWall(Old->Type);
					Act.Piece = FAAPiece(bWall ? Walls[Roll(4)] : Roofs[Roll(2)], Old->Origin, static_cast<uint8>((Old->Rotation + (bWall && Chance(0.3) ? 2 : 0)) % 4));
				}
				else
				{
					Act.Piece = SomePiece(Game);
				}
				break;
			case EDo::Remove:
				Act.Id = Chance(0.92) ? Pick(Game, [](const FAAPiece&) { return true; }) : Roll(3000) - 10;
				break;
			case EDo::Open:
				Act.Id = Pick(Game, [this](const FAAPiece& Piece) { return AABuild::HasOpening(Piece.Type); });
				Act.bOn = Chance(0.5);
				if (const FAAPiece* Piece = Game.Build->FindPiece(Act.Id); Piece && Chance(0.5))
				{
					// By hand: he stands before it or behind it and presses E.
					const FAAFaceBox Faces = AABuild::GetOpeningFaces(*Piece);
					Act.Aim = (FVector(Faces.Cells.Min) + FVector(Faces.Cells.Max)) * 0.5;
					Act.Aim[Faces.Axis] = Faces.Cells.Min[Faces.Axis];
					Act.Eye = Act.Aim + FVector(Random.FRandRange(-0.6f, 0.6f), Random.FRandRange(-0.6f, 0.6f), 0.0);
					Act.Eye[Faces.Axis] += (Chance(0.5) ? 1.0 : -1.0) * Random.FRandRange(0.7f, 2.2f);
					Act.Eye.Z = Faces.Axis == 2 ? Act.Eye.Z : 1.6;
				}
				break;
			case EDo::Recipes:
			{
				Act.Id = Pick(Game, Machine);
				const FAAPiece* Piece = Game.Build->FindPiece(Act.Id);
				TArray<FAARecipeView> Known = Piece ? Game.Heat->GetRecipesFor(Piece->Type) : TArray<FAARecipeView>();
				const double How = Random.FRand();
				if (Piece && How < 0.35)
				{
					Act.Recipes = UAAHeatBridgeSubsystem::GetFirstRecipes(Piece->Type);
				}
				else if (How < 0.9)
				{
					for (int32 Count = Known.Num() > 0 ? 1 + Roll(Known.Num()) : 0; Count > 0; --Count)
					{
						const int32 Index = Roll(Known.Num());
						Act.Recipes.Add(Known[Index].Id);
						Known.RemoveAt(Index);
					}
				}
				else if (How < 0.96)
				{
					// What no window offers: twice the same, another machine's, one that is none.
					const FName Odd[] = { TEXT("iron_bloom"), TEXT("iron_bloom"), TEXT("frame"), TEXT("charcoal"), TEXT("bricks"), TEXT("gold"), NAME_None };
					for (int32 Count = 1 + Roll(3); Count > 0; --Count)
					{
						Act.Recipes.Add(Odd[Roll(UE_ARRAY_COUNT(Odd))]);
					}
				}
				break;
			}
			case EDo::Switch:
				Act.Id = Pick(Game, Machine);
				Act.bOn = Chance(0.65);
				break;
			case EDo::Tool:
			{
				Act.Piece = SomePiece(Game);
				Act.bOn = Chance(0.2);  // the remover
				FVector Middle = AABuild::GetFootprintMiddle(Act.Piece);
				if (const FAAPiece* Target = Act.bOn ? Game.Build->FindPiece(Pick(Game, [](const FAAPiece&) { return true; })) : nullptr)
				{
					const FAAGridBox Box = AABuild::GetCells(*Target);
					Middle = (FVector(Box.Min) + FVector(Box.Max)) * 0.5;
				}
				const double Angle = Random.FRand() * 2.0 * PI;
				Act.Eye = Middle + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * (1.0 + 7.0 * Random.FRand());
				Act.Eye.Z = 1.6;
				// The ground and the floors are what one aims at to build, now and then something above them.
				Act.Aim = Middle + FVector(Random.FRandRange(-1.5f, 1.5f), Random.FRandRange(-1.5f, 1.5f), 0.0);
				Act.Aim.Z = Act.bOn ? Middle.Z : Chance(0.75) ? 0.0 : Random.FRandRange(0.0f, 4.0f);
				Act.Then = Act.Aim + FVector(Random.FRandRange(-12.0f, 12.0f), Random.FRandRange(-12.0f, 12.0f), 0.0);
				break;
			}
			case EDo::Window:
			{
				const int32 Which = Roll(10);
				Act.Id = Which < 6 ? Pick(Game, Machine) : Which < 7 ? Pick(Game, [](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Store; }) : Which < 8 ? 0 : Which < 9 ? -1 : -2;
				const FAAPiece* Piece = Game.Build->FindPiece(Act.Id > 0 ? Act.Id : Pick(Game, [](const FAAPiece&) { return true; }));
				Act.Eye = (Piece ? AABuild::GetFootprintMiddle(*Piece) : FVector::ZeroVector) + FVector(Random.FRandRange(-2.5f, 2.5f), Random.FRandRange(-2.5f, 2.5f), 0.0);
				if (Chance(0.5))
				{
					// He looks at something and presses E: a machine, a store, the board, a door.
					Act.bOn = true;
					Act.Id = Pick(Game, [this](const FAAPiece& Each) { return !AABuild::IsRoof(Each.Type) && Each.Type != EAAPieceType::Foundation; });
					if (const FAAPiece* Target = Game.Build->FindPiece(Act.Id))
					{
						const FAAGridBox Box = AABuild::GetCells(*Target);
						Act.Aim = (FVector(Box.Min) + FVector(Box.Max)) * 0.5;
						const double Angle = Random.FRand() * 2.0 * PI;
						Act.Eye = Act.Aim + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * Random.FRandRange(1.0f, 4.0f);
					}
				}
				break;
			}
			case EDo::Fast:
				Act.Seconds = Random.FRandRange(3.0f, 14.0f);
				break;
			case EDo::Time:
				Act.Seconds = Chance(0.3) ? Random.FRandRange(0.1f, 20.0f) : Random.FRandRange(20.0f, 200.0f);
				break;
			case EDo::Give:
			{
				Act.Id = Pick(Game, [](const FAAPiece& Piece) { return Piece.Type == EAAPieceType::Store; });
				const TArray<FName>& Items = AAGoods::AllItems();
				for (int32 Count = 1 + Roll(4); Count > 0; --Count)
				{
					const FName Item = Items[Roll(Items.Num())];
					Act.Goods.Add(Item, AAGoods::IsPieces(Item) ? 1.0 + Roll(20) : Random.FRandRange(0.5f, 400.0f));
				}
				Act.Goods.Add(TEXT("timber"), 300.0);
				break;
			}
			default:
				break;
			}
			return Act;
		}

		bool FPlayer::DoAgain(FGame& Game, const FAct& Act, FString& OutFault, FString& OutWhy)
		{
			bool bAll = true;
			for (const FAAPiece& Piece : Act.Built)
			{
				bAll &= Game.Economy->Build(FAAPiece(Piece.Type, Piece.Origin, Piece.Rotation)) == Piece.Id;
			}
			for (const int32 Id : Act.Taken)
			{
				// What another wall has taken the place of is gone already.
				bAll &= Game.Build->FindPiece(Id) == nullptr || Game.Economy->Remove(Id);
			}
			if (Act.Used != 0)
			{
				const FAAPiece* Door = Game.Build->FindPiece(Act.Used);
				bAll &= Door && Game.Build->SetDoorOpen(Act.Used, !Door->bDoorOpen);
			}
			OutFault = bAll ? OutFault : TEXT("what was done in the game can't be done in its copy");
			OutWhy = Act.Why;
			return Act.bDone;
		}

		bool FPlayer::Do(FGame& Game, FAct& Act, FString& OutFault, FString& OutWhy)
		{
			if (Act.bAgain && Act.IsAimed())
			{
				return DoAgain(Game, Act, OutFault, OutWhy);
			}
			FRandomStream Own(Act.Seed);
			auto Ray = [](const FVector& From, const FVector& To) { return (AABuild::GridToWorld(To) - AABuild::GridToWorld(From)).GetSafeNormal(); };
			// The whole screen as it is drawn every frame, and whether it can be read.
			auto Draw = [&Game, &OutFault](const FIntPoint& Screen)
			{
				FAAHudPainter Painter(Screen.X, Screen.Y);
				if (AAAHUD* Hud = Cast<AAAHUD>(Game.Player->GetHUD()))
				{
					Hud->DrawAll(Painter);
				}
				const FString Wrong = Painter.GetMarks().Num() > 0 ? CheckScreen(Painter) : TEXT("the screen is empty");
				OutFault = OutFault.IsEmpty() ? Wrong : OutFault;
			};
			static const FIntPoint Screens[] = { { 1280, 720 }, { 1920, 1080 }, { 2560, 1600 }, { 3440, 1440 }, { 1280, 800 } };
			switch (Act.Do)
			{
			case EDo::Place:
			{
				// What the tool shows first must hold when the button goes down.
				const bool bPromised = Game.Build->CanPlace(Act.Piece) && Game.Economy->CanAfford(Act.Piece);
				FText Why;
				const int32 Id = Game.Economy->Build(Act.Piece, &Why);
				OutWhy = Why.ToString();
				if ((Id != 0) != bPromised || (Id == 0 && Why.IsEmpty()))
				{
					OutFault = FString::Printf(TEXT("it was shown as %s, but the answer was %d \"%s\""), bPromised ? TEXT("possible") : TEXT("not possible"), Id, *OutWhy);
				}
				if (Id == 0)
				{
					return false;
				}
				FAAMachineView View;
				const FAAPiece* Piece = Game.Build->FindPiece(Id);
				if (Piece == nullptr || Piece->Type != Act.Piece.Type || Piece->Origin != Act.Piece.Origin || Piece->bDoorOpen != Act.Piece.bDoorOpen)
				{
					OutFault = TEXT("another piece stands there");
				}
				else if (AABuild::IsMachine(Piece->Type)
					&& (!Game.Heat->GetMachineView(Id, View) || View.bOn != (Piece->Type != EAAPieceType::Stove) || View.Recipes != UAAHeatBridgeSubsystem::GetFirstRecipes(Piece->Type)))
				{
					OutFault = TEXT("a new machine is not on, or not set to what it makes by itself");
				}
				return true;
			}
			case EDo::Remove:
			{
				const FAARefund Plan = Game.Economy->PlanRefund(Act.Id);
				const FAAPiece* Piece = Game.Build->FindPiece(Act.Id);
				const FAAPiece Was = Piece ? *Piece : FAAPiece();
				FText Why;
				const bool bDone = Game.Economy->Remove(Act.Id, &Why);
				OutWhy = Why.ToString();
				if (bDone != Plan.bPossible || (Game.Build->FindPiece(Act.Id) != nullptr) != (Was.Id != 0 && !bDone) || (!bDone && Why.IsEmpty()))
				{
					OutFault = FString::Printf(TEXT("it was shown as %s, and then %s"), Plan.bPossible ? TEXT("possible") : TEXT("not possible"), bDone ? TEXT("done") : TEXT("not done"));
				}
				return bDone;
			}
			case EDo::Open:
			{
				if (!Act.Eye.IsZero())
				{
					auto CountOpen = [&Game]()
					{
						int32 Open = 0;
						for (const FAAPiece& Piece : Game.Build->GetPieces())
						{
							Open += Piece.bDoorOpen ? 1 : 0;
						}
						return Open;
					};
					const int32 Before = CountOpen();
					const bool bDone = Game.Player->GetBuildTool()->Interact(AABuild::GridToWorld(Act.Eye), Ray(Act.Eye, Act.Aim));
					if (FMath::Abs(CountOpen() - Before) != (bDone ? 1 : 0))
					{
						OutFault = TEXT("E did not open or shut one door or vent");
					}
					return bDone;
				}
				const bool bDone = Game.Build->SetDoorOpen(Act.Id, Act.bOn);
				const FAAPiece* Piece = Game.Build->FindPiece(Act.Id);
				if (bDone != (Piece && AABuild::HasOpening(Piece->Type)) || (bDone && Piece->bDoorOpen != Act.bOn))
				{
					OutFault = TEXT("the door or vent did not do as it was told");
				}
				return bDone;
			}
			case EDo::Recipes:
			case EDo::Switch:
			{
				FAAMachineView Before;
				FAAMachineView After;
				const bool bMachine = Game.Heat->GetMachineView(Act.Id, Before);
				const bool bDone = Act.Do == EDo::Recipes ? Game.Heat->SetRecipes(Act.Id, Act.Recipes) : Game.Heat->SetMachineOn(Act.Id, Act.bOn);
				Game.Heat->GetMachineView(Act.Id, After);
				const TArray<FName>& Wanted = Act.Do == EDo::Recipes && bDone ? Act.Recipes : Before.Recipes;
				const bool bOn = Act.Do == EDo::Switch && bDone ? Act.bOn : Before.bOn;
				if ((bDone && !bMachine) || (Act.Do == EDo::Switch && bDone != bMachine) || After.Recipes != Wanted || After.bOn != bOn)
				{
					OutFault = FString::Printf(TEXT("%s, and now it is %s with [%s]"), bDone ? TEXT("accepted") : TEXT("refused"), After.bOn ? TEXT("on") : TEXT("off"),
						*FString::JoinBy(After.Recipes, TEXT(", "), [](FName Name) { return Name.ToString(); }));
				}
				return bDone;
			}
			case EDo::Tool:
			{
				UAABuildToolComponent* Tool = Game.Player->GetBuildTool();
				const FVector Eye = AABuild::GridToWorld(Act.Eye);
				if (Act.bOn)
				{
					Tool->SelectRemove();
				}
				else
				{
					Tool->SelectPiece(Act.Piece.Type);
					while (!Tool->IsAway() && Tool->GetRotation() != Act.Piece.Rotation)
					{
						Tool->Rotate();
					}
				}
				Tool->UpdateAim(Eye, Ray(Act.Eye, Act.Aim));
				const bool bShown = Act.bOn ? Tool->GetRemoveTargetId() != 0 && Tool->GetRefund().bPossible : Tool->IsCandidateValid();
				OutWhy = Tool->GetBlockedReason();
				Draw(Screens[Own.RandHelper(UE_ARRAY_COUNT(Screens))]);
				const bool bDone = Tool->PrimaryAction();
				if (bDone != bShown)
				{
					OutFault = FString::Printf(TEXT("the tool showed %s, and then %s"), bShown ? TEXT("green") : TEXT("red"), bDone ? TEXT("did it") : TEXT("did nothing"));
				}
				if (Tool->IsLayingRow())
				{
					Tool->ContinueRow(Eye, Ray(Act.Eye, Act.Then));
					const int32 Shown = Tool->GetRow().Num();
					const int32 Built = Tool->FinishRow();
					if (Built != Shown)
					{
						OutFault = FString::Printf(TEXT("a row of %d more was shown and %d were built"), Shown, Built);
					}
				}
				Tool->PutAway();
				return bDone;
			}
			case EDo::Window:
			{
				// He walks there, looks, presses some keys, clicks somewhere, and the screen is drawn all the while.
				APawn* Body = Game.Player->GetPawn();
				Body->SetActorLocation(AABuild::GridToWorld(FVector(Act.Eye.X, Act.Eye.Y, 0.98)), false, nullptr, ETeleportType::TeleportPhysics);
				FAAWindows& Windows = Game.Player->GetWindows();
				const FAAPiece* Piece = Game.Build->FindPiece(Act.Id);
				if (Act.bOn)
				{
					Game.Player->SetControlRotation(Ray(FVector(Act.Eye.X, Act.Eye.Y, 1.6), Act.Aim).Rotation());
					const AATests::FSimBudget Budget(1000.0f);
					Game.World.Tick(2);
					// Where he comes to rest goes by how he moved before, which no save knows. The game and its copy are to see the same.
					Body->SetActorLocation(AABuild::GridToWorld(FVector(Act.Eye.X, Act.Eye.Y, 0.9215)), false, nullptr, ETeleportType::TeleportPhysics);
					Draw(Screens[Own.RandHelper(UE_ARRAY_COUNT(Screens))]);
					if (!Act.bAgain)
					{
						const FAAPiece* Seen = Game.Player->PickForUse();
						Act.Used = Seen ? Seen->Id : 0;
						Game.Player->Interact();
					}
					else if (const FAAPiece* Seen = Game.Build->FindPiece(Act.Used))
					{
						if (AABuild::HasOpening(Seen->Type))
						{
							Game.Build->SetDoorOpen(Seen->Id, !Seen->bDoorOpen);
						}
						else
						{
							Windows.Open(Seen->Type == EAAPieceType::Board ? AAGameWindows::MakeBoardWindow(*Game.Player) : AAGameWindows::MakeMachineWindow(*Game.Player, Seen->Id));
						}
					}
				}
				else if (Act.Id > 0 && Piece)
				{
					Windows.Open(AAGameWindows::MakeMachineWindow(*Game.Player, Act.Id));
				}
				else if (Act.Id == -1)
				{
					Windows.Open(AAGameWindows::MakeBoardWindow(*Game.Player));
				}
				else if (Act.Id == -2)
				{
					Game.Player->ToggleKeyList();
				}
				else
				{
					Game.Player->ToggleBuildMenu();
				}
				static const FKey Keys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::X, EKeys::B, EKeys::K, EKeys::P, EKeys::R };
				for (int32 Turn = 1 + Own.RandHelper(4); Turn > 0; --Turn)
				{
					Draw(Screens[Own.RandHelper(UE_ARRAY_COUNT(Screens))]);
					if (Own.FRand() < 0.6f)
					{
						Windows.Key(Keys[Own.RandHelper(UE_ARRAY_COUNT(Keys))]);
					}
					else
					{
						Windows.SetCursor(FVector2D(Own.FRandRange(450.0f, 1470.0f), Own.FRandRange(150.0f, 930.0f)));
						Windows.Click();
					}
				}
				Draw(Screens[Own.RandHelper(UE_ARRAY_COUNT(Screens))]);
				Windows.Close();
				Game.Player->GetBuildTool()->PutAway();
				return true;
			}
			case EDo::Fast:
			{
				const AATests::FSimBudget Budget(1000.0f);  // no step is lost to a busy PC
				Game.Player->GetFastTime()->SetHeld(true);
				double Left = Act.Seconds;
				for (int32 Frame = 0; Frame < 2000 && Left > 0.0; ++Frame)
				{
					const float Dt = Own.FRandRange(0.008f, 0.06f);
					Game.World.Tick(1, Dt);
					Left -= Dt;
				}
				Game.Player->GetFastTime()->SetHeld(false);
				if (Game.Clock->GetGameSpeed() != 1.0)
				{
					OutFault = FString::Printf(TEXT("the clock runs %g times as fast after F was let go"), Game.Clock->GetGameSpeed());
				}
				return true;
			}
			case EDo::Time:
			{
				const uint64 Before = Game.Heat->GetStepCount();
				const int32 Wanted = FMath::CeilToInt32(Act.Seconds / Game.Heat->GetStepSeconds() - 1.0e-9);
				Game.Heat->AdvanceSim(Act.Seconds, /*bAdvanceClock*/ true);
				if (Game.Heat->GetStepCount() - Before != static_cast<uint64>(Wanted))
				{
					OutFault = TEXT("the sim did not take its steps");
				}
				return true;
			}
			case EDo::Give:
				return Game.Heat->PutGoods(Act.Id, Act.Goods);
			default:
				return true;
			}
		}
	}

	// ---------------------------------------------------------------------------------------------
	// One player's run
	// ---------------------------------------------------------------------------------------------

	FString FRun::ToString() const
	{
		return FString::Printf(TEXT("player %d (%s): %d of %d things done, %d refused, %d pieces at the end, %d of %d nights passed, order %d stands, %d comparisons with a loaded copy; %llu steps of %.3f ms (%.3f in the slowest stretch), slowest building %.1f ms%s; goods off by %.1e kg at the most; %+.0f MB; %.1f s"),
			Seed, *Kind, Done, Asked, Refused, Pieces, NightsPassed, NightsJudged, Order, Compared, Steps, StepMs, WorstStepMs, WorstActMs, WorstAct.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *WorstAct), WorstKg, Megabytes, Seconds);
	}

	FRun Play(int32 Seed, int32 Acts, double MostSeconds, bool bCareful)
	{
		FRun Run;
		Run.Seed = Seed;
		Run.Asked = Acts;
		const double Began = FPlatformTime::Seconds();
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		const double MemoryBefore = static_cast<double>(FPlatformMemory::GetStats().UsedPhysical);
		FLogWatch Log;
		FGame Game(true);
		TUniquePtr<FGame> Copy;
		FVisorWatch Visor;
		int32 CopyUntil = 0;
		if (!Game.IsReady())
		{
			Run.Fault = TEXT("no game to play in: ") + Log.Take();
			return Run;
		}
		FPlayer Player(Seed);
		const bool bStation = PlaceStation(Game);
		FBooks Books(Game);
		if (!bStation || !Player.Begin(Game, Books, Run.Kind))
		{
			Run.Fault = FString::Printf(TEXT("player %d could not build his first things"), Seed);
		}
		Books.Settle();
		FString SavedText;
		FBooks::FPage SavedPage;
		const FString File = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("AATests"), FString::Printf(TEXT("random-%d.json"), Seed));
		double StepSeconds = 0.0;

		for (int32 Number = 1; Number <= Acts && Run.Fault.IsEmpty(); ++Number)
		{
			if (FPlatformTime::Seconds() - Began > MostSeconds)
			{
				Run.Fault = FString::Printf(TEXT("out of time after %.0f s"), MostSeconds);
				break;
			}
			FAct Act = Player.Choose(Game);
			const double Hours = Game.Now();
			FString Why;
			FString Fault;
			bool bDone = false;
			const FAAPiece* About = Act.Do == EDo::Remove ? Game.Build->FindPiece(Act.Id) : nullptr;
			const FAAPiece Was = About ? *About : FAAPiece();

			Game.Heat->ResetStats();
			const double ActBegan = FPlatformTime::Seconds();
			if (Act.Do == EDo::Save)
			{
				if (Copy)
				{
					Fault = CompareGames(Game, *Copy);
					++Run.Compared;
				}
				bDone = Game.Saves->SaveToFile(File, Why);
				SavedText = Game.Saves->SaveToString();
				SavedPage = Books.GetPage();
				Fault = bDone ? Fault : TEXT("not saved: ") + Why;
				// Into a new game, or over the one of the last time.
				if (!Copy || (Act.Seed & 1) != 0)
				{
					Copy = MakeUnique<FGame>(true);
				}
				FString Error;
				if (Fault.IsEmpty() && !Copy->Saves->LoadFromFile(File, Error))
				{
					Fault = TEXT("the save does not load: ") + Error;
				}
				if (Fault.IsEmpty())
				{
					Fault = CompareGames(Game, *Copy);
					++Run.Compared;
				}
				CopyUntil = Number + 20;
			}
			else if (Act.Do == EDo::Load)
			{
				bDone = !SavedText.IsEmpty();
				if (bDone)
				{
					// In the middle of something: a piece in the hand, or a window open that may speak of a piece that is gone.
					for (FGame* Each : { &Game, Copy.Get() })
					{
						if (Each && (Act.Seed & 3) == 1)
						{
							Each->Player->GetBuildTool()->SelectPiece(EAAPieceType::Wall);
						}
						else if (Each && (Act.Seed & 3) == 2 && Each->Build->GetPieces().Num() > 0)
						{
							Each->Player->GetWindows().Open(AAGameWindows::MakeMachineWindow(*Each->Player, Each->Build->GetPieces().Last().Id));
						}
					}
					FString Error;
					if (!Game.Saves->LoadFromString(SavedText, Error) || (Copy && !Copy->Saves->LoadFromString(SavedText, Error)))
					{
						Fault = TEXT("the save does not load: ") + Error;
					}
					if (Game.Player->GetWindows().IsOpen() || !Game.Player->GetBuildTool()->IsAway())
					{
						Fault = TEXT("a window or a tool is still there after a load");
					}
					Books.PutBack(SavedPage);
					Player.Gone.Reset();
				}
			}
			else
			{
				const FBothSides Air(Game, Act);
				const TArray<FAAPiece> PiecesBefore = Act.IsAimed() ? Game.Build->GetPieces() : TArray<FAAPiece>();
				bDone = Player.Do(Game, Act, Fault, Why);
				if (Act.IsAimed())
				{
					Act.Note(PiecesBefore, Game.Build->GetPieces());
				}
				Act.bAgain = true;
				Act.bDone = bDone;
				Act.Why = Why;
				if (Act.Do == EDo::Give && bDone)
				{
					Books.Given(Act.Goods);
				}
				Books.Settle();
				if (Act.Do == EDo::Place || Act.Do == EDo::Remove)
				{
					// With the step after it, in which the sim works out the rooms anew.
					Game.Heat->AdvanceSim(Game.Heat->GetStepSeconds(), true);
					if (const double Ms = (FPlatformTime::Seconds() - ActBegan) * 1000.0; Ms > Run.WorstActMs)
					{
						Run.WorstActMs = Ms;
						Run.WorstAct = FString::Printf(TEXT("%d: %s"), Number, *Act.ToString());
					}
					Fault = Fault.IsEmpty() ? Air.Check() : Fault;
				}
				if (Copy)
				{
					FString CopyFault;
					FString CopyWhy;
					// It is asked the same things as the first: see below at CheckPieces.
					const FBothSides CopyAir(*Copy, Act);
					const bool bCopyDone = Player.Do(*Copy, Act, CopyFault, CopyWhy);
					if (Act.Do == EDo::Place || Act.Do == EDo::Remove)
					{
						Copy->Heat->AdvanceSim(Copy->Heat->GetStepSeconds(), true);
						CopyFault = CopyFault.IsEmpty() ? CopyAir.Check() : CopyFault;
					}
					if (Fault.IsEmpty() && (bCopyDone != bDone || CopyWhy != Why))
					{
						Fault = FString::Printf(TEXT("the game %s (%s), its loaded copy %s (%s)"), bDone ? TEXT("did it") : TEXT("refused"), *Why, bCopyDone ? TEXT("did it") : TEXT("refused"), *CopyWhy);
					}
				}
			}
			if (bDone && Act.Do == EDo::Remove)
			{
				Player.Gone.Add(Was);
			}
			const FAAHeatBridgeStats Stats = Game.Heat->GetStats();
			Run.Steps += Stats.Steps;
			StepSeconds += Stats.MeanStepMs * static_cast<double>(Stats.Steps) / 1000.0;
			if (Stats.Steps >= 200)
			{
				Run.WorstStepMs = FMath::Max(Run.WorstStepMs, Stats.MeanStepMs);
				// Fast time asks for 80 steps a second. At 30 frames a second that is three steps for the frame's budget.
				if (Stats.MeanStepMs * 3.0 > UAAGameSettings::Get().SimBudgetMsPerFrame)
				{
					Fault = Fault.IsEmpty() ? FString::Printf(TEXT("the sim needs %.2f ms for a step"), Stats.MeanStepMs) : Fault;
				}
			}

			++Run.Done;
			Run.Refused += bDone ? 0 : 1;
			if (Run.Last.Num() >= 20)
			{
				Run.Last.RemoveAt(0);
			}
			Run.Last.Add(FString::Printf(TEXT("%d, %.3f h: %s%s%s"), Number, Hours, *Act.ToString(), bDone ? TEXT("") : TEXT(": refused"), Why.IsEmpty() ? TEXT("") : *(TEXT(" (") + Why + TEXT(")"))));

			if (Number % 100 == 0)
			{
				CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);  // the worlds of old copies
			}
			// Is all as it should be? The books hear of a step before the survey does: what it took in the last one is still to be booked.
			Books.Settle();
			auto Look = [&Fault](const FString& Wrong) { Fault = Fault.IsEmpty() ? Wrong : Fault; };
			Look(Log.Take());
			Look(Books.Check());
			if (Fault.IsEmpty())
			{
				Look(CheckPieces(Game));
				if (Copy)
				{
					// The copy is looked at as well, and not only to see that it is right: whoever asks for a temperature
					// has the rooms worked out there and then, and the last bit of the heat's book goes by when that is.
					Look(CheckPieces(*Copy));
				}
			}
			if (Fault.IsEmpty() && (Number % 10 == 0 || Number == Acts))
			{
				Look(CheckTemperatures(Game));
				Look(CheckCells(Game));
				Look(Visor.Check(Game));
			}
			if (Fault.IsEmpty() && Copy && (Number >= CopyUntil || Number == Acts || bCareful))
			{
				Look(CompareGames(Game, *Copy));
				++Run.Compared;
				if (Number >= CopyUntil)
				{
					Copy.Reset();
				}
			}
			if (!Fault.IsEmpty())
			{
				Run.Fault = FString::Printf(TEXT("player %d, thing %d: %s"), Seed, Number, *Fault);
			}
		}

		Run.Pieces = Game.Build->GetPieces().Num();
		Run.NightsPassed = Game.Night->GetNightBook().CountPassed();
		Run.NightsJudged = Game.Night->GetNightBook().CountJudged();
		Run.Order = OrderOf(*Game.Night);
		Run.StepMs = Run.Steps > 0 ? StepSeconds * 1000.0 / static_cast<double>(Run.Steps) : 0.0;
		Run.WorstKg = Books.GetWorstKg();
		Copy.Reset();
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		Run.Megabytes = (static_cast<double>(FPlatformMemory::GetStats().UsedPhysical) - MemoryBefore) / 1048576.0;
		Run.Seconds = FPlatformTime::Seconds() - Began;
		IFileManager::Get().Delete(*File, /*bRequireExists*/ false, /*bEvenReadOnly*/ false, /*bQuiet*/ true);
		return Run;
	}
}

#endif
