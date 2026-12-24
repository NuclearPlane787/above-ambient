#include "AASimRooms.h"

#include "Algo/Reverse.h"

#include <cmath>
#include <type_traits>

// Worlds with rooms (FAAHeatParams::bRooms; spec 004, part A): what stands where, which cells make a
// room, and the islands that are stepped. The step itself is in AASimRoomsStep.cpp.

using namespace AARooms;

namespace
{
	/** Something, and the number it is sorted by. */
	template <typename Type>
	struct TKeyed
	{
		uint64 Key;
		Type Value;
	};

	/**
	 * Sorts by Key, the lowest first. Goes through the bytes of the keys from the lowest up and leaves out those that all
	 * keys have in common. Keys are places, so that leaves three to five: several times faster than comparing them.
	 */
	template <typename Type>
	void SortByKey(TArray<TKeyed<Type>>& Items)
	{
		uint64 Differ = 0;
		for (const TKeyed<Type>& Item : Items)
		{
			Differ |= Item.Key ^ Items[0].Key;
		}
		TArray<TKeyed<Type>> Sorted;
		Sorted.SetNumUninitialized(Items.Num());
		for (int32 Shift = 0; Shift < 64; Shift += 8)
		{
			if (((Differ >> Shift) & 0xFF) == 0)
			{
				continue;
			}
			int32 Next[256] = {};  // how many have each byte, then where the next one with it goes
			for (const TKeyed<Type>& Item : Items)
			{
				++Next[(Item.Key >> Shift) & 0xFF];
			}
			int32 Sum = 0;
			for (int32& Count : Next)
			{
				Sum += Count;
				Count = Sum - Count;
			}
			TKeyed<Type>* To = Sorted.GetData();
			for (const TKeyed<Type>& Item : Items)
			{
				To[Next[(Item.Key >> Shift) & 0xFF]++] = Item;
			}
			Swap(Items, Sorted);
		}
	}

	/**
	 * Calls Func for each of these faces, or axes, with its number as a constant: Next and WallOn then come down to a few
	 * instructions, and there is nothing to look up. A return in Func goes on with the next one.
	 */
	template <int32... Numbers, typename FuncType>
	FORCEINLINE void ForEachOf(FuncType&& Func)
	{
		(Func(std::integral_constant<int32, Numbers>()), ...);
	}

	/** The cell on the other side of each face. */
	const FIntVector Toward[6] = { FIntVector(-1, 0, 0), FIntVector(1, 0, 0), FIntVector(0, -1, 0), FIntVector(0, 1, 0), FIntVector(0, 0, -1), FIntVector(0, 0, 1) };
}

// ---------------------------------------------------------------------------------------------
// The calls of the heat world
// ---------------------------------------------------------------------------------------------

FAAOpening FAAOpening::OnFaces(const FAACellBox& Cells, EAAAxis Axis, int32 WallType, bool bOpen, float CellSize)
{
	FAAOpening Opening;
	Opening.Cells = Cells;
	Opening.Axis = Axis;
	Opening.WallType = WallType;
	Opening.bOpen = bOpen;
	const double Edge = CellSize;
	Opening.Area = static_cast<double>(Cells.NumCells()) * Edge * Edge;
	if (Axis == EAAAxis::Z)
	{
		// Flat: the faces lie at the bottom of the cells.
		Opening.Height = 0.0;
		Opening.Middle = Cells.Min.Z * Edge;
	}
	else
	{
		Opening.Height = (static_cast<double>(Cells.Max.Z) - Cells.Min.Z) * Edge;
		Opening.Middle = 0.5 * (static_cast<double>(Cells.Max.Z) + Cells.Min.Z) * Edge;
	}
	return Opening;
}

void FAAHeatWorld::SetDeepGroundTemperature(float Kelvin)
{
	if (Kelvin > 0.0f && Kelvin <= AALimits::MaxTemperature && Kelvin != Params.DeepGroundTemperature)
	{
		Params.DeepGroundTemperature = Kelvin;
		if (Rooms.IsValid())
		{
			Rooms->WakeAll();
		}
	}
}

bool FAAHeatWorld::GetWallFaceTemperature(const FIntVector& From, EAAAxis Axis, bool bHighFace, float& OutKelvin) const
{
	return Rooms.IsValid() && Rooms->GetWallFaceTemperature(From, static_cast<int32>(Axis), bHighFace, OutKelvin);
}

void FAAHeatWorld::SetWallTemperature(const FAACellBox& Cells, EAAAxis Axis, float Kelvin)
{
	if (Rooms.IsValid() && AALimits::InRange(Kelvin, 0.0, AALimits::MaxTemperature))
	{
		Rooms->SetWallTemperature(Cells, static_cast<int32>(Axis), Kelvin);
	}
}

int32 FAAHeatWorld::AddFoundation(const FAACellBox& Cells)
{
	return Rooms.IsValid() ? Rooms->AddFoundation(Cells) : 0;
}

int32 FAAHeatWorld::RemoveFoundation(const FAACellBox& Cells)
{
	return Rooms.IsValid() ? Rooms->RemoveFoundation(Cells) : 0;
}

bool FAAHeatWorld::IsFoundation(const FIntVector& Cell) const
{
	return Rooms.IsValid() && Rooms->IsFoundation(Cell);
}

int32 FAAHeatWorld::AddOpening(const FAAOpening& Opening)
{
	return Rooms.IsValid() ? Rooms->AddOpening(Opening) : -1;
}

void FAAHeatWorld::SetOpeningOpen(int32 Opening, bool bOpen)
{
	if (Rooms.IsValid())
	{
		Rooms->SetOpeningOpen(Opening, bOpen);
	}
}

void FAAHeatWorld::RemoveOpening(int32 Opening)
{
	if (Rooms.IsValid())
	{
		Rooms->RemoveOpening(Opening);
	}
}

int32 FAAHeatWorld::NumOpenings() const
{
	return Rooms.IsValid() ? Rooms->NumOpenings() : 0;
}

const FAAOpening& FAAHeatWorld::GetOpening(int32 Opening) const
{
	static const FAAOpening None;
	return Rooms.IsValid() ? Rooms->GetOpening(Opening) : None;
}

int32 FAAHeatWorld::GetRoomAt(const FIntVector& Cell) const
{
	return Rooms.IsValid() ? Rooms->GetRoomAt(Cell) : -1;
}

int32 FAAHeatWorld::NumRooms() const
{
	return Rooms.IsValid() ? Rooms->NumRooms() : 0;
}

const FAARoom& FAAHeatWorld::GetRoom(int32 Room) const
{
	static const FAARoom None;
	return Rooms.IsValid() ? Rooms->GetRoom(Room) : None;
}

bool FAAHeatWorld::FindWayOut(const FIntVector& Cell, TArray<FIntVector>& OutPath) const
{
	OutPath.Reset();
	return Rooms.IsValid() && Rooms->FindWayOut(Cell, OutPath);
}

bool FAAHeatWorld::FindGap(const TArray<FIntVector>& Way, FIntVector& OutCell, EAAAxis& OutAxis) const
{
	int32 Axis = 0;
	if (!Rooms.IsValid() || !Rooms->FindGap(Way, OutCell, Axis))
	{
		return false;
	}
	OutAxis = static_cast<EAAAxis>(Axis);
	return true;
}

int32 FAAHeatWorld::GetBodyMaterial(double HeatMassKg, int64 NumCells)
{
	if (!IsInitialized() || !AALimits::InRange(HeatMassKg, AALimits::MinHeatMass, AALimits::MaxHeatMass) || NumCells <= 0)
	{
		return -1;
	}
	const double Edge = Params.CellSize;
	const double Density = HeatMassKg / (static_cast<double>(NumCells) * Edge * Edge * Edge);
	if (!AALimits::InRange(Density, AALimits::MinDensity, AALimits::MaxDensity))
	{
		return -1;
	}
	FAAMaterial Body;
	Body.Name = FString::Printf(TEXT("machine_body_%.6g_kg_m3"), Density);
	Body.Density = static_cast<float>(Density);
	Body.SpecificHeat = static_cast<float>(490.0 / Params.TimeScale);
	Body.Conductivity = 5.0f;
	Body.bIsSolid = true;
	for (int32 Index = 0; Index < NumMaterials; ++Index)
	{
		const FAAMaterial& Known = Materials[Index];
		if (Known.Density == Body.Density && Known.SpecificHeat == Body.SpecificHeat && Known.Conductivity == Body.Conductivity && Known.bIsSolid && Known.MeltingPoint == 0.0f)
		{
			return Index;
		}
	}
	const int32 Index = Materials.Add(Body);
	if (Index >= 0)
	{
		NumMaterials = Materials.Num();
		RebuildDerived();
	}
	return Index;
}

FAAHeatBooks FAAHeatWorld::GetBooks() const
{
	if (Rooms.IsValid())
	{
		Rooms->Refresh();  // what new rooms closed in is booked there
	}
	FAAHeatBooks Books;
	Books.FromMachines = EnergyFromMachines;
	Books.FromBodies = EnergyFromBodies;
	Books.FromBuilding = EnergyFromBuilding;
	Books.ToOutdoorAir = EnergyLostToAmbient - EnergyThroughOpenings - EnergyToGround;
	Books.ThroughOpenings = EnergyThroughOpenings;
	Books.ToGround = EnergyToGround;
	return Books;
}

FIntVector FAAHeatWorld::ChunkOfCell(const FIntVector& Cell)
{
	// An arithmetic shift rounds down, also below zero.
	return FIntVector(Cell.X >> 4, Cell.Y >> 4, Cell.Z >> 4);
}

// ---------------------------------------------------------------------------------------------
// Places
// ---------------------------------------------------------------------------------------------

FAAHeatWorld::FRooms::FRooms(FAAHeatWorld& InWorld) : W(InWorld)
{
	ShownAmbient = W.Params.AmbientTemperature;
	UpdateCoefficients();
	FindStableDt();
}

uint64 FAAHeatWorld::FRooms::CellKey(const FIntVector& Cell)
{
	// Lowest z first, then y, then x: 20 bits each.
	constexpr int64 Half = 1 << 19;
	return (static_cast<uint64>(Cell.Z + Half) << 40) | (static_cast<uint64>(Cell.Y + Half) << 20) | static_cast<uint64>(Cell.X + Half);
}

bool FAAHeatWorld::FRooms::CoordOk(const FIntVector& Cell)
{
	return Cell.X >= -CoordLimit && Cell.X <= CoordLimit && Cell.Y >= -CoordLimit && Cell.Y <= CoordLimit && Cell.Z >= -CoordLimit && Cell.Z <= CoordLimit;
}

bool FAAHeatWorld::FRooms::CanBuildOn(const FAACellBox& Box) const
{
	if (Box.IsEmpty() || !CoordOk(Box.Min) || !CoordOk(Box.Max) || Box.NumCells() > MaxCellsPerCall)
	{
		return false;
	}
	const FIntVector Span = ToSite(Box.Max - FIntVector(1, 1, 1)) - ToSite(Box.Min) + FIntVector(1, 1, 1);
	return static_cast<int64>(Span.X) * Span.Y * Span.Z + Sites.Num() - FreeSites.Num() <= MaxSites;
}

bool FAAHeatWorld::FRooms::CanBuildAround(const FAACellBox& Room) const
{
	return CanBuildOn(Room) && CanBuildOn(FAACellBox(Room.Max, Room.Max + FIntVector(1, 1, 1)));
}

FIntVector FAAHeatWorld::FRooms::CellOf(const FRef& Ref) const
{
	const FIntVector& Coord = Sites[Ref.Site]->Coord;
	return FIntVector(Coord.X * CS + (Ref.Cell & 15), Coord.Y * CS + ((Ref.Cell >> 4) & 15), Coord.Z * CS + (Ref.Cell >> 8));
}

int32 FAAHeatWorld::FRooms::FindSite(const FIntVector& Coord) const
{
	const int32* Found = SiteMap.Find(Coord);
	return Found ? *Found : -1;
}

int32 FAAHeatWorld::FRooms::MakeSite(const FIntVector& Coord)
{
	const int32 Known = FindSite(Coord);
	if (Known >= 0)
	{
		return Known;
	}
	const int32 Index = FreeSites.Num() > 0 ? FreeSites.Pop(EAllowShrinking::No) : Sites.AddDefaulted();
	Sites[Index] = TUniquePtr<FSite>(new FSite);
	FSite& Site = *Sites[Index];
	Site.Coord = Coord;
	FMemory::Memset(Site.Kind, Air, sizeof(Site.Kind));
	FMemory::Memzero(Site.WallBits, sizeof(Site.WallBits));
	FMemory::Memset(Site.Machine, 0xFF, sizeof(Site.Machine));
	FMemory::Memset(Site.Room, 0xFF, sizeof(Site.Room));
	FMemory::Memset(Site.Island, 0xFF, sizeof(Site.Island));
	FMemory::Memset(Site.Node, 0xFF, sizeof(Site.Node));
	FMemory::Memset(Site.Wall, 0xFF, sizeof(Site.Wall));
	FMemory::Memzero(Site.Visit, sizeof(Site.Visit));
	FMemory::Memzero(Site.From, sizeof(Site.From));
	for (int32 Cell = 0; Cell < CS3; ++Cell)
	{
		Site.Energy[Cell] = -1.0;
		Site.Shown[Cell] = ShownAmbient;  // what a copy made before anything stood here says
	}
	SiteMap.Add(Coord, Index);
	for (int32 Face = 0; Face < 6; ++Face)
	{
		const int32 Other = FindSite(Coord + Toward[Face]);
		Site.Neighbor[Face] = Other;
		if (Other >= 0)
		{
			Sites[Other]->Neighbor[Face ^ 1] = Index;
		}
	}
	const FIntPoint Place(Coord.X, Coord.Y);
	if (const int32* Column = ColumnMap.Find(Place))
	{
		Site.Column = *Column;
	}
	else
	{
		Site.Column = Columns.Add(MakeUnique<FColumn>());
		FColumn& New = *Columns[Site.Column];
		New.Coord = Place;
		for (int32& Top : New.Top)
		{
			Top = MIN_int32;
		}
		ColumnMap.Add(Place, Site.Column);
	}
	TArray<int32>& Stacked = Columns[Site.Column]->Sites;
	int32 At = 0;
	while (At < Stacked.Num() && Sites[Stacked[At]]->Coord.Z > Coord.Z)
	{
		++At;
	}
	Stacked.Insert(Index, At);
	Suspects.Add(Index);
	return Index;
}

