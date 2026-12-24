#include "AASimRooms.h"

#include "AASimArchive.h"
#include "Async/ParallelFor.h"

#include <cmath>

// Worlds with rooms (spec 004, part A): the numbers a step goes by, the step, the save and the hash.
// What stands where, and how the islands come about, is in AASimRooms.cpp.

using namespace AARooms;

// ---------------------------------------------------------------------------------------------
// Coefficients
// ---------------------------------------------------------------------------------------------

void FAAHeatWorld::FRooms::UpdateCoefficients()
{
	const FAAHeatParams& P = W.Params;
	Dx = P.CellSize;
	Area = Dx * Dx;
	const auto HalfCell = [this](double Conductivity) { return Conductivity > 0.0 ? 0.5 * Dx / Conductivity : Never; };
	AirC = W.CellHeatCapacity[0];
	InvAirC = 1.0 / AirC;
	AirHalf = HalfCell(P.AirConductivity);
	AirG = Pass(AirHalf + AirHalf);
	// Air of 1 m3/s stands for TimeScale m3/s; each m3 holds as much more or less than material 0 does as it is denser.
	WattsPerFlow = P.TimeScale * (AirDensityKelvin / W.Materials[0].Density) * (AirC / (Dx * Dx * Dx));
	SlabMaterial = W.Materials.Find(TEXT("concrete"));
	if (SlabMaterial >= 0 && (W.SolidFlags[SlabMaterial] == 0 || W.PhaseFlags[SlabMaterial] != 0))
	{
		SlabMaterial = -1;
	}
	SlabC = SlabMaterial >= 0 ? W.CellHeatCapacity[SlabMaterial] : 1.0;
	SlabHalf = SlabMaterial >= 0 ? HalfCell(W.Materials[SlabMaterial].Conductivity) : Never;
	SlabG = Pass(SlabHalf + SlabHalf);
	GroundG = Pass(SlabHalf + P.GroundResistance);
	BodyHalf.SetNum(W.NumMaterials);
	for (int32 Material = 0; Material < W.NumMaterials; ++Material)
	{
		BodyHalf[Material] = HalfCell(W.Materials[Material].Conductivity);
	}

	WallCoef.SetNum(W.WallTypes.Num());
	for (int32 Index = 0; Index < WallCoef.Num(); ++Index)
	{
		const FAAWallType& Type = W.WallTypes[Index];
		FWallCoef& Coef = WallCoef[Index];
		const int32 Standing = Coef.Standing;
		Coef = FWallCoef();
		Coef.Standing = Standing;
		Coef.Resistance = Type.Conductivity > 0.0 ? Type.Thickness / Type.Conductivity : Never;
		if (Type.HeatCapacity > 0.0)
		{
			Coef.Layers = Type.Layers;
			if (Coef.Resistance < Never)
			{
				Coef.LayerResistance = Coef.Resistance / Type.Layers;
				Coef.HalfLayer = 0.5 * Coef.LayerResistance;
			}
			Coef.LayerG = Pass(Coef.LayerResistance);
			Coef.LayerC = Type.HeatCapacity * Area / Type.Layers;
			Coef.InvLayerC = 1.0 / Coef.LayerC;
		}
	}
	FindStableDt();  // the world has just put one there that knows nothing of rooms, and nothing need be built after this
}

/**
 * The longest step that needs no substeps: as in a world without rooms, 0.9 of the step in which some
 * cell with every neighbour at 0 K would give away all it has. Goes by the machines and walls that stand.
 */
void FAAHeatWorld::FRooms::FindStableDt()
{
	const FAAHeatParams& P = W.Params;
	TArray<int32, TInlineAllocator<FAAMaterialTable::MaxMaterials>> Used;
	double LeastBody = Never;  // the smallest half cell, m2 K/W
	for (const FMachineRec& Rec : MachineList)
	{
		if (Rec.Material >= 0 && !Used.Contains(Rec.Material))
		{
			Used.Add(Rec.Material);
		}
	}
	for (const int32 Material : Used)
	{
		LeastBody = FMath::Min(LeastBody, BodyHalf[Material]);
	}
	double LeastWall = Never;  // from the surface of a wall to what holds heat behind it
	for (const FWallCoef& Coef : WallCoef)
	{
		if (Coef.Standing > 0)
		{
			LeastWall = FMath::Min(LeastWall, Coef.Layers > 0 ? Coef.HalfLayer : Coef.Resistance);
		}
	}
	// What one face passes at best, for a cell with this half and one of these behind the face.
	const auto Best = [this](double From, std::initializer_list<double> Beyond)
	{
		double Most = 0.0;
		for (const double Resistance : Beyond)
		{
			Most = FMath::Max(Most, Pass(From + Resistance));
		}
		return Most;
	};
	BestAirG = Best(AirHalf, { AirHalf, LeastBody, P.IndoorFilm + LeastWall, P.IndoorFilm + SlabHalf });
	double Limit = Never;
	const auto Hold = [&Limit](double Capacity, double Conductance)
	{
		if (Conductance > 0.0)
		{
			Limit = FMath::Min(Limit, Capacity / Conductance);
		}
	};
	Hold(AirC, 6.0 * BestAirG);
	for (const int32 Material : Used)
	{
		Hold(W.CellHeatCapacity[Material], 6.0 * Best(BodyHalf[Material], { AirHalf, LeastBody, SlabHalf, P.IndoorFilm + LeastWall }));
	}
	if (SlabMaterial >= 0)
	{
		Hold(SlabC, 6.0 * Best(SlabHalf, { SlabHalf, P.FloorResistance + P.OutdoorFilm, P.GroundResistance, P.IndoorFilm + AirHalf, LeastBody, P.IndoorFilm + LeastWall }));
	}
	const double LeastSide = FMath::Min(P.OutdoorFilm, P.IndoorFilm + FMath::Min3(AirHalf, LeastBody, SlabHalf));
	for (const FWallCoef& Coef : WallCoef)
	{
		if (Coef.Standing > 0 && Coef.Layers > 0)
		{
			const double End = Pass(LeastSide + Coef.HalfLayer);
			Hold(Coef.LayerC, Coef.Layers == 1 ? 2.0 * End : FMath::Max(End, Coef.LayerG) + Coef.LayerG);
		}
	}
	W.StabilityLimit = Limit;
	W.MaxStableDt = Limit < Never ? StabilityMargin * Limit : Never;
	W.MaxDiffusivity = Limit < Never ? Area / (6.0 * Limit) : 0.0;
}

