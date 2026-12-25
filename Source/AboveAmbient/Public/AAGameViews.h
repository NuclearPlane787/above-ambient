#pragma once

#include "CoreMinimal.h"
#include "AABuildTypes.h"
#include "AAGoods.h"

/**
 * What the game may know about the simulation, as plain structs with no sim types: the heat bridge
 * (AAHeatBridgeSubsystem) fills them in, everything else reads them. Temperatures are in degrees
 * Celsius, heat in kilowatts on the game's clock, goods in kg or pieces.
 */

/** What a machine is doing, or why it does nothing. */
enum class EAAWork : uint8
{
	Working,          // a batch is in hand and moves on, perhaps slowly: see Speed
	WaitingForGoods,  // its recipe's goods are not in the store: see Missing
	NoFuel,           // it has something to do (or, a stove, is switched on) and nothing to burn
	HeatingUp,        // it burns, but its hearth is not hot enough yet
	TooCold,          // stopped by the cold, until it feels RestartColdCelsius
	TooHot,           // stopped by the heat, until it feels RestartHotCelsius
	NoStore,          // no store within reach
	NoRecipe,         // nothing chosen
	Off,              // switched off by the player
};

/** One recipe as the player sees it. */
struct FAARecipeView
{
	FName Id;                // its name in Data/recipes.json
	FText Name;              // "Plates and rods"
	FAAGoods In;             // for one batch
	FAAGoods Out;
	double BatchSeconds = 0.0;  // real seconds at full speed and normal game speed
	double HeatKilowatts = 0.0; // what a batch gives while it goes on; negative: what it takes
	double LowCelsius = 0.0, HighCelsius = 0.0;  // the hearth it needs; both 0 for a machine without one
};

/** Between which temperatures of the air a kind of machine works, from Data/machines.json. */
struct FAALimitsView
{
	bool bAny = false;                                    // false: no cold and no heat stops it
	double SlowColdCelsius = 0.0, StopColdCelsius = 0.0;  // below the first it is slower, at the second it stops
	double SlowHotCelsius = 0.0, StopHotCelsius = 0.0;    // the same above
};

/** What the fire of a kind of machine is like, from Data/machines.json and Data/items.json. */
struct FAAFireView
{
	struct FFuel
	{
		FName Item;
		double MegajoulesPerKg = 0.0;           // on the game's clock, as the kilowatts are
	};
	TArray<FFuel> Fuels;                      // first choice first; none: this kind of machine has no fire
	double MostKilowatts = 0.0;               // of a full fire, with what goes up the flue
	double FlueShare = 0.0;                   // of that, up the flue
	double HearthKilojoulesPerKelvin = 0.0;   // what the hearth holds; 0: there is none, as in a stove
	double ShellKilowattsPerKelvin = 0.0;     // from the hearth to the machine round it
};

struct FAAMachineView
{
	int32 PieceId = 0;
	EAAPieceType Type = EAAPieceType::Stove;

	EAAWork Work = EAAWork::NoRecipe;
	FName Recipe;                 // the batch in hand; none if there is none
	TArray<FName> Recipes;        // what it was told to make, first choice first
	double Progress = 0.0;        // of the batch in hand, 0 to 1
	double Speed = 1.0;           // 0 to 1, from the temperature it feels; 1 for a stove, kiln or bloomery
	bool bHasWork = false;        // a batch in hand, or the goods for one in the store: what the night's test asks
	FAAGoods Missing;             // WaitingForGoods: what its first recipe still needs
	TArray<FName> WouldBurn;      // NoFuel: what it burns, first choice first; only what one can have in the game as it is

	// What it feels: the air that touches it.
	double FeltCelsius = 0.0;
	double BodyCelsius = 0.0;     // its own cells, for frost and the visor
	bool bHasLimits = false;      // false for a stove, kiln or bloomery: no cold or heat stops them
	double SlowColdCelsius = 0.0, StopColdCelsius = 0.0, RestartColdCelsius = 0.0;
	double SlowHotCelsius = 0.0, StopHotCelsius = 0.0, RestartHotCelsius = 0.0;

