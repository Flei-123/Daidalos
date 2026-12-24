# examples/graphics_target

Two scenes to judge the picture by, always from the same cameras: a furnished
living room and a street corner, by day and on a wet night. They are built with the commands an agent has
(`dai serve`), nothing else, so they also show what the CLI can do.

    ./build.sh                                      # the engine, once
    python3 examples/graphics_target/build.py       # scenes, materials, baked light
    python3 examples/graphics_target/render.py OUT  # one PNG per camera

- `stage.py` boxes, rods, lamps and cameras on top of the commands; `assets.py`
  materials, photographs and models; `interior.py` the room; `street.py` the
  corner, `houses.py` its house fronts; `textures/` photographs with the marks of
  years on them; `build.py` and `render.py` the two programs.
- `project/` is what `build.py` writes: generated, not in git. A bake takes one
  to nine minutes; the first one also builds the models.
- The photographed surfaces and skies are those of `examples/photo_set`
  (`docs/ASSET_LIBRARY.md`): the first build downloads them, later ones keep them.
  Furniture, house fronts, street furniture and the car are recipes of
  `examples/models`; what stands there many times takes `props=MANY` and stays
  one draw call.
- `DAI_BIN` names another build of `dai`, `DAI_SHADER_DIR` its shaders.
  `render.py --help` for quality, effects, size and a single scene or camera.

Cost at 1280x720 `high`, RTX 3060, GPU median, scenes before they were furnished
(a6e6483) -> now: interior 0.84 -> 0.92 ms, street_night 1.30 -> 1.64 ms. Draw
calls 189 -> 60 and 349 -> 219, textures 31 -> 97 MB and 80 -> 187 MB.

When comparing, name commit, quality, size and frame time (`dai perf`) with every
picture. The target and earlier results are kept outside the repository.
Test: `tests/agent_light.py` covers the baking commands these scenes use.