// ---------------------------------------------------------------------------------------------
// The step
// ---------------------------------------------------------------------------------------------

void FAAHeatWorld::FRooms::Wake(FIsland& Island)
{
	// What is awake already keeps its reference: see FAAHeatWorld::WakeChunk.
	if (Island.bAsleep)
	{
		Island.bAsleep = false;
		Island.bNeedSnapshot = true;
	}
	Island.QuietSteps = 0;
}

void FAAHeatWorld::FRooms::WakeAll()
{
	for (const TUniquePtr<FIsland>& Island : Islands)
	{
		Wake(*Island);
	}
}

void FAAHeatWorld::FRooms::WakeMachine(int32 Machine)
{
	if (MachineList[Machine].Island >= 0)  // else its island is about to be put together, and awake
	{
		Wake(*Islands[MachineList[Machine].Island]);
	}
}

void FAAHeatWorld::FRooms::AmbientChanged()
{
	++Changes;
	if (FMath::Abs(W.Params.AmbientTemperature - ShownAmbient) >= W.Params.RevisionThreshold)
	{
		ShownAmbient = W.Params.AmbientTemperature;
		++AmbientRevision;
	}
}

/**
 * The air that passes openings in this substep, for every room of an island (spec 004, A3).
 *
 * To outdoors: discharge x sqrt(2 g dT / T) x Draught m3/s, where dT is the difference between the mean of
 * the room's air and outdoors and T the mean of the two; Draught holds the areas and the heights
 * (FindDraughts). Between two rooms: 0.2 A sqrt(g H dT / T) each way. The air that comes in has the
 * density of air at T, and stands for as many times more air as the time scale says.
 */
void FAAHeatWorld::FRooms::FindFlows(FIsland& Island, double Dt) const
{
	const FAAHeatParams& P = W.Params;
	const double Ambient = P.AmbientTemperature;
	const double* T = Island.T.GetData();
	for (FSpan& Span : Island.Spans)
	{
		double Sum = 0.0;
		for (int32 Node = Span.First; Node < Span.First + Span.Num; ++Node)
		{
			Sum += T[Node];
		}
		Span.Mean = Sum / Span.Num;
		Span.Flow = 0.0;
		Span.OutG = 0.0;
		Span.DoorG = 0.0;
		Span.Share = 1.0;
		if (Span.Draught > 0.0)
		{
			const double Middle = 0.5 * (Span.Mean + Ambient);
			Span.Flow = P.OpeningDischarge * Span.Draught * std::sqrt(2.0 * GravityOnEarth * FMath::Abs(Span.Mean - Ambient) / Middle);
			Span.OutG = Span.Flow * WattsPerFlow / Middle;
		}
	}
	for (FDoor& Door : Island.Doors)
	{
		FSpan& A = Island.Spans[Door.A];
		FSpan& B = Island.Spans[Door.B];
		const double Middle = 0.5 * (A.Mean + B.Mean);
		Door.G = Middle > 0.0 ? Door.Size * std::sqrt(FMath::Abs(A.Mean - B.Mean) / Middle) * WattsPerFlow / Middle : 0.0;
		A.DoorG += Door.G;
		B.DoorG += Door.G;
	}
	for (FSpan& Span : Island.Spans)
	{
		const double Most = MostAirPerStep * AirC * Span.Num / Dt;
		const double All = Span.OutG + Span.DoorG;
		Span.Share = All > Most ? Most / All : 1.0;
	}
}

/**
 * One substep. Every flow goes by the temperatures at its start; then all of them are applied at once.
 * What one side of a face loses is the very number the other side gains.
 */
