// Copyright Vaslabs LTD 2026 All Rights Reserved.

#include "SteamInputActionRouter.h"
#include "SteamInputActionSettings.h"
#include "SteamInputSubsystem.h"
#include "SteamInputSimpleInternal.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Widgets/SViewport.h"
#include "Components/Widget.h"

DEFINE_LOG_CATEGORY_STATIC(LogSteamInputActions, Log, All);

namespace SteamInputSimple
{
	// The thresholds UE's own gamepad layers use for the stick-direction and trigger buttons (XInput's values).
	static constexpr float LeftStickDeadZone = 7849.f / 32767.f;
	static constexpr float RightStickDeadZone = 8689.f / 32767.f;
	static constexpr float TriggerThreshold = 30.f / 255.f;

	/** Key names per virtual pad button, in FVirtualPad::EButton order (function-local: FGamepadKeyNames lives in another module). */
	static const FName* ButtonNames()
	{
		static const FName Names[FVirtualPad::ButtonCount] = {
			FGamepadKeyNames::FaceButtonBottom, FGamepadKeyNames::FaceButtonRight, FGamepadKeyNames::FaceButtonLeft, FGamepadKeyNames::FaceButtonTop,
			FGamepadKeyNames::LeftShoulder, FGamepadKeyNames::RightShoulder, FGamepadKeyNames::SpecialLeft, FGamepadKeyNames::SpecialRight,
			FGamepadKeyNames::LeftThumb, FGamepadKeyNames::RightThumb,
			FGamepadKeyNames::DPadUp, FGamepadKeyNames::DPadDown, FGamepadKeyNames::DPadLeft, FGamepadKeyNames::DPadRight,
			FGamepadKeyNames::LeftTriggerThreshold, FGamepadKeyNames::RightTriggerThreshold,
			FGamepadKeyNames::LeftStickUp, FGamepadKeyNames::LeftStickDown, FGamepadKeyNames::LeftStickLeft, FGamepadKeyNames::LeftStickRight,
			FGamepadKeyNames::RightStickUp, FGamepadKeyNames::RightStickDown, FGamepadKeyNames::RightStickLeft, FGamepadKeyNames::RightStickRight,
		};
		return Names;
	}

	static const FName* AxisNames()
	{
		static const FName Names[FVirtualPad::AxisCount] = {
			FGamepadKeyNames::LeftAnalogX, FGamepadKeyNames::LeftAnalogY, FGamepadKeyNames::RightAnalogX, FGamepadKeyNames::RightAnalogY,
			FGamepadKeyNames::LeftTriggerAnalog, FGamepadKeyNames::RightTriggerAnalog,
		};
		return Names;
	}

	FPadTarget FindPadTarget(const FKey& Key)
	{
		FPadTarget Target;
		const FName Name = Key.GetFName();
		for (int32 Index = 0; Index < FVirtualPad::ButtonCount; ++Index)
		{
			if (ButtonNames()[Index] == Name)
			{
				Target.Button = Index;
				return Target;
			}
		}
		if (Name == FGamepadKeyNames::LeftTriggerAnalog)
		{
			Target.Axis = FVirtualPad::LT;
		}
		else if (Name == FGamepadKeyNames::RightTriggerAnalog)
		{
			Target.Axis = FVirtualPad::RT;
		}
		else if (Key == EKeys::Gamepad_Left2D)
		{
			Target.Axis = FVirtualPad::LX;
			Target.bStick = true;
		}
		else if (Key == EKeys::Gamepad_Right2D)
		{
			Target.Axis = FVirtualPad::RX;
			Target.bStick = true;
		}
		return Target;
	}

