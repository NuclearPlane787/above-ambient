#include "AAGameUserSettings.h"

#include "AAGameSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	// Play sessions with the limit on (two players in one editor are two), and the editor's own value.
	int32 GLimitedPlaySessions = 0;
	float GEditorFrameRateLimit = 0.0f;
}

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

bool UAAPlayInEditorFrameLimit::ShouldCreateSubsystem(UObject* Outer) const
{
	return GIsEditor && Super::ShouldCreateSubsystem(Outer);
}

void UAAPlayInEditorFrameLimit::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const FWorldContext* Context = GetGameInstance()->GetWorldContext();
	UAAGameUserSettings* Settings = GEngine ? Cast<UAAGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
	if (Context == nullptr || Context->WorldType != EWorldType::PIE || Settings == nullptr)
	{
		return;
	}
	if (GLimitedPlaySessions++ == 0)
	{
		GEditorFrameRateLimit = GEngine->GetMaxFPS();
		GEngine->SetMaxFPS(Settings->GetEffectiveFrameRateLimit());
	}
	bCounted = true;
}

void UAAPlayInEditorFrameLimit::Deinitialize()
{
	if (bCounted && --GLimitedPlaySessions == 0 && GEngine)
	{
		GEngine->SetMaxFPS(GEditorFrameRateLimit);
	}
	bCounted = false;
	Super::Deinitialize();
}
