#include "AASimWorld.h"

void FAASimWorld::Step(float Dt)
{
	if (!FMath::IsFinite(Dt) || Dt <= 0.0f)
	{
		return;
	}

	++TickCount;
	SimTimeSeconds += static_cast<double>(Dt);
}

void FAASimWorld::Reset()
{
	TickCount = 0;
	SimTimeSeconds = 0.0;
}
