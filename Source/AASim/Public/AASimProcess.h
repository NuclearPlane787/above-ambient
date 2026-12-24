#pragma once

#include "CoreMinimal.h"
#include "AASimHeat.h"
#include "AASimLot.h"

class FArchive;

// Items, recipes and process machines (spec 003a, stage E). Everything the data files hold is
// PLACEHOLDER content: which items and recipes the game has, and every number, come later.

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

/** A kind of process building: one entry under "types" in Data/machines.json. */
struct FAABuildingType
{
	FString Name;
	FAAMachineThresholds Thresholds;
	/**
	 * Heat the building gives all the time it is switched on, batch or no batch, in watts:
	 * a firebox, a motor. PLACEHOLDER: it stands in for fuel and power, which are not
	 * simulated yet, and is how a kiln comes up to its working temperature.
	 */
	double IdleWatts = 0.0;
	/** Each input buffer holds this many batches of its input, and each output buffer this many of its output. */
	int32 BufferBatches = 4;
};

/** The kinds of process building. Loaded from Data/machines.json. */
class AASIM_API FAABuildingTable
{
public:
	bool LoadFromJsonString(const FString& Json, FString& OutError);
	bool LoadFromFile(const FString& Path, FString& OutError);
	/** Loads <project>/Data/machines.json. */
	bool LoadDefault(FString& OutError);

	int32 Add(const FAABuildingType& Type);
	int32 Find(const TCHAR* Name) const;
	int32 Num() const { return Types.Num(); }
	const FAABuildingType& operator[](int32 Index) const { return Types[Index]; }

	/** The "defaults" of the file: what a type that does not say otherwise gets. */
	FAAMachineThresholds Defaults;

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
	double TMax = 1.0e6;          // ...to here (its own temperature)
	double BatchSeconds = 1.0;    // at full speed
	double HeatJoules = 0.0;      // per batch, divided by the time scale; negative takes heat from the machine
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
	int32 Find(const TCHAR* Name) const;
	int32 Num() const { return Recipes.Num(); }
	const FAARecipe& operator[](int32 Index) const { return Recipes[Index]; }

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
	Running,
	WaitingForInput,  // an input buffer holds less than one batch
	OutsideWindow,    // the machine's temperature is outside the recipe's window
	OutputFull,       // a finished batch does not fit in an output buffer
	Stopped,          // the machine is switched off, tripped or frozen (speed 0)
};

/** A machine that runs a recipe. It owns a machine of the heat world (its box of cells, its speed, its temperature). */
struct FAAProcessMachine
{
	int32 Building = -1;
	int32 Recipe = -1;
	int32 HeatMachine = -1;

	TArray<FAALot> Inputs;   // one per recipe input
	TArray<FAALot> Outputs;  // one per recipe output

	double Progress = 0.0;   // of the batch in hand, 0..1
	EAAProcessState State = EAAProcessState::WaitingForInput;

	int64 Batches = 0;          // finished so far
	double MassIn = 0.0;        // kg taken from the input buffers so far
	double MassOut = 0.0;       // kg put into the output buffers so far
	double MassVented = 0.0;    // kg vented so far
	double HeatJoules = 0.0;    // recipe heat given to the cells so far (negative: taken)
	// Hot charging (stage F): what the lots brought in, less what the products and the vent carried
	// off at the machine's temperature, goes into the machine's cells when a batch finishes.
	double LotHeatJoules = 0.0;    // so far, into the cells (negative: cold lots took heat from the machine)
	double EnergyVented = 0.0;     // joules the vented gas carried off so far
};

/**
 * The process machines of a world. Plain data; advanced only by Step.
 *
 * A machine runs batches while its inputs are there, its temperature is in the recipe's window and
 * there is room for the outputs. A batch takes BatchSeconds at full speed; the machine's speed
 * factor (hot x cold, from the heat world) slows it, and the recipe's heat goes into the machine's
 * cells in step with progress. When a batch finishes, the inputs are used up, the reactions run,
 * the outputs go to the output buffers and the vent's share is booked.
 */
class AASIM_API FAAProcessSystem
{
public:
	/** Takes copies of the tables. False (and the system stays empty) if a recipe does not fit them. */
	bool Init(const FAAComponentTable& Components, const FAAItemTable& InItems, const FAABuildingTable& InBuildings, const FAARecipeTable& InRecipes);
	bool IsInitialized() const { return NumComponents > 0; }
	void Reset();

	const FAAItemTable& GetItems() const { return Items; }
	const FAABuildingTable& GetBuildings() const { return Buildings; }
	const FAARecipeTable& GetRecipes() const { return Recipes; }

	/**
	 * Adds a machine of the recipe's building type on a box of cells, and its machine in the heat
	 * world (thresholds and idle heat from the building type). Returns its index, or -1 if refused.
	 */
	int32 AddMachine(FAAHeatWorld& Heat, int32 Recipe, const FAACellBox& Box, int32 BodyMaterial = -1);
	int32 NumMachines() const { return Machines.Num(); }
	const FAAProcessMachine& GetMachine(int32 Index) const { return Machines[Index]; }

	/**
	 * Offers a lot to a machine. If its item is one of the recipe's inputs, as much as fits in that
	 * input buffer is taken out of Lot (the rest stays in it). Returns the quantity taken.
	 */
	double OfferInput(int32 Machine, FAALot& Lot);
	/** How much more of an item the machine would take now (0 if it is not one of its inputs). */
	double GetInputRoom(int32 Machine, int32 Item) const;
	/** Takes up to Quantity out of an output buffer. */
	FAALot TakeOutput(int32 Machine, int32 OutputIndex, double Quantity);

	/** One step of every machine. Call after the heat world's step, with the same Dt. */
	void Step(float Dt, FAAHeatWorld& Heat);

	// ---- Books, kg, over all machines since Init ----
	double GetMassIn() const { return TotalMassIn; }
	double GetMassOut() const { return TotalMassOut; }
	double GetMassVented() const { return TotalMassVented; }
	/** kg of one component vented so far. */
	double GetVented(int32 Component) const { return VentedByComponent.IsValidIndex(Component) ? VentedByComponent[Component] : 0.0; }
	/** kg held in all input and output buffers now. */
	double GetMassInBuffers() const;
	/** Joules of heat held by the lots in all input and output buffers now. */
	double GetEnergyInBuffers() const;
	/** Joules the vented gas of all machines carried off since Init. */
	double GetEnergyVented() const { return TotalEnergyVented; }

	uint64 ComputeStateHash() const;
	/** Saves or loads everything, tables included. On a load that fails the system is left empty. NumHeatMachines: so a loaded machine cannot point outside the heat world. */
	bool Serialize(FArchive& Ar, int32 NumHeatMachines);

private:
	double InputCapacity(const FAAProcessMachine& Machine, int32 InputIndex) const;
	double OutputCapacity(const FAAProcessMachine& Machine, int32 OutputIndex) const;
	bool FinishBatch(FAAProcessMachine& Machine, FAAHeatWorld& Heat);

	int32 NumComponents = 0;
	FAAItemTable Items;
	FAABuildingTable Buildings;
	FAARecipeTable Recipes;
	TArray<FAAProcessMachine> Machines;

	double TotalMassIn = 0.0;
	double TotalMassOut = 0.0;
	double TotalMassVented = 0.0;
	double TotalEnergyVented = 0.0;
	TArray<double> VentedByComponent;
};
