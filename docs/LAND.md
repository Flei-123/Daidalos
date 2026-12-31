# Terrain, water, forests, sky and air

Five kinds of node make a landscape. They are ordinary parts of a scene: the
scene file, `scene.add` / `scene.set`, behaviours (`node.setNum`, `setVec`,
`setStr`) and film tracks (`<Node>.<property>`) all use the same names.

```
dai scene.add project=P name=Valley kind=terrain size='[4000,0,0]' \
  props='{"terrain.heights":"land/heights.png","terrain.low":-40,"terrain.high":1200}'
dai scene.add project=P name=Lake kind=water position='[0,2,0]'
dai scene.add project=P name=Forest kind=scatter \
  props='{"node.asset":"models/spruce_a.glb","scatter.density":300,"scatter.slope":35,"scatter.high":900}'
```

In the scene file:

```
node 1
  name Valley
  terrain 1
  terrainheights land/heights.png
  terrainsize 4000
  terrainlow -40
  terrainhigh 1200
  nobody 1
end
```

A land node shows nothing else and has no body of its own. Of terrain, water, sky
and air the first enabled one counts, scatters can be many.
`renderer.enabled 0` takes one away.

## Terrain

The node stands in the middle of a square ground; rotation and scale do nothing.

| Property | |
|---|---|
| `terrain.heights` | file under `assets/`: a grey `.png`, best with 16 bit, or `.r32`, square rows of 32 bit floats in metres. A picture that is not square is stretched over the square. Up to 4097 samples per side count |
| `terrain.size` | metres per side; 0 = 1 m per sample |
| `terrain.low`, `terrain.high` | metres above the node of black and white (`.png`) |
| `terrain.layers` | up to four `.daimat`, `;` between them: flat ground, steep rock, shore, patches. Of each count colour, base colour map, roughness and `triplanar_scale` as metres per repeat, at `high` and `ultra` also normal map, `normal_strength` and occlusion/roughness map. Colour multiplies the picture |
| `terrain.weights` | RGBA `.png`, one channel per layer; empty = by slope, height above the water and chance |
| `terrain.detail` | metres drawn at full detail, 0 = 96 samples |
| `terrain.rockFrom`, `terrain.rockFull` | degrees of slope at which rock begins and is all, without a weights file; both 0 = 35 and 51 |
| `terrain.relief`, `terrain.stains` | the rock layer as a mountain wall: how rugged (0 = smooth, 1 = limestone), how dark its clefts and water streaks (0..1). Relief at `high` and `ultra` |
| `terrain.ledge` | up part of the normal that makes a ledge, 0 = 0.92 |
| `terrain.growth`, `terrain.growthTo` | how much of the ledges the fourth layer covers, 0..1, and the world height above which nothing grows (0 = anywhere) |
| `terrain.snow`, `terrain.snowColor` | 0 = none .. 1 on everything that is level enough, on every layer and at every quality; colour 0 = white |
| `terrain.snowFrom`, `terrain.snowFull`, `terrain.lowSnow` | world heights between which the snow grows (both 0 = 180 and 520), and how much lies below, 0..1 |
| `rigidbody.friction`, `rigidbody.surface` | of the ground |

The physics collides with the triangles that are drawn, from the first tick and
also without a renderer. Rays (`dai_raycast`) hit them and report no body.
Changing the file, its size or its height reads it again: not for a track.

**A valley with mountains behind it.** One heightmap for all of it: detail falls
with distance, so 4097 samples over 16 km cost what a garden costs, and the
ground has no seams. Without a `camera.far` the camera sees as far as the
terrain reaches. No `camera.near` is needed: depth is reversed, far shores do not
flicker. Separate the ridges with a node `air`: `air.haze` 0.0001 is a clear morning.

## Water

One horizontal surface at the height of the node. `water.size` (`[x,0,z]`
metres, 0 = all of the terrain) limits it.

| Property | |
|---|---|
| `water.color`, `water.deepColor` | linear, at the shore and in the deep |
| `water.deepAt`, `water.shoreFade` | metres of depth that reach the deep colour, and over which the shore fades in |
| `water.waveSize`, `water.waveStrength` | metres per repeat; 0 = a mirror |
| `water.flow` | `[x,0,z]` metres per second the waves drift |
| `water.gusts` | 0..1, wind that roughens it in patches |
| `water.seaHeight`, `water.seaLength` | metres: real waves that move the surface, docs/SEA.md. 0 = a level lake |

Depth comes from the terrain below. The waves run on the time of the simulation:
a film that jumps to a moment shows the waves that playing up to it shows, slow
motion slows them, and changing the flow turns them without a jump. What the
water mirrors depends on the quality (docs/RENDERING.md).

## Scatter

Many copies of the model in `node.asset`.