void FAAHeatWorld::FRooms::DropSite(int32 Index)
{
	FSite& Site = *Sites[Index];
	for (int32 Face = 0; Face < 6; ++Face)
	{
		if (Site.Neighbor[Face] >= 0)
		{
			Sites[Site.Neighbor[Face]]->Neighbor[Face ^ 1] = -1;
		}
	}
	Columns[Site.Column]->Sites.RemoveSingle(Index);
	SiteMap.Remove(Site.Coord);
	W.RevisionBase += Site.Revision;  // so that this chunk's number doesn't go back
	Sites[Index].Reset();
	FreeSites.Add(Index);
}

FAAHeatWorld::FRooms::FRef FAAHeatWorld::FRooms::Find(const FIntVector& Cell) const
{
	return FRef{ FindSite(ToSite(Cell)), ToLocal(Cell) };
}

FAAHeatWorld::FRooms::FRef FAAHeatWorld::FRooms::Make(const FIntVector& Cell)
{
	return FRef{ MakeSite(ToSite(Cell)), ToLocal(Cell) };
}

template <typename FuncType>
void FAAHeatWorld::FRooms::ForEachCell(const FAACellBox& Box, FuncType&& Func)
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

/** Calls Func(Site, Lo, Hi) for every site the box touches, with the part of the box in it, lowest first. Work is bounded by the size of the world. */
template <typename FuncType>
void FAAHeatWorld::FRooms::ForEachSiteIn(const FAACellBox& Box, FuncType&& Func) const
{
	if (Box.IsEmpty())
	{
		return;
	}
	const FIntVector Lo = ToSite(Box.Min);
	const FIntVector Hi = ToSite(Box.Max - FIntVector(1, 1, 1));
	const auto Visit = [&](int32 Index)
	{
		const FIntVector& Coord = Sites[Index]->Coord;
		// In 64 bits: a box that reaches the ends of the int32 range would overflow these differences.
		const auto From = [](int32 BoxMin, int32 Base) { return static_cast<int32>(FMath::Max<int64>(static_cast<int64>(BoxMin) - Base, 0)); };
		const auto To = [](int32 BoxMax, int32 Base) { return static_cast<int32>(FMath::Min<int64>(static_cast<int64>(BoxMax) - Base, CS)); };
		Func(Index, FIntVector(From(Box.Min.X, Coord.X * CS), From(Box.Min.Y, Coord.Y * CS), From(Box.Min.Z, Coord.Z * CS)),
			FIntVector(To(Box.Max.X, Coord.X * CS), To(Box.Max.Y, Coord.Y * CS), To(Box.Max.Z, Coord.Z * CS)));
	};
	const int64 SpanX = static_cast<int64>(Hi.X) - Lo.X + 1;
	const int64 SpanY = static_cast<int64>(Hi.Y) - Lo.Y + 1;
	const int64 SpanZ = static_cast<int64>(Hi.Z) - Lo.Z + 1;
	const int64 Most = SiteMap.Num();
	if (SpanX > Most || SpanY > Most || SpanZ > Most || SpanX * SpanY > Most || SpanX * SpanY * SpanZ > Most)
	{
		TArray<int32> Found;
		for (const TPair<FIntVector, int32>& Entry : SiteMap)
		{
			const FIntVector& At = Entry.Key;
			if (At.X >= Lo.X && At.X <= Hi.X && At.Y >= Lo.Y && At.Y <= Hi.Y && At.Z >= Lo.Z && At.Z <= Hi.Z)
			{
				Found.Add(Entry.Value);
			}
		}
		Found.Sort([this](int32 A, int32 B) { return CellKey(Sites[A]->Coord) < CellKey(Sites[B]->Coord); });
		for (const int32 Index : Found)
		{
			Visit(Index);
		}
		return;
	}
	for (int32 Z = Lo.Z; Z <= Hi.Z; ++Z)
	{
		for (int32 Y = Lo.Y; Y <= Hi.Y; ++Y)
		{
			for (int32 X = Lo.X; X <= Hi.X; ++X)
			{
				const int32 Index = FindSite(FIntVector(X, Y, Z));
				if (Index >= 0)
				{
					Visit(Index);
				}
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// The state of one cell or wall, wherever it is kept
// ---------------------------------------------------------------------------------------------

bool FAAHeatWorld::FRooms::HasHeat(const FRef& Ref) const
{
	return Ref.Site >= 0 && (Sites[Ref.Site]->Island[Ref.Cell] >= 0 || Sites[Ref.Site]->Energy[Ref.Cell] >= 0.0);
}

double FAAHeatWorld::FRooms::CellEnergy(const FRef& Ref) const
{
	const FSite& Site = *Sites[Ref.Site];
	const int32 Island = Site.Island[Ref.Cell];
	return Island >= 0 ? Islands[Island]->E[Site.Node[Ref.Cell]] : Site.Energy[Ref.Cell];
}

double FAAHeatWorld::FRooms::CellCapacity(const FRef& Ref) const
{
	const FSite& Site = *Sites[Ref.Site];
	switch (Site.Kind[Ref.Cell])
	{
	case Body: return W.CellHeatCapacity[MachineList[Site.Machine[Ref.Cell]].Material];
	case Slab: return SlabC;
	default: return AirC;
	}
}

double FAAHeatWorld::FRooms::CellKelvin(const FRef& Ref) const
{
	if (!HasHeat(Ref))
	{
		return W.Params.AmbientTemperature;
	}
	const FSite& Site = *Sites[Ref.Site];
	const int32 Island = Site.Island[Ref.Cell];
	return Island >= 0 ? Islands[Island]->T[Site.Node[Ref.Cell]] : Site.Energy[Ref.Cell] * (1.0 / CellCapacity(Ref));
}

double FAAHeatWorld::FRooms::WallEnergy(const FWall& Wall) const
{
	double Sum = 0.0;
	const int32 Layers = WallCoef[Wall.Type].Layers;
	const double* From = Wall.Island >= 0 && Wall.Run >= 0 && Layers > 0 ? Islands[Wall.Island]->LayerE.GetData() + Islands[Wall.Island]->Runs[Wall.Run].First : Wall.Energy;
	for (int32 Layer = 0; Layer < Layers; ++Layer)
	{
		Sum += From[Layer];
	}
	return Sum;
}

double FAAHeatWorld::FRooms::WallKelvin(const FWall& Wall) const
{
	const FWallCoef& Coef = WallCoef[Wall.Type];
	return Coef.Layers > 0 ? WallEnergy(Wall) / (Coef.LayerC * Coef.Layers) : static_cast<double>(W.Params.AmbientTemperature);
}

void FAAHeatWorld::FRooms::FillWall(FWall& Wall, double Kelvin) const
{
	const FWallCoef& Coef = WallCoef[Wall.Type];
	for (int32 Layer = 0; Layer < AALimits::MaxWallLayers; ++Layer)
	{
		Wall.Energy[Layer] = Layer < Coef.Layers ? Coef.LayerC * Kelvin : 0.0;
	}
}

// ---------------------------------------------------------------------------------------------
// Building
// ---------------------------------------------------------------------------------------------

/** Something at this cell or on one of its faces changes: its island is taken apart, its room worked out again. */
void FAAHeatWorld::FRooms::Touch(const FIntVector& Cell)
{
	bDirty = true;
	Seeds.Add(Cell);
	const FRef Ref = Find(Cell);
	if (Ref.Site < 0)
	{
		return;
	}
	const FSite& Site = *Sites[Ref.Site];
	if (Site.Island[Ref.Cell] >= 0)
	{
		TakeApart(Site.Island[Ref.Cell]);
	}
	if (Site.Room[Ref.Cell] >= 0)
	{
		TouchRoom(Site.Room[Ref.Cell]);
	}
}

/** The same for a cell that becomes something else: all that borders on it is touched as well. */
void FAAHeatWorld::FRooms::TouchAround(const FIntVector& Cell)
{
	Touch(Cell);
	for (int32 Face = 0; Face < 6; ++Face)
	{
		Touch(Cell + Toward[Face]);
	}
	const FRef Ref = Find(Cell);
	for (int32 Face = 0; Ref.Site >= 0 && Face < 6; ++Face)
	{
		const int32 Wall = WallOn(Ref, Face);
		if (Wall >= 0 && Walls[Wall].Island >= 0)
		{
			TakeApart(Walls[Wall].Island);
		}
	}
}

void FAAHeatWorld::FRooms::TouchRoom(int32 Room)
{
	FRoomRec& Rec = RoomList[Room];
	if (Rec.Island >= 0)
	{
		TakeApart(Rec.Island);
	}
	if (!Rec.bTouched)
	{
		Rec.bTouched = true;
		TouchedRooms.Add(Room);
	}
}

void FAAHeatWorld::FRooms::TouchColumn(const FIntVector& Cell)
{
	TouchedTops.Emplace(Sites[FindSite(ToSite(Cell))]->Column, (Cell.X & 15) | ((Cell.Y & 15) << 4));
}

void FAAHeatWorld::FRooms::TakeApart(int32 Index)
{
	FIsland& Island = *Islands[Index];
	if (!Island.bAlive)
	{
		return;
	}
	Island.bAlive = false;
	FreeIslands.Add(Index);
	bDirty = true;
	for (int32 Node = 0; Node < Island.Where.Num(); ++Node)
	{
		const FRef& Ref = Island.Where[Node];
		FSite& Site = *Sites[Ref.Site];
		Site.Energy[Ref.Cell] = Island.E[Node];
		Site.Island[Ref.Cell] = -1;
		Site.Node[Ref.Cell] = -1;
	}
	for (int32 Node = Island.FirstSlab; Node < Island.Where.Num(); ++Node)
	{
		LooseSlabs.Add(Island.Where[Node]);
	}
	for (const FSpan& Span : Island.Spans)
	{
		RoomList[Span.Room].Island = -1;
		LooseRooms.Add(Span.Room);
	}
	for (const FBody& Part : Island.Bodies)
	{
		MachineList[Part.Machine].Island = -1;
		LooseMachines.Add(Part.Machine);
	}
	for (const FRun& Run : Island.Runs)
	{
		FWall& Wall = Walls[Run.Wall];
		const int32 Layers = WallCoef[Wall.Type].Layers;
		for (int32 Layer = 0; Layer < Layers; ++Layer)
		{
			Wall.Energy[Layer] = Island.LayerE[Run.First + Layer];
		}
		Wall.Island = -1;
		LooseWalls.Add(Run.Wall);
	}
	for (const FRun& Run : Island.Bare)
	{
		Walls[Run.Wall].Island = -1;
		LooseWalls.Add(Run.Wall);
	}
	if (Island.bLone)
	{
		Sites[Island.LoneSite]->LoneIsland = -1;
	}
}

int32 FAAHeatWorld::FRooms::PutWall(const FIntVector& Cell, int32 Axis, int32 Type, int32 Opening)
{
	const FRef Ref = Make(Cell);
	const int32 Index = FreeWalls.Num() > 0 ? FreeWalls.Pop(EAllowShrinking::No) : Walls.AddDefaulted();
	FWall& Wall = Walls[Index];
	Wall = FWall();
	Wall.Cell = Cell;
	Wall.Place = Ref;
	Wall.Axis = static_cast<uint8>(Axis);
	Wall.Type = static_cast<uint8>(Type);
	Wall.bAlive = true;
	Wall.Opening = Opening;
	FillWall(Wall, W.Params.AmbientTemperature);
	W.EnergyFromBuilding += WallEnergy(Wall);
	FSite& Site = *Sites[Ref.Site];
	Site.Wall[Axis][Ref.Cell] = Index;
	Site.WallBits[Ref.Cell] |= static_cast<uint8>(1 << Axis);
	++Site.Built;
	++Site.Revision;
	LowestSite = FMath::Min(LowestSite, Site.Coord.Z);
	++WallCount;
	++WallCoef[Type].Standing;
	LooseWalls.Add(Index);
	Touch(Cell);
	Touch(Cell + Toward[Axis * 2]);
	if (Axis == 2)
	{
		TouchColumn(Cell);
	}
	return Index;
}

void FAAHeatWorld::FRooms::ChangeWall(int32 Index, int32 Type)
{
	bDirty = true;
	if (Walls[Index].Island >= 0)
	{
		TakeApart(Walls[Index].Island);
	}
	FWall& Wall = Walls[Index];
	if (Wall.Type == Type)
	{
		return;
	}
	const double Kelvin = WallKelvin(Wall);
	const double Before = WallEnergy(Wall);
	--WallCoef[Wall.Type].Standing;
	++WallCoef[Type].Standing;
	Wall.Type = static_cast<uint8>(Type);
	FillWall(Wall, Kelvin);
	W.EnergyFromBuilding += WallEnergy(Wall) - Before;
	++Sites[FindSite(ToSite(Wall.Cell))]->Revision;
}

void FAAHeatWorld::FRooms::TakeWall(int32 Index)
{
	bDirty = true;
	if (Walls[Index].Island >= 0)
	{
		TakeApart(Walls[Index].Island);
	}
	FWall& Wall = Walls[Index];
	const FIntVector Cell = Wall.Cell;
	const int32 Axis = Wall.Axis;
	W.EnergyFromBuilding -= WallEnergy(Wall);
	--WallCoef[Wall.Type].Standing;
	const FRef Ref = Find(Cell);
	FSite& Site = *Sites[Ref.Site];
	Site.Wall[Axis][Ref.Cell] = -1;
	Site.WallBits[Ref.Cell] &= static_cast<uint8>(~(1 << Axis));
	--Site.Built;
	++Site.Revision;
	Suspects.Add(Ref.Site);
	Wall.bAlive = false;
	FreeWalls.Add(Index);
	--WallCount;
	Touch(Cell);
	Touch(Cell + Toward[Axis * 2]);
	if (Axis == 2)
	{
		TouchColumn(Cell);
	}
}

int32 FAAHeatWorld::FRooms::SetWalls(const FAACellBox& Cells, int32 Axis, int32 Type)
{
	if (!CanBuildOn(Cells) || Axis < 0 || Axis > 2 || !WallCoef.IsValidIndex(Type))
	{
		return 0;
	}
	int32 Faces = 0;
	ForEachCell(Cells, [&](const FIntVector& Cell)
	{
		const int32 Standing = WallAt(Cell, Axis);
		if (Standing < 0)
		{
			PutWall(Cell, Axis, Type, -1);
			++Faces;
		}
		else if (Walls[Standing].Opening < 0)
		{
			if (Walls[Standing].Type != Type)
			{
				ChangeWall(Standing, Type);
			}
			++Faces;
		}
	});
	return Faces;
}

int32 FAAHeatWorld::FRooms::ClearWalls(const FAACellBox& Cells, int32 Axis)
{
	if (Cells.IsEmpty() || Axis < 0 || Axis > 2)
	{
		return 0;
	}
	TArray<int32> Standing;
	ForEachSiteIn(Cells, [&](int32 Index, const FIntVector& Lo, const FIntVector& Hi)
	{
		const FSite& Site = *Sites[Index];
		for (int32 Z = Lo.Z; Site.Built > 0 && Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					const int32 Wall = Site.Wall[Axis][X + CS * Y + CS2 * Z];
					if (Wall >= 0 && Walls[Wall].Opening < 0)
					{
						Standing.Add(Wall);
					}
				}
			}
		}
	});
	for (const int32 Wall : Standing)
	{
		TakeWall(Wall);
	}
	return Standing.Num();
}

void FAAHeatWorld::FRooms::ChangeWallTypes(const FAAWallTable& NewTypes)
{
	// Standing walls keep their temperature, whatever their type stores from now on.
	WakeAll();
	TArray<int32> Alive;
	TArray<double> Kelvin;
	for (int32 Index = 0; Index < Islands.Num(); ++Index)
	{
		if (Islands[Index]->bAlive && Islands[Index]->Runs.Num() + Islands[Index]->Bare.Num() > 0)
		{
			TakeApart(Index);
		}
	}
	for (int32 Index = 0; Index < Walls.Num(); ++Index)
	{
		if (Walls[Index].bAlive)
		{
			Alive.Add(Index);
			Kelvin.Add(WallKelvin(Walls[Index]));
			W.EnergyFromBuilding -= WallEnergy(Walls[Index]);
		}
	}
	const TArray<FWallCoef> Old = WallCoef;
	W.WallTypes = NewTypes;
	UpdateCoefficients();
	// The new table may be the shorter one, if none of the kinds that it lacks stands anywhere.
	for (int32 Index = 0; Index < FMath::Min(Old.Num(), WallCoef.Num()); ++Index)
	{
		WallCoef[Index].Standing = Old[Index].Standing;
	}
	for (int32 Index = 0; Index < Alive.Num(); ++Index)
	{
		FWall& Wall = Walls[Alive[Index]];
		if (Old[Wall.Type].Layers != WallCoef[Wall.Type].Layers || Old[Wall.Type].LayerC != WallCoef[Wall.Type].LayerC)
		{
			FillWall(Wall, Kelvin[Index]);
		}
		W.EnergyFromBuilding += WallEnergy(Wall);
	}
	bDirty = true;
}

int32 FAAHeatWorld::FRooms::HighestWallType() const
{
	for (int32 Type = WallCoef.Num() - 1; Type >= 0; --Type)
	{
		if (WallCoef[Type].Standing > 0)
		{
			return Type;
		}
	}
	return -1;
}

int32 FAAHeatWorld::FRooms::AddFoundation(const FAACellBox& Cells)
{
	if (!CanBuildOn(Cells) || SlabMaterial < 0)
	{
		return 0;
	}
	bool bFree = true;
	ForEachSiteIn(Cells, [&](int32 Index, const FIntVector& Lo, const FIntVector& Hi)
	{
		const FSite& Site = *Sites[Index];
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					bFree &= Site.Kind[X + CS * Y + CS2 * Z] != Body;
				}
			}
		}
	});
	if (!bFree)
	{
		return 0;
	}
	const double Joules = SlabC * W.Params.AmbientTemperature;
	ForEachCell(Cells, [&](const FIntVector& Cell)
	{
		const FRef Ref = Make(Cell);
		FSite& Site = *Sites[Ref.Site];
		if (Site.Kind[Ref.Cell] == Slab)
		{
			return;
		}
		TouchAround(Cell);
		W.EnergyFromBuilding += Joules - FMath::Max(Site.Energy[Ref.Cell], 0.0);
		Site.Kind[Ref.Cell] = Slab;
		Site.Energy[Ref.Cell] = Joules;
		++Site.Built;
		++Site.Revision;
		LowestSite = FMath::Min(LowestSite, Site.Coord.Z);
		LooseSlabs.Add(Ref);
		TouchColumn(Cell);
	});
	return static_cast<int32>(Cells.NumCells());
}

