#include "AASimWorld.h"

#include "AASimArchive.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#include <cmath>

bool FAASimWorld::Step(float Dt)
{
	if (!(Dt > 0.0f) || Dt > AALimits::MaxStepSeconds)  // also refuses NaN
	{
		return false;
	}

	// A tick too long for the heat solver is refused as a whole, so the parts never get out of step.
	if (!Heat.CanStep(Dt))
	{
		return false;
	}

	Fluids.Step(Dt);
	StepExchangers(static_cast<double>(Dt));
	Heat.Step(Dt);
	Processes.Step(Dt, Heat);
	Belts.Step(Dt);
	Belts.ExchangeHeat(Dt, Heat);

	++TickCount;
	SimTimeSeconds += static_cast<double>(Dt);
	return true;
}

void FAASimWorld::Reset()
{
	Heat.Init(FAAMaterialTable(), FAAHeatParams());
	Fluids.Init(FAAFluidTable());
	Belts.Init();
	Processes.Reset();
	Exchangers.Reset();
	EnergyRadiated = 0.0;
	TickCount = 0;
	SimTimeSeconds = 0.0;
}

int32 FAASimWorld::AddHeatExchanger(int32 FluidSegment, const FAACellBox& Box, double U, double Area)
{
	if (!Fluids.IsSegment(FluidSegment) || Box.IsEmpty() || !Heat.IsInitialized() ||
		!FAAHeatWorld::BoxSpansAtMost(Box, FAAHeatWorld::MaxDeviceChunks) ||
		!AALimits::InRange(U, 0.0, AALimits::MaxHeatTransferCoefficient) || !AALimits::InRange(Area, 0.0, AALimits::MaxExchangerArea))
	{
		return -1;
	}
	Heat.EnsureChunks(Box);
	FAAHeatExchanger Exchanger;
	Exchanger.bAlive = true;
	Exchanger.Kind = EAAExchangerKind::Cells;
	Exchanger.Segment = FluidSegment;
	Exchanger.Box = Box;
	Exchanger.U = U;
	Exchanger.Area = Area;
	return Exchangers.Add(Exchanger);
}

int32 FAASimWorld::AddRadiator(int32 FluidSegment, double U, double Area)
{
	if (!Fluids.IsSegment(FluidSegment) || !AALimits::InRange(U, 0.0, AALimits::MaxHeatTransferCoefficient) || !AALimits::InRange(Area, 0.0, AALimits::MaxExchangerArea))
	{
		return -1;
	}
	FAAHeatExchanger Exchanger;
	Exchanger.bAlive = true;
	Exchanger.Kind = EAAExchangerKind::OutsideAir;
	Exchanger.Segment = FluidSegment;
	Exchanger.U = U;
	Exchanger.Area = Area;
	return Exchangers.Add(Exchanger);
}

void FAASimWorld::RemoveExchanger(int32 Index)
{
	if (Exchangers.IsValidIndex(Index))
	{
		Exchangers[Index].bAlive = false;
		Exchangers[Index].Watts = 0.0;
	}
}

void FAASimWorld::StepExchangers(double Dt)
{
	// Q = U A (T_other - T_fluid), integrated exactly over the step for the two heat capacities
	// involved, so even a very large U A only brings the two sides to a common temperature and
	// never past it. For a small U A x dt this is the plain Q x dt.
	for (FAAHeatExchanger& Exchanger : Exchangers)
	{
		Exchanger.Watts = 0.0;
		if (!Exchanger.bAlive || !Fluids.IsSegment(Exchanger.Segment))
		{
			continue;
		}
		const double FluidCapacity = Fluids.GetSegmentHeatCapacity(Exchanger.Segment);  // J/K
		const double Conductance = Exchanger.U * Exchanger.Area;                         // W/K
		if (!(FluidCapacity > 0.0) || !(Conductance > 0.0))
		{
			continue;
		}
		const double FluidTemperature = Fluids.GetSegment(Exchanger.Segment).Temperature;
		double IntoFluid = 0.0;  // joules

		if (Exchanger.Kind == EAAExchangerKind::Cells)
		{
			if (!Heat.IsInitialized())
			{
				continue;
			}
			const double CellCapacity = Heat.GetHeatCapacity(Exchanger.Box);
			if (!(CellCapacity > 0.0))
			{
				continue;
			}
			// The box is one lump to the exchanger: one temperature (weighted by heat capacity), and
			// every cell changes by the same amount. With a plain mean and equal joules per cell, a
			// light cell beside a heavy one would be thrown far past the fluid temperature.
			const double Difference = Heat.GetLumpTemperature(Exchanger.Box) - FluidTemperature;
			const double Shared = CellCapacity * FluidCapacity / (CellCapacity + FluidCapacity);
			const double Wanted = Difference * Shared * -std::expm1(-Conductance * Dt / Shared);
			if (Wanted != 0.0)
			{
				// The fluid gets exactly what the cells gave up (float cells cannot always give
				// the exact amount asked for), so no heat is made or lost between the two systems.
				IntoFluid = -Heat.DepositLump(Exchanger.Box, -Wanted);
			}
		}
		else
		{
			const double Difference = static_cast<double>(Heat.GetParams().AmbientTemperature) - FluidTemperature;
			IntoFluid = Difference * FluidCapacity * -std::expm1(-Conductance * Dt / FluidCapacity);
		}

		if (IntoFluid != 0.0)
		{
			// The fluid says what it really took (it stops at 0 K and at the highest temperature).
			IntoFluid = Fluids.ApplySegmentHeat(Exchanger.Segment, IntoFluid);
			if (Exchanger.Kind == EAAExchangerKind::OutsideAir)
			{
				EnergyRadiated -= IntoFluid;
			}
		}
		Exchanger.Watts = IntoFluid / Dt;
		Exchanger.TotalJoules += IntoFluid;
	}
}

