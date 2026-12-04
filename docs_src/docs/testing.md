# Testing

## Automation tests

The plugin's tests are under **SteamInputSimplePlugin** in the Session Frontend, or on the command line:

```bash
UnrealEditor-Cmd MyGame.uproject -ExecCmds="Automation RunTests SteamInputSimplePlugin" \
  -TestExit="Automation Test Queue Empty" -unattended -nullrhi -log
```

| Test | Checks |
|---|---|
| `Actions.PadTargets` | Each gamepad key maps to the right virtual pad button or axis |
| `Actions.Thresholds` | Stick-direction and trigger buttons use XInput's dead zones and threshold |
| `Actions.SettingsKeys` | **Your project's** Steam Input Actions settings: every action sends a gamepad key of its type, no duplicates, and the focused and default sets exist |

Run `SettingsKeys` in your game's CI after editing the action manifest or the settings.

## By hand, under Steam

See [Run it under Steam](getting-started.md#run-it-under-steam) for the app ID 480 setup. Then:

- **Controller types:** connect each pad and check the log (`LogSteamInputSimplePlugin`): `Controller connected:
  handle … type … gamepad index …`.
- **Glyphs:** a Steam Input Prompt Text with `{A} {B} {X} {Y}` shows each family's glyphs as you swap pads.
- **In-Game Actions:** `LogSteamInputActions` should show the manifest *handed to Steam*, a configuration with
  in-game actions loaded, and *reads Steam actions as ControllerId N*. Remap an action in Steam's configurator, and
  the prompt for its key should change.
- **Lightbar:** test it under your own app ID (see [Feedback](guides/feedback.md#lightbar)).

## Steamworks

- Under **Steam Input**, choose your mode (gamepad template or Steam Input API) and the controller families you
  support.
- Once published, your game's page in the Steam library shows Steam Input as enabled.
