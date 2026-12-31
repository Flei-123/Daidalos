# Touches

One list of touches per tick, made from the physics' contacts; sound and effect
both read it. Docs: docs/TOUCH.md.

- `touch_sense.cpp` contacts to touches (hit, slide, roll; limits)
- `touch_matter.cpp` what a thing is made of
- `touch_wheels.cpp` touches of tyres that slide or roll over loose ground
- `touch_sound.cpp` bank event `touch_<matter>_<kind>`
- `touch_effect.cpp` particles per matter

Callers: `game.cpp` (every tick), the film stage (collects `heard()`).
Tests: `tests/agent_scene_kit.py`, `tests/agent_vehicle.py` (wheels).
