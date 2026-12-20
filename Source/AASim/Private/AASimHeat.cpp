#include "AASimHeat.h"

#include "AASimArchive.h"
#include "AASimJson.h"
#include "Async/ParallelFor.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"

// ---------------------------------------------------------------------------------------------
// Materials
// ---------------------------------------------------------------------------------------------

bool FAAMaterialTable::LoadFromJsonString(const FString& Json, FString& OutError)
{
	Materials.Reset();
	ConductivityScale = 1.0;
	SpecificHeatScale = 1.0;

	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	if (!Root.IsObject())
	{
		OutError = TEXT("materials: the top level must be an object");
		return false;
	}
	if (const FAAJsonValue* Scale = Root.Find(TEXT("scale")))
	{
		Scale->GetNumber(TEXT("conductivity"), ConductivityScale);
		Scale->GetNumber(TEXT("specificHeat"), SpecificHeatScale);
	}
	if (!(ConductivityScale > 0.0) || !(SpecificHeatScale > 0.0))
	{
		OutError = TEXT("materials: scale factors must be positive");
		return false;
	}
	const FAAJsonValue* List = Root.Find(TEXT("materials"));
	if (List == nullptr || !List->IsArray() || List->Items.Num() == 0)
	{
		OutError = TEXT("materials: 'materials' must be a non-empty array");
		return false;
	}
	for (const FAAJsonValue& Entry : List->Items)
	{
		FAAMaterial Material;
		double Density = 0.0;
		double SpecificHeat = 0.0;
		double Conductivity = 0.0;
		if (!Entry.GetString(TEXT("name"), Material.Name) || !Entry.GetNumber(TEXT("density"), Density) ||
			!Entry.GetNumber(TEXT("specificHeat"), SpecificHeat) || !Entry.GetNumber(TEXT("conductivity"), Conductivity) ||
			!Entry.GetBool(TEXT("isSolid"), Material.bIsSolid))
		{
			OutError = FString::Printf(TEXT("materials: entry %d needs name, density, specificHeat, conductivity and isSolid"), Materials.Num());
			Materials.Reset();
			return false;
		}
		Material.Density = static_cast<float>(Density);
		Material.SpecificHeat = static_cast<float>(SpecificHeat * SpecificHeatScale);
		Material.Conductivity = static_cast<float>(Conductivity * ConductivityScale);
		if (Find(*Material.Name) >= 0 || Add(Material) < 0)
		{
			OutError = FString::Printf(TEXT("materials: '%s' is a duplicate, has unusable values, or the table is full"), *Material.Name);
			Materials.Reset();
			return false;
		}
	}
	return true;
}

bool FAAMaterialTable::LoadFromFile(const FString& Path, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	if (!LoadFromJsonString(Text, OutError))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}

bool FAAMaterialTable::LoadDefault(FString& OutError)
{
	return LoadFromFile(FPaths::Combine(AASim::GetDataDir(), TEXT("materials.json")), OutError);
}

int32 FAAMaterialTable::Add(const FAAMaterial& Material)
{
	const bool bUsable = AALimits::InRange(Material.Density, AALimits::MinDensity, AALimits::MaxDensity) &&
		AALimits::InRange(Material.SpecificHeat, AALimits::MinSpecificHeat, AALimits::MaxSpecificHeat) &&
		AALimits::InRange(Material.Conductivity, 0.0, AALimits::MaxConductivity);
	if (!bUsable || Materials.Num() >= MaxMaterials)
	{
		return -1;
	}
	return Materials.Add(Material);
}

