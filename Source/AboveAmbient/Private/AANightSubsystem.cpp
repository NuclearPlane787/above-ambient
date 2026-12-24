#include "AANightSubsystem.h"

// STUB (lead, spec 004): no test and no orders yet. The B6 agent replaces this file.

bool UAANightSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
