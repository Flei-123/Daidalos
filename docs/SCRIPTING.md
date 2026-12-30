# Behaviours and their inspector fields

A behaviour is a `.js` file in the project. Attach it to an object (drag it
from Project onto the object, or Add Component) and the editor calls `init()`
once and `frame()` every frame while the game plays.

## Fields are declarations

A top level declaration **is** a serialized field. There is no attribute to
write and no comment to keep in sync:

```js
let walkSpeed = 5;      // a float field, default 5
let maxJumps  = 2;      // an int field
let sprinting = false;  // a tick box
let playerName = "Ada"; // a text field
let _timer = 0;         // NOT a field: a leading _ is private
```

The inspector stores what you type **on the node**, not in the file - two
objects can carry the same script with different numbers - and writes the
value back **into the variable** before `init()` runs. So `walkSpeed` inside
`frame()` is the number the inspector shows, and the value in the file is only
the default. Reading `params.walkSpeed` still works and is the same value.

Only a literal counts: a string, a number, `true`/`false`. An expression has
no type the editor could guess and no value it could show, so it is skipped.

`const` fields are drawn but cannot be written back - JavaScript refuses the
assignment, quietly. Use `let` for anything you want to tune.

## Headers and descriptions

Unity's `[Header]` and `[Tooltip]`, spelled the way a comment can be:

```js
// @header Movement

// Metres per second on the ground.
let speed = 6;

// @tooltip Multiplied onto speed while Shift is held.
let sprintMul = 1.7;
```

