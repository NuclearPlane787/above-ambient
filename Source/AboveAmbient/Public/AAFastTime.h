#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AAFastTime.generated.h"

/**
 * F, held: time runs up to 8 times as fast (spec 004, B5). It lets go by itself when a machine stops,
 * and F must then be let go and pressed again.
 */
UCLASS()
class ABOVEAMBIENT_API UAAFastTimeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	static constexpr double FastSpeed = 8.0;

	/** The key goes down, or comes up. */
	void SetHeld(bool bInHeld);
	bool IsFast() const { return bFast; }

private:
	bool bFast = false;
};
