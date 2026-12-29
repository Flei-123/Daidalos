# Figures: ways, bodies, close combat and the director

Everything here is scene data plus kit calls, so it works over the CLI and MCP
(`scene.add` with `props`, `script.write`).

## Special ways

A way is a node (usually `kind=empty`) with these properties; the grid stays the
way of walking, ways join what the grid cannot.

| property | meaning |
|---|---|
| `way.kind` | `stairs`, `ladder`, `vent`, `jump`, `ledge`, `lift` |
| `way.points` | `"x y z, x y z, ..."` about the node, floor points from one end to the other |
| `way.height` | room inside (m); taller walkers do not fit; 0 = anybody |
| `way.lift` | kind `lift`: name of the `kit.lift` node; without power the way is gone |
| `way.oneway` | 1 = only from the first point to the last |

A lift way has four points: waiting place, cabin here, cabin there, way out. A walker
steps in and out only when the door of a `kit.lift` is fully open, also when the door
waits for a part that loads (docs/STREAMING.md).

Who may take what is a value of the walker, never code:

```js
kit.goTo(self, goal, { speed: 2, can: ["ladder", "vent"], height: 0.6 });
kit.enemy(self, { target: player, can: ["stairs", "jump"], height: 1.8 });
kit.way(self);      // { kind, posture, leg, to } while on a way, else null
```

A walker without `can` only walks. While it takes a way the body is carried
along the points. On a floor that moves (a kinematic body with its solid
children) paths are found on a grid of the floor's own.

## Bodies: `kit.figure(node, options)`

Call once per frame for a node whose `node.asset` is a skinned model.

```js
kit.figure(self, {
    legs:  [{ bones: ["thigh_l", "knee_l", "ankle_l"], at: [-0.12, 0] }, ...],
    hands: [{ bones: ["shoulder_l", "elbow_l", "wrist_l"], at: [-0.2, 0.55, -0.3] }, ...],
    head: "head", look: player, clip: "walk", upper: { from: "spine", clip: "aim" },
    stride: 0.55, lift: 0.12, swing: 0.22, sole: 0.12, origin: -0.9 });
```

- `legs` are whatever carries the body: a crawler names its arms. `at` is where
  each rests about the node (-Z ahead). Limbs of one `group` swing together.
- A planted limb stays where it is until the body has left it behind.
- `hands` reach the rungs on a ladder, the edge on a ledge, else `reach: [points]`.
- `sole` is the height of the end joint over the ground, `origin` shifts the
  model about the node: a capsule of size [w, h, w] stands with its origin
  (h + w) / 2 above the floor.
- `kit.figureFeet(node)` answers `[{ point, down, above }]`,
  `kit.figureJoint(node, name)` where the drawn pose has a joint.

Recipes: `examples/models/explorer.json` (upright),
`examples/models/figures/crawler.json` (torso on its arms). See docs/MODELLING.md.

## Close combat

```js
var fight = kit.melee(self, { target: player, range: 2, key: "space" });
// { state: "ready" | "leaping" | "holding" | "thrown", meter, lost, time }
var zone = kit.hitZone(node, point, [{ name: "head", at: [0, 0.6, 0], radius: 0.3, factor: 4 }]);
var shot = kit.gun("pistol", { from, direction, trigger: input.key("f"), reload: input.key("r") });
// { fired, hit: { node, point, normal, zone, damage } | null, kick, ammo, reserve, reloading, empty }
kit.cruise(self, { path: [[0, -5, -20], [20, -5, 0]], speed: 4, turn: 0.8 });   // or target: node
```

`kit.melee` holds the player with `kit.hold`; hammering `key` fills the meter,
which drains by itself. Add the gun's `kick` to the view's pitch.

## Director: `kit.director(options)`

Measures tension from how near the `threats` are and picks quiet, hints and
attacks; the game plays what `scare` names.

```js
var d = kit.director({ player: self, threats: [monster], near: 10, seed: 3,
    hints: [{ name: "knock" }, { name: "drip", weight: 2 }],
    attacks: [{ name: "leap", tension: 0.4 }] });
// { mood: "calm" | "hint" | "attack", tension: 0..1, scare: "" | name }
```

The same scare never comes twice in a row. Its dice are seeded and its memory
rewinds with the script, so a replay plays the same night.

## Limits

- A held player is pinned to where the grip closed, also on a moving floor.
- Walkers without a `stairs` way still hop up steps the grid connects; put a way
  on stairs that figures are meant to climb smoothly.
- Where nothing is within reach under a limb it stays at body height.

Tests: `tests/test_figure.cpp`, `tests/agent_figures.py`.
