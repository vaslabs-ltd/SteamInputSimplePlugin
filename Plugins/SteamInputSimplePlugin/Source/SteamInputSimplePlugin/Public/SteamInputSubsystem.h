// Copyright Vaslabs LTD 2025 All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"
#include "Containers/Ticker.h"
#include "Templates/PimplPtr.h"
#include "InputCoreTypes.h"
#include "SteamInputTypes.h"
#include "SteamInputSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSteamInputControllerConnected, const FSteamControllerInfo&, Controller);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSteamInputControllerDisconnected, const FSteamControllerInfo&, Controller);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSteamInputOverlayActivated, bool, bActive);

/**
 * Keeps Steam Input alive for the whole session, pumps Steam callbacks every frame and
 * broadcasts controller connect/disconnect and overlay events.
 *
 * Pads with an action-based Steam configuration (an action manifest, see USteamInputActionSettings) are read through
 * the Steam Input API and sent to the game as Xbox key events under a ControllerId of their own; every other pad
 * reaches the game through UE's normal XInput/SDL path as Steam's emulated gamepad. Either way "gamepad index" below
 * is that ControllerId. This subsystem tells you what the real controller behind each index is, and drives the
 * extras (rumble, lightbar, DualSense adaptive triggers).
 *
 * Everything is a safe no-op when Steam is not running.
 */
