# examples/graphics_target

Two scenes to judge the picture by, always from the same cameras: a furnished
living room and a street corner. They are built with the commands an agent has
(`dai serve`), nothing else, so they also show what the CLI can do.

    ./build.sh                                      # the engine, once
    python3 examples/graphics_target/build.py       # scenes, materials, baked light
    python3 examples/graphics_target/render.py OUT  # one PNG per camera

- `stage.py` boxes, rods, lamps and materials on top of the commands;
  `interior.py` the room; `build.py` and `render.py` the two programs.
- `project/` is what `build.py` writes: generated, not in git. A bake takes about
  a minute.
- `DAI_BIN` names another build of `dai`, `DAI_SHADER_DIR` its shaders.
  `render.py --help` for quality, effects, size and a single scene or camera.

When comparing, name commit, quality, size and frame time (`dai perf`) with every
picture. The target and earlier results are kept outside the repository.
Test: `tests/agent_light.py` covers the baking commands these scenes use.
