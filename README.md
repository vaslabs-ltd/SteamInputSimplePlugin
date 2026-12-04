# Simple Steam Input plugin

Steam Input for Unreal Engine 5 (Windows and Linux), from Blueprints or C++:

- **Controller types:** which real pad each player holds, plus connect, disconnect and overlay events.
- **Glyph prompts:** `Press {A} to Join` shows each player's own buttons, including Steam remaps.
- **Steam In-Game Actions:** full Steam Input API support through an action manifest, without changing your Enhanced
  Input mappings.
- **DualSense feedback:** adaptive triggers and lightbar colours per player, with timed effects and automatic resets.
- **Auto-pause:** an event when a controller disconnects or the Steam overlay opens.

Every call is a safe no-op when Steam isn't running.

## 📖 Documentation

**https://vaslabs-ltd.github.io/SteamInputSimplePlugin/**

It has getting started, guides with examples, a real-game case study, and the full API reference with Blueprint
nodes. The site is rebuilt from the plugin's headers on every push to `main`.

To build it locally:

```bash
python3 -m venv tools/docs/venv && tools/docs/venv/bin/pip install -r tools/docs/requirements-dev.txt
./generate_docs.sh serve    # http://127.0.0.1:8000
```

## Install

Get it from Fab, or copy `Plugins/SteamInputSimplePlugin` from a
[release](https://github.com/vaslabs-ltd/SteamInputSimplePlugin/releases) into your project's `Plugins/` folder. Then
enable it, and see [Getting started](https://vaslabs-ltd.github.io/SteamInputSimplePlugin/getting-started/).

## Credits

- Controller glyphs: [Input Prompts](https://kenney.nl/assets/input-prompts) by [Kenney](https://www.kenney.nl), licensed
  [CC0](http://creativecommons.org/publicdomain/zero/1.0/). The fonts, their character maps and Kenney's licence are in
  `Plugins/SteamInputSimplePlugin/Resources/KenneyInputPrompts`. Thank you, Kenney! If they're useful to you too,
  consider [supporting Kenney](https://www.kenney.nl/donate).

## Contributing

This plugin was created as a utility for our games,
[Cuprum 2929](https://store.steampowered.com/app/2660240/CUPRUM2929/) and our upcoming
[Spherelimina](https://store.steampowered.com/app/4289520/Spherelimina/), and its roadmap follows their needs. PRs are
welcome. Public API changes need doc comments: the docs build fails without them
([how to document](https://vaslabs-ltd.github.io/SteamInputSimplePlugin/contributing-docs/)).
