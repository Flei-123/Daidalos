# Sound and music

How an agent makes music and effects with `dai` (CLI and MCP tools of the same
names). Everything is rendered offline by the Aulos studio at 48 kHz and is
repeatable: same input and seed, same bytes. Full format reference (score keys,
note suffixes, patch keys): `docs/STUDIO.md` in the Aulos repository.

## The loop: write, build, check, look

```
dai music.build project=game score=music/theme.score out=build/theme.wav stems=build/theme
dai sound.check project=game file=build/theme.wav score=music/theme.score stems=build/theme picture=build/theme.png
```

`sound.check` replaces ears: read `problems`, `lufs`, `loudness_range_lu`,
`wrong_notes`, `click_times`, `silent_gaps` and look at the picture (spectrogram
with a loudness strip). A clean report means nothing is measurably broken, not
that it is good. Nobody hears the result unless a person listens: say so.

`dai music.instruments` lists what can play. Recorded instruments need the
library once (`tools/fetch_library.py` in Aulos, about 1.2 GB, VSCO 2 CE, CC0,
its readme asks for credit; then `dai music.library`). Without it only the
synth presets play.

## Templates that are checked

`docs/sound/*.score`: copy one, change key, chords, lines.

| file | use | character | LUFS |
| --- | --- | --- | --- |
| `orchestra.score` | theme, menu, victory | strings carry, horns answer, harp moves | -16 |
| `hybrid_trailer.score` | trailer, boss | braam + riser -> drop with brass and drums | -13 |
| `ambient.score` | exploring, calm | pads, sparse bell and flute, loops | -22 |
| `horror.score` | dread | low drone, tremolo cluster, heartbeat, loops | -21 |
| `chase.score` | action | 152 bpm ostinato, ducked synth bass, loops | -15 |

## Writing a score

```
tempo 96
key Dm
seed 4                      # other seed, other performance
humanize 7 0.06             # ms, strength: never leave strings on a grid
master lufs=-16 reverb=2.4 predelay=30
chords Dm Bb F C            # one per bar

inst vc  = cellos send=0.3  # name = instrument; declare every name used twice
inst vc2 = cellos

section a 4 chords="Dm Bb F C"
 dyn p<f
 vc @spic: arp "1 5 8 5" step=1/8
 vc2:      hold voices=1 bass
 horns:    d3:2 f3 | bb3:4 | a3:2 c4 | g3:4
 drums:    kick "X...x..." snare "....X..." step=1/8
```

Lines are a melody (`note:beats`, `[chord]:beats`, `r`), `hold`, `arp`, `hits`
or a drum pattern. `once` plays a drum line one time, `end` places it at the end
of the section (cymbal swell into the next one).

## What makes it sound good

**Layers.** Every section needs a floor (basses, tuba or `sub_bass`), a middle
that holds the harmony (violas, horns, pads), one melody and, for drive, one
rhythm (`@spic` ostinato or drums). Do not give everything to one register:
melody an octave above the holding voices. Double a melody at the octave
(horns + violins) for the big moment, not before.

**Form.** Start with two or three tracks and add per section. Change something
every 4 or 8 bars. Lead into a new section with `crash`: `swell "X---" end`,
`riser` or a timpani/snare roll, then hit with `crash`, `sub_drop` or `braam`.
End on a long chord.

**Dynamics.** Write them: `dyn p<f` per section, `(mf<ff)` per track. A piece
that is loud from the start cannot get bigger. `loudness_range_lu` below 4 means
flat (fine for a chase, wrong for a theme).

**Space.** `master reverb=` 1.5 tight action, 2.5 orchestra, 4 ambient.
`send=` moves a track back (horns and bells far, drums and bass dry). `pan`
and the default orchestra seating spread the instruments; `width=` opens pads.
Low instruments stay in the middle.

**Mixing.** Short notes use `@spic`/`@stac`, never a clipped sustain. Let the
kick push the bass down (`duck=drums:6`). `lowcut=` on everything that is not
bass. Keep one sub source at a time. Set the loudness with `master lufs=`
(-13 trailer, -16 music, -22 ambient), never by writing everything `ff`.

## Reading the check

The reference balance is real orchestra recordings. Electronic and dark music
is meant to leave it (more sub in trailer and horror, less air in ambient):
judge those lines, or pass `profile=none`. Fix these always: clicks, gaps in the
middle, clipping, `wrong_notes`, a file shorter than the score.

## Effects

**Recordings first.** Synthesized noise and sines are heard as exactly that: a
chain, a fire or a whistle made of them sounds like a test tone. For anything
that exists in the real world take a recording (`asset.search source=fsd50k`,
CC0) or an instrument of the music library, and cut it with a `sample` layer:

```
dai asset.search source=fsd50k words="rusty gate"
dai asset.import source=fsd50k id=394673 project=game
dai sound.build  project=game name=gate recipe='{"duration": 2.5, "layers": [
  {"source": "sample", "file": "game/assets/library/fsd50k/394673/394673.wav",
   "start": 0.0, "length": 2.5}]}'
```

Templates and synth layers are for placeholders and for things nobody can record.

```
dai sound.build project=game name=door_open template=door seed=3 variations=4
dai sound.templates template=impact size=2          # the recipe, ready to edit
dai sound.build project=game name=spell recipe_file=sounds/spell.json
```

Templates: `impact whoosh riser engine laser door thunder footstep`, shaped by
`size tone length seed`, `rpm` (engine), `surface` (footstep: stone wood gravel
grass metal). `variations` makes takes the bank picks from, so repeats do not
sound mechanical. The event lands in `assets/audio/bank.json`, which the game
loads; a behaviour plays it with `audio.play("door_open")`.

