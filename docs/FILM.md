# Films

One text file, one command, a video with sound.

```sh
dai film.render project=Trailer film=trailer.film out=look.mp4 samples=1   # quick look: grainy light, rough edges
dai film.render project=Trailer film=trailer.film out=trailer.mp4          # the film: motion blur, clean edges
```

You cannot watch the result, so work like this:

1. `film.info` - does the file parse, how long is it.
2. `film.sheet out=sheet.png` - first, middle, last picture of every shot. **Look at it.**
3. `film.check` - black or burnt pictures, camera in objects or
   under the ground or water, lost subjects,
   flicker, jolts, cuts off the beat, sound of the wrong length.
4. `film.render shot=<name>` while working on one shot, the whole film last.

`.mp4` needs ffmpeg (`DAI_FFMPEG` names it); give `out=` a folder instead and
you get `f00000.png ...` and `audio.wav`.

## The file

One statement per line, `#` starts a comment. Lines after a `shot` belong to it.

```
size 1920x1080                 # before the first shot: the whole film
fps 30
tempo 96 4                     # beats per minute, beats per bar
scene scenes/studio.daidalos
music music/cue.mp3 fade_out=1
effects quality=ultra
mark drum 2bar 2bar+2beat 3bar
mark kick every=1bar from=2bar to=6bar    # or a repeating one

shot open 0 2bar fade_in=1
  cam.eye 0,1.6,7 0,1.2,5.5     # first value at the start, last at the end
  cam.target @Laptop+0,0.4,0    # follows a node
  cam.lens 50
  env.exposure 0.6 50%:1.1      # time:value
  Lamp.light.intensity 10 30
  pulse Lamp.light.intensity 25 on drum decay=0.2
  say 0.5 2.5 Made by one AI

shot logo 2bar 4bar dissolve=0.5 subject=Logo
  cam.orbit @Logo
  cam.angle -40 40
  cam.radius 7 6
```

