# Screens in the scene

A node with `screen.enabled` shows a live picture: a television, a security monitor, a
departure board. In the game, in the agent's pictures and in films.

```
dai scene.add name=TV kind=box size='[1.2,0.9,0.05]' position='[0,1,0]' \
    props='{"screen.enabled":1,"screen.source":"DoorCamera","screen.tube":1}'
```

| `screen.` | |
|---|---|
| `source` | name of a node. A camera: what it sees. Anything else: that thing and its children, alone, from its front (+z), as large as it fits. Empty: `background` |
| `mirror` | 1: a mirror instead, see docs/MIRRORS.md |
| `material` | of the node's model, the one that is the screen; empty = all of it |
| `width`, `height` | pixels, 640 x 480; the shape should be that of the surface |
| `fps` | pictures per second, 25; 0 = one for every picture of the game |
| `brightness` | 0 is off |
| `tube` | 0..1: a picture tube with its bulge, lines, phosphor, late colours and hum |
| `background` | `[r,g,b]`, behind a thing that is shown alone |

**An interface on it.** Text and Image components of nodes below the screen are on the
screen instead of the player's picture, in its pixels. A script draws there after
`ui.show(tree, { screen: "TV" })`; `ui.viewport("TV")` is its size. A
screen with an interface and no source needs no picture of the scene and costs next to
nothing.

**A recording** (a file) on a material is `video` in a film, see docs/FILM.md.

**Cost.** A picture is the scene drawn once more, smaller: shadows, depth, light. It is
only taken when it is due and its screen is in the picture, faces the camera, is more
than a few pixels large and not behind something else. The last is known from the frame
before: a screen that comes out from behind a wall shows its old picture for a frame or two,
in the game only, never in a film or a shot. Screens with the same
source, size and background and without an interface share one picture, however many there
are. `dai perf` counts them (`screen_pictures`) and lists their time as the pass `screens`.
Cheaper: a lower `fps`, then fewer pixels.

A picture of `examples/fire_hut` (634 x 480, a forest and a burning cabin) on an RTX 3060 at
`quality=high` (26.12.2026, medians of 5 runs): 3.0 ms for each source, whatever the size of
the frame; two more screens of the same source 0.15 ms each. At 25 pictures per second only
some frames pay, but those pay all of it. Integrated GPUs: not measured.

What keeps it there: a view has shadow maps of its own for sun and lamps, half the size of
the frame's, so what stands still is not drawn again; there are four such sets, and sources
beyond that push each other out. Meshes are as coarse as the few lines allow.
At `quality=ultra`, for films, the view is taken at twice the size to smooth its edges.

A screen in its own picture shows the picture before, as a filmed monitor does. In a film
the exposures of one picture all see the same screen.

Limits: no larger than the frame itself (it is drawn into the frame's own buffers), without
occlusion, traced reflections and light shafts. A screen glows but throws no light: put an
area lamp in front of it. Reflections and other screens show a screen as the camera last saw it.
On a thin box the picture is on all sides.

Where it lives: `src/game/game_screens.cpp`, `screen_views.cpp`; `dai_render_side_view()`
in `src/rhi_vulkan_side_view.cpp`; `shaders/screen_picture.frag`.
Tests: `test_screens`, `tests/agent_screens.py`.