void FAAHeatWorld::FRooms::StepIsland(FIsland& Island, double Dt) const
{
	const double Ambient = W.Params.AmbientTemperature;
	const double Ground = W.Params.DeepGroundTemperature;
	const int32 NumNodes = Island.T.Num();
	double* RESTRICT T = Island.T.GetData();
	double* RESTRICT D = Island.D.GetData();
	FSpan* Spans = Island.Spans.GetData();
	double ToOutdoorAir = 0.0;  // W

	FindFlows(Island, Dt);

	// The air of the rooms: mixing towards the room's mean, and what openings bring in.
	for (int32 Node = Island.FirstBody; Node < NumNodes; ++Node)
	{
		D[Node] = 0.0;
	}
	for (int32 Index = 0; Index < Island.Spans.Num(); ++Index)
	{
		FSpan& Span = Spans[Index];
		const double OutG = Span.OutG * Span.Share;
		double G = StepMixingG;                       // W/K, for one cell
		double Sum = StepMixingG * Span.Mean;         // of G x the temperature of what comes in
		G += OutG / Span.Num;
		Sum += OutG / Span.Num * Ambient;
		const double Lost = OutG * (Span.Mean - Ambient);
		Span.Openings -= Lost * Dt;
		Span.OutdoorAir += Span.Flow * Span.Share * Dt;
		Island.ThroughOpenings += Lost * Dt;
		if (Span.DoorG > 0.0)
		{
			for (const FDoor& Door : Island.Doors)
			{
				if (Door.A != Index && Door.B != Index)
				{
					continue;
				}
				const FSpan& Other = Spans[Door.A == Index ? Door.B : Door.A];
				const double DoorG = Door.G * FMath::Min(Span.Share, Other.Share);
				G += DoorG / Span.Num;
				Sum += DoorG / Span.Num * Other.Mean;
				Span.Openings += DoorG * (Other.Mean - Span.Mean) * Dt;
			}
		}
		const double Toward = G > 0.0 ? Sum / G : 0.0;
		for (int32 Node = Span.First; Node < Span.First + Span.Num; ++Node)
		{
			D[Node] = G * (Toward - T[Node]);
		}
	}

	// Machines give off their heat evenly over their cells.
	for (const FBody& Part : Island.Bodies)
	{
		const FAAMachine& Machine = W.Machines[Part.Machine];
		if (!Machine.bEnabled || Machine.State != EAAMachineState::Running || !(Machine.Speed > 0.0f) || Machine.WasteHeatWatts == 0.0f)
		{
			continue;
		}
		const double PerCell = static_cast<double>(Machine.WasteHeatWatts) * Machine.Speed / Part.Num;
		for (int32 Node = Part.First; Node < Part.First + Part.Num; ++Node)
		{
			D[Node] += PerCell;
			const int32 Span = Island.BodySpan[Node - Island.FirstBody];
			if (Span >= 0)
			{
				Spans[Span].Machines += PerCell * Dt;
			}
		}
		Island.FromMachines += PerCell * Part.Num * Dt;
	}

	// Air to air, sideways, and up: warm air rises.
	for (const FPair& Pair : Island.Side)
	{
		const double Q = AirG * (T[Pair.A] - T[Pair.B]);
		D[Pair.A] -= Q;
		D[Pair.B] += Q;
	}
	for (const FPair& Pair : Island.Up)
	{
		const double Excess = T[Pair.A] - T[Pair.B];
		const double Q = (Excess > 0.0 ? AirG + StepRisingG : AirG) * Excess;
		D[Pair.A] -= Q;
		D[Pair.B] += Q;
	}
	for (const FLink& Link : Island.Links)
	{
		const double Q = Link.G * (T[Link.A] - T[Link.B]);
		D[Link.A] -= Q;
		D[Link.B] += Q;
	}
	for (const FFloorLink& Link : Island.Floors)
	{
		const double Q = Link.G * (T[Link.A] - T[Link.B]);
		D[Link.A] -= Q;
		D[Link.B] += Q;
		if (Link.Span >= 0)
		{
			Spans[Link.Span].Floor -= Q * Dt;
		}
	}
	for (const FOutLink& Link : Island.Outside)
	{
		const double Q = Link.G * (T[Link.A] - Ambient);
		D[Link.A] -= Q;
		ToOutdoorAir += Q;
	}
	double ToGround = 0.0;
	for (const FOutLink& Link : Island.Ground)
	{
		const double Q = Link.G * (T[Link.A] - Ground);
		D[Link.A] -= Q;
		ToGround += Q;
	}

	// Walls: from the low side through the layers to the high side.
	double* RESTRICT LayerE = Island.LayerE.GetData();
	double* RESTRICT LayerT = Island.LayerT.GetData();
	const auto Sides = [&](const FRun& Run, double FromLow, double ToHigh)
	{
		if (Run.A >= 0)
		{
			D[Run.A] -= FromLow;
		}
		else
		{
			ToOutdoorAir -= FromLow;
		}
		if (Run.B >= 0)
		{
			D[Run.B] += ToHigh;
		}
		else
		{
			ToOutdoorAir += ToHigh;
		}
		if (Run.SpanA >= 0)
		{
			Spans[Run.SpanA].Walls -= FromLow * Dt;
		}
		if (Run.SpanB >= 0)
		{
			Spans[Run.SpanB].Walls += ToHigh * Dt;
		}
	};
	for (const FRun& Run : Island.Runs)
	{
		const FWallCoef& Coef = WallCoef[Run.Type];
		double* RESTRICT E = LayerE + Run.First;
		double* RESTRICT L = LayerT + Run.First;
		const int32 Last = Coef.Layers - 1;
		const double FromLow = Run.Ga * ((Run.A >= 0 ? T[Run.A] : Ambient) - L[0]);
		const double ToHigh = Run.Gb * (L[Last] - (Run.B >= 0 ? T[Run.B] : Ambient));
		double In = FromLow;
		for (int32 Layer = 0; Layer < Last; ++Layer)
		{
			const double Out = Coef.LayerG * (L[Layer] - L[Layer + 1]);
			E[Layer] += (In - Out) * Dt;
			L[Layer] = E[Layer] * Coef.InvLayerC;
			In = Out;
		}
		E[Last] += (In - ToHigh) * Dt;
		L[Last] = E[Last] * Coef.InvLayerC;
		Sides(Run, FromLow, ToHigh);
	}
	for (const FRun& Run : Island.Bare)
	{
		const double Q = Run.Ga * ((Run.A >= 0 ? T[Run.A] : Ambient) - (Run.B >= 0 ? T[Run.B] : Ambient));
		Sides(Run, Q, Q);
	}

	double* RESTRICT E = Island.E.GetData();
	const double* RESTRICT InvC = Island.InvC.GetData();
	constexpr double Highest = AALimits::MaxTemperature;
	bool bInRange = true;
	for (int32 Node = 0; Node < NumNodes; ++Node)
	{
		E[Node] += D[Node] * Dt;
		T[Node] = E[Node] * InvC[Node];
		bInRange &= T[Node] >= 0.0 && T[Node] <= Highest;
	}
	Island.ToOutdoorAir += ToOutdoorAir * Dt;
	Island.ToGround += ToGround * Dt;
	if (!bInRange)
	{
		// Only a machine with absurd watts gets here. A cell holds no less than nothing and no more than
		// at the highest temperature there is; what is too much or too little is booked as gone outdoors.
		for (int32 Node = 0; Node < NumNodes; ++Node)
		{
			if (!(T[Node] >= 0.0 && T[Node] <= Highest))
			{
				const double Held = T[Node] > Highest ? Highest / InvC[Node] : 0.0;
				Island.ToOutdoorAir += E[Node] - Held;
				E[Node] = Held;
				T[Node] = FMath::Min(Held * InvC[Node], Highest);
			}
		}
	}
}

