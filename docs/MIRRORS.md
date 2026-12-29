# Mirrors

A flat mirror that shows the scene live, moving things and the player included, at every
quality level.

```
dai scene.add name=Mirror kind=box size='[0.6,0.8,0.02]' position='[0,1.5,0]' \
    props='{"screen.enabled":1,"screen.mirror":1,"screen.height":720}'
```

It is a screen (docs/SCREENS.md) whose picture is what the player would see in it:

| `screen.` | |
|---|---|
| `mirror` | 1 = a mirror. `source`, `width`, `fps`, `tube`, `background` and an interface do not count |
| `material` | of the node's model, the one that is the glass; empty = all of it |
| `height` | pixels of the picture, 480; the width follows the shape of the glass. About as many as the glass covers when the player stands before it |
| `brightness` | what is left of the light, 1. Real glass 0.9, a blind one less |

A shape mirrors on its +z side. Of a model it is the largest flat side of that material, the
one towards +z if two are as large; its outline is free (round, arched), its picture
coordinates do not matter.

**The player's own body.** A game in first person has none, or it would stand in front of the
camera. `renderer.unseenByPlayer 1` on its nodes leaves them out of the player's picture only:
mirrors, screens, water, traced reflections and shadows show them. A behaviour puts the body
where the player is, a little behind the camera, turned with `yaw` of `kit.firstPerson`.

**Which kind of reflection.** This one is for glass and polished metal one looks into. Smooth
things that only shine take a `reflection` box (docs/LIGHTING.md), lakes mirror by themselves
(docs/RENDERING.md), traced reflections come with `quality=ultra`.

**Cost.** The scene once more at the size of the glass, for every picture of the game, as
long as the mirror is in sight and not behind something. Measured in the Oil Rig bathroom at
1920x1080 (RTX 3060, `dai perf`, mirror 900 lines high filling a third of the picture): 1.5 ms of
GPU at `high` (7.4 to 8.9), 1.7 ms at `medium` (3.1 to 4.8). Two mirrors in one view cost twice.

Limits: flat glass only. A mirror in a mirror shows what the player last saw in it. The
picture has no occlusion and no light shafts, as on any screen.

How it works: the eye is mirrored behind the glass and looks through it as through a window,
with a shifted lens (`dai_side_view.shift`, `shift_right`) whose picture is exactly the pane;
the near plane is the glass, so nothing behind it gets in. `src/game/mirrors.cpp`.
Tests: `tests/agent_mirrors.py`, `test_screens`.