UCLASS()
class STEAMINPUTSIMPLEPLUGIN_API USteamInputSubsystem : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	USteamInputSubsystem();
	virtual ~USteamInputSubsystem() override;

	/** Convenience accessor; null when GEngine is not up yet. */
	static USteamInputSubsystem* Get();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** True when Steam is running and Steam Input initialised. */
	UFUNCTION(BlueprintPure, Category = "Simple Steam Input")
	bool IsSteamInputAvailable() const { return bSteamInputReady; }

	/** Every controller Steam Input sees: its type, Steam handle and gamepad index. Empty without Steam. */
	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input")
	TArray<FSteamControllerInfo> GetConnectedControllers() const;

	/**
	 * Type of the real controller behind an emulated gamepad index (the XInput slot on Windows,
	 * which matches UE's gamepad ControllerId). Unknown if there is none or Steam is not running.
	 */
	UFUNCTION(BlueprintPure, Category = "Simple Steam Input")
	ESteamControllerType GetControllerTypeForGamepadIndex(int32 GamepadIndex) const;

	/** The gamepad index (ControllerId) of the pad with a Steam handle, -1 when it has none. */
	UFUNCTION(BlueprintPure, Category = "Simple Steam Input")
	int32 GetGamepadIndexForHandle(int64 Handle) const;

	/** Steam's handle for the pad at an emulated gamepad index, 0 when there is none (yet) or Steam is not running. */
	UFUNCTION(BlueprintPure, Category = "Simple Steam Input")
	int64 GetHandleForGamepadIndex(int32 GamepadIndex) const { return static_cast<int64>(HandleForGamepadIndex(GamepadIndex)); }

	/**
	 * Switch pads: true when Steam maps the face buttons by label (Xbox A = the button labelled A), false when by
	 * position (Xbox A = the bottom button, labelled B). True for other pads and without Steam.
	 */
	UFUNCTION(BlueprintPure, Category = "Simple Steam Input")
	bool UsesNintendoButtonLabels(int32 GamepadIndex) const;

	/** True while the Steam overlay is open. */
	UFUNCTION(BlueprintPure, Category = "Simple Steam Input")
	bool IsOverlayActive() const { return bOverlayActive; }

	/** True when the pad at GamepadIndex is read through Steam In-Game Actions (not an emulated gamepad). */
	UFUNCTION(BlueprintPure, Category = "Simple Steam Input|Actions")
	bool IsUsingActionInput(int32 GamepadIndex) const;

	/** The action set active for the pad at GamepadIndex; None when it isn't read through actions. */
	UFUNCTION(BlueprintPure, Category = "Simple Steam Input|Actions")
	FName GetActiveActionSet(int32 GamepadIndex) const;

	/**
	 * Every action pad uses ActionSet while Owner is alive or until cleared, whatever its mapping contexts say. For
	 * screens that read keys without a mapping context or focus (e.g. through a Slate input preprocessor). The most
	 * recent override wins. When Owner is a widget, the override only counts while the widget is on screen (visible,
	 * up to its window), so a screen that is hidden or removed but not yet destroyed doesn't hold its set.
	 */
	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input|Actions", meta = (DefaultToSelf = "Owner"))
	void SetActionSetOverride(const UObject* Owner, FName ActionSet);

	/** Removes Owner's override; pads go back to the set their mapping contexts or focus choose. */
	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input|Actions", meta = (DefaultToSelf = "Owner"))
	void ClearActionSetOverride(const UObject* Owner);

	/** Opens Steam's controller configuration for the pad (Big Picture overlay). False when Steam can't show it. */
	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input|Actions")
	bool ShowBindingPanel(int32 GamepadIndex) const;

	/**
	 * The Steam origin (EInputActionOrigin) the player bound to the action that sends Key in the pad's active set, or
	 * 0 when the pad isn't read through actions, no action sends Key, or the action is unbound.
	 */
	int32 GetBoundOriginForKey(int32 GamepadIndex, const FKey& Key) const;

	/** Steam's (localized) name for an origin, e.g. "L4". */
	FString GetOriginDisplayName(int32 Origin) const;

	/** C++: every frame, from the plugin's input device. Reads actions and sends the key events. */
	void SendActionInput(class FGenericApplicationMessageHandler& Handler);

	/** C++: UE force feedback for an action pad (emulated pads get it from the platform layer). */
	void SetActionPadForceFeedback(int32 GamepadIndex, const struct FForceFeedbackValues& Values);

	bool HasActionPads() const;

	/** Rumble, 0..1 per motor. Normal UE force feedback also works through the emulated gamepad. */
	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input|Feedback")
	void TriggerVibration(int32 GamepadIndex, float LeftMotor, float RightMotor, float LeftTrigger = 0.f, float RightTrigger = 0.f);

	/** Lightbar colour on DualShock 4 / DualSense. Pass bReset to restore Steam's default colour. */
	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input|Feedback")
	void SetLightbarColor(int32 GamepadIndex, FLinearColor Color, bool bReset = false);

	/** True when the pad at GamepadIndex is a DualSense (the only pad with adaptive triggers). */
	UFUNCTION(BlueprintPure, Category = "Simple Steam Input|Feedback")
	bool HasAdaptiveTriggers(int32 GamepadIndex) const;

	/**
	 * DualSense adaptive trigger effects on both triggers. No-op for other controllers. The effect stays until replaced.
	 * For per-player effects with durations and automatic resets, use the Steam Input Feedback functions instead.
	 */
	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input|Feedback")
	void SetDualSenseTriggerEffect(int32 GamepadIndex, const FSteamDualSenseTriggerEffect& LeftTrigger, const FSteamDualSenseTriggerEffect& RightTrigger);

	/** Like SetDualSenseTriggerEffect, but only the chosen trigger(s) change; the other keeps its effect. */
	UFUNCTION(BlueprintCallable, Category = "Simple Steam Input|Feedback")
	void SetDualSenseTriggerEffectOn(int32 GamepadIndex, ESteamDualSenseTrigger Trigger, const FSteamDualSenseTriggerEffect& Effect);

	/** C++: one call for both triggers; a null trigger keeps its current effect. */
	void SetDualSenseTriggerEffects(int32 GamepadIndex, const FSteamDualSenseTriggerEffect* LeftTrigger, const FSteamDualSenseTriggerEffect* RightTrigger);

	/** A controller connected to Steam Input. Pads connected at startup fire before most listeners bind: call Get Connected Controllers for those. */
	UPROPERTY(BlueprintAssignable, Category = "Simple Steam Input")
	FOnSteamInputControllerConnected OnControllerConnected;

	/** ControllerType/GamepadIndex are the last known values (the handle is already gone in Steam). */
	UPROPERTY(BlueprintAssignable, Category = "Simple Steam Input")
	FOnSteamInputControllerDisconnected OnControllerDisconnected;

	/** The Steam overlay opened (true) or closed (false). */
	UPROPERTY(BlueprintAssignable, Category = "Simple Steam Input")
	FOnSteamInputOverlayActivated OnOverlayActivated;

	/** Native (non-dynamic) variants for C++ listeners. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnOverlayActivatedNative, bool);
	FOnOverlayActivatedNative OnOverlayActivatedNative;
	DECLARE_MULTICAST_DELEGATE(FOnControllersChangedNative);
	FOnControllersChangedNative OnControllersChangedNative;
	/** An action pad changed set, or Steam loaded a (re)mapped configuration: prompts should be rebuilt. */
	FOnControllersChangedNative OnActionBindingsChangedNative;

	/** C++ (the action router): broadcasts OnActionBindingsChangedNative. */
	void NotifyActionBindingsChanged() { OnActionBindingsChangedNative.Broadcast(); }

private:
	friend class FSteamInputCallbacks;

	bool Tick(float DeltaTime);
	void HandleDeviceConnected(uint64 Handle);
	void HandleDeviceDisconnected(uint64 Handle);
	void HandleOverlay(bool bActive);
	void HandleConfigurationLoaded(uint64 Handle, bool bUsesActions, bool bUsesGamepad);
	FSteamControllerInfo MakeInfo(uint64 Handle) const;
	uint64 HandleForGamepadIndex(int32 GamepadIndex) const;

	TSharedPtr<class FSteamClientInstanceHandler> SteamClient;
	/** TPimplPtr: deletable where FSteamInputCallbacks is incomplete (UHT-generated code destroys it). */
	TPimplPtr<class FSteamInputCallbacks> Callbacks;
	TPimplPtr<class FSteamInputActionRouter> ActionRouter;
	FTSTicker::FDelegateHandle TickHandle;

	/** Last known info per handle, so disconnects can report what went away. */
	TMap<uint64, FSteamControllerInfo> KnownControllers;

	bool bSteamInputReady = false;
	bool bOverlayActive = false;
};