/** How far the island has moved from its reference: see FAAHeatParams::SleepThreshold. */
void FAAHeatWorld::FRooms::MeasureRest(FIsland& Island) const
{
	const int32 NumNodes = Island.T.Num();
	const float* Reference = Island.Reference.GetData();
	float Largest = 0.0f;
	const auto Measure = [&Largest](const TArray<double>& Kelvin, const float* From)
	{
		const double* T = Kelvin.GetData();
		for (int32 Index = 0; Index < Kelvin.Num(); ++Index)
		{
			const float Delta = FMath::Abs(static_cast<float>(T[Index]) - From[Index]);
			Largest = Delta > Largest ? Delta : Largest;
		}
	};
	Measure(Island.T, Reference);
	Measure(Island.LayerT, Reference + NumNodes);
	Island.MaxDelta = Largest;
}

double FAAHeatWorld::FRooms::BodyIn(const FIsland& Island, const FBody& Part) const
{
	double Sum = 0.0;
	for (int32 Node = Part.First; Node < Part.First + Part.Num; ++Node)
	{
		Sum += Island.T[Node];
	}
	return Sum / Part.Num;
}

double FAAHeatWorld::FRooms::FeltIn(const FIsland& Island, const FBody& Part) const
{
	const int32 Faces = Part.NumFelt + Part.FeltOutdoors;
	if (Faces == 0)
	{
		return BodyIn(Island, Part);
	}
	double Sum = Part.FeltOutdoors * static_cast<double>(W.Params.AmbientTemperature);
	for (int32 Index = Part.FirstFelt; Index < Part.FirstFelt + Part.NumFelt; ++Index)
	{
		Sum += Island.T[Island.Felt[Index]];
	}
	return Sum / Faces;
}

