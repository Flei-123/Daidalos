# check

The rules behind `scene.check` (docs/SCENE_CHECK.md). Caller:
`commands/cmd_scene_check.cpp`.

- `gather.cpp` the running game as things, colliders and walkable ground
  (`model_file.cpp` reads the triangles, `placement.cpp` places and poses them,
  `writing.cpp` finds writing by its shape).
- `rules.cpp` the table of rules; one `rule_*.cpp` per kind of fault. The measure
  for broken layers lives in `../../modelling/layers.cpp`, shared with model.build.
- `allow.cpp` marked exceptions, `pictures.cpp` one picture per finding, under the
  inspection light of `src/game/inspection_light.cpp`.

Test: `tests/agent_scene_check.py`.