	/** A button that stands for an axis (trigger threshold, stick direction) pushes that axis all the way, like the real pad would. */
	static void PressButton(FVirtualPad& Pad, int32 Button)
	{
		Pad.Buttons[Button] = true;
		auto Push = [&Pad](int32 Axis, float Value)
		{
			if (FMath::Abs(Value) > FMath::Abs(Pad.Axes[Axis]))
			{
				Pad.Axes[Axis] = Value;
			}
		};
		switch (Button)
		{
		case FVirtualPad::LTThreshold: Push(FVirtualPad::LT, 1.f); break;
		case FVirtualPad::RTThreshold: Push(FVirtualPad::RT, 1.f); break;
		case FVirtualPad::LSUp: Push(FVirtualPad::LY, 1.f); break;
		case FVirtualPad::LSDown: Push(FVirtualPad::LY, -1.f); break;
		case FVirtualPad::LSLeft: Push(FVirtualPad::LX, -1.f); break;
		case FVirtualPad::LSRight: Push(FVirtualPad::LX, 1.f); break;
		case FVirtualPad::RSUp: Push(FVirtualPad::RY, 1.f); break;
		case FVirtualPad::RSDown: Push(FVirtualPad::RY, -1.f); break;
		case FVirtualPad::RSLeft: Push(FVirtualPad::RX, -1.f); break;
		case FVirtualPad::RSRight: Push(FVirtualPad::RX, 1.f); break;
		default: break;
		}
	}

	void UpdateDerivedButtons(FVirtualPad& Pad)
	{
		bool* B = Pad.Buttons;
		const float* A = Pad.Axes;
		B[FVirtualPad::LTThreshold] |= A[FVirtualPad::LT] > TriggerThreshold;
		B[FVirtualPad::RTThreshold] |= A[FVirtualPad::RT] > TriggerThreshold;
		B[FVirtualPad::LSUp] |= A[FVirtualPad::LY] > LeftStickDeadZone;
		B[FVirtualPad::LSDown] |= A[FVirtualPad::LY] < -LeftStickDeadZone;
		B[FVirtualPad::LSLeft] |= A[FVirtualPad::LX] < -LeftStickDeadZone;
		B[FVirtualPad::LSRight] |= A[FVirtualPad::LX] > LeftStickDeadZone;
		B[FVirtualPad::RSUp] |= A[FVirtualPad::RY] > RightStickDeadZone;
		B[FVirtualPad::RSDown] |= A[FVirtualPad::RY] < -RightStickDeadZone;
		B[FVirtualPad::RSLeft] |= A[FVirtualPad::RX] < -RightStickDeadZone;
		B[FVirtualPad::RSRight] |= A[FVirtualPad::RX] > RightStickDeadZone;
	}

	static bool SameTarget(const FPadTarget& A, const FPadTarget& B)
	{
		return A.IsValid() && A.Button == B.Button && A.Axis == B.Axis;
	}

	static const ULocalPlayer* FindLocalPlayer(int32 ControllerId)
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if ((Context.WorldType != EWorldType::Game && Context.WorldType != EWorldType::PIE) || !Context.OwningGameInstance)
			{
				continue;
			}
			for (const ULocalPlayer* Player : Context.OwningGameInstance->GetLocalPlayers())
			{
				if (Player && Player->GetControllerId() == ControllerId)
				{
					return Player;
				}
			}
		}
		return nullptr;
	}
}

using namespace SteamInputSimple;

FSteamInputActionRouter::FSteamInputActionRouter(USteamInputSubsystem& InOwner)
	: Owner(InOwner)
{
	GConfig->GetDouble(TEXT("/Script/Engine.InputSettings"), TEXT("InitialButtonRepeatDelay"), InitialButtonRepeatDelay, GInputIni);
	GConfig->GetDouble(TEXT("/Script/Engine.InputSettings"), TEXT("ButtonRepeatDelay"), ButtonRepeatDelay, GInputIni);
}

FSteamInputActionRouter::~FSteamInputActionRouter() = default;

