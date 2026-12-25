#pragma once

#include "CoreMinimal.h"
#include "AAMachineMotion.h"
#include "UObject/SoftObjectPath.h"

struct FAAMachineLook;
struct FAASlowLook;

/**
 * The machine models of Content/Machines, which Art/machines builds and git does not keep: each is a folder
 * of meshes and a description, Content/Machines/Json/<name>.json, a plain file.
 *
 * A model's own space: x from 0 to its width, y from 0 to its depth, z = 0 on the floor. Its front looks to
 * +Y. Descriptions are in metres, transforms for meshes in centimetres.
 */

/** What goes through a port. */
enum class EAAMachinePortKind : uint8
{
	Item,  // goods
	Pipe,
	Wire,
	Hand,  // a person: a switch, a lever, a door
	Rope,
};

enum class EAAMachinePortWay : uint8
{
	None,  // a hand's
	In,
	Out,
	Both,
};

/** Where goods, power or a hand meet a machine. */
struct FAAMachinePort
{
	EAAMachinePortKind Kind = EAAMachinePortKind::Item;
	EAAMachinePortWay Way = EAAMachinePortWay::None;
	/** Such as "crushed ore" or "switch". Not for the player. */
	FString Name;
	FVector At = FVector::ZeroVector;
	/** Unit vector out of the machine. */
	FIntVector Facing = FIntVector(0, 1, 0);
};

/** A part that moves: a mesh of its own, modelled about its pivot. */
struct FAAMachinePart
{
	FName Name;
	FSoftObjectPath Mesh;
	FVector Pivot = FVector::ZeroVector;
	FAAMachineMotion Motion;
};

/** One machine model, unturned. */
struct FAAMachineModel
{
	FName Name;
	/** Width (x), depth (y) and height (z) in cells of 1 m. */
	FIntVector Cells = FIntVector(1, 1, 1);
	/** The space its meshes take up as modelled. A lift or a flue may stand a little above the cells. */
	FBox Size = FBox(ForceInit);
	/** What stops a player. */
	TArray<FBox> Collision;
	TArray<FAAMachinePort> Ports;
	TArray<FAAMachinePart> Parts;
	FSoftObjectPath Body;
	/** Icicles, for a machine that is frozen hard; not set if the model has none. Stands where the body stands. */
	FSoftObjectPath Ice;
	/** They hang above this much frost. Their material lets them grow from here to 1. */
	double IceAbove = 0.7;
	/** Where the light of its fire comes out, just before the machine at its fire door or between two of them, and which way it shines. */
	FVector Fire = FVector::ZeroVector;
	FVector FireWay = FVector::ZeroVector;
	bool bHasFire = false;

	bool HasIce() const { return Ice.IsValid(); }
	/** All its meshes: the body, the moving parts, the ice. */
	TArray<FSoftObjectPath> GetMeshPaths() const
	{
		TArray<FSoftObjectPath> Paths = { Body };
		for (const FAAMachinePart& Part : Parts)
		{
			Paths.Add(Part.Mesh);
		}
		if (HasIce())
		{
			Paths.Add(Ice);
		}
		return Paths;
	}
	/** Whether icicles hang at this much frost. */
	bool ShowsIce(double Frost) const { return HasIce() && Frost > IceAbove; }
};

/** One mesh of a placed machine and where it stands in the world, in centimetres. */
struct FAAMachineMesh
{
	FSoftObjectPath Mesh;
	FTransform Transform;
};

/**
 * Turning machines. A quarter turn is a yaw of +90 degrees, as the build tool turns pieces: +X goes to +Y and
 * +Y to -X. The machine keeps its place on the grid: its origin is the lowest corner of the cells it fills
 * once it is turned. A machine of 2 x 3 cells fills 3 x 2 after one turn. Any number of turns may be given.
 *
 * Lift is how far above the level of its origin a machine stands, in metres: a foundation's top is a little
 * higher than the ground.
 */
namespace AAMachine
{
	constexpr double CellCm = 100.0;

	/** The cells a turned machine fills. */
	ABOVEAMBIENT_API FIntVector TurnedCells(const FIntVector& Cells, uint8 QuarterTurns);

	/** From the unturned machine to the turned one, both measured from their own lowest corners. */
	ABOVEAMBIENT_API FVector TurnPoint(const FVector& Point, const FIntVector& Cells, uint8 QuarterTurns);
	ABOVEAMBIENT_API FVector TurnDirection(const FVector& Direction, uint8 QuarterTurns);
	ABOVEAMBIENT_API FIntVector TurnDirection(const FIntVector& Direction, uint8 QuarterTurns);
	/** One cell of the machine, by its lowest corner. */
	ABOVEAMBIENT_API FIntVector TurnCell(const FIntVector& Cell, const FIntVector& Cells, uint8 QuarterTurns);
	ABOVEAMBIENT_API FBox TurnBox(const FBox& Box, const FIntVector& Cells, uint8 QuarterTurns);
	ABOVEAMBIENT_API FAAMachinePort TurnPort(const FAAMachinePort& Port, const FIntVector& Cells, uint8 QuarterTurns);

	/** The same turn as a transform for meshes: from the model's own space, in centimetres, to the world. */
	ABOVEAMBIENT_API FTransform MachineTransform(const FIntVector& Origin, const FIntVector& Cells, uint8 QuarterTurns, double Lift = 0.0);

	/** Where a moving part stands in the model's own space, in centimetres. See AAMachineMotion::PoseInMachine. */
	ABOVEAMBIENT_API FTransform PartTransform(const FAAMachinePart& Part, double RunSeconds, double Run, double Level);
	/** The same for the frame before, for the motion blur of a part that goes round. See AAMachineMotion::PoseBefore. */
	ABOVEAMBIENT_API FTransform PartTransformBefore(const FAAMachinePart& Part, double RunSecondsBefore, double RunSeconds);

