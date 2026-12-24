#include "AASimHeat.h"

#include "AASimArchive.h"
#include "AASimJson.h"
#include "AASimRooms.h"
#include "Async/ParallelFor.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"

#include <cmath>

// ---------------------------------------------------------------------------------------------
// Materials
// ---------------------------------------------------------------------------------------------

bool FAAMaterialTable::LoadFromJsonString(const FString& Json, FString& OutError, double InTimeScale)
{
	Materials.Reset();
	TimeScale = 1.0;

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
	if (!AASim::CheckScale(Root, InTimeScale, TEXT("materials"), OutError))
	{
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
		Material.SpecificHeat = static_cast<float>(SpecificHeat / InTimeScale);
		Material.Conductivity = static_cast<float>(Conductivity);
		// Optional: a melting point, with the latent heat and the solid's specific heat (both scaled like specific heat).
		double MeltingPoint = 0.0;
		double LatentHeatFusion = 0.0;
		double SolidSpecificHeat = SpecificHeat;
		if (Entry.GetNumber(TEXT("meltingPoint"), MeltingPoint))
		{
			Entry.GetNumber(TEXT("latentHeatFusion"), LatentHeatFusion);
			Entry.GetNumber(TEXT("solidSpecificHeat"), SolidSpecificHeat);
			Material.MeltingPoint = static_cast<float>(MeltingPoint);
			Material.LatentHeatFusion = static_cast<float>(LatentHeatFusion / InTimeScale);
			Material.SolidSpecificHeat = static_cast<float>(SolidSpecificHeat / InTimeScale);
		}
		if (Find(*Material.Name) >= 0 || Add(Material) < 0)
		{
			OutError = FString::Printf(TEXT("materials: '%s' is a duplicate, has unusable values, or the table is full"), *Material.Name);
			Materials.Reset();
			return false;
		}
	}
	TimeScale = InTimeScale;
	return true;
}

