# src/game/sea

Sea and storm of the running game. Docs: `docs/SEA.md`.

- `storm.*` the strength of the storm, its wind and rain; everything that follows it asks here
- `storm_look.cpp` what it does to light, sky, air and emitters
- `lightning.*` when and where it strikes (numbers only), `thunder.cpp` how late it is heard
- `game_sea.cpp`, `sea.hpp` the waves of the scene's water, for `water_height()` and the picture
- `splash.*` when a wave hits, `splash_sites.cpp` where it can, `splash_drops.cpp` what flies,
  `wet_spots.cpp` what stays wet
- `sea_calls.cpp` the scripts' `water` and `storm`

Callers: `game_land.cpp` (every tick), `game_water/_air/_lights/_emitters.cpp`.
Tests: `tests/agent_sea.py`, `tests/test_sea.cpp`.
