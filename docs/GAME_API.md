# Building a game with an agent

No editor needed: write behaviours, play them with `sim.step`, jump around in
time, let the bot test them, and hold the scene to a budget and a style.

A complete small story game (doors, key, lever, guard, two scenes, gamepad) with
nothing but behaviours and `scene.add`: `examples/night_watch/`. A chapter of four
scenes in first person: `examples/whistle_peak/` (its README warns: reading it spoils
the story). The parts:
creatures, looking and using, changing scenes, gamepad, rays, ways and the
playtest bot, each in a section below.

Behaviours of different nodes share no variables. They talk through `kit.flag`,
the inventory and `store` keys starting with `run-` or `scene-`
(docs/SCRIPTING.md, Saving). Every other key is a file: written each frame it slows the
game down, and `playtest` warns about it. `script.eval` and `sim.step` inputs are both
recorded, so evaluate nothing between two seeks that should replay the same run.

## The run as data

Every run is deterministic: seed + inputs rebuild any moment of it.

| command | does |
|---|---|
| `sim.seek tick=600` | goes to a tick; backwards replays from the start, the recorded inputs after it stay |
| `state.save out=bug.state.json` | writes seed, store, inputs and a checksum |
| `state.load file=bug.state.json` | rebuilds that moment, also after a code change (`match:false`) |

A new input after a seek replaces the recorded future. Script variables are not
saved: they are rebuilt by replaying, so loading a late tick takes its time.

## `game.*` in behaviours

| call | does |
|---|---|
| `game.player(node, "walk"\|"look"\|"fly"\|"held", facing, look)`, `game.objective(node, words)` | tells the playtest bot what to steer where; `kit.walk`, `kit.firstPerson` and `kit.fly` call it. `look` = `{pitch, turn, eyes}`: radians it looks up, radians per mouse pixel, the camera |
| `game.win(reason)`, `game.lose(reason)`, `game.progress(0..1)`, `game.over()` | the outcome |
| `game.save(slot)`, `game.load(slot)`, `game.hasSave(slot)`, `game.restart()` | saves are state files |
| `game.freeze(ticks)`, `game.shake(strength, ticks)`, `game.burst(preset, x, y, z)` | hit stop, camera shake, particles (`hit`, `dust`, `sparkle`, `explosion`); what burns or smokes for longer is a node (docs/EFFECTS.md) |
| `game.tick()` | the current tick |

`feel="off"` or `feel="shake=off hitstop=off particles=off sound=off"` on
`sim.start` switches the feedback off.

## `kit.*`: ready made parts