bool FAAMaterialTable::LoadFromFile(const FString& Path, FString& OutError)
{
	FString Text;
	double Scale = 1.0;
	if (!AASim::LoadTimeScale(Scale, OutError))
	{
		return false;
	}
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	if (!LoadFromJsonString(Text, OutError, Scale))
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
		AALimits::InRange(Material.Conductivity, 0.0, AALimits::MaxConductivity) &&
		// No melting point and nothing else about melting, or a melting point with a latent heat (0 is allowed)
		// and a solid specific heat (0 = the same as the liquid's).
		(Material.MeltingPoint == 0.0f
			? (Material.LatentHeatFusion == 0.0f && Material.SolidSpecificHeat == 0.0f)
			: (AALimits::InRange(Material.MeltingPoint, AALimits::MinMeltingPoint, AALimits::MaxTemperature) &&
				AALimits::InRange(Material.LatentHeatFusion, 0.0, AALimits::MaxLatentHeat) &&
				(Material.SolidSpecificHeat == 0.0f || AALimits::InRange(Material.SolidSpecificHeat, AALimits::MinSpecificHeat, AALimits::MaxSpecificHeat))));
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
// Wall types
// ---------------------------------------------------------------------------------------------

bool FAAWallTable::LoadFromJsonString(const FString& Json, FString& OutError, double InTimeScale)
{
	Types.Reset();
	TimeScale = 1.0;

	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	if (!Root.IsObject())
	{
		OutError = TEXT("walls: the top level must be an object");
		return false;
	}
	if (!AASim::CheckScale(Root, InTimeScale, TEXT("walls"), OutError))
	{
		return false;
	}
	const FAAJsonValue* List = Root.Find(TEXT("walls"));
	if (List == nullptr || !List->IsArray() || List->Items.Num() == 0)
	{
		OutError = TEXT("walls: 'walls' must be a non-empty array");
		return false;
	}
	for (const FAAJsonValue& Entry : List->Items)
	{
		FAAWallType Type;
		double Store = 0.0;
		double Layers = 1.0;
		if (!Entry.GetString(TEXT("name"), Type.Name) || !Entry.GetNumber(TEXT("thickness"), Type.Thickness) ||
			!Entry.GetNumber(TEXT("conductivity"), Type.Conductivity))
		{
			OutError = FString::Printf(TEXT("walls: entry %d needs name, thickness and conductivity"), Types.Num());
			Types.Reset();
			return false;
		}
		// Optional: what the wall stores (0 without it) and in how many layers. Like all that stores heat it is
		// divided by the time scale.
		const bool bStore = !Entry.Find(TEXT("store")) || Entry.GetNumber(TEXT("store"), Store);
		const bool bLayers = !Entry.Find(TEXT("layers")) || Entry.GetNumber(TEXT("layers"), Layers);
		if (!bStore || !bLayers || !AALimits::InRange(Layers, 1.0, AALimits::MaxWallLayers) || Layers != FMath::FloorToDouble(Layers))
		{
			OutError = FString::Printf(TEXT("walls: '%s': 'store' must be a number and 'layers' a whole number from 1 to %d"), *Type.Name, AALimits::MaxWallLayers);
			Types.Reset();
			return false;
		}
		Type.HeatCapacity = Store / InTimeScale;
		Type.Layers = static_cast<int32>(Layers);
		if (Find(*Type.Name) >= 0 || Add(Type) < 0)
		{
			OutError = FString::Printf(TEXT("walls: '%s' is a duplicate, has unusable values, or the table is full"), *Type.Name);
			Types.Reset();
			return false;
		}
	}
	TimeScale = InTimeScale;
	return true;
}

bool FAAWallTable::LoadFromFile(const FString& Path, FString& OutError)
{
	FString Text;
	double Scale = 1.0;
	if (!AASim::LoadTimeScale(Scale, OutError))
	{
		return false;
	}
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	if (!LoadFromJsonString(Text, OutError, Scale))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	return true;
}

bool FAAWallTable::LoadDefault(FString& OutError)
{
	return LoadFromFile(FPaths::Combine(AASim::GetDataDir(), TEXT("walls.json")), OutError);
}

int32 FAAWallTable::Add(const FAAWallType& Type)
{
	const bool bUsable = AALimits::InRange(Type.Thickness, AALimits::MinWallThickness, AALimits::MaxWallThickness) &&
		AALimits::InRange(Type.Conductivity, 0.0, AALimits::MaxConductivity) &&
		(Type.HeatCapacity == 0.0 || AALimits::InRange(Type.HeatCapacity, AALimits::MinWallHeatCapacity, AALimits::MaxWallHeatCapacity)) &&
		Type.Layers >= 1 && Type.Layers <= AALimits::MaxWallLayers;
	if (!bUsable || Types.Num() >= AALimits::MaxWallTypes)
	{
		return -1;
	}
	return Types.Add(Type);
}

int32 FAAWallTable::Find(const TCHAR* Name) const
{
	for (int32 Index = 0; Index < Types.Num(); ++Index)
	{
		if (Types[Index].Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return Index;
		}
	}
	return -1;
}

// ---------------------------------------------------------------------------------------------
// Machine thresholds
// ---------------------------------------------------------------------------------------------

FAAMachineThresholds FAAMachineThresholds::NoLimits()
{
	// It would slow down only at the highest temperature the sim knows, and it has no cold band.
	FAAMachineThresholds T;
	T.TWarn = T.TTrip = T.TReset = AALimits::MaxTemperature;
	T.TCold = T.TFreeze = T.FreezeResetMargin = 0.0f;
	return T;
}

bool FAAMachineThresholds::IsUsable() const
{
	const auto Usable = [](float Kelvin) { return AALimits::InRange(Kelvin, 0.0, AALimits::MaxTemperature); };
	return Usable(TWarn) && Usable(TTrip) && Usable(TReset) && Usable(TCold) && Usable(TFreeze) && Usable(FreezeResetMargin) &&
		TWarn <= TTrip && TReset <= TTrip && TFreeze <= TCold &&
		(TCold > 0.0f ? TFreeze + FreezeResetMargin < TTrip : (TFreeze == 0.0f && FreezeResetMargin == 0.0f));
}

bool FAAMachineThresholds::LoadFromJsonString(const FString& Json, FString& OutError)
{
	FAAJsonValue Root;
	if (!FAAJsonValue::Parse(Json, Root, OutError))
	{
		return false;
	}
	const FAAJsonValue* Defaults = Root.IsObject() ? Root.Find(TEXT("defaults")) : nullptr;
	if (Defaults == nullptr || !Defaults->IsObject())
	{
		OutError = TEXT("machines: 'defaults' must be an object");
		return false;
	}
	FAAMachineThresholds Loaded;
	double Warn = 0.0, Trip = 0.0, Reset = 0.0, Cold = 0.0, Freeze = 0.0, Margin = 0.0;
	if (!Defaults->GetNumber(TEXT("t_warn"), Warn) || !Defaults->GetNumber(TEXT("t_trip"), Trip) || !Defaults->GetNumber(TEXT("t_reset"), Reset) ||
		!Defaults->GetNumber(TEXT("t_cold"), Cold) || !Defaults->GetNumber(TEXT("t_freeze"), Freeze) || !Defaults->GetNumber(TEXT("freeze_reset_margin"), Margin))
	{
		OutError = TEXT("machines: 'defaults' needs t_warn, t_trip, t_reset, t_cold, t_freeze and freeze_reset_margin");
		return false;
	}
	Loaded.TWarn = static_cast<float>(Warn);
	Loaded.TTrip = static_cast<float>(Trip);
	Loaded.TReset = static_cast<float>(Reset);
	Loaded.TCold = static_cast<float>(Cold);
	Loaded.TFreeze = static_cast<float>(Freeze);
	Loaded.FreezeResetMargin = static_cast<float>(Margin);
	if (!Loaded.IsUsable())
	{
		OutError = TEXT("machines: the default thresholds are out of range or out of order");
		return false;
	}
	*this = Loaded;
	return true;
}

bool FAAMachineThresholds::LoadFromFile(const FString& Path, FString& OutError)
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

bool FAAMachineThresholds::LoadDefault(FString& OutError)
{
	return LoadFromFile(FPaths::Combine(AASim::GetDataDir(), TEXT("machines.json")), OutError);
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
	constexpr int32 MaxSubsteps = AALimits::MaxConductionSubsteps;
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

	/** V if it is above zero, else zero. Written out so the scalar and the 4-wide code agree in every case. */
	FORCEINLINE float PositivePart(float V)
	{
		return V > 0.0f ? V : 0.0f;
	}

	/**
	 * One step for Count cells along x (a multiple of four) that are all one material, with the cell
	 * before and after them, and where the cells beside, below and above them are one material each,
	 * four cells at a time.
	 *
	 * T points into the padded temperatures, E at the cells' energies (changed in place), O at their
	 * new temperatures. The G are joules per kelvin of difference for this step: conduction
	 * along x and to the rows at -y, +y, -z and +z, and buoyancy from below and to above.
	 *
	 * Differences are taken in float, where a - b is exactly -(b - a), then everything is done in
	 * double: the same operations in the same order as the one-cell-at-a-time code, with multiply and
	 * add kept apart (no fused multiply-add), so the result is the same bit for bit.
	 */
#if PLATFORM_ENABLE_VECTORINTRINSICS && PLATFORM_CPU_X86_FAMILY
	// Written with the SSE2 intrinsics themselves: floats four at a time for the differences, doubles
	// two at a time for everything after. (The engine's four-double type is a pair of registers in a
	// struct here, which the compiler keeps going through memory.)
	FORCEINLINE void StepCellsUniform(const float* T, int32 Count, double Gx, double GyMinus, double GyPlus, double GzMinus, double GzPlus,
		double BuoyancyIn, double BuoyancyOut, double InvCapacity, double* E, float* O)
	{
		const __m128d Gxv = _mm_set1_pd(Gx);
		const __m128d Gym = _mm_set1_pd(GyMinus);
		const __m128d Gyp = _mm_set1_pd(GyPlus);
		const __m128d Gzm = _mm_set1_pd(GzMinus);
		const __m128d Gzp = _mm_set1_pd(GzPlus);
		const __m128d Bin = _mm_set1_pd(BuoyancyIn);
		const __m128d Bout = _mm_set1_pd(BuoyancyOut);
		const __m128d InvC = _mm_set1_pd(InvCapacity);
		const __m128 Zero = _mm_setzero_ps();
		for (int32 X = 0; X < Count; X += 4)
		{
			const __m128 C = _mm_loadu_ps(T + X);
			const __m128 DxMinus = _mm_sub_ps(_mm_loadu_ps(T + X - 1), C);
			const __m128 DxPlus = _mm_sub_ps(_mm_loadu_ps(T + X + 1), C);
			const __m128 DyMinus = _mm_sub_ps(_mm_loadu_ps(T + X - PS), C);
			const __m128 DyPlus = _mm_sub_ps(_mm_loadu_ps(T + X + PS), C);
			const __m128 DzMinus = _mm_sub_ps(_mm_loadu_ps(T + X - PS2), C);
			const __m128 DzPlus = _mm_sub_ps(_mm_loadu_ps(T + X + PS2), C);
			const __m128 Rising = _mm_max_ps(DzMinus, Zero);
			const __m128 Leaving = _mm_max_ps(_mm_sub_ps(Zero, DzPlus), Zero);

			// Cells 0 and 1 of the four.
			const __m128d FxLo = _mm_add_pd(_mm_mul_pd(Gxv, _mm_cvtps_pd(DxMinus)), _mm_mul_pd(Gxv, _mm_cvtps_pd(DxPlus)));
			const __m128d FyLo = _mm_add_pd(_mm_mul_pd(Gym, _mm_cvtps_pd(DyMinus)), _mm_mul_pd(Gyp, _mm_cvtps_pd(DyPlus)));
			const __m128d FzLo = _mm_add_pd(_mm_mul_pd(Gzm, _mm_cvtps_pd(DzMinus)), _mm_mul_pd(Gzp, _mm_cvtps_pd(DzPlus)));
			const __m128d BuoyLo = _mm_sub_pd(_mm_mul_pd(Bin, _mm_cvtps_pd(Rising)), _mm_mul_pd(Bout, _mm_cvtps_pd(Leaving)));
			const __m128d NewLo = _mm_add_pd(_mm_loadu_pd(E + X), _mm_add_pd(_mm_add_pd(_mm_add_pd(FxLo, FyLo), FzLo), BuoyLo));

			// Cells 2 and 3.
			const __m128d FxHi = _mm_add_pd(_mm_mul_pd(Gxv, _mm_cvtps_pd(_mm_movehl_ps(DxMinus, DxMinus))), _mm_mul_pd(Gxv, _mm_cvtps_pd(_mm_movehl_ps(DxPlus, DxPlus))));
			const __m128d FyHi = _mm_add_pd(_mm_mul_pd(Gym, _mm_cvtps_pd(_mm_movehl_ps(DyMinus, DyMinus))), _mm_mul_pd(Gyp, _mm_cvtps_pd(_mm_movehl_ps(DyPlus, DyPlus))));
			const __m128d FzHi = _mm_add_pd(_mm_mul_pd(Gzm, _mm_cvtps_pd(_mm_movehl_ps(DzMinus, DzMinus))), _mm_mul_pd(Gzp, _mm_cvtps_pd(_mm_movehl_ps(DzPlus, DzPlus))));
			const __m128d BuoyHi = _mm_sub_pd(_mm_mul_pd(Bin, _mm_cvtps_pd(_mm_movehl_ps(Rising, Rising))), _mm_mul_pd(Bout, _mm_cvtps_pd(_mm_movehl_ps(Leaving, Leaving))));
			const __m128d NewHi = _mm_add_pd(_mm_loadu_pd(E + X + 2), _mm_add_pd(_mm_add_pd(_mm_add_pd(FxHi, FyHi), FzHi), BuoyHi));

			_mm_storeu_pd(E + X, NewLo);
			_mm_storeu_pd(E + X + 2, NewHi);
			_mm_storeu_ps(O + X, _mm_movelh_ps(_mm_cvtpd_ps(_mm_mul_pd(NewLo, InvC)), _mm_cvtpd_ps(_mm_mul_pd(NewHi, InvC))));
		}
	}
#else
	FORCEINLINE void StepCellsUniform(const float* T, int32 Count, double Gx, double GyMinus, double GyPlus, double GzMinus, double GzPlus,
		double BuoyancyIn, double BuoyancyOut, double InvCapacity, double* E, float* O)
	{
		const VectorRegister4Double Gxv = VectorSetFloat1(Gx);
		const VectorRegister4Double Gym = VectorSetFloat1(GyMinus);
		const VectorRegister4Double Gyp = VectorSetFloat1(GyPlus);
		const VectorRegister4Double Gzm = VectorSetFloat1(GzMinus);
		const VectorRegister4Double Gzp = VectorSetFloat1(GzPlus);
		const VectorRegister4Double Bin = VectorSetFloat1(BuoyancyIn);
		const VectorRegister4Double Bout = VectorSetFloat1(BuoyancyOut);
		const VectorRegister4Double InvC = VectorSetFloat1(InvCapacity);
		const VectorRegister4Float Zero = VectorZeroFloat();
		for (int32 X = 0; X < Count; X += 4)
		{
			const VectorRegister4Float C = VectorLoad(T + X);
			const VectorRegister4Float DzMinus = VectorSubtract(VectorLoad(T + X - PS2), C);
			const VectorRegister4Float DzPlus = VectorSubtract(VectorLoad(T + X + PS2), C);
			const VectorRegister4Double Fx = VectorAdd(
				VectorMultiply(Gxv, MakeVectorRegisterDouble(VectorSubtract(VectorLoad(T + X - 1), C))),
				VectorMultiply(Gxv, MakeVectorRegisterDouble(VectorSubtract(VectorLoad(T + X + 1), C))));
			const VectorRegister4Double Fy = VectorAdd(
				VectorMultiply(Gym, MakeVectorRegisterDouble(VectorSubtract(VectorLoad(T + X - PS), C))),
				VectorMultiply(Gyp, MakeVectorRegisterDouble(VectorSubtract(VectorLoad(T + X + PS), C))));
			const VectorRegister4Double Fz = VectorAdd(
				VectorMultiply(Gzm, MakeVectorRegisterDouble(DzMinus)),
				VectorMultiply(Gzp, MakeVectorRegisterDouble(DzPlus)));
			const VectorRegister4Double In = VectorMultiply(Bin, MakeVectorRegisterDouble(VectorMax(DzMinus, Zero)));
			const VectorRegister4Double Out = VectorMultiply(Bout, MakeVectorRegisterDouble(VectorMax(VectorSubtract(Zero, DzPlus), Zero)));
			const VectorRegister4Double Change = VectorAdd(VectorAdd(VectorAdd(Fx, Fy), Fz), VectorSubtract(In, Out));
			const VectorRegister4Double NewE = VectorAdd(VectorLoad(E + X), Change);
			VectorStore(NewE, E + X);
			VectorStore(MakeVectorRegisterFloatFromDouble(VectorMultiply(NewE, InvC)), O + X);
		}
	}
#endif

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
	 * Adds Joules to one cell's energy, but never takes the cell below nothing (0 K) and never adds
	 * heat past EnergyMax (the cell at AALimits::MaxTemperature): it stops there and sets bLimited.
	 * Returns the joules the cell really took (negative: gave).
	 */
	FORCEINLINE double AddJoulesWithinLimits(double& Energy, double Joules, double EnergyMax, bool& bLimited)
	{
		const double Before = Energy;
		const double After = Before + Joules;
		if (!(After >= 0.0))
		{
			Energy = 0.0;  // a cell holds no less than nothing
			bLimited = true;
			return -Before;
		}
		if (Joules > 0.0 && After > EnergyMax)
		{
			// Up to the highest temperature there is, and no further. (A cell already there takes nothing.)
			const double Stop = FMath::Max(Before, EnergyMax);
			Energy = Stop;
			bLimited = true;
			return Stop - Before;
		}
		Energy = After;
		return Joules;
	}

	/** The settings a heat world accepts: used by Init and when loading a save. */
	bool HeatParamsAreUsable(const FAAHeatParams& P)
	{
		return AALimits::InRange(P.CellSize, AALimits::MinCellSize, AALimits::MaxCellSize) &&
			P.AmbientTemperature > 0.0f && P.AmbientTemperature <= AALimits::MaxTemperature &&
			AALimits::InRange(P.AmbientLossCoefficient, 0.0, AALimits::MaxHeatTransferCoefficient) &&
			AALimits::InRange(P.BuoyancyDiffusivity, 0.0, AALimits::MaxBuoyancyDiffusivity) &&
			AALimits::InRange(P.SleepThreshold, 0.0, AALimits::MaxTemperature) &&
			// Rooms
			(P.TimeScale == 0.0 || AASim::TimeScaleIsUsable(P.TimeScale)) &&
			AALimits::InRange(P.AirConductivity, 0.0, AALimits::MaxConductivity) &&
			AALimits::InRange(P.MixingSeconds, 0.0, AALimits::MaxMixingSeconds) &&
			AALimits::InRange(P.IndoorFilm, 0.0, AALimits::MaxSurfaceResistance) &&
			AALimits::InRange(P.OutdoorFilm, 0.0, AALimits::MaxSurfaceResistance) &&
			AALimits::InRange(P.FloorResistance, 0.0, AALimits::MaxSurfaceResistance) &&
			AALimits::InRange(P.GroundResistance, 0.0, AALimits::MaxSurfaceResistance) &&
			P.DeepGroundTemperature > 0.0f && P.DeepGroundTemperature <= AALimits::MaxTemperature &&
			AALimits::InRange(P.AmbientWakeThreshold, 0.0, AALimits::MaxTemperature) &&
			AALimits::InRange(P.RevisionThreshold, 0.0, AALimits::MaxTemperature) &&
			AALimits::InRange(P.OpeningDischarge, 0.0, AALimits::MaxOpeningFactor) &&
			AALimits::InRange(P.OpeningStrip, AALimits::MinOpeningStrip, AALimits::MaxOpeningHeight) &&
			AALimits::InRange(P.RoomExchange, 0.0, AALimits::MaxOpeningFactor);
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

	// The state: the heat energy of every cell, in joules above 0 K (spec 003a). A step changes it
	// in place: a cell's new energy is its own old energy plus what crossed its faces, and what
	// crosses a face depends on temperatures only.
	double Energy[CS3];
	// Temperatures, derived from the energies (kelvin). Double-buffered: a pass reads Cur of this
	// chunk and of its neighbours and writes Next, so the order of cells and chunks does not matter.
	float* Cur = BufA;    // temperatures now
	float* Next = BufB;   // written by the pass in progress
	float BufA[CS3];
	float BufB[CS3];
	float Start[CS3];     // reference temperatures for the sleep test: taken when the chunk last counted as changed
	uint8 Mat[CS3];

	// Materials of this chunk plus one layer of its neighbours, so the conduction loop has no
	// branches. Where there is no neighbour the layer repeats this chunk's own edge cells.
	uint8 PadMat[PS3];
	bool bPadDirty = true;
	uint64 BlockUniform[CS] = {};  // per layer z, bit 4 y + b: block b (four cells along x) of row y and all its neighbours are one material each
	bool bExposedDirty = true;

	// Cells with faces on the edge of the simulated region: cell index | (face count << 16).
	TArray<uint32> Exposed;

	// Walls on cell faces (spec 003a). Low[axis][cell] is the wall type + 1 on the low face of the
	// cell on that axis (the face it shares with the cell before it), 0 for an open face. Only
	// chunks that have walls carry this.
	struct FWallFaces
	{
		uint8 Low[3][CS3];
		int32 Count = 0;  // faces that carry a wall
	};
	TUniquePtr<FWallFaces> Walls;
	// Derived from the above and from the neighbours: for every cell the wall type + 1 on each of
	// its six faces, in the order -X, +X, -Y, +Y, -Z, +Z. Only chunks whose cells touch a wall.
	struct FWallPad
	{
		uint8 Around[CS3][6];
	};
	TUniquePtr<FWallPad> WallPad;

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
	// Above every number GetChunkRevision has given out.
	RevisionBase = FMath::Max(RevisionBase + static_cast<uint32>(StepCount), Rooms.IsValid() ? Rooms->HighestRevision : 0u) + 1;
	Rooms.Reset();
	Chunks.Reset();
	ChunkMap.Reset();
	Machines.Reset();
	FreeMachines = 0;
	ActiveChunks.Reset();
	WallTypes = FAAWallTable();
	WallResistance.Reset();
	StepCount = 0;
	EnergyFromMachines = 0.0;
	EnergyFromBodies = 0.0;
	EnergyFromBuilding = 0.0;
	EnergyLostToAmbient = 0.0;
	EnergyThroughOpenings = 0.0;
	EnergyToGround = 0.0;
	CoefDt = -1.0f;
	Substeps = 1;
	NumMaterials = 0;

	if (!HeatParamsAreUsable(InParams) || InMaterials.Num() < 1 || InMaterials.Num() > FAAMaterialTable::MaxMaterials)
	{
		return false;
	}
	if (InParams.bRooms && (InMaterials[0].bIsSolid || InMaterials[0].MeltingPoint > 0.0f))
	{
		return false;  // rooms are full of material 0: it has to be a gas
	}

	Materials = InMaterials;
	Params = InParams;
	if (Params.TimeScale == 0.0)
	{
		Params.TimeScale = Materials.TimeScale;
	}
	NumMaterials = Materials.Num();
	RebuildDerived();
	if (Params.bRooms)
	{
		Rooms = MakeUnique<FRooms>(*this);
	}
	return true;
}

void FAAHeatWorld::RebuildDerived()
{
	const double Dx = Params.CellSize;
	CellHeatCapacity.SetNumUninitialized(NumMaterials);
	InvCellHeatCapacity.SetNumUninitialized(NumMaterials);
	CellEnergyMax.SetNumUninitialized(NumMaterials);
	SolidFlags.SetNumUninitialized(NumMaterials);
	StableCellHeatCapacity.SetNumUninitialized(NumMaterials);
	InvStableCellHeatCapacity.SetNumUninitialized(NumMaterials);
	PhaseFlags.SetNumZeroed(NumMaterials);
	SolidCellHeatCapacity.SetNumZeroed(NumMaterials);
	MeltKelvin.SetNumZeroed(NumMaterials);
	MeltStartEnergy.SetNumZeroed(NumMaterials);
	MeltEndEnergy.SetNumZeroed(NumMaterials);
	// Conductance of a face between two cells, W/K: the two half-cells in series. Each half is
	// k * area / (dx / 2) = 2 k dx, so the pair is 2 dx ki kj / (ki + kj): one number per pair of
	// materials, the same whichever side asks.
	FaceConductance.SetNumZeroed(MM * MM);
	MaxFaceConductance.SetNumZeroed(NumMaterials);
	HalfCellResistance.SetNumUninitialized(NumMaterials);
	MaxDiffusivity = 0.0;
	for (int32 I = 0; I < NumMaterials; ++I)
	{
		const FAAMaterial& A = Materials[I];
		const double RhoC = static_cast<double>(A.Density) * A.SpecificHeat;
		// Half a cell across one face: length dx / 2 over area dx^2, K/W. Used where a wall stands.
		HalfCellResistance[I] = A.Conductivity > 0.0f ? 1.0 / (2.0 * static_cast<double>(A.Conductivity) * Dx) : TNumericLimits<double>::Max();
		CellHeatCapacity[I] = RhoC * Dx * Dx * Dx;
		InvCellHeatCapacity[I] = 1.0 / CellHeatCapacity[I];
		StableCellHeatCapacity[I] = CellHeatCapacity[I];
		InvStableCellHeatCapacity[I] = InvCellHeatCapacity[I];
		PhaseFlags[I] = 0;
		if (A.MeltingPoint > 0.0f)
		{
			// A material that melts: solid below the melting point, the latent heat at it, liquid above.
			const double Mass = static_cast<double>(A.Density) * Dx * Dx * Dx;
			const double SolidC = static_cast<double>(A.SolidSpecificHeat > 0.0f ? A.SolidSpecificHeat : A.SpecificHeat);
			PhaseFlags[I] = 1;
			SolidCellHeatCapacity[I] = Mass * SolidC;
			MeltKelvin[I] = A.MeltingPoint;
			MeltStartEnergy[I] = SolidCellHeatCapacity[I] * MeltKelvin[I];
			MeltEndEnergy[I] = MeltStartEnergy[I] + Mass * static_cast<double>(A.LatentHeatFusion);
			StableCellHeatCapacity[I] = FMath::Min(CellHeatCapacity[I], SolidCellHeatCapacity[I]);
			InvStableCellHeatCapacity[I] = 1.0 / StableCellHeatCapacity[I];
		}
		CellEnergyMax[I] = EnergyAt(I, static_cast<double>(AALimits::MaxTemperature));
		SolidFlags[I] = A.bIsSolid ? 1 : 0;
		for (int32 J = 0; J <= I; ++J)
		{
			const double Ki = A.Conductivity;
			const double Kj = Materials[J].Conductivity;
			const double Harmonic = (Ki + Kj) > 0.0 ? 2.0 * Ki * Kj / (Ki + Kj) : 0.0;
			FaceConductance[I * MM + J] = FaceConductance[J * MM + I] = Harmonic * Dx;
		}
	}
	for (int32 I = 0; I < NumMaterials; ++I)
	{
		for (int32 J = 0; J < NumMaterials; ++J)
		{
			MaxFaceConductance[I] = FMath::Max(MaxFaceConductance[I], FaceConductance[I * MM + J]);
		}
		// A cell's effective diffusivity: its best face over its own heat capacity, as m2/s.
		MaxDiffusivity = FMath::Max(MaxDiffusivity, MaxFaceConductance[I] / StableCellHeatCapacity[I] * Dx * Dx);
	}
	// With six faces at its best conductance and every neighbour at 0 K, a cell gives away the
	// fraction 6 G dt / C of its energy in a step. At the stability limit that is all of it; a
	// substep is kept StabilityMargin (0.9) under the limit, so conduction alone leaves at least a
	// tenth and can never take a cell below 0 K.
	StabilityLimit = MaxDiffusivity > 0.0 ? Dx * Dx / (6.0 * MaxDiffusivity) : TNumericLimits<double>::Max();
	MaxStableDt = MaxDiffusivity > 0.0 ? StabilityMargin * StabilityLimit : TNumericLimits<double>::Max();
	CoefDt = -1.0f;
	RebuildWallDerived();
	if (Rooms.IsValid())
	{
		Rooms->UpdateCoefficients();
	}
}

double FAAHeatWorld::GetMaxStableDt() const
{
	if (Rooms.IsValid())
	{
		Rooms->Refresh();  // there it goes by what stands
	}
	return MaxStableDt;
}

double FAAHeatWorld::GetStabilityLimit() const
{
	GetMaxStableDt();
	return StabilityLimit;
}

double FAAHeatWorld::GetMaxDiffusivity() const
{
	GetMaxStableDt();
	return MaxDiffusivity;
}

void FAAHeatWorld::RebuildWallDerived()
{
	// A wall across one face: its thickness over its conductivity and the face's area, K/W.
	const double Dx = Params.CellSize;
	WallResistance.SetNumUninitialized(WallTypes.Num());
	for (int32 W = 0; W < WallTypes.Num(); ++W)
	{
		const FAAWallType& Type = WallTypes[W];
		WallResistance[W] = Type.Conductivity > 0.0 ? Type.Thickness / (Type.Conductivity * Dx * Dx) : TNumericLimits<double>::Max();
	}
	CoefDt = -1.0f;
}

double FAAHeatWorld::WallFaceConductance(int32 MaterialA, int32 MaterialB, int32 WallType) const
{
	// The two half-cells and the wall in series. The halves are added first, so the number is the
	// same whichever of the two cells asks. A perfect insulator anywhere in the row passes nothing.
	const double Halves = HalfCellResistance[MaterialA] + HalfCellResistance[MaterialB];
	const double Total = Halves + WallResistance[WallType];
	return (FMath::IsFinite(Total) && Total < TNumericLimits<double>::Max()) ? 1.0 / Total : 0.0;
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

	// Everything below is for one substep, and in joules per kelvin of temperature difference, so
	// that what one cell loses through a face is the very number its neighbour gains.
	//
	// How much of its energy can a cell lose in one substep? Conduction takes at most
	// ConductFraction (0.9 for the most diffusive material, by the choice of the substep, less for
	// every other). Buoyancy and ambient loss share what is left up to 0.95: each is capped at half
	// of that. So a cell always keeps at least a twentieth of its energy and no setting, however
	// extreme, can take it below 0 K. With the placeholder data the caps are far from being reached.
	const double BuoyancyFraction = static_cast<double>(Params.BuoyancyDiffusivity) * DtSub / (Dx * Dx);
	const double LossPerFace = static_cast<double>(Params.AmbientLossCoefficient) * Dx * Dx * DtSub;
	TArray<double, TInlineAllocator<FAAMaterialTable::MaxMaterials>> SpareFraction;
	SpareFraction.SetNumUninitialized(NumMaterials);

	ConductCoef.SetNumZeroed(MM * MM);
	BuoyancyCoef.SetNumZeroed(MM * MM);
	LossCoef.SetNumZeroed(MM);
	for (int32 I = 0; I < NumMaterials; ++I)
	{
		const double ConductFraction = 6.0 * MaxFaceConductance[I] * DtSub * InvStableCellHeatCapacity[I];
		SpareFraction[I] = 0.5 * FMath::Max(0.95 - ConductFraction, 0.0);
		// Ambient loss through one exposed face; a cell has at most six.
		LossCoef[I] = FMath::Min(LossPerFace, SpareFraction[I] * StableCellHeatCapacity[I] / 6.0);
	}
	for (int32 I = 0; I < NumMaterials; ++I)
	{
		for (int32 J = 0; J <= I; ++J)
		{
			ConductCoef[I * MM + J] = ConductCoef[J * MM + I] = FaceConductance[I * MM + J] * DtSub;

			double Buoyancy = 0.0;
			if (SolidFlags[I] == 0 && SolidFlags[J] == 0)
			{
				// The same energy leaves the lower cell as enters the upper one, whatever their
				// heat capacities: the smaller capacity sets how much can move.
				const double Fraction = FMath::Min(BuoyancyFraction, FMath::Min(SpareFraction[I], SpareFraction[J]));
				Buoyancy = Fraction * FMath::Min(StableCellHeatCapacity[I], StableCellHeatCapacity[J]);
			}
			BuoyancyCoef[I * MM + J] = BuoyancyCoef[J * MM + I] = Buoyancy;
		}
	}

	// A face with a wall: per wall type and pair of materials. A wall only adds resistance, so such a
	// face never passes more than the open face would, and the substep chosen for open faces is safe.
	WallConductCoef.SetNumUninitialized(WallTypes.Num() * MM * MM);
	for (int32 W = 0; W < WallTypes.Num(); ++W)
	{
		for (int32 I = 0; I < NumMaterials; ++I)
		{
			for (int32 J = 0; J <= I; ++J)
			{
				const double Coef = WallFaceConductance(I, J, W) * DtSub;
				WallConductCoef[(W * MM + I) * MM + J] = WallConductCoef[(W * MM + J) * MM + I] = Coef;
			}
		}
	}
}

void FAAHeatWorld::SetSleepingEnabled(bool bEnabled)
{
	Params.bEnableSleeping = bEnabled;
	if (!bEnabled)
	{
		if (Rooms.IsValid())
		{
			Rooms->WakeAll();
		}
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
		if (Rooms.IsValid())
		{
			Rooms->AmbientChanged();  // the next step wakes what this is enough for
		}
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
	// Material 0 (air in the data file) at the ambient temperature.
	const double AmbientEnergy = EnergyAt(0, Params.AmbientTemperature);
	const float AmbientKelvin = TemperatureOf(0, AmbientEnergy);
	for (int32 Cell = 0; Cell < CS3; ++Cell)
	{
		Chunk->Energy[Cell] = AmbientEnergy;
		Chunk->BufA[Cell] = AmbientKelvin;
	}
	FMemory::Memcpy(Chunk->BufB, Chunk->BufA, sizeof(Chunk->BufA));
	FMemory::Memcpy(Chunk->Start, Chunk->BufA, sizeof(Chunk->BufA));
	FMemory::Memzero(Chunk->Mat, sizeof(Chunk->Mat));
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
	++RevisionBase;  // whatever wakes a chunk may have changed what a copy of it shows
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
	if (Box.IsEmpty() || !IsInitialized() || Rooms.IsValid())  // a world with rooms has no chunks, and nothing here makes any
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
				// A cell that becomes another material keeps its temperature, so its energy becomes
				// what the new material holds at that temperature. (This is an edit of the world, not
				// physics: the heat that appears or disappears with it is not booked anywhere.)
				const int32 RowBase = CS * Y + CS2 * Z;
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					const int32 Cell = RowBase + X;
					if (Chunk.Mat[Cell] != Material)
					{
						const double Kelvin = TemperatureOfExact(Chunk.Mat[Cell], Chunk.Energy[Cell]);
						Chunk.Mat[Cell] = Material;
						Chunk.Energy[Cell] = EnergyAt(Material, Kelvin);
						Chunk.Cur[Cell] = TemperatureOf(Material, Chunk.Energy[Cell]);
					}
				}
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
	if (Rooms.IsValid())
	{
		Rooms->SetTemperature(Box, Kelvin);
		return;
	}
	ForEachChunkSpan(Box, true, [this, Kelvin](int32 Index, FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				const int32 RowBase = CS * Y + CS2 * Z;
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					const int32 Cell = RowBase + X;
					Chunk.Energy[Cell] = EnergyAt(Chunk.Mat[Cell], Kelvin);
					Chunk.Cur[Cell] = TemperatureOf(Chunk.Mat[Cell], Chunk.Energy[Cell]);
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
					const uint8 Material = Chunk.Mat[Cell];
					Delivered += AddJoulesWithinLimits(Chunk.Energy[Cell], PerCell, CellEnergyMax[Material], bLimited);
					Chunk.Cur[Cell] = TemperatureOf(Material, Chunk.Energy[Cell]);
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
	if (Rooms.IsValid())
	{
		return Rooms->AddHeat(Box, Joules);
	}
	return DepositHeat(Box, Joules, true, true);
}

float FAAHeatWorld::GetTemperature(const FIntVector& Cell) const
{
	if (Rooms.IsValid())
	{
		return static_cast<float>(Rooms->GetKelvin(Cell));
	}
	const FChunk* Chunk = FindChunk(FIntVector(ChunkOf(Cell.X), ChunkOf(Cell.Y), ChunkOf(Cell.Z)));
	if (Chunk == nullptr)
	{
		return Params.AmbientTemperature;
	}
	return Chunk->Cur[LocalOf(Cell.X) + CS * LocalOf(Cell.Y) + CS2 * LocalOf(Cell.Z)];
}

double FAAHeatWorld::GetEnergy(const FIntVector& Cell) const
{
	if (Rooms.IsValid())
	{
		return Rooms->GetEnergy(Cell);
	}
	const FChunk* Chunk = FindChunk(FIntVector(ChunkOf(Cell.X), ChunkOf(Cell.Y), ChunkOf(Cell.Z)));
	if (Chunk == nullptr)
	{
		return 0.0;
	}
	return Chunk->Energy[LocalOf(Cell.X) + CS * LocalOf(Cell.Y) + CS2 * LocalOf(Cell.Z)];
}

int32 FAAHeatWorld::GetBytesPerCell()
{
	// A chunk is all there is per cell: energy (8 bytes), two temperature buffers and the sleep
	// reference (4 each), the material (1) and the padded copy of the materials (1.4). Rounded up.
	return static_cast<int32>((sizeof(FChunk) + CS3 - 1) / CS3);
}

int32 FAAHeatWorld::GetMaterial(const FIntVector& Cell) const
{
	if (Rooms.IsValid())
	{
		return Rooms->GetMaterial(Cell);
	}
	const FChunk* Chunk = FindChunk(FIntVector(ChunkOf(Cell.X), ChunkOf(Cell.Y), ChunkOf(Cell.Z)));
	if (Chunk == nullptr)
	{
		return 0;
	}
	return Chunk->Mat[LocalOf(Cell.X) + CS * LocalOf(Cell.Y) + CS2 * LocalOf(Cell.Z)];
}

bool FAAHeatWorld::HasChunkAt(const FIntVector& Cell) const
{
	if (Rooms.IsValid())
	{
		return Rooms->IsSimulated(Cell);
	}
	return FindChunkIndex(FIntVector(ChunkOf(Cell.X), ChunkOf(Cell.Y), ChunkOf(Cell.Z))) >= 0;
}

double FAAHeatWorld::GetMeanTemperature(const FAACellBox& Box) const
{
	const int64 NumCells = Box.NumCells();
	if (NumCells <= 0)
	{
		return Params.AmbientTemperature;
	}
	if (Rooms.IsValid())
	{
		return Rooms->GetMeanTemperature(Box);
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
	if (Rooms.IsValid())
	{
		return Rooms->GetHeatCapacity(Box);
	}
	double Sum = 0.0;
	ForEachChunkSpanConst(Box, [this, &Sum](int32, const FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				const uint8* Row = Chunk.Mat + CS * Y + CS2 * Z;
				const double* EnergyRow = Chunk.Energy + CS * Y + CS2 * Z;
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					Sum += CellCapacityNow(Row[X], EnergyRow[X]);
				}
			}
		}
	});
	return Sum;
}

// ---------------------------------------------------------------------------------------------
// World: walls on cell faces
// ---------------------------------------------------------------------------------------------

bool FAAHeatWorld::SetWallTypes(const FAAWallTable& InWalls)
{
	if (!IsInitialized() || InWalls.Num() > AALimits::MaxWallTypes)
	{
		return false;
	}
	// A wall that stands must still be of a known type.
	if (Rooms.IsValid())
	{
		if (Rooms->HighestWallType() >= InWalls.Num())
		{
			return false;
		}
		Rooms->ChangeWallTypes(InWalls);
		return true;
	}
	int32 Highest = 0;  // type + 1
	for (const TUniquePtr<FChunk>& Chunk : Chunks)
	{
		if (Chunk->Walls.IsValid())
		{
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				for (int32 Cell = 0; Cell < CS3; ++Cell)
				{
					Highest = FMath::Max<int32>(Highest, Chunk->Walls->Low[Axis][Cell]);
				}
			}
		}
	}
	if (Highest > InWalls.Num())
	{
		return false;
	}
	WallTypes = InWalls;
	RebuildWallDerived();
	// Standing walls may conduct differently now.
	for (int32 Index = 0; Index < Chunks.Num(); ++Index)
	{
		WakeChunk(Index);
	}
	return true;
}

int32 FAAHeatWorld::SetWalls(const FAACellBox& Cells, EAAAxis Axis, int32 WallType)
{
	const int32 AxisIndex = static_cast<int32>(Axis);
	if (WallType < 0 || WallType >= WallTypes.Num() || AxisIndex < 0 || AxisIndex > 2 || Cells.IsEmpty() || Cells.NumCells() > MAX_int32)
	{
		return 0;
	}
	if (Rooms.IsValid())
	{
		return Rooms->SetWalls(Cells, AxisIndex, WallType);
	}
	const uint8 Stored = static_cast<uint8>(WallType + 1);
	int32 Faces = 0;
	ForEachChunkSpan(Cells, true, [this, AxisIndex, Stored, &Faces](int32 Index, FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		if (!Chunk.Walls.IsValid())
		{
			Chunk.Walls = MakeUnique<FChunk::FWallFaces>();
			FMemory::Memzero(Chunk.Walls->Low, sizeof(Chunk.Walls->Low));
		}
		uint8* Low = Chunk.Walls->Low[AxisIndex];
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					uint8& Face = Low[X + CS * Y + CS2 * Z];
					Chunk.Walls->Count += Face == 0 ? 1 : 0;
					Face = Stored;
					++Faces;
				}
			}
		}
		// The cells on the other side of these faces may be in the chunk before this one.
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
	return Faces;
}