void FSteamInputActionRouter::Start()
{
	const USteamInputActionSettings& Settings = USteamInputActionSettings::Get();
	if (!Settings.bEnableActionInput || Settings.ActionManifestPath.IsEmpty() || !SteamInput())
	{
		return;
	}
	FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Settings.ActionManifestPath);
	FPaths::MakePlatformFilename(Path);
	if (!FPaths::FileExists(Path))
	{
		UE_LOG(LogSteamInputActions, Warning, TEXT("Action manifest %s not found; Steam uses the one set on the partner site, if any."), *Path);
		return;
	}
	const bool bAccepted = SteamInput()->SetInputActionManifestFilePath(TCHAR_TO_UTF8(*Path));
	UE_LOG(LogSteamInputActions, Log, TEXT("Action manifest %s %s."), *Path, bAccepted ? TEXT("handed to Steam") : TEXT("refused by Steam"));
}

void FSteamInputActionRouter::HandleConfigurationLoaded(uint64 Handle, bool bUsesActions, bool bUsesGamepad)
{
	ConfigUsesActions.Add(Handle, bUsesActions);
	UE_LOG(LogSteamInputActions, Log, TEXT("Configuration loaded for handle %llu: %s%s"), Handle,
		bUsesActions ? TEXT("in-game actions") : TEXT("no in-game actions"), bUsesGamepad ? TEXT(", gamepad bindings") : TEXT(""));
}

const FSteamInputActionRouter::FHandles* FSteamInputActionRouter::ResolveSet(FName SetName) const
{
	const FSteamInputActionSetKeys* Set = USteamInputActionSettings::Get().FindSet(SetName);
	if (!Set || !SteamInput())
	{
		return nullptr;
	}
	FHandles& Handles = SetHandles.FindOrAdd(SetName);
	if (!Handles.Set)
	{
		Handles.Set = SteamInput()->GetActionSetHandle(TCHAR_TO_UTF8(*SetName.ToString()));
		if (!Handles.Set)
		{
			return nullptr;
		}
	}
	if (Handles.Actions.Num() != Set->Actions.Num())
	{
		Handles.Actions.Reset();
		Handles.Actions.SetNumZeroed(Set->Actions.Num());
	}
	for (int32 Index = 0; Index < Set->Actions.Num(); ++Index)
	{
		if (!Handles.Actions[Index])
		{
			const FSteamInputActionKey& Action = Set->Actions[Index];
			const auto AnsiName = StringCast<ANSICHAR>(*Action.Action.ToString());
			Handles.Actions[Index] = Action.Type == ESteamInputActionType::Button
				? SteamInput()->GetDigitalActionHandle(AnsiName.Get())
				: SteamInput()->GetAnalogActionHandle(AnsiName.Get());
			if (!Handles.Actions[Index])
			{
				UE_LOG(LogSteamInputActions, Warning, TEXT("Steam has no %s action %s (set %s): check the action manifest against Steam Input Actions settings."),
					Action.Type == ESteamInputActionType::Button ? TEXT("button") : TEXT("analog"), *Action.Action.ToString(), *SetName.ToString());
			}
		}
	}
	return &Handles;
}

bool FSteamInputActionRouter::UsesActions(uint64 Handle)
{
	if (const bool* bKnown = ConfigUsesActions.Find(Handle))
	{
		return *bKnown;
	}
	// Steam hasn't said yet: any action of ours with a binding means the configuration has actions. Once a second.
	const double Now = FPlatformTime::Seconds();
	double& NextProbe = NextProbeTime.FindOrAdd(Handle, 0.0);
	if (Now < NextProbe)
	{
		return false;
	}
	NextProbe = Now + 1.0;
	EInputActionOrigin Origins[STEAM_INPUT_MAX_ORIGINS];
	for (const FSteamInputActionSetKeys& Set : USteamInputActionSettings::Get().ActionSets)
	{
		const FHandles* Handles = ResolveSet(Set.Name);
		for (int32 Index = 0; Handles && Index < Set.Actions.Num(); ++Index)
		{
			const uint64 Action = Handles->Actions[Index];
			const int32 Count = !Action ? 0 : Set.Actions[Index].Type == ESteamInputActionType::Button
				? SteamInput()->GetDigitalActionOrigins(Handle, Handles->Set, Action, Origins)
				: SteamInput()->GetAnalogActionOrigins(Handle, Handles->Set, Action, Origins);
			if (Count > 0)
			{
				ConfigUsesActions.Add(Handle, true);
				return true;
			}
		}
	}
	return false;
}

