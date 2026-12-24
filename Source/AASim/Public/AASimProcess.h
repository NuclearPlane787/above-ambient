#pragma once

#include "CoreMinimal.h"
#include "AASimHeat.h"
#include "AASimLot.h"

class FArchive;

// Items, recipes, process machines, their fires, and stores (spec 003a, stage E; spec 004, A5 and A6).
// Everything the data files hold is PLACEHOLDER content: which items and recipes the game has, and
// every number, come later.

enum class EAAItemKind : uint8
{
	Bulk,  // loose material: a lot's quantity is in kg
	Part,  // countable things: a lot's quantity is in pieces
};

/** One entry of Data/items.json. */
struct FAAItem
{
	FString Name;
	EAAItemKind Kind = EAAItemKind::Bulk;
	double BulkDensity = 1000.0;    // bulk: kg per m3 of loose pile
	double MassPerPiece = 1.0;      // part: kg
	double VolumePerPiece = 0.001;  // part: m3 a piece takes up on a belt or in a box
	double SpecificHeat = 10.0;     // J/(kg K), divided by the time scale: what a lot's energy and temperature go by
	double FuelHeat = 0.0;          // J/kg, divided by the time scale (spec 004): the heat a fire gets out of a kilogram. 0: no fire burns it
	FAAComposition Composition;     // what a fresh lot of it is made of (by mass)

	/** kg in a quantity of this item (kg for bulk, pieces for parts). */
	double MassOf(double Quantity) const { return Kind == EAAItemKind::Bulk ? Quantity : Quantity * MassPerPiece; }
	/** m3 a quantity of this item takes up. */
	double VolumeOf(double Quantity) const { return Kind == EAAItemKind::Bulk ? Quantity / BulkDensity : Quantity * VolumePerPiece; }
	/** The quantity (kg or pieces) that has this mass. Pieces need not come out whole. */
	double QuantityOfMass(double Kilograms) const { return Kind == EAAItemKind::Bulk ? Kilograms : Kilograms / MassPerPiece; }
};

/** The items a lot can be. Loaded from Data/items.json. */
class AASIM_API FAAItemTable
{
public:
	/** Reads Data/items.json style text. Compositions are given by component name, so the component table is needed. Specific heats in the text are real; they are divided by the time scale. */
	bool LoadFromJsonString(const FString& Json, const FAAComponentTable& Components, FString& OutError, double InTimeScale = 1.0);
	/** The same from a file, with the time scale of <project>/Data/scale.json. */
	bool LoadFromFile(const FString& Path, const FAAComponentTable& Components, FString& OutError);
	/** Loads <project>/Data/items.json. */
	bool LoadDefault(const FAAComponentTable& Components, FString& OutError);

	/** Adds an item. Returns its index, or -1 if the table is full (AALimits::MaxItems), the name is taken, a value is outside AALimits, or the composition is empty or names a component outside 0 .. NumComponents - 1. */
	int32 Add(const FAAItem& Item, int32 NumComponents = AALimits::MaxComponents);
	int32 Find(const TCHAR* Name) const;
	int32 Num() const { return Items.Num(); }
	const FAAItem& operator[](int32 Index) const { return Items[Index]; }

	/** A fresh lot of an item at a temperature, with the item's own composition. An empty lot if the item is unknown or a value unusable. */
	FAALot MakeLot(int32 Item, double Quantity, double Kelvin = 293.15) const;
	/** J/K of a lot: mass x the item's specific heat. 0 for a lot with no item. */
	double HeatCapacityOf(const FAALot& Lot) const;
	/** Kelvin of a lot: its energy over its heat capacity. 0 for a lot with no item or of quantity 0. */
	double TemperatureOf(const FAALot& Lot) const;
	/** Sets a lot's energy so that it is at this temperature. */
	void SetTemperature(FAALot& Lot, double Kelvin) const;
	/** m3 a lot takes up. 0 for a lot with no item. */
	double VolumeOf(const FAALot& Lot) const;
	/** kg in a lot: by its item, or its quantity itself if it has no item. */
	double MassOf(const FAALot& Lot) const;

	/** What the specific heats were divided by when the table was loaded (1 if it was built by hand). */
	double TimeScale = 1.0;

	void Serialize(FArchive& Ar, int32 NumComponents, bool& bOutOk);

private:
	TArray<FAAItem> Items;
};

