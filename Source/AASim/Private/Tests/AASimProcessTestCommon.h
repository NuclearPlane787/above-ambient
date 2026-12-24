#pragma once

#include "AASimProcess.h"
#include "AASimTestCommon.h"
#include "AASimWorld.h"

#include <initializer_list>
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

// What the tests of process machines, their fires and stores have in common.

namespace AASimTests
{
	constexpr double NotANumber = std::numeric_limits<double>::quiet_NaN();
	constexpr double InfiniteNumber = std::numeric_limits<double>::infinity();

	inline FAACellBox PBox(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		return FAACellBox(FIntVector(X0, Y0, Z0), FIntVector(X1, Y1, Z1));
	}

	inline double ComponentMass(const FAAItemTable& Items, const FAALot& Lot, int32 Component)
	{
		return Items.MassOf(Lot) * Lot.Composition.GetFraction(Component);
	}

	/** Whether a number of pieces is whole, as closely as a machine takes it. */
	inline bool IsWhole(double Quantity)
	{
		return FMath::Abs(Quantity - FMath::RoundToDouble(Quantity)) <= FAAProcessSystem::QuantityTolerance;
	}

	/** Steps a world for a while. False if a step was refused. */
	inline bool RunFor(FAASimWorld& World, double Seconds, float Dt = 0.1f)
	{
		const int32 Steps = FMath::RoundToInt32(Seconds / Dt);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			if (!World.Step(Dt))
			{
				return false;
			}
		}
		return true;
	}

	/** The data tables, and the data file's materials behind a filler that conducts nothing (material 0). */
	struct FProcessData
	{
		FAAComponentTable Components;
		FAAItemTable Items;
		FAABuildingTable Buildings;
		FAARecipeTable Recipes;
		FAAMaterialTable Materials;
		double TimeScale = 1.0;
		int32 BodyMaterial = -1;

		bool Load(FAutomationTestBase& Test)
		{
			FString Error;
			FAAMaterialTable Data;
			if (!Components.LoadDefault(Error) || !Items.LoadDefault(Components, Error) || !Buildings.LoadDefault(Error) ||
				!Recipes.LoadDefault(Components, Items, Buildings, Error) || !Data.LoadDefault(Error))
			{
				Test.AddError(FString::Printf(TEXT("data did not load: %s"), *Error));
				return false;
			}
			TimeScale = Data.TimeScale;
			FAAMaterial Insulator;
			Insulator.Name = TEXT("perfect_insulator");
			Insulator.Density = 100.0f;
			Insulator.SpecificHeat = 10.0f;
			Insulator.Conductivity = 0.0f;
			Insulator.bIsSolid = true;
			Materials.Add(Insulator);
			for (int32 Index = 0; Index < Data.Num(); ++Index)
			{
				Materials.Add(Data[Index]);
			}
			BodyMaterial = Body(Materials);
			return BodyMaterial > 0;
		}

		/** A heat world in which nothing leaves and nothing rises; a machine keeps the temperature it is given. */
		void InitHeat(FAAHeatWorld& Heat) const
		{
			FAAHeatParams Params = TestParams(1.0f);
			Params.AmbientLossCoefficient = 0.0f;
			Params.BuoyancyDiffusivity = 0.0f;
			Heat.Init(Materials, Params);
		}

		/** A temperature at which a recipe runs: the middle of its window, or 20 C if it has none. */
		static float WorkingTemperature(const FAARecipe& Recipe)
		{
			return Recipe.TMin > 0.0 ? static_cast<float>(0.5 * (Recipe.TMin + Recipe.TMax)) : 293.15f;
		}

		/**
		 * Adds a process machine that makes one thing and works at a given temperature: that of its hearth
		 * if it has one (its body is then at 20 C), else that of its body.
		 * The body is large (heat capacity 10.7 kJ/K per cell), so recipe heat moves it only a little.
		 */
		int32 AddMachine(FAAProcessSystem& Processes, FAAHeatWorld& Heat, const TCHAR* RecipeName, const FAACellBox& Box, float Kelvin) const
		{
			const int32 Recipe = Recipes.Find(RecipeName);
			const int32 Index = Recipe >= 0 ? Processes.AddMachine(Heat, Recipes[Recipe].Building, Box, BodyMaterial) : -1;
			if (Index >= 0 && Processes.SetRecipes(Index, MakeArrayView(&Recipe, 1)))
			{
				Heat.SetTemperature(Box, Processes.SetHearthKelvin(Index, Kelvin) ? 293.15f : Kelvin);
			}
			return Index;
		}
	};

	/**
	 * Machines of the data file in a room that never changes: its air passes heat on as the air of a
	 * room does (40 W/(m K)) and could take any amount of it, and nothing goes through the floor. A machine has
	 * the body its type says: heat_mass_kg of steel at 490 J/(kg K) that conducts 5 W/(m K) (spec 004, A2).
	 */
	struct FSteadyRoom
	{
		const FProcessData& Data;
		FAAMaterialTable Materials;  // 0 air, 1 floor, then one body per building type

		explicit FSteadyRoom(const FProcessData& InData) : Data(InData)
		{
			const auto Add = [this](const TCHAR* Name, double Density, double SpecificHeat, double Conductivity, bool bSolid)
			{
				FAAMaterial Material;
				Material.Name = Name;
				Material.Density = static_cast<float>(Density);
				Material.SpecificHeat = static_cast<float>(SpecificHeat);
				Material.Conductivity = static_cast<float>(Conductivity);
				Material.bIsSolid = bSolid;
				Materials.Add(Material);
			};
			Add(TEXT("room_air"), 1000.0, 1.0e6, 40.0, false);
			Add(TEXT("floor"), 1000.0, 1000.0, 0.0, true);
			for (int32 Building = 0; Building < Data.Buildings.Num(); ++Building)
			{
				const FAABuildingType& Type = Data.Buildings[Building];
				const FIntVector Size = SizeOf(Type.Name);
				Add(*FString::Printf(TEXT("body_%s"), *Type.Name), Type.HeatMassKg / (Size.X * Size.Y * Size.Z), 490.0 / Data.TimeScale, 5.0, true);
			}
		}

		/** Cells, as the machines of the game are: width, depth, height. */
		static FIntVector SizeOf(const FString& Building)
		{
			return Building == TEXT("kiln") ? FIntVector(3, 3, 3) : Building == TEXT("crusher") ? FIntVector(2, 3, 2) : Building == TEXT("stove") ? FIntVector(1, 1, 1) :
				Building == TEXT("assembler") ? FIntVector(3, 3, 2) : FIntVector(2, 2, 3);  // bloomery and press
		}

		bool Init(FAASimWorld& World, double Kelvin) const
		{
			FAAHeatParams Params = TestParams(1.0f);
			Params.AmbientTemperature = static_cast<float>(Kelvin);
			Params.AmbientLossCoefficient = 0.0f;
			Params.BuoyancyDiffusivity = 0.0f;
			if (!World.Heat.Init(Materials, Params) || !World.Processes.Init(Data.Components, Data.Items, Data.Buildings, Data.Recipes))
			{
				return false;
			}
			World.Heat.SetMaterial(PBox(0, 0, 0, 16, 16, 1), 1);
			return true;
		}

		/** Adds a machine on the floor, its lowest corner at a cell of the floor plan. */
		int32 AddMachine(FAASimWorld& World, const TCHAR* Building, int32 X, int32 Y, int32 Store = -1) const
		{
			const FIntVector Corner(X, Y, 1);
			const int32 Type = Data.Buildings.Find(Building);
			const int32 Machine = World.Processes.AddMachine(World.Heat, Type, FAACellBox(Corner, Corner + SizeOf(Building)), 2 + Type);
			return Machine >= 0 && (Store < 0 || World.Processes.LinkStore(Machine, Store)) ? Machine : -1;
		}
	};

	/**
	 * A workshop of made-up things with round numbers, so that what a machine, a fire or a store does
	 * can be worked out by hand.
	 *
	 * Nothing in its world conducts heat, everything starts at 300 K, and a machine's body holds a
	 * megajoule per kelvin and cell: a body stays within a few kelvin of 300 whatever its machine does.
	 *
	 * The oven: 20 kW at most, a fifth of it up the flue, so 16 kW into a hearth of 500 J/K, which
	 * loses 10 W/K to the body. Its time constant is 50 s.
	 */
	struct FToyWorkshop
	{
		FAAComponentTable Components;
		FAAItemTable Items;
		FAABuildingTable Buildings;
		FAARecipeTable Recipes;
		FAAMaterialTable Materials;

		int32 Clump = -1, Mud = -1, Cake = -1, Peg = -1, Log = -1, Coke = -1;
		int32 Bench = -1, Oven = -1, Heater = -1;
		int32 Pegs = -1, Grind = -1, Bake = -1, Roast = -1, Dry = -1;

		static const TCHAR* ComponentText()
		{
			return TEXT("{ \"components\": [ { \"name\": \"trace\" }, { \"name\": \"stone\" }, { \"name\": \"damp\" }, { \"name\": \"wood\" }, { \"name\": \"soot\" } ] }");
		}
		static const TCHAR* ItemText()
		{
			return TEXT("{ \"items\": [")
				TEXT("{ \"name\": \"clump\", \"kind\": \"bulk\", \"bulk_density\": 1000, \"specific_heat\": 10, \"composition\": { \"stone\": 1 } },")
				TEXT("{ \"name\": \"mud\",   \"kind\": \"bulk\", \"bulk_density\": 1000, \"specific_heat\": 10, \"composition\": { \"stone\": 0.8, \"damp\": 0.2 } },")
				TEXT("{ \"name\": \"cake\",  \"kind\": \"bulk\", \"bulk_density\": 1000, \"specific_heat\": 10, \"composition\": { \"stone\": 1 } },")
				TEXT("{ \"name\": \"peg\",   \"kind\": \"part\", \"mass_per_piece\": 1, \"volume_per_piece\": 0.001, \"specific_heat\": 10, \"composition\": { \"stone\": 1 } },")
				TEXT("{ \"name\": \"log\",   \"kind\": \"bulk\", \"bulk_density\": 500,  \"specific_heat\": 20, \"fuel_heat\": 1e5, \"composition\": { \"wood\": 1 } },")
				TEXT("{ \"name\": \"coke\",  \"kind\": \"bulk\", \"bulk_density\": 500,  \"specific_heat\": 10, \"fuel_heat\": 2e5, \"composition\": { \"soot\": 1 } } ] }");
		}
		static const TCHAR* BuildingText()
		{
			return TEXT("{ \"defaults\": { \"t_warn\": 343.15, \"t_trip\": 363.15, \"t_reset\": 323.15, \"t_cold\": 268.15, \"t_freeze\": 253.15, \"freeze_reset_margin\": 5 }, \"types\": [")
				TEXT("{ \"name\": \"bench\", \"buffer_batches\": 4 },")
				TEXT("{ \"name\": \"oven\", \"temperature_limits\": false, \"fire\": { \"fuels\": [\"log\", \"coke\"], \"most_watts\": 20000, \"flue_share\": 0.2, \"hearth_heat_capacity\": 500, \"shell_conductance\": 10 } },")
				TEXT("{ \"name\": \"heater\", \"temperature_limits\": false, \"fire\": { \"fuels\": [\"log\", \"coke\"], \"most_watts\": 5000, \"flue_share\": 0.1 } } ] }");
		}
		static const TCHAR* RecipeText()
		{
			return TEXT("{ \"vent_specific_heat\": 10, \"recipes\": [")
				// The bench: 2.4 pegs a batch, so that something is always left over; and back again.
				TEXT("{ \"name\": \"pegs\",  \"building\": \"bench\", \"batch_seconds\": 10, \"heat\": 1000, \"inputs\": [ { \"item\": \"clump\", \"amount\": 2.4 } ], \"outputs\": [ { \"item\": \"peg\", \"amount\": 2.4, \"rest\": true } ] },")
				TEXT("{ \"name\": \"grind\", \"building\": \"bench\", \"batch_seconds\": 5, \"heat\": 500, \"inputs\": [ { \"item\": \"peg\", \"amount\": 1 } ], \"outputs\": [ { \"item\": \"clump\", \"amount\": 1, \"rest\": true } ] },")
				// The oven: one that takes 2 kW, one that gives 20 kW, both at 1,000 K, and one that takes 2 kW at 500 K and gives off damp.
				TEXT("{ \"name\": \"bake\",  \"building\": \"oven\", \"batch_seconds\": 20, \"heat\": -40000, \"window\": { \"min\": 800, \"max\": 1200 }, \"inputs\": [ { \"item\": \"clump\", \"amount\": 10 } ], \"outputs\": [ { \"item\": \"cake\", \"amount\": 10, \"rest\": true } ] },")
				TEXT("{ \"name\": \"roast\", \"building\": \"oven\", \"batch_seconds\": 20, \"heat\": 400000, \"window\": { \"min\": 800, \"max\": 1200 }, \"inputs\": [ { \"item\": \"cake\", \"amount\": 10 } ], \"outputs\": [ { \"item\": \"clump\", \"amount\": 10, \"rest\": true } ] },")
				TEXT("{ \"name\": \"dry\",   \"building\": \"oven\", \"batch_seconds\": 10, \"heat\": -20000, \"window\": { \"min\": 400, \"max\": 600 }, \"inputs\": [ { \"item\": \"mud\", \"amount\": 10 } ], \"outputs\": [ { \"item\": \"cake\", \"amount\": 8, \"rest\": true } ], \"vent\": { \"takes\": { \"damp\": 1 } } } ] }");
		}

		bool Load(FAutomationTestBase& Test)
		{
			FString Error;
			if (!Components.LoadFromJsonString(ComponentText(), Error) || !Items.LoadFromJsonString(ItemText(), Components, Error) ||
				!Buildings.LoadFromJsonString(BuildingText(), Error) || !Recipes.LoadFromJsonString(RecipeText(), Components, Items, Buildings, Error))
			{
				Test.AddError(FString::Printf(TEXT("the toy workshop's tables did not load: %s"), *Error));
				return false;
			}
			Clump = Items.Find(TEXT("clump"));
			Mud = Items.Find(TEXT("mud"));
			Cake = Items.Find(TEXT("cake"));
			Peg = Items.Find(TEXT("peg"));
			Log = Items.Find(TEXT("log"));
			Coke = Items.Find(TEXT("coke"));
			Bench = Buildings.Find(TEXT("bench"));
			Oven = Buildings.Find(TEXT("oven"));
			Heater = Buildings.Find(TEXT("heater"));
			Pegs = Recipes.Find(TEXT("pegs"));
			Grind = Recipes.Find(TEXT("grind"));
			Bake = Recipes.Find(TEXT("bake"));
			Roast = Recipes.Find(TEXT("roast"));
			Dry = Recipes.Find(TEXT("dry"));
			for (const TCHAR* Name : { TEXT("nothing"), TEXT("block") })
			{
				FAAMaterial Material;
				Material.Name = Name;
				Material.Density = 1000.0f;
				Material.SpecificHeat = Materials.Num() == 0 ? 1.0f : 1000.0f;
				Material.Conductivity = 0.0f;
				Material.bIsSolid = true;
				Materials.Add(Material);
			}
			return Materials.Num() == 2;
		}

		bool Init(FAutomationTestBase& Test, FAASimWorld& World) const
		{
			FAAHeatParams Params = TestParams(1.0f);
			Params.AmbientTemperature = 300.0f;
			Params.AmbientLossCoefficient = 0.0f;
			Params.BuoyancyDiffusivity = 0.0f;
			return Test.TestTrue(TEXT("The toy workshop's world takes its tables"), World.Heat.Init(Materials, Params) && World.Processes.Init(Components, Items, Buildings, Recipes));
		}

		/** A machine on two by two by two cells, the Place-th in a row, with a list of recipes and a store to work from (or none). */
		int32 Add(FAASimWorld& World, int32 Building, std::initializer_list<int32> List, int32 Store = -1, int32 Place = 0) const
		{
			const int32 Machine = World.Processes.AddMachine(World.Heat, Building, PBox(3 * Place, 0, 0, 3 * Place + 2, 2, 2), 1);
			const bool bOk = World.Processes.SetRecipes(Machine, MakeArrayView(List.begin(), static_cast<int32>(List.size()))) && (Store < 0 || World.Processes.LinkStore(Machine, Store));
			return bOk ? Machine : -1;
		}

		/** Fresh goods into a store. Returns what went in. */
		double Put(FAASimWorld& World, int32 Store, int32 Item, double Quantity, double Kelvin = 300.0) const
		{
			FAALot Lot = Items.MakeLot(Item, Quantity, Kelvin);
			return World.Processes.Put(Store, Lot);
		}

		/** Fresh goods by hand into a machine. Returns what it took. */
		double Offer(FAASimWorld& World, int32 Machine, int32 Item, double Quantity, double Kelvin = 300.0) const
		{
			FAALot Lot = Items.MakeLot(Item, Quantity, Kelvin);
			return World.Processes.OfferInput(Machine, Lot);
		}
	};

	/**
	 * The kilograms and joules of a world of machines and stores, wherever they are by now. They stay
	 * the same however long it runs, and change only by what is put in or taken out.
	 */
	struct FProcessBooks
	{
		double Mass = 0.0;    // in stores, in machines, gone as gas and gone as smoke
		double Energy = 0.0;  // in cells, walls, goods and hearths, gone outdoors, with gas, smoke and up the flue, less what fuel, recipes and building gave

		explicit FProcessBooks(const FAASimWorld& World)
		{
			const FAAProcessSystem& P = World.Processes;
			Mass = P.GetMassInStores() + P.GetMassInBuffers() + P.GetMassVented() + P.GetMassBurnt();
			Energy = World.Heat.GetTotalEnergy() + World.Heat.GetEnergyLostToAmbient() - World.Heat.GetBooks().FromBuilding + P.GetEnergyInStores() + P.GetEnergyInBuffers() + P.GetHearthJoules() +
				P.GetEnergyVented() + P.GetFlueJoules() - P.GetFuelJoules() - P.GetRecipeJoules();
		}
	};

	/**
	 * Whether every number the process system shows is finite and in its range, every lot is one that
	 * could have been made, and every index points at something. OutWhy names the first that is not.
	 */
	inline bool ProcessesOk(const FAAProcessSystem& P, FString& OutWhy)
	{
		bool bOk = true;
		const auto Check = [&bOk, &OutWhy](bool bGood, const TCHAR* What, int32 Index, double Value)
		{
			if (!bGood && bOk)
			{
				OutWhy = FString::Printf(TEXT("%s[%d] = %g"), What, Index, Value);
				bOk = false;
			}
		};
		const auto Finite = [&Check](const TCHAR* What, int32 Index, double Value) { Check(FMath::IsFinite(Value), What, Index, Value); };
		const auto Amount = [&Check](const TCHAR* What, int32 Index, double Value) { Check(FMath::IsFinite(Value) && Value >= 0.0, What, Index, Value); };
		const auto Share = [&Check](const TCHAR* What, int32 Index, double Value) { Check(Value >= 0.0 && Value <= 1.0, What, Index, Value); };
		const auto Goods = [&](const TCHAR* What, int32 Index, const TArray<FAALot>& Lots)
		{
			for (const FAALot& Lot : Lots)
			{
				Check(AALots::IsValid(Lot) && Lot.Item >= 0 && Lot.Item < P.GetItems().Num(), What, Index, Lot.Quantity);
				Finite(What, Index, P.GetItems().TemperatureOf(Lot));
			}
		};

		Finite(TEXT("process mass in"), 0, P.GetMassIn());
		Finite(TEXT("process mass out"), 0, P.GetMassOut());
		Finite(TEXT("process mass vented"), 0, P.GetMassVented());
		Finite(TEXT("process mass burnt"), 0, P.GetMassBurnt());
		Finite(TEXT("process mass in buffers"), 0, P.GetMassInBuffers());
		Finite(TEXT("process mass in stores"), 0, P.GetMassInStores());
		Finite(TEXT("process energy in buffers"), 0, P.GetEnergyInBuffers());
		Finite(TEXT("process energy in stores"), 0, P.GetEnergyInStores());
		Finite(TEXT("process energy vented"), 0, P.GetEnergyVented());
		Finite(TEXT("process fuel heat"), 0, P.GetFuelJoules());
		Finite(TEXT("process flue heat"), 0, P.GetFlueJoules());
		Finite(TEXT("process shell heat"), 0, P.GetShellJoules());
		Finite(TEXT("process recipe heat"), 0, P.GetRecipeJoules());
		Finite(TEXT("process hearth batch heat"), 0, P.GetHearthBatchJoules());
		Finite(TEXT("process heat in hearths"), 0, P.GetHearthJoules());
		Finite(TEXT("process heat of added hearths"), 0, P.GetHearthJoulesAdded());

		for (int32 Index = 0; Index < P.NumMachines(); ++Index)
		{
			const FAAProcessMachine& M = P.GetMachine(Index);
			if (!M.bAlive)
			{
				Check(M.HeatMachine == -1 && M.Store == -1 && M.Recipes.Num() + M.Batch.Num() + M.Inputs.Num() + M.Outputs.Num() + M.Firebox.Num() == 0, TEXT("a free process machine that holds something"), Index, 0.0);
				continue;
			}
			Check(M.Building >= 0 && M.Building < P.GetBuildings().Num(), TEXT("process machine building"), Index, M.Building);
			Check(M.Recipe >= -1 && M.Recipe < P.GetRecipes().Num(), TEXT("process machine recipe"), Index, M.Recipe);
			Check(M.Store == -1 || P.IsStore(M.Store), TEXT("process machine store"), Index, M.Store);
			Check(M.WaitsFor >= -1 && M.WaitsFor < P.GetItems().Num(), TEXT("process machine waits for"), Index, M.WaitsFor);
			Share(TEXT("process machine progress"), Index, M.Progress);
			Share(TEXT("process machine speed"), Index, M.Speed);
			Amount(TEXT("process machine fire"), Index, M.FireWatts);
			Finite(TEXT("process machine recipe watts"), Index, M.RecipeWatts);
			Amount(TEXT("process machine flue"), Index, M.FlueWatts);
			Finite(TEXT("process machine body watts"), Index, M.BodyWatts);
			Amount(TEXT("process machine hearth heat"), Index, M.HearthJoules);
			Amount(TEXT("process machine hearth temperature"), Index, P.GetHearthKelvin(Index));
			Finite(TEXT("process machine hearth start"), Index, M.HearthStartJoules);
			Finite(TEXT("process machine mass in"), Index, M.MassIn);
			Finite(TEXT("process machine mass out"), Index, M.MassOut);
			Finite(TEXT("process machine mass vented"), Index, M.MassVented);
			Finite(TEXT("process machine fuel heat"), Index, M.FuelJoules);
			Finite(TEXT("process machine flue heat"), Index, M.FlueJoules);
			Finite(TEXT("process machine shell heat"), Index, M.ShellJoules);
			Finite(TEXT("process machine heat"), Index, M.HeatJoules);
			Finite(TEXT("process machine lot heat"), Index, M.LotHeatJoules);
			Finite(TEXT("process machine energy vented"), Index, M.EnergyVented);
			for (const double Kilograms : M.BurntKg)
			{
				Finite(TEXT("process machine fuel burnt"), Index, Kilograms);
			}
			Goods(TEXT("process input lot"), Index, M.Inputs);
			Goods(TEXT("process output lot"), Index, M.Outputs);
			Goods(TEXT("process batch lot"), Index, M.Batch);
			Goods(TEXT("process firebox lot"), Index, M.Firebox);
		}
		for (int32 Index = 0; Index < P.NumStores(); ++Index)
		{
			const TArray<FAALot>& Lots = P.GetStore(Index).Lots;
			Check(P.IsStore(Index) || Lots.Num() == 0, TEXT("a free store that holds something"), Index, Lots.Num());
			Goods(TEXT("store lot"), Index, Lots);
			for (int32 Lot = 0; Lot < Lots.Num(); ++Lot)
			{
				Check(Lots[Lot].Quantity > 0.0 && (Lot == 0 || Lots[Lot - 1].Item < Lots[Lot].Item), TEXT("store lot order"), Index, Lots[Lot].Item);
			}
		}
		return bOk;
	}

	/** How far the heat books of one machine's hearth or stove are from closing, as a share of the largest number in them (joules under 1 count as 1). */
	inline double HearthBooksError(const FAAProcessMachine& M)
	{
		const double In = M.FuelJoules + (M.HearthStartJoules != 0.0 ? M.HeatJoules + M.LotHeatJoules : 0.0) + M.HearthStartJoules;
		const double Out = M.ShellJoules + M.FlueJoules + M.HearthJoules;
		double Largest = 1.0;
		for (const double Joules : { M.FuelJoules, M.HeatJoules, M.LotHeatJoules, M.HearthStartJoules, M.ShellJoules, M.FlueJoules, M.HearthJoules })
		{
			Largest = FMath::Max(Largest, FMath::Abs(Joules));
		}
		return FMath::Abs(In - Out) / Largest;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