| Property | |
|---|---|
| `scatter.places` | file under `assets/`: lines `x y z yaw scale width lean_x lean_z`, relative to the node; `width` widens on top of `scale`, `lean_x` tips the top towards +x, angles in degrees. What is missing behind `z` changes nothing, `#` for comments. Empty = by the rules below |
| `scatter.density` | copies per hectare (100 x 100 m). A spruce forest has 300 to 600 |
| `scatter.size` | `[x,0,z]` metres around the node, 0 = all of the terrain |
| `scatter.slope` | degrees, none on steeper ground |
| `scatter.low`, `scatter.high` | world height, the same = anywhere |
| `scatter.smallest`, `scatter.largest` | size factors |
| `scatter.tint` | 0..1, how much the brightness differs, also with a file |
| `scatter.seed` | another number, another wood |
| `scatter.far` | metres from which a copy is a flat picture; 0 = when it is about a sixteenth of the picture high |

By rule nothing stands under the water, and a copy keeps its place when the area
grows. At most a million copies per node; the density is lowered beyond that and
the log says so.

A copy goes through the levels of detail its `.glb` holds and ends as three
crossed pictures of itself, which the engine draws when the model loads. So give
a tree levels (`"lods"`, docs/MODELLING.md): the full model is meant for the ones
beside the camera. Copies cast shadows, near ones as themselves with the holes
of their leaves, far ones as a solid of the same outline that lets as much light through; the reach is `shadow_extent` of the
environment. They have no body, are not hit by rays of any kind, and are missing
from ray traced reflections (`ultra`); the mirror of the water shows them.

Changing a scatter plants it again, which takes a moment: not for a track,
except `renderer.enabled`.

## Sky

A sky of any hour with clouds that move, in the background and in reflections.
`kind=sky`. A photographed sky of the environment (docs/LIGHTING.md) wins over it;
sun and ambient light are set as usual.

| Property | |
|---|---|
| `sky.sunward`, `sky.away` | colours above the brightest part of the horizon and everywhere else: `up:r,g,b;up:r,g,b`, at most ten, `up` the sine of the height above the horizon, rising, the colour linear radiance. Empty = from `fog_color` to `sky` of the environment; `sky.away` empty = the same as `sky.sunward` |
| `sky.toward` | `[x,0,z]` where that part is, 0 = below the sun |
| `sky.glowBegins`, `sky.glowFull` | degrees beside it, 0 = 37 and 4 |
| `sky.clouds` | 0..1, how much of the sky streaks of cloud can cover |
| `sky.heaps` | 0..1, the same for the heaped clouds of fair weather: `sky.cloudLow` is their shaded side, `sky.cloudHigh` the one in the sun |
| `sky.cloudLow`, `sky.cloudLowUp` | colour of clouds near the horizon, below this `up` |
| `sky.cloudHigh`, `sky.cloudHighUp` | and of the high ones |
| `sky.cloudDrift`, `sky.cloudChange` | `[x,0,z]` per second, 1 = the clouds' height (0.004 is a calm morning), and how fast they change shape |
| `sky.stars`, `sky.starsUp` | brightness, and the `up` they begin at |

`sky_brightness` of the environment scales all of it.

## Air

Haze that sets one mountain off from the next, and mist in banks. `kind=air`; the
height of the node is where the ground fog of the environment begins, so put it on
the lake.

| Property | |
|---|---|
| `air.haze` | per metre: a third of the light is left after 1 / haze metres |
| `air.hazeHeight` | metres in which it falls to a third, 0 = 1200 |
| `air.hazeColor`, `air.sunwardColor`, `air.toward` | radiance of haze that fills the view, towards the dawn (0 = the same), and where that is (0 = the sun). No `air.hazeColor` = the colour of the painted sky behind it, which is nearly always best: with another one far mountains look like cardboard |
| `air.banks`, `air.bankSize` | 0 = the ground fog is even .. 1 = in patches; metres from one to the next, 0 = 80 |
| `air.drift` | `[x,0,z]` metres per second the banks wander |

Clouds and banks run on the time of the simulation, like the waves.

## In a film

```
shot flight 0 12
  cam.eye 30,3,20 470,20,330 720,60,500
  cam.target 1500,180,1080 3600,640,2500
  cam.near 1
  Lake.water.waveStrength 0.03 0.07
  Lake.transform.position 0,0,0 0,1.5,0     # the lake rises
```

`film.check` reports a camera under the ground or the water (`under`). Land is
never an obstacle (`inside`).

Example with a real lake, its mountains and 95 000 trees: `examples/valley`.

In C: `dai_render_terrain`, `dai_render_water` (dai_render.h),
`dai_render_scatter_create` (dai_scatter.h), `dai_render_ground_look`
(dai_ground.h), `dai_render_painted_sky` (dai_sky.h), `dai_render_air` (dai_air.h), `dai_world_set_terrain`
(daidalos.h). The game session (`src/game/game_land.cpp`) calls them for a scene.
