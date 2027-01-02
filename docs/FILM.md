# Films

One text file, one command, a video with sound.

```sh
dai film.render project=Trailer film=trailer.film out=look.mp4 samples=1   # quick look: grainy light, rough edges
dai film.render project=Trailer film=trailer.film out=trailer.mp4          # the film: motion blur, clean edges
```

You cannot watch the result, so work like this. Say what a shot is about in film
words ("Shots in film language") and let the engine place camera and lamps.

0. `film.plan brief=brief.txt out=trailer.film` writes a first film from an idea.
1. `film.info` - does the file parse, how long is it.
2. `film.sheet out=sheet.png` - first, middle, last picture of every shot. **Look at it**
   (`guides=true` draws thirds and the subject's box).
3. `film.check` - what is wrong or looks amateurish, each with a remedy
   ("Checks"). `every=0 size=160` looks at three small pictures per shot, quickly.
4. `film.render shot=<name>` while working on one shot, the whole film last.

`.mp4` needs ffmpeg (`DAI_FFMPEG` names it); give `out=` a folder instead and
you get `f00000.png ...` and `audio.wav`.
The bit rate has a ceiling of 0.42 bits per pixel, which only grainy films reach; those alone
do not come out byte for byte the same twice.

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
| `<node>.<property>` | every name `scene.set` knows: `transform.rotation` (degrees), `transform.position/scale`, `light.intensity/color`, `light.width/height` (area lamps), `water.waveStrength/flow/color` (docs/LAND.md), `emitter.rate/wind/glow` (docs/EFFECTS.md), `screen.source/brightness/tube` (docs/SCREENS.md), `renderer.enabled`, `material`, `node.asset`, `face.expression/amount/look/jawOpen` (docs/PEOPLE.md) |
| `env.<name>` | the scene's environment: `exposure`, `fog`, `fog_color`, `ground_fog`, `sky_brightness`, `ambient`, `rain`, `wet` |
| `fx.<name>` | render effects (docs/RENDERING.md): `bloom_strength`, `vignette`, `grain`, `aberration`, `night_vision`, `quality` |
| `<node>.aim` | a point or `@Node`: turns a lamp (the front of any node) to it |
| `<node>.anim` | a clip of a skinned model (`flap`); `anim_speed`, or `anim_time` to key its seconds. A new word fades in over `anim_fade` seconds (0.25, 0 cuts) |
| `<node>.anim_upper` | a second clip for the spine and above (`idle_lantern` on a walk); `none` ends it |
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
through a lens that is a little open: what lies behind a face goes soft, a wide picture stays sharp.
`effects fstop=2.8` opens it further, `fstop=11` closes it, `cam.focus 0` keeps everything sharp.
`effects look=lamplight` is for warm lamps in the night, `look=plain` shows the scene
as it is with everything sharp; the line works for the film and inside a shot, and anything named beside it wins
(`effects look=lamplight grain=0`). Recordings and footage start plain. The looks are listed in docs/POSTFX.md.
Fog in the colour of the sky costs one line in the scene: `air.haze` without colours (docs/LAND.md).

**Beats**: `pulse <target> <amount> <times | on <mark> | every=1beat> [decay= attack=]`
adds to the value and fades away.

**Sound**: `music <file> [at= offset= volume= fade_in= fade_out= duck=]`,
`sound <event> <times | on <mark>> [volume= pitch=]` from the project's sound
bank (or `bank <file>`). The finished mix is brought to -16 LUFS with its peaks below
-1 dB, so volumes only say what is louder than what; `loudness -14` (before the first
shot) is as loud as the web plays anything, -23 is television.

**Recordings** (a screen, a billboard): `video <material> <file|folder>
[at= offset= speed= end=hold|loop fps= white= aspect=]`, see below.

**Titles**: `say <start> <end> [options] words`, `style <name> options`, see below.

**Speech**: `say <start> <end> by=<node> voice=<file.wav> words` moves a person's mouth, see "Somebody speaks".

**Footage**: `footage <file|folder> [at= offset= speed= end= fps=]` in a shot, see below.

**Colour**: `fx.gamma`, `fx.lift`, `fx.contrast`, `fx.saturation`, `fx.warmth`, `fx.tint`, see below.

**Blur**: `blur samples=8 shutter=0.5` in the file (that is the default) or `samples=` on the command. A picture
is gathered from that many moments while the shutter is open (half of the time to the next one, as in cinema),
and each is smeared up to the one after it: eight are enough however fast something moves. More of them make
the noise of soft shadows and mirrors finer. What eight leave of the grain of
mirrored light is filtered out of the gathered picture (`denoise`, docs/RENDERING.md "Traced reflections").

**Studio light**: area lamps (docs/LIGHTING.md) and `effects quality=ultra reflection_rays=4`. Metal and gloss
live off what they mirror: a large lamp out of the picture, its edge moving over the product.

## Shots in film language

No coordinates: name the subject, the engine puts the camera where a camera
operator would, free of walls, ground and water, and sets focus. The same file
gives the same pictures.

```
shot anna - +2bar
  frame Anna size=close angle=left height=eye lens=75 at=0.33 move=push speed=3%
  light Anna style=rembrandt ratio=4 color=warm
shot reply - +2bar
  frame Ben over=Anna size=medium        # over her shoulder
shot both - +2bar
  frame Anna,Ben size=full               # two in one picture
```

`frame <node[.joint]>[,<second>]`: `Nora`, `Nora.head`, `Anna,Ben`.

| Option | Values (default) |
|---|---|
| `size=` | `extreme_wide`, `wide`, `full`, `medium` (default), `close`, `detail` |
| `angle=` | degrees round the subject from the way it looks, + to its left, or `front`, `left` (35), `right`, `profile_left`, `profile_right`, `back_left`, `back_right`, `back` |
| `height=` | `eye` (default), `low`, `knee`, `high`, `top`, `dutch` |
| `move=` | `static` (default), `push`, `pull`, `pan`, `tilt`, `track`, `orbit`, `crane`, `handheld`, `whip`, `reveal` (from behind something), `dolly_zoom` |
| `speed=` | per second: % of the distance (push, pull 3) or picture (pan 7, tilt 6, track 8, crane 10), degrees (orbit 6); `handheld` strength in % (100) |
| `lens=` | mm (by size: 24, 28, 35, 50, 75, 90) |
| `at=` | 0..1 across the picture (a third, with room where the subject looks) |
| `over=` | node whose shoulder the camera looks over |
| `toward=` | node the subject talks to, off screen |
| `side=other` | cross the line between two on purpose |
| `focus=deep` | everything sharp (otherwise the closer, the softer the background) |

`track`, `orbit`, `handheld`, `whip` and `dolly_zoom` go with a moving subject,
`pan` and `tilt` turn after it. If the asked place is blocked, the camera takes
the nearest free one and `film.check` says so (`moved`, `blocked`).

`light <node[.joint]> style=<style> [ratio= color= power= side=left|right]` puts
set lamps around the subject, as seen from the camera, for this shot only.

| `style=` | |
|---|---|
| `soft` (2:1), `hard` (4:1) | natural, product / contrast |
| `rembrandt` (4:1), `window` (4:1) | faces, drama |
| `under` (8:1), `torch` (16:1), `moon` (6:1) | horror, night |
| `rim` (8:1), `silhouette` | edge from behind / shape only |

`ratio=` is key to fill (2 natural, 4 drama, 8 and more horror), `color=` is
`warm`, `neutral`, `cool`, `moon` or `r,g,b`. The scene's own light stays.

### From an idea to a file

```
genre horror                  # horror, action, product, dialogue, nature, mood
scene scenes/room.daidalos    # head lines of a film pass through
music music/cue.mp3
step Anna seconds=6 mood=calm
step Anna seconds=4 partner=Ben important=1
say Did you hear that?
step Anna,Ben seconds=5
```

`step <node[,second]> [seconds= mood= partner= scene= important=1 moving=1]`,
moods `calm happy tense dark scary epic lonely mystery`; `tempo` as in a film
(the genre has one). `film.plan` picks sizes, angles, moves and light and cuts
on the beat. The result is an ordinary film: change any line.

### People who move

- A clip with a travel speed (every library walk) follows the way the node has
  gone: ease, curves and stops need nothing else. A stop ends in a closing step
  into the model's `idle` clip. `anim_speed` or `anim_time` switch that off.
  A shot that begins mid-walk needs `warmup=`, or he sets off in the first picture.
- Footsteps are not a recording: each foot that lands is a touch
  `touch_<ground>_step` (`dai touch.sounds`, the film needs `bank`).
- `face.look` changes take time: the eyes are there in 0.1 s, the head turns in
  0.4 to 0.7 s.

### Checks

| Finding | |
|---|---|
| `black`, `burnt`, `flat` | nothing to see, or everything equally bright |
| `inside`, `under`, `blocked`, `moved` | the camera or the asked place |
| `subject`, `small`, `headroom`, `hidden` | lost, tiny, head cut or too much air, over 15 % of what the picture shows of it covered |
| `background`, `soft` | subject melts into what is behind, or out of focus |
| `repeat`, `axis`, `exposure`, `beat` | between shots: same picture twice, line crossed, brightness jump, cut off the beat |
| `speed`, `flicker`, `jerk` | too fast for the eye |
| `slide` | a flat foot creeps more than 2 cm at over 10 cm/s: no `anim_speed`/`anim_time` on a walk, node turned the way it goes |
| `treadmill` | the same while the node stands: walking on the spot |
| `snap` | a head turns more than 240 degrees a second (10 a picture at 24), or the eyes more than 700 |
| `title`, `sound`, `video` | unreadable title, wrong length, missing recording |

Meant on purpose: in that shot, `allow <finding>: <why>`.

Two complete films without a coordinate: `examples/film_language/`.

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

## Somebody speaks

```
style default lang=de                                   # all lines are German
music music/room.mp3 duck=0.4
shot anna - +2bar
  frame Anna over=Ben size=medium
  say 0.4 3.6 by=Anna voice=voices/anna_1.wav Hast du das auch gehört?
  say 4.2 6 by=Ben caption=off Unter dem Boden.         # heard over her shot, no caption
  say 6 8 voice=voices/narrator_1.wav                   # a voice from nowhere
```

| Option of `say` | | default |
|---|---|---|
| `by=` | the node that speaks: a person of the kit (docs/PEOPLE.md) or any model with the shapes `viseme_*` | nobody |
| `voice=` | the recording (`.wav`), starts with the line; music steps back to `duck=` (0.4) while it lasts | silent |
| `volume=` | of the recording | `1` |
| `lang=` | `de` or `en`: the sounds of the words | `en` |
| `caption=off` | said without a caption | `on` |

The mouth follows the recording, and with the words beside it exactly. Without `voice=` the
words alone move it, so a film can be staged first and spoken later; a `voice=` whose file is
missing stops `film.render`. Lips
close for m, b and p; a track of your own on `Anna.face.viseme_aa` wins. Look and mood are
other tracks: `Anna.face.expression`, `.amount`, `.look` (docs/PEOPLE.md).

`film.info` lists the lines with their real length, to cut the shots to them; `film.check`
reports a voice that outlasts its caption or the film, or that music and sounds beside it
swallow (`voice`).

Voices that sound like people: `tools/make_voice_lines.py cast.json --film <project> <film>`
designs one per speaker from a description and records every `voice=` that is still missing.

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

- **One idea per shot**, 1.5-4 s; shorter as the tension rises, longest last.
- **Sizes**: open wide (where are we), go close (what matters), end wide. Two
  shots in a row differ in size, or in angle by 30 degrees or more.
- **Moves**: one per shot, slow. A push says "look", a pull "now you know".
- **Height**: low = powerful, high = small.
- **Light**: never light everything; the first picture must still read.
- **Structure**: hook in 2 s, build, peak, release. Cut on the beat and on motion.
- **Text**: one title at a time, at least 1.5 s.

## Templates

`film.plan` writes these; by hand they look like this. Replace the node names.

```
tempo 100                     # product: detail, reveal, turn, hero
shot tease - +2bar fade_in=0.8
  frame Product size=detail angle=left height=high move=orbit speed=7
  light Product style=soft
shot reveal - +2bar
  frame Product size=full move=reveal
  light Product style=rim
shot turn - +2bar
  frame Product size=medium move=orbit
shot hero - +3bar fade_out=1.5
  frame Product size=full angle=front height=low move=push speed=2%
  say 1 end The name
```

```
tempo 140                     # action: where, chase, moment, title
shot world - +2bar
  frame Hero size=extreme_wide height=high move=push
shot chase - +1bar
  frame Hero size=full angle=back height=low move=track speed=0
shot slow - +1bar speed=0.25
  frame Hero size=close angle=profile_left move=handheld
  light Hero style=hard
shot title - +2bar fade_out=1
  frame Hero size=wide angle=front height=low
  say 0.3 end size=0.12 y=0.5 TITLE
```

A dialogue is `over=` in turn, then `size=close toward=` for what matters; `say ... by=` moves the lips
(`examples/film_language/room.film`).