int32 FSteamInputActionRouter::PickFreeSlot(const TArray<uint64>& Connected) const
{
	TSet<int32> Used;
	for (const FPad& Pad : Pads)
	{
		Used.Add(Pad.Slot);
	}
	// Pads Steam still presents as emulated gamepads keep their gamepad index.
	for (const uint64 Handle : Connected)
	{
		const int32 Index = SteamInput()->GetGamepadIndexForController(Handle);
		if (Index >= 0)
		{
			Used.Add(Index);
		}
	}
	// Pads with Steam Input off (raw XInput/SDL) aren't counted: mixing them with action pads isn't supported.
	int32 Slot = 0;
	while (Used.Contains(Slot))
	{
		++Slot;
	}
	return Slot;
}

FSteamInputActionRouter::FPad& FSteamInputActionRouter::AddPad(uint64 Handle)
{
	InputHandle_t Handles[STEAM_INPUT_MAX_COUNT];
	const int32 Count = SteamInput()->GetConnectedControllers(Handles);
	const TArray<uint64> Connected(Handles, Count);

	FPad& Pad = Pads.AddDefaulted_GetRef();
	Pad.Handle = Handle;
	const int32 EmulatedIndex = SteamInput()->GetGamepadIndexForController(Handle);
	Pad.Slot = EmulatedIndex >= 0 ? EmulatedIndex : PickFreeSlot(Connected);

	// The same ControllerId -> user/device mapping the platform gamepad layers make for a new pad.
	IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	Pad.UserId = FPlatformUserId::CreateFromInternalId(Pad.Slot);
	Mapper.RemapControllerIdToPlatformUserAndDevice(Pad.Slot, Pad.UserId, Pad.DeviceId);
	if (EmulatedIndex < 0)
	{
		Mapper.Internal_MapInputDeviceToUser(Pad.DeviceId, Pad.UserId, EInputDeviceConnectionState::Connected);
	}
	UE_LOG(LogSteamInputActions, Log, TEXT("Handle %llu (%s) reads Steam actions as ControllerId %d (user %d, device %d)%s."), Handle,
		*UEnum::GetValueAsString(ToControllerType(SteamInput()->GetInputTypeForHandle(Handle))), Pad.Slot, Pad.UserId.GetInternalId(),
		Pad.DeviceId.GetId(), EmulatedIndex >= 0 ? TEXT(", sharing its emulated gamepad index") : TEXT(""));
	return Pad;
}

void FSteamInputActionRouter::RemovePad(FPad& Pad, FGenericApplicationMessageHandler& Handler)
{
	Send(Pad, FVirtualPad(), Handler);
	if (SteamInput() && SteamInput()->GetGamepadIndexForController(Pad.Handle) != Pad.Slot)
	{
		IPlatformInputDeviceMapper::Get().Internal_MapInputDeviceToUser(Pad.DeviceId, Pad.UserId, EInputDeviceConnectionState::Disconnected);
	}
	UE_LOG(LogSteamInputActions, Log, TEXT("Handle %llu stopped reading Steam actions (ControllerId %d)."), Pad.Handle, Pad.Slot);
}

TSharedPtr<SWidget> FSteamInputActionRouter::GetFocusedWidget(const FPad& Pad) const
{
	if (!FSlateApplication::IsInitialized() || !GEngine)
	{
		return nullptr;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	const int32 UserIndex = Slate.GetUserIndexForInputDevice(Pad.DeviceId).Get(Pad.Slot);
	TSharedPtr<SWidget> Focused = Slate.GetUserFocusedWidget(UserIndex);
	if (!Focused.IsValid())
	{
		return nullptr;
	}
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.GameViewport && Context.GameViewport->GetGameViewportWidget() == Focused)
		{
			return nullptr;
		}
	}
	return Focused;
}

