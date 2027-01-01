# People

A person is a model recipe with the key `human`: a few sliders become a dressed adult
with bones, eyes, teeth, hair and a face that talks and blinks.

```
build/dai human.options '{"kind":"clothes"}'      # every name and range; without kind: all of it
build/dai model.build   '{"recipe":"examples/people/worker.json","out":"/tmp/worker.glb"}'
build/dai human.sheet   '{"model":"/tmp/worker.glb","out":"/tmp/worker.png"}'
```

`human.sheet` is one picture with all that can be wrong: three sides, face, hand and
six expressions. Look at it before the person goes into a scene.

The first person ever built downloads the parts it needs into the user's cache (body,
shapes, skins and base clothes, about 330 MB, then a zip per kind of clothing); from then on it
works offline.

## One sentence

`"human": {"describe": "eine alte Frau mit weißem Dutt, Brille und grünem Pulli"}` is a whole
person. Keys written beside `describe` win over it. The words are in
`src/human/describe_words.inc` (English and German); what a sentence leaves open follows from
the sentence itself, so it always gives the same person. To see what was understood:

```sh
build/dai human.describe '{"text":"a stocky worker in his fifties with a brown beard"}'
# human: the keys, ignored: words that changed nothing
```

## The recipe

```json
{ "name": "worker",
  "human": { "age": 50, "gender": "male", "height": 1.82, "muscle": 0.7, "weight": 0.65, "seed": 3,
             "skin": "weathered", "hair": "short02", "beard": "full",
             "face": { "nose_width": 0.3, "jaw": 0.6, "eye_bags": 0.8 },
             "clothes": ["overall_orange", "boots"] } }
```

Say only what matters; the rest follows from age, gender and `ancestry`, also the
skin, the brows and what an old head of hair looks like.

| Key | |
|---|---|
| `age`, `gender`, `height`, `muscle`, `weight`, `proportions`, `ancestry` | the large sliders. `ancestry` is a name or a mixture |
| `seed` | small features of its own for every slider of the face you leave out. **Give every person another one**, or they are siblings |
| `face`, `body`, `creature` | the fine sliders, -1..1 or 0..1. Values up to 1.5 beyond that are for monsters |
| `skin` | a name, or `{ "photo", "tone", "tint", "contrast", "roughness" }`: `photo` one of the photographed skins, `tone` a named one |
| `sweat` | 0..1, wet skin |
| `eyes`, `hair`, `hair_color`, `beard`, `beard_color`, `brows`, `lashes`, `teeth` | a name; colours by name or `[r,g,b]` |
| `clothes` | names from the inside out: what is named later goes over what came before |

A garment may carry a colour: `"overall_orange"`, or `{ "item": "boots", "color": [0.1, 0.1, 0.1] }`.
It keeps its folds and seams. `beanie` and `hard_hat` are made to the head that wears them, and
whatever covers a head (cap, helmet, hood) presses the hair under it flat or leaves it out; what hangs
out below the rim stays. A wrong name fails and suggests the right one.

Everything else a recipe can do works on top (docs/MODELLING.md): `parts` on the bones
(a belt, a tank, a tool), `fur` and `loft` with `on_surface` on the parts `body` or a
garment, `materials` with the name of a material (`skin` for the body, else the part's name: `eyes`, `hair`,
a garment) to put layers of dirt, rust or stone over it, `clips`,
`like` another person and `without`. The bones: `hips`, `spine`, `chest`, `upper_chest`,
`neck`, `head`, `jaw`, `eye_l`, `clavicle_l`, `shoulder_l`, `elbow_l`, `wrist_l`, `hand_l`,
`index1_l`.., `thigh_l`, `knee_l`, `ankle_l`, `toe_l`, each with its twin `_r`.
A person has two coarser levels of detail unless `lods` says otherwise.

## Examples

`examples/people/`: a sentence each, and what it became. `studio.py` there photographs them, `talk.film` is a face that speaks.

| Recipe | |
|---|---|
| `worker` | a heavy man of 50 in orange dungarees, weathered and sweating |
| `nurse`, `student` | young, slim; african and asian features |
| `granny` | 78, small, grey bob, glasses, knitted sweater |
| `boss` | 58, heavy, moustache, pinstripe suit |
| `soldier` | a trained woman in a uniform with boots and gloves |
| `diver` | tight suit and hood with own parts: tanks, hose, harness |
| `ghoul` | sliders beyond their end: gaunt, wet, pale, fingers too long |
| `faun` | a fantasy being: goat face, horns, pointed ears, green skin |

## Faces in a scene

A node that shows a person has these fields, for `scene.set`, scripts and film tracks alike:

| Field | |
|---|---|
| `face.expression` | `happy`, `sad`, `angry`, `afraid`, `disgusted`, `surprised`, `pain`, `tired`; empty = calm |
| `face.amount` | how much of it, 0..1; key it to let an expression come and go |
| `face.jawOpen`, `face.viseme_aa`, ... | one of 67 channels: the 52 of ARKit and 15 mouths of speech. They add to the expression |
| `face.life` | 1 = blinks every 2 to 6 seconds, breathes, the eyes wander; 0 = a doll |
| `face.seed` | another rhythm; 0 = one of the node's own |
| `face.look` | a node's name (of a person: its eyes) or `camera`: a change takes time, the eyes go first (0.1 s), then the head follows (0.4 to 0.7 s) |
| `face.attention` | 0..1, how far it turns there |

Speech comes by itself: `say 1 3 by=Anna voice=voices/anna_1.wav Hello there` in a film
moves her mouth to the words ("Somebody speaks" in docs/FILM.md). By hand it is a row of
mouths, about one every tenth of a second:

```
Anna.face.viseme_PP  0:0 0.1:1 0.2:0
Anna.face.viseme_aa  0.1:0 0.25:0.9 0.4:0
```

A clip may hold a face as well: `{ "face": "jawOpen", "keys": [[0, 0], [0.2, 1]] }` as a
track of `clips`. `model.render` takes `"face": "happy"` or `"face": "jawOpen=0.6 browInnerUp=1"`.
All of it depends on the seed and the time alone: the same film twice is the same film.

## What makes them look alive

Nothing here needs a key in the recipe:

- **Standing:** a person without a clip `stand` of their own gets one: weight on one leg,
  one arm a little forward, the head not quite straight; `seed` changes how. A `stand` in
  `clips` wins.
- **Skin:** blood at nose, cheeks, ears and chin, shade around the eyes, patches and a few
  freckles close up.
- **Eyes:** a white that is white beside skin, and a catchlight from every lamp.
- **Hair:** dark hair gleams less than fair hair, every strand at a height of its own.
  An area lamp highlights it from the lamp's middle, not as a mirror would.

## Light

Portraits live from light. A bright sky all around makes a face flat; one large soft
lamp to the side and above (`light.width/height`, docs/LIGHTING.md), a weak one opposite and
one from behind on the hair make it a person. Skin lets light through and shines more on
forehead, nose and lips; eyes need something bright to mirror.

## Limits
- Adults only, always dressed.
- Hair is made of flat cards. Hair below the ears and the hems of skirts and robes
  swing on their own joint chains (docs/MOTION.md, "Secondary motion"); short hair
  does not, and there is no real cloth.
- A deep bend of the shoulder looks a little too full.
- Copies in a swarm (docs/SWARM.md) keep the face they were built with.

## Where it comes from

Body, shapes, clothes and hair are data of the MakeHuman community under **CC0**; none of
its code is used. A model built into a project's `assets/` enters the archives and their
authors in `assets/library/licences.json` (`asset.licences`).