- `// @header X` (or the C# form `// [Header("X")]`) groups everything under
  it until the next header.
- `// @tooltip X`, `// [Tooltip("X")]`, or simply **a comment line directly
  above a field** becomes the description shown when the pointer rests on that
  row.

## Object references

A reference to another object has no literal to declare it with, so it keeps
the explicit form:

```js
// @param node   followCam    // any object
// @param camera mainCam      // only objects that HAVE a Camera
```

The type is the contract, exactly as in Unity, where a field declared
`Rigidbody target` offers only rigidbodies in its picker. The types are
`node`/`object` (anything), `transform`, `camera`, `light`, `rigidbody`,
`collider`, `sprite`, `audio` and `mesh`. The field shows what it points at
with its type in brackets - `Main Camera (Camera)` - and says so when an
assignment no longer fits.

It draws as Unity's object field: the name of what it points at, and a target
button that opens a searchable list of every object in the scene. Dragging a
node from the Hierarchy onto the field works too, and clicking the field
selects what it points at.

At play time the value is the object's **name**; `scene.find(name)` turns it
into a node id.

## The explicit form, for everything else

`// @param [type] name [= default]` still declares a field and still wins over
a declaration of the same name. Types: `float`, `int`, `bool`, `string`,
`node`. It is the only way to declare a field in a `.cpp` behaviour, whose
members the editor cannot see.

## Input

```js
input.key("w")        // held? letters, digits, space, enter, escape, tab,
                      // arrows, shift, ctrl, alt
input.mouseDX()       // pixels the pointer moved THIS frame
input.mouseDY()
input.mouseButton(0)  // 0 left, 1 right, 2 middle - held?
```

The mouse is a **delta**, not a position, because that is what a look control
wants and because a position would make every script do the same subtraction.
Every script in a frame sees the same movement: the host takes it once.

`examples/scripts/player_controller.js` is the worked example - camera
relative WASD, right mouse to orbit, and a camera that sets its own rotation
as well as its position. A camera that only takes a position keeps pointing
wherever the scene left it, which looks exactly like a camera that is not
following at all.

## Playing

**Ctrl+P** starts and pauses the game, Unity's binding. Space does it too,
but **only while editing** - once the game runs, the keyboard belongs to the
game, and the first jump must not pause the editor.

## The game's own UI

**Add Component > Text (UI)** puts a label on the screen. Not in the world: it
is anchored to a corner of the picture, because a score pinned to x=1720 is
off screen the moment the window is 1280 wide.

- **Anchor** is a 3x3 grid, **Offset** nudges it in pixels from there.
- **Size** is in pixels, **Color** is the usual vector.
- A node with a Text component is normally `hidden` as well - every node here
  draws a box unless it is, and a label with a grey box behind it is not a
  label. `hidden` is the MESH renderer's checkbox and does not touch the
  label; `disabled` turns the whole object off, label included.

From a script:

```js
node.setText(self, "Score: " + score);
```

## Localisation

The Text field holds either the words or a **key**:

```
Score          <- the text, used as written
@hud.score     <- looked up in the project's string table
```

Tables live in `Assets/Strings/<code>.daistr`, one per language:

```
daidalos-strings 1
lang de
name Deutsch

hud.score   Punkte
hud.hint    Leertaste zum Springen\nZweite Zeile
```

Key, whitespace, then **the rest of the line** - so a value may contain
spaces, colons and quotes. `\n` is a line break.

**A missing key shows the key.** Never blank: a half translated build has to
stay usable and has to make its gaps obvious. And text that does not start
with `@` is not a key at all, so a label works before any table exists -
localisation is opt-in per string, which is the only way it gets adopted.

The language is a **project setting** (Settings > Project > Language), so
everyone on a team sees the same labels, and the exported game starts in it.

## UI from code

The Text and Image components are for what is **always there** - a score, a health bar. For
what comes and goes, a script declares it with `ui`:

```js
function frame() {
    let a = ui.show(ui.column({ id: "dead", anchor: "center", class: "panel", modal: true }, [
        ui.text({ text: "You died", class: "h1" }),
        ui.button({ id: "restart", text: "Restart", autofocus: true }),
    ]));
    if (a.clicked("restart")) restart();
}
```

Elements, style sheet, input, languages and the commands for agents: [UI.md](UI.md).

## The picture as a whole

```js
fx.set({ vignette: 0.35, grain: 0.04 });                      // docs/POSTFX.md
fx.set({ quality: "high", depth_of_field: true, focus_distance: 4 });
fx.flash(1, 0.2, 0.1, 0.6);   // colour and amount, fades by itself
fx.off();                     // back to what the scene's camera asks for
```

Fields left out keep their value. The second line's names are the render effects
of `docs/RENDERING.md`; an unknown name or value throws. The same text a scene's
camera starts with is `self.camera.effects`.

## Autocomplete

The script editor suggests after two characters: the engine API, and every
identifier already in the file. **Up/Down** picks, **Tab** or **Enter** takes
it, **Escape** dismisses.

It is a list of names, not a parser. A half parser is wrong on exactly the
lines you are in the middle of writing, and being confidently wrong there is
worse than offering nothing.

## The object model

`self` is an object, spelled the way Unity spells it:

```js
self.transform.position.x += 3 * state.dt;
self.transform.yaw = 90;                 // degrees
self.velocity = [0, 0, -6];
self.spin = [0, 0, 0];                   // rad/s about the world's axes
self.text = "Score: " + score;           // the Text component
if (self.grounded) self.impulse(0, 5, 0);

var cam = scene.find("Main Camera");
cam.transform.position = self.transform.position;
```

Setting **one component** writes only that one: `position.x = 10` leaves y and
z alone. That sounds obvious and is the thing a naive wrapper gets wrong.

**Every older script still works.** `self` returns its id wherever a number is
expected, so `body.setVel(self, 4, 0, 0)` and `node.setPos(self, ...)` are
unchanged. That is what `valueOf()` is for, and it is the reason the model
could be added at all rather than replacing what was there.

## Friction, surfaces and torque

A rigidbody carries how it meets the ground. The same names work in scripts,
in the scene file and in `scene.set` of the agent CLI.

| property | scene key | meaning |
|---|---|---|
| `friction` | `friction` | sticking friction, what a resting body holds with |
| `kineticFriction` | `kineticfriction` | friction while sliding, 0 = same as `friction` |
| `rollingFriction` | `rollingfriction` | resistance of a rolling body, 0.01 to 0.1 |
| `surface` | `surface` | `asphalt`, `gravel`, `grass`, `wet`, `snow`, `sand` or `ice`; replaces the three above |
| `torque` | `torque` | turning force in Nm, applied every step until changed |

A preset also carries the grip it gives the tyres of a vehicle.

## Vehicles

A vehicle is a dynamic rigidbody with `vehicle` set (the chassis) and up to
eight direct children with `wheel` set. It drives along its **-Z** axis, the
way a camera looks. A wheel node is placed where the wheel rests, needs no
rigidbody, and moves, steers and rolls with the vehicle in play. Make it a
cylinder of the wheel's size with `rotation [0,0,90]` and radius and width come
from the node. Body parts are ordinary children without a rigidbody: like any
such child of a moving body they ride along in play.

| property | scene key | meaning (0 = default) |
|---|---|---|
| `vehicle.enabled` | `vehicle` | this node is a chassis |
| `vehicle.engineTorque` | `enginetorque` | Nm, default 500 |
| `vehicle.brakeTorque` | `braketorque` | Nm per wheel, default 2000 |
| `vehicle.suspensionTravel` | `springtravel` | metres, default 0.3 |
| `vehicle.suspensionFrequency` | `springfrequency` | Hz, default 1.6 |
| `vehicle.suspensionDamping` | `springdamping` | 1 = critical, default 0.6 |
| `vehicle.antiRoll` | `antiroll` | N/m across each axle, default none |
| `vehicle.tireGrip` | `tiregrip` | a tyre holds up to this times its load (times the ground's grip), default 1.3 |
| `vehicle.tireSlide` | `tireslide` | and pushes with this once it slides, default 0.9 |
| `vehicle.antiLock` | `antilock` | ABS: the foot brake never locks a wheel that has grip, so the car stops sooner and still steers |
| `vehicle.traction` | `traction` | the engine never spins a wheel that has grip |
| `wheel.enabled` | `wheel` | this child is a wheel |
| `wheel.radius`, `wheel.width` | `wheelradius`, `wheelwidth` | default from the node's size |
| `wheel.steer` | `wheelsteer` | degrees at full steering |
| `wheel.driven` | `wheeldriven` | the engine turns it |
| `wheel.handbrake` | `wheelhandbrake` | the handbrake holds it |

```js
// drive.js on the chassis: W/S, A/D, space; on a pad the triggers, the left stick and A
function frame() {
    var d = kit.drive(self, { marks: "marks/tire.daimat", engine: "engine", skid: "skid" });
    self.text = Math.round(d.speed * 3.6) + " km/h";
}
```

`kit.drive(node, opts)` answers `{speed, throttle, steer, brake, handbrake, wheels}`:

| option | default | meaning |
|---|---|---|
| `steady` | 15 | m/s at which half of the steering is left, so that keys can drive fast |
| `turn` | 3.5 | full steering per second with keys |
| `marks` | none | a `.daimat`: tyre marks where wheels slide (`kit.tireMarks(node, material, {width, life, fade, opacity})`) |
| `engine`, `skid` | none | looping events of the bank; `engine` with the parameters `rpm` and `load` (template `engine`) |

Own pedals: `self.vehicle.drive(throttle, steer, brake, handbrake)` holds them until the
next call; steer 1 is right, throttle -1 reverses once the car stands.

`self.vehicle.speed` (m/s), `.rpm` and `.gear` read the running car. `self.vehicle.wheels`
has one entry per wheel node:

| value | meaning |
|---|---|
| `contact`, `sliding` | stands on something; is past what the tyre can hold |
| `load` | N on the ground |
| `slip`, `sideSlip` | m/s between tyre and ground, along and across the wheel |
| `travel` | m the spring is pressed in from hanging free |
| `position` | the wheel's middle, `[x, y, z]` |
| `ground` | the node below, `null` for the bare world; `ground.rigidbody.surface` names its surface |

Sliding tyres smoke and throw up loose ground by themselves (docs/TOUCH.md). An agent
drives with `script.eval` or with keys held in `sim.step`; `state.query` reports
speed, gear and every wheel's contact, sliding and load. All of it in one place to
drive: `examples/proving_ground/`.

## Terrain, water and forests

Their properties (docs/LAND.md) are read and written like all others, by name:

```js
function frame() {
    var lake = scene.find("Lake"), storm = node.getNum(lake, "water.waveStrength");
    node.setNum(lake, "water.waveStrength", Math.min(0.3, storm + 0.02 * state.dt));
    node.setVec(lake, "water.flow", 1.5, 0, 0.5);
}
```

## Fire, smoke, screens

`emitter.*` (docs/EFFECTS.md) and `screen.*` (docs/SCREENS.md) go the same way:

```js
node.setNum(scene.find("Chimney"), "emitter.rate", 0);      // the smoke that is there drifts off
node.setStr(scene.find("Monitor"), "screen.source", "BackDoorCamera");
```

## Rays and ways

`physics.raycast(from, direction, max, {ignore: self})` asks what is there,
`nav.path(from, to)` how to get there on foot. Both are described in
docs/GAME_API.md.

## Story game parts

`kit.enemy` (patrol, sight, hearing, chase), `kit.use` / `kit.door` /
`kit.lever` / `kit.pickup` (look and use, inventory), `kit.firstPerson`, `kit.hideout`,
`kit.ride`, `kit.whistle` / `kit.tuneLock`, `kit.caption`, `kit.goal`,
`kit.checkpoint` and `game.changeScene` are in docs/GAME_API.md;
`examples/night_watch/` is a small game made of them, seen from above,
`examples/whistle_peak/` a whole chapter through the visitor's eyes.

## Spawning

A behaviour has no `editor` — a game that can add arbitrary nodes and save over
the scene is a save game corrupter waiting for a typo. What it *can* do is
**copy** something an author placed:

```js
var made = scene.spawn(src, parent, "Name");  // the whole subtree, -1 refused
scene.destroy(made);                          // the node and its descendants
scene.childCount(n); scene.childAt(n, i); scene.children(n); scene.parent(n);
made.destroy();                               // the same thing on a Node
```

The copy is deep and it is the same record: the source's components, its
material stack, its collider, its behaviours **and the parameters tuned into
them** come along, because whatever is correct about the source is correct
about the copy. It keeps the source's local transform until you move it, and it
keeps the source's child *names* — rename them yourself if anything looks
things up by name.

Refused, rather than half done: an id that is not a node, a `parent` inside the
source's own subtree (the copy would be its own child), and a subtree over
`DAI_SPAWN_MAX_NODES` — that last one is what stops a spawn loop from eating the
document in a second.

This is what makes INNEN's house able to rebuild a room behind the player's
back while the game runs — see `docs/INNEN_HAUS.md`. The implementation is one
seam, `include/dai_spawn_host.inl`, included by the editor, the modelling host
and the shipped runtime, so all three mean the same thing by it.

## C++ behaviours

Same idea, in a header-only wrapper over the C function table:

```cpp
DAI_BEHAVIOUR_FRAME(api, self, dt) {
    Node me(api, self);
    float speed = me.param("speed", 6.0f);     // the inspector's value
    if (me.key('w')) me.velocity(Vec3(0, 0, -speed));
    if (me.grounded() && me.key(DAI_KEY_SPACE)) me.impulse(Vec3(0, 5, 0));

    Node cam = me.param_node("followCam");     // a @param camera field
    if (cam) cam.position(me.position() + Vec3(0, 3, 8));
}
```

`me.param()`, `me.param_text()` and `me.param_node()` are the inspector's
fields. They used to be drawn, stored and then **never handed to the code** -
which looks exactly like a setting that does nothing.

The wrapper is sugar over `dai_native_api` and nothing else: no base class, no
state, no second path into the engine. The contract stays a C struct so that a
behaviour built with one compiler cannot crash an editor built with another.

**A C++ behaviour needs a C++ compiler on PATH** (g++ or clang++). The Console
says so if there is none. The `.js` behaviours need nothing.

## UI buttons

A Button is not a fourth way to draw a rectangle. It is the **Image** (its
background) and the **Text** (its label) on the same node, plus the one thing
neither has: a reaction. Add *Button (UI)* to a node that has either.

It brightens under the pointer, darkens while held, and fires when the button
is let go **inside** it - let go somewhere else and nothing happens, which is
the only way out of a click you did not mean.

```js
// on the button's own script
function onClick() {
    print("start pressed");
}
```

`On click` in the inspector names a different function if `onClick` is taken.
The call goes to the script **on that node** - a button press is a message to
an object, not an announcement to the whole game.

Buttons only answer the pointer in the **Game** view and only while playing.
The copy drawn over the Scene view is for placing them; one that fired there
would go off every time you dragged it.

## Rich text

The Text component takes HTML-style tags, Unity's spelling:

```
<b>bold</b>  <u>underlined</u>  <s>struck out</s>
<color=#ff3355>red</color>  <color=orange>named</color>
two<br>lines
```

Anything that is not a known tag stays exactly as typed: `<3` is a heart and
`a < b` is a comparison.

There is no `<i>`. Slanting a glyph needs a slanted glyph and the atlas holds
one shape per character - put an italic `.ttf` in the Text component's **Font**
field instead. Bold is drawn out of the one face by striking it twice, a hair
apart; it is not a real bold cut and does not pretend to be one.


## The editor and the exported game run the same script

A behaviour is loaded the same way in `examples/editor_demo.cpp` (Play) and in
`examples/runtime_main.cpp` (the shipped game):

1. the file is evaluated,
2. `include/dai_prelude.h` installs the object model, and `self` becomes a
   `Node` for the object the behaviour is on,
3. the inspector's fields arrive as `params`, **typed** - `float`/`int` as a
   number, `bool` as a boolean, `string` and every node reference as a string,
4. `init()` runs once, `frame()` every frame with `state.dt` set.

That list is written down because for a while it was only true in the editor.
The runtime bound five of the twelve node functions, no play host and no
prelude, so an exported game had no `self`, `input.key()` and `body.setVel()`
did not exist, `node.setNum()` silently did nothing, and every field arrived as
a string - which made `typeof v === "number"` false and every tuned number fall
back to its default. A game that is subtly different from what the editor
showed is worse than one that does not start; `tools/innen_walk.py` walks a
player through three rooms in the real runtime to keep it honest.


## Including files

Every behaviour runs in its own JS context, so a game that is more than one
file pulls its other files in with `include`:

```js
include("oj_rules.js");
include("lib/math.js");
```

- The path is relative to the project's `assets/` folder, never to the file
  that calls `include`. In the exported game it is read out of the archive, so
  an include that works in the editor works in the shipped build.
- The file is evaluated in the caller's global scope: its functions, `var`s and
  top level `let`/`const` are visible to the caller and to every file included
  after it.
- Each path runs once per behaviour. A second `include` of the same path
  returns `true` without evaluating it again, so two files may both include a
  shared helper.
- An absolute path, a `..` segment, a backslash or a drive letter throws
  `include: bad path`.
- A missing file, a syntax error or a top level throw raises an `Error` whose
  message names the file (`include oj_rules.js: ...`), so the runtime log says
  which file broke. A file that failed is not marked as included.

A host that does not bind it (`dai_script_bind_include`) leaves `include`
undefined.

## Gamepad

`input.key("e")` is also true for the pad button that stands for it, and
`input.pad()` reads sticks and triggers. Table: `docs/GAME_API.md`, Gamepad.

## Saving

`store` keeps strings between runs, one file per key:

```js
store.set("job1", JSON.stringify(game));   // true / false
var text = store.get("job1");              // the string, or null
store.remove("job1");                      // true / false
```

- A key is 1 to 48 characters of `A-Z a-z 0-9 _ -`. Anything else throws
  `store: bad key`.
- A value is a string of up to 256 KiB (UTF-8). `set` answers `false` for a
  larger one and leaves the old value alone.
- A key becomes `<save dir>/<key>.sav`. A write goes to `<key>.tmp` first and is
  renamed over the old file, so a crash never leaves half a save behind. The
  directory is created on the first write.

Where the save dir is:

| host | save dir |
|---|---|
| runtime | `--save-dir DIR`, else `$DAI_SAVE_DIR`, else `<project dir>/saves`, else `<exe dir>/saves/<title of the game>` |
| editor | `<project>/saves` |

Two prefixes never reach the disk. Behaviours use them to tell each other
things, and a rewind rebuilds them like the rest of the run:

| key | lives |
|---|---|
| `run-...` | as long as the run, across scene changes |
| `scene-...` | as long as the scene |

The runtime prints `save dir: <path>` once at start-up. The shared
implementation is `include/dai_store_host.inl`; a host that does not call
`dai_script_bind_store` leaves `store` undefined.
