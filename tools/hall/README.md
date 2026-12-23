# hall - what the render effects do and cost

A hall at night, built from boxes and one generated marble texture: polished
checker floor, wall lamps, mirrors, furniture, a flashlight. Every effect of
`include/dai_effects.h` has something to show here.

| File | Task |
|---|---|
| `hall_scene.*` | meshes, materials, lamps, camera |
| `marble.*` | the floor texture |
| `hall_shot.cpp` | command line: one picture, median GPU and frame time |

```sh
build/hall_shot off.png
build/hall_shot high.png --effects "quality=high"
build/hall_shot - --size 1920x1080 --frames 200 --walk --effects "quality=medium antialias=off"
```

A frame time is only worth comparing with one from the same device and size.
Built by `build.sh` and `build_win.sh`; the checks are in `tests/test_effects.cpp`.