int32 FAAHeatWorld::FRooms::RemoveFoundation(const FAACellBox& Cells)
{
	TArray<FIntVector> Standing;
	ForEachSiteIn(Cells, [&](int32 Index, const FIntVector& Lo, const FIntVector& Hi)
	{
		const FSite& Site = *Sites[Index];
		for (int32 Z = Lo.Z; Site.Built > 0 && Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					if (Site.Kind[X + CS * Y + CS2 * Z] == Slab)
					{
						Standing.Add(CellOf(FRef{ Index, X + CS * Y + CS2 * Z }));
					}
				}
			}
		}
	});
	for (const FIntVector& Cell : Standing)
	{
		TouchAround(Cell);
		const FRef Ref = Find(Cell);
		FSite& Site = *Sites[Ref.Site];
		W.EnergyFromBuilding -= Site.Energy[Ref.Cell];
		Site.Kind[Ref.Cell] = Air;
		Site.Energy[Ref.Cell] = -1.0;
		--Site.Built;
		++Site.Revision;
		Suspects.Add(Ref.Site);
		TouchColumn(Cell);
	}
	return Standing.Num();
}

bool FAAHeatWorld::FRooms::CanPlaceMachine(const FAACellBox& Box, int32 BodyMaterial) const
{
	if (!CanBuildOn(Box) || Box.NumCells() > MaxMachineCells || BodyMaterial < 0 || BodyMaterial >= W.NumMaterials || W.SolidFlags[BodyMaterial] == 0 || W.PhaseFlags[BodyMaterial] != 0)
	{
		return false;
	}
	bool bFree = true;
	ForEachSiteIn(Box, [&](int32 Index, const FIntVector& Lo, const FIntVector& Hi)
	{
		const FSite& Site = *Sites[Index];
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					bFree &= Site.Kind[X + CS * Y + CS2 * Z] == Air;
				}
			}
		}
	});
	return bFree;
}

void FAAHeatWorld::FRooms::MachineAdded(int32 Machine, int32 BodyMaterial)
{
	while (MachineList.Num() <= Machine)
	{
		MachineList.AddDefaulted();
	}
	MachineList[Machine] = FMachineRec();
	MachineList[Machine].Material = BodyMaterial;
	const double Capacity = W.CellHeatCapacity[BodyMaterial];
	ForEachCell(W.Machines[Machine].Box, [&](const FIntVector& Cell)
	{
		TouchAround(Cell);
		const FRef Ref = Make(Cell);
		FSite& Site = *Sites[Ref.Site];
		const double Joules = Capacity * CellKelvin(Ref);  // as warm as the air it replaces
		W.EnergyFromBuilding += Joules - FMath::Max(Site.Energy[Ref.Cell], 0.0);
		Site.Kind[Ref.Cell] = Body;
		Site.Machine[Ref.Cell] = Machine;
		Site.Energy[Ref.Cell] = Joules;
		++Site.Built;
		++Site.Revision;
		LowestSite = FMath::Min(LowestSite, Site.Coord.Z);
	});
	LooseMachines.Add(Machine);
}

void FAAHeatWorld::FRooms::MachineRemoved(int32 Machine)
{
	const FAACellBox Box = W.Machines[Machine].Box;
	// The air of the room it stands in, as it is now; of each of them, if a wall goes through the machine.
	TArray<TPair<int32, double>, TInlineAllocator<2>> Means;
	const auto RoomKelvin = [&](int32 Room)
	{
		for (const TPair<int32, double>& Known : Means)
		{
			if (Known.Key == Room)
			{
				return Known.Value;
			}
		}
		double Sum = 0.0;
		int32 Count = 0;
		for (const FRef& Ref : RoomList[Room].Cells)
		{
			if (Sites[Ref.Site]->Kind[Ref.Cell] == Air && HasHeat(Ref))
			{
				Sum += CellKelvin(Ref);
				++Count;
			}
		}
		const double Mean = Count > 0 ? Sum / Count : -1.0;
		Means.Emplace(Room, Mean);
		return Mean;
	};
	ForEachCell(Box, [&](const FIntVector& Cell)
	{
		const FRef Ref = Find(Cell);
		FSite& Site = *Sites[Ref.Site];
		const double Kelvin = Site.Room[Ref.Cell] >= 0 ? RoomKelvin(Site.Room[Ref.Cell]) : -1.0;
		TouchAround(Cell);
		const double Joules = Kelvin >= 0.0 ? AirC * Kelvin : -1.0;
		W.EnergyFromBuilding += FMath::Max(Joules, 0.0) - Site.Energy[Ref.Cell];
		Site.Kind[Ref.Cell] = Air;
		Site.Machine[Ref.Cell] = -1;
		Site.Energy[Ref.Cell] = Joules;
		--Site.Built;
		++Site.Revision;
		Suspects.Add(Ref.Site);
	});
	MachineList[Machine] = FMachineRec();
}

/** Whether an opening can be put here. */
bool FAAHeatWorld::FRooms::OpeningOk(const FAAOpening& Opening) const
{
	const int32 Axis = static_cast<int32>(Opening.Axis);
	if (!CanBuildOn(Opening.Cells) || Axis < 0 || Axis > 2 || !WallCoef.IsValidIndex(Opening.WallType) ||
		Opening.Cells.Max[Axis] - Opening.Cells.Min[Axis] != 1 || Opening.Cells.NumCells() > AALimits::MaxOpeningFaces ||
		!AALimits::InRange(Opening.Area, AALimits::MinOpeningArea, AALimits::MaxOpeningArea) || !AALimits::InRange(Opening.Height, 0.0, AALimits::MaxOpeningHeight) ||
		!AALimits::InRange(Opening.Middle, -AALimits::MaxElevation, AALimits::MaxElevation))
	{
		return false;
	}
	bool bFree = true;
	ForEachCell(Opening.Cells, [&](const FIntVector& Cell)
	{
		const int32 Standing = WallAt(Cell, Axis);
		bFree &= Standing < 0 || Walls[Standing].Opening < 0;
	});
	return bFree;
}

void FAAHeatWorld::FRooms::PutOpening(int32 Index, const FAAOpening& Opening)
{
	const int32 Axis = static_cast<int32>(Opening.Axis);
	FOpeningRec& Rec = Openings[Index];
	Rec = FOpeningRec();
	Rec.Info = Opening;
	Rec.Info.bAlive = true;
	Rec.Info.RoomLow = -1;
	Rec.Info.RoomHigh = -1;
	Rec.Key = (CellKey(Opening.Cells.Min) << 2) | static_cast<uint64>(Axis);
	ForEachCell(Opening.Cells, [&](const FIntVector& Cell)
	{
		const int32 Standing = WallAt(Cell, Axis);
		if (Standing < 0)
		{
			PutWall(Cell, Axis, Opening.WallType, Index);
		}
		else
		{
			ChangeWall(Standing, Opening.WallType);
			Walls[Standing].Opening = Index;
		}
	});
}