bool FAASimWorld::SetComponentTable(const FAAComponentTable& Components)
{
	const int32 Count = Components.Num();
	const int32 OldBelts = Belts.GetComponentCount();
	if (!Belts.SetComponentCount(Count))
	{
		return false;
	}
	if (!Fluids.SetComponentCount(Count))
	{
		Belts.SetComponentCount(OldBelts);  // both or neither
		return false;
	}
	return true;
}

uint64 FAASimWorld::ComputeStateHash() const
{
	uint64 Hash = 14695981039346656037ull;
	const auto Mix = [&Hash](const void* Data, int32 NumBytes)
	{
		const uint8* Bytes = static_cast<const uint8*>(Data);
		for (int32 Index = 0; Index < NumBytes; ++Index)
		{
			Hash ^= Bytes[Index];
			Hash *= 1099511628211ull;
		}
	};
	const uint64 HeatHash = Heat.ComputeStateHash();
	const uint64 FluidHash = Fluids.ComputeStateHash();
	const uint64 BeltHash = Belts.ComputeStateHash();
	Mix(&HeatHash, sizeof(uint64));
	Mix(&FluidHash, sizeof(uint64));
	Mix(&BeltHash, sizeof(uint64));
	if (Processes.IsInitialized())  // so a world without process machines hashes as it did before they existed
	{
		const uint64 ProcessHash = Processes.ComputeStateHash();
		Mix(&ProcessHash, sizeof(uint64));
	}
	for (const FAAHeatExchanger& Exchanger : Exchangers)
	{
		const uint8 Flags = (Exchanger.bAlive ? 1 : 0) | (static_cast<uint8>(Exchanger.Kind) << 1);
		Mix(&Flags, 1);
		// What it is: which pipe, which cells, how strong. And what it did.
		Mix(&Exchanger.Segment, sizeof(int32));
		Mix(&Exchanger.Box.Min, sizeof(FIntVector));
		Mix(&Exchanger.Box.Max, sizeof(FIntVector));
		Mix(&Exchanger.U, sizeof(double));
		Mix(&Exchanger.Area, sizeof(double));
		Mix(&Exchanger.Watts, sizeof(double));
		Mix(&Exchanger.TotalJoules, sizeof(double));
	}
	Mix(&EnergyRadiated, sizeof(double));
	Mix(&TickCount, sizeof(uint64));
	Mix(&SimTimeSeconds, sizeof(double));
	return Hash;
}

// ---------------------------------------------------------------------------------------------
// Save and load
//
// Layout of a save, all little-endian:
//   4 bytes   "AASW"
//   uint32    version (SaveVersion)
//   uint64    length of the body in bytes
//   body      world counters, heat world, fluid system, exchangers, belts, process machines and stores
//   uint64    FNV-1a hash of the body
// ---------------------------------------------------------------------------------------------

namespace
{
	const uint8 SaveMagic[4] = { 'A', 'A', 'S', 'W' };
	constexpr int32 SaveHeaderBytes = 4 + sizeof(uint32) + sizeof(uint64);

	uint64 HashBody(const uint8* Data, int64 NumBytes)
	{
		uint64 Hash = 14695981039346656037ull;
		for (int64 Index = 0; Index < NumBytes; ++Index)
		{
			Hash ^= Data[Index];
			Hash *= 1099511628211ull;
		}
		return Hash;
	}
}

