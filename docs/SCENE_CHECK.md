# Faults of a scene: scene.check, model.hitbox

## scene.check

`dai scene.check project=DIR scene=scenes/x.daidalos [pictures=DIR]` (MCP: the same
name). Runs the scene for `ticks` (default 90), so behaviours have posed their
figures, then reports findings worst first: `kind`, `node`, `other`, `at`, `size`,
`depth`, `count` (equal faults of the same models are folded), `message`,
`picture`. Pictures are taken under a neutral light of their own (white dome, a sun
from the viewer's side, no lamps, fog or camera effects), so a dark scene can be
judged as well as a bright one.

| kind | fault |
|---|---|
| `covered_text` | something crosses or stands within 8 cm in front of writing |
| `figure_through` | a limb of a posed figure is more than 6.5 cm inside something; the message says which way out |
| `comes_through` | a thin cover (cloth, plate, sheet) lying on something is broken through by it, between nodes or inside one model |
| `shared_plane` | faces of two nodes in one plane (within 1 mm), looking the same way: they flicker |
| `no_collision` | something a player can walk into has nothing to bump into within 25 cm behind its surface |
| `hitbox_size` | the body is far larger or smaller than what is seen |
| `bare_end` | a rail or round tube of one node runs into (or stops flat at) a wall of another, without a flange, bracket or bend |
| `stretched_picture` | a box longer than 3 m wears its picture once per face, more than 4 times longer than it was made: the material needs `triplanar 1` |

`comes_through` is reported only where the cover also rests on what breaks it, that
body goes on behind it, and it stands out 10 cm at most. Everything else is
construction: a beam through a plate, a door in a wall, a chimney in its base.
So something that pierces a cover it does not itself carry is not reported.

Not judged: things attached on purpose (bolts, legs in a top), a seat that gives,
a hand on an armrest, terrain and land. A figure's pose is the one after `ticks`,
without hair and tail swing.

A marked exception goes into `settings/check_allow.json` of the project; a reason
is required, `kind` is optional, a `*` at the end matches by prefix:

```json
[ { "node": "Hologram*", "kind": "no_collision", "reason": "it is light" } ]
```

`model.build` reports the layer rule between the parts of a recipe as
`comesThrough`, and settles faces two parts share: the part listed later keeps the
plane, the other one's faces sink 0.8 mm (`sharedPlanesSettled`). Neither is done
for recipes with a skeleton.

## Hitboxes

`model.hitbox model=x.glb [out=picture.png] [tolerance=0.06] [off=true]` fits the
fewest boxes (one cylinder or sphere for a round thing) and writes `x.glb.hit`.
A node of that model with a body and the default box shape then bumps with those
shapes; openings wider than the tolerance stay open. Nodes with
`rigidbody.enabled 0` stay without a body.

`model.build` does it by itself in projects made by `project.create` from now on
(`settings/hitboxes`); delete that file to stop it. Older projects do not change.
Per model: `hitbox=true|false` on `model.build`, or `"hitbox": false` in the recipe
for decoration. Figures (skinned models) get none.

## How to avoid the faults

- Blankets and cloth: use the `drape` shape with `on_surface`, which falls onto
  the parts before it. A cushion placed by hand at a guessed height sinks in.
- Rails: end them at the face of the wall with a flange or bracket, or bend the
  end down. Never let the tube run into the wall.
- Signs: put them on a free area between posts, frames and pipes.
- Seated figures: place the feet so that the shins stand in front of the seat.
- Anything one can walk into: leave its body on and let the model carry a hitbox,
  instead of adding invisible blocks by hand.