bool FSteamInputActionRouter::IsOverrideInEffect(const UObject* OverrideOwner)
{
	const UWidget* Widget = Cast<UWidget>(OverrideOwner);
	if (!Widget)
	{
		return OverrideOwner != nullptr;
	}
	// A screen that was hidden or taken off the viewport, but not destroyed, must not keep its set: the match behind
	// it would lose every action the set lacks. On screen means visible all the way up to a window.
	for (TSharedPtr<SWidget> Current = Widget->GetCachedWidget(); Current.IsValid(); Current = Current->GetParentWidget())
	{
		if (!Current->GetVisibility().IsVisible())
		{
			return false;
		}
		if (Current->Advanced_IsWindow())
		{
			return true;
		}
	}
	return false;
}

FName FSteamInputActionRouter::ChooseSet(const FPad& Pad, FString* OutReason) const
{
	for (int32 Index = Overrides.Num() - 1; Index >= 0; --Index)
	{
		const UObject* OverrideOwner = Overrides[Index].Key.Get();
		if (IsOverrideInEffect(OverrideOwner))
		{
			if (OutReason)
			{
				*OutReason = FString::Printf(TEXT("override by %s"), *GetPathNameSafe(OverrideOwner));
			}
			return Overrides[Index].Value;
		}
	}
	const USteamInputActionSettings& Settings = USteamInputActionSettings::Get();
	if (!Settings.FocusedWidgetActionSet.IsNone())
	{
		if (const TSharedPtr<SWidget> Focused = GetFocusedWidget(Pad))
		{
			if (OutReason)
			{
				*OutReason = FString::Printf(TEXT("focused widget %s"), *Focused->ToString());
			}
			return Settings.FocusedWidgetActionSet;
		}
	}
	const ULocalPlayer* Player = FindLocalPlayer(Pad.Slot);
	FName Best = Settings.DefaultActionSet;
	if (OutReason)
	{
		*OutReason = TEXT("default set");
	}
	if (const UEnhancedInputLocalPlayerSubsystem* EnhancedInput = Player ? Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr)
	{
		// Contexts belong to the player, not the pawn, so an old one can linger under a newer one: the highest
		// priority wins, then the order of the sets.
		int32 BestPriority = MIN_int32;
		for (const FSteamInputActionSetKeys& Set : Settings.ActionSets)
		{
			for (const TSoftObjectPtr<UInputMappingContext>& Context : Set.MappingContexts)
			{
				// Not loaded means not in use, so there's never a need to load it here.
				int32 Priority = 0;
				if (const UInputMappingContext* Loaded = Context.Get(); Loaded && EnhancedInput->HasMappingContext(Loaded, Priority) && Priority > BestPriority)
				{
					Best = Set.Name;
					BestPriority = Priority;
					if (OutReason)
					{
						*OutReason = FString::Printf(TEXT("mapping context %s (priority %d)"), *Loaded->GetName(), Priority);
					}
				}
			}
		}
	}
	return Best;
}