int32 FAAHeatWorld::FRooms::AddOpening(const FAAOpening& Opening)
{
	int32 Index = 0;
	while (Index < Openings.Num() && Openings[Index].Info.bAlive)
	{
		++Index;
	}
	if (Index >= AALimits::MaxOpenings || !OpeningOk(Opening))
	{
		return -1;
	}
	if (Index == Openings.Num())
	{
		Openings.AddDefaulted();
	}
	PutOpening(Index, Opening);
	return Index;
}

void FAAHeatWorld::FRooms::SetOpeningOpen(int32 Opening, bool bOpen)
{
	if (!Openings.IsValidIndex(Opening) || !Openings[Opening].Info.bAlive || Openings[Opening].Info.bOpen == bOpen)
	{
		return;
	}
	Openings[Opening].Info.bOpen = bOpen;
	const int32 Island = Walls[WallAt(Openings[Opening].Info.Cells.Min, static_cast<int32>(Openings[Opening].Info.Axis))].Island;
	if (Island >= 0)  // else its island is about to be put together again
	{
		FindDraughts(*Islands[Island]);
		Wake(*Islands[Island]);
	}
}

void FAAHeatWorld::FRooms::RemoveOpening(int32 Opening)
{
	if (!Openings.IsValidIndex(Opening) || !Openings[Opening].Info.bAlive)
	{
		return;
	}
	const FAAOpening Info = Openings[Opening].Info;
	ForEachCell(Info.Cells, [&](const FIntVector& Cell)
	{
		TakeWall(WallAt(Cell, static_cast<int32>(Info.Axis)));
	});
	Openings[Opening] = FOpeningRec();
}

// ---------------------------------------------------------------------------------------------
// Refresh: rooms
// ---------------------------------------------------------------------------------------------

void FAAHeatWorld::FRooms::Refresh()
{
	if (!bDirty)
	{
		return;
	}
	bDirty = false;
	++Changes;
	FindTops();
	FindRooms();
	FindIslands();
	FindStableDt();
	SweepSites();
}

void FAAHeatWorld::FRooms::FindTops()
{
	for (const TPair<int32, int32>& Touched : TouchedTops)
	{
		FColumn& Column = *Columns[Touched.Key];
		int32& Top = Column.Top[Touched.Value];
		Top = MIN_int32;
		for (int32 At = 0; At < Column.Sites.Num() && Top == MIN_int32; ++At)
		{
			const FSite& Site = *Sites[Column.Sites[At]];
			for (int32 Z = Site.Built > 0 ? CS - 1 : -1; Z >= 0; --Z)
			{
				const int32 Cell = Touched.Value + CS2 * Z;
				if (Site.Kind[Cell] == Slab)
				{
					Top = Site.Coord.Z * CS + Z + 1;
					break;
				}
				if (Site.WallBits[Cell] & 4)  // a floor or a roof on the cell's low face
				{
					Top = Site.Coord.Z * CS + Z;
					break;
				}
			}
		}
	}
	TouchedTops.Reset();
}

bool FAAHeatWorld::FRooms::SeesSky(const FIntVector& Cell) const
{
	const int32* Column = ColumnMap.Find(FIntPoint(Cell.X >> 4, Cell.Y >> 4));
	return Column == nullptr || Cell.Z >= Columns[*Column]->Top[(Cell.X & 15) | ((Cell.Y & 15) << 4)];
}

FORCEINLINE bool FAAHeatWorld::FRooms::SeesSky(const FSite& Site, int32 Cell) const
{
	return Site.Coord.Z * CS + (Cell >> 8) >= Columns[Site.Column]->Top[Cell & (CS2 - 1)];
}

/**
 * A quick look round for cells outdoors: open sky above, nothing below, or one of these at the end of a
 * straight line. True only if the cell is outdoors; false says nothing.
 */
bool FAAHeatWorld::FRooms::LooksOut(const FIntVector& Cell) const
{
	const auto IsOut = [this](const FIntVector& At) { return (At.Z >> 4) < LowestSite || SeesSky(At); };
	if (IsOut(Cell))
	{
		return true;
	}
	for (int32 Face = 0; Face < 4; ++Face)
	{
		FIntVector At = Cell;
		for (int32 Step = 0; Step < SightCells; ++Step)
		{
			const FIntVector Beyond = At + Toward[Face];
			if (WallAt((Face & 1) ? Beyond : At, Face >> 1) >= 0 || IsFoundation(Beyond))
			{
				break;
			}
			if (IsOut(Beyond))
			{
				return true;
			}
			At = Beyond;
		}
	}
	return false;
}

/**
 * Goes from a cell through every open face, through machines too. True if that ends without having seen
 * the sky: Region then has all the cells it came to. All of them get Stamp. If it gets outdoors they
 * get Outside, so that whoever meets them later knows.
 */
bool FAAHeatWorld::FRooms::IsClosed(const FRef& Seed, uint32 Stamp, uint32 Outside)
{
	Region.Reset();
	Stack.Reset();
	Sites[Seed.Site]->Visit[Seed.Cell] = Stamp;
	Stack.Add(Seed);
	bool bClosed = true;
	while (bClosed && Stack.Num() > 0)
	{
		const FRef At = Stack.Pop(EAllowShrinking::No);
		Region.Add(At);
		const FSite& Site = *Sites[At.Site];
		if (SeesSky(Site, At.Cell) || Region.Num() > MaxRoomCells)
		{
			bClosed = false;
			break;
		}
		// Down last, so it is the first to be followed: that is the quickest way out where a floor is missing.
		for (const int32 Face : { 5, 3, 2, 1, 0, 4 })
		{
			if (WallOn(At, Face) >= 0)
			{
				continue;
			}
			FRef To = Next(At, Face);
			if (To.Site < 0)
			{
				const FIntVector Coord = Site.Coord + Toward[Face];
				if (Coord.Z < LowestSite)
				{
					bClosed = false;  // below everything: from there every way is open
					break;
				}
				To.Site = MakeSite(Coord);
			}
			FSite& Other = *Sites[To.Site];
			if (Other.Kind[To.Cell] == Slab || Other.Visit[To.Cell] == Stamp)
			{
				continue;
			}
			if (Other.Visit[To.Cell] == Outside)
			{
				bClosed = false;
				break;
			}
			Other.Visit[To.Cell] = Stamp;
			Stack.Add(To);
		}
	}
	if (!bClosed)
	{
		for (const FRef& Ref : Region)
		{
			Sites[Ref.Site]->Visit[Ref.Cell] = Outside;
		}
		for (const FRef& Ref : Stack)
		{
			Sites[Ref.Site]->Visit[Ref.Cell] = Outside;
		}
	}
	return bClosed;
}

/** Puts cells into the order of CellKey. */
void FAAHeatWorld::FRooms::SortCells(TArray<FRef>& Cells) const
{
	TArray<TKeyed<FRef>> Keyed;
	Keyed.Reserve(Cells.Num());
	for (const FRef& Ref : Cells)
	{
		Keyed.Add({ CellKey(CellOf(Ref)), Ref });
	}
	SortByKey(Keyed);
	for (int32 Index = 0; Index < Cells.Num(); ++Index)
	{
		Cells[Index] = Keyed[Index].Value;
	}
}

void FAAHeatWorld::FRooms::FindRooms()
{
	struct FFound
	{
		uint64 Key = 0;
		int32 Index = -1;
		TArray<FRef> Cells, Bodies;
		FAACellBox Bounds;
	};
	TArray<FFound> Found;
	TArray<FRef> Former;  // every cell of the rooms that were touched
	for (const int32 Room : TouchedRooms)
	{
		Former.Append(RoomList[Room].Cells);
		Former.Append(RoomList[Room].Bodies);
	}

	// Each search has a stamp of its own; everything visited in this round has First or more.
	const uint32 First = LastVisit + 1;
	const uint32 Outside = ++LastVisit;
	const auto Search = [&](const FRef& Start)
	{
		if (Sites[Start.Site]->Kind[Start.Cell] == Slab || Sites[Start.Site]->Visit[Start.Cell] >= First)
		{
			return;
		}
		const uint32 Stamp = ++LastVisit;
		if (!IsClosed(Start, Stamp, Outside))
		{
			return;
		}
		FFound New;
		New.Bounds = FAACellBox(FIntVector(MAX_int32, MAX_int32, MAX_int32), FIntVector(MIN_int32, MIN_int32, MIN_int32));
		int32 NumAir = 0;
		for (const FRef& Ref : Region)
		{
			const FIntVector Cell = CellOf(Ref);
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				New.Bounds.Min[Axis] = FMath::Min(New.Bounds.Min[Axis], Cell[Axis]);
				New.Bounds.Max[Axis] = FMath::Max(New.Bounds.Max[Axis], Cell[Axis] + 1);
			}
			NumAir += Sites[Ref.Site]->Kind[Ref.Cell] == Air ? 1 : 0;
		}
		if (NumAir == 0)
		{
			return;  // machines behind walls, and no air: not a room
		}
		New.Cells.Reserve(NumAir);
		New.Bodies.Reserve(Region.Num() - NumAir);
		// Most rooms fill most of their box: reading it row by row gives the cells in order. Odd shapes are sorted.
		if (New.Bounds.NumCells() <= 8 * static_cast<int64>(Region.Num()) + 4096)
		{
			for (int32 Z = New.Bounds.Min.Z; Z < New.Bounds.Max.Z; ++Z)
			{
				for (int32 Y = New.Bounds.Min.Y; Y < New.Bounds.Max.Y; ++Y)
				{
					for (int32 X = New.Bounds.Min.X; X < New.Bounds.Max.X;)
					{
						FRef Ref = Find(FIntVector(X, Y, Z));
						const int32 Row = FMath::Min(CS - (X & 15), New.Bounds.Max.X - X);
						X += Row;
						for (int32 At = 0; Ref.Site >= 0 && At < Row; ++At, ++Ref.Cell)
						{
							const FSite& Site = *Sites[Ref.Site];
							if (Site.Visit[Ref.Cell] == Stamp)
							{
								(Site.Kind[Ref.Cell] == Air ? New.Cells : New.Bodies).Add(Ref);
							}
						}
					}
				}
			}
		}
		else
		{
			for (const FRef& Ref : Region)
			{
				(Sites[Ref.Site]->Kind[Ref.Cell] == Air ? New.Cells : New.Bodies).Add(Ref);
			}
			SortCells(New.Cells);
			SortCells(New.Bodies);
		}
		New.Key = CellKey(CellOf(New.Cells[0]));
		Found.Add(MoveTemp(New));
	};
	// First the cells a look is enough for. They stop the searches that come to them.
	TArray<FIntVector> Unsure;
	for (const FIntVector& Cell : Seeds)
	{
		const FRef Ref = Find(Cell);
		if (Ref.Site >= 0 && (Sites[Ref.Site]->Kind[Ref.Cell] == Slab || Sites[Ref.Site]->Visit[Ref.Cell] >= First))
		{
			continue;
		}
		if (SeesSky(Cell) || ToSite(Cell).Z < LowestSite)
		{
			if (Ref.Site >= 0)
			{
				Sites[Ref.Site]->Visit[Ref.Cell] = Outside;
			}
			continue;
		}
		Unsure.Add(Cell);
	}
	for (const FIntVector& Cell : Unsure)
	{
		const FRef Ref = Find(Cell);
		if (Ref.Site >= 0 && Sites[Ref.Site]->Visit[Ref.Cell] >= First)
		{
			continue;
		}
		if (LooksOut(Cell))
		{
			if (Ref.Site >= 0)
			{
				Sites[Ref.Site]->Visit[Ref.Cell] = Outside;
			}
			continue;
		}
		Search(Ref.Site >= 0 ? Ref : Make(Cell));
	}
	for (const FRef& Ref : Former)
	{
		Search(Ref);
	}
	Seeds.Reset();

	// A room keeps the index of one that was here before; the others get the lowest free ones, in the order of their cells.
	Found.Sort([](const FFound& A, const FFound& B) { return A.Key < B.Key; });
	for (FFound& New : Found)
	{
		if (RoomIndexes != nullptr)
		{
			const int32* Saved = RoomIndexes->Find(New.Key);
			New.Index = Saved ? *Saved : -1;
			continue;
		}
		int32 Old = MAX_int32;
		for (const FRef& Ref : New.Cells)
		{
			const int32 Room = Sites[Ref.Site]->Room[Ref.Cell];
			if (Room >= 0 && Room < Old && RoomList[Room].bTouched)
			{
				Old = Room;
			}
		}
		if (Old != MAX_int32)
		{
			New.Index = Old;
			RoomList[Old].bTouched = false;  // taken
		}
	}
	for (const FRef& Ref : Former)
	{
		FSite& Site = *Sites[Ref.Site];
		Site.Labelled -= Site.Room[Ref.Cell] >= 0 ? 1 : 0;
		Site.Room[Ref.Cell] = -1;
		Suspects.Add(Ref.Site);
	}
	TMap<int32, FRoomRec> Before;
	for (const int32 Room : TouchedRooms)
	{
		Before.Add(Room, MoveTemp(RoomList[Room]));
		RoomList[Room] = FRoomRec();
	}
	int32 Free = 0;
	double Added = 0.0;
	for (const FFound& New : Found)
	{
		if (New.Index >= 0)
		{
			if (New.Index >= RoomList.Num())
			{
				RoomList.SetNum(New.Index + 1);
			}
			RoomList[New.Index].Info.bAlive = true;  // held for it
		}
	}
	for (FFound& New : Found)
	{
		if (New.Index < 0)
		{
			while (Free < RoomList.Num() && RoomList[Free].Info.bAlive)
			{
				++Free;
			}
			if (Free == RoomList.Num())
			{
				RoomList.AddDefaulted();
			}
			New.Index = Free;
		}
		FRoomRec& Rec = RoomList[New.Index];
		Rec.Info.bAlive = true;
		Rec.Info.Cell = CellOf(New.Cells[0]);
		Rec.Info.Bounds = New.Bounds;
		Rec.Info.NumAirCells = New.Cells.Num();
		Rec.Info.Volume = New.Cells.Num() * Dx * Dx * Dx;
		if (const FRoomRec* Old = Before.Find(New.Index))
		{
			// What it said about the last step stays until the next one.
			Rec.Info.WattsFromMachines = Old->Info.WattsFromMachines;
			Rec.Info.WattsThroughWalls = Old->Info.WattsThroughWalls;
			Rec.Info.WattsThroughFloor = Old->Info.WattsThroughFloor;
			Rec.Info.WattsThroughOpenings = Old->Info.WattsThroughOpenings;
			Rec.Info.OutdoorAir = Old->Info.OutdoorAir;
			Rec.PendingJoules = Old->PendingJoules;
		}
		for (const TArray<FRef>* List : { &New.Cells, &New.Bodies })
		{
			for (const FRef& Ref : *List)
			{
				FSite& Site = *Sites[Ref.Site];
				Site.Room[Ref.Cell] = New.Index;
				++Site.Labelled;
			}
		}
		for (const FRef& Ref : New.Cells)
		{
			double& Energy = Sites[Ref.Site]->Energy[Ref.Cell];
			if (Energy < 0.0)
			{
				Energy = AirC * W.Params.AmbientTemperature;  // outdoor air, closed in
				Added += Energy;
			}
		}
		Rec.Cells = MoveTemp(New.Cells);
		Rec.Bodies = MoveTemp(New.Bodies);
		LooseRooms.Add(New.Index);
	}
	// What is no longer in a room is outdoors again, and its heat is gone.
	for (const FRef& Ref : Former)
	{
		FSite& Site = *Sites[Ref.Site];
		if (Site.Kind[Ref.Cell] == Air && Site.Room[Ref.Cell] < 0 && Site.Energy[Ref.Cell] >= 0.0)
		{
			Added -= Site.Energy[Ref.Cell];
			Site.Energy[Ref.Cell] = -1.0;
		}
	}
	TouchedRooms.Reset();
	W.EnergyFromBuilding += Added;
}

