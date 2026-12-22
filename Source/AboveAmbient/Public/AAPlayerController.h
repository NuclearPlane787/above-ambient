#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "AAPlayerController.generated.h"

class UAABuildToolComponent;
class UAAThermalVisorComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;
struct FKey;

/**
 * Owns all player input. The Enhanced Input actions and the key mapping are built in code, so
 * there are no input assets in Content/.
 *
 * Keys:
 *   W A S D      move            mouse        look
 *   Left Shift   sprint          Space        jump
 *   1 to 7       build menu: foundation, wall, wall with door, roof, stove, bloomery, remove
 *   Left mouse   place or remove R            rotate the piece
 *   Q            put the tool away
 *   E            open or close the door under the crosshair
 *   V            thermal visor on and off
 *   F6           save the placed pieces       F7   load them again
 */
UCLASS()
class ABOVEAMBIENT_API AAAPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AAAPlayerController();

	/** The key mapping, for tests: which keys reach which action. Built on first use. */
	const UInputMappingContext* GetMappingContext();

	UAABuildToolComponent* GetBuildTool() const { return BuildTool; }
	UAAThermalVisorComponent* GetVisor() const { return Visor; }

	/** F6: writes the placed pieces to the quick-save file. Returns false and says why in the notice if it fails. */
	bool QuickSave();
	/** F7: replaces the placed pieces with the quick-save file's. Returns false, changing nothing, if it cannot be read. */
	bool QuickLoad();

	/** A short message for the HUD ("Saved 17 pieces"), or empty once it is older than a few seconds. */
	FString GetNotice() const;
	void SetNotice(const FString& Text);

protected:
	virtual void BeginPlay() override;
	virtual void ReceivedPlayer() override;
	virtual void SetupInputComponent() override;

private:
	void BuildInputAssets();
	void ApplyMappingContext();
	UInputAction* MakeAction(const TCHAR* Name, bool bAxis2D);
	UInputAction* MakeKeyAction(const TCHAR* Name, const FKey& Key);

	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnSprintStarted(const FInputActionValue& Value);
	void OnSprintCompleted(const FInputActionValue& Value);
	void OnJumpStarted(const FInputActionValue& Value);
	void OnJumpCompleted(const FInputActionValue& Value);
	void OnBuildSlot(int32 Slot);
	void OnRotate(const FInputActionValue& Value);
	void OnPrimary(const FInputActionValue& Value);
	void OnPutAway(const FInputActionValue& Value);
	void OnInteract(const FInputActionValue& Value);
	void OnVisor(const FInputActionValue& Value);
	void OnQuickSave(const FInputActionValue& Value);
	void OnQuickLoad(const FInputActionValue& Value);

	FString Notice;
	double NoticeRealSeconds = 0.0;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UAABuildToolComponent> BuildTool;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UAAThermalVisorComponent> Visor;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction;

	/** IA_Build1 to IA_Build7, in slot order. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> BuildSlotActions;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> RotateAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PrimaryAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PutAwayAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> VisorAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> QuickSaveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> QuickLoadAction;
};
