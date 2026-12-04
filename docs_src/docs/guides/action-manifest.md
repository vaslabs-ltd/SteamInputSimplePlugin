# Steam In-Game Actions

With an **action manifest**, Steam's configurator shows your game's actions ("Jump", "Pause") instead of buttons.
Players remap actions, and your store page can list **Steam Input API** support. Gamepad-emulation templates don't
qualify for that, even labelled ones.

You don't need to rewrite your input. The plugin reads each pad's Steam actions and sends the game the **same Xbox key
events** the emulated pad would have sent, so your Enhanced Input mappings, Blueprints and widgets stay as they are.

```mermaid
flowchart LR
    Pad[Player's pad] --> Steam[Steam Input<br>player's bindings]
    Steam -->|action fight_jump| Plugin[Plugin<br>action → key]
    Plugin -->|Gamepad_FaceButton_Bottom| UE[Enhanced Input<br>IMC_Fight]
```

## How it works

- At startup the plugin hands Steam your manifest (`SetInputActionManifestFilePath`). Playtests and app ID 480 use it
  too, even without the partner site setting.
- Every frame, for every pad whose Steam configuration uses your actions:
    - it picks the action set (see below) and activates it;
    - it reads each action;
    - it sends the configured key: buttons as presses, triggers as axes, sticks as 2D axes.
