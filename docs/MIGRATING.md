# Moving a game from the engine of 2026-09-19 to release 2026.12.26-1

For a game that carries its own engine copy at main `4c4f2ba`. It lists what
can break a build or change a behaviour; new features are in `CHANGELOG.md` and
the docs named there. Checked against the two source trees; a game has not been
ported with it yet.

A game with its own render patches also reads `docs/MIGRATING_RENDER_PATCHES.md`.

## Build

| then | now |
|---|---|
| `libdaidalos.a` held the editor and the drone show | they are in `libdaidalos_editor.a`. Link it, before `libdaidalos.a`, only if the game calls `dai_editor_*` or `dai_show_*` |
| sources listed one by one | new folders under `src/`: `hud` (in-game HUD, engine side), `font`, `game`, `modelling`, `daitex`, `gputex`, `light`, `land`, `film`, `assetlib`, `agent`. Take the lists of `build.sh`, or CMake |
| 11 shader stages | 31 (`shaders/*.vert`, `*.frag`). Copy them all, or embed them with `tools/embed_shaders.py`; `tools/build_shaders.sh` compiles them |
| - | Talos, Aulos (`ef82a57` or newer) and Mnemosyne beside the engine, current `main`; `BUILD_INFO.txt` in the release zip names the commits a release was built from |

`#include "daidalos.h"` now defines `DAI_VERSION`, so a game can test what it
builds against.

## C API

| what | change | to do |
|---|---|---|
| `dai_render_texture_create` / `_load` / `_load_memory` | the last argument is a `dai_texture_use`, not `int srgb` | 0 and 1 still compile and still mean linear and sRGB. Pass `DAI_TEXTURE_COLOR_MAP`, `_DATA_MAP` or `_NORMAL_MAP` for surface maps |
| `dai_script_fx_host.set` | `bloom`, `threshold` and `knee` are gone from the signature | remove the three parameters; handle bloom in the new `effect` callback (`docs/SCRIPTING.md`) |
| `dai_script` host structs | new members and new host structs (vehicles, music, game, include, store) | zero-initialise, fill what the game offers |
| `dai_body_desc`, `dai_light`, `dai_material_desc`, `dai_render_instance` | new members | zero-initialise (`= {0}`), or use the `_default()` function where there is one; 0 keeps the old behaviour of friction and torque |
| `dai_ray_hit.body` | `DAI_INVALID_BODY` can now mean a hit on the terrain | test `distance` or your own flag, not the body, to see whether something was hit |
| HUD (`dai_hud_*`) | declared in `dai_hud.h`, which `dai_editor_ui.h` still includes; the code is in the engine, not the editor | nothing, unless the game copied editor sources to get the HUD |

## Scene files

The format is still `daidalos-scene 1` and only values that differ from their
default are written, so scenes of the old copy load. New node fields: surfaces
and friction, vehicles and wheels, camera effects and clip planes, area lamps,
baking, environment, reflection boxes, terrain, water, scatter (`dai help
scene.set`, `docs/LAND.md`, `docs/LIGHTING.md`).

## After the switch

1. Build, then fix what the compiler names (the table above).
2. Compare the same views and the same recorded inputs with the old copy: the
   renderer and the physics both moved on. Saves and replays of the old copy
   have not been checked against this release.
