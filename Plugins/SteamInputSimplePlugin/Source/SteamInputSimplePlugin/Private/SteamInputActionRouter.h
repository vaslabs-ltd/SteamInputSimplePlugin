// Copyright Vaslabs LTD 2026 All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "GenericPlatform/GenericApplicationMessageHandler.h"
#include "GenericPlatform/IInputInterface.h"
#include "Misc/CoreMiscDefines.h"

class SWidget;

class FGenericApplicationMessageHandler;
struct FSteamInputActionSetKeys;
struct FSteamInputActionKey;

namespace SteamInputSimple
{
	/** The Xbox pad the game sees for one Steam action pad: buttons (including the stick/trigger thresholds) and axes. */
	struct FVirtualPad
	{
		enum EButton : uint8
		{
			A, B, X, Y, LB, RB, Back, Start, L3, R3, DPadUp, DPadDown, DPadLeft, DPadRight,
			LTThreshold, RTThreshold, LSUp, LSDown, LSLeft, LSRight, RSUp, RSDown, RSLeft, RSRight,
			ButtonCount
		};
		enum EAxis : uint8 { LX, LY, RX, RY, LT, RT, AxisCount };

		bool Buttons[ButtonCount] = {};
		float Axes[AxisCount] = {};
	};

	/** Where a game key goes on the virtual pad. */
	struct FPadTarget
	{
		int32 Button = INDEX_NONE;
		/** A trigger axis, or the X axis of a stick (Y is the next one). */
		int32 Axis = INDEX_NONE;
		bool bStick = false;

		bool IsValid() const { return Button != INDEX_NONE || Axis != INDEX_NONE; }
	};

	FPadTarget FindPadTarget(const FKey& Key);

	/** Fills the stick-direction and trigger-threshold buttons from the axes, with the platform layers' thresholds. */
	void UpdateDerivedButtons(FVirtualPad& Pad);
}

class USteamInputSubsystem;

/**
 * Reads Steam Input actions for every pad whose configuration uses them and sends the game the Xbox key events those
 * actions stand for (USteamInputActionSettings). Pads get a ControllerId (slot) of their own, the way the platform
 * gamepad layers give one to each pad, so local multiplayer, force feedback and the prompt/feedback functions that take
 * a gamepad index keep working.
 */
class FSteamInputActionRouter
{
public:
	explicit FSteamInputActionRouter(USteamInputSubsystem& InOwner);
	~FSteamInputActionRouter();

	/** After SteamInput()->Init: hand Steam the action manifest. */
	void Start();

	/** Every frame, from the input device: read actions and send key events. */
	void SendControllerEvents(FGenericApplicationMessageHandler& Handler);

	void HandleConfigurationLoaded(uint64 Handle, bool bUsesActions, bool bUsesGamepad);

	bool IsActionPad(int32 Slot) const { return FindBySlot(Slot) != nullptr; }
	bool HasActionPads() const { return !Pads.IsEmpty(); }
	uint64 GetHandleForSlot(int32 Slot) const;
	int32 GetSlotForHandle(uint64 Handle) const;
	FName GetActiveSet(int32 Slot) const;

	/** The Steam origin (EInputActionOrigin) bound to the action in Slot's active set that sends Key; 0 if none. */
	int32 GetBoundOrigin(int32 Slot, const FKey& Key) const;

	/** Whether an override by OverrideOwner counts now: owners that are widgets only while they're on screen. */
	static bool IsOverrideInEffect(const UObject* OverrideOwner);

	void SetOverride(const UObject* Owner, FName SetName);
	void ClearOverride(const UObject* Owner);

	void SetForceFeedback(int32 Slot, const FForceFeedbackValues& Values);

private:
	struct FPad
	{
		uint64 Handle = 0;
		int32 Slot = INDEX_NONE;
		FPlatformUserId UserId;
		FInputDeviceId DeviceId;
		FName ActiveSet;
		SteamInputSimple::FVirtualPad Sent;
		double NextRepeatTime[SteamInputSimple::FVirtualPad::ButtonCount] = {};
		/** The set just changed: buttons that turn on now were held from the old set. */
		bool bHoldUntilReleased = false;
		/** Held across a set change; kept off until the player lets go. */
		bool Suppressed[SteamInputSimple::FVirtualPad::ButtonCount] = {};
		unsigned short LastLeftMotor = 0;
		unsigned short LastRightMotor = 0;
	};

	struct FHandles
	{
		uint64 Set = 0;
		TArray<uint64> Actions;
	};

	bool UsesActions(uint64 Handle);
	FPad& AddPad(uint64 Handle);
	void RemovePad(FPad& Pad, FGenericApplicationMessageHandler& Handler);
	int32 PickFreeSlot(const TArray<uint64>& Connected) const;
	/** OutReason, if given: why this set won (override owner, focused widget, mapping context or default), for the log. */
	FName ChooseSet(const FPad& Pad, FString* OutReason = nullptr) const;
	/** The widget the pad's user has focused, or null when it's the game viewport (or nothing). */
	TSharedPtr<SWidget> GetFocusedWidget(const FPad& Pad) const;
	const FHandles* ResolveSet(FName SetName) const;
	void ReadActions(const FPad& Pad, const FSteamInputActionSetKeys& Set, const FHandles& Handles, SteamInputSimple::FVirtualPad& Out) const;
	void Send(FPad& Pad, const SteamInputSimple::FVirtualPad& Now, FGenericApplicationMessageHandler& Handler);
	FPad* FindBySlot(int32 Slot);
	const FPad* FindBySlot(int32 Slot) const;

	USteamInputSubsystem& Owner;
	TArray<FPad> Pads;

	/** Per handle: what Steam said its configuration contains. Missing: not heard yet (probe the origins instead). */
	TMap<uint64, bool> ConfigUsesActions;
	TMap<uint64, double> NextProbeTime;

	/** Steam handles for each set and its actions, resolved lazily (Steam returns 0 until the manifest is loaded). */
	mutable TMap<FName, FHandles> SetHandles;

	TArray<TPair<TWeakObjectPtr<const UObject>, FName>> Overrides;

	double InitialButtonRepeatDelay = 0.2;
	double ButtonRepeatDelay = 0.1;
};
