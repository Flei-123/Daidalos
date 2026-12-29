# Post processing

The look laid over the finished picture, after the world and the UI are drawn:
chromatic aberration, a colour grade, vignette, film grain, scanlines and a hit
flash.

```c
#include "dai_render.h"

dai_postfx fx = {0};
fx.enabled         = 1;
fx.vignette        = 0.40f;
fx.grain           = 0.035f;
fx.aberration      = 0.0045f;
fx.scanlines       = 0.06f;
fx.frame_index     = frame_counter;   /* NOT the clock - see Determinism */

dai_render_postfx(r, &fx);
dai_render_frame(r, instances, count);
```

`dai_render_postfx(r, NULL)` switches it off again. The struct is copied and
stays in effect until it is changed.

## From a scene, a film or the command line

Vignette, grain and colour fringe are render effects too, so they go wherever
effects go (`docs/RENDERING.md`): the camera's `camera.effects` text, `fx.set`,
a film's `effects` line or `fx.<name>` track, and `effects=` on `render.shot`.

The looks carry whole mixtures by name; a pair beside the look wins over it:

| `look=` | |
|---|---|
| `plain` | nothing |
| `cinema` | a little contrast, grain, vignette and bloom; films start with it |
| `lamplight` | warm, more contrast, glowing lamps: streets, fairs and rooms at night |
| `blockbuster` | teal shadows against orange lights, strong contrast and colour |
| `horror` | cold, drained of colour, dark corners, coarse grain |
| `nature` | clear and full of colour, hardly any grain: landscapes, animals, travel |
| `product` | clean, true colours, no grain: things on a table, architecture |
| `dream` | pale and warm with a wide glow: memories, music videos |
| `noir` | black and white, hard contrast |

All but `plain` and `product` develop the picture with the film curve (`tone_curve=film`,
docs/RENDERING.md).

```
effects quality=high look=lamplight grain=0
effects quality=high vignette=0.35 grain=0.02 aberration=0.003
effects gamma=0.24 contrast=0.12 saturation=0.05 lift=0.02
```

The grade values are changes, 0 leaves the picture alone: `gamma` moves the
midtones (brightness to `1/(1+gamma)`), `lift` the blacks, `contrast` the spread
around middle grey, `saturation` the colour (`-1` is black and white), `warmth` the white point
(`1` is late sun, `-1` moonlight) and `tint` what is left of it (magenta above 0,
green below). The last two keep the brightness of a grey. `split_tone` pulls the dark parts
towards teal and the bright ones towards orange, so skin stands out from its surroundings.
Negative values go the other way.

`grain` is soft and has the same size in a 4K picture as in a small one. It is strongest in
the midtones; black and white have none. `halation` makes the glow round a lamp redder, as the
light does that comes back from behind the emulsion; without `bloom` there is no glow to colour.

A running game merges them with what a script asked for (`hud` flash,
scanlines) and seeds the grain from the tick, so a replay grains alike; a film
seeds it from the number of the picture.
`bloom` is its own effect with `bloom_strength`.

Bloom, contact occlusion, reflections, depth of field, edge smoothing and night vision
are not part of this chain: they need the depth buffer and linear light. See
"Render effects" in `docs/RENDERING.md`.

---

## Off is off

`enabled = 0` is the default, and it is a contract rather than a default value.

Every visual test in this repository compares pixels against arithmetic, and
`.gauntlet-shots/` is full of reference images. A renderer that quietly began
adding grain would turn all of them red for a reason that is not a bug. So with
the chain off **no command from `src/rhi_vulkan_post.cpp` enters the command
buffer at all** - the readback still copies straight out of `color_rt`, exactly
as it did before the feature existed.

`tests/test_postfx.cpp` [1a] and [1b] hold that claim by digesting the whole
frame and comparing it against a frame rendered before `dai_render_postfx` was
ever called. [1c] then checks that a frame with the chain ON *does* differ -
otherwise [1a] would be passing because the chain does nothing.

---

## What it does, in order

The order is the order light actually meets a camera, and it is one pass:

| step | why it is where it is |
|---|---|
| chromatic aberration | the lens bends the colours apart before anything else sees them |
| flash | light in the scene, so it is darkened by the lens like everything else |
| grade | develops the scene and the flash, not the vignette or the grain |
| vignette | the barrel darkens the corners of whatever arrived |
| grain | the film adds its own to the image it captured |
| scanlines | the display's raster is the last thing in the chain |

Four separate passes would each cost a full read and a full write of the frame.
At 1280x720 that is 3.5 MB each way, 28 MB per frame moved to do arithmetic
that fits in a handful of registers. They are one shader - `shaders/post_comp.frag`.

---

## Determinism

The engine's one rule, from the README:

```
state(n+1) = step(state(n), input(n))
```

