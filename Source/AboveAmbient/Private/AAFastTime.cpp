#include "AAFastTime.h"

#include "AATimeOfDaySubsystem.h"
#include "Engine/World.h"

// STUB (lead, spec 004): speeds time up while held, and never lets go by itself. The B5 agent replaces this file.

void UAAFastTimeComponent::SetHeld(bool bInHeld)
{
	bFast = bInHeld;
	if (UAATimeOfDaySubsystem* Clock = GetWorld() ? GetWorld()->GetSubsystem<UAATimeOfDaySubsystem>() : nullptr)
	{
		Clock->SetGameSpeed(bFast ? FastSpeed : 1.0);
	}
}