**Times**: `2`, `2s`, `3beat`, `2bar`, `2bar+1beat`, `50%`, `end-0.5`; inside a
shot they count from its start (`mark` counts from the film's).

**Shots**: `shot <name> <start> <end>`, without gaps; `-` = where the last one
ended, `+2bar` = that long. Options: `scene=`, `fade_in=`, `fade_out=`,
`dissolve=`, `subject=<node>`, `warmup=<s>` (simulate before the first picture),
`speed=0.25` (slow motion of physics, particles and clips; the camera keeps its
speed). Every shot starts its scene fresh.

**Tracks**: `<target> <value> <value> ...`; a value is a number, `x,y,z`, a
word or `@Node+x,y,z`, with `time:` in front when the spacing is not even.
`ease=smooth` (default: gentle start and stop, never past a key), `linear`,
`in`, `out`, `hold` (jumps). Tracks before the first shot (or after `global`)
run over the whole film.

| Target | |
|---|---|
| `<node>.<property>` | every name `scene.set` knows: `transform.rotation` (degrees), `transform.position/scale`, `light.intensity/color`, `light.width/height` (area lamps), `water.waveStrength/flow/color` (docs/LAND.md), `renderer.enabled`, `material`, `node.asset` |
| `env.<name>` | the scene's environment: `exposure`, `fog`, `fog_color`, `ground_fog`, `sky_brightness`, `ambient`, `rain`, `wet` |
| `fx.<name>` | render effects (docs/RENDERING.md): `bloom_strength`, `vignette`, `grain`, `aberration`, `night_vision`, `quality` |
| `<node>.aim` | a point or `@Node`: turns a lamp (the front of any node) to it |
| `<node>.anim` | a clip of a skinned model (`flap`); `anim_speed`, or `anim_time` to key its seconds |
| `cam.eye/target` | position and look-at |
| `cam.lens` / `cam.fov` | focal length in mm (full frame) / vertical degrees |
| `cam.focus` | metres or `@Node`: that is sharp, the rest blurs |
| `cam.orbit/angle/radius/height` | circle around a point |
| `cam.shake`, `cam.shake_rate`, `cam.seed` | hand held, metres |
| `cam.roll`, `cam.near`, `cam.far` | tilt in degrees, clip planes (0.1 / 500) |

**Beats**: `pulse <target> <amount> <times | on <mark> | every=1beat> [decay= attack=]`
adds to the value and fades away.

**Sound**: `music <file> [at= offset= volume= fade_in= fade_out=]`,
`sound <event> <times | on <mark>> [volume= pitch=]` from the project's sound
bank (or `bank <file>`).

**Recordings** (a screen, a billboard): `video <material> <file|folder>
[at= offset= speed= end=hold|loop fps= white= aspect=]`, see below.

**Text**: `say <start> <end> [size=0.05] [y=0.86] [color=r,g,b] words`.

**Blur**: `blur samples=8 shutter=0.5` in the file (that is the default) or `samples=` on the command.

**Studio light**: area lamps (docs/LIGHTING.md) and `effects quality=ultra reflection_rays=4`. Metal and gloss
live off what they mirror: a large lamp out of the picture, its edge moving over the product.

## Recordings on a material

A screen capture plays on any material: the name a model gives it
(`book14silver.screen` in the laptop's `.glb`) or a `.daimat` path a node wears.

```
scene scenes/desk.daidalos
video book14silver.screen recordings/desktop.mp4 at=1bar end=hold   # before the first shot: runs through the cuts
shot reveal 0 2bar
  cam.eye 0,1.4,4 0,1.3,3.2
  cam.target @Lid
shot close 2bar 4bar
  cam.target @Lid
  cam.lens 85
  video book14silver.screen recordings/typing.mp4 speed=1.5         # this shot plays another one
```

- The source is a video file (read through ffmpeg) or a folder of numbered
  PNG/JPEG pictures (`fps=`, else the film's); the path is relative to the
  project.
- `at=` is when it starts (inside a shot: from the shot's start), `offset=`
  where in the recording, `speed=` how fast. Before `at=` the first picture
  stands. It follows film time, not `speed=` of a slow motion shot.
- At its end it holds the last picture; `end=loop` starts over. Without an
  `end=`, `film.check` reports a recording that runs out before its shot.
- The screen is its own light: the picture keeps its colours at any
  `env.exposure` (so fade with `fade_in=`/`fade_out=`, not with the exposure).
  `white=` (0.9) is how bright its white comes out.
- Like real glass it still reflects the room: a bright sky lifts its darks by
  a few of 255 steps. In a dark set the colours are exactly the recording's.
- With `effects quality=ultra` mirrors and glossy tables show the running
  recording too, picture for picture, also when the screen itself is out of the
  picture. A `reflection.box` keeps the screen dark, since its picture is taken
  once per shot: that is what lower levels and matt surfaces reflect.
- The screen lights nothing around it. For its shimmer on a desk or a face put a
  weak area lamp in front of it.
- The picture keeps its shape: what does not fit the surface is bordered black.
  A `.glb` tells its surface's shape; give `aspect=16:9` for a `.daimat`, which
  otherwise stretches the picture over its UVs.
- Every film picture shows exactly one recording picture, also with `samples=8`:
  text is never a mix of two. A jump shows what playing shows.
- For readable small text record at about the size the screen has in the film
  and get close: a 1920 wide capture on a screen 600 pixels wide is too fine.

## Craft, short

- **One idea per shot.** 1.5-4 s; shorter as the tension rises. Longest shot last.
- **Sizes**: open wide (where are we), go close (what matters), end wide or
  still. Never two shots in a row of the same size and angle.
- **Lens**: 24-35 mm for space and speed, 50 neutral, 85+ for products and
  faces. Close + long lens + `cam.focus` looks expensive.
- **Moves**: one move per shot, slow and in one direction. A push in says "look",
  a pull out says "now you know", an orbit shows off. `cam.shake 0.02` only for
  action. A still camera is fine.
- **Composition**: subject a third off centre, looking or moving into the free
  space. Camera low = powerful, high = small.
- **Light**: never light everything. A strong key from the side, a coloured rim
  from behind, little fill. Start dark enough to have somewhere to go, but the
  first picture must still read (check the sheet: the subject's outline visible).
- **Cuts on the beat**: give `tempo`, time shots in `bar`/`beat`. Cut on motion.
- **Structure**: hook (first 2 s show something worth staying for), build (shorter
  shots, more light, pulses on the drums), peak, release (hold, fade out).
- **Exposure**: 0.45 is normal daylight, not 1. A washed out sheet means lower
  `env.exposure` and `fog`; white text needs a darker background.
- **Close-ups**: leave `subject=` out when the frame is meant to cut the subject.
- **Text**: at most one line at a time, on screen at least 1.5 s.

## Templates

### Product trailer (about 30 s)

```
tempo 100
scene scenes/studio.daidalos
effects quality=ultra
music music/cue.mp3 fade_out=1.5
blur samples=6 shutter=0.5
shot tease 0 2bar fade_in=0.8            # a detail, very close, shallow focus
  cam.lens 90
  cam.eye 1.2,0.6,1.4 0.8,0.6,1.5
  cam.target @Product+0.3,0.2,0
  cam.focus @Product
shot reveal 2bar 4bar                    # pull out, light comes up
  cam.lens 45
  cam.eye 0,0.9,3 0,1.4,6
  cam.target @Product
  env.exposure 0.5 1.1
shot turn 4bar 6bar subject=Product      # orbit
  cam.orbit @Product
  cam.angle -45 45
  cam.radius 6
  cam.height 1.5 0.8
shot hero 6bar +3bar fade_out=1.5        # still, low, name
  cam.lens 60
  cam.eye 0,0.5,7 0,0.6,7.4
  cam.target @Product+0,0.4,0
  say 1 end The name
```

### Game trailer

```
tempo 140
mark hit 1bar 2bar 3bar
effects quality=high vignette=0.3
music music/drive.mp3
blur samples=8
shot world 0 2bar fade_in=0.5            # where
  cam.lens 28
  cam.eye 40,18,40 25,9,25
  cam.target @Hero
shot chase 2bar 3bar subject=Hero        # action, behind the hero
  cam.eye @Hero+0,2,6
  cam.target @Hero+0,1,0
  cam.shake 0.05
  cam.shake_rate 3
shot slow 3bar 4bar speed=0.25           # the moment, in slow motion
  cam.lens 70
  cam.eye @Hero+4,0.5,2
  cam.target @Hero
  pulse env.exposure 0.6 every=1beat decay=0.15
shot title 4bar 6bar fade_out=1
  cam.eye 0,4,14
  cam.target 0,3,0
  say 0.3 end size=0.12 y=0.5 TITLE
```

### Cutscene (dialogue)

```
effects quality=high
shot two 0 4                             # both, to place them
  cam.lens 35
  cam.eye 0,1.6,5
  cam.target 0,1.2,0
  say 0.5 3.5 Anna: We are late.
shot anna 4 7 subject=Anna               # over Ben's shoulder
  cam.lens 70
  cam.eye @Ben+0.5,1.7,0.6
  cam.target @Anna+0,1.5,0
  cam.focus @Anna
shot ben 7 10 subject=Ben                # the other side of the same line
  cam.lens 70
  cam.eye @Anna+-0.5,1.7,0.6
  cam.target @Ben+0,1.5,0
  cam.focus @Ben
```

Stay on one side of the line between two people, or left and right swap.