bool FAASimWorld::SerializeBody(FArchive& Ar)
{
	Ar << TickCount << SimTimeSeconds << EnergyRadiated;
	if (Ar.IsLoading() && (Ar.IsError() || !(SimTimeSeconds >= 0.0) || !FMath::IsFinite(SimTimeSeconds) || !FMath::IsFinite(EnergyRadiated)))
	{
		return false;
	}
	if (!Heat.Serialize(Ar) || !Fluids.Serialize(Ar))
	{
		return false;
	}

	int32 ExchangerCount = Exchangers.Num();
	Ar << ExchangerCount;
	if (Ar.IsLoading())
	{
		if (Ar.IsError() || ExchangerCount < 0 || ExchangerCount > (1 << 24) || !AASim::CountFitsInArchive(Ar, ExchangerCount, 64))
		{
			return false;
		}
		Exchangers.SetNum(ExchangerCount);
	}
	for (FAAHeatExchanger& Exchanger : Exchangers)
	{
		uint8 Kind = static_cast<uint8>(Exchanger.Kind);
		Ar << Exchanger.bAlive << Kind << Exchanger.Segment << Exchanger.Box.Min << Exchanger.Box.Max;
		Ar << Exchanger.U << Exchanger.Area << Exchanger.Watts << Exchanger.TotalJoules;
		if (Ar.IsLoading())
		{
			// The rules of AddHeatExchanger and AddRadiator. (The pipe may be gone: the exchanger then rests.)
			const bool bNumbersOk = AALimits::InRange(Exchanger.U, 0.0, AALimits::MaxHeatTransferCoefficient) &&
				AALimits::InRange(Exchanger.Area, 0.0, AALimits::MaxExchangerArea) &&
				(Kind != static_cast<uint8>(EAAExchangerKind::Cells) || !Exchanger.Box.IsEmpty()) &&
				FMath::IsFinite(Exchanger.Watts) && FMath::IsFinite(Exchanger.TotalJoules);
			if (Ar.IsError() || Kind > static_cast<uint8>(EAAExchangerKind::OutsideAir) || !bNumbersOk ||
				!FAAHeatWorld::BoxSpansAtMost(Exchanger.Box, FAAHeatWorld::MaxDeviceChunks))
			{
				return false;
			}
			Exchanger.Kind = static_cast<EAAExchangerKind>(Kind);
		}
	}

	if (!Belts.Serialize(Ar) || !Processes.Serialize(Ar, Heat.NumMachines()) || Ar.IsError())
	{
		return false;
	}
	// A process machine stands on a machine of the heat world that is there.
	for (int32 Index = 0; Index < Processes.NumMachines(); ++Index)
	{
		if (Processes.IsMachine(Index) && !Heat.GetMachine(Processes.GetMachine(Index).HeatMachine).bAlive)
		{
			return false;
		}
	}
	return true;
}

bool FAASimWorld::Save(TArray<uint8>& OutBytes)
{
	TArray<uint8> Body;
	FMemoryWriter Writer(Body);
	if (!SerializeBody(Writer) || Writer.IsError())
	{
		OutBytes.Reset();
		return false;
	}

	OutBytes.Reset(SaveHeaderBytes + Body.Num() + sizeof(uint64));
	FMemoryWriter Out(OutBytes);
	Out.Serialize(const_cast<uint8*>(SaveMagic), sizeof(SaveMagic));
	uint32 Version = SaveVersion;
	uint64 Length = static_cast<uint64>(Body.Num());
	uint64 Hash = HashBody(Body.GetData(), Body.Num());
	Out << Version << Length;
	Out.Serialize(Body.GetData(), Body.Num());
	Out << Hash;
	return !Out.IsError();
}

bool FAASimWorld::Load(const TArray<uint8>& Bytes, FString& OutError)
{
	Reset();
	OutError.Reset();

	if (Bytes.Num() < SaveHeaderBytes || FMemory::Memcmp(Bytes.GetData(), SaveMagic, sizeof(SaveMagic)) != 0)
	{
		OutError = TEXT("not an Above Ambient sim save");
		return false;
	}
	FMemoryReader Header(Bytes);
	Header.Seek(sizeof(SaveMagic));
	uint32 Version = 0;
	uint64 Length = 0;
	Header << Version << Length;
	if (Version != SaveVersion)
	{
		OutError = FString::Printf(TEXT("save version %u is not supported (this build reads version %u)"), Version, SaveVersion);
		return false;
	}
	const uint64 Expected = static_cast<uint64>(SaveHeaderBytes) + Length + sizeof(uint64);
	if (Length > static_cast<uint64>(MAX_int32) || static_cast<uint64>(Bytes.Num()) != Expected)
	{
		OutError = TEXT("the save is cut short or has extra bytes");
		return false;
	}
	const uint8* Body = Bytes.GetData() + SaveHeaderBytes;
	uint64 StoredHash = 0;
	FMemory::Memcpy(&StoredHash, Body + Length, sizeof(uint64));
	if (StoredHash != HashBody(Body, static_cast<int64>(Length)))
	{
		OutError = TEXT("the save is damaged (checksum mismatch)");
		return false;
	}

	TArray<uint8> BodyCopy(Body, static_cast<int32>(Length));
	FMemoryReader Reader(BodyCopy);
	Reader.ArMaxSerializeSize = static_cast<int64>(Length);  // no string inside can claim to be longer than the save
	if (!SerializeBody(Reader) || Reader.IsError() || Reader.Tell() != static_cast<int64>(Length))
	{
		Reset();
		OutError = TEXT("the save's contents do not make sense");
		return false;
	}
	return true;
}

bool FAASimWorld::SaveToFile(const FString& Path, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!Save(Bytes))
	{
		OutError = TEXT("could not serialize the world");
		return false;
	}
	if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
	{
		OutError = FString::Printf(TEXT("cannot write %s"), *Path);
		return false;
	}
	return true;
}

bool FAASimWorld::LoadFromFile(const FString& Path, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!IFileManager::Get().FileExists(*Path) || !FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		Reset();
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	return Load(Bytes, OutError);
}
