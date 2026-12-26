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
| `material` | of the node's model, the one that is the screen; empty = all of it |
| `width`, `height` | pixels, 640 x 480; the shape should be that of the surface |
| `fps` | pictures per second, 25; 0 = one for every picture of the game |
| `brightness` | 0 is off |
| `tube` | 0..1: a picture tube with its bulge, lines, phosphor, late colours and hum |
| `background` | 0..1, behind a thing that is shown alone |

**An interface on it.** Text and Image components of nodes below the screen are on the
screen instead of the player's picture, in its pixels. A script draws there after
`gui.screen("TV")`, until `gui.screen("")`; `gui.size()` is then that of the screen. A
screen with an interface and no source needs no picture of the scene and costs next to
nothing.

**A recording** (a file) on a material is `video` in a film, see docs/FILM.md.

**Cost.** A picture is the scene drawn once more, smaller: shadows, depth, light. It is
only taken when it is due and its screen is in the picture, faces the camera and is more
than a few pixels large; a wall in front of it does not count. Screens with the same
source, size and background and without an interface share one picture, however many there
are. `dai perf` counts them (`screen_pictures`) and lists their time as the pass `screens`.
Cheaper: a lower `fps`, then fewer pixels.

A screen in its own picture shows the picture before, as a filmed monitor does. In a film
the exposures of one picture all see the same screen.

Limits: no larger than the frame itself (it is drawn into the frame's own buffers), without
occlusion, traced reflections and light shafts. A screen glows but throws no light: put an
area lamp in front of it. Mirrors and other screens show a screen as the camera last saw it.
On a thin box the picture is on all sides.

Where it lives: `src/game/game_screens.cpp`, `screen_views.cpp`; `dai_render_side_view()`
in `src/rhi_vulkan_side_view.cpp`; `shaders/screen_picture.frag`.
Tests: `test_screens`, `tests/agent_screens.py`.
