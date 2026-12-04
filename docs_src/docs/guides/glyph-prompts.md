# Glyph prompts

Show each player the buttons of the pad they're actually holding. You write a template like `Press {A} to Join`, and
it shows a green **A** on an Xbox pad, a **✕** on a PlayStation pad, and the bound button when the player remapped the
action in Steam.

## Families

The family comes from Steam Input, by matching the local player's `ControllerId` to Steam's gamepad index:

| [`ESteamInputGlyphFamily`](../api/SteamInputPromptTypes.md#esteaminputglyphfamily) | Pads |
|---|---|
| `Xbox` | Xbox 360/One/Series, generic pads, and every pad when Steam isn't running |
| `PlayStation` | DualShock 4, DualSense, DualSense Edge |
| `Switch` | Pro Controller, Joy-Con pair |
| `SwitchJoyCon` | One Joy-Con held sideways |
| `SteamDeck` | Steam Deck |
| `SteamController` | Steam Controller |

## Tokens

Tokens use the Xbox names:

```text
{A} {B} {X} {Y} {LB} {RB} {LT} {RT} {Start} {Back}
{DPadLR} {DPadUD} {DPad} {DPadUp} {DPadDown} {DPadLeft} {DPadRight}
{LS} {RS} {L3} {R3}
```

- Each token becomes rich text, `<Glyph.<Family>.<Button>>char</>`, drawn with that family's glyph font.
- A family without a glyph for a button falls back to Xbox's.

## The easy way: Steam Input Prompt Text

The **Steam Input Prompt Text** widget is in the UMG palette under *Steam Input*. It's a Rich Text Block that
re-formats itself whenever controllers change, so you don't wire any events.

1. Add it to your widget and set **Prompt Template**, e.g. `Press {A} to Join`.
2. Set **Text Style Set** to `/SteamInputSimplePlugin/Content/DT_SteamInputGlyphs`, or to a Composite Data Table that includes
   it along with your own text styles.
3. Optional: for per-player cards on a shared screen, call
   [`Set Prompt Player`](../api/SteamInputPromptTextBlock.md#setpromptplayer). By default the widget uses its
   owning player's pad, or the first local player's.

To change the text at runtime, use [`Set Prompt Template`](../api/SteamInputPromptTextBlock.md#setprompttemplate).

## Blueprint functions

Under **Steam Input › Prompts**:

- [`Format Controller Prompt`](../api/SteamInputPromptLibrary.md#formatcontrollerprompt): the template with a
  player's glyphs, for any Rich Text Block.
- [`Format Controller Prompt For Family`](../api/SteamInputPromptLibrary.md#formatcontrollerpromptforfamily): with
  a family of your choice.
- [`Get Controller Texture`](../api/SteamInputPromptLibrary.md#getcontrollertexture): the family's version of an
  image with buttons drawn in (help screens, rules). Map the variants in **Project Settings › Plugins › Steam Input
  Prompts › Images**.
- Rebuild your own prompts when the subsystem's
  [`On Controller Families Changed`](../api/SteamInputPromptSubsystem.md#oncontrollerfamilieschanged) fires.

## C++

```cpp
#include "SteamInputPromptSubsystem.h"

// Glyphs first, then your own arguments: FText::Format with ordered arguments would turn {A} into "0".
const FText Template = NSLOCTEXT("Lobby", "Join", "Press {A} to join, {0} players ready");
const FText WithGlyphs = USteamInputPromptSubsystem::Get(this)->FormatPromptFor(Template, GetOwningPlayer());
RichText->SetText(FText::Format(WithGlyphs, ReadyCount));
```

## Switch layout

Steam can map Switch face buttons by **label** (Xbox A is the button labelled A) or by **position** (Xbox A is the
bottom button, labelled B). Each player picks this in Steam ("Use Nintendo Button Layout").

- By default the glyphs follow each player's choice.
- To force one layout, set
  [`Switch Layout`](../api/SteamInputPromptSettings.md#usteaminputpromptsettings) in the settings.

## Remaps (In-Game Actions)

When a pad is read through [Steam In-Game Actions](action-manifest.md), `{A}` shows the button the player bound to
the action that sends `Gamepad_FaceButton_Bottom` in their active set, so remaps show up in your prompts.

- Buttons that have no glyph (back grips, trackpads) show Steam's name for them, e.g. "L4".
- A token bound to several buttons shows them joined, e.g. `A/X`.

## Assets

- **Fonts:** `/SteamInputSimplePlugin/Content/UI/Fonts/F_KenneyInput*`, one per family.
- **Style table:** `DT_SteamInputGlyphs`, imported from `Resources/KenneyInputPrompts/DT_SteamInputGlyphs.csv`.
- **Regenerating** (e.g. a different size): run `Resources/KenneyInputPrompts/make_glyph_style_csv.py --size 69`
  and reimport the CSV.
