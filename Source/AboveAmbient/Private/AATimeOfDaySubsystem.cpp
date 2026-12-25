#include "AATimeOfDaySubsystem.h"

#include "AAGameSettings.h"
#include "AASaveSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	const FName ClockSectionName(TEXT("clock"));
	constexpr int32 ClockSectionOrder = 30;

	double WrapHours(double InHours)
	{
		double Wrapped = FMath::Fmod(InHours, 24.0);
		return Wrapped < 0.0 ? Wrapped + 24.0 : Wrapped;
	}

	/** Hours from A forward to B on the 24 h dial, 0 to 24. */
	double HoursForward(double A, double B)
	{
		return WrapHours(B - A);
	}
}

bool UAATimeOfDaySubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAATimeOfDaySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Hours = WrapHours(UAAGameSettings::Get().StartHour);
	Day = 0;
	GameSpeed = 1.0;
	bDrivenBySim = false;
	SecondsSinceStep = 0.0;

	// Harness switches (capture.ps1 -GameArgs): -AAHour=22.5 starts at that hour, -AAGameSpeed=10 sets the speed.
	double Value = 0.0;
	if (FParse::Value(FCommandLine::Get(), TEXT("AAHour="), Value))
	{
		SetHours(Value);
	}
	if (FParse::Value(FCommandLine::Get(), TEXT("AAGameSpeed="), Value))
	{
		SetGameSpeed(Value);
	}

	if (UAASaveSubsystem* Saves = Collection.InitializeDependency<UAASaveSubsystem>())
	{
		// The game speed is not saved: it is what the player holds a key for.
		FAASaveSection Section;
		Section.Name = ClockSectionName;
		Section.Order = ClockSectionOrder;
		Section.Save = [this]()
		{
			const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
			Out->SetNumberField(TEXT("day"), Day);
			Out->SetNumberField(TEXT("hours"), Hours);
			return Out;
		};
		auto Read = [](const FJsonObject& Saved, int32& OutDay, double& OutHours)
		{
			return AASaved::ReadWhole(Saved, TEXT("day"), 0, 1000000, OutDay) && AASaved::ReadNumber(Saved, TEXT("hours"), 0.0, 24.0, OutHours) && OutHours < 24.0;
		};
		Section.Check = [Read](const FJsonObject& Saved, FString& OutError, FText&)
		{
			int32 SavedDay = 0;
			double SavedHours = 0.0;
			OutError = TEXT("there is no usable day and hour");
			return Read(Saved, SavedDay, SavedHours);
		};
		Section.Load = [this, Read](const FJsonObject& Saved) { Read(Saved, Day, Hours); };
		Saves->AddSection(Section);
	}
}

void UAATimeOfDaySubsystem::Deinitialize()
{
	if (UAASaveSubsystem* Saves = GetWorld() ? GetWorld()->GetSubsystem<UAASaveSubsystem>() : nullptr)
	{
		Saves->RemoveSection(ClockSectionName);
	}
	Super::Deinitialize();
}

TStatId UAATimeOfDaySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAATimeOfDaySubsystem, STATGROUP_Tickables);
}

void UAATimeOfDaySubsystem::Tick(float DeltaTime)
{
	if (!bDrivenBySim)
	{
		AdvanceRealSeconds(DeltaTime);
	}
}

void UAATimeOfDaySubsystem::SetDrivenBySim(bool bDriven)
{
	bDrivenBySim = bDriven;
	SecondsSinceStep = 0.0;
}

double UAATimeOfDaySubsystem::GetDrawnHours() const
{
	return WrapHours(Hours + SecondsSinceStep * ClockSecondsPerSimSecond() / 3600.0);
}

void UAATimeOfDaySubsystem::SetHours(double InHours)
{
	if (FMath::IsFinite(InHours))
	{
		Hours = WrapHours(InHours);
	}
}

