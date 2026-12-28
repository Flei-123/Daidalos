# src/game/float

Nodes with `float.enabled`: `float.cpp` is the model (a damped spring towards the
water below four corners), with the water passed in as a function.
`../game_float.cpp` feeds it `water_height()` and applies it: loose bodies are
pushed, everything else is carried by pose so riders go with it (`../ride/`).
Tests: `tests/test_float.cpp` (own waves), `tests/agent_moving.py`.
