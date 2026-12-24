#pragma once

#include "CoreMinimal.h"
#include "AAHudWindow.h"
#include "GameFramework/PlayerController.h"
#include "AAPlayerController.generated.h"

class UAABuildToolComponent;
class UAAFastTimeComponent;
class UAAThermalVisorComponent;
class UInputAction;
class UInputMappingContext;
class FJsonObject;
struct FAAPiece;
struct FInputActionValue;
struct FKey;
enum class EAAPieceType : uint8;

/**
 * Owns all player input. The Enhanced Input actions and the key mapping are built in code, so
 * there are no input assets in Content/.
 *
 * Keys:
 *   W A S D      move            mouse        look
 *   Left Shift   sprint          Space        jump
 *   1 to 7       take foundation, wall, wall with door, roof, stove, bloomery, or remove
 *   8 9 0 Z X C T G   the other pieces, by the keys of the build menu's tiles
 *   B            build menu, with every piece and machine
 *   Left mouse   place or remove R            rotate the piece
 *   Q            put the tool away, or close a window
 *   E            open or shut the door or vent under the crosshair; look at a machine, a store or the board
 *   F (hold)     time runs faster
 *   Escape       close a window
 *   V            thermal visor on and off
 *   F6           save the game               F7   load it again
 *   H            the list of all keys        F3   frame and sim times, for developers
 *
 * While a window is open the mouse moves its cursor, and keys go to the window first.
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
	UAAFastTimeComponent* GetFastTime() const { return FastTime; }

	/** The windows over the game and their cursor. */
	FAAWindows& GetWindows() { return Windows; }
	/** B: opens the build menu, or closes it. */
	void ToggleBuildMenu();
	/** E: does what the thing under the crosshair is for, or closes the window that is open. False if there is nothing to do. */
	bool Interact();
	/** The piece that E would use now: a machine, a store, the board, a door or a vent within reach. Null if there is none. */
	const FAAPiece* PickForUse() const;
	/** The open door in whose doorway he stands. E can't shut it: the leaf would go through him. Null if he stands in none. */
	const FAAPiece* GetDoorwayStoodIn() const;
	/** H: opens the list of all keys, or closes it. */
	void ToggleKeyList();

	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

	/** F6: writes the whole game to the quick-save file. Returns false and says why in the notice if it fails. */
	bool QuickSave();
	/** F7: puts the saved game in place of the present one. Returns false, changing nothing, if there is none or it is damaged. */
	bool QuickLoad();

	/** A short message for the HUD ("Game saved"), or empty once there has been time to read it. */
	FString GetNotice() const;
	void SetNotice(const FString& Text);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void ReceivedPlayer() override;
	virtual void SetupInputComponent() override;

private:
	/** The section "player" of a saved game: where the player stands and looks. */
	void AddSaveSection();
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
	void OnBuildPiece(EAAPieceType Type);
	void OnRotate(const FInputActionValue& Value);
	void OnPrimary(const FInputActionValue& Value);
	void OnPutAway(const FInputActionValue& Value);
	void OnInteract(const FInputActionValue& Value);
	void OnVisor(const FInputActionValue& Value);
	void OnBuildMenu(const FInputActionValue& Value);
	void OnKeyList(const FInputActionValue& Value);
	void OnDeveloperBox(const FInputActionValue& Value);
	void OnFastStarted(const FInputActionValue& Value);
	void OnFastCompleted(const FInputActionValue& Value);
	void OnQuickSave(const FInputActionValue& Value);
	void OnQuickLoad(const FInputActionValue& Value);

	FString Notice;
	double NoticeUntil = 0.0;  // the world's time in seconds
	FAAWindows Windows;
	/** Keys that a window has taken and that are still held down. */
	TArray<FKey, TInlineAllocator<4>> KeysOfWindows;
	/** The world's time from which on a click is for the piece in the hand again. */
	double NextClickAt = 0.0;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UAABuildToolComponent> BuildTool;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UAAThermalVisorComponent> Visor;

	UPROPERTY(VisibleAnywhere, Category = "Above Ambient")
	TObjectPtr<UAAFastTimeComponent> FastTime;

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

	/** The other keys on the tiles of the build menu, and what each of them takes into the hand. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> BuildPieceActions;
	TArray<EAAPieceType> BuildPieceTypes;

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
	TObjectPtr<UInputAction> BuildMenuAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> KeyListAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DeveloperBoxAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FastAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> QuickSaveAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> QuickLoadAction;
};