/**
 * The fire of a building (spec 004, A5): what it burns, how much, and where the heat goes.
 *
 * With a hearth (a kiln, a bloomery) the heat goes into the hearth, one temperature inside the
 * machine, and from there through the shell into the machine's cells. Without one (a stove) it goes
 * straight into the cells. Watts and W/K are real; the heat capacity is divided by the time scale.
 */
struct FAAFire
{
	/** Names of the items it burns (bulk goods with a FuelHeat), in the order they go: the first one that is there is burnt first. */
	TArray<FString> Fuels;
	/** The most it burns, W of fuel heat. 0: this building has no fire. */
	double MostWatts = 0.0;
	/** Share of the fuel's heat that is lost up the flue at once, from 0 to below 1. */
	double FlueShare = 0.0;
	/** J/K of the hearth, divided by the time scale. 0: no hearth. */
	double HearthHeatCapacity = 0.0;
	/** W/K from the hearth through the shell to the machine's cells. */
	double ShellConductance = 0.0;

	bool Exists() const { return MostWatts > 0.0; }
	bool HasHearth() const { return Exists() && HearthHeatCapacity > 0.0; }
	/** Every number within AALimits, each fuel named once; and no half fires: without MostWatts nothing else is given, without a hearth no shell. */
	bool IsUsable() const;
};

/** A kind of process building: one entry under "types" in Data/machines.json. */
struct FAABuildingType
{
	FString Name;
	FAAMachineThresholds Thresholds;
	/** What it burns. A building with a fire and no recipes (a stove) burns for as long as it is on and has fuel. */
	FAAFire Fire;
	/** kg of it that warm and cool with the room around it (spec 004, A2). 0: as much as the body material says. */
	double HeatMassKg = 0.0;
	/** Without a store: each input buffer holds this many batches of its input, and each output buffer this many of its output. */
	int32 BufferBatches = 4;
};

/** The kinds of process building. Loaded from Data/machines.json. */
class AASIM_API FAABuildingTable
{
public:
	/** Reads Data/machines.json style text. Heat capacities of hearths in the text are real; they are divided by the time scale. */
	bool LoadFromJsonString(const FString& Json, FString& OutError, double InTimeScale = 1.0);
	/** The same from a file, with the time scale of <project>/Data/scale.json. */
	bool LoadFromFile(const FString& Path, FString& OutError);
	/** Loads <project>/Data/machines.json. */
	bool LoadDefault(FString& OutError);

	int32 Add(const FAABuildingType& Type);
	int32 Find(const TCHAR* Name) const;
	int32 Num() const { return Types.Num(); }
	const FAABuildingType& operator[](int32 Index) const { return Types[Index]; }

	/** The "defaults" of the file: what a type that does not say otherwise gets. */
	FAAMachineThresholds Defaults;
	/** What the hearths' heat capacities were divided by when the table was loaded (1 if it was built by hand). */
	double TimeScale = 1.0;

	void Serialize(FArchive& Ar, bool& bOutOk);

private:
	TArray<FAABuildingType> Types;
};

/** One input of a recipe: so much of an item per batch (kg or pieces). */
struct FAARecipeInput
{
	int32 Item = -1;
	double Amount = 0.0;
};

/**
 * Who gets how much of each component of a batch: a share from 0 to 1 per component. Components
 * not listed get Default. The one taker marked bRest gets what the others leave, of every
 * component, which is what makes mass conserved by construction.
 */
struct FAARecipeShare
{
	TArray<FAACompositionPart> Takes;  // (component, share)
	double Default = 0.0;
	bool bRest = false;

	double Of(int32 Component) const;
};

/** One output of a recipe: an item, and the share of the batch that becomes it. */
struct FAARecipeOutput
{
	int32 Item = -1;
	double Amount = 0.0;  // nominal quantity per batch (kg or pieces): sizes the output buffer. The real amount follows from the inputs.
	FAARecipeShare Share;
};

/**
 * A chemical change inside a batch, by mass: From components turn into To components in the
 * proportions given (kilograms, or any one unit: molar masses times coefficients do). Mass is
 * conserved: the To side is scaled to weigh exactly what was used up. Extent (0..1) is how much
 * of what could react does; the scarcest From component limits it.
 */
