#include "AASimScenarios.h"

// PLACEHOLDER content throughout: see the note in AASimScenarios.h.

namespace
{
	struct FBuilder
	{
		FAAHeatWorld& World;
		double CellsPerMetre;
		int32 Steel;
		int32 Concrete;
		int32 Body;

		int32 C(double Metres) const { return FMath::RoundToInt32(Metres * CellsPerMetre); }

		FAACellBox Box(double X0, double Y0, double Z0, double X1, double Y1, double Z1) const
		{
			return FAACellBox(FIntVector(C(X0), C(Y0), C(Z0)), FIntVector(C(X1), C(Y1), C(Z1)));
		}

		/** A 2 x 2 x 2 m machine standing on a 1 m thick floor. */
		void Machine(double X, double Y, float Watts) const
		{
			World.AddMachine(Box(X, Y, 1.0, X + 2.0, Y + 2.0, 3.0), Watts,
				AAScenarios::MachineTWarn, AAScenarios::MachineTTrip, AAScenarios::MachineTReset, Body);
		}
	};

	bool Begin(FAAHeatWorld& World, const FAAMaterialTable& Materials, const FAAHeatParams& Params, FBuilder& Builder)
	{
		if (!World.Init(Materials, Params))
		{
			return false;
		}
		Builder.CellsPerMetre = 1.0 / static_cast<double>(Params.CellSize);
		Builder.Steel = Materials.Find(TEXT("steel"));
		Builder.Body = AAScenarios::FindMachineBody(Materials);
		Builder.Concrete = Materials.Find(TEXT("concrete"));
		return Builder.Steel >= 0 && Builder.Concrete >= 0 && Builder.Body >= 0;
	}

	/** Placeholder waste heat: 10 to 42 kW in five levels, varying from machine to machine in a fixed pattern. */
	float PlaceholderWatts(int32 Index)
	{
		return 10000.0f + 8000.0f * static_cast<float>((Index * 7 + (Index / 10) * 2) % 5);
	}
}

bool AAScenarios::BuildHall(FAAHeatWorld& World, const FAAMaterialTable& Materials, const FAAHeatParams& Params, FAAScenarioInfo* OutInfo)
{
	FBuilder B{ World };
	if (!Begin(World, Materials, Params, B))
	{
		return false;
	}

	World.EnsureChunks(B.Box(0, 0, 0, 64, 64, 16));
	World.SetMaterial(B.Box(0, 0, 0, 64, 64, 1), B.Concrete);    // floor
	World.SetMaterial(B.Box(0, 0, 1, 1, 64, 16), B.Steel);       // four walls, 1 m thick
	World.SetMaterial(B.Box(63, 0, 1, 64, 64, 16), B.Steel);
	World.SetMaterial(B.Box(0, 0, 1, 64, 1, 16), B.Steel);
	World.SetMaterial(B.Box(0, 63, 1, 64, 64, 16), B.Steel);

	// 50 machines in 10 columns and 5 rows.
	int32 Index = 0;
	for (int32 Row = 0; Row < 5; ++Row)
	{
		for (int32 Column = 0; Column < 10; ++Column)
		{
			B.Machine(5.0 + 6.0 * Column, 8.0 + 12.0 * Row, PlaceholderWatts(Index));
			++Index;
		}
	}

	if (OutInfo)
	{
		OutInfo->Name = TEXT("hall");
		OutInfo->SizeCells = FIntVector(B.C(64), B.C(64), B.C(16));
		OutInfo->SliceZ = B.C(2);
		OutInfo->NumMachines = World.NumMachines();
	}
	return World.NumMachines() == 50;
}