	/** The collision boxes of a placed machine, in metres on the world's grid. */
	ABOVEAMBIENT_API void GetBoxes(const FAAMachineModel& Model, const FIntVector& Origin, uint8 QuarterTurns, TArray<FBox>& OutBoxes, double Lift = 0.0);

	/** The ports of a placed machine, in metres on the world's grid. */
	ABOVEAMBIENT_API void GetPorts(const FAAMachineModel& Model, const FIntVector& Origin, uint8 QuarterTurns, TArray<FAAMachinePort>& OutPorts, double Lift = 0.0);

	/** Body and parts of a placed machine that stands still, for a preview. No ice. */
	ABOVEAMBIENT_API void GetMeshes(const FAAMachineModel& Model, const FIntVector& Origin, uint8 QuarterTurns, TArray<FAAMachineMesh>& OutMeshes, double Lift = 0.0);
}

/**
 * How a machine shows what the sim says about it. Pure functions. Seconds of frost are seconds of sim time;
 * seconds of running up are seconds of the frame, because they are only for the eye.
 */
namespace AAFrost
{
	// PLACEHOLDER numbers, from spec 004, B2.
	constexpr double BeginsCelsius = -2.0;
	constexpr double FullCelsius = -12.0;
	/** The fastest it may come and go. */
	constexpr double SecondsToFreeze = 90.0;
	constexpr double SecondsToThaw = 30.0;
	constexpr double GlowBeginsCelsius = 450.0;
	constexpr double GlowFullCelsius = 1200.0;
	/** The heat number at which one begins to see a glow: M_Machine leaves its coals dark below that. */
	constexpr double GlowShowsFrom = 0.35;
	/** The heat number of a machine whose fire burns as high as it can, even if its hearth is still cold or, as in a stove, none that the sim knows. */
	constexpr double FullFireGlow = 0.8;
	/** The smallest fire beside a full one: whoever stands before a machine sees that a fire burns in it. */
	constexpr double SmallestFlame = 0.7;
	/** How long that glow takes to come and to go. */
	constexpr double SecondsToLight = 10.0;
	constexpr double SecondsToDieDown = 20.0;
	/** How long a machine takes to come up to speed and to run down. */
	constexpr double SecondsToRunUp = 2.0;
	constexpr double SecondsToRunDown = 3.0;

	/** The frost, 0 to 1, a machine gets if its body stays at this temperature. */
	ABOVEAMBIENT_API double Target(double BodyCelsius);
	/** The frost after SimSeconds at this body temperature. A very long time gives the target itself. */
	ABOVEAMBIENT_API double Step(double Frost, double BodyCelsius, double SimSeconds);
	/** The heat number, 0 to 1, of a hearth. */
	ABOVEAMBIENT_API double Glow(double HearthCelsius);
	/** How high a fire stands, 0 (out) to 1, that burns at this share of its most. */
	ABOVEAMBIENT_API double Flame(double Share);
	/** Its height after SimSeconds on its way to Target. */
	ABOVEAMBIENT_API double StepFire(double Fire, double Target, double SimSeconds);
	/** Frost and fire of a machine after SimSeconds in which the sim says this about it. A very long time brings both to their end at once. */
	ABOVEAMBIENT_API void StepLook(FAASlowLook& Slow, const FAAMachineLook& Look, double SimSeconds);
	/** The heat number of a fire of this height. */
	ABOVEAMBIENT_API double FireGlow(double Fire);
	/** How much of its full light a machine with this heat number throws around it, 0 to 1: none while no glow is seen in it. */
	ABOVEAMBIENT_API double Shine(double Heat);
	/** The run number after Seconds on its way to Target, both 0 (stands) to 1 (full speed). */
	ABOVEAMBIENT_API double StepRun(double Run, double Target, double Seconds);
	/** How long a machine has run when it is new, in seconds: another number for each, so that a row of them is out of step. */
	ABOVEAMBIENT_API double StartRunSeconds(int32 PieceId);
}

/** Reads the descriptions. */
class ABOVEAMBIENT_API FAAMachineModels
{
public:
	/** The models of this game, read from Content/Machines at the first call. Game thread only. */
	static const FAAMachineModels& Get();

	/** The models the game needs: stove, bloomery, crusher, kiln, press, assembler, bin, crate. */
	static TConstArrayView<FName> Names();
	/** Content/Machines/Json, which is a plain folder in a packaged game too. */
	static FString DefaultFolder();

	/**
	 * Reads the description of every model in Names from Folder. A file that is missing or bad, or that names
	 * a mesh which is not in Content/Machines, becomes a problem in GetProblems() and leaves its model out.
	 * Without bMeshesMustExist nobody looks for the meshes: for tests.
	 */
	void Load(const FString& Folder, bool bMeshesMustExist);

	/** True if every model is there. If not, the caller draws its gray boxes instead. */
	bool IsAvailable() const { return Models.Num() == Names().Num(); }
	/** A model by its name, or null. */
	const FAAMachineModel* Find(FName Name) const;
	const TArray<FString>& GetProblems() const { return Problems; }

	/** One line for the player when models are missing: that they are, and what builds them. Empty if all are there. */
	FText GetMissingText() const;

	/** Reads one description. False with a reason in OutError if anything in it is missing or makes no sense. */
	static bool Parse(FName Name, const FString& Text, bool bMeshesMustExist, FAAMachineModel& OutModel, FString& OutError);

	/** Puts a model in by hand. For tests that must run without Content/Machines. */
	void Add(const FAAMachineModel& Model) { Models.Add(Model.Name, Model); }

private:
	TMap<FName, FAAMachineModel> Models;
	TArray<FString> Problems;
};
