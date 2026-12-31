# Slime

A thick mass that creeps up a pipe, fills a tank or runs down a wall.

```
dai scene.add name=Mass kind=slime size='[0.8,2.9,0]' position='[0,0,0]' props='{"slime.level":0.7}'
dai scene.add name=Leak kind=slime size='[0.7,1.5,0.05]' position='[0,0.7,-1]' props='{"slime.shape":"wall","slime.speed":0.01}'
```

| `slime.` | |
|---|---|
| `shape` | `pipe` (stands on the node, `size` = inner width, height) or `wall` (lies in x-y, faces +z, runs from the top; `size` = width, height, how thick the runs are) |
| `level` | 0..1 of the height it reaches |
| `travel` | metres it has moved on; scripts add to it |
| `speed` | metres a second it moves by itself |
| `thickness` | 0 runs like oil, 1 like tar |
| `bubbles`, `strands` | 0..1; strands hang between the glass and the falling surface |
| `fall` | metres drops fall below a wall |
| `color`, `roughness`, `seed` | |
| `transparency` | 0..1; above 0 it is clear like honey or oil, and `color` is what white light has become behind all of it |
| `glow` | the light its valleys give off, `[5, 0.7, 0.04]` for lava; the crests stay a dark crust |

What it is, is a matter of values:

| | `color` | `roughness` | `thickness` | more |
|---|---|---|---|---|
| tar, black slime | 0.006 0.005 0.0035 | 0.12 | 0.6 | the defaults |
| engine oil | 0.55 0.25 0.03 | 0.05 | 0 | `transparency` 0.9, `strands` 0 |
| honey | 0.85 0.42 0.04 | 0.05 | 0.8 | `transparency` 0.95, `bubbles` 0.2 |
| lava | 0.02 0.015 0.012 | 0.8 | 1 | `glow` 5 0.7 0.04, `strands` 0 |

A pump, called every tick by the script that owns it:

```js
kit.slime(scene.find("Mass"), { on: running, speed: 0.16, inertia: 1.2, level: 0.95, rise: 0.03 });
```

The mass follows the pump with `inertia` seconds; `level` fills or empties it by `rise` a second
while it flows. The call returns the speed it has now.

## How it is made, and why

No liquid is simulated. The large shape is a mesh made anew for each picture out of the
numbers above and the time of the game; folds and wrinkles are noise in the shader
(`slime` of a material) that is carried along with `travel`. A simulator would cost
milliseconds, would have to be stored for a replay and is hard to direct; this has no memory, so
the same moment always looks the same, also after a jump. More than three of its own sizes away
a shape is made anew less often than there are pictures, down to twice a second.

Put the glass around it as a tube of its own with an inner width a few millimetres larger than
the slime (docs/GLASS.md).

Code: `src/game/slime/`. Tests: `tests/test_slime.cpp`, `tests/agent_slime.py`.
Example: `examples/pump_room`.
