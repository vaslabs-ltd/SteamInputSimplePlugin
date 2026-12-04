# Getting started

## Requirements

- Unreal Engine 5, on Windows (Win64) or Linux.
- The engine's **Steam Shared** and **Enhanced Input** plugins. Enabling this plugin turns them on.
- Steam running, with your game started through Steam (see [Run it under Steam](#run-it-under-steam)). Without Steam
  every call returns a safe default: no controllers, Xbox glyphs, and feedback does nothing.

You don't need the Online Subsystem Steam. The plugin initialises the Steam client through Steam Shared itself.

## Install

=== "From Fab"

    Install the plugin to your engine from the Epic Games Launcher, then enable **SteamInputSimplePlugin** in
    **Edit › Plugins**.

=== "From source"

    Copy `Plugins/SteamInputSimplePlugin` from the
    [repository](https://github.com/vaslabs-ltd/SteamInputSimplePlugin) (or a release zip) into your project's
    `Plugins/` folder, then regenerate project files and build.

For C++ use, add the module to your `Build.cs`:

```csharp
PublicDependencyModuleNames.Add("SteamInputSimplePlugin");
```

## First Blueprint

![Get Connected Controllers](https://github.com/user-attachments/assets/c6b8e575-2b88-4c35-b7f1-a1f4f6d287ba){ width="304" align=right }

1. In any Blueprint, add **Get Engine Subsystem** and choose **Steam Input Subsystem**.
2. Call [`Get Connected Controllers`](api/SteamInputSubsystem.md#getconnectedcontrollers) and print each
   controller's **Controller Type**.
3. Bind [`On Controller Connected`](api/SteamInputSubsystem.md#oncontrollerconnected) to hear about pads that
   connect later.

The same thing in C++:

```cpp
#include "SteamInputSubsystem.h"

if (USteamInputSubsystem* Steam = USteamInputSubsystem::Get())
{
    for (const FSteamControllerInfo& Pad : Steam->GetConnectedControllers())
    {
        UE_LOG(LogTemp, Log, TEXT("Pad %d is %s"), Pad.GamepadIndex, *UEnum::GetValueAsString(Pad.ControllerType));
    }
}
```

## Run it under Steam

Steam Input only talks to a game that Steam launched. During development you can use the Spacewar test app (app
ID 480):

1. Add the Unreal Editor, or your packaged game, to Steam as a **non-Steam game**.

    ![The Unreal Editor as a non-Steam game](https://github.com/user-attachments/assets/189ad1c3-6f17-4288-9558-b175d4ef22b6){ width="332" }

    ![A packaged build as a non-Steam game](https://github.com/user-attachments/assets/bdb37c44-3351-435a-902c-393f7a8b74e5){ width="560" }

2. Put a file named exactly `steam_appid.txt` in the shortcut's **Start In** folder. It holds one line: `480`.
3. Launch from Steam. Your Steam profile shows you playing Spacewar.

!!! note
    - The editor deletes `steam_appid.txt` when it exits, so recreate it each time, or point **Start In** at a
      folder the editor doesn't clean.
    - Use a Development build if you want logs. Shipping builds write none.
    - On Linux under Wayland, run the editor with `SDL_VIDEODRIVER=x11` so Steam sees its window focused. Packaged
      builds that Steam launches do this themselves.
    - Some features need your game's **own** app ID: the lightbar colour, and the action manifest from the partner
      site. See [Feedback](guides/feedback.md#lightbar) and [Steam In-Game Actions](guides/action-manifest.md).

## Steamworks settings

On the partner site, under **Application › Steam Input**, choose how Steam presents controllers to your game.

![Steam Input settings on the partner site](https://github.com/user-attachments/assets/5ac0a874-6e3a-4e64-8154-94765b468b7c)

- **Gamepad emulation:** pick an Xbox-style template and enable it for the controller families you support. That's
  all you need for controller types, glyphs and feedback.
- **Steam Input API (In-Game Actions):** see [Steam In-Game Actions](guides/action-manifest.md).

## Next

- [Show button prompts](guides/glyph-prompts.md) that match each player's pad.
- [Add DualSense feedback](guides/feedback.md).
- [Browse the API](api/index.md).