void UAATimeOfDaySubsystem::SetGameSpeed(double InSpeed)
{
	if (FMath::IsFinite(InSpeed))
	{
		GameSpeed = FMath::Clamp(InSpeed, 0.0, 1000.0);
	}
}

double UAATimeOfDaySubsystem::ClockSecondsPerSimSecond()
{
	const double DayRealSeconds = FMath::Max(1.0, static_cast<double>(UAAGameSettings::Get().DayLengthMinutes) * 60.0);
	return 86400.0 / DayRealSeconds;
}

void UAATimeOfDaySubsystem::AdvanceRealSeconds(double RealSeconds)
{
	AdvanceGameSeconds(RealSeconds * GameSpeed);
}

void UAATimeOfDaySubsystem::AdvanceGameSeconds(double GameSeconds)
{
	if (!FMath::IsFinite(GameSeconds) || GameSeconds <= 0.0)
	{
		return;
	}
	const double Total = Hours + GameSeconds * ClockSecondsPerSimSecond() / 3600.0;
	Day += FMath::FloorToInt32(Total / 24.0);
	Hours = WrapHours(Total);
}

double UAATimeOfDaySubsystem::AmbientCelsiusAt(double InHours)
{
	// PLACEHOLDER curve: a half cosine up from the low to the high, and a half cosine back down.
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	const double Low = Settings.AmbientLowCelsius;
	const double High = Settings.AmbientHighCelsius;
	const double LowHour = WrapHours(Settings.AmbientLowHour);
	const double HighHour = WrapHours(Settings.AmbientHighHour);
	const double H = WrapHours(InHours);

	const double Warming = HoursForward(LowHour, HighHour);  // hours from the low to the high
	const double SinceLow = HoursForward(LowHour, H);
	if (Warming <= 0.0 || Warming >= 24.0)
	{
		return (Low + High) * 0.5;
	}
	if (SinceLow <= Warming)
	{
		const double T = SinceLow / Warming;
		return Low + (High - Low) * 0.5 * (1.0 - FMath::Cos(PI * T));
	}
	const double T = (SinceLow - Warming) / (24.0 - Warming);
	return High + (Low - High) * 0.5 * (1.0 - FMath::Cos(PI * T));
}

double UAATimeOfDaySubsystem::SunElevationAt(double InHours)
{
	// PLACEHOLDER path: a cosine arc between sunrise and sunset, and a mirrored one below the
	// horizon through the night.
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	const double Rise = WrapHours(Settings.SunriseHour);
	const double DayLength = FMath::Clamp(HoursForward(Rise, WrapHours(Settings.SunsetHour)), 1.0, 23.0);
	const double SinceRise = HoursForward(Rise, WrapHours(InHours));
	if (SinceRise <= DayLength)
	{
		return Settings.SunNoonElevation * FMath::Sin(PI * SinceRise / DayLength);
	}
	const double NightDepth = 40.0;  // degrees below the horizon at midnight
	return -NightDepth * FMath::Sin(PI * (SinceRise - DayLength) / (24.0 - DayLength));
}

FVector UAATimeOfDaySubsystem::SunDirectionAt(double InHours)
{
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	const double Rise = WrapHours(Settings.SunriseHour);
	const double DayLength = FMath::Clamp(HoursForward(Rise, WrapHours(Settings.SunsetHour)), 1.0, 23.0);
	const double Noon = Rise + DayLength * 0.5;

	// The compass direction goes round once a day: east (+X) six hours before noon, south (-Y) at
	// noon, west (-X) six hours after.
	const double Phi = 2.0 * PI * (WrapHours(InHours) - Noon) / 24.0;
	const double Elevation = FMath::DegreesToRadians(SunElevationAt(InHours));
	const double Horizontal = FMath::Cos(Elevation);
	return FVector(-FMath::Sin(Phi) * Horizontal, -FMath::Cos(Phi) * Horizontal, FMath::Sin(Elevation));
}