void FAAHeatWorld::FRooms::Step(double Dt, int32 Substeps)
{
	Refresh();
	const FAAHeatParams& P = W.Params;
	const bool bSleep = P.bEnableSleeping;
	const double Ambient = P.AmbientTemperature;
	const double DtSub = Dt / Substeps;

	// Conduction takes at most 0.9 of an air cell's heat in a substep, by the choice of the substep. Of what is
	// left up to 0.95 rising air may take half, and mixing the rest: so no setting, however extreme, takes a cell
	// below 0 K. At 1 m cells and 0.1 s neither comes near that.
	const double Conducted = 6.0 * BestAirG * DtSub * InvAirC;
	const double Rising = FMath::Min(P.BuoyancyDiffusivity * DtSub / Area, 0.5 * FMath::Max(0.95 - Conducted, 0.0));
	StepRisingG = Rising * AirC / DtSub;
	StepMixingG = P.MixingSeconds > 0.0 ? FMath::Min(1.0 / P.MixingSeconds, FMath::Max(0.95 - Conducted - Rising, 0.0) / DtSub) * AirC : 0.0;

	Active.Reset();
	int64 Work = 0;
	for (const int32 Index : Order)
	{
		FIsland& Island = *Islands[Index];
		const double Moved = FMath::Abs(Ambient - Island.AmbientAtRest);
		if (Island.bAsleep && (!bSleep || (Moved > 0.0 && Moved >= P.AmbientWakeThreshold)))
		{
			Wake(Island);
		}
		if (!Island.bAsleep)
		{
			Active.Add(Index);
			Work += Island.T.Num() + Island.LayerT.Num();
		}
	}
	if (Active.Num() == 0)
	{
		return;
	}
	++Changes;

	// Islands know nothing of each other, so it doesn't matter which is stepped where and when.
	const bool bParallel = P.bParallel && Active.Num() > 1 && Work >= LeastParallelWork;
	ParallelFor(Active.Num(), [&](int32 Slot)
	{
		FIsland& Island = *Islands[Active[Slot]];
		if (bSleep && Island.bNeedSnapshot)
		{
			const int32 NumNodes = Island.T.Num();
			Island.Reference.SetNumUninitialized(NumNodes + Island.LayerT.Num());
			for (int32 Node = 0; Node < NumNodes; ++Node)
			{
				Island.Reference[Node] = static_cast<float>(Island.T[Node]);
			}
			for (int32 Layer = 0; Layer < Island.LayerT.Num(); ++Layer)
			{
				Island.Reference[NumNodes + Layer] = static_cast<float>(Island.LayerT[Layer]);
			}
			Island.bNeedSnapshot = false;
		}
		Island.FromMachines = Island.ToOutdoorAir = Island.ThroughOpenings = Island.ToGround = 0.0;
		for (FSpan& Span : Island.Spans)
		{
			Span.Machines = Span.Walls = Span.Floor = Span.Openings = Span.OutdoorAir = 0.0;
		}
		for (int32 Sub = 0; Sub < Substeps; ++Sub)
		{
			StepIsland(Island, DtSub);
		}
		Island.AmbientAtRest = W.Params.AmbientTemperature;
		if (bSleep)
		{
			MeasureRest(Island);
		}
	}, bParallel ? EParallelForFlags::None : EParallelForFlags::ForceSingleThread);

	// The books, in the order of the islands, so the sums are the same bits however it was stepped.
	for (const int32 Index : Active)
	{
		FIsland& Island = *Islands[Index];
		W.EnergyFromMachines += Island.FromMachines;
		W.EnergyThroughOpenings += Island.ThroughOpenings;
		W.EnergyToGround += Island.ToGround;
		W.EnergyLostToAmbient += Island.ToOutdoorAir + Island.ThroughOpenings + Island.ToGround;
		for (const FSpan& Span : Island.Spans)
		{
			FRoomRec& Rec = RoomList[Span.Room];
			Rec.Info.WattsFromMachines = (Span.Machines + Rec.PendingJoules) / Dt;
			Rec.Info.WattsThroughWalls = Span.Walls / Dt;
			Rec.Info.WattsThroughFloor = Span.Floor / Dt;
			Rec.Info.WattsThroughOpenings = Span.Openings / Dt;
			Rec.Info.OutdoorAir = Span.OutdoorAir / Dt;
			Rec.PendingJoules = 0.0;
		}
	}

	// Machines respond to the air around them (A4), and an island falls asleep once it has been quiet for long enough.
	const int32 QuietNeeded = FMath::Max(P.SleepAfterSteps, 1);
	for (const int32 Index : Active)
	{
		FIsland& Island = *Islands[Index];
		for (const FBody& Part : Island.Bodies)
		{
			FAAMachine& Machine = W.Machines[Part.Machine];
			Machine.BodyTemperature = static_cast<float>(BodyIn(Island, Part));
			if (W.RespondToTemperature(Machine, static_cast<float>(FeltIn(Island, Part))))
			{
				Wake(Island);
			}
		}
		if (!bSleep)
		{
			continue;
		}
		if (Island.MaxDelta < P.SleepThreshold)
		{
			Island.QuietSteps = FMath::Min(Island.QuietSteps + 1, MAX_int32 - 1);
			Island.bAsleep = Island.QuietSteps >= QuietNeeded;
		}
		else
		{
			Island.QuietSteps = 0;
			Island.bNeedSnapshot = true;
		}
	}
}

double FAAHeatWorld::FRooms::BodyKelvin(int32 Machine) const
{
	double Sum = 0.0;
	int32 Count = 0;
	const FAACellBox& Box = W.Machines[Machine].Box;
	for (int32 Z = Box.Min.Z; Z < Box.Max.Z; ++Z)
	{
		for (int32 Y = Box.Min.Y; Y < Box.Max.Y; ++Y)
		{
			for (int32 X = Box.Min.X; X < Box.Max.X; ++X, ++Count)
			{
				Sum += CellKelvin(Find(FIntVector(X, Y, Z)));
			}
		}
	}
	return Sum / Count;
}

// ---------------------------------------------------------------------------------------------
// Reading
// ---------------------------------------------------------------------------------------------

double FAAHeatWorld::FRooms::GetTotalEnergy()
{
	Refresh();
	double Total = 0.0;
	for (const int32 Index : Order)
	{
		double Sum = 0.0;
		for (const double Joules : Islands[Index]->E)
		{
			Sum += Joules;
		}
		for (const double Joules : Islands[Index]->LayerE)
		{
			Sum += Joules;
		}
		Total += Sum;
	}
	return Total;
}

void FAAHeatWorld::FRooms::AddStats(FAAHeatStats& Stats)
{
	Refresh();
	Stats.NumChunks = SiteMap.Num();
	Stats.AllocatedBytes += static_cast<int64>(SiteMap.Num()) * sizeof(FSite) + static_cast<int64>(Columns.Num()) * sizeof(FColumn) + Walls.GetAllocatedSize();
	for (const int32 Index : Order)
	{
		const FIsland& Island = *Islands[Index];
		(Island.bAsleep ? Stats.NumAsleep : Stats.NumAwake) += 1;
		Stats.NumCells += Island.T.Num();
		Stats.NumWallLayers += Island.LayerT.Num();
		Stats.AllocatedBytes += sizeof(FIsland) + Island.Where.GetAllocatedSize() + 4 * Island.T.GetAllocatedSize() + 2 * Island.LayerT.GetAllocatedSize() +
			Island.Side.GetAllocatedSize() + Island.Up.GetAllocatedSize() + Island.Links.GetAllocatedSize() + Island.Floors.GetAllocatedSize() +
			Island.Outside.GetAllocatedSize() + Island.Ground.GetAllocatedSize() + Island.Runs.GetAllocatedSize() + Island.Bare.GetAllocatedSize() + Island.Reference.GetAllocatedSize();
	}
	for (const FRoomRec& Rec : RoomList)
	{
		Stats.NumRooms += Rec.Info.bAlive ? 1 : 0;
		Stats.AllocatedBytes += sizeof(FRoomRec) + Rec.Cells.GetAllocatedSize() + Rec.Bodies.GetAllocatedSize();
	}
	for (const FOpeningRec& Rec : Openings)
	{
		Stats.NumOpenings += Rec.Info.bAlive ? 1 : 0;
	}
}