struct FAARecipeReaction
{
	double Extent = 1.0;
	TArray<FAACompositionPart> From;  // (component, mass)
	TArray<FAACompositionPart> To;    // (component, mass)
};

/** A process step: one entry of Data/recipes.json. */
struct FAARecipe
{
	FString Name;
	int32 Building = -1;
	TArray<FAARecipeInput> Inputs;
	double TMin = 0.0;            // kelvin: the machine works only from here...
	double TMax = 1.0e6;          // ...to here: its hearth's temperature, or its body's if it has no hearth
	double BatchSeconds = 1.0;    // at full speed
	double HeatJoules = 0.0;      // per batch, divided by the time scale; into the hearth, or the body without one; negative takes heat
	TArray<FAARecipeReaction> Reactions;
	TArray<FAARecipeOutput> Outputs;
	FAARecipeShare Vent;          // what leaves as gas: booked, not kept
};

/** What one batch makes. Masses in kg. */
struct FAABatchResult
{
	TArray<FAALot> Outputs;                 // one per recipe output; may be empty lots
	TArray<FAACompositionPart> Vented;      // (component, kg)
	TArray<FAACompositionPart> ReactedAway; // (component, kg) used up by reactions
	TArray<FAACompositionPart> ReactedInto; // (component, kg) made by reactions
	double MassIn = 0.0;
	double MassOut = 0.0;     // into output lots
	double MassVented = 0.0;
};

/** The recipes. Loaded from Data/recipes.json. */
class AASIM_API FAARecipeTable
{
public:
	/** Reads Data/recipes.json style text. Heats in the text are real; they are divided by the time scale. */
	bool LoadFromJsonString(const FString& Json, const FAAComponentTable& Components, const FAAItemTable& Items, const FAABuildingTable& Buildings, FString& OutError, double InTimeScale = 1.0);
	/** The same from a file, with the time scale of <project>/Data/scale.json. */
	bool LoadFromFile(const FString& Path, const FAAComponentTable& Components, const FAAItemTable& Items, const FAABuildingTable& Buildings, FString& OutError);
	/** Loads <project>/Data/recipes.json. */
	bool LoadDefault(const FAAComponentTable& Components, const FAAItemTable& Items, const FAABuildingTable& Buildings, FString& OutError);

	/**
	 * Adds a recipe whose heat is already divided by the time scale. Returns its index, or -1 if it is not usable:
	 * an unknown item, building or component, amounts or times that are not positive, shares outside
	 * 0..1 or adding to more than 1 for some component, not exactly one taker of the rest, or a
	 * reaction whose two sides differ in mass by more than 1 part in 10,000.
	 */
	int32 Add(const FAARecipe& Recipe, int32 NumComponents, int32 NumItems, int32 NumBuildings);
	/**
	 * Whether a type of building can work by a recipe. One with a hearth needs a window with both
	 * ends given: its fire aims at the middle. One with a fire but no hearth (a stove) makes nothing.
	 */
	static bool FitsBuilding(const FAARecipe& Recipe, const FAABuildingType& Building);
	int32 Find(const TCHAR* Name) const;
	int32 Num() const { return Recipes.Num(); }
	const FAARecipe& operator[](int32 Index) const { return Recipes[Index]; }
	/** Everything a type of building can make: its recipes, in the order of the table. */
	TArray<int32> FindByBuilding(int32 Building) const;

	/** What the heats were divided by when the table was loaded (1 if it was built by hand). */
	double TimeScale = 1.0;
	/** J/(kg K), divided by the time scale: specific heat of whatever leaves by the vent. PLACEHOLDER. */
	double VentSpecificHeat = 10.0;

	/**
	 * What one batch of a recipe makes from these input lots (one per recipe input, each holding
	 * exactly one batch's amount). Mass is conserved for every component: what went in, less what
	 * reactions used up, plus what they made, is what the outputs and the vent got.
	 * False if the lots do not fit the recipe.
	 */
	static bool RunBatch(const FAARecipe& Recipe, const FAAItemTable& Items, TConstArrayView<FAALot> InputLots, FAABatchResult& Out);

	void Serialize(FArchive& Ar, int32 NumComponents, int32 NumItems, int32 NumBuildings, bool& bOutOk);

private:
	TArray<FAARecipe> Recipes;
};