int32 FAAHeatWorld::ClearWalls(const FAACellBox& Cells, EAAAxis Axis)
{
	const int32 AxisIndex = static_cast<int32>(Axis);
	if (AxisIndex < 0 || AxisIndex > 2 || Cells.IsEmpty())
	{
		return 0;
	}
	if (Rooms.IsValid())
	{
		return Rooms->ClearWalls(Cells, AxisIndex);
	}
	int32 Faces = 0;
	ForEachChunkSpan(Cells, false, [this, AxisIndex, &Faces](int32 Index, FChunk& Chunk, const FIntVector& Lo, const FIntVector& Hi)
	{
		if (!Chunk.Walls.IsValid())
		{
			return;
		}
		uint8* Low = Chunk.Walls->Low[AxisIndex];
		int32 Cleared = 0;
		for (int32 Z = Lo.Z; Z < Hi.Z; ++Z)
		{
			for (int32 Y = Lo.Y; Y < Hi.Y; ++Y)
			{
				for (int32 X = Lo.X; X < Hi.X; ++X)
				{
					uint8& Face = Low[X + CS * Y + CS2 * Z];
					Cleared += Face != 0 ? 1 : 0;
					Face = 0;
				}
			}
		}
		if (Cleared == 0)
		{
			return;
		}
		Faces += Cleared;
		Chunk.Walls->Count -= Cleared;
		if (Chunk.Walls->Count <= 0)
		{
			Chunk.Walls.Reset();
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
	return Faces;
}

int32 FAAHeatWorld::GetWall(const FIntVector& Cell, EAAAxis Axis) const
{
	const int32 AxisIndex = static_cast<int32>(Axis);
	if (Rooms.IsValid())
	{
		return Rooms->GetWall(Cell, AxisIndex);
	}
	const FChunk* Chunk = FindChunk(FIntVector(ChunkOf(Cell.X), ChunkOf(Cell.Y), ChunkOf(Cell.Z)));
	if (Chunk == nullptr || !Chunk->Walls.IsValid() || AxisIndex < 0 || AxisIndex > 2)
	{
		return -1;
	}
	return static_cast<int32>(Chunk->Walls->Low[AxisIndex][LocalOf(Cell.X) + CS * LocalOf(Cell.Y) + CS2 * LocalOf(Cell.Z)]) - 1;
}

int32 FAAHeatWorld::SetWallsAround(const FAACellBox& Room, int32 WallType)
{
	// The room must leave space for the cells on the far side of its high faces.
	if (WallType < 0 || WallType >= WallTypes.Num() || Room.IsEmpty() || Room.NumCells() > MAX_int32 ||
		Room.Max.X == MAX_int32 || Room.Max.Y == MAX_int32 || Room.Max.Z == MAX_int32 || (Rooms.IsValid() && !Rooms->CanBuildAround(Room)))
	{
		return 0;
	}
	const FIntVector& A = Room.Min;
	const FIntVector& B = Room.Max;
	int32 Faces = 0;
	Faces += SetWalls(FAACellBox(FIntVector(A.X, A.Y, A.Z), FIntVector(A.X + 1, B.Y, B.Z)), EAAAxis::X, WallType);
	Faces += SetWalls(FAACellBox(FIntVector(B.X, A.Y, A.Z), FIntVector(B.X + 1, B.Y, B.Z)), EAAAxis::X, WallType);
	Faces += SetWalls(FAACellBox(FIntVector(A.X, A.Y, A.Z), FIntVector(B.X, A.Y + 1, B.Z)), EAAAxis::Y, WallType);
	Faces += SetWalls(FAACellBox(FIntVector(A.X, B.Y, A.Z), FIntVector(B.X, B.Y + 1, B.Z)), EAAAxis::Y, WallType);
	Faces += SetWalls(FAACellBox(FIntVector(A.X, A.Y, A.Z), FIntVector(B.X, B.Y, A.Z + 1)), EAAAxis::Z, WallType);  // floor
	Faces += SetWalls(FAACellBox(FIntVector(A.X, A.Y, B.Z), FIntVector(B.X, B.Y, B.Z + 1)), EAAAxis::Z, WallType);  // roof
	return Faces;
}

int64 FAAHeatWorld::NumWallFaces() const
{
	int64 Total = Rooms.IsValid() ? Rooms->NumWalls() : 0;
	for (const TUniquePtr<FChunk>& Chunk : Chunks)
	{
		Total += Chunk->Walls.IsValid() ? Chunk->Walls->Count : 0;
	}
	return Total;
}

double FAAHeatWorld::GetFaceConductance(const FIntVector& Cell, EAAAxis Axis) const
{
	const int32 AxisIndex = static_cast<int32>(Axis);
	if (AxisIndex < 0 || AxisIndex > 2 || Cell[AxisIndex] == MIN_int32)
	{
		return 0.0;
	}
	if (Rooms.IsValid())
	{
		return Rooms->GetFaceConductance(Cell, AxisIndex);
	}
	FIntVector Before = Cell;
	Before[AxisIndex] -= 1;
	if (!HasChunkAt(Cell) || !HasChunkAt(Before))
	{
		return 0.0;
	}
	const int32 MaterialA = GetMaterial(Cell);
	const int32 MaterialB = GetMaterial(Before);
	const int32 Wall = GetWall(Cell, Axis);
	return Wall >= 0 ? WallFaceConductance(MaterialA, MaterialB, Wall) : FaceConductance[MaterialA * MM + MaterialB];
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
		BodyMaterial >= NumMaterials || (Rooms.IsValid() && !Rooms->CanPlaceMachine(Box, BodyMaterial)))
	{
		return -1;
	}
	EnsureChunks(Box);
	if (BodyMaterial >= 0)
	{
		SetMaterial(Box, BodyMaterial);
	}

	// The lowest index that is free: that of a machine that was removed, or a new one.
	int32 Added = 0;
	if (FreeMachines > 0)
	{
		while (Machines[Added].bAlive)
		{
			++Added;
		}
		--FreeMachines;
	}
	else
	{
		Added = Machines.AddDefaulted();
	}
	Machines[Added] = FAAMachine();
	FAAMachine& Machine = Machines[Added];
	Machine.Box = Box;
	Machine.WasteHeatWatts = WasteHeatWatts;
	// Keep the three thresholds in order, so the hysteresis band can never be empty or inverted.
	Machine.TTrip = TTrip;
	Machine.TWarn = FMath::Min(TWarn, TTrip);
	Machine.TReset = FMath::Min(TReset, TTrip);
	if (Rooms.IsValid())
	{
		Rooms->MachineAdded(Added, BodyMaterial);
		Machine.MeanTemperature = static_cast<float>(Rooms->FeltKelvin(Added));
		Machine.BodyTemperature = static_cast<float>(Rooms->BodyKelvin(Added));
		return Added;
	}
	Machine.MeanTemperature = static_cast<float>(GetMeanTemperature(Box));
	Machine.BodyTemperature = Machine.MeanTemperature;
	CollectMachineChunks(Machine);
	for (const int32 Index : Machine.Chunks)
	{
		WakeChunk(Index);
	}
	return Added;
}

int32 FAAHeatWorld::AddMachine(const FAACellBox& Box, float WasteHeatWatts, const FAAMachineThresholds& Thresholds, int32 BodyMaterial)
{
	if (!Thresholds.IsUsable())
	{
		return -1;
	}
	const int32 Index = AddMachine(Box, WasteHeatWatts, Thresholds.TWarn, Thresholds.TTrip, Thresholds.TReset, BodyMaterial);
	if (Index >= 0 && Thresholds.TCold > 0.0f && !SetMachineColdBand(Index, Thresholds.TCold, Thresholds.TFreeze, Thresholds.FreezeResetMargin))
	{
		RemoveMachine(Index);  // cannot happen after IsUsable; kept so a refusal never leaves half a machine
		return -1;
	}
	return Index;
}

bool FAAHeatWorld::RemoveMachine(int32 Index)
{
	if (!Machines.IsValidIndex(Index) || !Machines[Index].bAlive)
	{
		return false;
	}
	if (Rooms.IsValid())
	{
		Rooms->MachineRemoved(Index);
	}
	else
	{
		SetMaterial(Machines[Index].Box, 0);
	}
	Machines[Index] = FAAMachine();
	Machines[Index].bAlive = false;
	Machines[Index].bEnabled = false;
	++FreeMachines;
	return true;
}

bool FAAHeatWorld::SetMachineColdBand(int32 Index, float TCold, float TFreeze, float ResetMargin)
{
	if (!Machines.IsValidIndex(Index) || !Machines[Index].bAlive)
	{
		return false;
	}
	FAAMachine& Machine = Machines[Index];
	FAAMachineThresholds Wanted;
	Wanted.TWarn = Machine.TWarn;
	Wanted.TTrip = Machine.TTrip;
	Wanted.TReset = Machine.TReset;
	Wanted.TCold = TCold;
	Wanted.TFreeze = TFreeze;
	Wanted.FreezeResetMargin = ResetMargin;
	if (!Wanted.IsUsable())
	{
		return false;
	}
	Machine.TCold = TCold;
	Machine.TFreeze = TFreeze;
	Machine.TFreezeReset = TFreeze + ResetMargin;
	if (!Machine.HasColdBand() && Machine.State == EAAMachineState::Frozen)
	{
		Machine.State = EAAMachineState::Running;  // nothing holds it any more
	}
	if (Rooms.IsValid())
	{
		if (RespondToTemperature(Machine, static_cast<float>(Rooms->FeltKelvin(Index))))
		{
			Rooms->WakeMachine(Index);
		}
		return true;
	}
	RespondToTemperature(Machine, static_cast<float>(GetMeanTemperature(Machine.Box)));
	return true;
}

double FAAHeatWorld::AddMachineHeat(int32 Index, double Joules)
{
	const double Most = static_cast<double>(AALimits::MaxMachineWatts) * AALimits::MaxStepSeconds;
	if (!Machines.IsValidIndex(Index) || !Machines[Index].bAlive || !FMath::IsFinite(Joules) || FMath::Abs(Joules) > Most || Joules == 0.0)
	{
		return 0.0;
	}
	if (Rooms.IsValid())
	{
		return Rooms->AddMachineHeat(Index, Joules);
	}
	const double Taken = DepositHeat(Machines[Index].Box, Joules, false, true);
	EnergyFromMachines += Taken;
	return Taken;
}

double FAAHeatWorld::GetMeltedFraction(const FIntVector& Cell) const
{
	if (!HasChunkAt(Cell))
	{
		return 0.0;
	}
	const int32 Material = GetMaterial(Cell);
	if (PhaseFlags[Material] == 0)
	{
		return 0.0;
	}
	const double Energy = GetEnergy(Cell);
	const double Latent = MeltEndEnergy[Material] - MeltStartEnergy[Material];
	if (!(Latent > 0.0))
	{
		return Energy > MeltStartEnergy[Material] ? 1.0 : 0.0;
	}
	return FMath::Clamp((Energy - MeltStartEnergy[Material]) / Latent, 0.0, 1.0);
}

double FAAHeatWorld::ExchangeWithCell(const FIntVector& Cell, double BodyHeatCapacity, double& BodyEnergy, double UA, double Dt)
{
	if (!(BodyHeatCapacity > 0.0) || !FMath::IsFinite(BodyHeatCapacity) || !(BodyEnergy >= 0.0) || !FMath::IsFinite(BodyEnergy) ||
		!(UA > 0.0) || !FMath::IsFinite(UA) || !(Dt > 0.0) || !FMath::IsFinite(Dt))
	{
		return 0.0;
	}
	if (Rooms.IsValid())
	{
		return Rooms->ExchangeWithCell(Cell, BodyHeatCapacity, BodyEnergy, UA, Dt);
	}
	if (!HasChunkAt(Cell))
	{
		return 0.0;
	}
	// For a material that melts, its smallest heat capacity: the exchange is then never too large.
	const double CellCapacity = StableCellHeatCapacity[GetMaterial(Cell)];
	const double CellKelvin = TemperatureOfExact(GetMaterial(Cell), GetEnergy(Cell));
	const double BodyKelvin = BodyEnergy / BodyHeatCapacity;
	// Two bodies joined by UA: their difference dies away as exp(-UA dt (1/Ca + 1/Cb)), and the
	// heat that has crossed by then is the reduced capacity times the part of the difference gone.
	const double Reduced = (CellCapacity * BodyHeatCapacity) / (CellCapacity + BodyHeatCapacity);
	const double Gone = -std::expm1(-UA * Dt / Reduced);  // 0..1
	const double Wanted = Reduced * (BodyKelvin - CellKelvin) * Gone;  // to the cell
	if (!FMath::IsFinite(Wanted) || Wanted == 0.0)
	{
		return 0.0;
	}
	// The body cannot give more than it has; the cell takes what its limits allow.
	const double Asked = FMath::Min(Wanted, BodyEnergy);
	const double Taken = DepositHeat(FAACellBox(Cell, Cell + FIntVector(1, 1, 1)), Asked, false, true);
	BodyEnergy = FMath::Max(BodyEnergy - Taken, 0.0);
	EnergyFromBodies += Taken;
	return Taken;
}

void FAAHeatWorld::SetMachineEnabled(int32 Index, bool bEnabled)
{
	if (Machines.IsValidIndex(Index) && Machines[Index].bAlive && Machines[Index].bEnabled != bEnabled)
	{
		Machines[Index].bEnabled = bEnabled;
		if (Rooms.IsValid())
		{
			Rooms->WakeMachine(Index);
		}
		for (const int32 ChunkIndex : Machines[Index].Chunks)
		{
			WakeChunk(ChunkIndex);
		}
	}
}

void FAAHeatWorld::SetMachineWatts(int32 Index, float WasteHeatWatts)
{
	if (Machines.IsValidIndex(Index) && Machines[Index].bAlive && MachineWattsAreUsable(WasteHeatWatts) && Machines[Index].WasteHeatWatts != WasteHeatWatts)
	{
		Machines[Index].WasteHeatWatts = WasteHeatWatts;
		if (Rooms.IsValid())
		{
			Rooms->WakeMachine(Index);
		}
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

	// Walls: for every cell, what stands on each of its six faces. A cell's low faces are its own;
	// its high faces are the low faces of the next cell, which may be in the next chunk.
	const FChunk::FWallFaces* Own = Chunk.Walls.Get();
	const FChunk::FWallFaces* NextX = N[1] ? N[1]->Walls.Get() : nullptr;
	const FChunk::FWallFaces* NextY = N[3] ? N[3]->Walls.Get() : nullptr;
	const FChunk::FWallFaces* NextZ = N[5] ? N[5]->Walls.Get() : nullptr;
	if (Own == nullptr && NextX == nullptr && NextY == nullptr && NextZ == nullptr)
	{
		Chunk.WallPad.Reset();
	}
	else
	{
		if (!Chunk.WallPad.IsValid())
		{
			Chunk.WallPad = MakeUnique<FChunk::FWallPad>();
		}
		bool bAnyWall = false;
		for (int32 Z = 0; Z < CS; ++Z)
		{
			for (int32 Y = 0; Y < CS; ++Y)
			{
				for (int32 X = 0; X < CS; ++X)
				{
					const int32 Cell = X + CS * Y + CS2 * Z;
					uint8* Around = Chunk.WallPad->Around[Cell];
					Around[0] = Own ? Own->Low[0][Cell] : 0;
					Around[1] = X < CS - 1 ? (Own ? Own->Low[0][Cell + 1] : 0) : (NextX ? NextX->Low[0][Cell - (CS - 1)] : 0);
					Around[2] = Own ? Own->Low[1][Cell] : 0;
					Around[3] = Y < CS - 1 ? (Own ? Own->Low[1][Cell + CS] : 0) : (NextY ? NextY->Low[1][Cell - CS * (CS - 1)] : 0);
					Around[4] = Own ? Own->Low[2][Cell] : 0;
					Around[5] = Z < CS - 1 ? (Own ? Own->Low[2][Cell + CS2] : 0) : (NextZ ? NextZ->Low[2][Cell - CS2 * (CS - 1)] : 0);
					bAnyWall |= (Around[0] | Around[1] | Around[2] | Around[3] | Around[4] | Around[5]) != 0;
				}
			}
		}
		if (!bAnyWall)
		{
			Chunk.WallPad.Reset();  // the neighbours' walls are not on this chunk's side
		}
	}
	const FChunk::FWallPad* WallPad = Chunk.WallPad.Get();

	// For every block of four cells along x: are the four, with the cell before and the cell after
	// them, all one material, and are the four cells beside, below and above them one material each
	// (not necessarily the same one)? Then every cell of the block has the same coefficient in each
	// direction, and the block can be stepped four cells at a time. Air lying on a concrete floor
	// counts; so does the air in the middle of a row that ends in a wall. A block with a wall on any
	// face of any of its cells does not: those cells are stepped one at a time.
	for (int32 Z = 0; Z < CS; ++Z)
	{
		uint64 Mask = 0;
		for (int32 Y = 0; Y < CS; ++Y)
		{
			const uint8* Row = Pad + PS * (Y + 1) + PS2 * (Z + 1);  // Row[0] is the cell before the row
			for (int32 Block = 0; Block < CS / 4; ++Block)
			{
				const uint8* Cells = Row + 1 + 4 * Block;  // Cells[0] is the block's first cell
				const uint8 Material = Cells[0];
				bool bSame = PhaseFlags[Material] == 0;  // a material that melts is stepped one cell at a time
				for (int32 X = -1; X <= 4 && bSame; ++X)
				{
					bSame = Cells[X] == Material;
				}
				for (int32 X = 1; X < 4 && bSame; ++X)
				{
					bSame = Cells[X - PS] == Cells[-PS] && Cells[X + PS] == Cells[PS] && Cells[X - PS2] == Cells[-PS2] && Cells[X + PS2] == Cells[PS2];
				}
				for (int32 X = 0; X < 4 && bSame && WallPad != nullptr; ++X)
				{
					const uint8* Around = WallPad->Around[4 * Block + X + CS * Y + CS2 * Z];
					bSame = (Around[0] | Around[1] | Around[2] | Around[3] | Around[4] | Around[5]) == 0;
				}
				Mask |= bSame ? (1ull << (4 * Y + Block)) : 0ull;
			}
		}
		Chunk.BlockUniform[Z] = Mask;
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

void FAAHeatWorld::StepChunk(FChunk& Chunk, bool bMeasureDelta) const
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

	// One pass does conduction and buoyancy together, both worked out from the temperatures at the
	// start of the substep.
	//
	// Conduction: heat crosses each face in joules, G x (T_other - T_mine), with G the same number
	// for both cells of the face (one coefficient per pair of materials) and the difference taken
	// in float, where a - b is exactly -(b - a). So what one cell books as lost through a face is,
	// to the last bit, what its neighbour books as gained.
	//
	// Buoyancy: where a fluid cell is warmer than the fluid cell above it, part of the excess moves
	// up; again one number per pair of materials and one difference per face.
	//
	// The three axis pairs are summed pair by pair, so mirroring the scene along x or y, or swapping
	// x and y, gives exactly mirrored results.
	float* Out = Chunk.Next;
	double* Energy = Chunk.Energy;
	const double* Conduct = ConductCoef.GetData();
	const double* Buoyancy = BuoyancyCoef.GetData();
	const double* InvCapacity = InvCellHeatCapacity.GetData();
	const uint8* Phase = PhaseFlags.GetData();
	const double* WallCoef = WallConductCoef.GetData();
	const FChunk::FWallPad* WallPad = Chunk.WallPad.Get();
	const uint8* PadMat = Chunk.PadMat;
	const bool bFast = Params.bUseFastKernels;
	for (int32 Z = 0; Z < CS; ++Z)
	{
		const uint64 UniformBlocks = bFast ? Chunk.BlockUniform[Z] : 0ull;
		for (int32 Y = 0; Y < CS; ++Y)
		{
			const int32 Base = 1 + PS * (Y + 1) + PS2 * (Z + 1);
			const float* T = Pad + Base;
			const uint8* M = PadMat + Base;
			float* O = Out + CS * Y + CS2 * Z;
			double* E = Energy + CS * Y + CS2 * Z;
			const uint32 Blocks = static_cast<uint32>(UniformBlocks >> (4 * Y)) & 0xFu;
			for (int32 X = 0; X < CS; ++X)
			{
				if ((X & 3) == 0 && (Blocks & (1u << (X >> 2))) != 0)
				{
					// These four cells are one material and so are the four on each side of them: one
					// coefficient per direction, four cells at a time. Same sums in the same order as
					// below. If the blocks after this one are uniform and of the same materials, they
					// go in the same call.
					int32 Count = 4;
					while (X + Count < CS && (Blocks & (1u << ((X + Count) >> 2))) != 0 && M[X + Count] == M[X] &&
						M[X + Count - PS] == M[X - PS] && M[X + Count + PS] == M[X + PS] &&
						M[X + Count - PS2] == M[X - PS2] && M[X + Count + PS2] == M[X + PS2])
					{
						Count += 4;
					}
					const double* G = Conduct + M[X] * MM;
					const double* B = Buoyancy + M[X] * MM;
					StepCellsUniform(T + X, Count, G[M[X]], G[M[X - PS]], G[M[X + PS]], G[M[X - PS2]], G[M[X + PS2]], B[M[X - PS2]], B[M[X + PS2]], InvCapacity[M[X]], E + X, O + X);
					X += Count - 1;
					continue;
				}
				const float C = T[X];
				const int32 Mine = M[X];
				const double* G = Conduct + Mine * MM;
				const double* B = Buoyancy + Mine * MM;
				double GxMinus = G[M[X - 1]];
				double GxPlus = G[M[X + 1]];
				double GyMinus = G[M[X - PS]];
				double GyPlus = G[M[X + PS]];
				double GzMinus = G[M[X - PS2]];
				double GzPlus = G[M[X + PS2]];
				double BuoyancyIn = B[M[X - PS2]];
				double BuoyancyOut = B[M[X + PS2]];
				if (WallPad != nullptr)
				{
					// A face with a wall conducts through the wall in series with the two half-cells
					// (one number per wall type and pair of materials, the same from either side),
					// and a wall on a z face lets no warm air through.
					const uint8* Around = WallPad->Around[X + CS * Y + CS2 * Z];
					if ((Around[0] | Around[1] | Around[2] | Around[3] | Around[4] | Around[5]) != 0)
					{
						const auto Through = [WallCoef, Mine](uint8 Wall, int32 Other) { return WallCoef[((Wall - 1) * MM + Mine) * MM + Other]; };
						GxMinus = Around[0] ? Through(Around[0], M[X - 1]) : GxMinus;
						GxPlus = Around[1] ? Through(Around[1], M[X + 1]) : GxPlus;
						GyMinus = Around[2] ? Through(Around[2], M[X - PS]) : GyMinus;
						GyPlus = Around[3] ? Through(Around[3], M[X + PS]) : GyPlus;
						if (Around[4])
						{
							GzMinus = Through(Around[4], M[X - PS2]);
							BuoyancyIn = 0.0;
						}
						if (Around[5])
						{
							GzPlus = Through(Around[5], M[X + PS2]);
							BuoyancyOut = 0.0;
						}
					}
				}
				const float DzMinus = T[X - PS2] - C;
				const float DzPlus = T[X + PS2] - C;
				const double Fx = GxMinus * static_cast<double>(T[X - 1] - C) + GxPlus * static_cast<double>(T[X + 1] - C);
				const double Fy = GyMinus * static_cast<double>(T[X - PS] - C) + GyPlus * static_cast<double>(T[X + PS] - C);
				const double Fz = GzMinus * static_cast<double>(DzMinus) + GzPlus * static_cast<double>(DzPlus);
				const double In = BuoyancyIn * static_cast<double>(PositivePart(DzMinus));
				const double OutFlow = BuoyancyOut * static_cast<double>(PositivePart(0.0f - DzPlus));
				const double NewE = E[X] + (((Fx + Fy) + Fz) + (In - OutFlow));
				E[X] = NewE;
				O[X] = Phase[M[X]] ? static_cast<float>(PhaseTemperature(M[X], NewE)) : static_cast<float>(NewE * InvCapacity[M[X]]);
			}
		}
	}

	// Loss to ambient through faces on the edge of the simulated region, from the temperatures at
	// the start of the substep as well. What the cells lose is exactly what is booked as lost.
	double Loss = 0.0;
	if (Chunk.Exposed.Num() > 0 && Params.AmbientLossCoefficient > 0.0f)
	{
		const float Ambient = Params.AmbientTemperature;
		for (const uint32 Packed : Chunk.Exposed)
		{
			const int32 Cell = static_cast<int32>(Packed & (CS3 - 1));  // RebuildExposed packs a cell index, always below CS3, in the low 16 bits
			const double Faces = static_cast<double>(Packed >> 16);
			const uint8 Material = Chunk.Mat[Cell];
			const double Lost = (LossCoef[Material] * Faces) * static_cast<double>(Src[Cell] - Ambient);
			const double NewE = Energy[Cell] - Lost;
			Energy[Cell] = NewE;
			Out[Cell] = Phase[Material] ? static_cast<float>(PhaseTemperature(Material, NewE)) : static_cast<float>(NewE * InvCapacity[Material]);
			Loss += Lost;
		}
	}
	Chunk.TickLoss += Loss;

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
		// The books count what the cells took. That is all of it, unless a cell stopped at 0 K or at
		// the highest temperature there is: what it could not take is not owed for later.
		EnergyFromMachines += DepositHeat(Machine.Box, Joules, false, false);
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
		RespondToTemperature(Machine, static_cast<float>(GetMeanTemperature(Machine.Box)));
	}
}

bool FAAHeatWorld::RespondToTemperature(FAAMachine& Machine, float Mean)
{
	Machine.MeanTemperature = Mean;
	if (!Rooms.IsValid())
	{
		Machine.BodyTemperature = Mean;
	}
	const bool bColdBand = Machine.HasColdBand();
	const EAAMachineState OldState = Machine.State;

	// Leave a stopped state only on the far side of its reset temperature (hysteresis).
	if (Machine.State == EAAMachineState::Tripped && Mean < Machine.TReset)
	{
		Machine.State = EAAMachineState::Running;
	}
	if (Machine.State == EAAMachineState::Frozen && (!bColdBand || Mean > Machine.TFreezeReset))
	{
		Machine.State = EAAMachineState::Running;
	}
	if (Machine.State == EAAMachineState::Running)
	{
		// !(Mean < TTrip) also trips on NaN, which is the safe side.
		if (!(Mean < Machine.TTrip))
		{
			Machine.State = EAAMachineState::Tripped;
			++Machine.TripCount;
		}
		else if (bColdBand && !(Mean > Machine.TFreeze))
		{
			Machine.State = EAAMachineState::Frozen;
			++Machine.FreezeCount;
		}
	}

	// Speed = hot factor x cold factor. Each falls linearly across its band and is 0 while the
	// machine is stopped on that side. Without a cold band the cold factor is exactly 1, so the
	// speed is the hot factor to the bit, as it was before the cold band existed.
	float Hot = 1.0f;
	if (Machine.State == EAAMachineState::Tripped)
	{
		Hot = 0.0f;
	}
	else if (Machine.TWarn < Machine.TTrip)
	{
		Hot = FMath::Clamp((Machine.TTrip - Mean) / (Machine.TTrip - Machine.TWarn), 0.0f, 1.0f);
	}
	float Cold = 1.0f;
	if (Machine.State == EAAMachineState::Frozen)
	{
		Cold = 0.0f;
	}
	else if (bColdBand && Machine.TFreeze < Machine.TCold)
	{
		Cold = FMath::Clamp((Mean - Machine.TFreeze) / (Machine.TCold - Machine.TFreeze), 0.0f, 1.0f);
	}
	Machine.HotFactor = Hot;
	Machine.ColdFactor = Cold;
	Machine.Speed = Machine.State == EAAMachineState::Running ? Hot * Cold : 0.0f;

	// "Wakes when a machine in it changes."
	if (Machine.State != OldState || FMath::Abs(Machine.Speed - Machine.WakeSpeed) > 1.0e-4f)
	{
		Machine.WakeSpeed = Machine.Speed;
		for (const int32 Index : Machine.Chunks)
		{
			WakeChunk(Index);
		}
		return true;
	}
	return false;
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
	if (Rooms.IsValid())
	{
		const uint64 Start = FPlatformTime::Cycles64();
		const double Needed = FMath::CeilToDouble(static_cast<double>(Dt) / GetMaxStableDt());
		const uint64 Ready = FPlatformTime::Cycles64();
		if (Needed > static_cast<double>(MaxSubsteps))
		{
			return;  // a step this large is refused instead of being run unstably
		}
		Substeps = FMath::Max(static_cast<int32>(Needed), 1);
		Rooms->Step(Dt, Substeps);
		Profile.PrepareSeconds += static_cast<double>(Ready - Start) * FPlatformTime::GetSecondsPerCycle64();
		Profile.ConductionSeconds += static_cast<double>(FPlatformTime::Cycles64() - Ready) * FPlatformTime::GetSecondsPerCycle64();
		++Profile.Steps;
		++StepCount;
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
	// 2. Conduction, 3. buoyancy and 4. loss to ambient, together, in as many substeps as stability
	// needs. Each substep works from the temperatures the one before left.
	for (const int32 Index : ActiveChunks)
	{
		Chunks[Index]->TickLoss = 0.0;
	}
	for (int32 Sub = 0; Sub < Substeps; ++Sub)
	{
		const bool bMeasureDelta = bSleep && Sub == Substeps - 1;
		ParallelFor(NumActive, [this, bMeasureDelta](int32 Slot)
		{
			StepChunk(*Chunks[ActiveChunks[Slot]], bMeasureDelta);
		}, Flags);
		for (const int32 Index : ActiveChunks)
		{
			Swap(Chunks[Index]->Cur, Chunks[Index]->Next);
		}
	}
	for (const int32 Index : ActiveChunks)
	{
		EnergyLostToAmbient += Chunks[Index]->TickLoss;  // summed in chunk order, so the total is deterministic
	}

	const uint64 T3 = FPlatformTime::Cycles64();
	const uint64 T4 = T3;  // buoyancy and loss are part of the pass above now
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
	if (Rooms.IsValid())
	{
		return Rooms->GetTotalEnergy();
	}
	double Total = 0.0;
	for (const TUniquePtr<FChunk>& Chunk : Chunks)
	{
		double Sum = 0.0;
		for (int32 Cell = 0; Cell < CS3; ++Cell)
		{
			Sum += Chunk->Energy[Cell];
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
		Stats.AllocatedBytes += (Chunk->Walls.IsValid() ? sizeof(FChunk::FWallFaces) : 0) + (Chunk->WallPad.IsValid() ? sizeof(FChunk::FWallPad) : 0);
	}
	Stats.NumAwake = Stats.NumChunks - Stats.NumAsleep;
	Stats.NumMachines = Machines.Num() - FreeMachines;
	for (const FAAMachine& Machine : Machines)
	{
		Stats.NumTripped += Machine.State == EAAMachineState::Tripped ? 1 : 0;
		Stats.NumFrozen += Machine.State == EAAMachineState::Frozen ? 1 : 0;
		Stats.AllocatedBytes += Machine.Chunks.GetAllocatedSize();
	}
	Stats.Substeps = Substeps;
	Stats.NumCells = static_cast<int64>(Chunks.Num()) * CS3;
	Stats.AllocatedBytes += static_cast<int64>(Chunks.Num()) * sizeof(FChunk) + Chunks.GetAllocatedSize() +
		ChunkMap.GetAllocatedSize() + Machines.GetAllocatedSize() + ConductCoef.GetAllocatedSize() +
		BuoyancyCoef.GetAllocatedSize() + LossCoef.GetAllocatedSize() + ActiveChunks.GetAllocatedSize();
	if (Rooms.IsValid())
	{
		Rooms->AddStats(Stats);
	}
	return Stats;
}

uint64 FAAHeatWorld::ComputeStateHash() const
{
	uint64 Hash = 14695981039346656037ull;
	for (const TUniquePtr<FChunk>& Chunk : Chunks)
	{
		HashBytes(Hash, &Chunk->Coord, sizeof(FIntVector));
		HashBytes(Hash, Chunk->Energy, sizeof(double) * CS3);
		HashBytes(Hash, Chunk->Mat, CS3);
		// Only chunks with walls add to the hash, so a world without walls hashes as it did before walls existed.
		if (Chunk->Walls.IsValid())
		{
			HashBytes(Hash, Chunk->Walls->Low, sizeof(Chunk->Walls->Low));
		}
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
		if (Machine.HasColdBand())  // so a world without cold bands hashes as it did before they existed
		{
			HashBytes(Hash, &Machine.TCold, sizeof(float));
			HashBytes(Hash, &Machine.TFreeze, sizeof(float));
			HashBytes(Hash, &Machine.TFreezeReset, sizeof(float));
			HashBytes(Hash, &Machine.FreezeCount, sizeof(int32));
			const uint8 StateByte = static_cast<uint8>(Machine.State);
			HashBytes(Hash, &StateByte, 1);
		}
	}
	for (int32 Index = 0; Index < WallTypes.Num(); ++Index)
	{
		HashBytes(Hash, &WallTypes[Index].Thickness, sizeof(double));
		HashBytes(Hash, &WallTypes[Index].Conductivity, sizeof(double));
	}
	HashBytes(Hash, &StepCount, sizeof(uint64));
	HashBytes(Hash, &EnergyFromMachines, sizeof(double));
	if (EnergyFromBodies != 0.0)  // so a world where no lot ever met a cell hashes as it did before
	{
		HashBytes(Hash, &EnergyFromBodies, sizeof(double));
	}
	HashBytes(Hash, &EnergyLostToAmbient, sizeof(double));
	if (Rooms.IsValid())
	{
		Rooms->Hash([&Hash](const void* Data, int64 NumBytes) { HashBytes(Hash, Data, NumBytes); });
	}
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

bool FAAHeatWorld::CopyChunk(const FIntVector& Chunk, TArrayView<float> OutKelvin) const
{
	if (OutKelvin.Num() != CellsPerChunk)
	{
		return false;
	}
	if (Rooms.IsValid())
	{
		Rooms->CopyChunk(Chunk, OutKelvin.GetData());
		return true;
	}
	const FChunk* Found = FindChunk(Chunk);
	for (int32 Cell = 0; Cell < CellsPerChunk; ++Cell)
	{
		OutKelvin[Cell] = Found ? Found->Cur[Cell] : Params.AmbientTemperature;
	}
	return true;
}

uint32 FAAHeatWorld::GetChunkRevision(const FIntVector& Chunk) const
{
	return Rooms.IsValid() ? Rooms->GetChunkRevision(Chunk) : RevisionBase + static_cast<uint32>(StepCount);
}

// ---------------------------------------------------------------------------------------------
// World: save and load
// ---------------------------------------------------------------------------------------------

bool FAAHeatWorld::Serialize(FArchive& Ar)
{
	const bool bLoading = Ar.IsLoading();
	if (!bLoading && Rooms.IsValid())
	{
		Rooms->Refresh();  // what a wall built or taken down since the last step let in or out is booked there
	}

	// Settings and materials
	FAAHeatParams P = Params;
	Ar << P.CellSize << P.AmbientTemperature << P.AmbientLossCoefficient << P.AmbientLossFaces << P.BuoyancyDiffusivity;
	Ar << P.bEnableSleeping << P.SleepThreshold << P.SleepAfterSteps << P.bParallel << P.bUseFastKernels;
	Ar << P.bRooms << P.TimeScale << P.AirConductivity << P.MixingSeconds << P.IndoorFilm << P.OutdoorFilm << P.FloorResistance << P.GroundResistance;
	Ar << P.DeepGroundTemperature << P.AmbientWakeThreshold << P.RevisionThreshold << P.OpeningDischarge << P.OpeningStrip << P.RoomExchange;

	FAAMaterialTable Table;
	int32 MaterialCount = NumMaterials;
	Ar << MaterialCount;
	if (bLoading && (Ar.IsError() || MaterialCount < 0 || MaterialCount > FAAMaterialTable::MaxMaterials))
	{
		Init(FAAMaterialTable(), FAAHeatParams());
		return false;
	}
	double TimeScale = Materials.TimeScale;
	Ar << TimeScale;
	if (bLoading && (Ar.IsError() || !AASim::TimeScaleIsUsable(TimeScale)))
	{
		Init(FAAMaterialTable(), FAAHeatParams());
		return false;
	}
	for (int32 Index = 0; Index < MaterialCount; ++Index)
	{
		FAAMaterial Material = bLoading ? FAAMaterial() : Materials[Index];
		Ar << Material.Name << Material.Density << Material.SpecificHeat << Material.Conductivity << Material.bIsSolid;
		Ar << Material.MeltingPoint << Material.LatentHeatFusion << Material.SolidSpecificHeat;
		if (bLoading && (Ar.IsError() || Table.Add(Material) < 0))
		{
			Init(FAAMaterialTable(), FAAHeatParams());
			return false;
		}
	}

	if (bLoading)
	{
		Table.TimeScale = TimeScale;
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

	Ar << StepCount << EnergyFromMachines << EnergyLostToAmbient << EnergyFromBodies;
	double FromBuilding = EnergyFromBuilding;
	Ar << FromBuilding << EnergyThroughOpenings << EnergyToGround;
	if (bLoading && (Ar.IsError() || !FMath::IsFinite(EnergyFromMachines) || !FMath::IsFinite(EnergyLostToAmbient) || !FMath::IsFinite(EnergyFromBodies) ||
		!FMath::IsFinite(FromBuilding) || !FMath::IsFinite(EnergyThroughOpenings) || !FMath::IsFinite(EnergyToGround)))
	{
		Init(FAAMaterialTable(), FAAHeatParams());
		return false;
	}

	// Wall types
	int32 WallTypeCount = WallTypes.Num();
	double WallScale = WallTypes.TimeScale;
	Ar << WallTypeCount << WallScale;
	if (bLoading && (Ar.IsError() || WallTypeCount < 0 || WallTypeCount > AALimits::MaxWallTypes || !AASim::TimeScaleIsUsable(WallScale) ||
		(WallTypeCount > 0 && NumMaterials == 0)))
	{
		Init(FAAMaterialTable(), FAAHeatParams());
		return false;
	}
	FAAWallTable LoadedWalls;
	LoadedWalls.TimeScale = WallScale;
	for (int32 Index = 0; Index < WallTypeCount; ++Index)
	{
		FAAWallType Type = bLoading ? FAAWallType() : WallTypes[Index];
		Ar << Type.Name << Type.Thickness << Type.Conductivity << Type.HeatCapacity << Type.Layers;
		if (bLoading && (Ar.IsError() || LoadedWalls.Add(Type) < 0))  // Add holds it to the rules of any wall type
		{
			Init(FAAMaterialTable(), FAAHeatParams());
			return false;
		}
	}
	if (bLoading)
	{
		WallTypes = LoadedWalls;
		RebuildWallDerived();
		if (Rooms.IsValid())
		{
			Rooms->UpdateCoefficients();
		}
	}

	// Chunks
	int32 ChunkCount = Chunks.Num();
	Ar << ChunkCount;
	if (bLoading)
	{
		if (Ar.IsError() || ChunkCount < 0 || ChunkCount > MaxChunksOnLoad || (ChunkCount > 0 && (NumMaterials == 0 || Rooms.IsValid())))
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
		Ar.Serialize(Chunk.Energy, sizeof(double) * CS3);
		Ar.Serialize(Chunk.Mat, CS3);
		Ar << Chunk.bAsleep << Chunk.QuietSteps << Chunk.bNeedSnapshot;
		const bool bHasReference = !Chunk.bAsleep && !Chunk.bNeedSnapshot;
		if (bHasReference)
		{
			Ar.Serialize(Chunk.Start, sizeof(float) * CS3);  // the sleep test continues from the same reference
		}
		// Walls on this chunk's cell faces, if it has any.
		bool bHasWalls = Chunk.Walls.IsValid();
		Ar << bHasWalls;
		if (bHasWalls)
		{
			if (bLoading)
			{
				Chunk.Walls = MakeUnique<FChunk::FWallFaces>();
			}
			Ar.Serialize(Chunk.Walls->Low, sizeof(Chunk.Walls->Low));
			if (bLoading)
			{
				// Every wall is of a known type, and a chunk that says it has walls has at least one.
				int32 Standing = 0;
				bool bKnown = !Ar.IsError();
				for (int32 Axis = 0; bKnown && Axis < 3; ++Axis)
				{
					for (int32 Cell = 0; Cell < CS3; ++Cell)
					{
						const uint8 Face = Chunk.Walls->Low[Axis][Cell];
						bKnown &= Face <= WallTypes.Num();
						Standing += Face != 0 ? 1 : 0;
					}
				}
				Chunk.Walls->Count = Standing;
				if (!bKnown || Standing == 0)
				{
					Init(FAAMaterialTable(), FAAHeatParams());
					return false;
				}
			}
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
				// cell holds less than nothing (0 K) or more than it does at the highest temperature.
				// Written so that NaN fails.
				const uint8 Material = Chunk.Mat[Cell];
				const double E = Chunk.Energy[Cell];
				bOk = Material < NumMaterials && E >= 0.0 && E <= EnergyAt(Material, AALimits::MaxLoadedTemperature) &&
					(!bHasReference || (Chunk.Start[Cell] >= 0.0f && Chunk.Start[Cell] <= AALimits::MaxLoadedTemperature));
				if (bOk)
				{
					Chunk.Cur[Cell] = TemperatureOf(Material, E);  // temperatures are derived, not saved
				}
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
		if (Ar.IsError() || MachineCount < 0 || MachineCount > (1 << 24) || !AASim::CountFitsInArchive(Ar, MachineCount, 90) ||  // a machine is 90 bytes in a save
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
		Ar << State << Machine.Speed << Machine.MeanTemperature << Machine.bEnabled << Machine.TripCount << Machine.WakeSpeed;
		Ar << Machine.TCold << Machine.TFreeze << Machine.TFreezeReset << Machine.HotFactor << Machine.ColdFactor << Machine.FreezeCount;
		uint8 Alive = Machine.bAlive ? 1 : 0;
		Ar << Alive << Machine.BodyTemperature;
		if (bLoading && Alive == 0 && !Ar.IsError())
		{
			// One that was removed: only its place is kept.
			Machine = FAAMachine();
			Machine.bAlive = false;
			Machine.bEnabled = false;
			++FreeMachines;
			continue;
		}
		if (bLoading)
		{
			// The same rules as AddMachine and SetMachineWatts, and what the sim itself keeps true.
			const bool bNumbersOk = MachineWattsAreUsable(Machine.WasteHeatWatts) && MachineThresholdIsUsable(Machine.TWarn) &&
				MachineThresholdIsUsable(Machine.TTrip) && MachineThresholdIsUsable(Machine.TReset) &&
				Machine.TWarn <= Machine.TTrip && Machine.TReset <= Machine.TTrip &&
				AALimits::InRange(Machine.Speed, 0.0, 1.0) && AALimits::InRange(Machine.WakeSpeed, 0.0, 1.0) &&
				AALimits::InRange(Machine.MeanTemperature, 0.0, AALimits::MaxLoadedTemperature) &&
				AALimits::InRange(Machine.BodyTemperature, 0.0, AALimits::MaxLoadedTemperature) && Alive == 1 &&
				Machine.TripCount >= 0 && Machine.FreezeCount >= 0 &&
				MachineThresholdIsUsable(Machine.TCold) && MachineThresholdIsUsable(Machine.TFreeze) && MachineThresholdIsUsable(Machine.TFreezeReset) &&
				Machine.TFreeze <= Machine.TCold && Machine.TFreeze <= Machine.TFreezeReset &&
				(Machine.HasColdBand() ? Machine.TFreezeReset < Machine.TTrip : (Machine.TFreeze == 0.0f && Machine.TFreezeReset == 0.0f && State != static_cast<uint8>(EAAMachineState::Frozen))) &&
				AALimits::InRange(Machine.HotFactor, 0.0, 1.0) && AALimits::InRange(Machine.ColdFactor, 0.0, 1.0);
			if (Ar.IsError() || State > static_cast<uint8>(EAAMachineState::Frozen) || Machine.Box.IsEmpty() || !bNumbersOk ||
				!BoxSpansAtMost(Machine.Box, MaxDeviceChunks))
			{
				Init(FAAMaterialTable(), FAAHeatParams());
				return false;
			}
			Machine.State = static_cast<EAAMachineState>(State);
			CollectMachineChunks(Machine);
		}
	}
	if (Rooms.IsValid() && !Rooms->Serialize(Ar))
	{
		if (bLoading)
		{
			Init(FAAMaterialTable(), FAAHeatParams());
		}
		return false;
	}
	EnergyFromBuilding = FromBuilding;  // putting it all up again was no building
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
	if (Rooms.IsValid())
	{
		return Rooms->GetLumpTemperature(Box);
	}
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
					const uint8 Material = Chunk.Mat[RowBase + X];
					const double CellCapacity = CellCapacityNow(Material, Chunk.Energy[RowBase + X]);
					Heat += CellCapacity * TemperatureOfExact(Material, Chunk.Energy[RowBase + X]);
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
	if (Rooms.IsValid())
	{
		return Rooms->AddHeatAsLump(Box, Joules);
	}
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
					const uint8 Material = Chunk.Mat[Cell];
					double CellJoules = CellCapacityNow(Material, Chunk.Energy[Cell]) * Change;
					if (PhaseFlags[Material])
					{
						// A cell that melts or freezes on the way has another heat capacity beyond that point:
						// it gets no more than takes its temperature Change kelvin from where it is.
						const double Energy = Chunk.Energy[Cell];
						const double Bound = PhaseEnergy(Material, PhaseTemperature(Material, Energy) + Change) - Energy;
						CellJoules = Change > 0.0 ? FMath::Min(CellJoules, FMath::Max(Bound, 0.0)) : FMath::Max(CellJoules, FMath::Min(Bound, 0.0));
					}
					Delivered += AddJoulesWithinLimits(Chunk.Energy[Cell], CellJoules, CellEnergyMax[Material], bLimited);
					Chunk.Cur[Cell] = TemperatureOf(Material, Chunk.Energy[Cell]);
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
	return !IsInitialized() || FMath::CeilToDouble(static_cast<double>(Dt) / GetMaxStableDt()) <= static_cast<double>(MaxSubsteps);
}