float FAAHeatWorld::FRooms::ShownKelvin(const FSite& Site, int32 Cell) const
{
	return Site.Island[Cell] >= 0 ? static_cast<float>(Islands[Site.Island[Cell]]->T[Site.Node[Cell]]) : W.Params.AmbientTemperature;
}

void FAAHeatWorld::FRooms::CopyChunk(const FIntVector& Chunk, float* Out)
{
	Refresh();
	const int32 Index = FindSite(Chunk);
	for (int32 Cell = 0; Cell < CS3; ++Cell)
	{
		Out[Cell] = Index >= 0 ? ShownKelvin(*Sites[Index], Cell) : W.Params.AmbientTemperature;
	}
}

uint32 FAAHeatWorld::FRooms::GetChunkRevision(const FIntVector& Chunk)
{
	Refresh();
	uint32 Revision = W.RevisionBase + AmbientRevision;
	const int32 Index = FindSite(Chunk);
	if (Index >= 0)
	{
		FSite& Site = *Sites[Index];
		if (Site.ShownAt != Changes)
		{
			// Something has moved somewhere since somebody last asked. Only those chunks are looked at that are asked for.
			Site.ShownAt = Changes;
			bool bMoved = false;
			for (int32 Cell = 0; Cell < CS3 && !bMoved; ++Cell)
			{
				bMoved = !(FMath::Abs(ShownKelvin(Site, Cell) - Site.Shown[Cell]) < W.Params.RevisionThreshold);
			}
			if (bMoved)
			{
				++Site.Revision;
				for (int32 Cell = 0; Cell < CS3; ++Cell)
				{
					Site.Shown[Cell] = ShownKelvin(Site, Cell);
				}
			}
		}
		Revision += Site.Revision;
	}
	HighestRevision = FMath::Max(HighestRevision, Revision);
	return Revision;
}

void FAAHeatWorld::FRooms::Hash(TFunctionRef<void(const void*, int64)> Mix)
{
	Refresh();
	TArray<uint64> Keys;
	const auto MixArray = [&Mix](const auto& Array) { Mix(Array.GetData(), static_cast<int64>(Array.Num()) * Array.GetTypeSize()); };
	for (const int32 Index : Order)
	{
		const FIsland& Island = *Islands[Index];
		Keys.Reset();
		Keys.Add(Island.Key);
		Keys.Add(Island.FirstBody);
		Keys.Add(Island.FirstSlab);
		for (const FRef& Ref : Island.Where)
		{
			Keys.Add(CellKey(CellOf(Ref)));
		}
		for (const TArray<FRun>* Runs : { &Island.Runs, &Island.Bare })
		{
			for (const FRun& Run : *Runs)
			{
				const FWall& Wall = Walls[Run.Wall];
				Keys.Add((CellKey(Wall.Cell) << 2) | Wall.Axis);
				Keys.Add((static_cast<uint64>(static_cast<uint32>(Wall.Opening)) << 32) | Wall.Type);
			}
		}
		Keys.Add((static_cast<uint64>(static_cast<uint32>(Island.QuietSteps)) << 1) | (Island.bAsleep ? 1 : 0));
		MixArray(Keys);
		MixArray(Island.E);
		MixArray(Island.LayerE);
		Mix(&Island.AmbientAtRest, sizeof(float));
	}
	for (int32 Index = 0; Index < RoomList.Num(); ++Index)
	{
		const FRoomRec& Rec = RoomList[Index];
		if (Rec.Info.bAlive)
		{
			const uint64 Place[2] = { static_cast<uint64>(Index), CellKey(Rec.Info.Cell) };
			const double Numbers[6] = { Rec.Info.WattsFromMachines, Rec.Info.WattsThroughWalls, Rec.Info.WattsThroughFloor, Rec.Info.WattsThroughOpenings, Rec.Info.OutdoorAir, Rec.PendingJoules };
			Mix(Place, sizeof(Place));
			Mix(Numbers, sizeof(Numbers));
		}
	}
	for (const FOpeningRec& Rec : Openings)
	{
		const int32 Numbers[10] = { Rec.Info.bAlive ? 1 : 0, Rec.Info.bOpen ? 1 : 0, static_cast<int32>(Rec.Info.Axis), Rec.Info.WallType,
			Rec.Info.Cells.Min.X, Rec.Info.Cells.Min.Y, Rec.Info.Cells.Min.Z, Rec.Info.Cells.Max.X, Rec.Info.Cells.Max.Y, Rec.Info.Cells.Max.Z };
		const double Sizes[3] = { Rec.Info.Area, Rec.Info.Height, Rec.Info.Middle };
		Mix(Numbers, sizeof(Numbers));
		Mix(Sizes, sizeof(Sizes));
	}
	Mix(&W.Params.AmbientTemperature, sizeof(float));
	Mix(&W.Params.DeepGroundTemperature, sizeof(float));
	Mix(&W.EnergyFromBuilding, sizeof(double));
	Mix(&W.EnergyThroughOpenings, sizeof(double));
	Mix(&W.EnergyToGround, sizeof(double));
}

// ---------------------------------------------------------------------------------------------
// Save and load
// ---------------------------------------------------------------------------------------------

/**
 * What stands is saved as places. Rooms and islands are worked out again from it when loading, by the same
 * code as ever, and come out in the same order: so what they hold is saved as plain lists in that order.
 */
