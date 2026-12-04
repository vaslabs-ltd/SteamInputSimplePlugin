# DualSense feedback and lightbar

Adaptive trigger effects (DualSense) and lightbar colours (DualShock 4 and DualSense), per player.

The Blueprint functions are under **Steam Input › Feedback**
([`USteamInputFeedbackLibrary`](../api/SteamInputFeedbackLibrary.md)). They take a Player Controller and do nothing
for pads without the feature, keyboard players, remote players and games without Steam. You can call them for
everyone.

## Adaptive triggers

| Node | Use |
|---|---|
| [`Set Trigger Preset`](../api/SteamInputFeedbackLibrary.md#settriggerpreset) | `Off`, `Light`, `Heavy`, `Locked`, `Weapon` (a click part way), `Ramp` (builds up), `Vibration` |
| [`Set Trigger Effect`](../api/SteamInputFeedbackLibrary.md#settriggereffect) | A custom [`FSteamDualSenseTriggerEffect`](../api/SteamInputTypes.md#fsteamdualsensetriggereffect) |
| [`Make Trigger Effect From Preset`](../api/SteamInputFeedbackLibrary.md#maketriggereffectfrompreset) | A preset's values, to tweak |
| [`Reset Trigger Effects`](../api/SteamInputFeedbackLibrary.md#resettriggereffects) / [`Reset All Trigger Effects`](../api/SteamInputFeedbackLibrary.md#resetalltriggereffects) | Back to Off |
| [`Has Adaptive Triggers`](../api/SteamInputFeedbackLibrary.md#hasadaptivetriggers) | True for a DualSense |

- **Trigger:** `Left` (L2/LT), `Right` (R2/RT) or `Both`. Setting one trigger leaves the other alone.
- **Duration 0:** a *lasting* effect, kept until replaced or reset.
- **Duration > 0:** a *timed* effect in seconds. When it ends, the trigger goes back to its lasting effect.

### Example: a weapon with a cooldown

```cpp
#include "SteamInputFeedbackLibrary.h"

void AMyCharacter::EquipWeapon()
{
    // Lasting: the trigger feels heavy while the weapon is out.
    USteamInputFeedbackLibrary::SetTriggerPreset(GetController<APlayerController>(), ESteamDualSenseTrigger::Right,
        ESteamDualSenseTriggerPreset::Heavy);
}

void AMyCharacter::Fire()
{
    // Timed: locked for the 1.5 s cooldown, then back to Heavy by itself.
    USteamInputFeedbackLibrary::SetTriggerPreset(GetController<APlayerController>(), ESteamDualSenseTrigger::Right,
        ESteamDualSenseTriggerPreset::Locked, 1.5f);
}
```

In Blueprint it's the same two nodes, **Set Trigger Preset** with Duration 0 and then 1.5.

!!! note
    `Locked` is the strongest resistance a DualSense can apply from the start of the pull. A determined player can
    still push through it.

## Lightbar

| Node | Use |
|---|---|
| [`Set Lightbar Color`](../api/SteamInputFeedbackLibrary.md#setlightbarcolor) | Duration 0: lasting (kept across levels). Duration > 0: a flash, then back |
| [`Reset Lightbar`](../api/SteamInputFeedbackLibrary.md#resetlightbar) / [`Reset All Lightbars`](../api/SteamInputFeedbackLibrary.md#resetalllightbars) | Back to the colour the player chose in Steam |
| [`Has Lightbar`](../api/SteamInputFeedbackLibrary.md#haslightbar) | True for a DualShock 4 or DualSense |

Example: each player's lightbar shows their team colour (lasting), and flashes white for 0.2 s on a hit.

!!! warning "Testing the lightbar"
    Under the Spacewar (480) and non-Steam shortcut setup, Steam drops the colour, while trigger effects still work.
    Steam activates the shortcut's config, not 480's. Launch under your game's **own** app ID, from your Steam
    library (a playtest or a beta branch), to see colours.

## What happens by itself

Handled by the [Feedback Subsystem](../api/SteamInputFeedbackSubsystem.md):

- Triggers are **released while the game is paused** or the Steam overlay is open, and restored afterwards. To turn
  this off, set `Release Triggers While Paused` on the subsystem.
- Triggers are reset on level change and on exit.
- Effects and colours are **re-sent** when a pad reconnects, and when Steam switches configs (the game regaining
  focus, the overlay closing). They're sent again 0.5 s and 2 s later.
- Lightbars go back to each player's Steam colour on exit.
- Only changes are sent to Steam.

## Debugging

- `SteamInput.SetLightbar <GamepadIndex> <R> <G> <B>` (or `... default`) in the console sends a colour straight to
  Steam.
- `LogSteamInputFeedback` logs every colour requested and sent.

## Rumble

[`Trigger Vibration`](../api/SteamInputSubsystem.md#triggervibration) on the Steam Input Subsystem, using
[`Get Steam Gamepad Index`](../api/SteamInputFeedbackLibrary.md#getsteamgamepadindex) for the player. UE's force
feedback also works.