int32 FAAMaterialTable::Find(const TCHAR* Name) const
{
	for (int32 Index = 0; Index < Materials.Num(); ++Index)
	{
		if (Materials[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Index;
		}
	}
	return -1;
}

// ---------------------------------------------------------------------------------------------
// Chunk
// ---------------------------------------------------------------------------------------------

namespace
{
	constexpr int32 CS = FAAHeatWorld::ChunkSize;          // 16
	constexpr int32 CS2 = CS * CS;                         // 256
	constexpr int32 CS3 = FAAHeatWorld::CellsPerChunk;     // 4096
	constexpr int32 PS = CS + 2;                           // padded edge, 18
	constexpr int32 PS2 = PS * PS;                         // 324
	constexpr int32 PS3 = PS * PS * PS;                    // 5832
	constexpr int32 MM = FAAMaterialTable::MaxMaterials;   // row stride of the per-pair tables
	constexpr int32 MaxSubsteps = 4096;
	constexpr int32 MaxChunksOnLoad = 1 << 20;
	/** A single box may make at most this many chunks (the `large` benchmark has 512 at 1 m cells). */
	constexpr int64 MaxChunksPerBox = 1 << 20;
	/** Chunk coordinates whose cells still fit in an int32. */
	constexpr int32 MinChunkCoord = -(1 << 27);
	constexpr int32 MaxChunkCoord = (1 << 27) - 1;

	FORCEINLINE int32 ChunkOf(int32 Cell) { return Cell >> 4; }
	FORCEINLINE int32 LocalOf(int32 Cell) { return Cell & (CS - 1); }

	const FIntVector NeighbourOffsets[6] = {
		FIntVector(-1, 0, 0), FIntVector(1, 0, 0),
		FIntVector(0, -1, 0), FIntVector(0, 1, 0),
		FIntVector(0, 0, -1), FIntVector(0, 0, 1) };

	/** Sum = A + B rounded to float, Error = what the rounding dropped, exactly (Knuth's two-sum). Needs precise float semantics. */
	FORCEINLINE void AddCompensated(float A, float B, float& Sum, float& Error)
	{
		const float S = A + B;
		const float Bv = S - A;
		Error = (A - (S - Bv)) + (B - Bv);
		Sum = S;
	}

	/** V if it is above zero, else zero. Written out so the scalar and the 4-wide code agree in every case. */
	FORCEINLINE float PositivePart(float V)
	{
		return V > 0.0f ? V : 0.0f;
	}

	/**
	 * Conduction for one row of 16 cells in which every cell and every neighbour is the same
	 * material, four cells at a time. T points into the padded temperatures. The sums are the same
	 * and in the same order as in the one-cell-at-a-time code, and multiply and add stay separate
	 * (no fused multiply-add), so the result is the same bit for bit.
	 */
	FORCEINLINE void ConductRowUniform(const float* T, float Kx, float KyMinus, float KyPlus, float KzMinus, float KzPlus, float* O, float* R)
	{
		const VectorRegister4Float Kxv = VectorSetFloat1(Kx);
		const VectorRegister4Float Kym = VectorSetFloat1(KyMinus);
		const VectorRegister4Float Kyp = VectorSetFloat1(KyPlus);
		const VectorRegister4Float Kzm = VectorSetFloat1(KzMinus);
		const VectorRegister4Float Kzp = VectorSetFloat1(KzPlus);
		for (int32 X = 0; X < CS; X += 4)
		{
			const VectorRegister4Float C = VectorLoad(T + X);
			const VectorRegister4Float Fx = VectorAdd(
				VectorMultiply(Kxv, VectorSubtract(VectorLoad(T + X - 1), C)),
				VectorMultiply(Kxv, VectorSubtract(VectorLoad(T + X + 1), C)));
			const VectorRegister4Float Fy = VectorAdd(
				VectorMultiply(Kym, VectorSubtract(VectorLoad(T + X - PS), C)),
				VectorMultiply(Kyp, VectorSubtract(VectorLoad(T + X + PS), C)));
			const VectorRegister4Float Fz = VectorAdd(
				VectorMultiply(Kzm, VectorSubtract(VectorLoad(T + X - PS2), C)),
				VectorMultiply(Kzp, VectorSubtract(VectorLoad(T + X + PS2), C)));
			const VectorRegister4Float Change = VectorAdd(VectorAdd(VectorAdd(Fx, Fy), Fz), VectorLoad(R + X));
			// The two-sum of AddCompensated.
			const VectorRegister4Float S = VectorAdd(C, Change);
			const VectorRegister4Float Bv = VectorSubtract(S, C);
			const VectorRegister4Float Error = VectorAdd(VectorSubtract(C, VectorSubtract(S, Bv)), VectorSubtract(Change, Bv));
			VectorStore(S, O + X);
			VectorStore(Error, R + X);
		}
	}

	/** Buoyancy for one row of 16 cells where the row and the rows below and above are one fluid. */
	FORCEINLINE void BuoyancyRowUniform(const float* T, const float* Tb, const float* Ta, float FractionIn, float FractionOut, float* O, float* R)
	{
		const VectorRegister4Float Fin = VectorSetFloat1(FractionIn);
		const VectorRegister4Float Fout = VectorSetFloat1(FractionOut);
		const VectorRegister4Float Zero = VectorZeroFloat();
		for (int32 X = 0; X < CS; X += 4)
		{
			const VectorRegister4Float C = VectorLoad(T + X);
			const VectorRegister4Float In = VectorMultiply(Fin, VectorMax(VectorSubtract(VectorLoad(Tb + X), C), Zero));
			const VectorRegister4Float OutFlow = VectorMultiply(Fout, VectorMax(VectorSubtract(C, VectorLoad(Ta + X)), Zero));
			const VectorRegister4Float Change = VectorAdd(VectorSubtract(In, OutFlow), VectorLoad(R + X));
			const VectorRegister4Float S = VectorAdd(C, Change);
			const VectorRegister4Float Bv = VectorSubtract(S, C);
			const VectorRegister4Float Error = VectorAdd(VectorSubtract(C, VectorSubtract(S, Bv)), VectorSubtract(Change, Bv));
			VectorStore(S, O + X);
			VectorStore(Error, R + X);
		}
	}

	/** Largest |A - B| over one chunk. bOutFinite is cleared if any difference is NaN. */
	float MaxAbsDifference(const float* A, const float* B, bool& bOutFinite)
	{
		VectorRegister4Float Largest = VectorZeroFloat();
		VectorRegister4Float Bad = VectorZeroFloat();
		for (int32 Cell = 0; Cell < CS3; Cell += 4)
		{
			const VectorRegister4Float Delta = VectorAbs(VectorSubtract(VectorLoad(A + Cell), VectorLoad(B + Cell)));
			Bad = VectorBitwiseOr(Bad, VectorCompareNE(Delta, Delta));
			Largest = VectorMax(Largest, Delta);
		}
		float Parts[4];
		VectorStore(Largest, Parts);
		bOutFinite = VectorMaskBits(Bad) == 0;
		return FMath::Max(FMath::Max(Parts[0], Parts[1]), FMath::Max(Parts[2], Parts[3]));
	}

	/**
	 * Adds Change (kelvin) to one cell and keeps the rounding remainder, as AddCompensated does, but
	 * never takes the cell below 0 K or above AALimits::MaxTemperature: it stops there and sets
	 * bLimited. Returns the kelvin the cell really changed by (exact, in double).
	 */
	FORCEINLINE double AddKelvinWithinLimits(float& Cur, float& Res, double Change, bool& bLimited)
	{
		const float Before = Cur;
		const float OldRes = Res;
		// A change of more than the whole range ends at a limit anyway; cut here, it also fits a float.
		const double Range = 2.0 * static_cast<double>(AALimits::MaxTemperature);
		const float ChangeF = static_cast<float>(Change > Range ? Range : (Change < -Range ? -Range : Change));
		float After;
		float NewRes;
		AddCompensated(Before, ChangeF + OldRes, After, NewRes);
		if (!(After > 0.0f) && !(After == 0.0f && NewRes >= 0.0f))
		{
			After = 0.0f;  // a cell holds no less than nothing
			NewRes = 0.0f;
			bLimited = true;
		}
		else if (After > AALimits::MaxTemperature)
		{
			After = AALimits::MaxTemperature;
			NewRes = 0.0f;
			bLimited = true;
		}
		Cur = After;
		Res = NewRes;
		return (static_cast<double>(After) + NewRes) - (static_cast<double>(Before) + OldRes);
	}

	/** The settings a heat world accepts: used by Init and when loading a save. */
	bool HeatParamsAreUsable(const FAAHeatParams& P)
	{
		return AALimits::InRange(P.CellSize, AALimits::MinCellSize, AALimits::MaxCellSize) &&
			P.AmbientTemperature > 0.0f && P.AmbientTemperature <= AALimits::MaxTemperature &&
			AALimits::InRange(P.AmbientLossCoefficient, 0.0, AALimits::MaxHeatTransferCoefficient) &&
			AALimits::InRange(P.BuoyancyDiffusivity, 0.0, AALimits::MaxBuoyancyDiffusivity) &&
			AALimits::InRange(P.SleepThreshold, 0.0, AALimits::MaxTemperature);
	}

	/** What a machine may be given: used by AddMachine, SetMachineWatts and when loading a save. */
	bool MachineWattsAreUsable(float Watts)
	{
		return AALimits::InRange(Watts, -AALimits::MaxMachineWatts, AALimits::MaxMachineWatts);
	}
	bool MachineThresholdIsUsable(float Kelvin)
	{
		return AALimits::InRange(Kelvin, 0.0, AALimits::MaxTemperature);
	}

	FORCEINLINE void HashBytes(uint64& Hash, const void* Data, int64 NumBytes)
	{
		const uint8* Bytes = static_cast<const uint8*>(Data);
		for (int64 Index = 0; Index < NumBytes; ++Index)
		{
			Hash ^= Bytes[Index];
			Hash *= 1099511628211ull;
		}
	}
}

struct FAAHeatWorld::FChunk
{
	FIntVector Coord = FIntVector::ZeroValue;
	int32 Neighbor[6] = { -1, -1, -1, -1, -1, -1 };  // -X, +X, -Y, +Y, -Z, +Z

	float* Cur = BufA;    // temperatures now
	float* Next = BufB;   // written by the pass in progress
	float BufA[CS3];
	float BufB[CS3];
	float Start[CS3];     // reference temperatures for the sleep test: taken when the chunk last counted as changed
	// What float rounding left over, per cell, in kelvin: the cell's exact temperature is Cur + Res.
	// Every update adds its change to Cur and keeps the rounding error here (an error-free
	// "two-sum"), so heat too small to move a float temperature is not lost but saved up.
	float Res[CS3];
	uint8 Mat[CS3];

	// Materials of this chunk plus one layer of its neighbours, so the conduction loop has no
	// branches. Where there is no neighbour the layer repeats this chunk's own edge cells.
	uint8 PadMat[PS3];
	bool bPadDirty = true;
	uint16 RowUniform[CS] = {};  // per layer z, bit y: the row (y, z) and all its neighbours are one material
	bool bExposedDirty = true;

	// Cells with faces on the edge of the simulated region: cell index | (face count << 16).
	TArray<uint32> Exposed;

	bool bAsleep = false;
	bool bNeedSnapshot = true;  // take a new reference (Start) before the next step
	int32 QuietSteps = 0;
	float MaxDelta = 0.0f;  // largest distance of any cell from its reference temperature, after the last tick
	double TickLoss = 0.0;  // joules lost to ambient in the last tick
};

// ---------------------------------------------------------------------------------------------
// World: setup
// ---------------------------------------------------------------------------------------------

FAAHeatWorld::FAAHeatWorld() = default;
FAAHeatWorld::~FAAHeatWorld() = default;

bool FAAHeatWorld::Init(const FAAMaterialTable& InMaterials, const FAAHeatParams& InParams)
{
	Chunks.Reset();
	ChunkMap.Reset();
	Machines.Reset();
	ActiveChunks.Reset();
	StepCount = 0;
	EnergyFromMachines = 0.0;
	EnergyLostToAmbient = 0.0;
	CoefDt = -1.0f;
	Substeps = 1;
	NumMaterials = 0;

	if (!HeatParamsAreUsable(InParams) || InMaterials.Num() < 1 || InMaterials.Num() > FAAMaterialTable::MaxMaterials)
	{
		return false;
	}

	Materials = InMaterials;
	Params = InParams;
	NumMaterials = Materials.Num();
	RebuildDerived();
	return true;
}

void FAAHeatWorld::RebuildDerived()
{
	const double Dx = Params.CellSize;
	CellHeatCapacity.SetNumUninitialized(NumMaterials);
	SolidFlags.SetNumUninitialized(NumMaterials);
	MaxDiffusivity = 0.0;
	for (int32 I = 0; I < NumMaterials; ++I)
	{
		const FAAMaterial& A = Materials[I];
		const double RhoC = static_cast<double>(A.Density) * A.SpecificHeat;
		CellHeatCapacity[I] = RhoC * Dx * Dx * Dx;
		SolidFlags[I] = A.bIsSolid ? 1 : 0;
		for (int32 J = 0; J < NumMaterials; ++J)
		{
			const double Ki = A.Conductivity;
			const double Kj = Materials[J].Conductivity;
			const double Harmonic = (Ki + Kj) > 0.0 ? 2.0 * Ki * Kj / (Ki + Kj) : 0.0;
			MaxDiffusivity = FMath::Max(MaxDiffusivity, Harmonic / RhoC);
		}
	}
	MaxStableDt = MaxDiffusivity > 0.0 ? Dx * Dx / (6.0 * MaxDiffusivity) : TNumericLimits<double>::Max();
	CoefDt = -1.0f;
}

void FAAHeatWorld::UpdateCoefficients(float Dt)
{
	if (Dt == CoefDt)
	{
		return;
	}
	CoefDt = Dt;

	const double Dx = Params.CellSize;
	const double Ratio = static_cast<double>(Dt) / MaxStableDt;
	Substeps = Ratio > 1.0 ? static_cast<int32>(FMath::Min(FMath::CeilToDouble(Ratio), static_cast<double>(MaxSubsteps + 1))) : 1;
	const double DtSub = static_cast<double>(Dt) / Substeps;

	const double BuoyancyFraction = FMath::Min(0.5, static_cast<double>(Params.BuoyancyDiffusivity) * Dt / (Dx * Dx));

	ConductCoef.SetNumZeroed(MM * MM);
	BuoyancyCoef.SetNumZeroed(MM * MM);
	LossCoef.SetNumZeroed(MM);
	for (int32 I = 0; I < NumMaterials; ++I)
	{
		const FAAMaterial& A = Materials[I];
		const double RhoCi = static_cast<double>(A.Density) * A.SpecificHeat;
		LossCoef[I] = static_cast<float>(static_cast<double>(Params.AmbientLossCoefficient) * Dt / (RhoCi * Dx));
		for (int32 J = 0; J < NumMaterials; ++J)
		{
			const FAAMaterial& B = Materials[J];
			const double Ki = A.Conductivity;
			const double Kj = B.Conductivity;
			const double Harmonic = (Ki + Kj) > 0.0 ? 2.0 * Ki * Kj / (Ki + Kj) : 0.0;
			ConductCoef[I * MM + J] = static_cast<float>(DtSub * Harmonic / (RhoCi * Dx * Dx));

			float Buoyancy = 0.0f;
			if (!A.bIsSolid && !B.bIsSolid)
			{
				// The same energy leaves the lower cell as enters the upper one, whatever their
				// heat capacities: the smaller capacity sets how much can move.
				const double RhoCj = static_cast<double>(B.Density) * B.SpecificHeat;
				Buoyancy = static_cast<float>(BuoyancyFraction * FMath::Min(RhoCi, RhoCj) / RhoCi);
			}
			BuoyancyCoef[I * MM + J] = Buoyancy;
		}
	}
}

void FAAHeatWorld::SetSleepingEnabled(bool bEnabled)
{
	Params.bEnableSleeping = bEnabled;
	if (!bEnabled)
	{
		for (int32 Index = 0; Index < Chunks.Num(); ++Index)
		{
			WakeChunk(Index);
		}
	}
}

void FAAHeatWorld::SetAmbientTemperature(float Kelvin)
{
	if (Kelvin > 0.0f && Kelvin <= AALimits::MaxTemperature && Kelvin != Params.AmbientTemperature)
	{
		Params.AmbientTemperature = Kelvin;
		for (int32 Index = 0; Index < Chunks.Num(); ++Index)
		{
			WakeChunk(Index);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// World: chunks and cells
// ---------------------------------------------------------------------------------------------

int32 FAAHeatWorld::FindChunkIndex(const FIntVector& ChunkCoord) const
{
	const int32* Found = ChunkMap.Find(ChunkCoord);
	return Found ? *Found : -1;
}

FAAHeatWorld::FChunk* FAAHeatWorld::FindChunk(const FIntVector& ChunkCoord) const
{
	const int32 Index = FindChunkIndex(ChunkCoord);
	return Index >= 0 ? Chunks[Index].Get() : nullptr;
}

void FAAHeatWorld::LinkChunk(int32 Index)
{
	FChunk& Chunk = *Chunks[Index];
	for (int32 Dir = 0; Dir < 6; ++Dir)
	{
		const int32 Other = FindChunkIndex(Chunk.Coord + NeighbourOffsets[Dir]);
		Chunk.Neighbor[Dir] = Other;
		if (Other >= 0)
		{
			FChunk& OtherChunk = *Chunks[Other];
			OtherChunk.Neighbor[Dir ^ 1] = Index;
			OtherChunk.bPadDirty = true;
			OtherChunk.bExposedDirty = true;
		}
	}
	Chunk.bPadDirty = true;
	Chunk.bExposedDirty = true;
}

int32 FAAHeatWorld::GetOrCreateChunk(const FIntVector& ChunkCoord)
{
	const int32 Existing = FindChunkIndex(ChunkCoord);
	if (Existing >= 0)
	{
		return Existing;
	}
	TUniquePtr<FChunk> Chunk = MakeUnique<FChunk>();
	Chunk->Coord = ChunkCoord;
	for (int32 Cell = 0; Cell < CS3; ++Cell)
	{
		Chunk->BufA[Cell] = Params.AmbientTemperature;
	}
	FMemory::Memcpy(Chunk->BufB, Chunk->BufA, sizeof(Chunk->BufA));
	FMemory::Memcpy(Chunk->Start, Chunk->BufA, sizeof(Chunk->BufA));
	FMemory::Memzero(Chunk->Mat, sizeof(Chunk->Mat));
	FMemory::Memzero(Chunk->Res, sizeof(Chunk->Res));
	FMemory::Memzero(Chunk->PadMat, sizeof(Chunk->PadMat));

	const int32 Index = Chunks.Add(MoveTemp(Chunk));
	ChunkMap.Add(ChunkCoord, Index);
	LinkChunk(Index);
	WakeChunkAndNeighbours(Index);
	return Index;
}

void FAAHeatWorld::WakeChunk(int32 Index)
{
	FChunk& Chunk = *Chunks[Index];
	// A chunk that is already awake keeps its reference: a new one would hide slow changes that
	// only show against an old one. It just has to stay awake for a full quiet period again.
	if (Chunk.bAsleep)
	{
		Chunk.bAsleep = false;
		Chunk.bNeedSnapshot = true;
	}
	Chunk.QuietSteps = 0;
}

void FAAHeatWorld::WakeChunkAndNeighbours(int32 Index)
{
	WakeChunk(Index);
	for (const int32 Other : Chunks[Index]->Neighbor)
	{
		if (Other >= 0)
		{
			WakeChunk(Other);
		}
	}
}

template <typename FuncType>
void FAAHeatWorld::ForEachChunkSpan(const FAACellBox& Box, bool bCreate, FuncType&& Func)
{
	if (Box.IsEmpty() || !IsInitialized())
	{
		return;
	}
	const FIntVector Lo(ChunkOf(Box.Min.X), ChunkOf(Box.Min.Y), ChunkOf(Box.Min.Z));
	const FIntVector Hi(ChunkOf(Box.Max.X - 1), ChunkOf(Box.Max.Y - 1), ChunkOf(Box.Max.Z - 1));
	const auto Visit = [this, &Box, &Func](int32 Index, const FIntVector& Coord)
	{
		const FIntVector Base(Coord.X * CS, Coord.Y * CS, Coord.Z * CS);
		// In 64 bits: a box that reaches the ends of the int32 range would overflow these differences.
		const auto From = [](int32 BoxMin, int32 ChunkBase) { return static_cast<int32>(FMath::Max<int64>(static_cast<int64>(BoxMin) - ChunkBase, 0)); };
		const auto To = [](int32 BoxMax, int32 ChunkBase) { return static_cast<int32>(FMath::Min<int64>(static_cast<int64>(BoxMax) - ChunkBase, CS)); };
		const FIntVector LocalMin(From(Box.Min.X, Base.X), From(Box.Min.Y, Base.Y), From(Box.Min.Z, Base.Z));
		const FIntVector LocalMax(To(Box.Max.X, Base.X), To(Box.Max.Y, Base.Y), To(Box.Max.Z, Base.Z));
		Func(Index, *Chunks[Index], LocalMin, LocalMax);
	};

	// How many chunk positions the box covers, compared with a limit, without overflowing.
	const int64 SpanX = static_cast<int64>(Hi.X) - Lo.X + 1;
	const int64 SpanY = static_cast<int64>(Hi.Y) - Lo.Y + 1;
	const int64 SpanZ = static_cast<int64>(Hi.Z) - Lo.Z + 1;
	const auto CoversMoreThan = [SpanX, SpanY, SpanZ](int64 Limit)
	{
		return SpanX > Limit || SpanY > Limit || SpanZ > Limit || SpanX * SpanY > Limit || SpanX * SpanY * SpanZ > Limit;
	};
	if (bCreate)
	{
		if (CoversMoreThan(MaxChunksPerBox))
		{
			return;  // an absurd box: refused, so no call can try to create chunks without end
		}
	}
	else if (CoversMoreThan(Chunks.Num()))
	{
		// The box covers more positions than there are chunks: look through the chunks instead of
		// through the positions, in the same z, y, x order, so the work is bounded by the size of
		// the world and the result is the same either way.
		TArray<int32> Found;
		for (int32 Index = 0; Index < Chunks.Num(); ++Index)
		{
			const FIntVector& Coord = Chunks[Index]->Coord;
			if (Coord.X >= Lo.X && Coord.X <= Hi.X && Coord.Y >= Lo.Y && Coord.Y <= Hi.Y && Coord.Z >= Lo.Z && Coord.Z <= Hi.Z)
			{
				Found.Add(Index);
			}
		}
		Found.Sort([this](int32 A, int32 B)
		{
			const FIntVector& Ca = Chunks[A]->Coord;
			const FIntVector& Cb = Chunks[B]->Coord;
			if (Ca.Z != Cb.Z)
			{
				return Ca.Z < Cb.Z;
			}
			return Ca.Y != Cb.Y ? Ca.Y < Cb.Y : Ca.X < Cb.X;
		});
		for (const int32 Index : Found)
		{
			Visit(Index, FIntVector(Chunks[Index]->Coord));
		}
		return;
	}

	for (int32 Cz = Lo.Z; Cz <= Hi.Z; ++Cz)
	{
		for (int32 Cy = Lo.Y; Cy <= Hi.Y; ++Cy)
		{
			for (int32 Cx = Lo.X; Cx <= Hi.X; ++Cx)
			{
				const FIntVector Coord(Cx, Cy, Cz);
				const int32 Index = bCreate ? GetOrCreateChunk(Coord) : FindChunkIndex(Coord);
				if (Index < 0)
				{
					continue;
				}
				Visit(Index, Coord);
			}
		}
	}
}

template <typename FuncType>
void FAAHeatWorld::ForEachChunkSpanConst(const FAACellBox& Box, FuncType&& Func) const
{
	// Never creates chunks, so the world is not changed.
	const_cast<FAAHeatWorld*>(this)->ForEachChunkSpan(Box, false,
		[&Func](int32 Index, FChunk& Chunk, const FIntVector& LocalMin, const FIntVector& LocalMax)
		{
			Func(Index, static_cast<const FChunk&>(Chunk), LocalMin, LocalMax);
		});
}

void FAAHeatWorld::EnsureChunks(const FAACellBox& Box)
{
	ForEachChunkSpan(Box, true, [](int32, FChunk&, const FIntVector&, const FIntVector&) {});
}

void FAAHeatWorld::SetMaterial(const FAACellBox& Box, int32 MaterialIndex)
{
	if (MaterialIndex < 0 || MaterialIndex >= NumMaterials)
	{
		return;
	}
	const uint8 Material = static_cast<uint8>(MaterialIndex);
	ForEachChunkSpan(Box, true, [this, Material](int32 Index, FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				FMemory::Memset(Chunk.Mat + Lo.X + CS * Y + CS2 * Z, Material, Hi.X - Lo.X);
			}
		}
		Chunk.bPadDirty = true;
		for (const int32 Other : Chunk.Neighbor)
		{
			if (Other >= 0)
			{
				Chunks[Other]->bPadDirty = true;
			}
		}
		WakeChunkAndNeighbours(Index);
	});
}

void FAAHeatWorld::SetTemperature(const FAACellBox& Box, float Kelvin)
{
	if (!AALimits::InRange(Kelvin, 0.0, AALimits::MaxTemperature))
	{
		return;
	}
	ForEachChunkSpan(Box, true, [this, Kelvin](int32 Index, FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				float* Row = Chunk.Cur + CS * Y + CS2 * Z;
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					Row[X] = Kelvin;
					Chunk.Res[CS * Y + CS2 * Z + X] = 0.0f;
				}
			}
		}
		WakeChunkAndNeighbours(Index);
	});
}