bool FAAHeatWorld::FRooms::Serialize(FArchive& Ar)
{
	const bool bLoading = Ar.IsLoading();
	const auto ReadCount = [&Ar, bLoading](int32& Count, int64 MinBytesEach)
	{
		Ar << Count;
		return !bLoading || (!Ar.IsError() && AASim::CountFitsInArchive(Ar, Count, MinBytesEach));
	};
	if (!bLoading)
	{
		Refresh();
	}

	// Foundations
	TArray<FIntVector> Slabs;
	for (int32 Slot = 0; !bLoading && Slot < Order.Num(); ++Slot)
	{
		const FIsland& Island = *Islands[Order[Slot]];
		for (int32 Node = Island.FirstSlab; Node < Island.Where.Num(); ++Node)
		{
			Slabs.Add(CellOf(Island.Where[Node]));
		}
	}
	int32 SlabCount = Slabs.Num();
	if (!ReadCount(SlabCount, sizeof(FIntVector)))
	{
		return false;
	}
	for (int32 Index = 0; Index < SlabCount; ++Index)
	{
		FIntVector Cell = bLoading ? FIntVector::ZeroValue : Slabs[Index];
		Ar << Cell;
		if (bLoading && (Ar.IsError() || !CoordOk(Cell) || IsFoundation(Cell) || AddFoundation(FAACellBox(Cell, Cell + FIntVector(1, 1, 1))) != 1))
		{
			return false;
		}
	}

	// Machines: the world has read all but what their bodies are made of.
	if (bLoading)
	{
		MachineList.Reset();
		MachineList.SetNum(W.Machines.Num());
	}
	for (int32 Index = 0; Index < W.Machines.Num(); ++Index)
	{
		if (!W.Machines[Index].bAlive)
		{
			continue;
		}
		int32 Material = MachineList[Index].Material;
		Ar << Material;
		if (bLoading)
		{
			if (Ar.IsError() || !CanPlaceMachine(W.Machines[Index].Box, Material))
			{
				return false;
			}
			MachineAdded(Index, Material);
		}
	}

	// Walls that belong to no opening
	TArray<int32> Standing;
	for (int32 Index = 0; !bLoading && Index < Walls.Num(); ++Index)
	{
		if (Walls[Index].bAlive && Walls[Index].Opening < 0)
		{
			Standing.Add(Index);
		}
	}
	const auto WallKey = [this](int32 Wall) { return (CellKey(Walls[Wall].Cell) << 2) | Walls[Wall].Axis; };
	Standing.Sort([&WallKey](int32 A, int32 B) { return WallKey(A) < WallKey(B); });
	int32 WallNum = Standing.Num();
	if (!ReadCount(WallNum, sizeof(FIntVector) + 2))
	{
		return false;
	}
	for (int32 Index = 0; Index < WallNum; ++Index)
	{
		FWall Wall = bLoading ? FWall() : Walls[Standing[Index]];
		Ar << Wall.Cell << Wall.Axis << Wall.Type;
		if (bLoading)
		{
			if (Ar.IsError() || !CoordOk(Wall.Cell) || !CanBuildOn(FAACellBox(Wall.Cell, Wall.Cell + FIntVector(1, 1, 1))) || Wall.Axis > 2 || !WallCoef.IsValidIndex(Wall.Type) || WallAt(Wall.Cell, Wall.Axis) >= 0)
			{
				return false;
			}
			PutWall(Wall.Cell, Wall.Axis, Wall.Type, -1);
		}
	}

	// Openings, with the places of those that were taken away
	int32 OpeningNum = Openings.Num();
	if (!ReadCount(OpeningNum, 1) || OpeningNum > AALimits::MaxOpenings)
	{
		return false;
	}
	if (bLoading)
	{
		Openings.SetNum(OpeningNum);
	}
	for (int32 Index = 0; Index < OpeningNum; ++Index)
	{
		FAAOpening Info = Openings[Index].Info;
		uint8 Flags = (Info.bAlive ? 1 : 0) | (Info.bOpen ? 2 : 0);
		uint8 Axis = static_cast<uint8>(Info.Axis);
		Ar << Flags;
		if (Flags == 0)
		{
			continue;  // taken away
		}
		Ar << Info.Cells.Min << Info.Cells.Max << Axis << Info.WallType << Info.Area << Info.Height << Info.Middle;
		if (bLoading)
		{
			Info.Axis = static_cast<EAAAxis>(Axis);
			Info.bOpen = (Flags & 2) != 0;
			if (Ar.IsError() || (Flags != 1 && Flags != 3) || !OpeningOk(Info))
			{
				return false;
			}
			PutOpening(Index, Info);
		}
	}

	// Rooms: which index each one has, and what it said about its last step
	TArray<int32> Living;
	for (int32 Index = 0; !bLoading && Index < RoomList.Num(); ++Index)
	{
		if (RoomList[Index].Info.bAlive)
		{
			Living.Add(Index);
		}
	}
	int32 RoomNum = Living.Num();
	if (!ReadCount(RoomNum, sizeof(int32) + 7 * sizeof(double)))
	{
		return false;
	}
	TMap<uint64, int32> Indexes;
	TArray<FRoomRec> Loaded;
	TSet<int32> Taken;
	for (int32 Slot = 0; Slot < RoomNum; ++Slot)
	{
		FRoomRec Rec;
		int32 Index = -1;
		uint64 Key = 0;
		if (!bLoading)
		{
			Index = Living[Slot];
			Rec.Info = RoomList[Index].Info;
			Rec.PendingJoules = RoomList[Index].PendingJoules;
			Key = CellKey(Rec.Info.Cell);
		}
		Ar << Index << Key << Rec.Info.WattsFromMachines << Rec.Info.WattsThroughWalls << Rec.Info.WattsThroughFloor << Rec.Info.WattsThroughOpenings << Rec.Info.OutdoorAir << Rec.PendingJoules;
		if (bLoading)
		{
			const bool bNumbers = FMath::IsFinite(Rec.Info.WattsFromMachines) && FMath::IsFinite(Rec.Info.WattsThroughWalls) && FMath::IsFinite(Rec.Info.WattsThroughFloor) &&
				FMath::IsFinite(Rec.Info.WattsThroughOpenings) && FMath::IsFinite(Rec.Info.OutdoorAir) && FMath::IsFinite(Rec.PendingJoules);
			bool bKnown = false;
			Taken.Add(Index, &bKnown);
			if (Ar.IsError() || !bNumbers || Index < 0 || Index >= MaxRoomIndex || bKnown || Indexes.Contains(Key))
			{
				return false;
			}
			Indexes.Add(Key, Index);
			Loaded.Add(MoveTemp(Rec));
		}
	}
	if (bLoading)
	{
		bDirty = true;
		RoomIndexes = &Indexes;
		Refresh();
		RoomIndexes = nullptr;
		// The rooms that stand have to be the ones that were saved.
		int32 Alive = 0;
		for (const FRoomRec& Rec : RoomList)
		{
			Alive += Rec.Info.bAlive ? 1 : 0;
		}
		if (Alive != RoomNum)
		{
			return false;
		}
		int32 Slot = 0;
		for (const TPair<uint64, int32>& Saved : Indexes)  // in the order they were added
		{
			if (!RoomList.IsValidIndex(Saved.Value) || !RoomList[Saved.Value].Info.bAlive || CellKey(RoomList[Saved.Value].Info.Cell) != Saved.Key)
			{
				return false;
			}
			FRoomRec& Rec = RoomList[Saved.Value];
			const FAARoom& From = Loaded[Slot].Info;
			Rec.Info.WattsFromMachines = From.WattsFromMachines;
			Rec.Info.WattsThroughWalls = From.WattsThroughWalls;
			Rec.Info.WattsThroughFloor = From.WattsThroughFloor;
			Rec.Info.WattsThroughOpenings = From.WattsThroughOpenings;
			Rec.Info.OutdoorAir = From.OutdoorAir;
			Rec.PendingJoules = Loaded[Slot].PendingJoules;
			++Slot;
		}
	}
	return SerializeIslands(Ar) && !Ar.IsError();
}