/** Why a process machine is or is not working, as of the last step. */
enum class EAAProcessState : uint8
{
	Running,          // a batch is moving on; a stove: it burns
	WaitingForInput,  // no batch in hand, and goods for one are missing: WaitsFor says which item
	OutsideWindow,    // the temperature is outside the recipe's window and no fire is bringing it there: a hearth still too hot, or a building without a fire
	OutputFull,       // a finished batch does not fit in an output buffer (does not happen with a store)
	Stopped,          // the machine is switched off, tripped or frozen (speed 0)
	NoFuel,           // it would burn, but there is nothing to burn: WaitsFor says what it burns first
	HeatingUp,        // the hearth is below the recipe's window and the fire is burning
	NoRecipe,         // nobody has said what it is to make (SetRecipes)
};

/** How many batches of one recipe a machine has finished. */
struct FAARecipeCount
{
	int32 Recipe = -1;
	int64 Batches = 0;
};

/**
 * A machine that makes things, or a stove (spec 003a, 004). It owns a machine of the heat world: its
 * box of cells, its speed, whether it is on. Everything here may be read at any time through
 * FAAProcessSystem::GetMachine; it is changed only by the calls of that class.
 */
struct FAAProcessMachine
{
	/** False: this index is free (never used, or its machine was removed). */
	bool bAlive = false;
	int32 Building = -1;
	int32 HeatMachine = -1;
	/** The store it is linked to, or -1: it then works from its own buffers. */
	int32 Store = -1;

	/** What it is to make, first choice first. Each time it starts a batch it takes the first one whose goods are all there. */
	TArray<int32> Recipes;
	/**
	 * With a batch in hand: its recipe. Without: the recipe the machine is getting ready for (goods
	 * there, hearth not yet), or else the first of the list, whose goods it lacks. -1: no recipes.
	 */
	int32 Recipe = -1;
	/** The goods of the batch in hand, one lot per input of Recipe. Empty: no batch in hand. */
	TArray<FAALot> Batch;
	/** Of the batch in hand, 0..1. */
	double Progress = 0.0;

	/** Input buffers, one per item its recipes take. Only a machine without a store has anything in them. */
	TArray<FAALot> Inputs;
	/**
	 * Finished goods still in the machine, one lot per item its recipes make. With a store that is
	 * only the part of a piece that is not whole yet; it stays here until the next batch makes it whole.
	 */
	TArray<FAALot> Outputs;
	/** Fuel waiting to be burnt, one lot per fuel of its building type, in the order they are burnt. */
	TArray<FAALot> Firebox;

	// ---- What it is doing, as of the last step ----
	EAAProcessState State = EAAProcessState::NoRecipe;
	/** The item it waits for: the missing input when it waits for input, the first choice of fuel when it has none. -1 otherwise. */
	int32 WaitsFor = -1;
	/** 0..1: how fast it works, from the temperature it feels (the heat world's hot factor x cold factor). 0 when it is off. */
	double Speed = 0.0;
	/** Watts of heat from burning fuel, all of it: the part that goes up the flue as well. */
	double FireWatts = 0.0;
	/** Watts of the recipe, into the hearth (or the body without one). Negative: the batch takes heat. */
	double RecipeWatts = 0.0;
	/** Watts that go up the flue: the share the fire loses at once, and what the recipe gives beyond what the hearth needs. */
	double FlueWatts = 0.0;
	/** Watts into the machine's own cells, and from there into the room: through the shell, or from a stove's fire, or from the recipe of a machine without a hearth. */
	double BodyWatts = 0.0;

	// ---- The hearth ----
	/** Joules above 0 K in the hearth. 0 without one. Its temperature: FAAProcessSystem::GetHearthKelvin. */
	double HearthJoules = 0.0;
	/** What the hearth held when the machine was added (it starts as warm as the cells it stands in). */
	double HearthStartJoules = 0.0;