A good effect has three layers: a **transient** (short noise or a recorded drum,
first 30 ms), a **body** (the recognisable pitch or resonance) and a **tail**
(noise or room that dies away). Own recipe:

```json
{"duration": 1.2, "tail": 1.0, "peak": -1,
 "layers": [
   {"source": "white", "attack": 0.001, "decay": 0.08, "sustain": 0,
    "filter": "highpass", "cutoff": 2500},
   {"source": "fm", "fm_ratio": 1.41, "fm_index": [[0, 6], [0.6, 0.5]],
    "freq": [[0, 880], [0.6, 220]], "decay": 0.8, "sustain": 0, "gain": -4},
   {"source": "sine", "freq": [[0, 110], [0.4, 45]], "decay": 0.6, "sustain": 0}
 ],
 "fx": [{"type": "reverb", "decay": 1.8, "mix": 0.3}]}
```

## Music that follows the game

A score with `loop` and one tempo becomes layers of a music set:

```
dai music.build project=game name=chase score=music/chase.score fade_beats=2 \
    layers='[{"tracks":["vc"],"from":0},{"tracks":["drums","bass","timp"],"from":0.4},
             {"tracks":["vln","horns","tpt"],"from":0.75}]' \
    stingers='[{"name":"caught","file":"caught.wav","quantize":"beat"}]'
```

```js
audio.music("chase", 0.2);        // starts
audio.intensity(distance < 8 ? 0.9 : 0.5);   // layers change on the next bar line
audio.stinger("caught");          // on the next beat
audio.musicStop(2);
```

An `audio` source in a scene with autoplay and the set's name starts it without
a script. Stinger files lie next to the bank (`sound.build ... dir=` or any wav).

Proof of what happened: `dai state.events` lists every change (`kind` `music`,
bar and active layers, on the game tick). `dai sound.record` records the mix:

```
dai sound.record project=game            # start, then sim.step ...
dai sound.record project=game out=build/run.wav
```

## Events: variants, switches, layers, chains, mix states

The bank is Aulos' own; all keys are in `aulos/README.md`. An unknown key,
target, bus or event name stops the bank from loading and names the entry.
Events without a recipe are declared by command (refused if the bank would not
load):

```
dai sound.declare project=game entry='{"name":"step","switch":{"group":"surface","default":"wood",
    "cases":{"wood":"step_wood","snow":"step_snow"}}}'
dai sound.declare project=game list=buses entry='{"name":"ambience","parent":"sfx"}'
dai sound.declare project=game list=states entry='{"name":"chase","fade":0.6,
    "buses":{"ambience":{"volume":0.45,"lowpass":2500}}}'
```

Sample events also take `cooldown`, `delay` (`0.2` or `[0.1,0.4]`), `fade_in`,
`random_start` and `no_repeat` (default true).

## From behaviours

```js
var engine = audio.play("engine", { follow: car });   // stays on the node
audio.param(engine, "rpm", 3000);                     // declared "parameters"
audio.volume(engine, 0.5); audio.pitch(engine, 1.1);
audio.play("step", { switch: { surface: "snow" } });
audio.state("chase", true);                           // fades by the bank's time
audio.bus("sfx", { volume: 0.8, effects: [{ type: "eq", bands: [{ type: "highpass", freq: 80 }] }] });
audio.send("sfx", "hall", 0.3);
```

All functions: `include/dai_script_audio.h`. Without `audio.listener` the camera listens.

## Walls and halls

A 3D sound finds its way around what stands between it and the ear, and the longer
that way is than the straight line, the duller it gets: a pole changes nothing, a
pillar a little, an open door beside the line up to a third, a wall without any
opening within 4 m everything. Ways around one corner are found, not around two in a
row. 24 rays per tick, shared by all sounds; the mixer glides (`src/game/sound_path.*`,
`tests/test_sound_path.cpp`). A node with
`reverb.enabled 1` is a reverb zone: `reverb.size` (the box, m),
`reverb.decay` (s), `reverb.level` (share of the `sfx` bus), `reverb.fade` (m
outside the box until it is gone). Only the `sfx` bus and its children reach a
zone.

`dai sound.voices` lists what is playing (event, bus, volume, muffling) and why
recent sounds did not start or were cut off.

## Pause

While the game is paused every sound stands still and goes on at the same place
afterwards. Music (the `music` bus and music sets) goes on at half its volume, and what
`paused()` of a behaviour starts is heard.

## Speech and song made by the engine

Aulos has its own synthesizer (German and English): no network, no GPU, the
same input gives the same samples on every platform. It sounds like an old
computer. For voices that sound like people use `tools/make_voice_lines.py`
(recorded ahead of time, played with `kit.say`).

```js
const line = voice.say("@intro.closed", { voice: "speaker", follow: speaker });
const info = voice.info(line);     // {seconds, words: [{start, end, text}], mouth, mouthRate}
voice.sing([["D5", 3, "Dai"], ["B4", 3, "sy"], ["r", 1]], { voice: "1961", tempo: 90 });
audio.volume(line, 0.5);           // the handle is an ordinary sound
```

- `voice`: `default`, `1961` (tube model), `robot`, `speaker`, `gibber`, or an
  object like the files in `aulos/voices/`. `lang`: `de`/`en`, default the game's.
- All options of `audio.play` work (`volume`, `pitch`, `bus`, `follow`, `at`).
- The game needs a sound bank (any `sound.build` or `sound.declare` makes one).
- Each different line is synthesised once and kept; a game can hold 512.
- From the command line: `voice.speak` and `voice.sing` write a wav and return
  the word times; `lips=true` adds the single sounds and the mouth curve.
