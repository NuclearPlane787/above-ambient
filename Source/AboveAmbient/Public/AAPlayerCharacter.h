#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AAPlayerCharacter.generated.h"

class UCameraComponent;

/**
 * The first-person player: a capsule with a camera at eye height. No body mesh (gray box).
 * Input arrives through AAAPlayerController, which calls the functions below.
 * There is no fall damage: nothing in the game damages the player yet.
 */
UCLASS()
class ABOVEAMBIENT_API AAAPlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AAAPlayerCharacter();

	/** X is right (+) / left (-), Y is forward (+) / back (-), each in -1..1. Call every frame while held. */
	void MoveInput(const FVector2D& Axis);

	/** X turns right (+), Y looks up (+), in mouse units. */
	void LookInput(const FVector2D& Axis);

	void SetSprinting(bool bInSprinting);
	bool IsSprinting() const { return bSprinting; }

	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }

	/** Where the player looks from, and the direction. Works with or without a controller. */
	void GetAim(FVector& OutStart, FVector& OutDirection) const;

private:
	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	bool bSprinting = false;
};
