# Simple Steam Input

Steam Input for Unreal Engine 5, from Blueprints or C++. It works on Windows and Linux, and every call is a safe
no-op when Steam isn't running.

<div class="grid cards" markdown>

-   **Controller types**

    ---

    Find out which real controller each player holds (Xbox, PlayStation, Switch, Steam Deck, Steam Controller), and
    get connect, disconnect and overlay events.

    [:octicons-arrow-right-24: Controller types](guides/controller-types.md)

-   **Glyph prompts**

    ---

    Write `Press {A} to Join` once. Each player sees the buttons of their own pad, including the buttons they
    remapped in Steam.

    [:octicons-arrow-right-24: Glyph prompts](guides/glyph-prompts.md)

-   **Steam In-Game Actions**

    ---

    Support the full Steam Input API through an action manifest, without touching your Enhanced Input mappings or
    Blueprints.

    [:octicons-arrow-right-24: Action manifest](guides/action-manifest.md)

-   **DualSense feedback**

    ---

    Per-player adaptive trigger effects and lightbar colours, with timed effects and automatic resets.

    [:octicons-arrow-right-24: Feedback](guides/feedback.md)

-   **Auto-pause**

    ---

    One event when a player's controller disconnects or the Steam overlay opens.

    [:octicons-arrow-right-24: Auto-pause](guides/auto-pause.md)

-   **API reference**

    ---

    Every Blueprint node, event, setting and C++ function. It's generated from the plugin's headers on every push.

    [:octicons-arrow-right-24: API reference](api/index.md)

</div>

## At a glance

| You want to… | Use |
|---|---|
| Know what pad player 2 holds | [`Get Controller Family`](api/SteamInputPromptLibrary.md#getcontrollerfamily), [`Get Controller Type For Gamepad Index`](api/SteamInputSubsystem.md#getcontrollertypeforgamepadindex) |
| Show "Press ✕ to Join" on a PlayStation pad | The **Steam Input Prompt Text** widget, or [`Format Controller Prompt`](api/SteamInputPromptLibrary.md#formatcontrollerprompt) |
| Pass Valve's review for Steam Input API support | [Steam In-Game Actions](guides/action-manifest.md) |
| Lock the trigger while a weapon cools down | [`Set Trigger Preset`](api/SteamInputFeedbackLibrary.md#settriggerpreset) with `Locked` and a duration |
| Flash the lightbar red on a hit | [`Set Lightbar Color`](api/SteamInputFeedbackLibrary.md#setlightbarcolor) with a duration |
| Pause when a pad disconnects | [`On Pause Requested`](api/SteamInputPauseSubsystem.md#onpauserequested) |

## Get it

- On Fab (search for *Simple Steam Input*), or the zip on the
  [GitHub releases](https://github.com/vaslabs-ltd/SteamInputSimplePlugin/releases) page.
- Then follow [Getting started](getting-started.md).

## Credits

- Controller glyphs: [Input Prompts](https://kenney.nl/assets/input-prompts) by [Kenney](https://www.kenney.nl),
  licensed [CC0](http://creativecommons.org/publicdomain/zero/1.0/). If they're useful to you too, consider
  [supporting Kenney](https://www.kenney.nl/donate).
- Built by [Vaslabs](https://vaslabs.io) for our games. Contributions are welcome: open a pull request on
  [GitHub](https://github.com/vaslabs-ltd/SteamInputSimplePlugin).