| call | does |
|---|---|
| `kit.walk(self, {speed, jump, facing, run, sneak, steps})` | WASD/arrows, space jumps, shift runs, C sneaks; steps make noise |
| `kit.firstPerson(self, {camera, speed, run, sneak, jump, eyes, duck, sensitivity, maxPitch, steps})` | the player's own eyes (below); `{yaw, pitch, height}`. A body for mirrors and shadows: docs/MIRRORS.md |
| `kit.walk`/`kit.firstPerson` in deep water | they swim and dive by themselves; `dive: {air, breath}`, `kit.breath(self)`; `water.depth/room/opening`, `kit.leak` (docs/DIVING.md) |
| `kit.fly(self, {speed, boost, turn, climb, mouse, yaw})` | A/D turn, W climbs, S dives, shift boosts |
| `kit.drive(self, {marks, engine, skid})`, `kit.tireMarks` | a vehicle from keys or pad ([SCRIPTING.md](SCRIPTING.md#vehicles)) |
| `kit.follow(camera, target, {distance, height, yaw, behind, smooth, clear, lean, turn})`, `kit.lookAt(node, [x,y,z])` | camera; `clear: 0.3` keeps it that many metres in front of walls, `lean: true` turns it over with the target (a car in a loop), `false` back upright, in `turn` seconds |
| `kit.enemy(self, {target, route, ...})` | a creature: patrols, notices, chases, searches, gives up (below) |
| `kit.goTo(self, node or [x,y,z], {speed, reach})` | walks around walls; `going`, `there` or `blocked` |
| `kit.tentacle(node, {target, wrap, path, retract})` | a long arm that idles, reaches, winds round things, follows a curve and draws back without passing through the scene (FIGURES.md) |
| `kit.spline(node, points, {chain})` | spline rig: a chain of joints lies on the curve through nodes or points (FIGURES.md) |
| `kit.way(node)`, `kit.figure`, `kit.melee`, `kit.gun`, `kit.cruise`, `kit.director` | ways, bodies, close combat, pacing: [FIGURES.md](FIGURES.md) |
| `kit.clip(node, name, {once, speed, fade, upper})` | plays a clip of its model; another name switches to it and the pose left behind dies out (`fade` 0.25 s, 0 cuts). `upper`: a second clip for the spine and above. True when a `once` clip has ended |
| `kit.push(node, x, y, z)` | a blow in m/s: hair, hems and tail swing and the body rocks. False when nothing on the node gives way |
| `kit.hit(node, {freeze, shake, burst, sound})` | the whole answer to a hit |
| `kit.menu(title, items)` | a list to choose from with keys, pad or mouse, returns the chosen item |
| `kit.gameMenu(opts)` | title, pause and settings of a whole game (below) |

A whole dragon:

```js
function frame() {
    kit.fly(self);
    kit.follow(scene.find("Camera"), self, { behind: true });
    game.objective(scene.find("Ring"));
}
```

## Title, pause and settings

```js
var MENU = { title: "My Game", slot: "progress", start: "scenes/first.daidalos",
             languages: [["de", "Deutsch"], ["en", "English"]], defaults: { language: "de" } };
function frame() { if (kit.gameMenu(MENU)) return; /* play */ }
function paused() { kit.gameMenu(MENU); }
```

One node of every scene makes both calls. A new run stands still behind the title (New game,
Continue when `slot` holds a run, Settings, Quit). Escape, or leaving the window, pauses:
Resume, last checkpoint, Settings, back to the title, Quit. Settings are language, picture
quality, bounced light, brightness, full screen, volume, music and looking speed; only what
`defaults` names or the player chose is applied, everything else stays as the scene has it.
The run is written to `slot` by itself at checkpoints, new items and scene changes.

Runs an agent starts (`sim.start` and everything built on it) skip title and pause, so that
the world moves; `menu=true` makes such a run stop for them as for a player.

While the game is paused no tick passes and only `paused()` of behaviours runs. Sounds
stand still ([SOUND.md](SOUND.md#pause)), and once the picture has come to rest the world is
not drawn again, only what the menu puts over it; a change of the scene, the camera or the
effects draws it anew. The playtest
bot, films and replays have no menu to wait at: `game.pause()` answers false there, and what a
menu writes during a pause is not part of a replay.

`moveFloors()` runs every tick before `frame()`: move lifts, boats and planks there, and riders
are in place when `frame()` looks ([MOVING.md](MOVING.md): riding, `kit.lift`, `kit.gangway`,
`kit.valve`, hinged doors, floating).

| call | does |
|---|---|
| `game.pause(on)`, `game.paused()`, `game.pauseAsked()` | stand still and go on; `pauseAsked` once after the window lost the player |
| `game.quit()` | ends the shipped game |
| `game.keep(slot)`, `game.kept(slot)`, `game.recall(slot)`, `game.forget()` | the run (items, flags, checkpoint) as one value of `store`; `kept` and `recall` are false without one, or if its scene is not in this game; after `forget` load the scene again (`game.changeScene`), its behaviours remember what they announced |
| `game.language(code)`, `game.volume("all"\|"music"\|"effects", gain)`, `game.fullscreen(on)` | what a menu changes |
| `kit.loadSettings(defaults)`, `kit.choose(name, value)`, `kit.setting(name, fallback)` | the player's choices, kept on the disk |

## First person

```js
function init() { kit.arrive(self); }
function frame() {
    var eyes = scene.find("Eyes");              // a camera with the tag MainCamera
    kit.firstPerson(self, { camera: eyes });
    kit.use(self, { from: eyes });              // what the eyes look at
}
```

`kit.cutscene.play(file, {skip, hold})`, `.update({player})`, `.stop()`, `.status()` play a
film file in the running game (docs/FILM.md "In the game").

Mouse or right stick looks, W goes where it looks, shift runs, C ducks. `eyes` (1.1) and
`duck` (0.4) are the height of the camera above the body's origin. The body keeps its
size, so make it no higher than a ducked player: 0.5 x 0.9 x 0.5 m passes under anything
above 1 m, and the head stays down as long as something is above it. How high the head is
counts for `kit.enemy`: ducked behind a crate it is not seen.

## Creatures: senses and behaviour

Call every frame and act on what it returns:

```js
function frame() {
    var e = kit.enemy(self, { target: scene.find("Player"), route: [[-6, 0, -4], [6, 0, -4]] });
    if (e.reached) game.lose("caught");
}
```

It returns `{state, changed, sees, reached, spot}`; `spot` is where it thinks
the target is.

| `state` | what it does | leaves it |
|---|---|---|
| `patrol` | walks `route` round and round, stands without one | sight or a noise |
| `investigate` | walks to what it glimpsed or heard, looks around | `lookTime` of nothing |
| `chase` | runs after the target | `memory` seconds without sight |
| `search` | tries spots around the last known one | `searchTime` |
| `giveup` | walks back to its route (or where it started) | arriving |

| option | default | meaning |
|---|---|---|
| `speed`, `chaseSpeed` | 1.8, 3.5 | m/s |
| `reach` | 1.2 | m at which `reached` is true |
| `sight`, `fov`, `near` | 12, 110, 1.2 | m, degrees; closer than `near` needs no angle |
| `eyes` | 0.5 | m above the node's origin |
| `notice` | 0.25 | s in view before it chases; shorter glimpses are only investigated |
| `hearing` | 1 | factor on the reach of noises |
| `memory`, `lookTime`, `searchTime` | 1, 2, 8 | seconds |

| call | does |
|---|---|
| `kit.sees(viewer, target, {range, fov, eyes, top, near})` | cone, distance and walls (rays) |
| `kit.noise(node or [x,y,z], radius, kind)` | something audible within `radius` m: sneaking 1.5, walking 6, running 14 |
| `kit.hears(listener, ear, {hearing, muffle, eyes})` | loudest new noise `{at, radius, kind, by}` or `null`; `ear` is `{}` kept by the caller; walls halve the reach |

| `kit.turn(node, yaw, pitch)` | stands it that way, in radians; yaw 0 looks along -Z, pitch may be left out |
| `kit.posture(node, top, hidden)` | how high its head is above its origin, and whether it is out of sight; `kit.firstPerson` says it |
| `kit.say("@key", {at, seconds, range})` | a spoken line: caption and, where the string table has `key.sound`, that recording in the player's language (`audio.play("@key.sound")`) |
| `voice.say(text, {voice})`, `voice.sing(notes)` | speech and song made by the engine at run time (docs/SOUND.md) |
| `kit.sound(node or [x,y,z], {play, radius, kind, caption, seconds})` | one call for a sound that counts: heard by the player, by creatures, and read (below) |

`kit.walk` and `kit.firstPerson` make footstep noises by themselves. To hear them, pass
`steps: "step"`: each foot that comes down plays the bank's switch event `step` with `surface` set to the touch
material of the floor (`metal wood stone earth snow`, docs/TOUCH.md; also `physics.matter(node)`),
quieter when sneaking. Declare it with `sound.declare` (docs/SOUND.md); a bank without the event
stays silent. The feet follow the way really gone, not a clock: a faster walk steps faster and
longer, against a wall there are none. `kit.steps(self)`, asked by the behaviour that walks, answers `{foot, way, pace}` (0 or 1, 0..1 of
the step, m/s) for what moves with them, like a swaying camera: a foot comes down at `way` 0.
Figures that play a walk clip are heard by the clip's own feet (docs/TOUCH.md). Make your own noise
for doors, thrown things or a radio.

### Hiding, sitting, riding

| call | does |
|---|---|
| `kit.hideout(self, {text, leave, seat})` | on an empty node: used, the player is inside and unseen; used again, out. True while inside |
| `kit.ride(self, {stops, speed, fall, seat, exit, needs, text})` | used, it takes the player along the points `stops` and lets go at `exit`; `fall` 0..1 is how much of a roller coaster it is. `waiting`, `riding`, `done` |
| `kit.hold(node, {seat, exit, hidden})`, `kit.letGo()`, `kit.heldBy()` | what both are made of: the player sits at `seat` of the node, looks around, cannot walk |

## Looking at things and using them

The thing says what it is, the player looks. Both halves run every frame:

```js
// on the door (a kinematic body)
function frame() { kit.door(self, { needs: "red key", slide: [2.2, 0, 0] }); }
// on the key
function frame() { kit.pickup(self, { item: "red key" }); }
// on the player
function frame() {
    kit.walk(self);
    kit.use(self);              // hint on screen, E uses
}
```

| call | does |
|---|---|
| `kit.use(player, {from, eyes, range, aim, key, hint})` | returns `{target, text, locked, progress, used}`; `from` is a camera node for first person, else the body looks along its heading |
| `kit.usable(self, {text, hold, needs, locked, gives})` | makes a thing usable; returns `used`, `locked` or `null` |
| `kit.forget(node)` | it cannot be used any more |
| `kit.door(self, {needs, slide, seconds, hold, open, close, locked})` | true while open; unlocking is kept; audible |
| `kit.lever(self, {flag, on, hold, needs, text})` | true while on; `flag` mirrors it |
| `kit.pickup(self, {item, text, hold})` | into the inventory, out of the scene |
| `kit.give(item)`, `kit.has(item)`, `kit.take(item)`, `kit.items()` | the inventory |
| `kit.flag(name)`, `kit.flag(name, value)` | named states of the run |

| `kit.missing(spec)`, `kit.usables()`, `kit.announce(node, spec)` | for a new kind of thing: what is lacking for it, all of them, one more |

`needs` is an item or a list of them. `extra: true` on a pickup says that nothing depends
on it (a collectable), so the playtest bot leaves it.

The key to use is the nearest thing in the middle of the view within `aim` (25)
degrees and `range` (2.5) metres that no wall hides. `hold` is in seconds.

## Tunes, captions and the thread of a story

```js
var blown = kit.whistle(self, { item: "whistle" });                             // player, every frame
kit.clue(self, { tune: "sls", item: "gate tune", text: "@look" });              // a picture
kit.tuneLock(self, { tune: "sls", needs: ["whistle", "gate tune"], flag: "gate" });   // the lock
```

| call | does |
|---|---|
| `kit.whistle(self, {key, item, long, pause, quiet, loud, shortSound, longSound, hint})` | a tap of F is a short, quiet note, holding it (0.35 s) a long, loud one; each is a noise. `{note, notes}` |
| `kit.tuneLock(self, {tune, range, needs, flag})` | opens for good when its tune (`s` and `l`) is blown within `range`. `needs` is not enforced: it tells help and bot what a player must have found out |
| `kit.clue(self, {tune, item, text})` | used, it shows the notes and gives the knowledge as `item` |
| `kit.drawTune(x, y, tune, lit)` | notes as dots and bars |
| `kit.caption(text, {seconds, at, range})`, `kit.captions(self)` | words for what can be heard, `"@key"` for the project's language; the second one, on the player, draws them |
| `kit.goal(node, text)` | the one thing to do now, for the player as words and for the bot as objective |
| `kit.checkpoint(self, player, radius)`, `kit.retry()` | an empty node to pass; back to the last one. What was found, opened and learnt stays |

## Parts of a world

`kit.parts.load(name)` / `unload` / `auto` / `state` / `ready`, and `kit.lift` floors with
`part`: scene files that load while the game runs ([STREAMING.md](STREAMING.md)).

## Changing scenes

```js
// on the player of every scene
function init() { kit.arrive(self); }
// wherever the passage is
game.changeScene("scenes/cellar.daidalos", { spawn: "Entry" });
```

| call | does |
|---|---|
| `game.changeScene(scene, {spawn})` | at the end of this tick the other scene is loaded and its behaviours start |
| `game.scene()`, `game.spawn()` | the loaded scene; the spawn name asked for, or `null` |
| `kit.arrive(self)` | moves to the node named `spawn` (make it `kind=empty`) |
| `kit.keep(node, value)`, `kit.keep(node)` | what a thing should remember about itself for the next visit |

- A scene is always loaded fresh. What travels: the inventory, flags,
  `kit.keep` (doors, levers and pickups use it), progress and every `run-` store
  key. Things are told apart by scene and **node name**.
- Ticks run on; rewind, saves and replays work across changes.
- A scene that does not exist is a script error and the run stays where it is.

## Gamepad

The first pad plugged in (XInput on Windows, evdev on Linux) plays every game
written for the keyboard, because its buttons also count as keys:

| pad | also counts as | in the kit |
|---|---|---|
| `pad-a` | `space`, `enter` | jump, choose |
| `pad-x` | `e` | use |
| `pad-b` | `c` | sneak |
| `pad-lb` | `shift` | run, boost |
| `pad-start` | `escape` | menu |
| `pad-up/down/left/right` | the arrow keys | walk, menu |
| `pad-y` | nothing | whistle |
| `pad-rb`, `pad-back`, `pad-ls`, `pad-rs`, `pad-lt`, `pad-rt` | nothing | free for the game |

- `input.pad()` is `{connected, lx, ly, rx, ry, lt, rt}`; sticks -1..1 with
  right and **down** positive, triggers 0..1, dead zones already applied.
- `kit.walk` and `kit.fly` use the left stick; a gentle tilt walks slowly and
  quietly. The right stick adds to `input.mouseDX()`/`DY()`.
- Without a device: `sim.step pad=[lx,ly,rx,ry,lt,rt] hold=["pad-x"]`. Pad
  input is on the timeline like keys, so replays and saves repeat it.

## `physics.*`: rays

`physics.raycast(from, direction, maxDistance, {ignore, sensors, fixed})` returns the
nearest hit `{node, point, normal, distance}` or `null`. `node` is `null` for
a hit without one. `ignore` takes a node or a list; each counts with its
children, so pass `self` to look out of your own body. Triggers are passed
through unless `sensors: true`, whatever physics can push with `fixed: true`. Points are `[x, y, z]`. From C:
`dai_raycast_filtered()` in `include/dai_query.h`.

`physics.matter(node)` names its touch material (`node` null: the ground of the scene).

## `water.*`, `storm.*`: sea and weather

`water.height(x, z)` is the surface at a place now, waves included, `water.at(x, z)` also how
fast it rises. `storm.blend(strength, seconds)`, `storm.strength()`, `storm.wind([place])`,
`storm.strike(x, z)`: docs/SEA.md.

## `nav.*`: walking around things

The walkable ground comes from the collision of the scene, terrain included.
**Static** bodies are floor and wall, **kinematic** bodies (doors, lifts) block
the ground where they are right now, **dynamic** bodies and triggers are not
seen. Move a door aside and the way is open on the next question.

| call | does |
|---|---|
| `nav.setup({cellSize, radius, height, step, slope, min, max})` | in `init()`; defaults 0.25, 0.35, 1.8, 0.4 m, 45 degrees |
| `nav.path(from, to)` | `{complete, points}` after `from`, or `null`; points or nodes |
| `nav.nearest(point)` | the walkable point next to it, or `null` |
| `nav.role(node, "obstacle"\|"ignore"\|"auto")` | overrides what the motion type says |

`complete: false` means the path ends at the reachable point nearest the goal.
To check a level: `nav.path from=Player to=Exit`, `nav.map out=ground.png
from=.. to=..` (grey ground, red blocked, black nothing, yellow path) and
`nav.info` (size, bake time, checksum). The answer depends only on the world's
state, so replays and rewinds get the same one. From C: `include/dai_nav.h`.

## Playtest bot

`playtest out=findings/` plays the scene three times: `goal` heads for the
goals, `random` mashes keys, `idle` does nothing. Findings:

| kind | means |
|---|---|
| `unreachable` | no way to the goal, or a thing does not answer; the message says what is missing |
| `stuck` | the goal bot does not get away from a spot, detours included |
| `too_hard` | the goal bot loses or never wins |
| `too_easy` | random or idle play wins |
| `script_error` | a behaviour threw |
| `over_budget` | a limit of the budget was broken |

Each finding has the tick, a picture and a state file for `state.load`.

The run of the `goal` bot also lists `milestones`: each new objective with its tick and, with
`out=`, a picture of what the player saw then (`width=`/`height=` for its size). Ticks / 60 are
the bot's seconds; the pictures show whether a person could tell where to go.

**Where the goal bot goes.** `game.objective(node)` in a behaviour (change it as
the story moves on), or `goals=["Stairs","Exit"]`: node names dealt with in
order, a usable one is used, any other is walked up to. It walks on the same
ground as `nav.path`, hops up steps, holds `E` as long as a thing asks and
follows `game.changeScene`. While the way is shut it uses what it can reach:
first things that `give` an item (keys), then doors and levers, so a level with
a key behind a locked door needs no more than the goal behind it. What did not
help once it uses again, up to three times, when nothing else is left.

It knows only what a player could: in first person it turns the view and aims at
what it uses, it blows a tune once it carries what the lock `needs`, and rides to
the end. It sneaks near creatures that look for the player (`kit.enemy`), waits
while its way leads into their view, goes from one `kit.hideout` to the next and
runs when chased. Caught is not the end if the game goes on (`kit.retry`).

Make your level testable:
- `game.player()` (`kit.walk`, `kit.firstPerson` and `kit.fly` call it);
- things the bot should work are `kit.usable` ones (`kit.door`, `kit.lever`,
  `kit.pickup`, `kit.clue`, `kit.ride` are), tunes `kit.tuneLock`;
- a passage (stairs, exit) is a `kind=empty` node with a behaviour that reacts
  to the player being near.

Limits: it does not throw or lure, does not work out an order of switches beyond
trying them again, does not read, and only walks to named goals in the scene it is in.

## Budget: `<scene>.budget.json`

Next to the scene, e.g. `scenes/main.budget.json` for `scenes/main.daidalos`. Any of:

```json
{ "triangles": 200000, "draw_calls": 300, "texture_mb": 128, "gpu_ms": 8 }
```

`perf` answers with `gpu_pass_ms` (time per render pass), `budget.over` and `budget.skipped`; `gpu_ms` is skipped on a
software renderer, where it only measures how busy the machine is. As a test
that turns red (`checks/budget.json`, run with `check`):

```json
{ "steps": [ { "cmd": "perf", "args": { "ticks": 120 }, "expect": { "budget.over": [] } } ] }
```

## Style: `<project>/style.json`

```json
{ "palette": ["#66804d", "#e64d33"], "palette_tolerance": 0.12,
  "sun_intensity": [0.8, 1.6], "object_size": [0.1, 60],
  "texels_per_metre": [64, 512] }
```

`style.check` lists every node that breaks a rule. In `checks/`:
`{ "cmd": "style.check", "expect": { "count": 0 } }`.

## Power, flashlight and eyes

`kit.powered(n)`, `powerChanged()`, `kit.power.*`, `kit.flashlight` and
`kit.eyes`: docs/POWER.md.

Structures that collapse, craters and fire over the ground (`kit.breakable`, `kit.crater`, `kit.wildfire`): docs/DESTRUCTION.md.
