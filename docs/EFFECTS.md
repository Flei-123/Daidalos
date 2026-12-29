# Fire, smoke, sparks, snow, dust, water jets

A node with an emitter lets go of particles. It is data like every other component: the
scene file, `scene.set`, scripts and films use the same names.

```
dai scene.add name=Fire   kind=fire   size='[2,0,1]' position='[0,0.1,0]'
dai scene.add name=Smoke  kind=smoke  size='[2,0,1]' position='[0,1.2,0]'
dai scene.add name=Embers kind=sparks size='[2,0,1]' position='[0,0.5,0]'
dai scene.add name=Snow   kind=snow   size='[20,4,20]' position='[0,5,0]'
dai scene.set node=Smoke props='{"emitter.wind":[1.5,0.4,0],"emitter.rate":20}'
```

`kind` is a preset (`include/dai_emitter_presets.h`): numbers to begin with, all of them
can be changed. `size` is the space the particles start in. Fire, smoke and dust grow with
it, snow and sparks become more. The flames of one emitter form a mound, tallest over its
middle and each of its own size. Particles leave along the node's own +y.

| `emitter.` | |
|---|---|
| `look` | `smoke` and `flake` take the light of the scene, `flame` and `spark` glow, `dot` is a plain soft dot |
| `box` | metres, full size of where they start |
| `rate`, `burst` | per second; at once, whenever it is switched on |
| `life`, `lifeJitter` | seconds; 0..1, by which they differ |
| `speed`, `speedJitter`, `spread` | m/s; 0..1; degrees around +y |
| `gravity`, `drag`, `wind` | 1 falls like a stone, below 0 rises; 1/s, how fast the wind takes them along; m/s in the world |
| `turbulence`, `eddySize` | m/s and metres of the eddies in that wind |
| `sizeStart/End`, `alphaStart/End`, `colorStart/End`, `fadeIn` | over their life |
| `glow` | flames, sparks, dots: times brighter |
| `spin`, `stretch`, `softness` | rad/s; seconds of its way each is drawn out over; metres in front of a surface over which it fades |
| `collide`, `bounce` | 1: they hit what the physics knows; 0..1, the speed an impact leaves |
| `warmup` | seconds it has been going when the run begins |
| `enabled`, `seed` | |

In a script: `node.setNum(fire, "emitter.rate", 0)`. In a film: `Fire.emitter.rate 24 3:0`.
`game.burst()` (docs/GAME_API.md) stays the way for a single puff.

**Light.** A fire is a lamp too: `light.intensity`, `light.range`, `light.color`, and
`light.flicker` (0 steady, 0.45 a camp fire, 1 nearly goes out), which any lamp can have,
and `light.shadow` 1, so that it does not shine through walls (docs/LIGHTING.md).
Smoke and flakes take sun, sky, lamps and the shadows on them, more of it when the light
is behind them: snow in a headlight and smoke over a fire need nothing extra. Smoke throws
a shadow in the sun. The lamp is a component of its own:
to put a fire out, bring `emitter.rate` and `light.intensity` to 0. One fire is one lamp of the 256 the renderer takes (`DAI_MAX_LIGHTS`);
several emitters at one place need `light.enabled` on one of them only. Hang that lamp where
nothing stands close to it: a rafter right beside it shines white and shades half the scene.

**How it looks.** Flames are many of a man's height rather than a few as large as the house:
a larger emitter wants a higher `rate`, not a larger `sizeStart`. Smoke of burning wood and
paint is nearly black (`colorStart` 0.02 to 0.05), rolls in puffs with `turbulence` about 1
and shows its folds where a lamp shines on it. Wood that burns is a matter of its material:
`charred` and `embers` (docs/MATERIALS.md).

**Time.** Emitters run with the ticks of the game and roll their own dice, so a replay and
every render of a film show the same fire. Within a picture of a film each exposure sees
them where they are at its moment, and sparks blur along their way.

**Cost.** One run has 8192 particles for all emitters. Where they ask for more (`rate` times
`life`), small emitters get all of theirs and the large ones split the rest: snow gets thinner,
a fire lit later still burns. What costs is the area smoke covers
on screen, layer over layer: fewer and larger puffs are cheaper than many. Smoke that takes
light is drawn after the lit scene and before bloom and lens.

The pictures of smoke and flames take two to four seconds of one core to compute, once per
run of the program. That starts in the background when a scene with such an emitter is
loaded, also a disabled one. Only one that a script adds later can still make its first
picture wait: keep a disabled emitter of the same look in the scene.

`examples/fire_hut` on an RTX 3060 at 1920x1080 (26.12.2026, `quality=high`, medians of 4 to
5 runs, the desktop in use), milliseconds of GPU time per frame:

| | |
|---|---|
| no emitters, no charred wood, no fire lamp with shadows | 9.0 |
| charred wood, and one of the two fire lamps with shadows | 9.3 |
| also five fires, smoke, sparks, snowfall | 10.2 |

A point lamp with shadows costs about 0.2 to 0.4 where it lights the whole picture, so give
`light.shadow` to the large fire and leave it off on the small ones. Differences below 0.2
are within the noise. Integrated GPUs and other sizes: not measured.

Limits: smoke does not dim lamps other than the sun (it moves in every picture, so each lamp
would need its maps of it drawn anew every time), mirrors show it without its soft edge,
rays do not see it, and nothing burns: a fire is where you put it.

Where it lives: `src/game/game_emitters.cpp` (nodes), `src/dai_particles.cpp`,
`src/particles/` (air, burning gas, the pictures of puffs and flames), `src/rhi_vulkan_particles.cpp`,
`src/rhi_vulkan_smoke_shadow.cpp`, `shaders/particle.*`, `smoke_shadow.*`.
Tests: `test_particles`, `test_smoke`, `tests/agent_fire.py`.
