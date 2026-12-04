# Case study: Spherelimina

[Spherelimina](https://store.steampowered.com/app/4289520/Spherelimina/), our upcoming local-multiplayer game, is built on this plugin. This page shows how it added full Steam
Input API support **without changing a single input action, mapping context or Blueprint**. The snippets are copied
from the game's repository.

## The goal

- The store page lists Steam Input API support. Valve's review requires In-Game Actions; gamepad emulation,
  even with labelled templates, doesn't qualify.
- Players remap actions in Steam, and the on-screen prompts follow their remaps.
- Shared screens (lobbies, results) show player 1's glyphs.

## One table, every file

Three action sets, each tied to the mapping context that is active when it's used:

| Set (title in Steam) | Mapping context | Actions |
|---|---|---|
| `Fight` (Playing) | `IMC_Fight` | move, spin, jump, repulsion, shed tail, attack mode, indicator, pause, quit |
| `Menu` (Menus) | `IMC_HostMenu` | navigate, d-pad, select, vote, back, join, previous/next, add/remove bot, start |
| `Spectating` | `IMC_Spectating` | camera, pause, quit |

The whole Steam Input setup comes from one Python table, `Tools/SteamInput/generate_steam_input.py`:

```python title="Tools/SteamInput/generate_steam_input.py (excerpt)"
# (set, title, mapping contexts, [(action, type, sends, default bindings, title)])
ACTION_SETS = [
    ("Fight", "Playing", ["/Game/Sphere/Inputs/IMC_Fight.IMC_Fight"], [
        ("fight_move", "Stick", "LS", ["LS"], "Move"),
        ("fight_spin", "Stick", "RS", ["RS"], "Spin"),
        ("fight_jump", "Button", "A", ["A", "X"], "Jump"),
        ("fight_repulsion", "Trigger", "RT", ["RT"], "Repulsion"),
        # ...
    ]),
    # ("Menu", ...), ("Spectating", ...)
]
MENU_SET = "Menu"     # Focused Widget Action Set
DEFAULT_SET = "Menu"  # Default Action Set

CONTROLLERS = [
    ("controller_xbox360", "xbox360.vdf", STANDARD),
    ("controller_ps5", "ps5.vdf", STANDARD),
    ("controller_neptune", "steamdeck.vdf", STANDARD),
    ("controller_steamcontroller_gordon", "steamcontroller.vdf", STEAM_CONTROLLER),
    # ... Xbox One/Elite, generic, PS4, PS5 Edge
]
```

Running it writes:

- `Content/SteamInput/spherelimina_actions.vdf`: the action manifest, with sets, actions, English titles and one
  configuration per controller type;
- `Content/SteamInput/configs/*.vdf`: nine official configurations that reproduce the existing Xbox layout on every
  pad. Jump sits on both A and X, as it did before;
- the plugin's section in `Config/DefaultGame.ini`:

```ini title="Config/DefaultGame.ini (generated, shortened)"
[/Script/SteamInputSimplePlugin.SteamInputActionSettings]
bEnableActionInput=True
ActionManifestPath=Content/SteamInput/spherelimina_actions.vdf
FocusedWidgetActionSet=Menu
DefaultActionSet=Menu
!ActionSets=ClearArray
+ActionSets=(Name="Spectating",MappingContexts=("/Game/Sphere/Inputs/IMC_Spectating.IMC_Spectating"),Actions=((Action="spectate_camera",Type=Button,Key=Gamepad_RightThumbstick),...))
+ActionSets=(Name="Menu",MappingContexts=("/Game/GameMenu/Input/IMC_HostMenu.IMC_HostMenu"),Actions=((Action="menu_navigate",Type=Stick,Key=Gamepad_Left2D),...))
+ActionSets=(Name="Fight",MappingContexts=("/Game/Sphere/Inputs/IMC_Fight.IMC_Fight"),Actions=((Action="fight_move",Type=Stick,Key=Gamepad_Left2D),(Action="fight_jump",Type=Button,Key=Gamepad_FaceButton_Bottom),...))
```

!!! tip "Why generate"
    The manifest, nine configs and the settings must name the same actions. If someone edits one by hand, an action
    goes missing on one controller type. The plugin's `SettingsKeys` automation test catches settings errors, and
    the router logs a warning for any action that's in the settings but not in the manifest.

## The one C++ change

Most of the game's screens switch sets on their own: menus take focus (Focused Widget Action Set), and gameplay
adds `IMC_Fight`. The party, cup and role screens are different. They read keys through a Slate input preprocessor
with neither focus nor a mapping context, so the helper that starts and stops that reading also sets an override:

```cpp title="Source/.../SpherePartyWidgetUtils.h (excerpt)"
inline FName MenuActionSet() { return FName(TEXT("Menu")); }

// StartKeyInput(...)
if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
{
    Steam->SetActionSetOverride(Owner, MenuActionSet());
}

// StopKeyInput(Input, Owner)
if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
{
    Steam->ClearActionSetOverride(Owner);
}
```

## Shipping

1. **Staging.** The packaged build gets `SteamInput/` as loose files:
   `+DirectoriesToAlwaysStageAsNonUFS=(Path="SteamInput")`.
2. **Depots.** Each OS depot installs into its own folder (`Spherelimina-Linux/`, `Spherelimina-Windows/`), and the
   partner site takes one manifest path. So the manifest also ships in a **shared depot** for all OSes, mapped from
   the repository's `Content/SteamInput`:
   ```text title="steam/app_build template (depot entry)"
   "<shared depot id>"
   {
       "FileMapping" { "LocalPath" "../Content/SteamInput/*" "DepotPath" "SteamInput" "recursive" "1" }
   }
   ```
   The partner site's manifest path is then `SteamInput/spherelimina_actions.vdf`.
3. **Publishing.** Steam refuses uploads to a new depot until it has been published once, with "Access Denied".
4. **Checking.** Launch from the library and open the controller configurator. It shows *Playing*, *Menus* and
   *Spectating*, with the game's layout on each controller type.

## Decisions worth copying

- **Keep the keys, change the source.** The game still sees `Gamepad_FaceButton_Bottom`. Only where it comes from
  changed, so there was nothing to re-test in gameplay code.
- **Every pad uses Steam Input.** The game doesn't support mixing pads with Steam Input off and action pads.
- **Drop unused sets.** An `Idle` set was planned, but nothing ever activated its mapping context, so it was cut
  rather than shipped empty.