// ---------------------------------------------------------------------------------------------
// Refresh: islands
// ---------------------------------------------------------------------------------------------

/** m2 K/W: half a cell. */
double FAAHeatWorld::FRooms::Half(const FRef& Ref) const
{
	const FSite& Site = SiteOf(Ref);
	switch (Site.Kind[Ref.Cell])
	{
	case Body: return BodyHalf[MachineList[Site.Machine[Ref.Cell]].Material];
	case Slab: return SlabHalf;
	default: return AirHalf;
	}
}

/** m2 K/W from the middle of a cell to the surface of a wall on one of its faces. Beyond is the cell on the wall's other side. */
double FAAHeatWorld::FRooms::SideResistance(const FRef& Ref, int32 Face, const FRef& Beyond) const
{
	const FAAHeatParams& P = W.Params;
	if (!IsNode(Ref))
	{
		return P.OutdoorFilm;
	}
	if (SiteOf(Ref).Kind[Ref.Cell] != Slab)
	{
		return Half(Ref) + P.IndoorFilm;
	}
	if (Face == 5)
	{
		return SlabHalf + P.FloorResistance + P.IndoorFilm;  // a wall that lies on the floor
	}
	// Under a foundation is the ground, unless somebody lives there. Nothing goes out of its sides.
	const bool bCeiling = Face == 4 && IsNode(Beyond) && SiteOf(Beyond).Kind[Beyond.Cell] != Slab;
	return bCeiling ? SlabHalf + P.IndoorFilm : Never;
}

FAAHeatWorld::FRooms::FSides FAAHeatWorld::FRooms::SidesOf(const FWall& Wall) const
{
	FSides Sides;
	Sides.High = Wall.Place;
	Sides.Low = Next(Sides.High, Wall.Axis * 2);
	Sides.RLow = SideResistance(Sides.Low, Wall.Axis * 2 + 1, Sides.High);
	Sides.RHigh = SideResistance(Sides.High, Wall.Axis * 2, Sides.Low);
	Sides.bLowJoined = Sides.RLow < Never && IsNode(Sides.Low);
	Sides.bHighJoined = Sides.RHigh < Never && IsNode(Sides.High);
	return Sides;
}

/** W/K between two simulated cells that share a face without a wall. */
double FAAHeatWorld::FRooms::OpenConductance(const FRef& Low, const FRef& High, int32 Axis) const
{
	const FAAHeatParams& P = W.Params;
	const uint8 KindLow = SiteOf(Low).Kind[Low.Cell];
	const uint8 KindHigh = SiteOf(High).Kind[High.Cell];
	if (KindLow != Slab && KindHigh != Slab)
	{
		return Pass(Half(Low) + Half(High));
	}
	if (KindLow == Slab && KindHigh == Slab)
	{
		return SlabG;
	}
	if (Axis != 2)
	{
		return 0.0;  // nothing goes out of the sides of a foundation
	}
	// A film lies between a floor and the air, not between a floor and a machine that stands on it.
	return KindLow == Slab ? Pass(SlabHalf + P.FloorResistance + (KindHigh == Air ? P.IndoorFilm : 0.0) + Half(High))
		: Pass(SlabHalf + (KindLow == Air ? P.IndoorFilm : 0.0) + Half(Low));
}

void FAAHeatWorld::FRooms::ReachRoom(FParts& Parts, int32 Room)
{
	if (RoomList[Room].Round == LastRound)
	{
		return;
	}
	RoomList[Room].Round = LastRound;
	if (RoomList[Room].Island >= 0)
	{
		TakeApart(RoomList[Room].Island);
	}
	Parts.Rooms.Add(Room);
}

void FAAHeatWorld::FRooms::ReachMachine(FParts& Parts, int32 Machine)
{
	if (MachineList[Machine].Round == LastRound)
	{
		return;
	}
	MachineList[Machine].Round = LastRound;
	if (MachineList[Machine].Island >= 0)
	{
		TakeApart(MachineList[Machine].Island);
	}
	Parts.Machines.Add(Machine);
}

void FAAHeatWorld::FRooms::ReachSlab(FParts& Parts, const FRef& Ref)
{
	FSite& Site = SiteOf(Ref);
	if (Site.Visit[Ref.Cell] == LastVisit)
	{
		return;
	}
	Site.Visit[Ref.Cell] = LastVisit;
	if (Site.Island[Ref.Cell] >= 0)
	{
		TakeApart(Site.Island[Ref.Cell]);
	}
	Parts.Slabs.Add(Ref);
}

void FAAHeatWorld::FRooms::ReachWall(FParts& Parts, int32 Wall)
{
	if (Walls[Wall].Round == LastRound)
	{
		return;
	}
	Walls[Wall].Round = LastRound;
	if (Walls[Wall].Island >= 0)
	{
		TakeApart(Walls[Wall].Island);
	}
	Parts.Walls.Add(Wall);
}

void FAAHeatWorld::FRooms::ReachCell(FParts& Parts, const FRef& Ref)
{
	const FSite& Site = SiteOf(Ref);
	switch (Site.Kind[Ref.Cell])
	{
	case Body: ReachMachine(Parts, Site.Machine[Ref.Cell]); break;
	case Slab: ReachSlab(Parts, Ref); break;
	default: ReachRoom(Parts, Site.Room[Ref.Cell]); break;
	}
}

/**
 * Follows every way heat can go from what is in Parts, until nothing new is reached. Whatever is still
 * in an island is taken out of it on the way.
 *
 * A room and its walls always belong together, even if its air passes no heat (AirConductivity 0): whether
 * there is a room decides what they pass on that side, and what a foundation above one of them does. A room
 * can come about far from the last piece that was built, so nothing else would tell them.
 */
void FAAHeatWorld::FRooms::Gather(FParts& Parts)
{
	const auto FromCell = [&](const FRef& Ref)
	{
		const uint8 Kind = SiteOf(Ref).Kind[Ref.Cell];
		ForEachOf<0, 1, 2, 3, 4, 5>([&](auto Number)
		{
			constexpr int32 Face = decltype(Number)::value;
			const int32 Wall = WallOn(Ref, Face);
			const FRef To = Next(Ref, Face);
			if (Wall >= 0)
			{
				if (Kind == Air || SideResistance(Ref, Face, To) < Never)
				{
					ReachWall(Parts, Wall);
				}
			}
			else if (To.Site >= 0)
			{
				const uint8 Other = SiteOf(To).Kind[To.Cell];
				const bool bSideOfSlab = Face < 4 && (Kind == Slab) != (Other == Slab);
				if (!bSideOfSlab && !(Kind == Air && Other == Air) && IsNode(To))
				{
					ReachCell(Parts, To);
				}
			}
		});
	};
	int32 Room = 0, Machine = 0, Slabs = 0, Wall = 0;
	while (true)
	{
		if (Room < Parts.Rooms.Num())
		{
			const int32 Index = Parts.Rooms[Room++];
			for (int32 At = 0; At < RoomList[Index].Cells.Num(); ++At)
			{
				FromCell(RoomList[Index].Cells[At]);
			}
		}
		else if (Machine < Parts.Machines.Num())
		{
			ForEachCell(W.Machines[Parts.Machines[Machine++]].Box, [&](const FIntVector& Cell) { FromCell(Find(Cell)); });
		}
		else if (Slabs < Parts.Slabs.Num())
		{
			const FRef Ref = Parts.Slabs[Slabs++];
			FromCell(Ref);
		}
		else if (Wall < Parts.Walls.Num())
		{
			const int32 Index = Parts.Walls[Wall++];
			const FSides Sides = SidesOf(Walls[Index]);
			const auto IsAirOfRoom = [this](const FRef& Ref) { return IsNode(Ref) && SiteOf(Ref).Kind[Ref.Cell] == Air; };
			if (Sides.bLowJoined || IsAirOfRoom(Sides.Low))
			{
				ReachCell(Parts, Sides.Low);
			}
			if (Sides.bHighJoined || IsAirOfRoom(Sides.High))
			{
				ReachCell(Parts, Sides.High);
			}
			// An opening moves the air of the rooms at all of its faces: they belong together, even if its faces pass no heat.
			if (Walls[Index].Opening >= 0)
			{
				const FAAOpening& Info = Openings[Walls[Index].Opening].Info;
				ForEachCell(Info.Cells, [&](const FIntVector& Cell) { ReachWall(Parts, WallAt(Cell, static_cast<int32>(Info.Axis))); });
				for (const FRef& Side : { Sides.Low, Sides.High })
				{
					if (Side.Site >= 0 && Sites[Side.Site]->Room[Side.Cell] >= 0)
					{
						ReachRoom(Parts, Sites[Side.Site]->Room[Side.Cell]);
					}
				}
			}
		}
		else
		{
			return;
		}
	}
}