bool AAScenarios::BuildLarge(FAAHeatWorld& World, const FAAMaterialTable& Materials, const FAAHeatParams& Params, FAAScenarioInfo* OutInfo)
{
	FBuilder B{ World };
	if (!Begin(World, Materials, Params, B))
	{
		return false;
	}

	World.EnsureChunks(B.Box(0, 0, 0, 256, 256, 32));
	World.SetMaterial(B.Box(0, 0, 0, 256, 256, 1), B.Concrete);  // ground slab; open sky above

	// 40 clusters (8 x 5) of 25 machines (5 x 5, one every 4 m).
	int32 Index = 0;
	for (int32 ClusterRow = 0; ClusterRow < 5; ++ClusterRow)
	{
		for (int32 ClusterColumn = 0; ClusterColumn < 8; ++ClusterColumn)
		{
			const double OriginX = 16.0 + 30.0 * ClusterColumn;
			const double OriginY = 24.0 + 46.0 * ClusterRow;
			for (int32 Row = 0; Row < 5; ++Row)
			{
				for (int32 Column = 0; Column < 5; ++Column)
				{
					B.Machine(OriginX + 4.0 * Column, OriginY + 4.0 * Row, PlaceholderWatts(Index));
					++Index;
				}
			}
		}
	}

	if (OutInfo)
	{
		OutInfo->Name = TEXT("large");
		OutInfo->SizeCells = FIntVector(B.C(256), B.C(256), B.C(32));
		OutInfo->SliceZ = B.C(2);
		OutInfo->NumMachines = World.NumMachines();
	}
	return World.NumMachines() == 1000;
}

bool AAScenarios::Build(const FString& Name, FAAHeatWorld& World, const FAAMaterialTable& Materials, const FAAHeatParams& Params, FAAScenarioInfo* OutInfo)
{
	if (Name.Equals(TEXT("hall"), ESearchCase::IgnoreCase))
	{
		return BuildHall(World, Materials, Params, OutInfo);
	}
	if (Name.Equals(TEXT("large"), ESearchCase::IgnoreCase))
	{
		return BuildLarge(World, Materials, Params, OutInfo);
	}
	return false;
}

int32 AAScenarios::FindMachineBody(const FAAMaterialTable& Materials)
{
	const int32 Body = Materials.Find(TEXT("machine_body"));
	return Body >= 0 ? Body : Materials.Find(TEXT("steel"));
}

bool AAScenarios::BuildFluidBench(FAAFluidSystem& System, const FAAFluidTable& Fluids, int32 NumNetworks)
{
	System.Init(Fluids);
	const int32 Water = Fluids.Find(TEXT("water"));
	if (Water < 0 || NumNetworks < 1)
	{
		return false;
	}

	for (int32 Network = 0; Network < NumNetworks; ++Network)
	{
		int32 Count = 0;  // segments in this network
		const auto Pipe = [&](int32 A, int32 B, double Capacity, double Length)
		{
			Count += System.AddPipe(A, B, Capacity, Length) >= 0 ? 1 : 0;
		};

		// A trunk of 101 junctions. The second half is 15 m up; a pump in the middle lifts the fluid.
		const int32 MainSource = System.AddSource(Water, 0.0, 600.0, 10.0, 290.0);
		TArray<int32> Trunk;
		for (int32 Index = 0; Index <= 100; ++Index)
		{
			Trunk.Add(System.AddJunction(Water, Index < 50 ? 0.0 : 15.0));
		}
		Pipe(MainSource, Trunk[0], 600.0, 10.0);
		for (int32 Index = 0; Index < 100; ++Index)
		{
			if (Index == 49)
			{
				Count += System.AddPump(Trunk[49], Trunk[50], 600.0, 20.0) >= 0 ? 1 : 0;
			}
			else
			{
				Pipe(Trunk[Index], Trunk[Index + 1], 600.0, 5.0);
			}
		}

		// Twenty branches of four pipes, each ending in a consumer. Demand differs per network,
		// so some networks have enough for everyone and others have to share.
		const double Demand = 30.0 + 5.0 * (Network % 5);
		for (int32 Branch = 0; Branch < 20; ++Branch)
		{
			const int32 Root = Trunk[5 * Branch + 2];
			const double Height = System.GetNode(Root).Elevation;
			int32 Previous = Root;
			for (int32 Step = 0; Step < 3; ++Step)
			{
				const int32 Next = System.AddJunction(Water, Height);
				Pipe(Previous, Next, 120.0, 6.0);
				Previous = Next;
			}
			Pipe(Previous, System.AddSink(Water, Height, Demand), 120.0, 6.0);
		}

		// A tank at the far end, and a second, smaller source that reaches it through ten pipes.
		Pipe(Trunk[100], System.AddBuffer(Water, 15.0, 50.0, 25.0, 290.0), 300.0, 4.0);
		int32 Previous = System.AddSource(Water, 15.0, 100.0, 30.0, 320.0);
		for (int32 Step = 0; Step < 9; ++Step)
		{
			const int32 Next = System.AddJunction(Water, 15.0);
			Pipe(Previous, Next, 300.0, 8.0);
			Previous = Next;
		}
		Pipe(Previous, Trunk[100], 300.0, 8.0);

		// Two bypass loops beside the trunk, four pipes each.
		for (const int32 Start : { 10, 60 })
		{
			int32 Node = Trunk[Start];
			const double Height = System.GetNode(Node).Elevation;
			for (int32 Step = 0; Step < 3; ++Step)
			{
				const int32 Next = System.AddJunction(Water, Height);
				Pipe(Node, Next, 200.0, 12.0);
				Node = Next;
			}
			Pipe(Node, Trunk[Start + 10], 200.0, 12.0);
		}

		if (Count != 200)
		{
			return false;
		}
	}
	return true;
}