	// ---- Since it was added ----
	int64 Batches = 0;                    // finished, all recipes
	TArray<FAARecipeCount> BatchesOf;     // the same, recipe by recipe, in the order they were first finished
	TArray<double> BurntKg;               // one per fuel of its building type: kg burnt
	double MassIn = 0.0;        // kg that went into finished batches
	double MassOut = 0.0;       // kg of goods those made
	double MassVented = 0.0;    // kg that left them as gas
	// The heat books, joules. With a hearth:  Fuel + Heat + LotHeat + HearthStart = Shell + Flue + Hearth.
	// A stove:  Fuel = Shell + Flue.  Any other machine: Heat + LotHeat went straight into its cells.
	double FuelJoules = 0.0;    // heat of the fuel burnt
	double FlueJoules = 0.0;    // up the flue
	double ShellJoules = 0.0;   // from the hearth through the shell, or from a stove's fire, into the machine's cells
	double HeatJoules = 0.0;    // recipe heat given (negative: taken)
	// Hot charging (003a, stage F): what the lots brought in, less what the products and the gas carry off.
	// Those leave at the temperature of the machine's BODY, also out of a hearth: what they had more
	// or less than that when they came is the hearth's.
	double LotHeatJoules = 0.0;    // so far, into the hearth or the cells (negative: cold lots took heat)
	double EnergyVented = 0.0;     // joules the vented gas and the smoke carried off so far, as heat of the goods they came from
};

/** A place that holds goods of any kind (spec 004, A6): one lot per item. It stands in for belts until spec 005. */
struct FAAStore
{
	/** False: this index is free. */
	bool bAlive = false;
	/** What is in it, by item index; nothing of quantity 0. Goods poured together add their mass, what they are made of and their heat. */
	TArray<FAALot> Lots;
};

/**
 * The process machines and stores of a world. Plain data; advanced only by Step.
 *
 * A machine makes batches, one at a time, while the goods are there, its temperature is in the
 * recipe's window and there is room for what comes out. A batch takes BatchSeconds at full speed;
 * the machine's speed factor (hot x cold, from the heat world) slows it. The recipe's heat is given
 * in step with progress. When a batch finishes, the goods are used up, the reactions run, the
 * products come out and the vent's share is booked.
 *
 * WHERE GOODS COME FROM. A machine linked to a store takes exactly one batch's goods from it at the
 * moment it starts a batch, and puts the products there as soon as the batch is done. A machine
 * without a store has buffers: OfferInput fills them, TakeOutput empties them.
 *
 * WHOLE PIECES. A machine hands out only whole pieces of a part; what is left over stays in it for
 * the next batch. (0.999999 of a piece counts as one; it is handed out as it is, so no gram is made
 * up.) Bulk goods are handed out to the last gram.
 *
 * FIRES. A building with a hearth works by its hearth's temperature, not its body's. While a batch
 * is in hand, or the goods for one are there, the fire aims at the middle of that recipe's window:
 * the recipe's own heat counts first, the fire adds what is missing, and recipe heat beyond that
 * goes up the flue. Otherwise the fire is out and the hearth cools through the shell. A stove (a
 * fire, no hearth) burns as much as it can while it is on and has fuel. Fuel comes from the store in
 * small portions, or by hand (OfferInput).
 *
 * INDICES. Machines and stores keep their index until they are removed; a new one takes the lowest
 * free index. Every call takes any index and refuses one that is not in use.
 */
class AASIM_API FAAProcessSystem
{
public:
	/** Pieces: this close to a whole number is whole. The same tolerance, in kg, for bulk goods: a batch of 40 kg may start with 39.999999. */
	static constexpr double QuantityTolerance = 1.0e-6;
	/** The most fuel a machine with a store keeps in its firebox, in seconds at the most it burns. */
	static constexpr double StoreFuelSeconds = 10.0;
	/** The same for a machine that is fed by hand. */
	static constexpr double HandFuelSeconds = 600.0;

	/**
	 * Takes copies of the tables. False (and the system stays empty) if they do not fit together: a
	 * recipe names what is not there, a building burns an item that is not there or has no
	 * FuelHeat, or a recipe for a building with a hearth has no window (the fire would not know what to aim at).
	 */
	bool Init(const FAAComponentTable& Components, const FAAItemTable& InItems, const FAABuildingTable& InBuildings, const FAARecipeTable& InRecipes);
	bool IsInitialized() const { return NumComponents > 0; }
	void Reset();

	const FAAItemTable& GetItems() const { return Items; }
	const FAABuildingTable& GetBuildings() const { return Buildings; }
	const FAARecipeTable& GetRecipes() const { return Recipes; }
	/** The items a type of building burns, first choice first. Empty for one without a fire. */
	TConstArrayView<int32> GetFuels(int32 Building) const;