void FSteamInputActionRouter::ReadActions(const FPad& Pad, const FSteamInputActionSetKeys& Set, const FHandles& Handles, FVirtualPad& Out) const
{
	for (int32 Index = 0; Index < Set.Actions.Num(); ++Index)
	{
		const uint64 Action = Handles.Actions[Index];
		const FSteamInputActionKey& Binding = Set.Actions[Index];
		const FPadTarget Target = FindPadTarget(Binding.Key);
		if (!Action || !Target.IsValid())
		{
			continue;
		}
		if (Binding.Type == ESteamInputActionType::Button)
		{
			if (!SteamInput()->GetDigitalActionData(Pad.Handle, Action).bState)
			{
				continue;
			}
			if (Target.Button != INDEX_NONE)
			{
				PressButton(Out, Target.Button);
			}
			else if (!Target.bStick)
			{
				Out.Axes[Target.Axis] = 1.f;
			}
			continue;
		}
		const InputAnalogActionData_t Data = SteamInput()->GetAnalogActionData(Pad.Handle, Action);
		if (Target.bStick)
		{
			const float X = FMath::Clamp(Data.x, -1.f, 1.f);
			const float Y = FMath::Clamp(Data.y, -1.f, 1.f);
			float& OutX = Out.Axes[Target.Axis];
			float& OutY = Out.Axes[Target.Axis + 1];
			if (X * X + Y * Y > OutX * OutX + OutY * OutY)
			{
				OutX = X;
				OutY = Y;
			}
		}
		else if (Target.Axis != INDEX_NONE)
		{
			Out.Axes[Target.Axis] = FMath::Max(Out.Axes[Target.Axis], FMath::Clamp(Data.x, 0.f, 1.f));
		}
		else if (Data.x > 0.5f)
		{
			PressButton(Out, Target.Button);
		}
	}
	UpdateDerivedButtons(Out);
}

void FSteamInputActionRouter::Send(FPad& Pad, const FVirtualPad& Now, FGenericApplicationMessageHandler& Handler)
{
	static constexpr float DeadZones[FVirtualPad::AxisCount] = {
		LeftStickDeadZone, LeftStickDeadZone, RightStickDeadZone, RightStickDeadZone, TriggerThreshold, TriggerThreshold };

	// Like XInput: send an axis when it changed, and every frame while it's out of the dead zone.
	for (int32 Axis = 0; Axis < FVirtualPad::AxisCount; ++Axis)
	{
		if (Now.Axes[Axis] != Pad.Sent.Axes[Axis] || FMath::Abs(Now.Axes[Axis]) > DeadZones[Axis])
		{
			Handler.OnControllerAnalog(AxisNames()[Axis], Pad.UserId, Pad.DeviceId, Now.Axes[Axis]);
		}
	}

	const double Time = FPlatformTime::Seconds();
	for (int32 Button = 0; Button < FVirtualPad::ButtonCount; ++Button)
	{
		if (Now.Buttons[Button] != Pad.Sent.Buttons[Button])
		{
			if (Now.Buttons[Button])
			{
				Handler.OnControllerButtonPressed(ButtonNames()[Button], Pad.UserId, Pad.DeviceId, false);
				Pad.NextRepeatTime[Button] = Time + InitialButtonRepeatDelay;
			}
			else
			{
				Handler.OnControllerButtonReleased(ButtonNames()[Button], Pad.UserId, Pad.DeviceId, false);
			}
		}
#if PLATFORM_WINDOWS
		// XInput repeats held buttons; SDL (Linux) doesn't. Match whichever layer the game gets on this platform.
		else if (Now.Buttons[Button] && Pad.NextRepeatTime[Button] <= Time)
		{
			Handler.OnControllerButtonPressed(ButtonNames()[Button], Pad.UserId, Pad.DeviceId, true);
			Pad.NextRepeatTime[Button] = Time + ButtonRepeatDelay;
		}
#endif
	}
	Pad.Sent = Now;
}

