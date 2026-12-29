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
ended, `+2bar` = that long. Options: `scene=`, `fade_in=` with `from=r,g,b`,
`fade_out=` with `to=r,g,b`, `dissolve=`, `subject=<node>`, `warmup=<s>` (simulate before the first picture),
`speed=0.25` (slow motion of physics, particles and clips; the camera keeps its
speed). Every shot starts its scene fresh.

**Tracks**: `<target> <value> <value> ...`; a value is a number, `x,y,z`, a
word or `@Node+x,y,z`, with `time:` in front when the spacing is not even.
`ease=smooth` (default: gentle start and stop, never past a key), `linear`,
`in`, `out`, `hold` (jumps). Tracks before the first shot (or after `global`)
run over the whole film.

| Target | |
|---|---|
| `<node>.<property>` | every name `scene.set` knows: `transform.rotation` (degrees), `transform.position/scale`, `light.intensity/color`, `light.width/height` (area lamps), `water.waveStrength/flow/color` (docs/LAND.md), `emitter.rate/wind/glow` (docs/EFFECTS.md), `screen.source/brightness/tube` (docs/SCREENS.md), `renderer.enabled`, `material`, `node.asset` |
| `env.<name>` | the scene's environment: `exposure`, `fog`, `fog_color`, `ground_fog`, `sky_brightness`, `ambient`, `rain`, `wet` |
| `fx.<name>` | render effects (docs/RENDERING.md): `bloom_strength`, `vignette`, `grain`, `aberration`, `night_vision`, `quality` |
| `<node>.aim` | a point or `@Node`: turns a lamp (the front of any node) to it |
| `<node>.anim` | a clip of a skinned model (`flap`); `anim_speed`, or `anim_time` to key its seconds |
| `cam.eye/target` | position and look-at |
| `cam.space` | a node whose frame eye and target are in ("In the game") |
| `cam.lens` / `cam.fov` | focal length in mm (full frame) / vertical degrees |
| `cam.focus` | metres or `@Node`: that is sharp, the rest blurs; 0 = all sharp. Without it the camera focuses on its subject, see "Look" |
| `cam.orbit/angle/radius/height` | circle around a point |
| `cam.shake`, `cam.shake_rate`, `cam.seed` | hand held, metres |
| `cam.shift` | moves the picture up behind the lens, in halves of its height: a high horizon with upright walls |
| `cam.roll`, `cam.near`, `cam.far` | tilt in degrees, clip planes (0.1 / 500) |

**Look**: every film wears `look=cinema`: a little contrast, grain, vignette and bloom, and the
camera focuses on the subject of the shot (`subject=`, else the node of `cam.target` or `cam.follow`)
up to 25 m away. `effects look=lamplight` is for warm lamps in the night, `look=plain` shows the scene
as it is with everything sharp; the line works for the film and inside a shot, and anything named beside it wins
(`effects look=lamplight grain=0`). Recordings and footage start plain. The looks are listed in docs/POSTFX.md.
Fog in the colour of the sky costs one line in the scene: `air.haze` without colours (docs/LAND.md).

**Beats**: `pulse <target> <amount> <times | on <mark> | every=1beat> [decay= attack=]`
adds to the value and fades away.

**Sound**: `music <file> [at= offset= volume= fade_in= fade_out=]`,
`sound <event> <times | on <mark>> [volume= pitch=]` from the project's sound
bank (or `bank <file>`).

**Recordings** (a screen, a billboard): `video <material> <file|folder>
[at= offset= speed= end=hold|loop fps= white= aspect=]`, see below.

**Titles**: `say <start> <end> [options] words`, `style <name> options`, see below.

**Footage**: `footage <file|folder> [at= offset= speed= end= fps=]` in a shot, see below.

**Colour**: `fx.gamma`, `fx.lift`, `fx.contrast`, `fx.saturation`, `fx.warmth`, `fx.tint`, see below.

**Blur**: `blur samples=8 shutter=0.5` in the file (that is the default) or `samples=` on the command. A picture
is gathered from that many moments while the shutter is open (half of the time to the next one, as in cinema),
and each is smeared up to the one after it: eight are enough however fast something moves. More of them make
the noise of soft shadows and mirrors finer.

**Studio light**: area lamps (docs/LIGHTING.md) and `effects quality=ultra reflection_rays=4`. Metal and gloss
live off what they mirror: a large lamp out of the picture, its edge moving over the product.

## In the game

The same file plays inside the running game, on the scene as it stands:

```js
function init()  { kit.cutscene.play("film/arrival.film", { skip: "space", hold: 1 }); }
function frame() {
    kit.cutscene.update({ player: self });          // captions, sounds, skip bar
    kit.firstPerson(self, { camera: scene.find("Eyes") });
    kit.captions(scene.find("Eyes"));
}
```

While it plays, behaviours read no key, mouse or pad. `say` lines become captions
(`say 1 3 @voice.anna` also speaks, `kit.say`), `sound` lines play from the sound
bank, tracks write into the running scene, `fx.*` and `effects` apply except
`quality=` and `antialias=`. Ignored in the game: `scene`, `size`, `speed=`,
`warmup=`, `dissolve=`, fades, `music`, `video`, `footage`, title styles and the
default look. The `scene` line is still needed to render the file as a film;
the renderer in turn ignores `from_player=` and `to_player=`.

The sequence is counted in ticks: a save, a replay and a rewind arrive at the
same state. Holding the skip key fast forwards it behind shut eyes, so nothing
is left out. `kit.cutscene.status()` answers `{playing, done, time, length,
shot, held, skipping}`, `kit.cutscene.view()` where the picture looks from.