int32 FAAHeatWorld::FRooms::MakeIsland(FParts& Parts, int32 LoneSite)
{
	// The order in here depends on places only.
	Parts.Rooms.Sort([this](int32 A, int32 B) { return CellKey(RoomList[A].Info.Cell) < CellKey(RoomList[B].Info.Cell); });
	Parts.Machines.Sort([this](int32 A, int32 B) { return CellKey(W.Machines[A].Box.Min) < CellKey(W.Machines[B].Box.Min); });
	SortCells(Parts.Slabs);
	TArray<TKeyed<int32>> WallOrder;
	WallOrder.Reserve(Parts.Walls.Num());
	int32 NumRuns = 0;
	int32 NumLayers = 0;
	for (const int32 Wall : Parts.Walls)
	{
		WallOrder.Add({ (CellKey(Walls[Wall].Cell) << 2) | Walls[Wall].Axis, Wall });
		const int32 Layers = WallCoef[Walls[Wall].Type].Layers;
		NumRuns += Layers > 0 ? 1 : 0;
		NumLayers += Layers;
	}
	SortByKey(WallOrder);

	const int32 Index = FreeIslands.Num() > 0 ? FreeIslands.Pop(EAllowShrinking::No) : Islands.Add(MakeUnique<FIsland>());
	FIsland& I = *Islands[Index];
	I = FIsland();
	I.bAlive = true;
	I.bLone = LoneSite >= 0;
	I.LoneSite = LoneSite;
	I.AmbientAtRest = W.Params.AmbientTemperature;

	int32 NumNodes = 0;
	for (const int32 Room : Parts.Rooms)
	{
		NumNodes += RoomList[Room].Cells.Num();
	}
	I.FirstBody = NumNodes;
	for (const int32 Machine : Parts.Machines)
	{
		NumNodes += static_cast<int32>(W.Machines[Machine].Box.NumCells());
	}
	I.FirstSlab = NumNodes;
	NumNodes += Parts.Slabs.Num();
	I.Where.SetNumUninitialized(NumNodes);
	I.E.SetNumUninitialized(NumNodes);
	I.T.SetNumUninitialized(NumNodes);
	I.D.SetNumUninitialized(NumNodes);
	I.InvC.SetNumUninitialized(NumNodes);
	int32 Node = 0;
	const auto AddNode = [&, Where = I.Where.GetData(), E = I.E.GetData(), T = I.T.GetData(), InvCs = I.InvC.GetData()](const FRef& Ref, double InvC)
	{
		FSite& Site = SiteOf(Ref);
		Where[Node] = Ref;
		E[Node] = Site.Energy[Ref.Cell];
		InvCs[Node] = InvC;
		T[Node] = E[Node] * InvC;
		Site.Island[Ref.Cell] = Index;
		Site.Node[Ref.Cell] = Node;
		++Node;
	};
	const auto NodeOf = [this](const FRef& Ref) { return SiteOf(Ref).Node[Ref.Cell]; };
	const auto SpanOf = [this](const FRef& Ref)
	{
		const int32 Room = SiteOf(Ref).Room[Ref.Cell];
		return Room >= 0 ? RoomList[Room].Span : -1;
	};
	for (const int32 Room : Parts.Rooms)
	{
		FRoomRec& Rec = RoomList[Room];
		Rec.Island = Index;
		Rec.Span = I.Spans.AddDefaulted();
		FSpan& Span = I.Spans.Last();
		Span.Room = Room;
		Span.First = Node;
		Span.Num = Rec.Cells.Num();
		for (const FRef& Ref : Rec.Cells)
		{
			AddNode(Ref, InvAirC);
		}
	}
	I.BodySpan.Reserve(I.FirstSlab - I.FirstBody);
	for (const int32 Machine : Parts.Machines)
	{
		FMachineRec& Rec = MachineList[Machine];
		Rec.Island = Index;
		Rec.Body = I.Bodies.AddDefaulted();
		FBody& New = I.Bodies.Last();
		New.Machine = Machine;
		New.First = Node;
		New.Num = static_cast<int32>(W.Machines[Machine].Box.NumCells());
		ForEachCell(W.Machines[Machine].Box, [&](const FIntVector& Cell)
		{
			const FRef Ref = Find(Cell);
			AddNode(Ref, W.InvCellHeatCapacity[Rec.Material]);
			I.BodySpan.Add(SpanOf(Ref));
		});
	}
	for (const FRef& Ref : Parts.Slabs)
	{
		AddNode(Ref, 1.0 / SlabC);
	}

	const auto Link = [&](const FRef& Low, const FRef& High, int32 Axis)
	{
		const double G = OpenConductance(Low, High, Axis);
		if (!(G > 0.0))
		{
			return;
		}
		const bool bLowSlab = SiteOf(Low).Kind[Low.Cell] == Slab;
		const bool bHighSlab = SiteOf(High).Kind[High.Cell] == Slab;
		if (bLowSlab != bHighSlab)
		{
			const FRef& Other = bLowSlab ? High : Low;
			I.Floors.Add(FFloorLink{ NodeOf(Other), NodeOf(bLowSlab ? Low : High), SpanOf(Other), G });
		}
		else
		{
			I.Links.Add(FLink{ NodeOf(Low), NodeOf(High), G });
		}
	};
	// Every pair of cells once, from the higher one. Walls come below.
	I.Side.Reserve(2 * I.FirstBody);
	I.Up.Reserve(I.FirstBody);
	for (int32 At = 0; At < I.FirstBody; ++At)
	{
		const FRef Ref = I.Where[At];
		const uint8 WallBits = SiteOf(Ref).WallBits[Ref.Cell];
		ForEachOf<0, 1, 2>([&](auto Number)
		{
			constexpr int32 Axis = decltype(Number)::value;
			if ((WallBits >> Axis) & 1)
			{
				return;
			}
			const FRef Low = Next(Ref, Axis * 2);
			if (SiteOf(Low).Kind[Low.Cell] == Air)
			{
				(Axis == 2 ? I.Up : I.Side).Add(FPair{ NodeOf(Low), At });
			}
			else
			{
				Link(Low, Ref, Axis);
			}
		});
	}
	for (int32 At = I.FirstBody; At < I.FirstSlab; ++At)
	{
		const FRef Ref = I.Where[At];
		ForEachOf<0, 1, 2, 3, 4, 5>([&](auto Number)
		{
			constexpr int32 Face = decltype(Number)::value;
			const FRef Beyond = Next(Ref, Face);
			if (WallOn(Ref, Face) >= 0)
			{
				return;
			}
			if (!IsNode(Beyond))
			{
				I.Outside.Add(FOutLink{ At, Pass(Half(Ref) + AirHalf) });  // like the air of a room, but always as cold as outdoors
			}
			else if ((Face & 1) == 0)
			{
				Link(Beyond, Ref, Face >> 1);
			}
		});
	}
	// Foundations: sideways only to each other.
	I.Links.Reserve(I.Links.Num() + 2 * Parts.Slabs.Num());
	I.Ground.Reserve(Parts.Slabs.Num());
	I.Outside.Reserve(I.Outside.Num() + Parts.Slabs.Num());
	const double SkyG = Pass(SlabHalf + W.Params.FloorResistance + W.Params.OutdoorFilm);
	for (int32 At = I.FirstSlab; At < NumNodes; ++At)
	{
		const FRef Ref = I.Where[At];
		const uint8 WallBits = SiteOf(Ref).WallBits[Ref.Cell];
		ForEachOf<0, 1>([&](auto Number)
		{
			constexpr int32 Axis = decltype(Number)::value;
			const FRef Low = Next(Ref, Axis * 2);
			if (((WallBits >> Axis) & 1) == 0 && Low.Site >= 0 && SiteOf(Low).Kind[Low.Cell] == Slab && SlabG > 0.0)
			{
				I.Links.Add(FLink{ NodeOf(Low), At, SlabG });
			}
		});
		const FRef Under = Next(Ref, 4);
		if (!IsNode(Under))
		{
			I.Ground.Add(FOutLink{ At, GroundG });
		}
		else if ((WallBits & 4) == 0)
		{
			Link(Under, Ref, 2);
		}
		if (!IsNode(Next(Ref, 5)) && WallOn(Ref, 5) < 0)
		{
			I.Outside.Add(FOutLink{ At, SkyG });
		}
	}

	I.Runs.Reserve(NumRuns);
	I.Bare.Reserve(Parts.Walls.Num() - NumRuns);
	I.LayerE.Reserve(NumLayers);
	I.LayerT.Reserve(NumLayers);
	for (const TKeyed<int32>& Item : WallOrder)
	{
		const int32 WallIndex = Item.Value;
		FWall& Wall = Walls[WallIndex];
		const FWallCoef& Coef = WallCoef[Wall.Type];
		const FSides Sides = SidesOf(Wall);
		FRun Run;
		Run.Wall = WallIndex;
		Run.Type = Wall.Type;
		Run.First = I.LayerE.Num();
		Run.A = Sides.bLowJoined ? NodeOf(Sides.Low) : -1;
		Run.B = Sides.bHighJoined ? NodeOf(Sides.High) : -1;
		Run.SpanA = Sides.bLowJoined ? SpanOf(Sides.Low) : -1;
		Run.SpanB = Sides.bHighJoined ? SpanOf(Sides.High) : -1;
		Wall.Island = Index;
		if (Coef.Layers > 0)
		{
			Run.Ga = Pass(Sides.RLow + Coef.HalfLayer);
			Run.Gb = Pass(Sides.RHigh + Coef.HalfLayer);
			for (int32 Layer = 0; Layer < Coef.Layers; ++Layer)
			{
				I.LayerE.Add(Wall.Energy[Layer]);
				I.LayerT.Add(Wall.Energy[Layer] * Coef.InvLayerC);
			}
			Wall.Run = I.Runs.Add(Run);
		}
		else
		{
			Run.Ga = Pass(Sides.RLow + Coef.Resistance + Sides.RHigh);
			Run.Gb = 0.0;
			Wall.Run = I.Bare.Add(Run);
		}
		if (Wall.Opening >= 0)
		{
			I.Openings.AddUnique(Wall.Opening);
		}
	}
	I.Openings.Sort([this](int32 A, int32 B) { return Openings[A].Key < Openings[B].Key; });

	// What the machines feel (spec 004, A4).
	for (FBody& Part : I.Bodies)
	{
		Part.FirstFelt = I.Felt.Num();
		ForEachAirAt(Part.Machine, [&](const FRef& Ref)
		{
			if (IsNode(Ref))
			{
				I.Felt.Add(NodeOf(Ref));
			}
			else
			{
				++Part.FeltOutdoors;
			}
		});
		Part.NumFelt = I.Felt.Num() - Part.FirstFelt;
	}

	uint64 Key = MAX_uint64;
	const auto Lowest = [&Key](uint64 Other) { Key = FMath::Min(Key, Other); };
	for (const int32 Room : Parts.Rooms)
	{
		Lowest(CellKey(RoomList[Room].Info.Cell));
	}
	for (const int32 Machine : Parts.Machines)
	{
		Lowest(CellKey(W.Machines[Machine].Box.Min));
	}
	if (Parts.Slabs.Num() > 0)
	{
		Lowest(CellKey(CellOf(Parts.Slabs[0])));
	}
	if (I.bLone)
	{
		Lowest(CellKey(Walls[WallOrder[0].Value].Cell));
		Sites[LoneSite]->LoneIsland = Index;
	}
	I.Key = (Key << 1) | (I.bLone ? 1 : 0);
	return Index;
}

/** Calls Func for every air cell, in a room or outdoors, that touches a machine's sides or top with no wall between. Site may be -1: outdoors. */
template <typename FuncType>
void FAAHeatWorld::FRooms::ForEachAirAt(int32 Machine, FuncType&& Func) const
{
	const FAACellBox& Box = W.Machines[Machine].Box;
	ForEachCell(Box, [&](const FIntVector& Cell)
	{
		FRef Ref;  // looked up once, and only for cells on the outside
		for (const int32 Face : { 0, 1, 2, 3, 5 })
		{
			const int32 Axis = Face >> 1;
			if (Cell[Axis] != ((Face & 1) ? Box.Max[Axis] - 1 : Box.Min[Axis]))
			{
				continue;  // the machine itself is beyond
			}
			Ref = Ref.Site < 0 ? Find(Cell) : Ref;
			const FRef Beyond = Next(Ref, Face);
			if (WallOn(Ref, Face) < 0 && (Beyond.Site < 0 || Sites[Beyond.Site]->Kind[Beyond.Cell] == Air))
			{
				Func(Beyond);
			}
		}
	});
}

double FAAHeatWorld::FRooms::FeltKelvin(int32 Machine) const
{
	double Sum = 0.0;
	int32 Faces = 0;
	ForEachAirAt(Machine, [&](const FRef& Ref)
	{
		Sum += CellKelvin(Ref);  // of a cell outdoors: the outdoor temperature
		++Faces;
	});
	return Faces > 0 ? Sum / Faces : BodyKelvin(Machine);
}