double FAAHeatWorld::DepositHeat(const FAACellBox& Box, double Joules, bool bCreate, bool bWake, bool* bOutLimited)
{
	const int64 NumCells = Box.NumCells();
	if (NumCells <= 0 || !FMath::IsFinite(Joules) || Joules == 0.0)
	{
		return 0.0;
	}
	const double PerCell = Joules / static_cast<double>(NumCells);
	double Delivered = 0.0;
	bool bLimited = false;
	ForEachChunkSpan(Box, bCreate, [this, PerCell, bWake, &Delivered, &bLimited](int32 Index, FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				const int32 RowBase = CS * Y + CS2 * Z;
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					const int32 Cell = RowBase + X;
					const double Capacity = CellHeatCapacity[Chunk.Mat[Cell]];
					Delivered += Capacity * AddKelvinWithinLimits(Chunk.Cur[Cell], Chunk.Res[Cell], PerCell / Capacity, bLimited);
				}
			}
		}
		if (bWake)
		{
			WakeChunk(Index);
		}
	});
	if (bOutLimited != nullptr)
	{
		*bOutLimited = bLimited;
	}
	return Delivered;
}

double FAAHeatWorld::AddHeat(const FAACellBox& Box, double Joules)
{
	if (!AALimits::InRange(Joules, -AALimits::MaxHeatPerCall, AALimits::MaxHeatPerCall))
	{
		return 0.0;  // refused: nothing changes, no chunk is made
	}
	return DepositHeat(Box, Joules, true, true);
}

