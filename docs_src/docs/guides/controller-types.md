# Controller types

The [Steam Input Subsystem](../api/SteamInputSubsystem.md) is an engine subsystem. It keeps Steam Input running for
the whole session, pumps Steam's callbacks every frame, and tells you which real controller is behind each gamepad.

## Gamepad index = ControllerId

Every index-based call takes a **gamepad index**: the same number as the local player's `ControllerId`, the one UE
uses for that pad.

- With gamepad emulation, it's the slot of the emulated Xbox pad (the XInput slot on Windows).
- With [In-Game Actions](action-manifest.md), the plugin gives each action pad a slot of its own in the same way.

From a Player Controller, [`Get Steam Gamepad Index`](../api/SteamInputFeedbackLibrary.md#getsteamgamepadindex)
gives you the number.

## Which pad is it?

| Need | Node |
|---|---|
| Every pad Steam sees | [`Get Connected Controllers`](../api/SteamInputSubsystem.md#getconnectedcontrollers) → array of [`FSteamControllerInfo`](../api/SteamInputTypes.md#fsteamcontrollerinfo) |
| One player's pad type | [`Get Controller Type For Gamepad Index`](../api/SteamInputSubsystem.md#getcontrollertypeforgamepadindex) → [`ESteamControllerType`](../api/SteamInputTypes.md#esteamcontrollertype) |
| The glyph family for prompts | [`Get Controller Family`](../api/SteamInputPromptLibrary.md#getcontrollerfamily) → Xbox, PlayStation, Switch, … |
| Switch face buttons by label or by position | [`Uses Nintendo Button Labels`](../api/SteamInputSubsystem.md#usesnintendobuttonlabels) |

## Events

Bind these on the Steam Input Subsystem:

- [`On Controller Connected`](../api/SteamInputSubsystem.md#oncontrollerconnected) and
  [`On Controller Disconnected`](../api/SteamInputSubsystem.md#oncontrollerdisconnected). A disconnect reports the
  pad's last known type and index.
- [`On Overlay Activated`](../api/SteamInputSubsystem.md#onoverlayactivated): the Steam overlay opened or closed.

!!! tip
    The subsystem starts with the engine, before your Blueprints bind. Call **Get Connected Controllers** once at
    start-up for pads that were already plugged in.

```cpp
void UMyHud::NativeConstruct()
{
    Super::NativeConstruct();
    if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
    {
        Steam->OnControllerConnected.AddDynamic(this, &UMyHud::HandleControllerConnected);
    }
}

void UMyHud::HandleControllerConnected(const FSteamControllerInfo& Controller)
{
    const bool bPlayStation = Controller.ControllerType == ESteamControllerType::PS4
        || Controller.ControllerType == ESteamControllerType::PS5;
    // ...
}
```

## Rumble

[`Trigger Vibration`](../api/SteamInputSubsystem.md#triggervibration) drives both motors, plus the trigger motors on
pads that have them. UE's own force feedback also works, for emulated pads and action pads alike.

## Older static API

[`USteamInputSimpleBlueprintLibrary`](../api/SteamInputSimpleBlueprintLibrary.md) keeps the first version's static
nodes working. New code should use the subsystem.