- Action pads get a ControllerId of their own (the lowest free one). They appear to UE as connected input devices,
  like XInput/SDL pads, so local multiplayer, force feedback and the
  [gamepad-index functions](controller-types.md#gamepad-index-controllerid) keep working.
- Stick-direction and trigger buttons use XInput's thresholds.
    - Held buttons repeat on Windows, as with XInput, and don't on Linux, as with SDL.
    - A button held through a set change fires its new key only after it's released and pressed again.
- [Prompts](glyph-prompts.md#remaps-in-game-actions) show the button bound to the action behind each token.

## 1. Write the manifest

The manifest (`.vdf`, KeyValues text) has three parts:

- **actions:** your action sets, each with `StickPadGyro`, `AnalogTrigger` and `Button` actions;
- **localization:** titles for sets and actions;
- **configurations:** one official configuration file per controller type.

Valve's reference is the
[action manifest file](https://partner.steamgames.com/doc/features/steam_controller/action_manifest_file) page.

```text title="Content/SteamInput/game_actions.vdf (excerpt)"
"Action Manifest"
{
    "configurations"
    {
        "controller_ps5"  { "0" { "path" "configs/ps5.vdf" } }
        // ... one entry per controller type you support
    }
    "actions"
    {
        "Fight"
        {
            "title" "#Set_Fight"
            "StickPadGyro"  { "fight_move" { "title" "#Action_fight_move" "input_mode" "joystick_move" } }
            "AnalogTrigger" { "fight_repulsion" "#Action_fight_repulsion" }
            "Button"        { "fight_jump" "#Action_fight_jump" }
        }
    }
    "localization" { "english" { "Set_Fight" "Playing" "Action_fight_jump" "Jump" /* ... */ } }
}
```

!!! tip "Generate it"
    A manifest, nine controller configs and the plugin settings must all agree. Keep **one table** in a script and
    generate all of them. The [Spherelimina case study](../case-study/spherelimina.md) shows a complete generator.

## 2. Map actions to keys

**Project Settings › Plugins › Steam Input Actions** (see the
[settings reference](../api/SteamInputActionSettings.md#usteaminputactionsettings)):

| Setting | What to put |
|---|---|
| `Action Manifest Path` | Relative to the project folder, e.g. `Content/SteamInput/game_actions.vdf` |
| `Action Sets` | Per set: its **Name** in the manifest, the **Mapping Contexts** that make it active, and per action its **Type** (`Button`, `Trigger`, `Stick`) and the **Key** it sends |
| `Focused Widget Action Set` | The set used while a UMG widget has focus (menus) |
| `Default Action Set` | The set used when nothing else matches (e.g. before the player joins) |

Keys by type:

| Type | Keys |
|---|---|
| `Button` | Any gamepad button: `Gamepad_FaceButton_Bottom`, `Gamepad_Special_Right`, `Gamepad_DPad_Up`, … A trigger axis counts as fully pulled |
| `Trigger` | `Gamepad_LeftTriggerAxis`, `Gamepad_RightTriggerAxis` |
| `Stick` | `Gamepad_Left2D`, `Gamepad_Right2D` |

In `DefaultGame.ini`:

```ini
[/Script/SteamInputSimplePlugin.SteamInputActionSettings]
bEnableActionInput=True
ActionManifestPath=Content/SteamInput/game_actions.vdf
FocusedWidgetActionSet=Menu
DefaultActionSet=Menu
+ActionSets=(Name="Fight",MappingContexts=("/Game/Input/IMC_Fight.IMC_Fight"),Actions=((Action="fight_move",Type=Stick,Key=Gamepad_Left2D),(Action="fight_jump",Type=Button,Key=Gamepad_FaceButton_Bottom),(Action="fight_repulsion",Type=Trigger,Key=Gamepad_RightTriggerAxis)))
```

## 3. Choose the active set

Per pad, in this order:

1. An **override**, from [`Set Action Set Override`](../api/SteamInputSubsystem.md#setactionsetoverride). Use it for
   screens that read keys without a mapping context or focus, e.g. through a Slate input preprocessor. Remove it with
   [`Clear Action Set Override`](../api/SteamInputSubsystem.md#clearactionsetoverride). The override also ends when
   its owner object is destroyed. When the owner is a widget, it only counts while that widget is on screen: a screen
   that you collapse, hide or take off the viewport without destroying it stops holding its set.
2. The **Focused Widget Action Set**, while the player's Slate user has focus on a widget.
3. The set of the player's **highest-priority listed mapping context**.
4. The **Default Action Set**.

```cpp
// A lobby widget that reads raw keys through an input preprocessor:
void ULobbyWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
    {
        Steam->SetActionSetOverride(this, TEXT("Menu"));
    }
}

void ULobbyWidget::NativeDestruct()
{
    if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
    {
        Steam->ClearActionSetOverride(this);
    }
    Super::NativeDestruct();
}
```

## 4. Ship it

1. Stage the folder as loose files, so Steam can read it next to the executable:
   ```ini title="Config/DefaultGame.ini"
   [/Script/UnrealEd.ProjectPackagingSettings]
   +DirectoriesToAlwaysStageAsNonUFS=(Path="SteamInput")
   ```
2. On the partner site, under **Steam Input**, choose **Use the Steam Input API** and give the manifest's path
   relative to the install folder.
    - If each OS depot installs into its own folder (e.g. `MyGame-Windows/`), put the manifest in a **shared depot**
      that installs to the same path on every OS.
    - The [case study](../case-study/spherelimina.md#shipping) shows the depot setup.
3. Publish, launch the game from your library, and open the controller configurator. Your sets and actions should
   be there.
4. Check every set on every controller type in the configurator. If Steam rewrites a config, export it
   (`steam://dumpcontrollerconfig?appid=<app id>`) and keep Steam's version.

## Checking at runtime

- [`Is Using Action Input`](../api/SteamInputSubsystem.md#isusingactioninput) and
  [`Get Active Action Set`](../api/SteamInputSubsystem.md#getactiveactionset), per gamepad index.
- [`Show Binding Panel`](../api/SteamInputSubsystem.md#showbindingpanel) opens Steam's configurator for a pad. Put it
  in your controls menu.
- `LogSteamInputActions` logs whether Steam took the manifest, each configuration Steam loads, which ControllerId
  each action pad reads as, and any action missing from the manifest. It also logs every set change with its reason
  (the override's owner, the focused widget, or the mapping context). A pad stuck in the wrong set shows up there.
- The automation test `SteamInputSimplePlugin.Actions.SettingsKeys` checks your project's settings. Every action must
  send a gamepad key of its type, and the focused and default sets must exist.

## Limits

- **Every pad needs Steam Input on.** Mixing pads with Steam Input off and action pads in one session isn't
  supported.
- **Window focus.** Steam sends actions only while it sees the game window focused. On Linux under Wayland the plugin
  asks SDL for X11 when Steam launches the game. For the editor, set `SDL_VIDEODRIVER=x11` yourself.
- **Turning it off.** `bEnableActionInput=False` turns the whole feature off: every pad stays an emulated gamepad.