float FAAHeatWorld::GetTemperature(const FIntVector& Cell) const
{
	const FChunk* Chunk = FindChunk(FIntVector(ChunkOf(Cell.X), ChunkOf(Cell.Y), ChunkOf(Cell.Z)));
	if (Chunk == nullptr)
	{
		return Params.AmbientTemperature;
	}
	return Chunk->Cur[LocalOf(Cell.X) + CS * LocalOf(Cell.Y) + CS2 * LocalOf(Cell.Z)];
}

int32 FAAHeatWorld::GetMaterial(const FIntVector& Cell) const
{
	const FChunk* Chunk = FindChunk(FIntVector(ChunkOf(Cell.X), ChunkOf(Cell.Y), ChunkOf(Cell.Z)));
	if (Chunk == nullptr)
	{
		return 0;
	}
	return Chunk->Mat[LocalOf(Cell.X) + CS * LocalOf(Cell.Y) + CS2 * LocalOf(Cell.Z)];
}

bool FAAHeatWorld::HasChunkAt(const FIntVector& Cell) const
{
	return FindChunkIndex(FIntVector(ChunkOf(Cell.X), ChunkOf(Cell.Y), ChunkOf(Cell.Z))) >= 0;
}

double FAAHeatWorld::GetMeanTemperature(const FAACellBox& Box) const
{
	const int64 NumCells = Box.NumCells();
	if (NumCells <= 0)
	{
		return Params.AmbientTemperature;
	}
	double Sum = 0.0;
	int64 Counted = 0;
	ForEachChunkSpanConst(Box, [&Sum, &Counted](int32, const FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				const float* Row = Chunk.Cur + CS * Y + CS2 * Z;
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					Sum += Row[X];
				}
			}
		}
		Counted += static_cast<int64>(Hi.X - Lo.X) * (Hi.Y - Lo.Y) * (Hi.Z - Lo.Z);
	});
	Sum += static_cast<double>(NumCells - Counted) * Params.AmbientTemperature;
	return Sum / static_cast<double>(NumCells);
}

double FAAHeatWorld::GetHeatCapacity(const FAACellBox& Box) const
{
	double Sum = 0.0;
	ForEachChunkSpanConst(Box, [this, &Sum](int32, const FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				const uint8* Row = Chunk.Mat + CS * Y + CS2 * Z;
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					Sum += CellHeatCapacity[Row[X]];
				}
			}
		}
	});
	return Sum;
}

// ---------------------------------------------------------------------------------------------
// World: machines
// ---------------------------------------------------------------------------------------------

void FAAHeatWorld::CollectMachineChunks(FAAMachine& Machine) const
{
	Machine.Chunks.Reset();
	ForEachChunkSpanConst(Machine.Box, [&Machine](int32 Index, const FChunk&, const FIntVector&, const FIntVector&)
	{
		Machine.Chunks.Add(Index);
	});
}

int32 FAAHeatWorld::AddMachine(const FAACellBox& Box, float WasteHeatWatts, float TWarn, float TTrip, float TReset, int32 BodyMaterial)
{
	if (Box.IsEmpty() || !IsInitialized() || !BoxSpansAtMost(Box, MaxDeviceChunks) || !MachineWattsAreUsable(WasteHeatWatts) ||
		!MachineThresholdIsUsable(TWarn) || !MachineThresholdIsUsable(TTrip) || !MachineThresholdIsUsable(TReset) ||
		BodyMaterial >= NumMaterials)
	{
		return -1;
	}
	EnsureChunks(Box);
	if (BodyMaterial >= 0)
	{
		SetMaterial(Box, BodyMaterial);
	}

	FAAMachine Machine;
	Machine.Box = Box;
	Machine.WasteHeatWatts = WasteHeatWatts;
	// Keep the three thresholds in order, so the hysteresis band can never be empty or inverted.
	Machine.TTrip = TTrip;
	Machine.TWarn = FMath::Min(TWarn, TTrip);
	Machine.TReset = FMath::Min(TReset, TTrip);
	Machine.MeanTemperature = static_cast<float>(GetMeanTemperature(Box));
	CollectMachineChunks(Machine);
	for (const int32 Index : Machine.Chunks)
	{
		WakeChunk(Index);
	}
	return Machines.Add(MoveTemp(Machine));
}

void FAAHeatWorld::SetMachineEnabled(int32 Index, bool bEnabled)
{
	if (Machines.IsValidIndex(Index) && Machines[Index].bEnabled != bEnabled)
	{
		Machines[Index].bEnabled = bEnabled;
		for (const int32 ChunkIndex : Machines[Index].Chunks)
		{
			WakeChunk(ChunkIndex);
		}
	}
}