void FAAHeatWorld::FRooms::FindIslands()
{
	if (LooseRooms.Num() + LooseMachines.Num() + LooseSlabs.Num() + LooseWalls.Num() == 0)
	{
		OrderIslands();
		return;
	}
	++LastRound;
	++LastVisit;
	TArray<int32> Made;
	FParts& Parts = Reached;
	Parts.Reset();
	const auto Finish = [&]
	{
		Gather(Parts);
		Made.Add(MakeIsland(Parts, -1));
		Parts.Reset();
	};
	// The lists can grow while they are read: what is reached is taken out of its island.
	for (int32 At = 0; At < LooseRooms.Num(); ++At)
	{
		const int32 Room = LooseRooms[At];
		if (RoomList[Room].Info.bAlive && RoomList[Room].Island < 0)
		{
			ReachRoom(Parts, Room);
			Finish();
		}
	}
	for (int32 At = 0; At < LooseMachines.Num(); ++At)
	{
		const int32 Machine = LooseMachines[At];
		if (MachineList[Machine].Material >= 0 && MachineList[Machine].Island < 0)
		{
			ReachMachine(Parts, Machine);
			Finish();
		}
	}
	for (int32 At = 0; At < LooseSlabs.Num(); ++At)
	{
		const FRef Ref = LooseSlabs[At];
		if (Sites[Ref.Site]->Kind[Ref.Cell] == Slab && Sites[Ref.Site]->Island[Ref.Cell] < 0)
		{
			ReachSlab(Parts, Ref);
			Finish();
		}
	}
	// Walls that touch nothing simulated are gathered by the place they stand in.
	TArray<TPair<int32, int32>> Lone;  // place, wall
	for (int32 At = 0; At < LooseWalls.Num(); ++At)
	{
		const int32 Index = LooseWalls[At];
		if (!Walls[Index].bAlive || Walls[Index].Island >= 0 || Walls[Index].Round == LastRound)
		{
			continue;
		}
		const int32 Place = FindSite(ToSite(Walls[Index].Cell));
		if (Sites[Place]->LoneIsland >= 0)
		{
			TakeApart(Sites[Place]->LoneIsland);
		}
		Walls[Index].Round = LastRound;
		Lone.Emplace(Place, Index);
	}
	Lone.Sort([](const TPair<int32, int32>& A, const TPair<int32, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
	for (int32 At = 0; At < Lone.Num();)
	{
		const int32 Place = Lone[At].Key;
		Parts.Reset();
		for (; At < Lone.Num() && Lone[At].Key == Place; ++At)
		{
			Parts.Walls.Add(Lone[At].Value);
		}
		Made.Add(MakeIsland(Parts, Place));
	}
	LooseRooms.Reset();
	LooseMachines.Reset();
	LooseSlabs.Reset();
	LooseWalls.Reset();
	for (const int32 Index : Made)
	{
		FIsland& Island = *Islands[Index];
		for (const int32 Opening : Island.Openings)
		{
			FindOpeningSides(Openings[Opening]);
		}
		FindDraughts(Island);
	}
	OrderIslands();
}

void FAAHeatWorld::FRooms::OrderIslands()
{
	Order.Reset();
	for (int32 Index = 0; Index < Islands.Num(); ++Index)
	{
		if (Islands[Index]->bAlive)
		{
			Order.Add(Index);
		}
	}
	Order.Sort([this](int32 A, int32 B) { return Islands[A]->Key < Islands[B]->Key; });
}

/** Which rooms an opening joins: those at its first face, lowest first, that has no foundation on that side. */
void FAAHeatWorld::FRooms::FindOpeningSides(FOpeningRec& Rec)
{
	int32 Room[2] = { -1, -1 };
	bool bAir[2] = { false, false };
	const int32 Axis = static_cast<int32>(Rec.Info.Axis);
	ForEachCell(Rec.Info.Cells, [&](const FIntVector& Cell)
	{
		const FRef High = Find(Cell);
		const FRef Sides[2] = { Next(High, Axis * 2), High };
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FRef& Ref = Sides[Side];
			if (!bAir[Side] && (Ref.Site < 0 || Sites[Ref.Site]->Kind[Ref.Cell] != Slab))
			{
				bAir[Side] = true;
				Room[Side] = Ref.Site >= 0 ? Sites[Ref.Site]->Room[Ref.Cell] : -1;
			}
		}
	});
	Rec.Info.RoomLow = Room[0];
	Rec.Info.RoomHigh = Room[1];
	Rec.bJoins = bAir[0] && bAir[1] && Room[0] != Room[1];
}

/**
 * How well the open openings of an island pass air (spec 004, A3).
 *
 * Through the openings from one room to outdoors as much air comes in as goes out. Each is cut into
 * strips; the height at which nothing flows is found by halving; then the flow is
 * discharge x sqrt(2 g dT / T) x (sum over the strips above that height of area x sqrt(height above it)).
 * The sum depends only on what is open, so it is worked out here and not in every step.
 */
void FAAHeatWorld::FRooms::FindDraughts(FIsland& Island)
{
	struct FStrip
	{
		double Area, Z;
	};
	const FAAHeatParams& P = W.Params;
	Island.Doors.Reset();
	TArray<FStrip> Strips;
	for (int32 Index = 0; Index < Island.Spans.Num(); ++Index)
	{
		FSpan& Span = Island.Spans[Index];
		Strips.Reset();
		TArray<int32>& Mine = RoomList[Span.Room].Info.Openings;
		Mine.Reset();
		for (const int32 Opening : Island.Openings)
		{
			const FOpeningRec& Rec = Openings[Opening];
			const FAAOpening& Info = Rec.Info;
			if (Info.RoomLow != Span.Room && Info.RoomHigh != Span.Room)
			{
				continue;
			}
			Mine.Add(Opening);
			const int32 Other = Info.RoomLow == Span.Room ? Info.RoomHigh : Info.RoomLow;
			if (!Info.bOpen || !Rec.bJoins)
			{
				continue;
			}
			if (Other >= 0)
			{
				if (Info.RoomLow == Span.Room)  // each door once
				{
					Island.Doors.Add(FDoor{ Index, RoomList[Other].Span, P.RoomExchange * Info.Area * std::sqrt(GravityOnEarth * Info.Height), 0.0 });
				}
				continue;
			}
			const int32 Count = FMath::Max(1, FMath::CeilToInt32(Info.Height / P.OpeningStrip - 1.0e-9));
			for (int32 Strip = 0; Strip < Count; ++Strip)
			{
				Strips.Add(FStrip{ Info.Area / Count, Info.Middle - 0.5 * Info.Height + (Strip + 0.5) * Info.Height / Count });
			}
		}
		Span.Draught = 0.0;
		if (Strips.Num() > 1)
		{
			double Low = Strips[0].Z;
			double High = Strips[0].Z;
			for (const FStrip& Strip : Strips)
			{
				Low = FMath::Min(Low, Strip.Z);
				High = FMath::Max(High, Strip.Z);
			}
			const auto Above = [&Strips](double Neutral)
			{
				double Sum = 0.0;
				for (const FStrip& Strip : Strips)
				{
					Sum += Strip.Z > Neutral ? Strip.Area * std::sqrt(Strip.Z - Neutral) : 0.0;
				}
				return Sum;
			};
			const auto Below = [&Strips](double Neutral)
			{
				double Sum = 0.0;
				for (const FStrip& Strip : Strips)
				{
					Sum += Strip.Z < Neutral ? Strip.Area * std::sqrt(Neutral - Strip.Z) : 0.0;
				}
				return Sum;
			};
			for (int32 Round = 0; Round < 100 && Low < High; ++Round)
			{
				const double Middle = 0.5 * (Low + High);
				if (Middle <= Low || Middle >= High)
				{
					break;  // as fine as a double goes
				}
				(Above(Middle) > Below(Middle) ? Low : High) = Middle;
			}
			Span.Draught = Above(0.5 * (Low + High));
		}
		Mine.Sort();
	}
}

void FAAHeatWorld::FRooms::SweepSites()
{
	bool bLowest = false;
	for (const int32 Index : Suspects)
	{
		if (Sites[Index].IsValid() && Sites[Index]->Built == 0)
		{
			bLowest |= Sites[Index]->Coord.Z <= LowestSite;
			if (Sites[Index]->Labelled == 0)
			{
				DropSite(Index);
			}
		}
	}
	Suspects.Reset();
	if (bLowest)
	{
		LowestSite = MAX_int32;
		for (const TUniquePtr<FSite>& Site : Sites)
		{
			if (Site.IsValid() && Site->Built > 0)
			{
				LowestSite = FMath::Min(LowestSite, Site->Coord.Z);
			}
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Cells and walls
// ---------------------------------------------------------------------------------------------

bool FAAHeatWorld::FRooms::IsFoundation(const FIntVector& Cell) const
{
	const FRef Ref = Find(Cell);
	return Ref.Site >= 0 && Sites[Ref.Site]->Kind[Ref.Cell] == Slab;
}

int32 FAAHeatWorld::FRooms::WallAt(const FIntVector& Cell, int32 Axis) const
{
	const FRef Ref = Find(Cell);
	return Ref.Site >= 0 ? Sites[Ref.Site]->Wall[Axis][Ref.Cell] : -1;
}

int32 FAAHeatWorld::FRooms::GetWall(const FIntVector& Cell, int32 Axis) const
{
	const int32 Wall = Axis >= 0 && Axis <= 2 ? WallAt(Cell, Axis) : -1;
	return Wall >= 0 ? Walls[Wall].Type : -1;
}

bool FAAHeatWorld::FRooms::IsSimulated(const FIntVector& Cell)
{
	Refresh();
	return HasHeat(Find(Cell));
}

double FAAHeatWorld::FRooms::GetKelvin(const FIntVector& Cell)
{
	Refresh();
	return CellKelvin(Find(Cell));
}

double FAAHeatWorld::FRooms::GetEnergy(const FIntVector& Cell)
{
	Refresh();
	const FRef Ref = Find(Cell);
	return HasHeat(Ref) ? CellEnergy(Ref) : 0.0;
}

int32 FAAHeatWorld::FRooms::GetMaterial(const FIntVector& Cell)
{
	const FRef Ref = Find(Cell);
	if (Ref.Site < 0)
	{
		return 0;
	}
	const FSite& Site = *Sites[Ref.Site];
	return Site.Kind[Ref.Cell] == Slab ? SlabMaterial : (Site.Kind[Ref.Cell] == Body ? MachineList[Site.Machine[Ref.Cell]].Material : 0);
}

template <typename FuncType>
void FAAHeatWorld::FRooms::ForEachNodeIn(const FAACellBox& Box, FuncType&& Func)
{
	ForEachSiteIn(Box, [&](int32 Index, const FIntVector& Lo, const FIntVector& Hi)
	{
		const FSite& Site = *Sites[Index];
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					const int32 Cell = X + CS * Y + CS2 * Z;
					if (Site.Island[Cell] >= 0)
					{
						Func(*Islands[Site.Island[Cell]], Site.Node[Cell]);
					}
				}
			}
		}
	});
}

double FAAHeatWorld::FRooms::GetMeanTemperature(const FAACellBox& Box)
{
	const int64 NumCells = Box.NumCells();
	const double Ambient = W.Params.AmbientTemperature;
	if (NumCells <= 0)
	{
		return Ambient;
	}
	Refresh();
	double Sum = 0.0;
	int64 Counted = 0;
	ForEachNodeIn(Box, [&](FIsland& Island, int32 Node)
	{
		Sum += Island.T[Node];
		++Counted;
	});
	return (Sum + static_cast<double>(NumCells - Counted) * Ambient) / static_cast<double>(NumCells);
}

double FAAHeatWorld::FRooms::GetHeatCapacity(const FAACellBox& Box)
{
	Refresh();
	double Sum = 0.0;
	ForEachNodeIn(Box, [&](FIsland& Island, int32 Node) { Sum += CellCapacity(Island.Where[Node]); });
	return Sum;
}

double FAAHeatWorld::FRooms::GetLumpTemperature(const FAACellBox& Box)
{
	Refresh();
	double Heat = 0.0;
	double Capacity = 0.0;
	ForEachNodeIn(Box, [&](FIsland& Island, int32 Node)
	{
		const double C = CellCapacity(Island.Where[Node]);
		Heat += C * Island.T[Node];
		Capacity += C;
	});
	return Capacity > 0.0 ? Heat / Capacity : static_cast<double>(W.Params.AmbientTemperature);
}

/** Gives a cell heat, between nothing at all and the highest temperature there is. Returns what it took. */
double FAAHeatWorld::FRooms::Give(FIsland& Island, int32 Node, double Joules)
{
	const double Before = Island.E[Node];
	const double Most = FMath::Max(Before, CellCapacity(Island.Where[Node]) * AALimits::MaxTemperature);
	const double After = Before + Joules;
	const double Now = After >= 0.0 ? (Joules > 0.0 ? FMath::Min(After, Most) : After) : 0.0;
	Island.E[Node] = Now;
	Island.T[Node] = Now * Island.InvC[Node];
	Wake(Island);
	return Now == After ? Joules : Now - Before;
}

void FAAHeatWorld::FRooms::SetTemperature(const FAACellBox& Box, double Kelvin)
{
	Refresh();
	++Changes;
	ForEachNodeIn(Box, [&](FIsland& Island, int32 Node)
	{
		const double Before = Island.E[Node];
		Island.E[Node] = CellCapacity(Island.Where[Node]) * Kelvin;
		Island.T[Node] = Island.E[Node] * Island.InvC[Node];
		W.EnergyFromBuilding += Island.E[Node] - Before;
		Wake(Island);
	});
}

double FAAHeatWorld::FRooms::AddHeat(const FAACellBox& Box, double Joules)
{
	const int64 NumCells = Box.NumCells();
	if (NumCells <= 0 || !FMath::IsFinite(Joules) || Joules == 0.0)
	{
		return 0.0;
	}
	Refresh();
	++Changes;
	const double PerCell = Joules / static_cast<double>(NumCells);
	double Taken = 0.0;
	int64 Counted = 0;
	ForEachNodeIn(Box, [&](FIsland& Island, int32 Node)
	{
		Taken += Give(Island, Node, PerCell);
		++Counted;
	});
	// Outdoors takes whatever it is given, and is no warmer for it.
	const double Outdoors = PerCell * static_cast<double>(NumCells - Counted);
	W.EnergyLostToAmbient += Outdoors;
	return Taken + Outdoors;
}

double FAAHeatWorld::FRooms::AddHeatAsLump(const FAACellBox& Box, double Joules)
{
	const double Capacity = GetHeatCapacity(Box);
	if (!(Capacity > 0.0) || !FMath::IsFinite(Joules) || Joules == 0.0)
	{
		return 0.0;
	}
	++Changes;
	const double Change = Joules / Capacity;  // the same for every cell, in kelvin
	double Taken = 0.0;
	ForEachNodeIn(Box, [&](FIsland& Island, int32 Node) { Taken += Give(Island, Node, CellCapacity(Island.Where[Node]) * Change); });
	return Taken;
}

double FAAHeatWorld::FRooms::ExchangeWithCell(const FIntVector& Cell, double BodyHeatCapacity, double& BodyEnergy, double UA, double Dt)
{
	Refresh();
	const FRef Ref = Find(Cell);
	const bool bOutdoors = !HasHeat(Ref);
	const double BodyKelvin = BodyEnergy / BodyHeatCapacity;
	// Two bodies joined by UA: their difference dies away as exp(-UA dt (1/Ca + 1/Cb)), and the heat that has
	// crossed by then is the reduced capacity times the part of the difference gone. Outdoors never warms.
	const double Capacity = bOutdoors ? 0.0 : CellCapacity(Ref);
	const double Reduced = bOutdoors ? BodyHeatCapacity : (Capacity * BodyHeatCapacity) / (Capacity + BodyHeatCapacity);
	const double Wanted = Reduced * (BodyKelvin - CellKelvin(Ref)) * -std::expm1(-UA * Dt / Reduced);
	if (!FMath::IsFinite(Wanted) || Wanted == 0.0)
	{
		return 0.0;
	}
	const double Asked = FMath::Min(Wanted, BodyEnergy);  // it cannot give more than it has
	double Taken = Asked;
	if (bOutdoors)
	{
		W.EnergyLostToAmbient += Asked;
	}
	else
	{
		++Changes;
		Taken = Give(*Islands[Sites[Ref.Site]->Island[Ref.Cell]], Sites[Ref.Site]->Node[Ref.Cell], Asked);
	}
	BodyEnergy = FMath::Max(BodyEnergy - Taken, 0.0);
	W.EnergyFromBodies += Taken;
	return Taken;
}

double FAAHeatWorld::FRooms::AddMachineHeat(int32 Machine, double Joules)
{
	Refresh();
	++Changes;
	FIsland& Island = *Islands[MachineList[Machine].Island];
	const FBody& Part = Island.Bodies[MachineList[Machine].Body];
	const double PerCell = Joules / Part.Num;
	double Taken = 0.0;
	for (int32 Node = Part.First; Node < Part.First + Part.Num; ++Node)
	{
		const double Given = Give(Island, Node, PerCell);
		const int32 Span = Island.BodySpan[Node - Island.FirstBody];
		if (Span >= 0)
		{
			RoomList[Island.Spans[Span].Room].PendingJoules += Given;
		}
		Taken += Given;
	}
	W.EnergyFromMachines += Taken;
	return Taken;
}

double FAAHeatWorld::FRooms::GetFaceConductance(const FIntVector& Cell, int32 Axis)
{
	Refresh();
	const FRef High = Find(Cell);
	if (High.Site < 0)
	{
		return 0.0;
	}
	const FRef Low = Next(High, Axis * 2);
	const int32 Wall = Sites[High.Site]->Wall[Axis][High.Cell];
	if (Wall >= 0)
	{
		const FSides Sides = SidesOf(Walls[Wall]);
		return Pass(Sides.RLow + WallCoef[Walls[Wall].Type].Resistance + Sides.RHigh);
	}
	return IsNode(Low) && IsNode(High) ? OpenConductance(Low, High, Axis) : 0.0;
}

bool FAAHeatWorld::FRooms::GetWallFaceTemperature(const FIntVector& From, int32 Axis, bool bHighFace, float& OutKelvin)
{
	if (Axis < 0 || Axis > 2 || !CoordOk(From))
	{
		return false;
	}
	Refresh();
	const int32 Index = WallAt(bHighFace ? From + Toward[Axis * 2 + 1] : From, Axis);
	if (Index < 0)
	{
		return false;
	}
	// Seen from its low side if it stands on the high face of the cell we look from.
	const FWall& Wall = Walls[Index];
	const FWallCoef& Coef = WallCoef[Wall.Type];
	const FSides Sides = SidesOf(Wall);
	const FRef& Near = bHighFace ? Sides.Low : Sides.High;
	const FRef& Far = bHighFace ? Sides.High : Sides.Low;
	const double RNear = bHighFace ? Sides.RLow : Sides.RHigh;
	const double RFar = bHighFace ? Sides.RHigh : Sides.RLow;
	const double NearKelvin = CellKelvin(Near);
	// The surface lies between the film on this side and what is behind it: half a layer, or the whole wall if it holds no heat.
	double Behind = 0.0;
	double BehindKelvin = 0.0;
	if (Coef.Layers > 0)
	{
		const FIsland& Island = *Islands[Wall.Island];
		const FRun& Run = Island.Runs[Wall.Run];
		Behind = Coef.HalfLayer;
		BehindKelvin = Island.LayerT[Run.First + (bHighFace ? 0 : Coef.Layers - 1)];
	}
	else
	{
		Behind = Coef.Resistance + RFar;
		BehindKelvin = CellKelvin(Far);
	}
	const double Total = RNear + Behind;
	OutKelvin = static_cast<float>(!(RNear < Never) || !(Total < Never) ? (Behind < Never ? BehindKelvin : NearKelvin) : BehindKelvin + (NearKelvin - BehindKelvin) * (Behind / Total));
	return true;
}

void FAAHeatWorld::FRooms::SetWallTemperature(const FAACellBox& Cells, int32 Axis, double Kelvin)
{
	if (Axis < 0 || Axis > 2)
	{
		return;
	}
	Refresh();
	++Changes;
	ForEachSiteIn(Cells, [&](int32 Index, const FIntVector& Lo, const FIntVector& Hi)
	{
		const FSite& Site = *Sites[Index];
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					const int32 At = Site.Wall[Axis][X + CS * Y + CS2 * Z];
					if (At < 0 || WallCoef[Walls[At].Type].Layers == 0)
					{
						continue;
					}
					const FWallCoef& Coef = WallCoef[Walls[At].Type];
					FIsland& Island = *Islands[Walls[At].Island];
					const int32 First = Island.Runs[Walls[At].Run].First;
					for (int32 Layer = First; Layer < First + Coef.Layers; ++Layer)
					{
						const double Before = Island.LayerE[Layer];
						Island.LayerE[Layer] = Coef.LayerC * Kelvin;
						Island.LayerT[Layer] = Island.LayerE[Layer] * Coef.InvLayerC;
						W.EnergyFromBuilding += Island.LayerE[Layer] - Before;
					}
					Wake(Island);
				}
			}
		}
	});
}