bool AAScenarios::BuildBeltBench(FAABeltSystem& System, int32 NumUnits)
{
	System.Init(1.0);
	if (NumUnits < 1)
	{
		return false;
	}
	int32 Count = 0;
	const auto Belt = [&](int32 From, int32 To, double ItemsPerMinute)
	{
		Count += System.AddBelt(From, To, ItemsPerMinute, 4.0) >= 0 ? 1 : 0;  // 4 m: four lots per belt
	};

	// One unit is 50 belts: 20 in a row from an input, a splitter into two branches of 10,
	// a merger, and 10 more to an output. Speeds differ from unit to unit.
	for (int32 Unit = 0; Unit < NumUnits; ++Unit)
	{
		const double Speed = 60.0 * (1 + Unit % 4);  // 60, 120, 180 or 240 lots per minute
		int32 Previous = System.AddInput(1);
		for (int32 Index = 0; Index < 20; ++Index)
		{
			const int32 Next = Index == 19 ? System.AddSplitter() : System.AddJunction();
			Belt(Previous, Next, Speed);
			Previous = Next;
		}
		const int32 Splitter = Previous;
		const int32 Merger = System.AddMerger();
		for (int32 Branch = 0; Branch < 2; ++Branch)
		{
			Previous = Splitter;
			for (int32 Index = 0; Index < 10; ++Index)
			{
				const int32 Next = Index == 9 ? Merger : System.AddJunction();
				Belt(Previous, Next, Speed / 2.0);
				Previous = Next;
			}
		}
		Previous = Merger;
		for (int32 Index = 0; Index < 10; ++Index)
		{
			const int32 Next = Index == 9 ? System.AddOutput(4) : System.AddJunction();
			Belt(Previous, Next, Speed);
			Previous = Next;
		}
	}
	return Count == NumUnits * 50;
}

void AAScenarios::DriveBeltBench(FAABeltSystem& System, const FAALot& Lot)
{
	FAALot Taken;
	for (int32 Index = 0; Index < System.NumNodes(); ++Index)
	{
		const FAABeltNode& Node = System.GetNode(Index);
		if (!Node.bAlive)
		{
			continue;
		}
		if (Node.Kind == EAABeltNodeKind::Input)
		{
			System.PushInput(Index, Lot);  // refused when the input is still full: that is backpressure
		}
		else if (Node.Kind == EAABeltNodeKind::Output)
		{
			while (System.PopOutput(Index, Taken))
			{
			}
		}
	}
}