| Shot option | |
|---|---|
| `blink=<s>` | the cut into this shot is a blink: lids close before it, open after it |
| `tired=1` | heavy lids that fall late, open halfway, sag and open again |
| `from_player=<s>` | ease from the player's view into the shot's |
| `to_player=<s>` | ease, at the end of the shot, back into the player's view: no jump |

`cam.space <node>` reads `cam.eye` and `cam.target` in that node's frame (give
plain numbers, not `@Node`), so the camera rides a boat and tilts with it.
The eyelids are the effect `fx.lids` (0..1), usable as a track of its own.
Example: `examples/arrival`.

## Cameras that follow

No rail metres by hand: name the node and the kind of ride.

```
shot run 0 3
  cam.follow Car1
  cam.move chase                 # chase, low (just above the ground), flyby, impact
  cam.frame Rider,Arch           # these stay in the picture, too
```

| | |
|---|---|
| `cam.follow` | the node |
| `cam.move` | `chase` behind it, `low` close over the ground, `flyby` stands and lets it rush past, `impact` stands low at the side and shakes with its touches (docs/TOUCH.md) |
| `cam.radius`, `cam.angle`, `cam.height`, `cam.lens` | change the move's own: metres, degrees (0 behind, 90 right), metres, mm |
| `cam.frame` | comma separated nodes; the lens widens, then the camera steps back, until all fit |

`flyby` and `impact` place themselves where the node is in the middle of the
shot. Jumping to a moment gives the same picture as playing up to it.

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

## Titles

```
style default font=fonts/InterDisplay-SemiBold.ttf tracking=-0.035;-0.018 shadow=0.65 enter=rise,blur enter_time=0.7 exit=blur exit_time=0.22
style head size=0.082 y=0.14

say 1.9 4.4 style=head pace=0.11 Every computer makes you choose.
say 30.1 31.9 align=right x=0.94 y=0.45 size=0.132 pace=0.07 Runs\nLinux apps.
say 66 73.2 size=0.19 y=0.16 enter_time=1.8 XoffiOS
say 67.4 73.2 size=0.061 y=0.33 ground=0.8 pace=0.12 Everything runs here.
```

A title is drawn onto the finished picture, after grade and motion blur, at the
picture's own size: it stays sharp in 4K. Its times count like a track's (film
times before the first shot, shot times inside one). `\n` starts a new row. A
`style` line names options several titles share; the one called `default` holds
for every title, `style=` picks another, the line's own options win.

| Option | | default |
|---|---|---|
| `font=` | `.ttf` or `.otf` in the project; each weight is a file of its own | the system's UI font |
| `size=` | font size as a part of the picture height | `0.05` |
| `x=`, `y=` | place as a part of the picture; `x` is where `align` holds on, `y` the middle of all rows | 6 % margin, `0.86` |
| `align=` | `left`, `center`, `right` | `center` |
| `color=` | `r,g,b` of 0..1 | white |
| `opacity=` | 0..1 | `1` |
| `tracking=` | extra letter spacing in font sizes, the font's kerning applies anyway | `0` |
| `leading=` | row height in font sizes | `1.1` |
| `shadow=`, `soft=` | strength 0..1 and blur (in font sizes) of the shadow | `0.6`, `0.14` |
| `ground=` | 0..1: a dark band from the text to the nearer picture edge | `0` |
| `enter=`, `exit=` | `fade`, `rise`, `blur` (comma list, the last two fade too) or `cut` | `fade` |
| `enter_time=`, `exit_time=` | seconds each word takes to arrive / the title takes to leave | `0.25` |
| `pace=` | seconds from one word to the next | `0` |

`size`, `x`, `y`, `tracking`, `opacity` and `color` may change while the title
stands: keys separated by `;`, written like a track's values (`y=0.5;0.45`,
`opacity=0:0;0.4:1;end:0.6`). Their times count from the title's start.

`film.check` reports titles that reach outside the picture, lie on top of each
other, or do not stand whole long enough (a quarter second per word, at least
0.4 s).

## Colour and cuts

```
shot voice 26 34
  fx.gamma 0.24                  # brighter midtones for the whole shot
  fx.contrast 0.12
  fx.saturation 0:-1 2:0         # comes out of black and white
shot logo 34 40 fade_in=0.4 from=0.85,0.96,1        # a flash: from a colour
shot end 40 44 fade_out=0.75 to=0,0,0
```

`fx.gamma`, `fx.lift` (blacks), `fx.contrast`, `fx.saturation`, `fx.warmth` (1 late
sun, -1 moonlight) and `fx.tint` (magenta, below 0 green) are changes: `0`
leaves the picture alone (`saturation -1` is black and white; ffmpeg's
`eq=gamma=1.24` is `gamma 0.24`). They are render effects like any other, so
`effects gamma=0.1` in a shot holds for that shot and a track changes inside it;
the next shot starts from the film's value again. Titles are not graded.

A shot changes with a hard cut, `dissolve=` (the shot before runs on beneath),
or through a colour: `fade_out= to=` on one side, `fade_in= from=` on the
other. Fades cover the titles too.

## Footage

```
shot flight 0 12
  footage parts/flight.mp4 offset=2 end=hold
  fx.gamma 0.1
shot card 12 14 fade_in=0.3
  footage parts/endcard.png
  say 0.3 end size=0.06 y=0.8 Coming soon
```

A shot with `footage` shows a finished video, picture or folder of numbered
pictures over the whole frame instead of a scene (black bars where the shapes
differ), so parts made elsewhere are joined in the same film file. It takes
`fx.*` tracks, titles, fades and dissolves; `at=`, `offset=`, `speed=`, `fps=`
and `end=` mean the same as for a recording on a material. A video's own sound
is not taken over: name it with `music <file> at=`.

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
- **Text**: one title at a time, on screen at least 1.5 s; over a busy or bright
  picture give it `ground=` or more `shadow=`.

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