// ---------------------------------------------------------------------------------------------
// Rooms and openings: questions
// ---------------------------------------------------------------------------------------------

const FAAOpening& FAAHeatWorld::FRooms::GetOpening(int32 Opening)
{
	Refresh();
	return Openings.IsValidIndex(Opening) ? Openings[Opening].Info : NoOpening;
}

int32 FAAHeatWorld::FRooms::GetRoomAt(const FIntVector& Cell)
{
	Refresh();
	const FRef Ref = Find(Cell);
	return Ref.Site >= 0 ? Sites[Ref.Site]->Room[Ref.Cell] : -1;
}

int32 FAAHeatWorld::FRooms::NumRooms()
{
	Refresh();
	int32 Count = RoomList.Num();
	while (Count > 0 && !RoomList[Count - 1].Info.bAlive)
	{
		--Count;
	}
	return Count;
}

const FAARoom& FAAHeatWorld::FRooms::GetRoom(int32 Room)
{
	Refresh();
	if (!RoomList.IsValidIndex(Room) || !RoomList[Room].Info.bAlive)
	{
		return NoRoom;
	}
	FRoomRec& Rec = RoomList[Room];
	const FIsland& Island = *Islands[Rec.Island];
	const FSpan& Span = Island.Spans[Rec.Span];
	double Sum = 0.0;
	for (int32 Node = Span.First; Node < Span.First + Span.Num; ++Node)
	{
		Sum += Island.T[Node];
	}
	Rec.Info.MeanKelvin = Sum / Span.Num;
	return Rec.Info;
}

/** Whether a wall or a foundation stands between a cell and the one beyond a face of it. */
bool FAAHeatWorld::FRooms::IsBlocked(const FIntVector& From, int32 Face) const
{
	const FIntVector Beyond = From + Toward[Face];
	return WallAt((Face & 1) ? Beyond : From, Face >> 1) >= 0 || IsFoundation(Beyond);
}

/** Whether a cell with the sky above it lies under a hole in a roof, or in a yard: from it, on its level, there is no way on under the open sky. */
bool FAAHeatWorld::FRooms::IsPit(const FIntVector& Cell) const
{
	for (int32 Face = 0; Face < 4; ++Face)
	{
		FIntVector At = Cell;
		int32 Step = 0;
		while (Step < SightCells && !IsBlocked(At, Face) && SeesSky(At + Toward[Face]))
		{
			At += Toward[Face];
			++Step;
		}
		if (Step == SightCells)
		{
			return false;  // nothing in the way
		}
	}
	TSet<FIntVector> Seen;
	TArray<FIntVector> Ahead;
	Seen.Add(Cell);
	Ahead.Add(Cell);
	while (Ahead.Num() > 0)
	{
		const FIntVector At = Ahead.Pop(EAllowShrinking::No);
		for (int32 Face = 0; Face < 4; ++Face)
		{
			const FIntVector Beyond = At + Toward[Face];
			if (IsBlocked(At, Face) || !SeesSky(Beyond) || Seen.Contains(Beyond))
			{
				continue;
			}
			if (Seen.Num() >= MaxPitCells)
			{
				return false;
			}
			Seen.Add(Beyond);
			Ahead.Add(Beyond);
		}
	}
	return true;
}

bool FAAHeatWorld::FRooms::FindGap(const TArray<FIntVector>& Way, FIntVector& OutCell, int32& OutAxis) const
{
	int32 Best = 0;        // the step with the most closed faces beside it, in its plane: the last of them
	int32 Most = 0;
	bool bUnder = false;   // that step goes under a wall, with nothing below
	int32 LastDown = 0;    // the last step down before it
	int32 Leaves = 0;      // the first step from under a roof to the open sky
	int32 Down = 0;
	for (int32 Step = 0; Step < Way.Num(); ++Step)
	{
		if (!CoordOk(Way[Step]))
		{
			return false;
		}
		if (Step == 0)
		{
			continue;
		}
		const FIntVector& From = Way[Step - 1];
		int32 Face = 0;
		while (Face < 6 && From + Toward[Face] != Way[Step])
		{
			++Face;
		}
		if (Face == 6 || IsBlocked(From, Face))
		{
			return false;  // no way
		}
		int32 Closed = 0;
		int32 Above = 0;
		for (int32 Beside = 0; Beside < 6; ++Beside)
		{
			if (Beside >> 1 != Face >> 1 && IsBlocked(From + Toward[Beside], Face))
			{
				++Closed;
				Above += Beside == 5 ? 1 : 0;
			}
		}
		if (Closed > 0 && Closed >= Most)
		{
			Most = Closed;
			Best = Step;
			LastDown = Down;
			bUnder = false;
			if (Closed == 1 && Above == 1)
			{
				// Only the wall above it: a low hole in a wall, or the way under the feet of a hut without a floor.
				bUnder = true;
				for (FIntVector Below = From; bUnder && (Below.Z >> 4) >= LowestSite; --Below.Z)
				{
					bUnder = !IsBlocked(Below, 4);
				}
			}
		}
		Down = Face == 4 ? Step : Down;
		if (Leaves == 0 && SeesSky(Way[Step]) && !SeesSky(From))
		{
			Leaves = Step;
		}
	}
	const int32 Gap = Best > 0 ? (bUnder && LastDown > 0 ? LastDown : Best) : Leaves;
	if (Gap == 0)
	{
		return false;
	}
	const FIntVector Moved = Way[Gap] - Way[Gap - 1];
	OutAxis = Moved.X != 0 ? 0 : (Moved.Y != 0 ? 1 : 2);
	OutCell = Moved[OutAxis] > 0 ? Way[Gap] : Way[Gap - 1];  // a face belongs to the cell above it on its axis
	return true;
}

bool FAAHeatWorld::FRooms::FindWayOut(const FIntVector& Cell, TArray<FIntVector>& OutPath)
{
	if (!CoordOk(Cell))
	{
		return false;
	}
	Refresh();
	const FRef Known = Find(Cell);
	if (Known.Site >= 0 && (Sites[Known.Site]->Kind[Known.Cell] == Slab || Sites[Known.Site]->Room[Known.Cell] >= 0))
	{
		return false;
	}
	const auto ClimbOut = [&]
	{
		FIntVector Last = OutPath.Last();
		for (int32 Level = 0; Level < MaxPitDepth && IsPit(Last); ++Level)
		{
			++Last.Z;
			OutPath.Add(Last);
		}
	};
	if (SeesSky(Cell))
	{
		OutPath.Add(Cell);
		ClimbOut();
		return true;
	}
	// Step by step in all directions at once: the first cell under open sky is one of the nearest.
	const uint32 Stamp = ++LastVisit;
	const int32 LowestZ = LowestSite * CS - 1;  // deeper than one cell below everything there is nothing to go round
	Stack.Reset();
	Stack.Add(Make(Cell));
	Sites[Stack[0].Site]->Visit[Stack[0].Cell] = Stamp;
	FRef Found;
	for (int32 Head = 0; Head < Stack.Num() && Stack.Num() < MaxWayCells && Found.Site < 0; ++Head)
	{
		const FRef At = Stack[Head];
		for (int32 Face = 5; Face >= 0; --Face)
		{
			if (WallOn(At, Face) >= 0 || (Face == 4 && CellOf(At).Z <= LowestZ))
			{
				continue;
			}
			FRef To = Next(At, Face);
			if (To.Site < 0)
			{
				To.Site = MakeSite(Sites[At.Site]->Coord + Toward[Face]);
			}
			FSite& Site = *Sites[To.Site];
			if (Site.Kind[To.Cell] == Slab || Site.Visit[To.Cell] == Stamp)
			{
				continue;
			}
			Site.Visit[To.Cell] = Stamp;
			Site.From[To.Cell] = static_cast<uint8>(Face);
			Stack.Add(To);
			if (SeesSky(Site, To.Cell))
			{
				Found = To;
				break;
			}
		}
	}
	if (Found.Site >= 0)
	{
		const FRef Start = Stack[0];
		while (Found.Site != Start.Site || Found.Cell != Start.Cell)
		{
			OutPath.Add(CellOf(Found));
			Found = Next(Found, Sites[Found.Site]->From[Found.Cell] ^ 1);
		}
		OutPath.Add(Cell);
		Algo::Reverse(OutPath);
		ClimbOut();
	}
	SweepSites();  // those only this search came through
	return OutPath.Num() > 0;
}
