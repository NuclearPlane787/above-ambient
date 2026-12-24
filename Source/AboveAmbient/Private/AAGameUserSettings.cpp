#include "AAGameUserSettings.h"

#include "AAGameSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

float UAAGameUserSettings::ChooseFrameRateLimit(const TCHAR* CommandLine, float UserLimit, float GameLimit)
{
	float Limit = UserLimit > 0.0f ? UserLimit : GameLimit;
	FParse::Value(CommandLine, TEXT("-AAFrameLimit="), Limit);
	return FMath::Max(Limit, 0.0f);
}

float UAAGameUserSettings::GetEffectiveFrameRateLimit()
{
	return ChooseFrameRateLimit(FCommandLine::Get(), FrameRateLimit, UAAGameSettings::Get().FrameRateLimit);
}