	// ---- Machines ----

	/**
	 * Adds a machine of a building type (an index into GetBuildings, NOT a recipe as before spec 004)
	 * on a box of cells, and its machine in the heat world. It is switched on, has no recipes and no
	 * store. Its hearth is as warm as the cells it stands in.
	 * BodyMaterial fills the box if it is not -1. In a world with rooms, -1 means the body its type says
	 * (HeatMassKg, by FAAHeatWorld::GetBodyMaterial).
	 * Returns its index, or -1 if refused.
	 */
	int32 AddMachine(FAAHeatWorld& Heat, int32 Building, const FAACellBox& Box, int32 BodyMaterial = -1);
	/**
	 * Removes a machine, here and in the heat world. Everything that is in it is added to OutGoods:
	 * the batch in hand, both buffers, the part of a piece that was not whole yet, unburnt fuel. The
	 * heat of its hearth is gone with it (and booked: GetHearthJoulesAdded goes down by it), and so is
	 * its body's. False, and nothing changes, if there is no such machine.
	 * Use this, never FAAHeatWorld::RemoveMachine, for a machine of this system: one whose heat
	 * machine is gone stands still, and another machine may get that index.
	 */
	bool RemoveMachine(FAAHeatWorld& Heat, int32 Machine, TArray<FAALot>& OutGoods);
	/** Whether an index is in use. */
	bool IsMachine(int32 Machine) const { return Machines.IsValidIndex(Machine) && Machines[Machine].bAlive; }
	/** Indices go from 0 to this, less one; some of them may be free (IsMachine). */
	int32 NumMachines() const { return Machines.Num(); }
	/** Index must be below NumMachines; one that is free gives a machine that is not bAlive. */
	const FAAProcessMachine& GetMachine(int32 Index) const { return Machines[Index]; }

	/**
	 * Tells a machine what to make: recipes of its building type, first choice first, none twice. An
	 * empty list is allowed (the machine then makes nothing). May be called at any time.
	 *
	 * A batch in hand goes on if its recipe is still in the list. If not, it is given back as the
	 * goods it was, whatever its progress. Those goods, and what the input buffers hold of
	 * things the new recipes do not take, go to the store if the machine has one; else back into the
	 * input buffers as far as the new recipes take them and there is room; and what is left after
	 * that is added to OutGoods, or, if OutGoods is null, stays in the machine among its Outputs
	 * for TakeOutput. No gram and no joule of the goods is lost.
	 * The heat a batch that is given up has given or taken so far is not undone.
	 * False, and nothing changes, if there is no such machine, a recipe is not one of its type or
	 * comes twice, or there are more than AALimits::MaxMachineRecipes.
	 */
	bool SetRecipes(int32 Machine, TConstArrayView<int32> InRecipes, TArray<FAALot>* OutGoods = nullptr);

	/**
	 * Switches a machine on or off. Off, it keeps its batch in hand and its progress, its fire is
	 * out, and its hearth cools. False if there is no such machine.
	 */
	bool SetMachineOn(FAAHeatWorld& Heat, int32 Machine, bool bOn);
	bool IsMachineOn(const FAAHeatWorld& Heat, int32 Machine) const;

	/**
	 * Links a machine to a store, or with -1 takes the link away. On linking, what the machine's
	 * buffers hold goes into the store (whole pieces). Without a link it goes on with its buffers,
	 * and with the batch in hand. False, and nothing changes, if there is no such machine or store.
	 */
	bool LinkStore(int32 Machine, int32 Store);

	/** Makes a machine's hearth this hot (or cold) at once, for scenarios and tests; booked like a hearth that was added so. False if it has no hearth or the temperature is not usable. */
	bool SetHearthKelvin(int32 Machine, double Kelvin);

	/**
	 * Offers a lot to a machine that has no store. What it burns goes into the firebox first, as much
	 * as fits; the rest into the input buffer of that item. What does not fit stays in Lot. Returns
	 * the quantity taken: 0 if it takes no such item, or has a store (put the goods there).
	 */
	double OfferInput(int32 Machine, FAALot& Lot);
	/** How much more of an item OfferInput would take now. */
	double GetInputRoom(int32 Machine, int32 Item) const;
	/** Takes up to Quantity out of one of a machine's Outputs. Whole pieces only: of 2.4 rods it gives 2. */
	FAALot TakeOutput(int32 Machine, int32 OutputIndex, double Quantity);

