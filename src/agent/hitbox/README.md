# hitbox

Fits simple shapes to a model once, when it is made. `box_fit.cpp` is pure
geometry; `model_hitbox.cpp` writes `<model>.glb.hit` and holds the project's
opt-in. The game reads the file in `src/game/hitbox_file.cpp`.

Callers: `model.build`, `model.hitbox`, `project.create`.
Test: `tests/agent_scene_check.py`.