void FAAHeatWorld::SetMachineWatts(int32 Index, float WasteHeatWatts)
{
	if (Machines.IsValidIndex(Index) && MachineWattsAreUsable(WasteHeatWatts) && Machines[Index].WasteHeatWatts != WasteHeatWatts)
	{
		Machines[Index].WasteHeatWatts = WasteHeatWatts;
		for (const int32 ChunkIndex : Machines[Index].Chunks)
		{
			WakeChunk(ChunkIndex);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// World: derived per-chunk data
// ---------------------------------------------------------------------------------------------

void FAAHeatWorld::RebuildPadMat(FChunk& Chunk) const
{
	const uint8* Mat = Chunk.Mat;
	uint8* Pad = Chunk.PadMat;
	FMemory::Memset(Pad, Mat[0], PS3);  // edges and corners are never read; give them a defined value

	for (int32 Z = 0; Z < CS; ++Z)
	{
		for (int32 Y = 0; Y < CS; ++Y)
		{
			FMemory::Memcpy(Pad + 1 + PS * (Y + 1) + PS2 * (Z + 1), Mat + CS * Y + CS2 * Z, CS);
		}
	}

	const FChunk* N[6];
	for (int32 Dir = 0; Dir < 6; ++Dir)
	{
		N[Dir] = Chunk.Neighbor[Dir] >= 0 ? Chunks[Chunk.Neighbor[Dir]].Get() : nullptr;
	}
	for (int32 A = 0; A < CS; ++A)
	{
		for (int32 B = 0; B < CS; ++B)
		{
			// X faces: A = z, B = y
			Pad[0 + PS * (B + 1) + PS2 * (A + 1)] = N[0] ? N[0]->Mat[(CS - 1) + CS * B + CS2 * A] : Mat[CS * B + CS2 * A];
			Pad[(PS - 1) + PS * (B + 1) + PS2 * (A + 1)] = N[1] ? N[1]->Mat[CS * B + CS2 * A] : Mat[(CS - 1) + CS * B + CS2 * A];
			// Y faces: A = z, B = x
			Pad[(B + 1) + PS2 * (A + 1)] = N[2] ? N[2]->Mat[B + CS * (CS - 1) + CS2 * A] : Mat[B + CS2 * A];
			Pad[(B + 1) + PS * (PS - 1) + PS2 * (A + 1)] = N[3] ? N[3]->Mat[B + CS2 * A] : Mat[B + CS * (CS - 1) + CS2 * A];
			// Z faces: A = y, B = x
			Pad[(B + 1) + PS * (A + 1)] = N[4] ? N[4]->Mat[B + CS * A + CS2 * (CS - 1)] : Mat[B + CS * A];
			Pad[(B + 1) + PS * (A + 1) + PS2 * (PS - 1)] = N[5] ? N[5]->Mat[B + CS * A] : Mat[B + CS * A + CS2 * (CS - 1)];
		}
	}

	// For every row of 16 cells: is the row, with the cell before and after it, all one material,
	// and is each of the four rows beside, below and above it one material too (not necessarily
	// the same one)? Then every cell of the row has the same coefficient in each direction, and
	// the row can be stepped four cells at a time. A row of air lying on a concrete floor counts.
	for (int32 Z = 0; Z < CS; ++Z)
	{
		uint16 Mask = 0;
		for (int32 Y = 0; Y < CS; ++Y)
		{
			const uint8* Row = Pad + PS * (Y + 1) + PS2 * (Z + 1);  // Row[0] is the cell before the row
			const uint8 Material = Row[1];
			bool bSame = true;
			for (int32 X = 0; X < PS && bSame; ++X)
			{
				bSame = Row[X] == Material;
			}
			for (int32 X = 1; X <= CS && bSame; ++X)
			{
				bSame = Row[X - PS] == Row[1 - PS] && Row[X + PS] == Row[1 + PS] && Row[X - PS2] == Row[1 - PS2] && Row[X + PS2] == Row[1 + PS2];
			}
			Mask |= bSame ? static_cast<uint16>(1u << Y) : 0;
		}
		Chunk.RowUniform[Z] = Mask;
	}
	Chunk.bPadDirty = false;
}

void FAAHeatWorld::RebuildExposed(FChunk& Chunk) const
{
	uint8 Count[CS3];
	FMemory::Memzero(Count, sizeof(Count));
	bool bAny = false;
	for (int32 Dir = 0; Dir < 6; ++Dir)
	{
		if (Chunk.Neighbor[Dir] >= 0 || (Params.AmbientLossFaces & (1 << Dir)) == 0)
		{
			continue;
		}
		bAny = true;
		const int32 Axis = Dir >> 1;
		const int32 Layer = (Dir & 1) ? CS - 1 : 0;
		for (int32 A = 0; A < CS; ++A)
		{
			for (int32 B = 0; B < CS; ++B)
			{
				int32 Cell;
				if (Axis == 0)
				{
					Cell = Layer + CS * B + CS2 * A;
				}
				else if (Axis == 1)
				{
					Cell = B + CS * Layer + CS2 * A;
				}
				else
				{
					Cell = B + CS * A + CS2 * Layer;
				}
				++Count[Cell];
			}
		}
	}
	Chunk.Exposed.Reset();
	if (bAny)
	{
		for (int32 Cell = 0; Cell < CS3; ++Cell)
		{
			if (Count[Cell] != 0)
			{
				Chunk.Exposed.Add(static_cast<uint32>(Cell) | (static_cast<uint32>(Count[Cell]) << 16));
			}
		}
	}
	Chunk.bExposedDirty = false;
}

void FAAHeatWorld::RefreshDirtyChunks()
{
	for (const TUniquePtr<FChunk>& Chunk : Chunks)
	{
		if (Chunk->bPadDirty)
		{
			RebuildPadMat(*Chunk);
		}
		if (Chunk->bExposedDirty)
		{
			RebuildExposed(*Chunk);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// World: the step
// ---------------------------------------------------------------------------------------------

void FAAHeatWorld::ConductChunk(FChunk& Chunk) const
{
	// Temperatures of this chunk plus one layer of its neighbours. Where there is no neighbour
	// the layer repeats this chunk's own edge, which makes the flux through that face zero.
	float Pad[PS3];
	const float* Src = Chunk.Cur;

	const FChunk* N[6];
	for (int32 Dir = 0; Dir < 6; ++Dir)
	{
		N[Dir] = Chunk.Neighbor[Dir] >= 0 ? Chunks[Chunk.Neighbor[Dir]].Get() : nullptr;
	}

	for (int32 Z = 0; Z < CS; ++Z)
	{
		for (int32 Y = 0; Y < CS; ++Y)
		{
			float* Row = Pad + PS * (Y + 1) + PS2 * (Z + 1);
			const int32 Cell = CS * Y + CS2 * Z;
			FMemory::Memcpy(Row + 1, Src + Cell, CS * sizeof(float));
			Row[0] = N[0] ? N[0]->Cur[Cell + (CS - 1)] : Src[Cell];
			Row[PS - 1] = N[1] ? N[1]->Cur[Cell] : Src[Cell + (CS - 1)];
		}
		FMemory::Memcpy(Pad + 1 + PS2 * (Z + 1),
			N[2] ? N[2]->Cur + CS * (CS - 1) + CS2 * Z : Src + CS2 * Z, CS * sizeof(float));
		FMemory::Memcpy(Pad + 1 + PS * (PS - 1) + PS2 * (Z + 1),
			N[3] ? N[3]->Cur + CS2 * Z : Src + CS * (CS - 1) + CS2 * Z, CS * sizeof(float));
	}
	for (int32 Y = 0; Y < CS; ++Y)
	{
		FMemory::Memcpy(Pad + 1 + PS * (Y + 1),
			N[4] ? N[4]->Cur + CS * Y + CS2 * (CS - 1) : Src + CS * Y, CS * sizeof(float));
		FMemory::Memcpy(Pad + 1 + PS * (Y + 1) + PS2 * (PS - 1),
			N[5] ? N[5]->Cur + CS * Y : Src + CS * Y + CS2 * (CS - 1), CS * sizeof(float));
	}

	// The three axis pairs are summed pair by pair, so mirroring the scene along any axis, or
	// swapping x and y, gives exactly mirrored results.
	float* Out = Chunk.Next;
	const float* Coef = ConductCoef.GetData();
	const uint8* PadMat = Chunk.PadMat;
	const bool bFast = Params.bUseFastKernels;
	for (int32 Z = 0; Z < CS; ++Z)
	{
		const uint32 UniformRows = bFast ? Chunk.RowUniform[Z] : 0u;
		for (int32 Y = 0; Y < CS; ++Y)
		{
			const int32 Base = 1 + PS * (Y + 1) + PS2 * (Z + 1);
			const float* T = Pad + Base;
			const uint8* M = PadMat + Base;
			float* O = Out + CS * Y + CS2 * Z;
			float* R = Chunk.Res + CS * Y + CS2 * Z;
			if (UniformRows & (1u << Y))
			{
				// The row is one material and so is each row next to it:
				// one coefficient per direction, four cells at a time. Same sums in the same order as below.
				const float* Row = Coef + M[0] * MM;
				ConductRowUniform(T, Row[M[0]], Row[M[-PS]], Row[M[PS]], Row[M[-PS2]], Row[M[PS2]], O, R);
				continue;
			}
			for (int32 X = 0; X < CS; ++X)
			{
				const float C = T[X];
				const float* Row = Coef + M[X] * MM;
				const float Fx = Row[M[X - 1]] * (T[X - 1] - C) + Row[M[X + 1]] * (T[X + 1] - C);
				const float Fy = Row[M[X - PS]] * (T[X - PS] - C) + Row[M[X + PS]] * (T[X + PS] - C);
				const float Fz = Row[M[X - PS2]] * (T[X - PS2] - C) + Row[M[X + PS2]] * (T[X + PS2] - C);
				AddCompensated(C, ((Fx + Fy) + Fz) + R[X], O[X], R[X]);
			}
		}
	}
}

void FAAHeatWorld::BuoyancyAndLossChunk(FChunk& Chunk, bool bMeasureDelta) const
{
	const float* Src = Chunk.Cur;
	float* Out = Chunk.Next;
	const float* Coef = BuoyancyCoef.GetData();
	const uint8* PadMat = Chunk.PadMat;

	// Buoyancy: where a fluid cell is warmer than the fluid cell above it, part of the excess moves up.
	// Where there is no chunk below or above, the layer pointer is this chunk's own edge layer,
	// so the difference, and with it the flux, is zero.
	const FChunk* Below = Chunk.Neighbor[4] >= 0 ? Chunks[Chunk.Neighbor[4]].Get() : nullptr;
	const FChunk* Above = Chunk.Neighbor[5] >= 0 ? Chunks[Chunk.Neighbor[5]].Get() : nullptr;
	const bool bFast = Params.bUseFastKernels;
	for (int32 Z = 0; Z < CS; ++Z)
	{
		const float* Layer = Src + CS2 * Z;
		const float* LayerBelow = Z > 0 ? Layer - CS2 : (Below ? Below->Cur + CS2 * (CS - 1) : Layer);
		const float* LayerAbove = Z < CS - 1 ? Layer + CS2 : (Above ? Above->Cur : Layer);
		const uint32 UniformRows = bFast ? Chunk.RowUniform[Z] : 0u;
		for (int32 Y = 0; Y < CS; ++Y)
		{
			const uint8* M = PadMat + 1 + PS * (Y + 1) + PS2 * (Z + 1);
			const float* T = Layer + CS * Y;
			const float* Tb = LayerBelow + CS * Y;
			const float* Ta = LayerAbove + CS * Y;
			float* O = Out + CS * Y + CS2 * Z;
			float* R = Chunk.Res + CS * Y + CS2 * Z;
			if (UniformRows & (1u << Y))
			{
				const float FractionIn = Coef[M[0] * MM + M[-PS2]];
				const float FractionOut = Coef[M[0] * MM + M[PS2]];
				if (FractionIn == 0.0f && FractionOut == 0.0f)
				{
					// A row inside a solid: nothing moves. The general code below would add the
					// kept rounding remainder back and get the same temperature and the same
					// remainder again, so copying is the same thing.
					FMemory::Memcpy(O, T, CS * sizeof(float));
				}
				else
				{
					BuoyancyRowUniform(T, Tb, Ta, FractionIn, FractionOut, O, R);
				}
				continue;
			}
			for (int32 X = 0; X < CS; ++X)
			{
				const float C = T[X];
				const float* Row = Coef + M[X] * MM;
				const float In = Row[M[X - PS2]] * PositivePart(Tb[X] - C);
				const float OutFlow = Row[M[X + PS2]] * PositivePart(C - Ta[X]);
				AddCompensated(C, (In - OutFlow) + R[X], O[X], R[X]);
			}
		}
	}

	// Loss to ambient through faces on the edge of the simulated region.
	double Loss = 0.0;
	if (Chunk.Exposed.Num() > 0 && Params.AmbientLossCoefficient > 0.0f)
	{
		const float Ambient = Params.AmbientTemperature;
		for (const uint32 Packed : Chunk.Exposed)
		{
			const int32 Cell = static_cast<int32>(Packed & 0xFFFF);
			const float Faces = static_cast<float>(Packed >> 16);
			const uint8 Material = Chunk.Mat[Cell];
			const float Factor = FMath::Min(Faces * LossCoef[Material], 1.0f);
			const float Before = Out[Cell];
			const float OldRes = Chunk.Res[Cell];
			float After;
			float NewRes;
			AddCompensated(Before, OldRes - Factor * (Before - Ambient), After, NewRes);
			Chunk.Res[Cell] = NewRes;
			Out[Cell] = After;
			Loss += CellHeatCapacity[Material] * ((static_cast<double>(Before) + OldRes) - (static_cast<double>(After) + NewRes));
		}
	}
	Chunk.TickLoss = Loss;

	if (bMeasureDelta)
	{
		// How far the chunk has moved from its reference. A NaN must never look like "nothing changed".
		bool bFinite = true;
		const float MaxDelta = MaxAbsDifference(Out, Chunk.Start, bFinite);
		Chunk.MaxDelta = bFinite ? MaxDelta : TNumericLimits<float>::Max();
	}
}

void FAAHeatWorld::ApplySources(float Dt)
{
	for (FAAMachine& Machine : Machines)
	{
		if (!Machine.bEnabled || Machine.State != EAAMachineState::Running || Machine.Speed <= 0.0f || Machine.WasteHeatWatts == 0.0f)
		{
			continue;
		}
		bool bAnyAwake = false;
		for (const int32 Index : Machine.Chunks)
		{
			bAnyAwake |= !Chunks[Index]->bAsleep;
		}
		if (!bAnyAwake)
		{
			continue;  // frozen in a steady state: its heat is exactly what the frozen cells pass on
		}
		const double Joules = static_cast<double>(Machine.WasteHeatWatts) * Machine.Speed * Dt;
		// What rounding kept back last tick is owed now, so the heat delivered over time is exact.
		const double Owed = Joules + Machine.CarryJoules;
		bool bLimited = false;
		const double Delivered = DepositHeat(Machine.Box, Owed, false, false, &bLimited);
		if (bLimited)
		{
			// A cell stopped at 0 K or at the highest temperature there is. What it could not take is
			// not owed for later: the machine made (or removed) only what was delivered.
			EnergyFromMachines += Delivered - Machine.CarryJoules;
			Machine.CarryJoules = 0.0;
			continue;
		}
		Machine.CarryJoules = Owed - Delivered;
		EnergyFromMachines += Joules;
	}
}

void FAAHeatWorld::UpdateMachines()
{
	for (FAAMachine& Machine : Machines)
	{
		bool bAnyAwake = false;
		for (const int32 Index : Machine.Chunks)
		{
			bAnyAwake |= !Chunks[Index]->bAsleep;
		}
		if (!bAnyAwake)
		{
			continue;  // its cells did not change, so neither can its state
		}

		const float Mean = static_cast<float>(GetMeanTemperature(Machine.Box));
		Machine.MeanTemperature = Mean;

		const EAAMachineState OldState = Machine.State;
		if (Machine.State == EAAMachineState::Tripped && Mean < Machine.TReset)
		{
			Machine.State = EAAMachineState::Running;
		}
		if (Machine.State == EAAMachineState::Running)
		{
			// !(Mean < TTrip) also trips on NaN, which is the safe side.
			if (!(Mean < Machine.TTrip))
			{
				Machine.State = EAAMachineState::Tripped;
				Machine.Speed = 0.0f;
				++Machine.TripCount;
			}
			else if (Machine.TWarn < Machine.TTrip)
			{
				Machine.Speed = FMath::Clamp((Machine.TTrip - Mean) / (Machine.TTrip - Machine.TWarn), 0.0f, 1.0f);
			}
			else
			{
				Machine.Speed = 1.0f;
			}
		}
		else
		{
			Machine.Speed = 0.0f;
		}

		// "Wakes when a machine in it changes."
		if (Machine.State != OldState || FMath::Abs(Machine.Speed - Machine.WakeSpeed) > 1.0e-4f)
		{
			Machine.WakeSpeed = Machine.Speed;
			for (const int32 Index : Machine.Chunks)
			{
				WakeChunk(Index);
			}
		}
	}
}

void FAAHeatWorld::UpdateSleeping()
{
	const float Threshold = Params.SleepThreshold;
	const int32 QuietNeeded = FMath::Max(Params.SleepAfterSteps, 1);

	// MaxDelta is how far the chunk has moved from its reference, which is renewed only when the
	// chunk counts as changed. So a slow drift adds up against an old reference and is noticed,
	// while a chunk that only flickers by a float step or two around a steady value stays quiet.
	// First every stepped chunk judges its own change, then the changed ones wake their
	// neighbours. Two passes, so the outcome does not depend on the order of the chunks.
	for (const int32 Index : ActiveChunks)
	{
		FChunk& Chunk = *Chunks[Index];
		if (Chunk.MaxDelta < Threshold)
		{
			Chunk.QuietSteps = FMath::Min(Chunk.QuietSteps + 1, MAX_int32 - 1);
		}
		else
		{
			Chunk.QuietSteps = 0;
			Chunk.bNeedSnapshot = true;
		}
	}
	for (const int32 Index : ActiveChunks)
	{
		const FChunk& Chunk = *Chunks[Index];
		if (!(Chunk.MaxDelta < Threshold))
		{
			for (const int32 Other : Chunk.Neighbor)
			{
				if (Other >= 0)
				{
					WakeChunk(Other);
				}
			}
		}
	}

	SleepCandidate.SetNumUninitialized(Chunks.Num());
	bool bAnyCandidate = false;
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		const FChunk& Chunk = *Chunks[Index];
		SleepCandidate[Index] = (Chunk.bAsleep || Chunk.QuietSteps >= QuietNeeded) ? 1 : 0;
		bAnyCandidate |= (!Chunk.bAsleep && SleepCandidate[Index] != 0);
	}
	if (!bAnyCandidate)
	{
		return;
	}

	// The chunks of one machine sleep together or not at all, or the machine would heat only part
	// of itself. Repeated until nothing changes, because machines can share chunks.
	bool bChanged = true;
	while (bChanged)
	{
		bChanged = false;
		for (const FAAMachine& Machine : Machines)
		{
			if (Machine.Chunks.Num() < 2)
			{
				continue;
			}
			bool bAll = true;
			bool bSome = false;
			for (const int32 Index : Machine.Chunks)
			{
				bAll &= (SleepCandidate[Index] != 0);
				bSome |= (SleepCandidate[Index] != 0 && !Chunks[Index]->bAsleep);
			}
			if (!bAll && bSome)
			{
				for (const int32 Index : Machine.Chunks)
				{
					if (!Chunks[Index]->bAsleep)
					{
						SleepCandidate[Index] = 0;
					}
				}
				bChanged = true;
			}
		}
	}
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		if (SleepCandidate[Index] != 0)
		{
			Chunks[Index]->bAsleep = true;
		}
	}
}

void FAAHeatWorld::Step(float Dt)
{
	if (!IsInitialized() || !(Dt > 0.0f) || Dt > AALimits::MaxStepSeconds)  // also refuses NaN
	{
		return;
	}
	UpdateCoefficients(Dt);
	if (Substeps > MaxSubsteps)
	{
		return;  // a step this large is refused instead of being run unstably
	}
	const uint64 T0 = FPlatformTime::Cycles64();
	RefreshDirtyChunks();

	const bool bSleep = Params.bEnableSleeping;
	const EParallelForFlags Flags = Params.bParallel ? EParallelForFlags::None : EParallelForFlags::ForceSingleThread;

	// A running machine that spans chunks keeps them awake together.
	if (bSleep)
	{
		for (const FAAMachine& Machine : Machines)
		{
			if (Machine.Chunks.Num() < 2 || !Machine.bEnabled || Machine.State != EAAMachineState::Running)
			{
				continue;
			}
			bool bAnyAwake = false;
			bool bAnyAsleep = false;
			for (const int32 Index : Machine.Chunks)
			{
				bAnyAwake |= !Chunks[Index]->bAsleep;
				bAnyAsleep |= Chunks[Index]->bAsleep;
			}
			if (bAnyAwake && bAnyAsleep)
			{
				for (const int32 Index : Machine.Chunks)
				{
					if (Chunks[Index]->bAsleep)
					{
						WakeChunk(Index);
					}
				}
			}
		}
	}

	ActiveChunks.Reset();
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		if (!bSleep)
		{
			Chunks[Index]->bAsleep = false;
		}
		if (!Chunks[Index]->bAsleep)
		{
			ActiveChunks.Add(Index);
		}
	}
	const int32 NumActive = ActiveChunks.Num();

	if (bSleep)
	{
		ParallelFor(NumActive, [this](int32 Slot)
		{
			FChunk& Chunk = *Chunks[ActiveChunks[Slot]];
			if (Chunk.bNeedSnapshot)
			{
				FMemory::Memcpy(Chunk.Start, Chunk.Cur, sizeof(Chunk.Start));
				Chunk.bNeedSnapshot = false;
			}
		}, Flags);
	}

	const uint64 T1 = FPlatformTime::Cycles64();
	// 1. Sources
	ApplySources(Dt);

	const uint64 T2 = FPlatformTime::Cycles64();
	// 2. Conduction, in as many substeps as stability needs
	for (int32 Sub = 0; Sub < Substeps; ++Sub)
	{
		ParallelFor(NumActive, [this](int32 Slot)
		{
			ConductChunk(*Chunks[ActiveChunks[Slot]]);
		}, Flags);
		for (const int32 Index : ActiveChunks)
		{
			Swap(Chunks[Index]->Cur, Chunks[Index]->Next);
		}
	}

	const uint64 T3 = FPlatformTime::Cycles64();
	// 3. Buoyancy and 4. loss to ambient
	ParallelFor(NumActive, [this, bSleep](int32 Slot)
	{
		BuoyancyAndLossChunk(*Chunks[ActiveChunks[Slot]], bSleep);
	}, Flags);
	for (const int32 Index : ActiveChunks)
	{
		FChunk& Chunk = *Chunks[Index];
		Swap(Chunk.Cur, Chunk.Next);
		EnergyLostToAmbient += Chunk.TickLoss;  // summed in chunk order, so the total is deterministic
	}

	const uint64 T4 = FPlatformTime::Cycles64();
	// 5. Machine response
	UpdateMachines();

	if (bSleep)
	{
		UpdateSleeping();
	}
	const uint64 T5 = FPlatformTime::Cycles64();
	Profile.PrepareSeconds += static_cast<double>(T1 - T0) * FPlatformTime::GetSecondsPerCycle64();
	Profile.SourcesSeconds += static_cast<double>(T2 - T1) * FPlatformTime::GetSecondsPerCycle64();
	Profile.ConductionSeconds += static_cast<double>(T3 - T2) * FPlatformTime::GetSecondsPerCycle64();
	Profile.BuoyancySeconds += static_cast<double>(T4 - T3) * FPlatformTime::GetSecondsPerCycle64();
	Profile.MachinesSeconds += static_cast<double>(T5 - T4) * FPlatformTime::GetSecondsPerCycle64();
	++Profile.Steps;
	++StepCount;
}

// ---------------------------------------------------------------------------------------------
// World: queries
// ---------------------------------------------------------------------------------------------

double FAAHeatWorld::GetTotalEnergy() const
{
	double Total = 0.0;
	for (const TUniquePtr<FChunk>& Chunk : Chunks)
	{
		double Sum = 0.0;
		for (int32 Cell = 0; Cell < CS3; ++Cell)
		{
			Sum += CellHeatCapacity[Chunk->Mat[Cell]] * (static_cast<double>(Chunk->Cur[Cell]) + Chunk->Res[Cell]);
		}
		Total += Sum;
	}
	return Total;
}

FAAHeatStats FAAHeatWorld::GetStats() const
{
	FAAHeatStats Stats;
	Stats.NumChunks = Chunks.Num();
	for (const TUniquePtr<FChunk>& Chunk : Chunks)
	{
		Stats.NumAsleep += Chunk->bAsleep ? 1 : 0;
		Stats.AllocatedBytes += Chunk->Exposed.GetAllocatedSize();
	}
	Stats.NumAwake = Stats.NumChunks - Stats.NumAsleep;
	Stats.NumMachines = Machines.Num();
	for (const FAAMachine& Machine : Machines)
	{
		Stats.NumTripped += Machine.State == EAAMachineState::Tripped ? 1 : 0;
		Stats.AllocatedBytes += Machine.Chunks.GetAllocatedSize();
	}
	Stats.Substeps = Substeps;
	Stats.NumCells = static_cast<int64>(Chunks.Num()) * CS3;
	Stats.AllocatedBytes += static_cast<int64>(Chunks.Num()) * sizeof(FChunk) + Chunks.GetAllocatedSize() +
		ChunkMap.GetAllocatedSize() + Machines.GetAllocatedSize() + ConductCoef.GetAllocatedSize() +
		BuoyancyCoef.GetAllocatedSize() + LossCoef.GetAllocatedSize() + ActiveChunks.GetAllocatedSize();
	return Stats;
}

uint64 FAAHeatWorld::ComputeStateHash() const
{
	uint64 Hash = 14695981039346656037ull;
	for (const TUniquePtr<FChunk>& Chunk : Chunks)
	{
		HashBytes(Hash, &Chunk->Coord, sizeof(FIntVector));
		HashBytes(Hash, Chunk->Cur, sizeof(float) * CS3);
		HashBytes(Hash, Chunk->Res, sizeof(float) * CS3);
		HashBytes(Hash, Chunk->Mat, CS3);
		const uint8 Asleep = Chunk->bAsleep ? 1 : 0;
		HashBytes(Hash, &Asleep, 1);
		HashBytes(Hash, &Chunk->QuietSteps, sizeof(int32));
	}
	for (const FAAMachine& Machine : Machines)
	{
		const uint8 State = static_cast<uint8>(Machine.State);
		HashBytes(Hash, &State, 1);
		HashBytes(Hash, &Machine.Speed, sizeof(float));
		HashBytes(Hash, &Machine.MeanTemperature, sizeof(float));
		HashBytes(Hash, &Machine.TripCount, sizeof(int32));
	}
	HashBytes(Hash, &StepCount, sizeof(uint64));
	HashBytes(Hash, &EnergyFromMachines, sizeof(double));
	HashBytes(Hash, &EnergyLostToAmbient, sizeof(double));
	return Hash;
}

void FAAHeatWorld::CopySlice(int32 CellZ, int32 MinX, int32 MinY, int32 MaxX, int32 MaxY, TArray<float>& Out) const
{
	Out.Reset();
	const int64 Width = static_cast<int64>(MaxX) - MinX;
	const int64 Height = static_cast<int64>(MaxY) - MinY;
	if (Width <= 0 || Height <= 0 || Width > AALimits::MaxSliceCells || Height > AALimits::MaxSliceCells || Width * Height > AALimits::MaxSliceCells)
	{
		return;
	}
	Out.Reserve(static_cast<int32>(Width * Height));
	for (int32 Y = MinY; Y < MaxY; ++Y)
	{
		for (int32 X = MinX; X < MaxX; ++X)
		{
			Out.Add(GetTemperature(FIntVector(X, Y, CellZ)));
		}
	}
}

// ---------------------------------------------------------------------------------------------
// World: save and load
// ---------------------------------------------------------------------------------------------

bool FAAHeatWorld::Serialize(FArchive& Ar)
{
	const bool bLoading = Ar.IsLoading();

	// Settings and materials
	FAAHeatParams P = Params;
	Ar << P.CellSize << P.AmbientTemperature << P.AmbientLossCoefficient << P.AmbientLossFaces << P.BuoyancyDiffusivity;
	Ar << P.bEnableSleeping << P.SleepThreshold << P.SleepAfterSteps << P.bParallel << P.bUseFastKernels;

	FAAMaterialTable Table;
	int32 MaterialCount = NumMaterials;
	Ar << MaterialCount;
	if (bLoading && (Ar.IsError() || MaterialCount < 0 || MaterialCount > FAAMaterialTable::MaxMaterials))
	{
		Init(FAAMaterialTable(), FAAHeatParams());
		return false;
	}
	double ConductivityScale = Materials.ConductivityScale;
	double SpecificHeatScale = Materials.SpecificHeatScale;
	Ar << ConductivityScale << SpecificHeatScale;
	if (bLoading && (Ar.IsError() || !(ConductivityScale > 0.0) || !FMath::IsFinite(ConductivityScale) || !(SpecificHeatScale > 0.0) || !FMath::IsFinite(SpecificHeatScale)))
	{
		Init(FAAMaterialTable(), FAAHeatParams());
		return false;
	}
	for (int32 Index = 0; Index < MaterialCount; ++Index)
	{
		FAAMaterial Material = bLoading ? FAAMaterial() : Materials[Index];
		Ar << Material.Name << Material.Density << Material.SpecificHeat << Material.Conductivity << Material.bIsSolid;
		if (bLoading && (Ar.IsError() || Table.Add(Material) < 0))
		{
			Init(FAAMaterialTable(), FAAHeatParams());
			return false;
		}
	}

	if (bLoading)
	{
		Table.ConductivityScale = ConductivityScale;
		Table.SpecificHeatScale = SpecificHeatScale;
		if (MaterialCount == 0)
		{
			// An uninitialised world was saved. Its settings are held to the same rules as any.
			Init(FAAMaterialTable(), FAAHeatParams());
			if (!HeatParamsAreUsable(P))
			{
				return false;
			}
			Params = P;
		}
		else if (!Init(Table, P))
		{
			return false;
		}
	}

	Ar << StepCount << EnergyFromMachines << EnergyLostToAmbient;
	if (bLoading && (Ar.IsError() || !FMath::IsFinite(EnergyFromMachines) || !FMath::IsFinite(EnergyLostToAmbient)))
	{
		Init(FAAMaterialTable(), FAAHeatParams());
		return false;
	}

	// Chunks
	int32 ChunkCount = Chunks.Num();
	Ar << ChunkCount;
	if (bLoading)
	{
		if (Ar.IsError() || ChunkCount < 0 || ChunkCount > MaxChunksOnLoad || (ChunkCount > 0 && NumMaterials == 0))
		{
			Init(FAAMaterialTable(), FAAHeatParams());
			return false;
		}
		Chunks.Reserve(ChunkCount);
	}
	for (int32 Index = 0; Index < ChunkCount; ++Index)
	{
		if (bLoading)
		{
			Chunks.Add(MakeUnique<FChunk>());
		}
		FChunk& Chunk = *Chunks[Index];
		Ar << Chunk.Coord;
		Ar.Serialize(Chunk.Cur, sizeof(float) * CS3);
		Ar.Serialize(Chunk.Res, sizeof(float) * CS3);
		Ar.Serialize(Chunk.Mat, CS3);
		Ar << Chunk.bAsleep << Chunk.QuietSteps << Chunk.bNeedSnapshot;
		const bool bHasReference = !Chunk.bAsleep && !Chunk.bNeedSnapshot;
		if (bHasReference)
		{
			Ar.Serialize(Chunk.Start, sizeof(float) * CS3);  // the sleep test continues from the same reference
		}
		if (bLoading)
		{
			bool bOk = !Ar.IsError() && !ChunkMap.Contains(Chunk.Coord) && Chunk.QuietSteps >= 0 &&
				Chunk.Coord.X >= MinChunkCoord && Chunk.Coord.X <= MaxChunkCoord &&
				Chunk.Coord.Y >= MinChunkCoord && Chunk.Coord.Y <= MaxChunkCoord &&
				Chunk.Coord.Z >= MinChunkCoord && Chunk.Coord.Z <= MaxChunkCoord;
			for (int32 Cell = 0; bOk && Cell < CS3; ++Cell)
			{
				// NaN or infinity in one cell spreads to the whole world within a few steps, and no
				// cell is below 0 K or above the highest temperature. Written so that NaN fails.
				const float T = Chunk.Cur[Cell];
				const float R = Chunk.Res[Cell];
				bOk = Chunk.Mat[Cell] < NumMaterials && T >= 0.0f && T <= AALimits::MaxLoadedTemperature &&
					FMath::Abs(R) <= 1.0e-6f * T + 1.0e-30f && (T > 0.0f || R >= 0.0f) &&
					(!bHasReference || (Chunk.Start[Cell] >= 0.0f && Chunk.Start[Cell] <= AALimits::MaxLoadedTemperature));
			}
			if (!bOk)
			{
				Init(FAAMaterialTable(), FAAHeatParams());
				return false;
			}
			FMemory::Memcpy(Chunk.Next, Chunk.Cur, sizeof(float) * CS3);
			if (!bHasReference)
			{
				FMemory::Memcpy(Chunk.Start, Chunk.Cur, sizeof(float) * CS3);
			}
			ChunkMap.Add(Chunk.Coord, Index);
		}
	}
	if (bLoading)
	{
		for (int32 Index = 0; Index < ChunkCount; ++Index)
		{
			LinkChunk(Index);
		}
	}

	// Machines
	int32 MachineCount = Machines.Num();
	Ar << MachineCount;
	if (bLoading)
	{
		if (Ar.IsError() || MachineCount < 0 || MachineCount > (1 << 24) || !AASim::CountFitsInArchive(Ar, MachineCount, 64) ||
			(MachineCount > 0 && NumMaterials == 0))
		{
			Init(FAAMaterialTable(), FAAHeatParams());
			return false;
		}
		Machines.SetNum(MachineCount);
	}
	for (FAAMachine& Machine : Machines)
	{
		uint8 State = static_cast<uint8>(Machine.State);
		Ar << Machine.Box.Min << Machine.Box.Max << Machine.WasteHeatWatts << Machine.TWarn << Machine.TTrip << Machine.TReset;
		Ar << State << Machine.Speed << Machine.MeanTemperature << Machine.bEnabled << Machine.TripCount << Machine.WakeSpeed << Machine.CarryJoules;
		if (bLoading)
		{
			// The same rules as AddMachine and SetMachineWatts, and what the sim itself keeps true.
			const bool bNumbersOk = MachineWattsAreUsable(Machine.WasteHeatWatts) && MachineThresholdIsUsable(Machine.TWarn) &&
				MachineThresholdIsUsable(Machine.TTrip) && MachineThresholdIsUsable(Machine.TReset) &&
				Machine.TWarn <= Machine.TTrip && Machine.TReset <= Machine.TTrip &&
				AALimits::InRange(Machine.Speed, 0.0, 1.0) && AALimits::InRange(Machine.WakeSpeed, 0.0, 1.0) &&
				AALimits::InRange(Machine.MeanTemperature, 0.0, AALimits::MaxLoadedTemperature) &&
				AALimits::InRange(Machine.CarryJoules, -AALimits::MaxHeatPerCall, AALimits::MaxHeatPerCall) && Machine.TripCount >= 0;
			if (Ar.IsError() || State > static_cast<uint8>(EAAMachineState::Tripped) || Machine.Box.IsEmpty() || !bNumbersOk ||
				!BoxSpansAtMost(Machine.Box, MaxDeviceChunks))
			{
				Init(FAAMaterialTable(), FAAHeatParams());
				return false;
			}
			Machine.State = static_cast<EAAMachineState>(State);
			CollectMachineChunks(Machine);
		}
	}
	return !Ar.IsError();
}

bool FAAHeatWorld::BoxSpansAtMost(const FAACellBox& Box, int64 MaxChunks)
{
	if (Box.IsEmpty())
	{
		return true;
	}
	const int64 SpanX = static_cast<int64>(ChunkOf(Box.Max.X - 1)) - ChunkOf(Box.Min.X) + 1;
	const int64 SpanY = static_cast<int64>(ChunkOf(Box.Max.Y - 1)) - ChunkOf(Box.Min.Y) + 1;
	const int64 SpanZ = static_cast<int64>(ChunkOf(Box.Max.Z - 1)) - ChunkOf(Box.Min.Z) + 1;
	return !(SpanX > MaxChunks || SpanY > MaxChunks || SpanZ > MaxChunks || SpanX * SpanY > MaxChunks || SpanX * SpanY * SpanZ > MaxChunks);
}

double FAAHeatWorld::GetLumpTemperature(const FAACellBox& Box) const
{
	double Heat = 0.0;      // sum of capacity x temperature
	double Capacity = 0.0;
	ForEachChunkSpanConst(Box, [this, &Heat, &Capacity](int32, const FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				const int32 RowBase = CS * Y + CS2 * Z;
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					const double CellCapacity = CellHeatCapacity[Chunk.Mat[RowBase + X]];
					Heat += CellCapacity * (static_cast<double>(Chunk.Cur[RowBase + X]) + Chunk.Res[RowBase + X]);
					Capacity += CellCapacity;
				}
			}
		}
	});
	return Capacity > 0.0 ? Heat / Capacity : static_cast<double>(Params.AmbientTemperature);
}

