# Motions

One library of body motions for every two legged figure. A motion is stored
once on the house skeleton and fitted to each figure when it is used.

## Commands
| Command | What it does |
|---|---|
| `motion.find query="walk tired"` | search by German or English words |
| `motion.info name=walk` | length, loop, speed, source, licence |
| `motion.render motion=walk out=walk.png [model=x.glb]` | pictures of the motion |
| `motion.apply model=x.glb out=x.glb clips='["walk",{"name":"w2","motion":"walk","mirror":true}]'` | adds clips to any biped |
| `motion.import file=a.bvh license=... [library=DIR]` | takes a BVH or GLB animation |
| `motion.make text="..." name=x seconds=4` | generates a new one (`tools/motion_generate`) |
| `motion.combine name=x legs=walk_sneak upper=idle_lantern license=CC0` | legs of one motion, spine and above of another |
| `motion.lips wav=line.wav text="..." lang=de [model=x.glb]` | mouth shapes and jaw |

In a model recipe: `"clips": [{ "name": "walk", "motion": "walk" }]` next to the
hand written `tracks`.

## What applying does
Joint names of Mixamo, VRM, SOMA, UE/Quaternius, MakeHuman and common BVH files
are translated; unmatched required joints are named in the error. The bind pose
may be an A or T pose. Hips travel scales with the leg length, planted feet are
held by leg IK, arms are pushed out of a broad trunk.

Loops run in place; a motion that is not a loop keeps its own way over the floor
(`motion.render` follows it). `speed_m_s` in the answer (and in the clip's extras) is how
fast the figure has to be moved for its feet to stay put.

`quality` reports, in centimetres: `foot_slide_cm` (planted foot moving),
`foot_below_floor_cm`, `loop_jump_cm` (twitch at the seam).

A clip whose library entry is not a loop runs once and holds its last frame.

## Walking

Every clip of a figure with legs (two or four) is measured when it is first used:
which feet stand when, and how fast the node has to travel for them to stay put.
Recipe `tracks`, library clips and foreign files are judged alike, by the skeleton and
not by the name. Talking, sitting, crouching or dancing on the spot travel at 0.

A node that plays a travelling clip is posed by the way it has really gone, in the game
and in a film (`src/game/walk/`):

- the clip time follows the way, backwards too; standing still ends in a closing step
  into `idle`, and each foot that lands is heard (docs/TOUCH.md);
- a foot that came down is locked where it is and the leg follows by IK. Left more than
  a third of the leg behind (a sharp curve, turning on the spot) or out of reach, it
  is let go with a small step instead of stretching the leg.

`kit.clip(..., {speed: s})` paces a clip only while its node has not travelled (a
treadmill, a clip made to stand). Once the node walks, the ground sets the pace and
`speed` is ignored. A film's `anim_speed`/`anim_time` is the author's own time: no
walk, no locks. Stairs and slopes are not read from the ground: a foot stays at the
height it came down.

## Skeleton
`hips > spine > chest > upper_chest > neck > head > jaw, eye_l`;
`upper_chest > clavicle_l > shoulder_l > elbow_l > wrist_l > fingers`;
`hips > thigh_l > knee_l > ankle_l > toe_l`; `*_r` is the twin. Rotations are
relative to the T pose about the model's axes; Y up, the figure looks along +Z.

## Secondary motion
Clips are followed by what hangs on them, the same in the game and in a film:

- Joints whose names start with `tail`, `hair` or `cloth` form chains that swing
  after the pose and stay out of the body. People get `hair_*` and `cloth_*`
  chains by themselves (long hair, skirts, robes).
- A clip switch shows the new clip at once; the difference to the old pose dies
  out at the speed it had (inertialization), there is no crossfade.
- A body with a spine leans into speeding up and into curves.
- `kit.push(node, x, y, z)` is a blow (docs/GAME_API.md).

It runs in the fixed tick: the same run swings the same way. It is what is seen
only, so it is not part of the game's checksum.

## Speaking
A person with a face speaks by one line of the film: `say ... by=Anna voice=...`
(docs/FILM.md). For a figure that has only a `jaw` joint, `motion.lips model=` puts the
words on it as the clip `talk`, played with the figure's `anim` track.

## Library
`assets/motion/` (`library.json`, one `.dmc` per motion). Own imports go to the
user's library and win on equal names; `DAI_MOTION_DIR` points elsewhere.
Sources: Quaternius Universal Animation Library 1 and 2 (CC0), and motions
generated with NVIDIA Kimodo (see each entry's `license`).

## Rigging a finished model
`model.rig model=x.glb out=x.glb [kind=biped|quadruped] [yaw=90]` places the
house joints from the shape and binds all meshes together, so clothes move with
the body; small loose pieces stay rigid. Facing, unit and biped or quadruped are
read from the shape; `yaw` and `kind` overrule. A biped has to stand with its
arms held away from the trunk (T or A pose). No fingers, jaw or eyes.

A quadruped gets the same names (front legs are arms). Library motions are for
bipeds; `motion.apply clips=["walk"]` on a quadruped computes a four beat walk
from its own legs, any other motion is refused. `speed_m_s` is in the file's units.
The body walks with the legs: hips and shoulders rise and sink with their own
pair, pelvis and chest sway towards the swinging leg, neck and head nod against
them. The tail gets no track (see Secondary motion).

Measured with `tools/rig_probe/` on five foreign CC0 models (two bipeds, horse,
dog, cow): no torn edge while walking, longest edge growth 4 % of body height.