void FSteamInputActionRouter::SendControllerEvents(FGenericApplicationMessageHandler& Handler)
{
	const USteamInputActionSettings& Settings = USteamInputActionSettings::Get();
	const bool bEnabled = Settings.bEnableActionInput && Owner.IsSteamInputAvailable() && SteamInput();

	TArray<uint64> Connected;
	if (bEnabled)
	{
		InputHandle_t Handles[STEAM_INPUT_MAX_COUNT];
		const int32 Count = SteamInput()->GetConnectedControllers(Handles);
		Connected.Append(Handles, Count);
	}

	bool bChanged = false;
	for (int32 Index = Pads.Num() - 1; Index >= 0; --Index)
	{
		if (!Connected.Contains(Pads[Index].Handle) || !UsesActions(Pads[Index].Handle))
		{
			RemovePad(Pads[Index], Handler);
			Pads.RemoveAt(Index);
			bChanged = true;
		}
	}
	for (auto It = ConfigUsesActions.CreateIterator(); It; ++It)
	{
		if (!Connected.Contains(It.Key()))
		{
			NextProbeTime.Remove(It.Key());
			It.RemoveCurrent();
		}
	}
	for (const uint64 Handle : Connected)
	{
		if (!Pads.ContainsByPredicate([Handle](const FPad& Pad) { return Pad.Handle == Handle; }) && UsesActions(Handle))
		{
			AddPad(Handle);
			bChanged = true;
		}
	}
	Overrides.RemoveAll([](const TPair<TWeakObjectPtr<const UObject>, FName>& Entry) { return !Entry.Key.IsValid(); });

	for (FPad& Pad : Pads)
	{
		FString Reason;
		const FName SetName = ChooseSet(Pad, &Reason);
		const FSteamInputActionSetKeys* Set = Settings.FindSet(SetName);
		const FHandles* Handles = Set ? ResolveSet(SetName) : nullptr;
		FVirtualPad Now;
		bool bSetReady = Handles != nullptr;
		if (Handles)
		{
			// Cheap and safe to repeat every frame (Steam's advice).
			SteamInput()->ActivateActionSet(Pad.Handle, Handles->Set);
			// Steam switches sets on its next frame: until then the new set's actions read as inactive.
			const int32 First = Handles->Actions.IndexOfByPredicate([](uint64 Action) { return Action != 0; });
			if (First != INDEX_NONE)
			{
				const uint64 Action = Handles->Actions[First];
				bSetReady = Set->Actions[First].Type == ESteamInputActionType::Button
					? SteamInput()->GetDigitalActionData(Pad.Handle, Action).bActive
					: SteamInput()->GetAnalogActionData(Pad.Handle, Action).bActive;
			}
		}
		if (SetName != Pad.ActiveSet)
		{
			// Log, not Verbose: a pad stuck in the wrong set (e.g. a hidden screen's override) is otherwise hard to see.
			UE_LOG(LogSteamInputActions, Log, TEXT("ControllerId %d: action set %s -> %s (%s)"), Pad.Slot, *Pad.ActiveSet.ToString(),
				*SetName.ToString(), *Reason);
			Pad.ActiveSet = SetName;
			Pad.bHoldUntilReleased = true;
			bChanged = true;
		}
		if (!bSetReady)
		{
			// Keep what the game has until the set's data is live, so a held button doesn't flicker.
			continue;
		}
		ReadActions(Pad, *Set, *Handles, Now);
		if (Pad.bHoldUntilReleased)
		{
			// A button held through a set change may now stand for another key (Jump sends A, the menus' X sends X):
			// the game should only see that key once the player presses again, as with a real pad. Keys that stay
			// the same just stay held.
			for (int32 Button = 0; Button < FVirtualPad::ButtonCount; ++Button)
			{
				Pad.Suppressed[Button] |= Now.Buttons[Button] && !Pad.Sent.Buttons[Button];
			}
			Pad.bHoldUntilReleased = false;
		}
		for (int32 Button = 0; Button < FVirtualPad::ButtonCount; ++Button)
		{
			if (Pad.Suppressed[Button])
			{
				Pad.Suppressed[Button] = Now.Buttons[Button];
				Now.Buttons[Button] = false;
			}
		}
		Send(Pad, Now, Handler);
	}

	if (bChanged)
	{
		Owner.NotifyActionBindingsChanged();
	}
}

const FSteamInputActionRouter::FPad* FSteamInputActionRouter::FindBySlot(int32 Slot) const
{
	return Pads.FindByPredicate([Slot](const FPad& Pad) { return Pad.Slot == Slot; });
}

FSteamInputActionRouter::FPad* FSteamInputActionRouter::FindBySlot(int32 Slot)
{
	return Pads.FindByPredicate([Slot](const FPad& Pad) { return Pad.Slot == Slot; });
}

