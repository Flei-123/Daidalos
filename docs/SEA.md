# Sea and storm

Waves that are really there: they move the surface, the simulation knows their height at
every place and tick, and one number between calm and hurricane drives them together with
wind, rain, clouds, spray and lightning. Example: `examples/storm_sea`.

```
dai scene.add project=P name=Sea kind=water position='[0,0,0]' size='[16000,0,16000]' \
  props='{"water.seaHeight":9,"water.seaLength":170}'
dai scene.add project=P name=Weather kind=storm props='{"storm.strength":0.2}'
```

## Waves

They belong to the node `water` (docs/LAND.md); without `water.seaHeight` it is the level
lake it always was.

| Property | |
|---|---|
| `water.seaHeight` | metres from trough to crest of the higher waves ("significant wave height"); single ones get nearly twice as high. 0 = level |
| `water.seaLength` | metres from crest to crest, 0 = about 19 times the height. Shorter is steeper |

Without a storm node the waves always have that size and run with `water.flow`. With one it
is their size at strength 1, and they run with `storm.wind`.

Waves get lower where the ground comes within 0.9 wave heights of the surface and are gone
at the shore. They do not break on a beach, and there is no view from below the surface.

## Storm

One node `storm` per scene; where it stands is the middle around which lightning strikes.

| Property | Default | at strength 1 |
|---|---|---|
| `storm.strength` | 1 | 0 = calm .. 1 = hurricane |
| `storm.wind` | `[20,0,24]` | metres per second, x and z |
| `storm.rain` | 1 | 0..1; begins at strength 0.18 |
| `storm.fog` | 0.0015 | per metre, on top of what the scene says, in the colours of a painted sky if there is one |
| `storm.lightning` | 8 | strikes per minute; begins at strength 0.4 |
| `storm.spray` | 1 | how much flies where waves hit; 0 = none |
| `storm.seed` | 1 | another number, other lightning |
| `storm.strike` | `[0,0,0]` | x and z of a place: lightning strikes there each time it changes |

The scene describes calm weather (environment, sky, lamps) and the storm bends it: sky and
clouds darken and close, sun or moon fade, rain slants, things get wet within seconds and
dry within minutes, smoke and flakes of all emitters go with the wind. Below a roof (up to
25 m above) an emitter is sheltered.

A hard line where the sea ends: the scene's own `fog_color` is darker or brighter than the sky just above
the horizon. Give it the colour of the sky there (`examples/night_shift/sea.py`).

## From a script

```js
storm.blend(1, 45);                 // to a hurricane within 45 seconds; false without a storm node
storm.strength();                   // 0..1 now
storm.wind();                       // [x, y, z] metres per second, gusts included
storm.wind([x, y, z]);              // what is left of it there, below a roof
storm.strike(x, z);                 // lightning now, the thunder follows

water.height(x, z);                 // metres, waves included; null: no water there
water.at(x, z);                     // { y, rise, drift: [x, z] }: rise in metres per second
```

`node.setNum(weather, "storm.strength", 0.5)` and film tracks (`Weather.storm.strength 0 1`)
jump or glide there as well; `Weather.storm.strike 0:0,0,0 1.4:-300,0,-500 ease=hold` lets a film
strike at 1.4 s. In C++ games: `daigame::water_height()` in `src/game/staging.hpp`,
`daigame::water_at()` in `src/game/sea/sea.hpp`.

## Lightning and sound

When and where is a function of the time and `storm.seed`, so a replay has the same
strikes. A strike takes the place of the sun for its few flashes, shadows included, and lights the clouds
of a painted sky from inside; six of ten show their bolt. Give the sky a `sky.toward`,
or its bright side turns to the flash.

Bank events the engine plays by itself, if the project has them (docs/SOUND.md):

| Event | when |
|---|---|
| `thunder_near`, `thunder`, `thunder_far` | up to 900 m, between, from 2800 m on; distance / 343 m/s after the flash |
| `splash` | a wave hits something |

Wind, rain and the roar of the sea are the game's: `examples/storm_sea/scripts/weather_sound.js`
plays recipes that swell and fade, louder with `storm.strength()`.

## Spray

Every thing with walls near the water (within 140 m of the camera, at least 0.3 m high) is
watched at places along its sides. When water runs against one faster than 1.3 m/s, or a crest comes
up against a deck, drops and mist fly and the place stays wet for about a minute.
Sixteen wet places are shown at a time, the nearest and wettest. All of it is looks: nothing pushes a
body, and the checksum of a run does not depend on it.

## How exact, how expensive

The host calculates the waves (three squares of 128 x 128 points, 887, 149 and 29 m wide
and turned against each other) and hands the same numbers to the renderer, so picture and
simulation cannot drift apart. What is left is the distance between the points of the
drawn grid. Measured by `tests/test_sea_picture.cpp` with the eye 19 m up:

| Waves | Picture against `water_height`, mean | worst |
|---|---|---|
| 0.5 m | 0.6 cm | 3.7 cm |
| 3 m | 1.1 cm | 5.1 cm |
| 9 m | 1.8 cm | 10.4 cm |

A tick that asks for heights costs about 1.5 ms of one core once, however many places are
asked, a picture another 1.8 ms (build server, one core). High waves
have no mirrored pass: from 0.6 m on it fades, from 1.1 m on they show the sky and the light of lamps only.

On an RTX 3060, 1920x1080, `quality=high`, `examples/storm_sea`, against the same picture
without the sea (`dai perf`, two runs each that nothing else on the card disturbed):

| | sea itself (its share of depth and scene, mirrored pass) | the whole picture, more |
|---|---|---|
| hurricane, three views | 2.2, 2.3, 2.4 ms | 2.6 .. 3.3 ms |
| breeze (0.45) | 1.8 ms | 2.2 ms |
| calm | 3.4 ms, 1.2 of it the mirrored pass | 4.0 ms |

The rest goes to passes that find water where there was only sky (occlusion, shafts, bounce).
The level lake costs 4.9 ms in the first view. `quality=low` and `medium` have no mirrored pass.

The mirrored pass of a sea has been made coarser since (0.35 instead of half the size);
not measured again. The view under water and rooms: docs/DIVING.md.

## Code

`src/sea/` the waves, `src/game/sea/` storm, lightning, splashes and the scripts' calls,
`src/rhi_vulkan_sea.cpp` and `_storm.cpp`, `shaders/sea.vert`, `shaders/include/sea*.glsl`,
`lightning.glsl`. In C: `include/dai_sea.h`, `include/dai_storm.h`.
Tests: `tests/test_sea.cpp`, `test_sea_picture.cpp`, `agent_sea.py`.
