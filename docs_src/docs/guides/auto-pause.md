# Auto-pause

The [Steam Input Pause Subsystem](../api/SteamInputPauseSubsystem.md) is a game instance subsystem with one event,
[`On Pause Requested (Reason, Player Index)`](../api/SteamInputPauseSubsystem.md#onpauserequested). It fires when:

| Reason | Player Index |
|---|---|
| `ControllerDisconnected`: a local player's controller went away | That player (0 = Player 1) |
| `SteamOverlay`: the Steam overlay opened | -1 |

The plugin doesn't pause anything itself. Your game decides, usually by running the same path as its Pause button.

## Blueprint

In your Game Instance or Game Mode:

1. **Get Game Instance Subsystem** → *Steam Input Pause Subsystem*.
2. **Bind Event to On Pause Requested**.
3. In the event, if the game isn't paused yet, open your pause menu for **Player Index**, or for player 1 when it's
   -1.

## C++

```cpp
#include "SteamInputPauseSubsystem.h"

void UMyGameInstance::Init()
{
    Super::Init();
    GetSubsystem<USteamInputPauseSubsystem>()->OnPauseRequested.AddDynamic(this, &UMyGameInstance::HandlePauseRequested);
}

void UMyGameInstance::HandlePauseRequested(ESteamInputAutoPauseReason Reason, int32 PlayerIndex)
{
    if (!UGameplayStatics::IsGamePaused(this))
    {
        OpenPauseMenu(FMath::Max(PlayerIndex, 0));
    }
}
```