uint64 FSteamInputActionRouter::GetHandleForSlot(int32 Slot) const
{
	const FPad* Pad = FindBySlot(Slot);
	return Pad ? Pad->Handle : 0;
}

int32 FSteamInputActionRouter::GetSlotForHandle(uint64 Handle) const
{
	const FPad* Pad = Pads.FindByPredicate([Handle](const FPad& Each) { return Each.Handle == Handle; });
	return Pad ? Pad->Slot : INDEX_NONE;
}

FName FSteamInputActionRouter::GetActiveSet(int32 Slot) const
{
	const FPad* Pad = FindBySlot(Slot);
	return Pad ? Pad->ActiveSet : NAME_None;
}

int32 FSteamInputActionRouter::GetBoundOrigin(int32 Slot, const FKey& Key) const
{
	const FPad* Pad = FindBySlot(Slot);
	const FSteamInputActionSetKeys* Set = Pad ? USteamInputActionSettings::Get().FindSet(Pad->ActiveSet) : nullptr;
	const FHandles* Handles = Set ? ResolveSet(Pad->ActiveSet) : nullptr;
	if (!Handles)
	{
		return 0;
	}
	const FPadTarget Wanted = FindPadTarget(Key);
	// Exact key first, then any key that lands on the same control (e.g. Gamepad_LeftTrigger for the LT axis).
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 Index = 0; Index < Set->Actions.Num(); ++Index)
		{
			const FSteamInputActionKey& Action = Set->Actions[Index];
			const bool bMatch = Pass == 0 ? Action.Key == Key : SameTarget(FindPadTarget(Action.Key), Wanted);
			if (!bMatch || !Handles->Actions[Index])
			{
				continue;
			}
			EInputActionOrigin Origins[STEAM_INPUT_MAX_ORIGINS];
			const int32 Count = Action.Type == ESteamInputActionType::Button
				? SteamInput()->GetDigitalActionOrigins(Pad->Handle, Handles->Set, Handles->Actions[Index], Origins)
				: SteamInput()->GetAnalogActionOrigins(Pad->Handle, Handles->Set, Handles->Actions[Index], Origins);
			if (Count > 0)
			{
				// Origins newer than this SDK: ask Steam for the closest one it knows.
				return Origins[0] < k_EInputActionOrigin_Count
					? static_cast<int32>(Origins[0])
					: static_cast<int32>(SteamInput()->TranslateActionOrigin(k_ESteamInputType_Unknown, Origins[0]));
			}
		}
	}
	return 0;
}

void FSteamInputActionRouter::SetOverride(const UObject* OverrideOwner, FName SetName)
{
	ClearOverride(OverrideOwner);
	Overrides.Emplace(OverrideOwner, SetName);
}

void FSteamInputActionRouter::ClearOverride(const UObject* OverrideOwner)
{
	Overrides.RemoveAll([OverrideOwner](const TPair<TWeakObjectPtr<const UObject>, FName>& Entry) { return Entry.Key.Get() == OverrideOwner; });
}

void FSteamInputActionRouter::SetForceFeedback(int32 Slot, const FForceFeedbackValues& Values)
{
	FPad* Pad = FindBySlot(Slot);
	if (!Pad || !SteamInput())
	{
		return;
	}
	// XInput's split: the large motors drive the left (low frequency) motor, the small ones the right.
	auto ToSpeed = [](float V) { return static_cast<unsigned short>(FMath::Clamp(V, 0.f, 1.f) * 65535.f); };
	const unsigned short Left = ToSpeed(FMath::Max(Values.LeftLarge, Values.RightLarge));
	const unsigned short Right = ToSpeed(FMath::Max(Values.LeftSmall, Values.RightSmall));
	if (Left != Pad->LastLeftMotor || Right != Pad->LastRightMotor)
	{
		SteamInput()->TriggerVibration(Pad->Handle, Left, Right);
		Pad->LastLeftMotor = Left;
		Pad->LastRightMotor = Right;
	}
}
