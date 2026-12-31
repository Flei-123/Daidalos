# Touches: what things sound and look like when they meet

Nothing to set up in a scene: a dynamic body that hits, drags or rolls on
something makes a **touch**, once per tick from the physics' contacts. Each touch
has a material pair, a strength (from closing speed and impulse), a place and,
for dragging, the speed along the surface. The sound and the effect are both
made from that one record, so they cannot drift apart.

```
dai touch.sounds project=game          # once: CC0 recordings (FSD50K) become bank events
dai state.events kind=touch ...        # what was heard: event, both nodes, strength
```

| Material | Effect |
|---|---|
| `metal` | sparks (from 1.5 m/s) |
| `wood` | splinters |
| `stone` | grey dust |
| `earth` | brown dust |
| `snow` | snow dust and clods |
| `rubber` | smoke |

The wheels of a vehicle touch too: tyres that slide on something hard smoke, on earth and snow they
throw it up. How much follows the force and the slip, so ice gives nothing.

The harder the hit, the more comes off and the faster it flies.

A node's material is `touch.material`; left empty it is read from the words of
its material file and name (`rail`, `timber`, `snow`, ...), else wood. The bare
world is snow or earth where there is a terrain, else stone. When two differ,
soft ground wins (snow, earth), then metal, then wood.

| | |
|---|---|
| `touch.sound`, `touch.effect` | per node, 1 as made, 0 off |
| `env.touch_sound`, `env.touch_effect` | per scene or film shot, same |

Sounds are the bank events `touch_<material>_<hit|slide|roll|step>` (`step`: a foot of a walk clip landing,
docs/MOTION.md). A bank without
them stays silent. In a film they are mixed automatically, quieter the farther
from the camera.

**Limits**, so that a pile does not rattle: a hit is a new contact closing at
0.6 m/s or more; one pair sounds at most every 6 ticks (dragging every 12); the
whole scene about 36 a second, the strongest first.

A figure its script keeps moving (walking, chasing) neither scrapes nor thuds into another figure:
its steps and blows are the script's sounds. A body set in motion once is a thing again.

Code: `src/game/touch/`. Test: `tests/agent_scene_kit.py`.
