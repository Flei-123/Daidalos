# The UI of a game

One way, `ui`: menus, HUD, subtitles, notes, screens in the scene and in films. A script
**describes** a tree of plain data; the engine does layout, focus, scrolling, animation and
drawing, and keeps the state of each element by its `id`.

```js
function frame() {
    let a = ui.show(ui.column({ id: "pause", anchor: "center", gap: 12 }, [
        ui.text({ text: "@pause.title", class: "h1" }),
        ui.button({ id: "resume", text: "@pause.resume", autofocus: true }),
        ui.slider({ id: "volume", min: 0, max: 1, value: state.volume }),
    ]));
    if (a.clicked("resume")) game.pause(false);
    state.volume = a.value("volume", state.volume);
}
```

Declare it again every frame (in `frame()` or `paused()`); what is not declared fades out and
takes neither focus nor click. A ready made title, pause and settings menu is `kit.gameMenu`,
a single page `kit.menuPage`.

## Elements

`column row box scroll` (with children), `text button slider toggle choice image draw spacer
progress`. Every element that can be used needs an `id`, unique on its screen; a root needs one too.

| prop | meaning |
|---|---|
| `class`, `id` | what the style sheet selects |
| `text`, `args` | words or `"@key"`; `args` fill `{name}` and pick the plural (`args.count`) |
| `anchor`, `x`, `y` | where a root sits: `center`, `top`, `bottom`, `left`, `top-right`, ... |
| `value`, `min`, `max`, `step` | slider and progress; `options` for choice; `display` shows other words |
| `autofocus`, `disabled`, `visible`, `selected` | |
| `modal`, `layer` | a modal root keeps focus and pointer to itself; higher layers are on top |
| `nav` | `{ down: "id" }`: overrides the automatic neighbour of pad and keys |
| `src`, `tint` | image, a path below `assets/` |
| `ops` | draw: `[["rect", x, y, w, h, colour, radius], ["text", ...], ...]` in the element's box (minimap) |

Any other prop is a style property (`gap`, `padding`, `width`, camelCase for `fontSize`).
`ui.viewport()` gives the size of the screen in layout units, `ui.textWidth`, `ui.focus(id)`.
`ui.show(tree, { screen: "TV" })` puts it on a screen in the scene (SCREENS.md).

## Look

`assets/ui.fss` of a project is read after the built in sheet (`src/uikit/default_style.inl`)
and wins: selectors `kind .class #id :hover :active :focus :disabled :selected`, `:root`
variables, `var(--x, fallback)`, `linear-gradient`, `rgba()`, `transition`. Fonts named by
`font-family` are files in `assets/fonts/`. Text is rasterised at the size it is shown, so it
is sharp at every resolution.

Units: on the player's picture 1 unit = height / 1080 pixels, never below 2/3; on a screen in
the scene 1 unit = 1 pixel.

## Input and replays

Pointer, keys and pad all work. A replay records the **action** (tick, id, action), never the
pointer, and layout results never reach the simulation. While paused, animations run on the
UI's own clock.

Settings of a player: `game.textSize(f)`, `game.reducedMotion(on)`; subtitles (`kit.caption`,
`opts.speaker`) have their own size and background. `kit.gameMenu` offers all of them.

## Languages

Tables: `assets/Strings/<language>.daistr`. A missing key falls back `de-AT -> de -> en ->`
the key, logged once. `{name}` is filled from `args`; with `args.count` the CLDR form is used
(`items.one`, `items.other`). The engine's own words are `ui.*` (`src/loc/words`); a project's
table wins. `ui.tr(key, args)` translates in a script, `game.language("de")` switches.

## For agents (CLI and MCP)

| command | does |
|---|---|
| `ui.dump width height` | every element: id, role, text, rect, visible, enabled, focused, clipped |
| `ui.click id` | the action of a player's click; fails if hidden, disabled or covered |
| `ui.nav press` | up, down, left, right, accept, cancel |
| `render.shot width height` | a picture, HUD included |
| `loc.check` | missing, unused and hardcoded texts (file, line), placeholders, plurals, recordings |
| `loc.pseudo` | writes the pseudo language `qps` (accents, 35 % longer) |
| `loc.fit` | every language through title, settings and subtitles at three sizes: overflow, missing characters |

Layout and `ui.dump` need no GPU.

## How it is built

`include/dai_uikit.h` is the C++ interface (tree of plain data, no script engine in it);
`src/uikit/` holds it. Layout is [Clay](https://github.com/nicbarker/clay) behind
`layout.hpp`, so it can be exchanged. Script binding: `src/dai_script_ui.cpp`,
`include/kit/ui.inl`. The scene's HUD components (Text, Image, Button) go through the same
layout and painter (`src/hud/`). `tools/check_ui_ways.py` fails when another way appears.

## Compared with fUi (Justin's UI framework for Firn)

No binding: fUi is Firn code. The interface is kept close so that one can sit behind it.

| same | different |
|---|---|
| a tree of elements with `.class` and `#id`, look in a separate sheet | fUi builds its tree by calls (`lay`), here the script hands over data |
| fss: selectors, the five states, `:root` variables, `var()`, `linear-gradient`, `transition` | a smaller subset: no grid, no `@` rules, no `glow` or `backdrop-filter`, no descendant selectors; own extensions `rise` (slide in) and `text-fit: shrink` |
| element names `button`, `text`, `box`, `toggle` | `column`/`row` instead of `card`; fUi's `label` is `text` here |
| property names are CSS names | colour roles are variables (`var(--accent)`), not bare theme names |
