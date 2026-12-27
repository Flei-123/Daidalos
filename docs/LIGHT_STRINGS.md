# Strings of lights

```
dai scene.add name=Garland kind=lights props='{"lights.points":"-6,4,0 0,4,0 6,4,0","lights.sag":0.5}'
dai scene.add name=Rim kind=lights position='[0,9,0]' props='{"lights.ring":7,"lights.size":0.12,"lights.brightness":9}'
```

| `lights.` | |
|---|---|
| `points` | hooks in the node's space, `"x,y,z x,y,z"`; `\|` starts a new run |
| `ring` | metres: also a circle in the node's x-y plane |
| `sag` | metres a span hangs through |
| `spacing`, `size` | metres between bulbs; half width of one (0.05) |
| `color`, `brightness` | of the glow |
| `broken` | 0..1, share of dead bulbs, always the same ones |
| `flicker` | 0..1; neighbours flicker apart |
| `lit` | 0..1, share switched on from the start of the string: `Garland.lights.lit 0 1` in a film switches them on one after the other |
| `lamps`, `range` | real lamps along it that light what is around (2, 8 m); 0 for none |

A string costs at most four draw calls however long it is (1500 bulbs at
most). Its real lamps count against the renderer's 256. It follows its node, so
a string under a turning wheel turns with it.

Code: `src/game/lights/`. Test: `tests/agent_scene_kit.py`.