bool FAAHeatWorld::FRooms::SerializeIslands(FArchive& Ar)
{
	const bool bLoading = Ar.IsLoading();
	int32 IslandNum = Order.Num();
	Ar << IslandNum;
	if (Ar.IsError() || IslandNum != Order.Num())
	{
		return false;
	}
	const auto KelvinOk = [](double Kelvin) { return AALimits::InRange(Kelvin, 0.0, AALimits::MaxLoadedTemperature); };
	for (const int32 Index : Order)
	{
		FIsland& Island = *Islands[Index];
		int32 NumNodes = Island.T.Num();
		int32 NumLayers = Island.LayerT.Num();
		Ar << NumNodes << NumLayers;
		if (Ar.IsError() || NumNodes != Island.T.Num() || NumLayers != Island.LayerT.Num() || (bLoading && !AASim::CountFitsInArchive(Ar, static_cast<int64>(NumNodes) + NumLayers, sizeof(double))))
		{
			return false;
		}
		Ar.Serialize(Island.E.GetData(), static_cast<int64>(NumNodes) * sizeof(double));
		Ar.Serialize(Island.LayerE.GetData(), static_cast<int64>(NumLayers) * sizeof(double));
		uint8 Flags = (Island.bAsleep ? 1 : 0) | (Island.bNeedSnapshot ? 2 : 0);
		Ar << Flags << Island.QuietSteps << Island.AmbientAtRest;
		if (Ar.IsError() || Flags > 3 || Island.QuietSteps < 0 || !KelvinOk(Island.AmbientAtRest))
		{
			return false;
		}
		if (bLoading)
		{
			Island.bAsleep = (Flags & 1) != 0;
			Island.bNeedSnapshot = (Flags & 2) != 0;
			// Written so that NaN fails.
			for (int32 Node = 0; Node < NumNodes; ++Node)
			{
				Island.T[Node] = Island.E[Node] * Island.InvC[Node];
				if (!KelvinOk(Island.T[Node]))
				{
					return false;
				}
			}
			for (const FRun& Run : Island.Runs)
			{
				const FWallCoef& Coef = WallCoef[Run.Type];
				for (int32 Layer = Run.First; Layer < Run.First + Coef.Layers; ++Layer)
				{
					Island.LayerT[Layer] = Island.LayerE[Layer] * Coef.InvLayerC;
					if (!KelvinOk(Island.LayerT[Layer]))
					{
						return false;
					}
				}
			}
		}
		if (Flags == 0)
		{
			// Awake, with a reference: the sleep test goes on from the same one.
			Island.Reference.SetNumZeroed(NumNodes + NumLayers);
			Ar.Serialize(Island.Reference.GetData(), static_cast<int64>(Island.Reference.Num()) * sizeof(float));
			for (const float Kelvin : Island.Reference)
			{
				if (Ar.IsError() || !KelvinOk(Kelvin))
				{
					return false;
				}
			}
		}
	}
	return true;
}
