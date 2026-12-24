#include "AATestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AABuildSubsystem.h"
#include "AAHeatBridgeSubsystem.h"
#include "AAMachineModels.h"
#include "AAMachineMotion.h"
#include "AAMachineRenderer.h"
#include "AAPieceRenderer.h"
#include "AASaveSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/HitResult.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Math/RandomStream.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshResources.h"

static_assert(AAMachine::CellCm == AABuild::CellCm, "Machines and pieces stand on the same grid");

namespace AAMachineTests
{
	/**
	 * A made-up machine of 2 x 3 x 2 cells with one part for each way of moving. Each part is one of a real
	 * model, as Art/machines exported it: the bloomery's blower wheel, the assembler's jib, the blast furnace's
	 * bell beam, the press's ram and wheel, the bin's lift, the blast furnace's moulds, the generator's piston
	 * and rod, the bin's contents, the bloomery's pressure needle, the ore behind the bin's gate, a belt.
	 */
	const TCHAR* AllKindsText = TEXT(R"json({
 "id": "all", "cells": [2, 3, 2], "body": "all", "size": [[0.01, 1.99], [0.02, 2.98], [0, 2.4]],
 "ports": [
  {"kind": "item", "name": "ore", "at": [0.5, 0.0, 0.5], "facing": "-y", "way": "in"},
  {"kind": "item", "name": "crushed ore", "at": [0.5, 3.0, 0.5], "facing": "+y", "way": "out"},
  {"kind": "wire", "name": "motor", "at": [1.74, 2.66, 1.702], "facing": "+z", "way": "in"},
  {"kind": "hand", "name": "switch", "at": [2.0, 2.77, 1.1], "facing": "+x"}
 ],
 "ice": {"mesh": "all__ice", "icicles": 51, "triangles": 1020, "from": 0.7, "to": 1.0},
 "moving": [
  {"name": "turn", "mesh": "all__turn", "pivot": [0.245, 1.055, 0.6], "axis": [0, -1.0, 0], "motion": {"kind": "turn", "per_minute": 200}},
  {"name": "swing", "mesh": "all__swing", "pivot": [0.36, 1.205, 0], "axis": [0, 0, 1.0], "motion": {"kind": "swing", "degrees": 30, "per_minute": 4}},
  {"name": "rock", "mesh": "all__rock", "pivot": [2.5, 6.6, 11.95], "axis": [1.0, 0, 0], "motion": {"kind": "rock", "degrees": 7.181, "per_minute": 2}},
  {"name": "slide", "mesh": "all__slide", "pivot": [1.0, 1.0, 1.13], "axis": [0, 0, -1.0], "motion": {"kind": "slide", "metres": 0.22, "per_minute": 12}},
  {"name": "screw", "mesh": "all__screw", "pivot": [1.0, 1.0, 2.385], "axis": [0, 0, -1.0], "motion": {"kind": "screw", "metres": 0.22, "degrees": -400.0, "per_minute": 12}},
  {"name": "loop", "mesh": "all__loop", "pivot": [0.5, 0.388, 0.205], "axis": [0, 0, 1.0], "motion": {"kind": "loop", "metres": 0.2765, "per_minute": 108.5}},
  {"name": "loop_round", "mesh": "all__loop_round", "pivot": [1.38, 7.5, 0.66], "axis": [0, 1.0, 0], "motion": {"kind": "loop", "metres": 0, "per_minute": 15, "degrees": -45}},
  {"name": "crank_slide", "mesh": "all__crank_slide", "pivot": [1.3, 1.185, 0.8], "axis": [0, -1.0, 0], "motion": {"kind": "crank_slide", "radius": 0.155, "rod": 0.6, "per_minute": 72}},
  {"name": "crank_rod", "mesh": "all__crank_rod", "pivot": [1.3, 1.785, 0.8], "axis": [-1.0, 0, 0], "motion": {"kind": "crank_rod", "radius": 0.155, "rod": 0.6, "per_minute": 72, "along": [0.0, -1.0, 0.0]}},
  {"name": "level", "mesh": "all__level", "pivot": [1.125, 1.24, 1.835], "axis": [0, 0, 1.0], "motion": {"kind": "level", "metres": 0.6}},
  {"name": "set", "mesh": "all__set", "pivot": [0.641, 1.4546, 1.6015], "axis": [0.612606, -0.7841, -0.099504], "motion": {"kind": "set", "low": 0, "high": -270, "run": 0.6}},
  {"name": "shift", "mesh": "all__shift", "pivot": [1.5, 1.782, 1.06], "axis": [0, 0.930416, -0.366506], "motion": {"kind": "shift", "low": 0, "high": 0.213, "run": 1}},
  {"name": "run", "mesh": "all__run", "pivot": [0.5, 0.5, 0.5], "axis": [0, 0, -1.0], "motion": {"kind": "run"}}
 ],
 "collision": [[[0, 0, 0], [2, 3, 1.9]], [[0.1, 0.54, 1.9], [0.83, 1.46, 2.56]]]
})json");

	bool ParseAllKinds(FAAMachineModel& OutModel, FString& OutError)
	{
		return FAAMachineModels::Parse(TEXT("all"), AllKindsText, /*bMeshesMustExist*/ false, OutModel, OutError);
	}

	const FAAMachinePart* FindPart(const FAAMachineModel& Model, FName Name)
	{
		return Model.Parts.FindByPredicate([Name](const FAAMachinePart& Part) { return Part.Name == Name; });
	}

	/** Where pose() of Art/machines/kit/motion.py puts the points (0, 0, 0), (1, 0, 0) and (0, 1, 0) at time T. */
	struct FAAPoseRow
	{
		const TCHAR* Part;
		double T;
		double Points[9];
	};

	// Made once by motion.py itself, run in Blender 5.2, from the parts above. Metres, about the pivot.
	const FAAPoseRow PoseRows[] = {
		{ TEXT("turn"), 0.10, { 0.000000, 0.000000, 0.000000, 0.809017, 0.000000, 0.587785, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("turn"), 0.34, { 0.000000, 0.000000, 0.000000, -0.535827, 0.000000, 0.844328, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("turn"), 0.75, { 0.000000, 0.000000, 0.000000, 0.000000, 0.000000, -1.000000, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("turn"), 2.60, { 0.000000, 0.000000, 0.000000, -0.809017, 0.000000, -0.587785, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("swing"), 0.10, { 0.000000, 0.000000, 0.000000, 0.953013, 0.302928, 0.000000, -0.302928, 0.953013, 0.000000 } },
		{ TEXT("swing"), 0.34, { 0.000000, 0.000000, 0.000000, 0.903860, 0.427829, 0.000000, -0.427829, 0.903860, 0.000000 } },
		{ TEXT("swing"), 0.75, { 0.000000, 0.000000, 0.000000, 0.866025, -0.500000, 0.000000, 0.500000, 0.866025, 0.000000 } },
		{ TEXT("swing"), 2.60, { 0.000000, 0.000000, 0.000000, 0.953013, -0.302928, 0.000000, 0.302928, 0.953013, 0.000000 } },
		{ TEXT("rock"), 0.10, { 0.000000, 0.000000, 0.000000, 1.000000, 0.000000, 0.000000, 0.000000, 0.999928, 0.011968 } },
		{ TEXT("rock"), 0.34, { 0.000000, 0.000000, 0.000000, 1.000000, 0.000000, 0.000000, 0.000000, 0.995372, 0.096096 } },
		{ TEXT("rock"), 0.75, { 0.000000, 0.000000, 0.000000, 1.000000, 0.000000, 0.000000, 0.000000, 0.998037, 0.062625 } },
		{ TEXT("rock"), 2.60, { 0.000000, 0.000000, 0.000000, 1.000000, 0.000000, 0.000000, 0.000000, 0.993581, 0.113121 } },
		{ TEXT("slide"), 0.10, { 0.000000, 0.000000, -0.021008, 1.000000, 0.000000, -0.021008, 0.000000, 1.000000, -0.021008 } },
		{ TEXT("slide"), 0.34, { 0.000000, 0.000000, -0.168941, 1.000000, 0.000000, -0.168941, 0.000000, 1.000000, -0.168941 } },
		{ TEXT("slide"), 0.75, { 0.000000, 0.000000, -0.110000, 1.000000, 0.000000, -0.110000, 0.000000, 1.000000, -0.110000 } },
		{ TEXT("slide"), 2.60, { 0.000000, 0.000000, -0.198992, 1.000000, 0.000000, -0.198992, 0.000000, 1.000000, -0.198992 } },
		{ TEXT("screw"), 0.10, { 0.000000, 0.000000, -0.021008, 0.785894, 0.618362, -0.021008, -0.618362, 0.785894, -0.021008 } },
		{ TEXT("screw"), 0.34, { 0.000000, 0.000000, -0.168941, 0.604117, -0.796895, -0.168941, 0.796895, 0.604117, -0.168941 } },
		{ TEXT("screw"), 0.75, { 0.000000, 0.000000, -0.110000, -0.939693, -0.342020, -0.110000, 0.342020, -0.939693, -0.110000 } },
		{ TEXT("screw"), 2.60, { 0.000000, 0.000000, -0.198992, 0.999505, 0.031470, -0.198992, -0.031470, 0.999505, -0.198992 } },
		{ TEXT("loop"), 0.10, { 0.000000, 0.000000, 0.027650, 1.000000, 0.000000, 0.027650, 0.000000, 1.000000, 0.027650 } },
		{ TEXT("loop"), 0.34, { 0.000000, 0.000000, 0.094010, 1.000000, 0.000000, 0.094010, 0.000000, 1.000000, 0.094010 } },
		{ TEXT("loop"), 0.75, { 0.000000, 0.000000, 0.207375, 1.000000, 0.000000, 0.207375, 0.000000, 1.000000, 0.207375 } },
		{ TEXT("loop"), 2.60, { 0.000000, 0.000000, 0.165900, 1.000000, 0.000000, 0.165900, 0.000000, 1.000000, 0.165900 } },
		{ TEXT("loop_round"), 0.10, { 0.000000, 0.000000, 0.000000, 0.996917, 0.000000, 0.078459, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("loop_round"), 0.34, { 0.000000, 0.000000, 0.000000, 0.964557, 0.000000, 0.263873, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("loop_round"), 0.75, { 0.000000, 0.000000, 0.000000, 0.831470, 0.000000, 0.555570, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("loop_round"), 2.60, { 0.000000, 0.000000, 0.000000, 0.891007, 0.000000, 0.453990, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("crank_slide"), 0.10, { 0.000000, 0.036560, 0.000000, 1.000000, 0.036560, 0.000000, 0.000000, 1.036560, 0.000000 } },
		{ TEXT("crank_slide"), 0.34, { 0.000000, 0.252500, 0.000000, 1.000000, 0.252500, 0.000000, 0.000000, 1.252500, 0.000000 } },
		{ TEXT("crank_slide"), 0.75, { 0.000000, 0.175366, 0.000000, 1.000000, 0.175366, 0.000000, 0.000000, 1.175367, 0.000000 } },
		{ TEXT("crank_slide"), 2.60, { 0.000000, 0.287355, 0.000000, 1.000000, 0.287355, 0.000000, 0.000000, 1.287355, 0.000000 } },
		{ TEXT("crank_rod"), 0.10, { 0.000000, 0.029602, 0.091107, 1.000000, 0.029602, 0.091107, 0.000000, 1.018007, 0.242951 } },
		{ TEXT("crank_rod"), 0.34, { 0.000000, 0.238053, 0.130871, 1.000000, 0.238053, 0.130871, 0.000000, 1.213976, 0.348989 } },
		{ TEXT("crank_rod"), 0.75, { 0.000000, 0.155000, -0.155000, 1.000000, 0.155000, -0.155000, 0.000000, 1.121056, -0.413333 } },
		{ TEXT("crank_rod"), 2.60, { 0.000000, 0.280398, -0.091107, 1.000000, 0.280398, -0.091107, 0.000000, 1.268802, -0.242951 } },
		{ TEXT("level"), -0.20, { 0.000000, 0.000000, -0.600000, 1.000000, 0.000000, -0.600000, 0.000000, 1.000000, -0.600000 } },
		{ TEXT("level"), 0.34, { 0.000000, 0.000000, -0.396000, 1.000000, 0.000000, -0.396000, 0.000000, 1.000000, -0.396000 } },
		{ TEXT("level"), 1.00, { 0.000000, 0.000000, 0.000000, 1.000000, 0.000000, 0.000000, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("level"), 1.40, { 0.000000, 0.000000, 0.000000, 1.000000, 0.000000, 0.000000, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("set"), 0.00, { 0.000000, 0.000000, 0.000000, 1.000000, 0.000000, 0.000000, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("set"), 0.34, { 0.000000, 0.000000, 0.000000, 0.355663, -0.395978, -0.846585, -0.594887, 0.602714, -0.531832 } },
		{ TEXT("set"), 0.60, { 0.000000, 0.000000, 0.000000, -0.218852, -0.906431, -0.361230, -0.967928, 0.248478, -0.037082 } },
		{ TEXT("set"), 1.00, { 0.000000, 0.000000, 0.000000, 0.375286, -0.579848, 0.723143, -0.380840, 0.614813, 0.690627 } },
		{ TEXT("shift"), 0.00, { 0.000000, 0.000000, 0.000000, 1.000000, 0.000000, 0.000000, 0.000000, 1.000000, 0.000000 } },
		{ TEXT("shift"), 0.34, { 0.000000, 0.067381, -0.026542, 1.000000, 0.067381, -0.026542, 0.000000, 1.067381, -0.026542 } },
		{ TEXT("shift"), 0.60, { 0.000000, 0.118907, -0.046839, 1.000000, 0.118907, -0.046839, 0.000000, 1.118907, -0.046839 } },
		{ TEXT("shift"), 1.00, { 0.000000, 0.198179, -0.078066, 1.000000, 0.198179, -0.078066, 0.000000, 1.198179, -0.078066 } },
		{ TEXT("run"), 0.34, { 0.000000, 0.000000, 0.000000, 1.000000, 0.000000, 0.000000, 0.000000, 1.000000, 0.000000 } },
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineDescriptionsTest, "AboveAmbient.Machines.Descriptions", AATests::Flags)
bool FAAMachineDescriptionsTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;

	// The made-up machine, read by hand here.
	FAAMachineModel Model;
	FString Error;
	if (!TestTrue(TEXT("the made-up machine is read"), ParseAllKinds(Model, Error)))
	{
		AddError(Error);
		return false;
	}
	TestTrue(TEXT("cells"), Model.Cells == FIntVector(2, 3, 2));
	TestTrue(TEXT("size"), Model.Size.Min.Equals(FVector(0.01, 0.02, 0.0)) && Model.Size.Max.Equals(FVector(1.99, 2.98, 2.4)));
	TestEqual(TEXT("body"), Model.Body.ToString(), FString(TEXT("/Game/Machines/all/all.all")));
	TestTrue(TEXT("ice"), Model.HasIce() && Model.Ice.ToString() == TEXT("/Game/Machines/all/all__ice.all__ice") && Model.IceAbove == 0.7);
	TestFalse(TEXT("no icicles at 0.7"), Model.ShowsIce(0.7));
	TestTrue(TEXT("icicles above it"), Model.ShowsIce(0.7001));
	TestFalse(TEXT("a switch is no fire door"), Model.bHasFire);
	TestEqual(TEXT("collision boxes"), Model.Collision.Num(), 2);
	TestTrue(TEXT("second box"), Model.Collision[1].Min.Equals(FVector(0.1, 0.54, 1.9)) && Model.Collision[1].Max.Equals(FVector(0.83, 1.46, 2.56)));
	TestEqual(TEXT("ports"), Model.Ports.Num(), 4);
	TestTrue(TEXT("ore goes in at the back"), Model.Ports[0].Kind == EAAMachinePortKind::Item && Model.Ports[0].Way == EAAMachinePortWay::In
		&& Model.Ports[0].Name == TEXT("ore") && Model.Ports[0].At.Equals(FVector(0.5, 0.0, 0.5)) && Model.Ports[0].Facing == FIntVector(0, -1, 0));
	TestTrue(TEXT("the wire comes from above"), Model.Ports[2].Kind == EAAMachinePortKind::Wire && Model.Ports[2].Facing == FIntVector(0, 0, 1));
	TestTrue(TEXT("a hand goes neither in nor out"), Model.Ports[3].Kind == EAAMachinePortKind::Hand && Model.Ports[3].Way == EAAMachinePortWay::None);
	TestEqual(TEXT("moving parts"), Model.Parts.Num(), 13);
	const FAAMachinePart* Screw = FindPart(Model, TEXT("screw"));
	TestTrue(TEXT("the screw"), Screw && Screw->Motion.Kind == EAAMotionKind::Screw && Screw->Motion.Metres == 0.22 && Screw->Motion.Degrees == -400.0
		&& Screw->Motion.PerMinute == 12.0 && Screw->Motion.Axis.Equals(FVector(0.0, 0.0, -1.0)) && Screw->Pivot.Equals(FVector(1.0, 1.0, 2.385))
		&& Screw->Mesh.ToString() == TEXT("/Game/Machines/all/all__screw.all__screw"));

	// The eight machines of the game, if they are built. Git does not keep them, so a fresh copy has none.
	const FAAMachineModels& Models = FAAMachineModels::Get();
	if (!Models.IsAvailable())
	{
		TestFalse(TEXT("the player is told that the models are missing"), Models.GetMissingText().IsEmpty());
		TestTrue(TEXT("and why is in the list of problems"), Models.GetProblems().Num() > 0);
		for (const FString& Problem : Models.GetProblems())
		{
			AddInfo(Problem);
		}
		AddInfo(TEXT("Content/Machines is not complete: the real models are not checked"));
		return !FPaths::DirectoryExists(FAAMachineModels::DefaultFolder());
	}
	TestTrue(TEXT("nothing to tell the player"), Models.GetMissingText().IsEmpty() && Models.GetProblems().Num() == 0);

	struct FExpected
	{
		const TCHAR* Name;
		FIntVector Cells;
		int32 Boxes;
		int32 Parts;
		int32 Goods;  // ports for goods
		double Fire;  // how high its fire shines, metres; 0 for none
	};
	// From spec 004 and docs/reports/A02-machine-models-2.md.
	const FExpected Expected[] = {
		{ TEXT("stove"), FIntVector(1, 1, 1), 2, 1, 1, 0.52 },
		{ TEXT("bloomery"), FIntVector(2, 2, 3), 3, 8, 3, 0.75 },
		{ TEXT("crusher"), FIntVector(2, 3, 2), 3, 8, 2, 0.0 },
		{ TEXT("kiln"), FIntVector(3, 3, 3), 4, 5, 2, 0.5 },
		{ TEXT("press"), FIntVector(2, 2, 3), 2, 5, 3, 0.0 },
		{ TEXT("assembler"), FIntVector(3, 3, 2), 2, 9, 3, 0.0 },
		{ TEXT("bin"), FIntVector(2, 2, 2), 4, 7, 2, 0.0 },
		{ TEXT("crate"), FIntVector(1, 1, 1), 1, 4, 0, 0.0 },
	};
	TestEqual(TEXT("models"), FAAMachineModels::Names().Num(), static_cast<int32>(UE_ARRAY_COUNT(Expected)));
	for (const FExpected& Row : Expected)
	{
		const FAAMachineModel* Real = Models.Find(Row.Name);
		if (!TestNotNull(FString::Printf(TEXT("%s is there"), Row.Name), Real))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s: cells"), Row.Name), Real->Cells == Row.Cells);
		TestEqual(FString::Printf(TEXT("%s: collision boxes"), Row.Name), Real->Collision.Num(), Row.Boxes);
		TestEqual(FString::Printf(TEXT("%s: moving parts"), Row.Name), Real->Parts.Num(), Row.Parts);
		TestTrue(FString::Printf(TEXT("%s: its fire"), Row.Name), Real->bHasFire == (Row.Fire > 0.0) && FMath::Abs(Real->Fire.Z - Row.Fire) < 0.01);
		TestTrue(FString::Printf(TEXT("%s: the light of its fire stands before it"), Row.Name), !Real->bHasFire
			|| (Real->Fire.Y > Real->Size.Max.Y + 0.05 && Real->Fire.Y < Real->Size.Max.Y + 0.2 && Real->Fire.X > Real->Size.Min.X && Real->Fire.X < Real->Size.Max.X));
		TestTrue(FString::Printf(TEXT("%s: and shines away from it"), Row.Name), !Real->bHasFire || Real->FireWay.Equals(FVector::YAxisVector));
		// Whether a machine has an edge that icicles hang from, its model says by itself: Art/machines/kit/ice.py.
		TestTrue(FString::Printf(TEXT("%s: icicles above frost 0.7"), Row.Name), !Real->HasIce() || Real->IceAbove == 0.7);
		int32 Goods = 0;
		const FBox Footprint(FVector::ZeroVector, FVector(Real->Cells) + FVector(0.0, 0.0, 1.0));
		for (const FAAMachinePort& Port : Real->Ports)
		{
			Goods += Port.Kind == EAAMachinePortKind::Item ? 1 : 0;
			TestTrue(FString::Printf(TEXT("%s: port %s lies on the machine"), Row.Name, *Port.Name), Footprint.ExpandBy(1.0e-3).IsInsideOrOn(Port.At));
			if (Port.Kind == EAAMachinePortKind::Item)
			{
				// Goods go through a side, in the middle of a cell, half a metre up.
				const FVector Outside = Port.At + FVector(Port.Facing) * 0.5;
				TestTrue(FString::Printf(TEXT("%s: outside port %s lies the next cell"), Row.Name, *Port.Name), !Footprint.IsInside(Outside)
					&& FVector(FMath::Frac(Outside.X), FMath::Frac(Outside.Y), Outside.Z).Equals(FVector(0.5, 0.5, 0.5), 1.0e-3));
			}
		}
		TestEqual(FString::Printf(TEXT("%s: ports for goods"), Row.Name), Goods, Row.Goods);
		for (const FBox& Box : Real->Collision)
		{
			TestTrue(FString::Printf(TEXT("%s: collision stays in the cells"), Row.Name), Footprint.ExpandBy(1.0e-3).IsInsideOrOn(Box.Min) && Footprint.ExpandBy(1.0e-3).IsInsideOrOn(Box.Max));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachinePieceCellsTest, "AboveAmbient.Machines.PiecesFillTheirModelsCells", AATests::Flags)
bool FAAMachinePieceCellsTest::RunTest(const FString& Parameters)
{
	const FAAMachineModels& Models = FAAMachineModels::Get();
	if (!Models.IsAvailable())
	{
		AddInfo(TEXT("Content/Machines is not complete: nothing to check"));
		return true;
	}
	int32 WithModel = 0;
	for (int32 Type = 0; Type < static_cast<int32>(EAAPieceType::Count); ++Type)
	{
		const EAAPieceType PieceType = static_cast<EAAPieceType>(Type);
		const FName Name = AABuild::ModelName(PieceType);
		if (Name.IsNone())
		{
			continue;
		}
		++WithModel;
		const FAAMachineModel* Model = Models.Find(Name);
		if (!TestNotNull(FString::Printf(TEXT("%s has a model"), AABuild::TypeId(PieceType)), Model))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s: as many cells as its model"), AABuild::TypeId(PieceType)), AABuild::MachineCells(PieceType) == Model->Cells);
		for (uint8 Turn = 0; Turn < 4; ++Turn)
		{
			const FIntVector Origin(5, -9, 2);
			const FAAGridBox Cells = AABuild::GetCells(FAAPiece(PieceType, Origin, Turn));
			TestTrue(FString::Printf(TEXT("%s turned %d times: the same cells"), AABuild::TypeId(PieceType), Turn),
				Cells.Min == Origin && Cells.Max == Origin + AAMachine::TurnedCells(Model->Cells, Turn));
		}
	}
	TestTrue(TEXT("some pieces have a model"), WithModel > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineMeshesTest, "AboveAmbient.Machines.MeshesFitTheirDescriptions", AATests::Flags)
bool FAAMachineMeshesTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	const FAAMachineModels& Models = FAAMachineModels::Get();
	if (!Models.IsAvailable())
	{
		AddInfo(TEXT("Content/Machines is not complete: nothing to check"));
		return true;
	}

	double Worst = 0.0;
	int32 Checked = 0;
	for (const FName Name : FAAMachineModels::Names())
	{
		const FAAMachineModel& Model = *Models.Find(Name);
		const UStaticMesh* Body = Cast<UStaticMesh>(Model.Body.TryLoad());
		if (!TestNotNull(FString::Printf(TEXT("%s: body"), *Name.ToString()), Body))
		{
			continue;
		}
		// "size" is of the body with its parts as modelled.
		FBox Whole = Body->GetBoundingBox();
		for (const FAAMachinePart& Part : Model.Parts)
		{
			const UStaticMesh* Mesh = Cast<UStaticMesh>(Part.Mesh.TryLoad());
			if (TestNotNull(FString::Printf(TEXT("%s: %s"), *Name.ToString(), *Part.Name.ToString()), Mesh))
			{
				Whole += Mesh->GetBoundingBox().ShiftBy(Part.Pivot * AAMachine::CellCm);
			}
		}
		TestTrue(FString::Printf(TEXT("%s is as large as its description says: %s"), *Name.ToString(), *Whole.ToString()),
			(Whole.Min / 100.0).Equals(Model.Size.Min, 0.01) && (Whole.Max / 100.0).Equals(Model.Size.Max, 0.01));

		// The export measured where each part is a third of the way through its cycle. Move the corners of the
		// real mesh there with the game's own sums and measure again.
		FString Text;
		TSharedPtr<FJsonObject> Json;
		FFileHelper::LoadFileToString(Text, *FPaths::Combine(FAAMachineModels::DefaultFolder(), Name.ToString() + TEXT(".json")));
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json);
		const TSharedPtr<FJsonObject>* Moved = nullptr;
		const TSharedPtr<FJsonObject>* MovedBoxes = nullptr;
		double T = 0.0;
		if (!TestTrue(FString::Printf(TEXT("%s: measured by the export"), *Name.ToString()), Json.IsValid() && Json->TryGetObjectField(TEXT("moved"), Moved)
			&& (*Moved)->TryGetNumberField(TEXT("t"), T) && (*Moved)->TryGetObjectField(TEXT("boxes"), MovedBoxes)))
		{
			continue;
		}
		for (const FAAMachinePart& Part : Model.Parts)
		{
			const UStaticMesh* Mesh = Cast<UStaticMesh>(Part.Mesh.TryLoad());
			const TArray<TSharedPtr<FJsonValue>>* Axes = nullptr;
			if (Mesh == nullptr || !(*MovedBoxes)->TryGetArrayField(Part.Name.ToString(), Axes) || Axes->Num() != 3)
			{
				AddError(FString::Printf(TEXT("%s: %s was not measured"), *Name.ToString(), *Part.Name.ToString()));
				continue;
			}
			FBox Is(ForceInit);
			const FTransform Pose = AAMachineMotion::Pose(Part.Motion, T);
			const FPositionVertexBuffer& Points = Mesh->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
			for (uint32 Index = 0; Index < Points.GetNumVertices(); ++Index)
			{
				Is += Part.Pivot + Pose.TransformPosition(FVector(Points.VertexPosition(Index)) / 100.0);
			}
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				const TArray<TSharedPtr<FJsonValue>>& Ends = (*Axes)[Axis]->AsArray();
				const double Off = FMath::Max(FMath::Abs(Is.Min[Axis] - Ends[0]->AsNumber()), FMath::Abs(Is.Max[Axis] - Ends[1]->AsNumber()));
				Worst = FMath::Max(Worst, Off);
				if (Off > 0.01)
				{
					AddError(FString::Printf(TEXT("%s: %s is %.1f cm off along %c once it has moved"), *Name.ToString(), *Part.Name.ToString(), Off * 100.0, TEXT("xyz")[Axis]));
				}
			}
			++Checked;
		}
	}
	AddInfo(FString::Printf(TEXT("%d moving parts, at most %.2f cm off"), Checked, Worst * 100.0));
	TestEqual(TEXT("moving parts checked"), Checked, 47);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineBadDescriptionsTest, "AboveAmbient.Machines.BadDescriptionsAreRefused", AATests::Flags)
bool FAAMachineBadDescriptionsTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	const FString Good(AllKindsText);
	FAAMachineModel Model;
	FString Error;

	// What is spoilt, and what the message must say about it.
	struct FBadCase
	{
		const TCHAR* Old;
		const TCHAR* New;
		const TCHAR* Says;
	};
	const FBadCase Cases[] = {
		{ TEXT("{\n \"id\""), TEXT("\n \"id\""), TEXT("not JSON") },
		{ TEXT("\"id\": \"all\""), TEXT("\"id\": \"other\""), TEXT("\"other\"") },
		{ TEXT("\"cells\": [2, 3, 2]"), TEXT("\"cells\": [2, 3]"), TEXT("\"cells\"") },
		{ TEXT("\"cells\": [2, 3, 2]"), TEXT("\"cells\": [2, 0, 2]"), TEXT("\"cells\"") },
		{ TEXT("\"cells\": [2, 3, 2]"), TEXT("\"cells\": [2, 3.5, 2]"), TEXT("\"cells\"") },
		{ TEXT("\"cells\": [2, 3, 2],"), TEXT(""), TEXT("no list \"cells\"") },
		{ TEXT("\"body\": \"all\","), TEXT(""), TEXT("no text \"body\"") },
		{ TEXT("\"body\": \"all\","), TEXT("\"body\": \"../../all\","), TEXT("no name for a mesh") },
		{ TEXT("[[0.01, 1.99], [0.02, 2.98], [0, 2.4]]"), TEXT("[[0.01, 1.99], [0.02, 2.98]]"), TEXT("\"size\"") },
		{ TEXT("\"kind\": \"wire\""), TEXT("\"kind\": \"magic\""), TEXT("\"magic\"") },
		{ TEXT("\"facing\": \"+z\""), TEXT("\"facing\": \"up\""), TEXT("\"up\"") },
		{ TEXT("\"facing\": \"-y\", \"way\": \"in\""), TEXT("\"facing\": \"-y\""), TEXT("port 0 goes neither in nor out") },
		{ TEXT("\"at\": [0.5, 3.0, 0.5]"), TEXT("\"at\": [0.5, \"far\", 0.5]"), TEXT("port 1") },
		{ TEXT("\"kind\": \"rock\""), TEXT("\"kind\": \"wobble\""), TEXT("\"wobble\"") },
		{ TEXT("\"kind\": \"swing\", \"degrees\": 30, "), TEXT("\"kind\": \"swing\", "), TEXT("\"swing\" has no number \"degrees\"") },
		{ TEXT("\"degrees\": 30, \"per_minute\": 4"), TEXT("\"degrees\": 30"), TEXT("\"swing\" has no number \"per_minute\"") },
		{ TEXT("\"axis\": [0, 0.930416, -0.366506]"), TEXT("\"axis\": [0, 0, 0]"), TEXT("no length") },
		{ TEXT("\"rod\": 0.6, \"per_minute\": 72}"), TEXT("\"rod\": 0.1, \"per_minute\": 72}"), TEXT("no longer than its crank") },
		{ TEXT("\"motion\": {\"kind\": \"run\"}"), TEXT("\"movement\": {}"), TEXT("\"run\" has no \"motion\"") },
		{ TEXT("\"ice\": {"), TEXT("\"ice\": 5, \"rice\": {"), TEXT("\"ice\" is no object") },
		{ TEXT("\"mesh\": \"all__ice\", "), TEXT(""), TEXT("\"ice\" has no text \"mesh\"") },
		{ TEXT("\"from\": 0.7, "), TEXT(""), TEXT("\"ice\" has no number \"from\"") },
		{ TEXT("[[0, 0, 0], [2, 3, 1.9]]"), TEXT("[[0, 0, 0], [2, 0, 1.9]]"), TEXT("collision box 0 is empty") },
		{ TEXT("[[0, 0, 0], [2, 3, 1.9]], "), TEXT("[[0, 0, 0]], "), TEXT("collision box 0") },
		{ TEXT("[[[0, 0, 0], [2, 3, 1.9]], [[0.1, 0.54, 1.9], [0.83, 1.46, 2.56]]]"), TEXT("[]"), TEXT("no collision boxes") },
	};
	for (const FBadCase& Case : Cases)
	{
		FString Bad = Good.Replace(TEXT("\r\n"), TEXT("\n"));
		if (!TestEqual(FString::Printf(TEXT("the text holds %s"), Case.Old), Bad.ReplaceInline(Case.Old, Case.New, ESearchCase::CaseSensitive) > 0, true))
		{
			continue;
		}
		TestFalse(FString::Printf(TEXT("refused: %s"), Case.New), FAAMachineModels::Parse(TEXT("all"), Bad, false, Model, Error));
		TestTrue(FString::Printf(TEXT("the message \"%s\" says \"%s\""), *Error, Case.Says), Error.Contains(Case.Says, ESearchCase::CaseSensitive));
	}
	for (const TCHAR* Nonsense : { TEXT(""), TEXT("[]"), TEXT("null"), TEXT("{}"), TEXT("{\"id\": 5}"), TEXT("{\"id\": \"all\", \"cells\": [1, 1, 1], \"body\": \"all\", \"size\": 3}") })
	{
		TestFalse(FString::Printf(TEXT("refused: %s"), Nonsense), FAAMachineModels::Parse(TEXT("all"), Nonsense, false, Model, Error));
		TestFalse(TEXT("with a reason"), Error.IsEmpty());
	}
	// Whatever is cut off a file, reading it ends with a message.
	for (int32 Length = 1; Length < Good.Len() - 1; Length += 37)
	{
		TestFalse(FString::Printf(TEXT("refused: the first %d characters"), Length), FAAMachineModels::Parse(TEXT("all"), Good.Left(Length), false, Model, Error));
	}

	// Its meshes are not there: nobody has made such a machine.
	TestFalse(TEXT("refused: no mesh"), FAAMachineModels::Parse(TEXT("all"), Good, /*bMeshesMustExist*/ true, Model, Error));
	TestTrue(TEXT("and the mesh is named"), Error.Contains(TEXT("/Game/Machines/all/all")));

	// A folder with one missing and one spoilt file: these two are reported, the others are read.
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("AAMachines")));
	TArray<FString> Written;
	for (const FName Name : FAAMachineModels::Names())
	{
		if (Name != TEXT("press"))
		{
			FString Text = Good.Replace(TEXT("\"id\": \"all\""), *FString::Printf(TEXT("\"id\": \"%s\""), *Name.ToString()));
			if (Name == TEXT("kiln"))
			{
				Text.LeftChopInline(200);
			}
			Written.Add(FPaths::Combine(Folder, Name.ToString() + TEXT(".json")));
			TestTrue(TEXT("a test file is written"), FFileHelper::SaveStringToFile(Text, *Written.Last()));
		}
	}
	IFileManager::Get().Delete(*FPaths::Combine(Folder, TEXT("press.json")), false, true, true);
	FAAMachineModels Models;
	Models.Load(Folder, /*bMeshesMustExist*/ false);
	TestFalse(TEXT("not all models are available"), Models.IsAvailable());
	TestEqual(TEXT("problems"), Models.GetProblems().Num(), 2);
	TestTrue(TEXT("the missing file and the spoilt one are named"), Models.GetProblems().ContainsByPredicate([](const FString& P) { return P.Contains(TEXT("press.json: the file is missing")); })
		&& Models.GetProblems().ContainsByPredicate([](const FString& P) { return P.Contains(TEXT("kiln.json: it is not JSON")); }));
	TestTrue(TEXT("the others are there"), Models.Find(TEXT("stove")) != nullptr && Models.Find(TEXT("crate")) != nullptr);
	TestTrue(TEXT("these two are not"), Models.Find(TEXT("press")) == nullptr && Models.Find(TEXT("kiln")) == nullptr);
	TestFalse(TEXT("the player is told"), Models.GetMissingText().IsEmpty());
	for (const FString& File : Written)
	{
		IFileManager::Get().Delete(*File);
	}

	// No folder at all, as in a fresh copy of the project.
	Models.Load(FPaths::Combine(Folder, TEXT("NoSuchFolder")), false);
	TestFalse(TEXT("nothing is available"), Models.IsAvailable());
	TestEqual(TEXT("one problem"), Models.GetProblems().Num(), 1);
	TestTrue(TEXT("no model"), Models.Find(TEXT("stove")) == nullptr);
	TestTrue(TEXT("the player is told what builds them"), Models.GetMissingText().ToString().Contains(TEXT("build.ps1 -Unreal")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineQuarterTurnsTest, "AboveAmbient.Machines.QuarterTurns", AATests::Flags)
bool FAAMachineQuarterTurnsTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	FAAMachineModel Model;
	FString Error;
	if (!TestTrue(TEXT("the made-up machine is read"), ParseAllKinds(Model, Error)))
	{
		return false;
	}

	// Worked out by hand on squared paper: a machine of 2 x 3 cells, with x to the right and y up the page.
	// One quarter turn takes +X to +Y, so what was at the back (y = 0) is at the right end (x = 3).
	struct FTurnCase
	{
		uint8 Turns;
		FIntVector Cells;
		FVector OreAt;
		FIntVector OreFacing;
		FVector CrushedAt;
		FIntVector CrushedFacing;
		FVector SwitchAt;
		FIntVector SwitchFacing;
		FBox Hopper;              // the second collision box
		FIntVector FirstCell;     // where the cell (0, 0, 0) goes
		FIntVector LastCell;      // where the cell (1, 2, 1) goes
	};
	const FTurnCase Cases[] = {
		{ 0, FIntVector(2, 3, 2), FVector(0.5, 0, 0.5), FIntVector(0, -1, 0), FVector(0.5, 3, 0.5), FIntVector(0, 1, 0), FVector(2, 2.77, 1.1), FIntVector(1, 0, 0),
			FBox(FVector(0.1, 0.54, 1.9), FVector(0.83, 1.46, 2.56)), FIntVector(0, 0, 0), FIntVector(1, 2, 1) },
		{ 1, FIntVector(3, 2, 2), FVector(3, 0.5, 0.5), FIntVector(1, 0, 0), FVector(0, 0.5, 0.5), FIntVector(-1, 0, 0), FVector(0.23, 2, 1.1), FIntVector(0, 1, 0),
			FBox(FVector(1.54, 0.1, 1.9), FVector(2.46, 0.83, 2.56)), FIntVector(2, 0, 0), FIntVector(0, 1, 1) },
		{ 2, FIntVector(2, 3, 2), FVector(1.5, 3, 0.5), FIntVector(0, 1, 0), FVector(1.5, 0, 0.5), FIntVector(0, -1, 0), FVector(0, 0.23, 1.1), FIntVector(-1, 0, 0),
			FBox(FVector(1.17, 1.54, 1.9), FVector(1.9, 2.46, 2.56)), FIntVector(1, 2, 0), FIntVector(0, 0, 1) },
		{ 3, FIntVector(3, 2, 2), FVector(0, 1.5, 0.5), FIntVector(-1, 0, 0), FVector(3, 1.5, 0.5), FIntVector(1, 0, 0), FVector(2.77, 0, 1.1), FIntVector(0, -1, 0),
			FBox(FVector(0.54, 1.17, 1.9), FVector(1.46, 1.9, 2.56)), FIntVector(0, 1, 0), FIntVector(2, 0, 1) },
	};
	const FIntVector Origin(-7, 12, 3);
	for (const FTurnCase& Case : Cases)
	{
		const FString Turned = FString::Printf(TEXT("%d quarter turns"), Case.Turns);
		TestTrue(Turned + TEXT(": cells"), AAMachine::TurnedCells(Model.Cells, Case.Turns) == Case.Cells);
		TestTrue(Turned + TEXT(": first cell"), AAMachine::TurnCell(FIntVector(0, 0, 0), Model.Cells, Case.Turns) == Case.FirstCell);
		TestTrue(Turned + TEXT(": last cell"), AAMachine::TurnCell(FIntVector(1, 2, 1), Model.Cells, Case.Turns) == Case.LastCell);

		TArray<FAAMachinePort> Ports;
		AAMachine::GetPorts(Model, Origin, Case.Turns, Ports);
		TestTrue(Turned + TEXT(": ore"), Ports[0].At.Equals(Case.OreAt + FVector(Origin), 1.0e-9) && Ports[0].Facing == Case.OreFacing);
		TestTrue(Turned + TEXT(": crushed ore"), Ports[1].At.Equals(Case.CrushedAt + FVector(Origin), 1.0e-9) && Ports[1].Facing == Case.CrushedFacing);
		TestTrue(Turned + TEXT(": the wire still comes from above"), Ports[2].Facing == FIntVector(0, 0, 1));
		TestTrue(Turned + TEXT(": switch"), Ports[3].At.Equals(Case.SwitchAt + FVector(Origin), 1.0e-9) && Ports[3].Facing == Case.SwitchFacing);

		TArray<FBox> Boxes;
		AAMachine::GetBoxes(Model, Origin, Case.Turns, Boxes);
		TestTrue(Turned + TEXT(": the large box fills the cells"), Boxes[0].Min.Equals(FVector(Origin), 1.0e-9)
			&& Boxes[0].Max.Equals(FVector(Origin) + FVector(Case.Cells.X, Case.Cells.Y, 1.9), 1.0e-9));
		TestTrue(Turned + TEXT(": the hopper"), Boxes[1].Min.Equals(Case.Hopper.Min + FVector(Origin), 1.0e-9) && Boxes[1].Max.Equals(Case.Hopper.Max + FVector(Origin), 1.0e-9));
		TestTrue(Turned + TEXT(": boxes are boxes"), Boxes[0].IsValid && Boxes[1].IsValid);
	}

	// Meshes are turned by a transform, everything else by the functions above: both must agree, for any size.
	FRandomStream Random(20261225);
	for (int32 Round = 0; Round < 200; ++Round)
	{
		const FIntVector Cells(Random.RandRange(1, 5), Random.RandRange(1, 5), Random.RandRange(1, 3));
		const FIntVector At(Random.RandRange(-60, 60), Random.RandRange(-60, 60), Random.RandRange(0, 5));
		const uint8 Turns = static_cast<uint8>(Random.RandRange(0, 11));
		const FVector Point(Random.FRandRange(0.0, Cells.X), Random.FRandRange(0.0, Cells.Y), Random.FRandRange(0.0, Cells.Z));
		const FTransform Whole = AAMachine::MachineTransform(At, Cells, Turns);
		const FVector ByFunction = (FVector(At) + AAMachine::TurnPoint(Point, Cells, Turns)) * 100.0;
		if (!Whole.TransformPosition(Point * 100.0).Equals(ByFunction, 1.0e-6))
		{
			AddError(FString::Printf(TEXT("%s turned %d times: mesh and point part"), *Point.ToString(), Turns));
		}
		if (!Whole.TransformVectorNoScale(FVector(0.6, -0.8, 0.0)).Equals(AAMachine::TurnDirection(FVector(0.6, -0.8, 0.0), Turns), 1.0e-9))
		{
			AddError(FString::Printf(TEXT("turned %d times: mesh and direction part"), Turns));
		}
		// The middle of a cell goes to the middle of the turned cell, inside the turned machine.
		const FIntVector Cell(Random.RandRange(0, Cells.X - 1), Random.RandRange(0, Cells.Y - 1), Random.RandRange(0, Cells.Z - 1));
		const FIntVector TurnedCell = AAMachine::TurnCell(Cell, Cells, Turns);
		const FIntVector TurnedSize = AAMachine::TurnedCells(Cells, Turns);
		if (!AAMachine::TurnPoint(FVector(Cell) + 0.5, Cells, Turns).Equals(FVector(TurnedCell) + 0.5, 1.0e-9)
			|| TurnedCell.X < 0 || TurnedCell.Y < 0 || TurnedCell.X >= TurnedSize.X || TurnedCell.Y >= TurnedSize.Y)
		{
			AddError(FString::Printf(TEXT("turned %d times: cell and point part"), Turns));
		}

		// Four turns, one after the other, are none; and so are four at once.
		FVector P = Point;
		FVector D(0.6, -0.8, 0.1);
		FIntVector C = Cells;
		FIntVector Q = Cell;
		for (int32 Turn = 0; Turn < 4; ++Turn)
		{
			P = AAMachine::TurnPoint(P, C, 1);
			D = AAMachine::TurnDirection(D, 1);
			Q = AAMachine::TurnCell(Q, C, 1);
			C = AAMachine::TurnedCells(C, 1);
		}
		if (!P.Equals(Point, 1.0e-9) || !D.Equals(FVector(0.6, -0.8, 0.1), 1.0e-9) || C != Cells || Q != Cell || !AAMachine::TurnPoint(Point, Cells, 4).Equals(Point, 0.0))
		{
			AddError(TEXT("four turns are not none"));
		}
	}
	TestTrue(TEXT("four turns of a machine are none"), AAMachine::MachineTransform(Origin, Model.Cells, 4).Equals(AAMachine::MachineTransform(Origin, Model.Cells, 0), 0.0));

	// A preview gets the body where the machine stands and each part at its pivot.
	TArray<FAAMachineMesh> Meshes;
	AAMachine::GetMeshes(Model, Origin, 1, Meshes);
	TestEqual(TEXT("a mesh for the body and for each part"), Meshes.Num(), 1 + Model.Parts.Num());
	const int32 Slide = Model.Parts.IndexOfByPredicate([](const FAAMachinePart& Part) { return Part.Name == TEXT("slide"); });
	// Its pivot is at (1, 1, 1.13): turned once in a depth of 3, (2, 1, 1.13).
	TestTrue(TEXT("a part stands at its turned pivot"), Meshes[1 + Slide].Transform.GetLocation().Equals((FVector(Origin) + FVector(2.0, 1.0, 1.13)) * 100.0, 1.0e-6));

	// On a foundation everything stands 5 cm higher, however it is turned.
	for (uint8 Turns = 0; Turns < 4; ++Turns)
	{
		TArray<FBox> Boxes[2];
		TArray<FAAMachinePort> Ports[2];
		TArray<FAAMachineMesh> Shapes[2];
		for (int32 Lifted = 0; Lifted < 2; ++Lifted)
		{
			AAMachine::GetBoxes(Model, Origin, Turns, Boxes[Lifted], Lifted * 0.05);
			AAMachine::GetPorts(Model, Origin, Turns, Ports[Lifted], Lifted * 0.05);
			AAMachine::GetMeshes(Model, Origin, Turns, Shapes[Lifted], Lifted * 0.05);
		}
		bool bRight = true;
		const FVector Up(0.0, 0.0, 0.05);
		for (int32 Index = 0; Index < Boxes[0].Num(); ++Index)
		{
			bRight &= Boxes[1][Index].Min.Equals(Boxes[0][Index].Min + Up, 1.0e-9) && Boxes[1][Index].Max.Equals(Boxes[0][Index].Max + Up, 1.0e-9);
		}
		for (int32 Index = 0; Index < Ports[0].Num(); ++Index)
		{
			bRight &= Ports[1][Index].At.Equals(Ports[0][Index].At + Up, 1.0e-9);
		}
		for (int32 Index = 0; Index < Shapes[0].Num(); ++Index)
		{
			FTransform Should = Shapes[0][Index].Transform;
			Should.AddToTranslation(Up * 100.0);
			bRight &= Shapes[1][Index].Transform.Equals(Should, 1.0e-6);
		}
		TestTrue(FString::Printf(TEXT("%d quarter turns: lifted by 5 cm"), Turns), bRight);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineMotionTest, "AboveAmbient.Machines.PartsMoveAsInTheModels", AATests::Flags)
bool FAAMachineMotionTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	FAAMachineModel Model;
	FString Error;
	if (!TestTrue(TEXT("the made-up machine is read"), ParseAllKinds(Model, Error)))
	{
		return false;
	}

	const FVector Points[3] = { FVector(0.0, 0.0, 0.0), FVector(1.0, 0.0, 0.0), FVector(0.0, 1.0, 0.0) };
	TSet<EAAMotionKind> Seen;
	double Worst = 0.0;
	for (const FAAPoseRow& Row : PoseRows)
	{
		const FAAMachinePart* Part = FindPart(Model, Row.Part);
		if (!TestNotNull(Row.Part, Part))
		{
			continue;
		}
		Seen.Add(Part->Motion.Kind);
		const FTransform Pose = AAMachineMotion::Pose(Part->Motion, Row.T);
		for (int32 Point = 0; Point < 3; ++Point)
		{
			const FVector Should(Row.Points[Point * 3], Row.Points[Point * 3 + 1], Row.Points[Point * 3 + 2]);
			const double Off = (Pose.TransformPosition(Points[Point]) - Should).Size();
			Worst = FMath::Max(Worst, Off);
			if (Off > 5.0e-6)
			{
				AddError(FString::Printf(TEXT("%s at %.2f: point %d is at %s, motion.py puts it at %s"), Row.Part, Row.T, Point, *Pose.TransformPosition(Points[Point]).ToString(), *Should.ToString()));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d poses, at most %.7f m off motion.py"), static_cast<int32>(UE_ARRAY_COUNT(PoseRows)), Worst));
	TestEqual(TEXT("every kind of motion is in the table"), Seen.Num(), static_cast<int32>(EAAMotionKind::Run) + 1);

	for (const FAAMachinePart& Part : Model.Parts)
	{
		const FAAMachineMotion& Motion = Part.Motion;
		const FString Name = Part.Name.ToString();
		if (AAMachineMotion::GoesRound(Motion.Kind))
		{
			TestTrue(Name + TEXT(" starts as modelled"), AAMachineMotion::Pose(Motion, 0.0).Equals(FTransform::Identity, 1.0e-9));
			TestTrue(Name + TEXT(" comes round again"), AAMachineMotion::Pose(Motion, 0.27).Equals(AAMachineMotion::Pose(Motion, 5.27), 1.0e-9));
			// Its place comes from the seconds the machine has run, not from its speed: a machine that stops
			// does not jump, and one that stands keeps its place.
			const FTransform Running = AAMachineMotion::PoseInMachine(Motion, 7.7, 1.0, 0.0);
			TestTrue(Name + TEXT(" goes by the seconds it has run"), Running.Equals(AAMachineMotion::Pose(Motion, 7.7 * Motion.PerMinute / 60.0), 1.0e-9));
			TestTrue(Name + TEXT(" stays where it is when the machine stops"), Running.Equals(AAMachineMotion::PoseInMachine(Motion, 7.7, 0.0, 1.0), 1.0e-9));
		}
		else if (Motion.Kind == EAAMotionKind::Set || Motion.Kind == EAAMotionKind::Shift)
		{
			TestTrue(Name + TEXT(" stands as modelled while the machine is off"), AAMachineMotion::PoseInMachine(Motion, 9.0, 0.0, 0.0).Equals(FTransform::Identity, 1.0e-9));
			TestTrue(Name + TEXT(" stands at its working place while it runs"), AAMachineMotion::PoseInMachine(Motion, 9.0, 1.0, 0.0).Equals(AAMachineMotion::Pose(Motion, Motion.AtWork), 1.0e-9));
			const FTransform Half = AAMachineMotion::PoseInMachine(Motion, 9.0, 0.5, 0.0);
			TestFalse(Name + TEXT(" goes there on the way"), Half.Equals(FTransform::Identity, 1.0e-3) || Half.Equals(AAMachineMotion::Pose(Motion, Motion.AtWork), 1.0e-3));
		}
	}
	const FAAMachinePart* Level = FindPart(Model, TEXT("level"));
	TestTrue(TEXT("a full store is as modelled"), AAMachineMotion::PoseInMachine(Level->Motion, 3.0, 1.0, 1.0).Equals(FTransform::Identity, 1.0e-9));
	TestTrue(TEXT("an empty one has its contents 0.6 m lower"), AAMachineMotion::PoseInMachine(Level->Motion, 3.0, 1.0, 0.0).GetTranslation().Equals(FVector(0.0, 0.0, -0.6), 1.0e-9));

	// The frame before, for the motion blur: a loop that has begun again has gone straight on, by a little.
	for (const FAAMachinePart& Part : Model.Parts)
	{
		if (!AAMachineMotion::GoesRound(Part.Motion.Kind))
		{
			continue;
		}
		const bool bLoop = Part.Motion.Kind == EAAMotionKind::Loop;
		double Longest = 0.0;
		for (int32 Frame = 1; Frame < 400; ++Frame)
		{
			const double Before = (Frame - 1) * 0.0077;
			const double T = Frame * 0.0077;
			const FTransform Was = AAMachineMotion::PoseBefore(Part.Motion, Before, T);
			const FVector Corner(0.1, 0.1, 0.1);
			Longest = FMath::Max(Longest, FVector::Distance(Was.TransformPosition(Corner), AAMachineMotion::Pose(Part.Motion, T).TransformPosition(Corner)));
			if (!bLoop || FMath::FloorToInt(Before) == FMath::FloorToInt(T))
			{
				TestTrue(Part.Name.ToString() + TEXT(" was where it was"), Was.Equals(AAMachineMotion::Pose(Part.Motion, Before), 1.0e-9));
			}
		}
		if (bLoop)
		{
			const double OneFrame = 0.0077 * (FMath::Abs(Part.Motion.Metres) + FMath::DegreesToRadians(FMath::Abs(Part.Motion.Degrees)) * 0.2);
			TestTrue(FString::Printf(TEXT("%s never jumps: %.4f m in a frame, at most %.4f"), *Part.Name.ToString(), Longest, OneFrame), Longest > 0.0 && Longest <= OneFrame + 1.0e-9);
		}
	}

	// The damper of the stove: at 45 degrees one end of its way, at -45 the other. Off, it stands as modelled, at none of them.
	FAAMachineMotion Damper;
	Damper.Kind = EAAMotionKind::Set;
	Damper.Axis = FVector(0.0, -1.0, 0.0);
	Damper.Low = 45.0;
	Damper.High = -45.0;
	TestTrue(TEXT("the damper stands as modelled while the stove is off"), AAMachineMotion::PoseInMachine(Damper, 0.0, 0.0, 0.0).Equals(FTransform::Identity, 1.0e-9));
	TestTrue(TEXT("and at -9 degrees while it burns"), AAMachineMotion::PoseInMachine(Damper, 0.0, 1.0, 0.0).GetRotation().Equals(FQuat(Damper.Axis, FMath::DegreesToRadians(-9.0)), 1.0e-9));

	// The far end of the rod stays on the piston: 0.6 m from the crank pin, towards the piston.
	const FAAMachinePart* Rod = FindPart(Model, TEXT("crank_rod"));
	const FAAMachinePart* Piston = FindPart(Model, TEXT("crank_slide"));
	for (int32 Step = 0; Step < 48; ++Step)
	{
		const double T = Step / 48.0;
		const FVector End = AAMachineMotion::Pose(Rod->Motion, T).TransformPosition(Rod->Motion.Along * Rod->Motion.Rod);
		const FVector Pin = Rod->Motion.Along * Rod->Motion.Rod + AAMachineMotion::Pose(Piston->Motion, T).GetTranslation();
		if (!End.Equals(Pin, 1.0e-9))
		{
			AddError(FString::Printf(TEXT("the rod leaves the piston at %.3f: %s and %s"), T, *End.ToString(), *Pin.ToString()));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineFrostTest, "AboveAmbient.Machines.FrostAndGlow", AATests::Flags)
bool FAAMachineFrostTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("no frost in a warm machine"), AAFrost::Target(20.0), 0.0);
	TestEqual(TEXT("none at -2 C"), AAFrost::Target(-2.0), 0.0);
	TestEqual(TEXT("half at -7 C"), AAFrost::Target(-7.0), 0.5, 1.0e-12);
	TestEqual(TEXT("all at -12 C"), AAFrost::Target(-12.0), 1.0, 1.0e-12);
	TestEqual(TEXT("no more at -30 C"), AAFrost::Target(-30.0), 1.0);

	// Ten steps a second, as the sim makes them.
	const double StepSeconds = 0.1;
	auto StepsTo = [StepSeconds](double Frost, double Goal, double Celsius)
	{
		int32 Steps = 0;
		while (FMath::Abs(Frost - Goal) > 1.0e-9 && Steps < 100000)
		{
			Frost = AAFrost::Step(Frost, Celsius, StepSeconds);
			++Steps;
		}
		return Steps;
	};
	TestEqual(TEXT("a machine in hard frost is white after 90 s"), StepsTo(0.0, 1.0, -20.0) * StepSeconds, 90.0, 0.11);
	TestEqual(TEXT("and thaws in 30 s"), StepsTo(1.0, 0.0, 15.0) * StepSeconds, 30.0, 0.11);
	TestEqual(TEXT("half frosted after 45 s"), StepsTo(0.0, 0.5, -7.0) * StepSeconds, 45.0, 0.11);
	TestEqual(TEXT("from frozen to half in 15 s"), StepsTo(1.0, 0.5, -7.0) * StepSeconds, 15.0, 0.11);
	TestEqual(TEXT("and there it stays"), AAFrost::Step(0.5, -7.0, 1000.0), 0.5, 1.0e-12);
	TestEqual(TEXT("no time, no change"), AAFrost::Step(0.3, -20.0, 0.0), 0.3);
	TestEqual(TEXT("a long time brings the target at once"), AAFrost::Step(0.0, -9.5, 3600.0), 0.75, 1.0e-12);
	// A body that cools slowly takes its frost along: the rate is only the fastest it may go.
	double Frost = 0.0;
	double Celsius = 0.0;
	for (int32 Step = 0; Step < 6000; ++Step)  // 10 minutes, from 0 to -12 C
	{
		Celsius -= 12.0 / 6000.0;
		Frost = AAFrost::Step(Frost, Celsius, StepSeconds);
	}
	TestEqual(TEXT("frost follows a body that cools slowly"), Frost, 1.0, 1.0e-6);

	TestEqual(TEXT("no glow in a cold hearth"), AAFrost::Glow(20.0), 0.0);
	TestEqual(TEXT("none at 450 C"), AAFrost::Glow(450.0), 0.0);
	TestEqual(TEXT("half at 825 C"), AAFrost::Glow(825.0), 0.5, 1.0e-12);
	TestEqual(TEXT("all at 1,200 C"), AAFrost::Glow(1200.0), 1.0, 1.0e-12);
	TestEqual(TEXT("no more at 1,500 C"), AAFrost::Glow(1500.0), 1.0);

	TestEqual(TEXT("a fire comes up"), AAFrost::StepFire(0.0, 1.0, AAFrost::SecondsToLight), 1.0, 1.0e-12);
	TestEqual(TEXT("half way after half the time"), AAFrost::StepFire(0.0, 1.0, AAFrost::SecondsToLight * 0.5), 0.5, 1.0e-12);
	TestEqual(TEXT("to a small fire and no further"), AAFrost::StepFire(0.0, 0.3, 1000.0), 0.3, 1.0e-12);
	TestEqual(TEXT("and dies down"), AAFrost::StepFire(1.0, 0.0, AAFrost::SecondsToDieDown * 0.25), 0.75, 1.0e-12);

	// Whoever stands before a machine sees whether a fire burns in it, the smallest too. And its light falls on the ground
	// only while a glow is seen: the material shows one above 0.3 of its own scale, which the hottest coals reach.
	TestEqual(TEXT("no fire, no glow"), AAFrost::FireGlow(AAFrost::Flame(0.0)), 0.0);
	TestEqual(TEXT("a full fire"), AAFrost::FireGlow(AAFrost::Flame(1.0)), AAFrost::FullFireGlow, 1.0e-12);
	double Before = AAFrost::FireGlow(AAFrost::Flame(0.001));
	TestTrue(FString::Printf(TEXT("the smallest fire glows clearly (%.2f) and lights the ground"), Before), Before > 0.6 && AAFrost::Shine(Before) > 0.4);
	for (double Share = 0.05; Share <= 1.0; Share += 0.05)
	{
		const double Now = AAFrost::FireGlow(AAFrost::Flame(Share));
		TestTrue(FString::Printf(TEXT("a fire at %.2f glows more than a smaller one"), Share), Now > Before);
		Before = Now;
	}
	TestTrue(TEXT("it comes and goes without a jump one could see"), AAFrost::FireGlow(0.001) < 0.36 && AAFrost::Shine(AAFrost::FireGlow(0.001)) < 0.001);
	auto Seen = [](double Heat) { return FMath::Pow(FMath::Max(Heat - 0.30, 0.0), 2.6); };
	for (double Heat = 0.0; Heat <= 1.0; Heat += 0.01)
	{
		TestTrue(FString::Printf(TEXT("no light without a glow at %.2f"), Heat), AAFrost::Shine(Heat) == 0.0 || Seen(Heat) > 0.0);
	}
	TestEqual(TEXT("a hearth of 500 C is dark and gives no light"), AAFrost::Shine(AAFrost::Glow(500.0)), 0.0);
	TestEqual(TEXT("one of 1,200 C gives all of it"), AAFrost::Shine(AAFrost::Glow(1200.0)), 1.0, 1.0e-12);

	TestEqual(TEXT("up to speed"), AAFrost::StepRun(0.0, 1.0, AAFrost::SecondsToRunUp), 1.0, 1.0e-12);
	TestTrue(TEXT("not before"), AAFrost::StepRun(0.0, 1.0, AAFrost::SecondsToRunUp * 0.9) < 1.0);
	TestEqual(TEXT("down"), AAFrost::StepRun(1.0, 0.0, AAFrost::SecondsToRunDown), 0.0, 1.0e-12);
	TestTrue(TEXT("not before"), AAFrost::StepRun(1.0, 0.0, AAFrost::SecondsToRunDown * 0.9) > 0.0);
	TestEqual(TEXT("to half speed and no further"), AAFrost::StepRun(0.0, 0.5, 100.0), 0.5, 1.0e-12);

	// In a row of machines placed one after the other, no two of the same kind near each other turn in step.
	// The slowest part of the eight models takes 15 s for its cycle, the fastest 0.3 s.
	for (int32 Id = 1; Id < 500; ++Id)
	{
		const double Seconds = AAFrost::StartRunSeconds(Id);
		if (Seconds < 0.0 || Seconds >= 60.0)
		{
			AddError(FString::Printf(TEXT("piece %d starts at %.2f s"), Id, Seconds));
		}
		for (int32 Next = 1; Next <= 8; ++Next)
		{
			const double Apart = FMath::Abs(AAFrost::StartRunSeconds(Id + Next) - Seconds);
			if (Apart < 1.0)
			{
				AddError(FString::Printf(TEXT("pieces %d and %d are in step"), Id, Id + Next));
			}
		}
	}
	return true;
}

namespace AAMachineTests
{
	/** Models for the renderer's tests, made of the engine's basic shapes, so that they need no Content/Machines. */
	void AddTestModels(FAAMachineModels& OutModels)
	{
		auto Shape = [](const TCHAR* Name) { return FSoftObjectPath(FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name)); };

		// A tall machine of 2 x 3 cells with a wheel, a lever, a piston and contents; it can grow ice.
		FAAMachineModel Mill;
		Mill.Name = TEXT("mill");
		Mill.Cells = FIntVector(2, 3, 2);
		Mill.Size = FBox(FVector::ZeroVector, FVector(2.0, 3.0, 2.5));
		Mill.Body = Shape(TEXT("Cube"));
		Mill.Ice = Shape(TEXT("Cone"));
		Mill.bHasFire = true;
		Mill.Fire = FVector(0.5, 3.2, 0.6);
		Mill.FireWay = FVector::YAxisVector;
		Mill.Collision = { FBox(FVector(0.0, 0.0, 0.0), FVector(2.0, 3.0, 1.9)), FBox(FVector(0.2, 0.3, 1.9), FVector(0.9, 1.2, 2.5)) };
		FAAMachinePart Wheel;
		Wheel.Name = TEXT("wheel");
		Wheel.Mesh = Shape(TEXT("Cylinder"));
		Wheel.Pivot = FVector(1.0, 1.5, 1.0);
		Wheel.Motion.Kind = EAAMotionKind::Turn;
		Wheel.Motion.Axis = FVector(1.0, 0.0, 0.0);
		Wheel.Motion.PerMinute = 40.0;
		FAAMachinePart Lever;
		Lever.Name = TEXT("lever");
		Lever.Mesh = Shape(TEXT("Cone"));
		Lever.Pivot = FVector(1.8, 0.2, 1.2);
		Lever.Motion.Kind = EAAMotionKind::Set;
		Lever.Motion.Axis = FVector(0.0, 1.0, 0.0);
		Lever.Motion.High = -50.0;
		Lever.Motion.AtWork = 1.0;
		FAAMachinePart Piston;
		Piston.Name = TEXT("piston");
		Piston.Mesh = Shape(TEXT("Sphere"));
		Piston.Pivot = FVector(0.5, 2.0, 0.7);
		Piston.Motion.Kind = EAAMotionKind::Slide;
		Piston.Motion.Axis = FVector(0.0, 0.0, 1.0);
		Piston.Motion.Metres = 0.3;
		Piston.Motion.PerMinute = 25.0;
		FAAMachinePart Contents;
		Contents.Name = TEXT("contents");
		Contents.Mesh = Shape(TEXT("Plane"));
		Contents.Pivot = FVector(1.0, 1.0, 1.5);
		Contents.Motion.Kind = EAAMotionKind::Level;
		Contents.Motion.Axis = FVector(0.0, 0.0, 1.0);
		Contents.Motion.Metres = 0.8;
		Mill.Parts = { Wheel, Lever, Piston, Contents };
		OutModels.Add(Mill);

		// One cell, one box, nothing that moves and no ice.
		FAAMachineModel Box;
		Box.Name = TEXT("box");
		Box.Cells = FIntVector(1, 1, 1);
		Box.Size = FBox(FVector::ZeroVector, FVector(1.0, 1.0, 0.9));
		Box.Body = Shape(TEXT("Cube"));
		Box.Collision = { FBox(FVector(0.05, 0.05, 0.0), FVector(0.95, 0.95, 0.9)) };
		OutModels.Add(Box);

		// A low, long machine with a wheel.
		FAAMachineModel Saw;
		Saw.Name = TEXT("saw");
		Saw.Cells = FIntVector(1, 3, 1);
		Saw.Size = FBox(FVector::ZeroVector, FVector(1.0, 3.0, 1.0));
		Saw.Body = Shape(TEXT("Cylinder"));
		Saw.Collision = { FBox(FVector(0.0, 0.0, 0.0), FVector(1.0, 3.0, 0.8)) };
		Wheel.Pivot = FVector(0.5, 1.5, 0.8);
		Saw.Parts = { Wheel };
		OutModels.Add(Saw);
	}

	AAAMachineRenderer* SpawnRenderer(UWorld* World, const FAAMachineModels* Models)
	{
		AAAMachineRenderer* Renderer = World->SpawnActor<AAAMachineRenderer>();
		Renderer->SetModels(Models);
		return Renderer;
	}

	/** What a machine that is placed should look like. */
	struct FPlaced
	{
		FName Model;
		FIntVector Origin = FIntVector::ZeroValue;
		uint8 Turns = 0;
		FAAMachineNumbers Numbers;
		double Level = 0.0;
		double Lift = 0.0;
	};

	/**
	 * Where a line enters a box, 0 at its start to 1 at its end; false if it misses the box. The engine's
	 * LineExtentBoxIntersection counts what passes within a millimetre as a hit, the physics does not.
	 */
	bool EnterBox(const FBox& Box, const FVector& Start, const FVector& End, double& OutTime)
	{
		double In = 0.0;
		double Out = 1.0;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const double Way = End[Axis] - Start[Axis];
			if (Way == 0.0)
			{
				if (Start[Axis] < Box.Min[Axis] || Start[Axis] > Box.Max[Axis])
				{
					return false;
				}
				continue;
			}
			const double A = (Box.Min[Axis] - Start[Axis]) / Way;
			const double B = (Box.Max[Axis] - Start[Axis]) / Way;
			In = FMath::Max(In, FMath::Min(A, B));
			Out = FMath::Min(Out, FMath::Max(A, B));
		}
		OutTime = In;
		return In <= Out;
	}

	/** The nearest machine a ray hits, worked out from the descriptions; 0 if none. */
	int32 PickByHand(const FAAMachineModels& Models, const TMap<int32, FPlaced>& Placed, const FVector& StartCm, const FVector& EndCm, double& OutTime)
	{
		int32 Best = 0;
		OutTime = 1.0;
		TArray<FBox> Boxes;
		for (const TPair<int32, FPlaced>& Pair : Placed)
		{
			AAMachine::GetBoxes(*Models.Find(Pair.Value.Model), Pair.Value.Origin, Pair.Value.Turns, Boxes, Pair.Value.Lift);
			for (const FBox& Box : Boxes)
			{
				double Time = 0.0;
				if (EnterBox(FBox(Box.Min * 100.0, Box.Max * 100.0), StartCm, EndCm, Time) && Time < OutTime)
				{
					OutTime = Time;
					Best = Pair.Key;
				}
			}
		}
		return Best;
	}

	/** Compares what a renderer draws and stops with what it was told, and with a renderer that was told it only now. */
	void CompareWithFresh(FAutomationTestBase& Test, UWorld* World, const FAAMachineModels& Models, const AAAMachineRenderer* Renderer, const TMap<int32, FPlaced>& Placed)
	{
		AAAMachineRenderer* Fresh = SpawnRenderer(World, &Models);
		int32 Boxes = 0;
		for (const TPair<int32, FPlaced>& Pair : Placed)
		{
			Test.TestTrue(TEXT("a machine is added to the fresh renderer"), Fresh->AddMachine(Pair.Key, Pair.Value.Model, Pair.Value.Origin, Pair.Value.Turns, Pair.Value.Lift));
			Fresh->SetLevel(Pair.Key, Pair.Value.Level);
			Fresh->SetNumbers(Pair.Key, Pair.Value.Numbers);
			Boxes += Models.Find(Pair.Value.Model)->Collision.Num();
		}
		Test.TestEqual(TEXT("machines"), Renderer->GetMachineCount(), Placed.Num());
		Test.TestEqual(TEXT("instances drawn"), Renderer->GetInstanceCount(), Fresh->GetInstanceCount());
		Test.TestEqual(TEXT("collision boxes"), Renderer->GetCollisionBoxCount(), Boxes);
		int32 Different = 0;
		TArray<FAAMachineMesh> Is;
		TArray<FAAMachineMesh> Should;
		for (const TPair<int32, FPlaced>& Pair : Placed)
		{
			Renderer->GetDrawnMeshes(Pair.Key, Is);
			Fresh->GetDrawnMeshes(Pair.Key, Should);
			bool bSame = Is.Num() == Should.Num() && Is.Num() > 0;
			for (int32 Index = 0; Index < Is.Num() && bSame; ++Index)
			{
				bSame = Is[Index].Mesh == Should[Index].Mesh && Is[Index].Transform.Equals(Should[Index].Transform, 1.0e-3);
			}
			float IsNumbers[4] = {};
			float ShouldNumbers[4] = {};
			for (int32 Mesh = 0; bSame && Mesh <= Models.Find(Pair.Value.Model)->Parts.Num(); ++Mesh)
			{
				bSame = Renderer->GetDrawnNumbers(Pair.Key, Mesh, IsNumbers) && Fresh->GetDrawnNumbers(Pair.Key, Mesh, ShouldNumbers)
					&& FMemory::Memcmp(IsNumbers, ShouldNumbers, sizeof(IsNumbers)) == 0
					&& IsNumbers[0] == static_cast<float>(Pair.Value.Numbers.Heat) && IsNumbers[1] == static_cast<float>(Pair.Value.Numbers.Frost);
			}
			Different += bSame ? 0 : 1;
		}
		Test.TestEqual(TEXT("machines that are drawn otherwise than in a fresh renderer"), Different, 0);
		Fresh->Destroy();
	}

	/** Adds, moves, changes and removes machines in random order, then compares and picks. */
	void Shuffle(FAutomationTestBase& Test, const FAAMachineModels& Models, TConstArrayView<FName> Names, int32 Seed)
	{
		AATests::FTestWorld World(false);
		AAAMachineRenderer* Renderer = SpawnRenderer(World.Get(), &Models);
		FRandomStream Random(Seed);
		TMap<int32, FPlaced> Placed;

		// 200 places, 4 m apart, more than any machine is wide. Half of the time the ids go up, as in the game.
		auto Place = [&Random](int32 Id)
		{
			FPlaced Machine;
			Machine.Origin = FIntVector(((Id - 1) % 20) * 4 - 40, ((Id - 1) / 20) * 4 - 20, Random.RandRange(0, 1));
			Machine.Turns = static_cast<uint8>(Random.RandRange(0, 3));
			Machine.Lift = Random.RandRange(0, 1) * 0.05;  // on the ground or on a foundation
			return Machine;
		};
		auto Numbers = [&Random]()
		{
			FAAMachineNumbers New;
			New.Heat = Random.FRand();
			New.Frost = Random.FRand();
			// They stand still: a running one would move on while they are compared.
			New.Phase = Random.FRandRange(0.0, 60.0);
			return New;
		};
		auto Add = [&](int32 Id)
		{
			FPlaced Machine = Place(Id);
			Machine.Model = Names[Random.RandRange(0, Names.Num() - 1)];
			Machine.Numbers = Numbers();
			Machine.Level = Random.FRand();
			Test.TestTrue(TEXT("added"), Renderer->AddMachine(Id, Machine.Model, Machine.Origin, Machine.Turns, Machine.Lift));
			Renderer->SetNumbers(Id, Machine.Numbers);
			Renderer->SetLevel(Id, Machine.Level);
			Placed.Add(Id, Machine);
		};

		TArray<int32> Ids;
		for (int32 Id = 1; Id <= 200; ++Id)
		{
			Ids.Add(Id);
		}
		for (int32 Index = Ids.Num() - 1; Index > 0; --Index)
		{
			Ids.Swap(Index, Random.RandRange(0, Index));
		}
		for (const int32 Id : Ids)
		{
			Add(Id);
		}
		CompareWithFresh(Test, World.Get(), Models, Renderer, Placed);
		int32 ModelInstances = 0;
		for (const TPair<int32, FPlaced>& Pair : Placed)
		{
			ModelInstances += 1 + Models.Find(Pair.Value.Model)->Parts.Num() + (Models.Find(Pair.Value.Model)->HasIce() ? 1 : 0);
		}
		Test.TestEqual(TEXT("no empty slots after adding"), Renderer->GetInstanceCount() + Renderer->GetEmptyInstanceCount(), ModelInstances);

		for (int32 Step = 0; Step < 600; ++Step)
		{
			const int32 Id = Random.RandRange(1, 200);
			FPlaced* Machine = Placed.Find(Id);
			const float What = Random.FRand();
			if (Machine == nullptr)
			{
				Add(Id);
			}
			else if (What < 0.6f)
			{
				Test.TestTrue(TEXT("removed"), Renderer->RemoveMachine(Id));
				Test.TestFalse(TEXT("and gone"), Renderer->HasMachine(Id));
				Placed.Remove(Id);
			}
			else if (What < 0.8f)
			{
				const FPlaced Other = Place(Id);
				Machine->Origin = Other.Origin;
				Machine->Turns = Other.Turns;
				Machine->Lift = Other.Lift;
				Test.TestTrue(TEXT("moved"), Renderer->MoveMachine(Id, Other.Origin, Other.Turns, Other.Lift));
			}
			else
			{
				Machine->Numbers = Numbers();
				Renderer->SetNumbers(Id, Machine->Numbers);
			}
		}
		CompareWithFresh(Test, World.Get(), Models, Renderer, Placed);
		Test.AddInfo(FString::Printf(TEXT("%d machines left, %d instances drawn, %d in empty slots or ice that does not show"),
			Placed.Num(), Renderer->GetInstanceCount(), Renderer->GetEmptyInstanceCount()));

		// Rays from above and from the side, some of them between the machines.
		World.Tick(1);
		int32 Hits = 0;
		int32 Wrong = 0;
		for (int32 Ray = 0; Ray < 1000; ++Ray)
		{
			const FVector Start(Random.FRandRange(-4500.0, 4500.0), Random.FRandRange(-2500.0, 2500.0), Random.FRandRange(400.0, 900.0));
			const FVector End(Random.FRandRange(-4500.0, 4500.0), Random.FRandRange(-2500.0, 2500.0), Random.FRandRange(-50.0, 200.0));
			double Time = 1.0;
			const int32 Should = PickByHand(Models, Placed, Start, End, Time);
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility);
			const int32 Is = bHit ? Renderer->GetPieceFromHit(Hit) : 0;
			Hits += Is != 0 ? 1 : 0;
			// Two boxes that begin at the same place may be told in either order; the place is what counts then.
			const bool bSamePlace = bHit && Should != 0 && FMath::Abs(Hit.Time - Time) < 1.0e-4;
			if (!bSamePlace && (Is != Should || bHit))
			{
				++Wrong;
				Test.AddInfo(FString::Printf(TEXT("a ray from %s to %s hits %d at %.6f and should hit %d at %.6f"), *Start.ToString(), *End.ToString(), Is, Hit.Time, Should, Time));
			}
		}
		Test.TestEqual(TEXT("rays that find another machine than the descriptions say"), Wrong, 0);
		Test.TestTrue(TEXT("enough rays hit something"), Hits > 200);

		// A player who walks into each machine is stopped by it.
		int32 NotStopped = 0;
		for (const TPair<int32, FPlaced>& Pair : Placed)
		{
			const FIntVector Cells = AAMachine::TurnedCells(Models.Find(Pair.Value.Model)->Cells, Pair.Value.Turns);
			const FVector Middle = (FVector(Pair.Value.Origin) + FVector(Cells.X * 0.5, Cells.Y * 0.5, 0.0)) * 100.0 + FVector(0.0, 0.0, 95.0);
			FHitResult Hit;
			const FCollisionShape Player = FCollisionShape::MakeCapsule(34.0f, 90.0f);
			if (!World->SweepSingleByChannel(Hit, Middle + FVector(0.0, 0.0, 400.0), Middle, FQuat::Identity, ECC_Pawn, Player) || Renderer->GetPieceFromHit(Hit) != Pair.Key)
			{
				++NotStopped;
			}
		}
		Test.TestEqual(TEXT("machines that do not stop a player"), NotStopped, 0);

		// All gone, one after the other: no instance and no box stays.
		for (const TPair<int32, FPlaced>& Pair : Placed)
		{
			Renderer->RemoveMachine(Pair.Key);
		}
		Test.TestEqual(TEXT("machines after removing all"), Renderer->GetMachineCount(), 0);
		Test.TestEqual(TEXT("instances after removing all"), Renderer->GetInstanceCount() + Renderer->GetEmptyInstanceCount(), 0);
		Test.TestEqual(TEXT("boxes after removing all"), Renderer->GetCollisionBoxCount(), 0);
		FHitResult Hit;
		Test.TestFalse(TEXT("nothing left to hit"), World->LineTraceSingleByChannel(Hit, FVector(-4500.0, 50.0, 40.0), FVector(4500.0, 50.0, 40.0), ECC_Visibility));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineAddRemoveTest, "AboveAmbient.Machines.AddMoveRemovePick", AATests::Flags)
bool FAAMachineAddRemoveTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	FAAMachineModels Models;
	AddTestModels(Models);
	const FName Names[] = { TEXT("mill"), TEXT("box"), TEXT("saw") };
	Shuffle(*this, Models, Names, 4);
	Shuffle(*this, Models, Names, 1225);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineAddRemoveRealTest, "AboveAmbient.Machines.AddMoveRemovePickRealModels", AATests::Flags)
bool FAAMachineAddRemoveRealTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	const FAAMachineModels& Models = FAAMachineModels::Get();
	if (!Models.IsAvailable())
	{
		AddInfo(TEXT("Content/Machines is not complete: nothing to check"));
		return true;
	}
	Shuffle(*this, Models, FAAMachineModels::Names(), 2026);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineShowTest, "AboveAmbient.Machines.ShowChangesOnlyWhatDiffers", AATests::Flags)
bool FAAMachineShowTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	AATests::FTestWorld World(false);
	FAAMachineModels Models;
	AddTestModels(Models);
	AAAMachineRenderer* Renderer = SpawnRenderer(World.Get(), &Models);
	const FName Names[] = { TEXT("mill"), TEXT("box"), TEXT("saw") };

	// A base that changes from call to call, as pieces do: some go, some come, some are turned or replaced.
	FRandomStream Random(77);
	TMap<int32, FPlaced> Placed;
	TArray<FAAPlacedMachine> List;
	for (int32 Round = 0; Round < 40; ++Round)
	{
		// The look of what stays must stay: remember the frost it has.
		TMap<int32, double> Kept;
		for (int32 Id = 1; Id <= 60; ++Id)
		{
			FPlaced* Machine = Placed.Find(Id);
			const float What = Random.FRand();
			if (Machine == nullptr)
			{
				if (What < 0.3f)
				{
					FPlaced New;
					New.Model = Names[Random.RandRange(0, 2)];
					New.Origin = FIntVector((Id % 10) * 4, (Id / 10) * 4, 0);
					New.Turns = static_cast<uint8>(Random.RandRange(0, 3));
					New.Numbers.Phase = AAFrost::StartRunSeconds(Id);
					Placed.Add(Id, New);
				}
			}
			else if (What < 0.1f)
			{
				Placed.Remove(Id);
			}
			else if (What < 0.15f)
			{
				Machine->Turns = static_cast<uint8>(Random.RandRange(0, 3));
				Kept.Add(Id, Machine->Numbers.Frost);
			}
			else if (What < 0.2f)
			{
				// Somebody has laid a foundation under it, or taken it away.
				Machine->Lift = 0.05 - Machine->Lift;
				Kept.Add(Id, Machine->Numbers.Frost);
			}
			else if (What < 0.25f && Machine->Model != TEXT("box"))
			{
				// Another machine under the same id: it starts without frost.
				Machine->Model = TEXT("box");
				Machine->Numbers.Frost = 0.0;
			}
			else
			{
				Kept.Add(Id, Machine->Numbers.Frost);
			}
		}

		List.Reset();
		for (const TPair<int32, FPlaced>& Pair : Placed)
		{
			List.Add({ Pair.Key, Pair.Value.Model, Pair.Value.Origin, Pair.Value.Turns, Pair.Value.Lift });
		}
		// A piece without a model is left out, not an error.
		List.Add({ 1000, TEXT("teapot"), FIntVector(100, 0, 0), 0 });
		Renderer->ShowMachines(List);
		TestFalse(TEXT("no machine without a model"), Renderer->HasMachine(1000));
		for (const TPair<int32, double>& Pair : Kept)
		{
			FAAMachineNumbers Numbers;
			TestTrue(TEXT("a machine that stays keeps its frost"), Renderer->GetNumbers(Pair.Key, Numbers) && Numbers.Frost == Pair.Value);
		}
		for (TPair<int32, FPlaced>& Pair : Placed)
		{
			Pair.Value.Numbers.Frost = Random.FRand();
			Renderer->SetNumbers(Pair.Key, Pair.Value.Numbers);
		}
	}
	CompareWithFresh(*this, World.Get(), Models, Renderer, Placed);

	// The same list again: nothing is touched, so nothing starts to tick.
	World.Tick(2);
	Renderer->ShowMachines(List);
	TestFalse(TEXT("the same list again changes nothing"), Renderer->IsActorTickEnabled());
	CompareWithFresh(*this, World.Get(), Models, Renderer, Placed);
	Renderer->ShowMachines({});
	TestEqual(TEXT("no list, no machines"), Renderer->GetMachineCount() + Renderer->GetInstanceCount() + Renderer->GetCollisionBoxCount(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineBadCallsTest, "AboveAmbient.Machines.BadCallsDoNothing", AATests::Flags)
bool FAAMachineBadCallsTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	AATests::FTestWorld World(false);
	FAAMachineModels Models;
	AddTestModels(Models);
	AAAMachineRenderer* Renderer = SpawnRenderer(World.Get(), &Models);

	TestFalse(TEXT("no such model"), Renderer->AddMachine(1, TEXT("teapot"), FIntVector::ZeroValue, 0));
	TestFalse(TEXT("no id"), Renderer->AddMachine(0, TEXT("box"), FIntVector::ZeroValue, 0));
	TestTrue(TEXT("a box"), Renderer->AddMachine(1, TEXT("box"), FIntVector::ZeroValue, 0));
	TestFalse(TEXT("the id is taken"), Renderer->AddMachine(1, TEXT("mill"), FIntVector(5, 5, 0), 0));
	TestFalse(TEXT("nothing to remove"), Renderer->RemoveMachine(2));
	TestFalse(TEXT("nothing to move"), Renderer->MoveMachine(2, FIntVector::ZeroValue, 0));
	TestFalse(TEXT("nothing to step"), Renderer->StepMachine(2, FAAMachineLook(), 1.0));
	TestFalse(TEXT("nothing to set"), Renderer->SetNumbers(2, FAAMachineNumbers()) || Renderer->SetLevel(2, 1.0));
	FAAMachineNumbers Numbers;
	TestFalse(TEXT("nothing to get"), Renderer->GetNumbers(2, Numbers));
	TestEqual(TEXT("a hit on nothing is no piece"), Renderer->GetPieceFromHit(FHitResult()), 0);
	TestEqual(TEXT("one machine"), Renderer->GetMachineCount(), 1);
	TestEqual(TEXT("one instance"), Renderer->GetInstanceCount(), 1);

	// A model whose mesh is gone is reported once and leaves nothing behind.
	FAAMachineModel Broken = *Models.Find(TEXT("mill"));
	Broken.Name = TEXT("broken");
	Broken.Parts[1].Mesh = FSoftObjectPath(TEXT("/Engine/BasicShapes/NoSuchShape.NoSuchShape"));
	Models.Add(Broken);
	AddExpectedMessage(TEXT("a mesh of \"broken\" does not load"), ELogVerbosity::Error, EAutomationExpectedMessageFlags::Contains, 1, false);
	AddExpectedMessage(TEXT("NoSuchShape"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0, false);
	TestFalse(TEXT("a broken model is not added"), Renderer->AddMachine(3, TEXT("broken"), FIntVector::ZeroValue, 0));
	TestFalse(TEXT("nor the second time"), Renderer->AddMachine(3, TEXT("broken"), FIntVector::ZeroValue, 0));
	TestEqual(TEXT("still one instance"), Renderer->GetInstanceCount(), 1);

	// Removing everything at once, and starting again.
	Renderer->AddMachine(4, TEXT("mill"), FIntVector(4, 4, 0), 1);
	Renderer->RemoveAllMachines();
	TestEqual(TEXT("nothing drawn"), Renderer->GetInstanceCount() + Renderer->GetEmptyInstanceCount() + Renderer->GetCollisionBoxCount() + Renderer->GetMachineCount(), 0);
	TestTrue(TEXT("the ids are free again"), Renderer->AddMachine(4, TEXT("mill"), FIntVector(4, 4, 0), 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineRunningTest, "AboveAmbient.Machines.RunningMachines", AATests::Flags)
bool FAAMachineRunningTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	AATests::FTestWorld World(false);
	FAAMachineModels Models;
	AddTestModels(Models);
	const FAAMachineModel& Mill = *Models.Find(TEXT("mill"));
	AAAMachineRenderer* Renderer = SpawnRenderer(World.Get(), &Models);
	Renderer->AddMachine(1, TEXT("mill"), FIntVector(0, 0, 0), 1);
	Renderer->AddMachine(2, TEXT("mill"), FIntVector(6, 0, 0), 0);
	World.Tick(3);
	TestFalse(TEXT("nothing ticks while all machines stand"), Renderer->IsActorTickEnabled());

	const FTransform Whole = AAMachine::MachineTransform(FIntVector(0, 0, 0), Mill.Cells, 1);
	TArray<FAAMachineMesh> OtherBefore;
	Renderer->GetDrawnMeshes(2, OtherBefore);
	auto IsDrawnRight = [&](const TCHAR* When)
	{
		// Every part stands where the seconds the machine has run put it.
		FAAMachineNumbers Numbers;
		Renderer->GetNumbers(1, Numbers);
		const double RunSeconds = AAMachineMotion::RunSeconds(World->GetTimeSeconds(), Numbers.Run, Numbers.Phase);
		TArray<FAAMachineMesh> Meshes;
		Renderer->GetDrawnMeshes(1, Meshes);
		for (int32 Part = 0; Part < 3; ++Part)
		{
			const FTransform Should = AAMachine::PartTransform(Mill.Parts[Part], RunSeconds, Numbers.Run, 0.0) * Whole;
			if (Meshes.Num() < 5 || !Meshes[1 + Part].Transform.Equals(Should, 1.0e-3))
			{
				AddError(FString::Printf(TEXT("%s: the %s is not where it should be"), When, *Mill.Parts[Part].Name.ToString()));
			}
		}
	};

	FAAMachineLook On;
	On.Speed = 1.0;
	On.BodyCelsius = 10.0;
	Renderer->StepMachine(1, On, 0.1);
	World.Tick(1);
	FAAMachineNumbers Numbers;
	Renderer->GetNumbers(1, Numbers);
	TestTrue(TEXT("it starts slowly"), Numbers.Run > 0.0 && Numbers.Run < 0.02);
	float Drawn[4] = {};
	TestTrue(TEXT("its lamps are lit at once"), Renderer->GetDrawnNumbers(1, 0, Drawn) && Drawn[2] > 0.0f);

	// Up to speed, on, and down again: the seconds it has run never jump, and never go back.
	double RunSeconds = AAMachineMotion::RunSeconds(World->GetTimeSeconds(), Numbers.Run, Numbers.Phase);
	int32 Jumps = 0;
	double RunBefore = Numbers.Run;
	for (int32 Frame = 0; Frame < 600; ++Frame)
	{
		if (Frame == 300)
		{
			Renderer->StepMachine(1, FAAMachineLook(), 0.1);
		}
		World.Tick(1);
		Renderer->GetNumbers(1, Numbers);
		const double Now = AAMachineMotion::RunSeconds(World->GetTimeSeconds(), Numbers.Run, Numbers.Phase);
		// The seconds in one frame lie between the speeds at its two ends.
		const double Share = (Now - RunSeconds) * 60.0;
		if (Share < FMath::Min(RunBefore, Numbers.Run) - 1.0e-4 || Share > FMath::Max(RunBefore, Numbers.Run) + 1.0e-4)
		{
			++Jumps;
		}
		RunSeconds = Now;
		RunBefore = Numbers.Run;
		if (Frame == 130)
		{
			TestEqual(TEXT("at full speed after 2 s"), Numbers.Run, 1.0);
		}
		if (Frame % 50 == 0)
		{
			IsDrawnRight(*FString::Printf(TEXT("frame %d"), Frame));
		}
	}
	TestEqual(TEXT("jumps in the seconds it has run"), Jumps, 0);
	TestEqual(TEXT("it stands"), Numbers.Run, 0.0);
	IsDrawnRight(TEXT("standing again"));
	TestFalse(TEXT("nothing ticks any more"), Renderer->IsActorTickEnabled());
	TestTrue(TEXT("its lamps are dark"), Renderer->GetDrawnNumbers(1, 2, Drawn) && Drawn[2] == 0.0f);

	TArray<FAAMachineMesh> Before;
	TArray<FAAMachineMesh> After;
	Renderer->GetDrawnMeshes(1, Before);
	World.Tick(30);
	Renderer->GetDrawnMeshes(1, After);
	bool bSame = Before.Num() == After.Num();
	for (int32 Index = 0; Index < Before.Num() && bSame; ++Index)
	{
		bSame = Before[Index].Transform.Equals(After[Index].Transform, 0.0);
	}
	TestTrue(TEXT("a machine that stands does not move"), bSame);
	TArray<FAAMachineMesh> OtherAfter;
	Renderer->GetDrawnMeshes(2, OtherAfter);
	bSame = OtherBefore.Num() == OtherAfter.Num();
	for (int32 Index = 0; Index < OtherBefore.Num() && bSame; ++Index)
	{
		bSame = OtherBefore[Index].Transform.Equals(OtherAfter[Index].Transform, 0.0);
	}
	TestTrue(TEXT("nor did the one beside it"), bSame);

	// Half speed, and speeds that drift a little do not send new numbers all the time.
	On.Speed = 0.5;
	Renderer->StepMachine(1, On, 0.1);
	World.Tick(120);
	Renderer->GetNumbers(1, Numbers);
	TestEqual(TEXT("half speed"), Numbers.Run, 0.5, 1.0e-9);
	const double Phase = Numbers.Phase;
	On.Speed = 0.504;
	Renderer->StepMachine(1, On, 0.1);
	World.Tick(5);
	Renderer->GetNumbers(1, Numbers);
	TestTrue(TEXT("a drift too small to see changes nothing"), Numbers.Run == 0.5 && Numbers.Phase == Phase);
	On.Speed = 0.0001;
	Renderer->StepMachine(1, On, 0.1);
	World.Tick(240);
	Renderer->GetNumbers(1, Numbers);
	TestTrue(TEXT("a machine that only just works still turns"), Numbers.Run > 0.0 && Numbers.Run < 0.05);

	// Two machines of a kind that start together are out of step.
	FAAMachineNumbers Other;
	Renderer->GetNumbers(2, Other);
	Renderer->GetNumbers(1, Numbers);
	TestTrue(TEXT("each machine has a phase of its own"), FMath::Abs(AAFrost::StartRunSeconds(1) - Other.Phase) > 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineLookTest, "AboveAmbient.Machines.FrostIceAndContents", AATests::Flags)
bool FAAMachineLookTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	AATests::FTestWorld World(false);
	FAAMachineModels Models;
	AddTestModels(Models);
	AAAMachineRenderer* Renderer = SpawnRenderer(World.Get(), &Models);
	Renderer->AddMachine(1, TEXT("mill"), FIntVector(0, 0, 0), 2);
	Renderer->AddMachine(2, TEXT("box"), FIntVector(6, 0, 0), 0);
	const FSoftObjectPath Ice = Models.Find(TEXT("mill"))->Ice;
	auto IceShown = [&](int32 Id)
	{
		TArray<FAAMachineMesh> Meshes;
		Renderer->GetDrawnMeshes(Id, Meshes);
		const bool bLast = Meshes.Num() > 0 && Meshes.Last().Mesh == Ice;
		// The ice stands where the body stands.
		return bLast && Meshes.Last().Transform.Equals(Meshes[0].Transform, 1.0e-6);
	};

	// Out in the cold. The sim steps ten times a second, the game draws six frames a step.
	FAAMachineLook Cold;
	Cold.BodyCelsius = -18.0;
	double Seconds = 0.0;
	double IceAt = -1.0;
	double WhiteAt = -1.0;
	float Drawn[4] = {};
	for (int32 Step = 0; Step < 1000; ++Step)
	{
		Renderer->StepMachine(1, Cold, 0.1);
		Renderer->StepMachine(2, Cold, 0.1);
		World.Tick(1);
		Seconds += 0.1;
		Renderer->GetDrawnNumbers(1, 0, Drawn);
		if (IceAt < 0.0 && IceShown(1))
		{
			IceAt = Seconds;
			TestTrue(TEXT("ice comes above 0.7"), Drawn[1] >= 0.69f && Drawn[1] < 0.72f);
		}
		if (WhiteAt < 0.0 && Drawn[1] == 1.0f)
		{
			WhiteAt = Seconds;
		}
	}
	TestEqual(TEXT("icicles after 63 s"), IceAt, 63.0, 0.6);
	TestEqual(TEXT("white after 90 s"), WhiteAt, 90.0, 0.3);
	TestTrue(TEXT("its parts are as white as its body"), Renderer->GetDrawnNumbers(1, 1, Drawn) && Drawn[1] == 1.0f);
	TestTrue(TEXT("a model without ice only turns white"), Renderer->GetDrawnNumbers(2, 0, Drawn) && Drawn[1] == 1.0f && !IceShown(2));
	World.Tick(2);
	TestFalse(TEXT("nothing ticks while frost does not change"), Renderer->IsActorTickEnabled());

	// Moved while frozen: the ice goes along.
	Renderer->MoveMachine(1, FIntVector(3, 9, 0), 3);
	TestTrue(TEXT("the ice moves with the machine"), IceShown(1));

	// In the warm.
	FAAMachineLook Warm;
	Warm.BodyCelsius = 12.0;
	Warm.HearthCelsius = 825.0;
	for (int32 Step = 0; Step < 303; ++Step)
	{
		Renderer->StepMachine(1, Warm, 0.1);
		World.Tick(1);
	}
	TestTrue(TEXT("thawed after 30 s"), Renderer->GetDrawnNumbers(1, 0, Drawn) && Drawn[1] == 0.0f);
	TestFalse(TEXT("and the ice is gone"), IceShown(1));
	TestEqual(TEXT("its hearth glows"), Drawn[0], 0.5f, 1.0e-6f);

	// A stove's fire has no temperature, only a strength. It comes up and dies down, and shines around it.
	FAAMachineLook Stove;
	Stove.BodyCelsius = 12.0;
	Stove.Fire = 1.0;
	Renderer->StepMachine(1, FAAMachineLook(), 1000.0);
	World.Tick(1);
	TestEqual(TEXT("the fire is out"), Renderer->GetFireLight(1), 0.0);
	for (int32 Step = 0; Step < 50; ++Step)
	{
		Renderer->StepMachine(1, Stove, 0.1);
		World.Tick(1);
	}
	const float FullGlow = static_cast<float>(AAFrost::FullFireGlow);
	TestTrue(TEXT("half lit after 5 s"), Renderer->GetDrawnNumbers(1, 0, Drawn) && FMath::Abs(Drawn[0] - static_cast<float>(AAFrost::FireGlow(0.5))) < 0.01f && Drawn[0] < FullGlow);
	TestEqual(TEXT("its light grows with it"), Renderer->GetFireLight(1), AAFrost::Shine(Drawn[0]) * AAAMachineRenderer::FullFireCandela, 0.01 * AAAMachineRenderer::FullFireCandela);
	Renderer->StepMachine(1, Stove, 5.0);
	World.Tick(1);
	TestTrue(TEXT("full fire after 10 s"), Renderer->GetDrawnNumbers(1, 0, Drawn) && FMath::Abs(Drawn[0] - FullGlow) < 0.005f);
	TestEqual(TEXT("as its light"), Renderer->GetFireLight(1), AAFrost::Shine(Drawn[0]) * AAAMachineRenderer::FullFireCandela, 0.01 * AAAMachineRenderer::FullFireCandela);
	TestEqual(TEXT("a machine without a fire gives none"), Renderer->GetFireLight(2), 0.0);

	// A game that was loaded: everything is where it belongs at once, without a tick.
	FAAMachineLook Loaded;
	Loaded.Speed = 1.0;
	Loaded.BodyCelsius = -9.5;
	Loaded.Fill = 0.5;
	Renderer->StepMachine(1, Loaded, AAAMachineRenderer::SettledSeconds);
	TestTrue(TEXT("frost, run and ice at once"), Renderer->GetDrawnNumbers(1, 0, Drawn) && Drawn[1] == 0.75f && Drawn[2] == 1.0f && IceShown(1));

	// Contents: the plane lies 0.8 m lower in an empty machine and follows the level within two seconds.
	auto ContentsZ = [&]()
	{
		TArray<FAAMachineMesh> Meshes;
		Renderer->GetDrawnMeshes(1, Meshes);
		return Meshes[4].Transform.GetLocation().Z;
	};
	TestEqual(TEXT("half full"), ContentsZ(), 110.0, 1.0e-3);
	Loaded.Fill = 1.0;
	Renderer->StepMachine(1, Loaded, 0.1);
	World.Tick(30);
	const double OnTheWay = ContentsZ();
	TestTrue(TEXT("it fills up smoothly"), OnTheWay > 110.0 && OnTheWay < 149.0);
	World.Tick(60);
	TestEqual(TEXT("full"), ContentsZ(), 150.0, 1.0e-3);
	Renderer->SetLevel(1, 0.0);
	TestEqual(TEXT("empty at once"), ContentsZ(), 70.0, 1.0e-3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineFireLightTest, "AboveAmbient.Machines.NearestFiresHaveTheLights", AATests::Flags)
bool FAAMachineFireLightTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	AATests::FTestWorld World;
	FString Error;
	APlayerController* Player = World.LogInPlayer(Error, FVector(0.0, 0.0, 100.0));
	if (!TestTrue(TEXT("a player with a body"), Player != nullptr && Player->GetPawn() != nullptr))
	{
		AddError(Error);
		return false;
	}
	FAAMachineModels Models;
	AddTestModels(Models);
	AAAMachineRenderer* Renderer = SpawnRenderer(World.Get(), &Models);
	constexpr int32 Lights = AAAMachineRenderer::MaxFireLights;

	// A row of fires to the east, 5 m apart, none of the machines running. First as many as there are lights.
	FAAMachineNumbers Burning;
	Burning.Heat = 0.5;
	auto CountLights = [&](int32 First, int32 Last)
	{
		int32 Count = 0;
		for (int32 Id = First; Id <= Last; ++Id)
		{
			Count += Renderer->GetFireLight(Id) > 0.0 ? 1 : 0;
		}
		return Count;
	};
	for (int32 Id = 1; Id <= Lights; ++Id)
	{
		Renderer->AddMachine(Id, TEXT("mill"), FIntVector(Id * 5, 0, 0), 0);
		Renderer->SetNumbers(Id, Burning);
	}
	World.Tick(2);
	TestEqual(TEXT("each has its light"), CountLights(1, Lights), Lights);
	TestEqual(TEXT("the farthest shines as brightly as the nearest"), Renderer->GetFireLight(Lights), Renderer->GetFireLight(1));
	TestFalse(TEXT("nothing ticks while they burn"), Renderer->IsActorTickEnabled());

	// Twenty fires: the nearest have the lights, and the last of these fades out towards the first without.
	for (int32 Id = Lights + 1; Id <= 20; ++Id)
	{
		Renderer->AddMachine(Id, TEXT("mill"), FIntVector(Id * 5, 0, 0), 0);
		Renderer->SetNumbers(Id, Burning);
	}
	World.Tick(2);
	TestTrue(TEXT("no more lights than allowed"), CountLights(1, 20) <= Lights && CountLights(1, 20) >= Lights - 1);
	TestEqual(TEXT("none far away"), CountLights(Lights + 1, 20), 0);
	TestTrue(TEXT("the last ones fade"), Renderer->GetFireLight(Lights) < Renderer->GetFireLight(1));

	// The player walks along the row. No light jumps: from step to step each changes only a little.
	double Largest = 0.0;
	TArray<double> Before;
	Before.SetNumZeroed(21);
	for (int32 Id = 1; Id <= 20; ++Id)
	{
		Before[Id] = Renderer->GetFireLight(Id);
	}
	const double Full = Before[1];
	for (int32 Step = 0; Step < 1000; ++Step)
	{
		Player->GetPawn()->SetActorLocation(FVector(Step * 10.0, -300.0, 100.0));
		World.Tick(1);
		for (int32 Id = 1; Id <= 20; ++Id)
		{
			const double Now = Renderer->GetFireLight(Id);
			Largest = FMath::Max(Largest, FMath::Abs(Now - Before[Id]));
			Before[Id] = Now;
		}
		if (CountLights(1, 20) > Lights)
		{
			AddError(TEXT("too many lights"));
			break;
		}
	}
	TestTrue(FString::Printf(TEXT("no light jumps: at most %.0f %% of its strength for a step of 10 cm"), 100.0 * Largest / Full), Largest < 0.1 * Full);
	// A light is told of a change once that is half a hundredth of a full fire's.
	TestTrue(TEXT("the fires at the other end have the lights now"), FMath::Abs(Renderer->GetFireLight(20) - Full) <= 0.005 * AAAMachineRenderer::FullFireCandela && Renderer->GetFireLight(1) == 0.0);

	// A fire goes out, a machine goes away: their lights go too, and the next fires get them.
	Burning.Heat = 0.0;
	Renderer->SetNumbers(20, Burning);
	Renderer->RemoveMachine(19);
	World.Tick(2);
	TestTrue(TEXT("no light where no fire is"), Renderer->GetFireLight(20) == 0.0 && Renderer->GetFireLight(19) == 0.0);
	TestTrue(TEXT("others got them"), CountLights(1, 18) >= Lights - 1);

	// A light shines out of the fire's door. Behind a wall or inside another machine it would be lost: then it shines up from above.
	const FAAPlacedMachine Alone[] = { { 7, TEXT("mill"), FIntVector(10, 0, 0), 0 } };
	const FAAPlacedMachine Turned[] = { { 7, TEXT("mill"), FIntVector(10, 0, 0), 1 } };
	const FAAPlacedMachine Crowded[] = { { 7, TEXT("mill"), FIntVector(10, 0, 0), 0 }, { 8, TEXT("box"), FIntVector(10, 3, 0), 0 } };
	Renderer->ShowMachines(Alone);
	Burning.Heat = 0.5;
	Renderer->SetNumbers(7, Burning);
	World.Tick(2);
	auto ShinesOut = [Renderer](const FVector& From, const FVector& Way)
	{
		FRay Light;
		return Renderer->GetFireLight(7, &Light) > 0.0 && Light.Origin.Equals(From, 0.01) && (Light.Direction | Way) > 0.95 && Light.Direction.Z < 0.0;
	};
	auto ShinesUp = [Renderer]()
	{
		FRay Light;
		return Renderer->GetFireLight(7, &Light) > 0.0 && FBox(FVector(1000.0, 0.0, 200.0), FVector(1200.0, 300.0, 300.0)).IsInside(Light.Origin) && Light.Direction.Z > 0.999;
	};
	const FVector Door(1050.0, 320.0, 60.0);
	TestTrue(TEXT("the light comes out of the door"), ShinesOut(Door, FVector::YAxisVector));
	AStaticMeshActor* Wall = World.Get()->SpawnActor<AStaticMeshActor>(FVector(1100.0, 310.0, 150.0), FRotator::ZeroRotator);
	Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Wall->SetActorScale3D(FVector(6.0, 0.1, 3.0));
	Renderer->ShowMachines(Alone);
	World.Tick(2);
	TestTrue(TEXT("a wall is there: up from the machine"), ShinesUp());
	Wall->Destroy();
	Renderer->ShowMachines(Alone);
	World.Tick(2);
	TestTrue(TEXT("the wall is gone: out of the door again"), ShinesOut(Door, FVector::YAxisVector));
	Renderer->ShowMachines(Crowded);
	World.Tick(2);
	TestTrue(TEXT("another machine is there: up from this one"), ShinesUp());
	Renderer->ShowMachines(Alone);
	World.Tick(2);
	TestTrue(TEXT("and gone again"), ShinesOut(Door, FVector::YAxisVector));
	Renderer->ShowMachines(Turned);
	World.Tick(2);
	TestTrue(TEXT("turned by a quarter: out of the door to the south"), ShinesOut(FVector(980.0, 50.0, 60.0), -FVector::XAxisVector));

	Renderer->RemoveAllMachines();
	TestEqual(TEXT("no lights without machines"), CountLights(1, 20), 0);
	World.Tick(2);
	TestFalse(TEXT("and nothing ticks"), Renderer->IsActorTickEnabled());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachinePlacedTest, "AboveAmbient.Machines.PlacedPiecesShowWhatTheSimSays", AATests::Flags)
bool FAAMachinePlacedTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	UAASaveSubsystem* Saves = World->GetSubsystem<UAASaveSubsystem>();
	if (!TestTrue(TEXT("a world with pieces, heat and saves"), Build && Heat && Heat->IsReady() && Saves))
	{
		return false;
	}
	Build->PlacePiece(FAAPiece(EAAPieceType::Foundation, FIntVector(20, 20, 0)));
	const int32 Stove = Build->PlacePiece(FAAPiece(EAAPieceType::Stove, FIntVector(21, 21, 0), 1));
	const int32 Store = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(26, 20, 0)));
	const int32 Crusher = Build->PlacePiece(FAAPiece(EAAPieceType::Crusher, FIntVector(30, 20, 0), 3));
	AAAMachineRenderer* Renderer = Build->GetMachineRenderer();
	if (!AAAMachineRenderer::IsAvailable())
	{
		AddInfo(TEXT("Content/Machines is not built: the pieces are gray boxes"));
		return TestTrue(TEXT("no machine renderer without models"), Renderer == nullptr);
	}
	if (!TestTrue(TEXT("drawn by their models"), Renderer && Renderer->HasMachine(Stove) && Renderer->HasMachine(Store) && Renderer->HasMachine(Crusher)))
	{
		return false;
	}

	// A machine stands on top of the foundation, which is a little higher than the ground.
	auto StandsAt = [Renderer](int32 Id)
	{
		TArray<FAAMachineMesh> Meshes;
		Renderer->GetDrawnMeshes(Id, Meshes);
		return Meshes.Num() > 0 ? Meshes[0].Transform.GetLocation().Z : -1.0;
	};
	TestEqual(TEXT("the stove stands on the foundation"), StandsAt(Stove), AABuild::FoundationLip * 100.0, 1.0e-6);
	TestEqual(TEXT("the store on the ground"), StandsAt(Store), 0.0, 1.0e-6);
	auto PieceUnder = [&World, Renderer](double X, double Y)
	{
		FHitResult Hit;
		return World->LineTraceSingleByChannel(Hit, FVector(X, Y, 900.0), FVector(X, Y, -20.0), ECC_Visibility) ? Renderer->GetPieceFromHit(Hit) : 0;
	};
	TestEqual(TEXT("one bumps into the stove"), PieceUnder(2150.0, 2150.0), Stove);

	// Nothing to burn and nothing to crush. What stands there at the first step has the frost of long ago.
	Heat->AdvanceSim(0.1);
	World.Tick(2);
	FAAMachineNumbers Numbers;
	const double Outdoors = Heat->GetAmbientCelsius();
	TestTrue(FString::Printf(TEXT("the store has the frost of %.1f C"), Outdoors), Renderer->GetNumbers(Store, Numbers) && FMath::Abs(Numbers.Frost - AAFrost::Target(Outdoors)) < 0.01);
	TestTrue(TEXT("a stove without a fire is dark"), Renderer->GetNumbers(Stove, Numbers) && Numbers.Heat == 0.0 && Renderer->GetFireLight(Stove) == 0.0);
	TestTrue(TEXT("a crusher without ore stands"), Renderer->GetNumbers(Crusher, Numbers) && Numbers.Run == 0.0);

	// Timber and ore.
	Heat->PutGoods(Store, { { TEXT("timber"), 300.0 }, { TEXT("hematite_ore"), 2000.0 } });
	Heat->SetMachineOn(Stove, true);
	Heat->SetMachineOn(Crusher, true);
	Heat->AdvanceSim(60.0);
	World.Tick(150);
	FAAMachineLook Look;
	TestTrue(TEXT("the stove burns"), Heat->GetMachineLook(Stove, Look) && Look.Fire > 0.5);
	TestTrue(TEXT("and glows as high as it burns"), Renderer->GetNumbers(Stove, Numbers) && FMath::Abs(Numbers.Heat - AAFrost::FireGlow(AAFrost::Flame(Look.Fire))) < 0.02);
	TestTrue(TEXT("and gives light"), Renderer->GetFireLight(Stove) > 0.0);
	TestTrue(TEXT("the crusher works"), Heat->GetMachineLook(Crusher, Look) && Look.Speed > 0.0);
	TestTrue(TEXT("and turns as fast as it works"), Renderer->GetNumbers(Crusher, Numbers) && FMath::Abs(Numbers.Run - Look.Speed) < 0.03);

	// In another game that loads this one everything looks like this at the first step.
	{
		AATests::FTestWorld Other;
		UAAHeatBridgeSubsystem* OtherHeat = Other->GetSubsystem<UAAHeatBridgeSubsystem>();
		UAABuildSubsystem* OtherBuild = Other->GetSubsystem<UAABuildSubsystem>();
		OtherHeat->AdvanceSim(1.0);
		FString Error;
		TestTrue(TEXT("the game loads"), Other->GetSubsystem<UAASaveSubsystem>()->LoadFromString(Saves->SaveToString(), Error));
		OtherHeat->AdvanceSim(0.1);
		const AAAMachineRenderer* Loaded = OtherBuild->GetMachineRenderer();
		for (const int32 Id : { Stove, Store, Crusher })
		{
			FAAMachineNumbers Now;
			const bool bThere = Loaded && Loaded->GetNumbers(Id, Now) && OtherHeat->GetMachineLook(Id, Look);
			TestTrue(TEXT("the same machine"), bThere);
			TestEqual(TEXT("its frost at once"), Now.Frost, AAFrost::Target(Look.BodyCelsius), 0.01);
			TestEqual(TEXT("its speed at once"), Now.Run, Look.Speed, 0.03);
		}
		TestTrue(TEXT("the stove glows at once"), Loaded && Loaded->GetNumbers(Stove, Numbers) && Numbers.Heat > 0.3);
	}

	// What changes: only lanterns are left to the renderer of the other pieces, and a removed machine is gone.
	for (TActorIterator<AAAPieceRenderer> It(World.Get()); It; ++It)
	{
		TestEqual(TEXT("no other light but the lanterns"), It->GetGlowLightCount(), Build->CountPieces(EAAPieceType::DoorWall));
	}
	TestTrue(TEXT("the stove is removed"), Build->RemovePiece(Stove));
	TestTrue(TEXT("and gone from the picture"), !Renderer->HasMachine(Stove) && PieceUnder(2150.0, 2150.0) == 0);
	World.Tick(2);
	TestEqual(TEXT("and its light"), Renderer->GetFireLight(Stove), 0.0);
	Build->SetVisualsEnabled(false);
	TestEqual(TEXT("nothing is drawn while visuals are off"), Renderer->GetMachineCount(), 0);
	Build->SetVisualsEnabled(true);
	TestTrue(TEXT("and everything after that"), Renderer->HasMachine(Store) && Renderer->HasMachine(Crusher));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineFireSeenTest, "AboveAmbient.Machines.AFireIsSeenFromOutside", AATests::Flags)
bool FAAMachineFireSeenTest::RunTest(const FString& Parameters)
{
	AATests::FTestWorld World;
	UAABuildSubsystem* Build = World->GetSubsystem<UAABuildSubsystem>();
	UAAHeatBridgeSubsystem* Heat = World->GetSubsystem<UAAHeatBridgeSubsystem>();
	if (!TestTrue(TEXT("a world with pieces and heat"), Build && Heat && Heat->IsReady()))
	{
		return false;
	}
	const int32 Store = Build->PlacePiece(FAAPiece(EAAPieceType::Store, FIntVector(20, 20, 0)));
	const int32 Kiln = Build->PlacePiece(FAAPiece(EAAPieceType::Kiln, FIntVector(24, 20, 0)));
	const int32 Bloomery = Build->PlacePiece(FAAPiece(EAAPieceType::Bloomery, FIntVector(29, 20, 0)));
	const AAAMachineRenderer* Renderer = Build->GetMachineRenderer();
	if (!AAAMachineRenderer::IsAvailable())
	{
		AddInfo(TEXT("Content/Machines is not built: the pieces are gray boxes"));
		return TestTrue(TEXT("no machine renderer without models"), Renderer == nullptr);
	}
	Heat->PutGoods(Store, { { TEXT("timber"), 900.0 }, { TEXT("crushed_hematite"), 200.0 }, { TEXT("charcoal"), 200.0 } });
	Heat->SetRecipes(Kiln, { TEXT("charcoal") });
	Heat->SetMachineOn(Kiln, false);
	Heat->SetMachineOn(Bloomery, false);
	FAAMachineView View;
	FAAMachineNumbers Numbers;
	auto Play = [&](double Seconds)
	{
		for (int32 Step = 0; Step < FMath::RoundToInt32(Seconds * 10.0); ++Step)
		{
			Heat->AdvanceSim(0.1);
		}
		World.Tick(3);
	};
	// Asks for both, and writes down what it got.
	auto Look = [&](int32 Id, const TCHAR* What)
	{
		TestTrue(TEXT("it is there"), Heat->GetMachineView(Id, View) && Renderer->GetNumbers(Id, Numbers));
		return FString::Printf(TEXT("%s: work %d, fire %.1f kW, hearth %.0f C, heat number %.2f, light %.2f cd"), What, static_cast<int32>(View.Work), View.FireKilowatts, View.HearthCelsius,
			Numbers.Heat, Renderer->GetFireLight(Id));
	};
	auto IsDark = [&]() { return Numbers.Heat < AAFrost::GlowShowsFrom && Renderer->GetFireLight(View.PieceId) == 0.0; };
	auto Burns = [&](double Glow) { return Numbers.Heat > Glow && Renderer->GetFireLight(View.PieceId) > 0.0; };
	Play(1.0);
	FString Says = Look(Kiln, TEXT("the kiln is off"));
	TestTrue(Says, IsDark());
	Says = Look(Bloomery, TEXT("the bloomery is off"));
	TestTrue(Says, IsDark());

	// From the moment it burns, over a hearth that is still cold.
	Heat->SetMachineOn(Kiln, true);
	Heat->SetMachineOn(Bloomery, true);
	Play(2.0);
	Says = Look(Kiln, TEXT("the kiln is lit"));
	TestTrue(Says, View.HearthCelsius < AAFrost::GlowBeginsCelsius && Burns(AAFrost::GlowShowsFrom));
	Says = Look(Bloomery, TEXT("the bloomery is lit"));
	TestTrue(Says, View.HearthCelsius < AAFrost::GlowBeginsCelsius && Burns(AAFrost::GlowShowsFrom));
	Play(9.0);
	Says = Look(Bloomery, TEXT("the bloomery heats up"));
	TestTrue(Says, View.Work == EAAWork::HeatingUp && Burns(0.6));

	// Timber on its way to charcoal keeps itself hot: no fuel burns, and the hearth is at 500 C.
	Play(60.0);
	Says = Look(Kiln, TEXT("the kiln makes charcoal"));
	TestTrue(Says, View.Work == EAAWork::Working && View.FireKilowatts < 0.1 && View.HearthCelsius < 600.0 && Burns(0.6));

	// Its fire goes out. As long as light falls on the snow one sees the glow it comes from, and then both are gone.
	Heat->SetMachineOn(Kiln, false);
	for (int32 Second = 0; Second < FMath::CeilToInt32(AAFrost::SecondsToDieDown); ++Second)
	{
		Play(1.0);
		Says = Look(Kiln, TEXT("the fire dies down"));
		TestTrue(Says, IsDark() || Burns(AAFrost::GlowShowsFrom));
	}
	Says = Look(Kiln, TEXT("the fire is out"));
	TestTrue(Says, IsDark());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAAMachineSeenTest, "AboveAmbient.Machines.OnlyWhatIsSeenMoves", AATests::Flags)
bool FAAMachineSeenTest::RunTest(const FString& Parameters)
{
	using namespace AAMachineTests;
	AATests::FTestWorld World;
	FString Error;
	APlayerController* Player = World.LogInPlayer(Error, FVector(0.0, 0.0, 100.0));
	if (!TestNotNull(TEXT("a player"), Player))
	{
		AddError(Error);
		return false;
	}
	FAAMachineModels Models;
	AddTestModels(Models);
	AAAMachineRenderer* Renderer = SpawnRenderer(World.Get(), &Models);
	// The player looks to +X. One machine before him, one behind him, one close behind him, one too far away.
	Renderer->AddMachine(1, TEXT("saw"), FIntVector(20, 0, 0), 0);
	Renderer->AddMachine(2, TEXT("saw"), FIntVector(-40, 0, 0), 0);
	Renderer->AddMachine(3, TEXT("saw"), FIntVector(-8, 0, 0), 0);
	Renderer->AddMachine(4, TEXT("saw"), FIntVector(300, 0, 0), 0);
	FAAMachineLook On;
	On.Speed = 1.0;
	for (int32 Id = 1; Id <= 4; ++Id)
	{
		Renderer->StepMachine(Id, On, 0.1);
	}
	Player->SetControlRotation(FRotator::ZeroRotator);
	World.Tick(130);

	auto Moves = [&](int32 Id)
	{
		TArray<FAAMachineMesh> Before;
		TArray<FAAMachineMesh> After;
		Renderer->GetDrawnMeshes(Id, Before);
		World.Tick(2);
		Renderer->GetDrawnMeshes(Id, After);
		return !Before[1].Transform.Equals(After[1].Transform, 1.0e-3);
	};
	TestTrue(TEXT("a machine before the player moves"), Moves(1));
	TestFalse(TEXT("one behind him does not"), Moves(2));
	TestTrue(TEXT("one close behind him does"), Moves(3));
	TestFalse(TEXT("one too far away does not"), Moves(4));
	TestEqual(TEXT("two parts moved"), Renderer->GetMovedPartCount(), 2);

	// He turns round: the wheel behind him stands at once where it would be if he had watched it all the time.
	Player->SetControlRotation(FRotator(0.0, 180.0, 0.0));
	World.Tick(2);
	TArray<FAAMachineMesh> Meshes;
	FAAMachineNumbers Numbers;
	Renderer->GetDrawnMeshes(2, Meshes);
	Renderer->GetNumbers(2, Numbers);
	const FAAMachineModel& Saw = *Models.Find(TEXT("saw"));
	const double RunSeconds = AAMachineMotion::RunSeconds(World->GetTimeSeconds(), Numbers.Run, Numbers.Phase);
	TestTrue(TEXT("he sees it in step"), Meshes[1].Transform.Equals(AAMachine::PartTransform(Saw.Parts[0], RunSeconds, 1.0, 0.0) * AAMachine::MachineTransform(FIntVector(-40, 0, 0), Saw.Cells, 0), 1.0e-3));
	TestFalse(TEXT("and the first one stands still now"), Moves(1));
	return true;
}

#endif
