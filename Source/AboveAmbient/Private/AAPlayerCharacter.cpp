#include "AAPlayerCharacter.h"

#include "AAGameSettings.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"

AAAPlayerCharacter::AAAPlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = false;

	// A person: 1.8 m tall, 0.7 m wide. Fits through the 1 x 2 m door opening.
	GetCapsuleComponent()->InitCapsuleSize(35.0f, 90.0f);

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.0f, 0.0f, 70.0f));  // eyes at 1.6 m
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(90.0f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	const UAAGameSettings& Settings = UAAGameSettings::Get();
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxWalkSpeed = Settings.WalkSpeed;
	Movement->JumpZVelocity = Settings.JumpSpeed;
	Movement->AirControl = 0.35f;
	Movement->BrakingDecelerationWalking = 2000.0f;
	Movement->MaxStepHeight = 45.0f;
	Movement->SetWalkableFloorAngle(50.0f);
	Movement->bOrientRotationToMovement = false;
}

void AAAPlayerCharacter::MoveInput(const FVector2D& Axis)
{
	if (Axis.IsNearlyZero())
	{
		return;
	}
	// Move on the ground plane, whatever the pitch of the view.
	const FRotator Yaw(0.0, Controller ? Controller->GetControlRotation().Yaw : GetActorRotation().Yaw, 0.0);
	const FRotationMatrix Matrix(Yaw);
	AddMovementInput(Matrix.GetUnitAxis(EAxis::X), static_cast<float>(Axis.Y));
	AddMovementInput(Matrix.GetUnitAxis(EAxis::Y), static_cast<float>(Axis.X));
}

void AAAPlayerCharacter::LookInput(const FVector2D& Axis)
{
	if (Controller == nullptr)
	{
		return;
	}
	// The control rotation is set directly, so the result does not depend on the project's legacy
	// input scale settings.
	const double Sensitivity = UAAGameSettings::Get().LookSensitivity;
	FRotator Rotation = Controller->GetControlRotation();
	Rotation.Yaw = FRotator::NormalizeAxis(Rotation.Yaw + Axis.X * Sensitivity);
	Rotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Rotation.Pitch) + Axis.Y * Sensitivity, -89.0, 89.0);
	Rotation.Roll = 0.0;
	Controller->SetControlRotation(Rotation);
}

void AAAPlayerCharacter::SetSprinting(bool bInSprinting)
{
	bSprinting = bInSprinting;
	const UAAGameSettings& Settings = UAAGameSettings::Get();
	GetCharacterMovement()->MaxWalkSpeed = bSprinting ? Settings.SprintSpeed : Settings.WalkSpeed;
}

void AAAPlayerCharacter::GetAim(FVector& OutStart, FVector& OutDirection) const
{
	OutStart = FirstPersonCamera->GetComponentLocation();
	OutDirection = (Controller ? Controller->GetControlRotation() : GetActorRotation()).Vector();
}