	/** The first input of a recipe that is not there for one batch, in the machine's store or buffers. -1 if all are there, or the arguments are not usable. */
	int32 FindMissingInput(int32 Machine, int32 Recipe) const;
	/** Kelvin of a machine's hearth, or 0 if it has none. */
	double GetHearthKelvin(int32 Machine) const;
	/** How much of an item lies in a machine's firebox (kg, or pieces of a part). */
	double GetFuel(int32 Machine, int32 Item) const;
	/** kg of an item a machine has burnt so far. */
	double GetBurntKg(int32 Machine, int32 Item) const;
	/** Batches of a recipe a machine has finished so far. */
	int64 GetMachineBatches(int32 Machine, int32 Recipe) const;
	/** Batches of a recipe all machines together have finished since Init, those that were removed since included. */
	int64 GetTotalBatches(int32 Recipe) const { return BatchesByRecipe.IsValidIndex(Recipe) ? BatchesByRecipe[Recipe] : 0; }

	// ---- Stores ----

	/** Adds an empty store. Returns its index, or -1 if there are too many (AALimits::MaxStores) or the system has no tables yet. */
	int32 AddStore();
	/** Removes a store. What is in it is added to OutGoods; machines linked to it lose the link. False if there is no such store. */
	bool RemoveStore(int32 Store, TArray<FAALot>& OutGoods);
	bool IsStore(int32 Store) const { return Stores.IsValidIndex(Store) && Stores[Store].bAlive; }
	int32 NumStores() const { return Stores.Num(); }
	/** Index must be below NumStores. Its Lots are the list of what is in it. */
	const FAAStore& GetStore(int32 Index) const { return Stores[Index]; }
	/**
	 * Puts a lot into a store: any item of the item table, any temperature. There is no limit on how
	 * much a store holds (but AALimits::MaxLotQuantity, a trillion, for one item). What went in is taken out of Lot. Returns the quantity.
	 */
	double Put(int32 Store, FAALot& Lot);
	/**
	 * Takes up to Quantity of an item out of a store: a lot with what is there, empty if there is
	 * nothing. What it leaves is never dust: a rest below QuantityTolerance goes with it.
	 */
	FAALot Take(int32 Store, int32 Item, double Quantity);
	/** How much of an item is in a store: kg of a bulk item, pieces of a part. */
	double Count(int32 Store, int32 Item) const;
	/** Whether a store has this much of an item, to within QuantityTolerance: use this, not Count, to ask for whole pieces. */
	bool Has(int32 Store, int32 Item, double Quantity) const;

	// ---- Stepping ----

	/** One step of every machine. Call after the heat world's step, with the same Dt. */
	void Step(float Dt, FAAHeatWorld& Heat);

	// ---- Books over all machines since Init, removed ones included ----
	double GetMassIn() const { return TotalMassIn; }
	double GetMassOut() const { return TotalMassOut; }
	double GetMassVented() const { return TotalMassVented; }
	/** kg of fuel burnt (its mass leaves as smoke; not part of GetMassVented). */
	double GetMassBurnt() const { return TotalMassBurnt; }
	/** kg of one component vented by batches so far. */
	double GetVented(int32 Component) const { return VentedByComponent.IsValidIndex(Component) ? VentedByComponent[Component] : 0.0; }
	/** kg of one component that went up in smoke with the fuel so far. */
	double GetSmoke(int32 Component) const { return SmokeByComponent.IsValidIndex(Component) ? SmokeByComponent[Component] : 0.0; }
	/** kg held in all machines now: buffers, batches in hand, fireboxes. */
	double GetMassInBuffers() const;
	/** kg held in all stores now. */
	double GetMassInStores() const;
	/** Joules of heat held by the lots in all machines now (not the heat their fuel would give). */
	double GetEnergyInBuffers() const;
	/** The same for all stores. */
	double GetEnergyInStores() const;
	/** Joules the vented gas and the smoke of all machines carried off since Init: heat of the goods they came from. */
	double GetEnergyVented() const { return TotalEnergyVented; }
	/** Joules of the fuel all machines burnt, of what went up their flues, and of what their fires and hearths gave their cells. */
	double GetFuelJoules() const { return TotalFuelJoules; }
	double GetFlueJoules() const { return TotalFlueJoules; }
	double GetShellJoules() const { return TotalShellJoules; }
	/** Joules all recipes gave (negative: took), to hearths and to the cells of machines without one. */
	double GetRecipeJoules() const { return TotalRecipeJoules; }
	/** Joules batches gave to hearths (negative: took): the recipes' heat, and what the goods brought less what they carried off. */
	double GetHearthBatchJoules() const { return TotalHearthBatchJoules; }
	/** Joules in all hearths now. */
	double GetHearthJoules() const;
	/** Joules that came with the hearths of machines when they were added, less what went with those that were removed. */
	double GetHearthJoulesAdded() const { return TotalHearthJoulesAdded; }
	// Over all hearths and stoves:  Fuel + HearthBatch + HearthAdded = Shell + Flue + Hearth.
	// Over everything, cells, lots and hearths:  what they hold + Flue + EnergyVented - Fuel - Recipe
	// changes only by what comes in or goes out some other way.

