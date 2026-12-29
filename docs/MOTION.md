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
| `motion.lips wav=line.wav text="..." lang=de [model=x.glb]` | mouth shapes and jaw |

In a model recipe: `"clips": [{ "name": "walk", "motion": "walk" }]` next to the
hand written `tracks`.

## What applying does
Joint names of Mixamo, VRM, SOMA, UE/Quaternius, MakeHuman and common BVH files
are translated; unmatched required joints are named in the error. The bind pose
may be an A or T pose. Hips travel scales with the leg length, planted feet are
held by leg IK, arms are pushed out of a broad trunk.

Loops run in place. `speed_m_s` in the answer (and in the clip's extras) is how
fast the figure has to be moved for its feet to stay put.

`quality` reports, in centimetres: `foot_slide_cm` (planted foot moving),
`foot_below_floor_cm`, `loop_jump_cm` (twitch at the seam).

## Skeleton
`hips > spine > chest > upper_chest > neck > head > jaw, eye_l`;
`upper_chest > clavicle_l > shoulder_l > elbow_l > wrist_l > fingers`;
`hips > thigh_l > knee_l > ankle_l > toe_l`; `*_r` is the twin. Rotations are
relative to the T pose about the model's axes; Y up, the figure looks along +Z.

## Speaking in a film
`motion.lips` puts the clip `talk` (name with `clip=`) on a figure with a `jaw`
joint. The film plays the recording with a `sound` line and the clip with the
figure's `anim` track at the same time. A `say` line alone does not move a mouth.

## Library
`assets/motion/` (`library.json`, one `.dmc` per motion). Own imports go to the
user's library and win on equal names; `DAI_MOTION_DIR` points elsewhere.
Sources: Quaternius Universal Animation Library 1 and 2 (CC0), and motions
generated with NVIDIA Kimodo (see each entry's `license`).

## Rigging a finished model
`model.rig model=x.glb out=x.glb [kind=biped|quadruped] [yaw=180]` places the
house joints from the shape and binds all meshes together, so clothes move with
the body; small loose pieces stay rigid. A biped has to stand with its arms held
away from the trunk (T or A pose). No fingers, jaw or eyes. A quadruped gets the
same names (front legs are arms); library motions are for bipeds only.
Measured on five skinned models with their skin replaced: mean joint error
1.4 to 3.2 % of body height, shoulders being the least exact.