	// Its fire, for a stove, kiln or bloomery.
	bool bBurnsFuel = false;
	bool bHasHearth = false;
	double HearthCelsius = 0.0;
	double WindowLowCelsius = 0.0, WindowHighCelsius = 0.0;  // of the recipe in hand or first in the list
	double FireKilowatts = 0.0;
	double FlueKilowatts = 0.0;
	FAAGoods Fuel;                // what it can burn, in its store
	double FuelKgPerMinute = 0.0; // burning now, per real minute

	double RoomKilowatts = 0.0;   // what it gives to the air round it now
	bool bInRoom = false;         // that air is a room's; false in the open and under a roof that is not closed in
	int32 StorePieceId = 0;       // 0: no store within reach
	FAAGoods Inside;              // held in the machine: inputs of the batch in hand, remainders
	int64 BatchesDone = 0;
	bool bOn = true;
};

/** What the picture of a machine or a store goes by: asked for after every step of the sim. */
struct FAAMachineLook
{
	double Speed = 0.0;          // 0 to 1; 0 while it does nothing
	double BodyCelsius = 0.0;    // its own cells; for a store the air where it stands
	double HearthCelsius = 0.0;  // of a kiln or a bloomery; 0 for one without a hearth
	double Fire = 0.0;           // how much of its full fire burns, 0 to 1; a batch that keeps itself hot, as timber does on its way to charcoal, burns too
	double Fill = 0.0;           // a store: how full it looks, 0 to 1
};

/** A room with a door to the outdoors that stands open. */
struct FAAOpenRoomView
{
	int32 Room = -1;               // the sim's number of the room, -1 for none; changes when pieces change
	double Celsius = 0.0;          // its mean
	double AirPerSecond = 0.0;     // m3/s of outdoor air that comes in, by its vents too, and of its own that goes out for it
	double Metres = 0.0;           // from the place that was asked about to its nearest side
};

/**
 * What of a machine's looks takes its time in the sim (AAFrost::StepLook). It goes by what was there before, so a
 * saved game holds it. Running up and filling take a few seconds of the frame's time, only for the eye: no save needs them.
 */
struct FAASlowLook
{
	double Frost = 0.0;          // how much of it lies on the machine, 0 to 1
	double Fire = 0.0;           // how high its fire stands, 0 to 1: a while after it is lit, and when it goes out
};

/** The air around a place. */
struct FAARoomView
{
	enum class EKind : uint8
	{
		Outdoors,   // open sky
		UnderRoof,  // walls or a roof round it, but not closed in: see WayOut. A yard with no roof is one too
		Room,
	};
	EKind Kind = EKind::Outdoors;
	int32 Room = -1;               // the sim's number of the room; changes when pieces change
	double Celsius = 0.0;          // mean of the room, or the outdoor air
	double AirCubicMetres = 0.0;

	// Where the heat goes, kW. Positive: into the room.
	double FromMachines = 0.0;
	double ThroughWalls = 0.0;     // walls and roof
	double ThroughFloor = 0.0;
	double ThroughOpenings = 0.0;  // doors and vents: air that comes and goes
	double AirPerSecond = 0.0;     // m3/s of outdoor air
	int32 Openings = 0;
	int32 OpeningsOpen = 0;
	bool bNoDraught = false;       // some are open, but lie flat at one height, as a roof vent alone does: no air passes them

	/** UnderRoof: grid cells from here to the open air, and the middle of the gap they leave through (grid metres). */
	TArray<FIntVector> WayOut;
	FVector Gap = FVector::ZeroVector;

	/**
	 * Outdoors and UnderRoof: of the warm rooms with a door that stands open the one that loses the most, and how many others do. The
	 * bridge leaves this empty; AAPanels::FRoomWatch, which remembers what it said before, fills it in.
	 */
	FAAOpenRoomView OpenRoom;
	int32 OtherOpenRooms = 0;
};