The grain is seeded from `fx.frame_index`, **never** from the wall clock. A
frame that reads the clock cannot be replayed, and a recording would grain
differently every time it was played back.

The same `frame_index` always produces the same picture. `tests/test_postfx.cpp`
[3a] renders frame 7, then frame 99, then frame 7 again, and asserts that the
first and third are bit identical while the second differs. [3c] then checks
that most lit pixels actually changed between two indices - a hash that was
nearly constant would pass [3a] and [3b] and still not be film grain.

The counter reaches the shader as a float reduced modulo 4096: a float32 stops
being able to represent consecutive integers at 2^24, and a session left
running long enough would otherwise freeze the grain on a single pattern.

---

## Measured cost

1280x720, single sphere, `llvmpipe (LLVM 15.0.6, 256 bits)` - a **software**
rasterizer, on a machine under load from other jobs. Best-of-40 frames, because
the mean on a loaded machine measures the other jobs rather than this one. Two
independent runs, via `dai_render_last_ms`:

| configuration | run 1 | run 2 | run 3 | run 4 | cost over "off" |
|---|---|---|---|---|---|
| chain off | 4.73 ms | 5.41 ms | 4.83 ms | 4.86 ms | - |
| chain on | 10.79 | 11.25 | 10.94 | 11.20 | **+5.8 .. +6.3 ms** |

Read these as *ratios, not as frame budgets*. Every number above is fragment
work done on a CPU. The same passes on any real GPU are a small fraction of
this: the chain is one dependent texture read and about forty ALU operations per
pixel. What the table is good for is the shape:

- the composite alone is roughly half the chain's cost

- the chain off costs **nothing at all**, which is the point of the early
  return in `vk_post_record`

`build/test_postfx` prints its own COST line on whatever machine it runs on.
Nothing in this document is a number that was not produced by a run.

---

## What the tests measure

`tests/test_postfx.cpp` - 30 checks. Every one counts something:

| check | measurement |
|---|---|
| [1a] [1b] | frame digest with the chain off equals the digest before it existed |
| [1c] | the chain on *does* change the frame, so [1a] is not vacuous |
| [2a] | the corner keeps 0.203 of its light where the middle keeps 1.000 |
| [2b] | the centre is untouched - the vignette starts outside the middle third |
| [3a] [3b] [3c] | same index = same picture, different index = 95% of the lit pixels differ |
| [3d] | black stays black: no grain without light |
| [4a] [4b] | channels separate at the edge, and not on the optical axis |
| [5a] [5b] [5c] | flash brightens and keeps its colour; scanlines alternate 0.607 / 0.305 |
| [6a]..[6e] | a resize rebuilds the chain instead of sampling a freed image |
| [7a]..[7c] | disarming does not retroactively change a frame already drawn |
| [8a]..[8h] | each value of the grade does what its name says, and zeros do nothing |

The pictures are `.gauntlet-shots/postfx-off.png` and `postfx-on.png`, from
`tools/postfx_shot.cpp`. `tools/shot_guard.py` confirms them distinct:

```
shot_guard: ok - 2 pictures, all distinct, none blank, canary caught
```

The off shot has 343 colours, the on shot 7177 - which is the grain, and is by
itself a reason the two files can never be confused.

---

## Resize

The post images are the frame's size and the composite's descriptor set points
at `color_rt`'s image view. A resize destroys both.

`dai_render_resize` therefore calls `vk_post_free_targets` next to the other
targets and `vk_post_make_targets` inside the same rebuild that recreates
`color_rt`, which also **rewrites the descriptor sets**. Without that rewrite
the first post-fx frame after a resize samples freed memory - which usually
does not crash, it just renders garbage, and that is the worst kind of bug to
find later. [6c] and [6d] check the sphere is still there and the corner still
black after a resize; [6e] checks that "off is off" still holds at the new size.

---

## What a window shows

The processed frame lives in `post_rt`, not in `color_rt`. Both the readback
and the three window backends therefore ask for *the image the last frame
ended in* rather than naming `color_rt`:

- `dai_render_frame` copies from whatever `vk_post_record` returned
- `rhi_vulkan_window*.cpp` blit from `vk_present_image(r)`

Without that, a window would present the plain frame while
`dai_render_readback` returned the graded one - the same frame looking like two
different pictures depending on how you asked for it, which is the kind of bug
that survives a long time because both halves look correct on their own.

`vk_present_image` reads a flag set by the frame that ran, not the current
value of `fx.enabled`: a host may disarm the chain after a frame was drawn with
it on, and the picture waiting to be presented is still the processed one.
[7a] pins that down.

---

## What is NOT in here

- **The glow of bright light, depth of field, occlusion, antialiasing.** They need
  linear light, depth or earlier frames: `docs/RENDERING.md`, `include/dai_effects.h`.
- **No lens flare, no dirt mask.** They need an authored texture; the chain needs
  no assets.