double FAAHeatWorld::AddHeatAsLump(const FAACellBox& Box, double Joules)
{
	if (!AALimits::InRange(Joules, -AALimits::MaxHeatPerCall, AALimits::MaxHeatPerCall))
	{
		return 0.0;  // refused: nothing changes
	}
	return DepositLump(Box, Joules);
}

double FAAHeatWorld::DepositLump(const FAACellBox& Box, double Joules)
{
	const double Capacity = GetHeatCapacity(Box);
	if (!(Capacity > 0.0) || !FMath::IsFinite(Joules) || Joules == 0.0)
	{
		return 0.0;
	}
	const double Change = Joules / Capacity;  // the same for every cell, in kelvin
	bool bLimited = false;
	double Delivered = 0.0;
	ForEachChunkSpan(Box, false, [this, Change, &Delivered, &bLimited](int32 Index, FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				const int32 RowBase = CS * Y + CS2 * Z;
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					const int32 Cell = RowBase + X;
					Delivered += CellHeatCapacity[Chunk.Mat[Cell]] * AddKelvinWithinLimits(Chunk.Cur[Cell], Chunk.Res[Cell], Change, bLimited);
				}
			}
		}
		WakeChunk(Index);
	});
	return Delivered;
}

bool FAAHeatWorld::CanStep(float Dt) const
{
	if (!(Dt > 0.0f) || Dt > AALimits::MaxStepSeconds)  // also refuses NaN
	{
		return false;
	}
	return !IsInitialized() || FMath::CeilToDouble(static_cast<double>(Dt) / MaxStableDt) <= static_cast<double>(MaxSubsteps);
}