	uint64 ComputeStateHash() const;
	/** Saves or loads everything, tables included. On a load that fails the system is left empty. NumHeatMachines: so a loaded machine cannot point outside the heat world. */
	bool Serialize(FArchive& Ar, int32 NumHeatMachines);

private:
	struct FJoules;

	/** What follows from the tables: each building's fuels as items. False if they do not fit together. */
	bool SetUpTables();

	// Goods. "There" means in the machine's store if it is linked to one, else in its input buffers.
	double InputCapacity(const FAAProcessMachine& Machine, int32 Item) const;
	double FireboxRoom(const FAAProcessMachine& Machine, int32 Fuel, double Seconds) const;
	double Available(const FAAProcessMachine& Machine, int32 Item) const;
	int32 MissingInput(const FAAProcessMachine& Machine, const FAARecipe& Recipe) const;
	int32 ChooseRecipe(const FAAProcessMachine& Machine) const;
	void StartBatch(FAAProcessMachine& Machine);
	void Keep(FAAProcessMachine& Machine, FAALot& Lot);
	void GiveBack(FAAProcessMachine& Machine, FAALot& Lot, TArray<FAALot>* OutGoods);
	void HandOut(FAAProcessMachine& Machine);
	template <typename FuncType>
	void ForEachLotInMachines(FuncType&& Func) const;

	// One step of one machine.
	void StepPlain(FAAProcessMachine& Machine, double Dt, FAAHeatWorld& Heat, FJoules& Joules);
	void StepStove(FAAProcessMachine& Machine, double Dt, FAAHeatWorld& Heat, FJoules& Joules);
	void StepHearth(FAAProcessMachine& Machine, double Dt, FAAHeatWorld& Heat, FJoules& Joules);
	void Work(FAAProcessMachine& Machine, double Seconds, double Kelvin, double BodyKelvin, FJoules& Joules);
	bool FinishBatch(FAAProcessMachine& Machine, double BodyKelvin, FJoules& Joules);
	double Burn(FAAProcessMachine& Machine, double Joules);

	bool SerializeMachine(FArchive& Ar, FAAProcessMachine& Machine, int32 NumHeatMachines);

	int32 NumComponents = 0;
	FAAItemTable Items;
	FAABuildingTable Buildings;
	FAARecipeTable Recipes;
	TArray<FAAProcessMachine> Machines;
	TArray<FAAStore> Stores;

	double TotalMassIn = 0.0;
	double TotalMassOut = 0.0;
	double TotalMassVented = 0.0;
	double TotalMassBurnt = 0.0;
	double TotalEnergyVented = 0.0;
	double TotalFuelJoules = 0.0;
	double TotalFlueJoules = 0.0;
	double TotalShellJoules = 0.0;
	double TotalRecipeJoules = 0.0;
	double TotalHearthBatchJoules = 0.0;
	double TotalHearthJoulesAdded = 0.0;
	TArray<double> VentedByComponent;
	TArray<double> SmokeByComponent;
	TArray<int64> BatchesByRecipe;

	// Worked out, not saved.
	TArray<TArray<int32>> FuelsOf;  // per building type: item indices, first choice first
	int32 FirstFreeMachine = 0;     // no index below these is free
	int32 FirstFreeStore = 0;
};
