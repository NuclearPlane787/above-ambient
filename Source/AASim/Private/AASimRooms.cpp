#include "AASimHeat.h"

// Worlds with rooms (FAAHeatParams::bRooms; spec 004, part A).
//
// This is the interface only: every call answers as if the world had no rooms, and refuses what it is
// asked to build. The bodies come with stages A2 to A4.

namespace
{
	const FAAOpening NoOpening;
	const FAARoom NoRoom;
}

FAAOpening FAAOpening::OnFaces(const FAACellBox& Cells, EAAAxis Axis, int32 WallType, bool bOpen, float CellSize)
{
	FAAOpening Opening;
	Opening.Cells = Cells;
	Opening.Axis = Axis;
	Opening.WallType = WallType;
	Opening.bOpen = bOpen;
	const double Dx = CellSize;
	Opening.Area = static_cast<double>(Cells.NumCells()) * Dx * Dx;
	if (Axis == EAAAxis::Z)
	{
		// Flat: the faces lie at the bottom of the cells.
		Opening.Height = 0.0;
		Opening.Middle = Cells.Min.Z * Dx;
	}
	else
	{
		Opening.Height = (static_cast<double>(Cells.Max.Z) - Cells.Min.Z) * Dx;
		Opening.Middle = 0.5 * (static_cast<double>(Cells.Max.Z) + Cells.Min.Z) * Dx;
	}
	return Opening;
}

void FAAHeatWorld::SetDeepGroundTemperature(float Kelvin)
{
}

bool FAAHeatWorld::GetWallFaceTemperature(const FIntVector& From, EAAAxis Axis, bool bHighFace, float& OutKelvin) const
{
	return false;
}

void FAAHeatWorld::SetWallTemperature(const FAACellBox& Cells, EAAAxis Axis, float Kelvin)
{
}

int32 FAAHeatWorld::AddFoundation(const FAACellBox& Cells)
{
	return 0;
}

int32 FAAHeatWorld::RemoveFoundation(const FAACellBox& Cells)
{
	return 0;
}

bool FAAHeatWorld::IsFoundation(const FIntVector& Cell) const
{
	return false;
}

int32 FAAHeatWorld::AddOpening(const FAAOpening& Opening)
{
	return -1;
}

void FAAHeatWorld::SetOpeningOpen(int32 Opening, bool bOpen)
{
}

void FAAHeatWorld::RemoveOpening(int32 Opening)
{
}

int32 FAAHeatWorld::NumOpenings() const
{
	return 0;
}

const FAAOpening& FAAHeatWorld::GetOpening(int32 Opening) const
{
	return NoOpening;
}

int32 FAAHeatWorld::GetRoomAt(const FIntVector& Cell) const
{
	return -1;
}

int32 FAAHeatWorld::NumRooms() const
{
	return 0;
}

const FAARoom& FAAHeatWorld::GetRoom(int32 Room) const
{
	return NoRoom;
}

bool FAAHeatWorld::FindWayOut(const FIntVector& Cell, TArray<FIntVector>& OutPath) const
{
	OutPath.Reset();
	return false;
}

int32 FAAHeatWorld::GetBodyMaterial(double HeatMassKg, int64 NumCells)
{
	return -1;
}

bool FAAHeatWorld::RemoveMachine(int32 Index)
{
	return false;
}

FAAHeatBooks FAAHeatWorld::GetBooks() const
{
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

bool FAAHeatWorld::CopyChunk(const FIntVector& Chunk, TArrayView<float> OutKelvin) const
{
	if (OutKelvin.Num() != CellsPerChunk)
	{
		return false;
	}
	for (int32 Index = 0; Index < CellsPerChunk; ++Index)
	{
		const FIntVector In(Index % ChunkSize, (Index / ChunkSize) % ChunkSize, Index / (ChunkSize * ChunkSize));
		OutKelvin[Index] = GetTemperature(FIntVector(Chunk.X * ChunkSize + In.X, Chunk.Y * ChunkSize + In.Y, Chunk.Z * ChunkSize + In.Z));
	}
	return true;
}

uint32 FAAHeatWorld::GetChunkRevision(const FIntVector& Chunk) const
{
	return RevisionBase + static_cast<uint32>(StepCount);
}
