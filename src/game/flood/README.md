# src/game/flood

Rooms that hold water, openings and pumps between them, and what eye and ear get of it
(docs/DIVING.md).

- `flood_model.*`: the water alone (levels, flow, door load); no engine types.
- `game_flood.*`: reads rooms from the scene each tick, answers "is there water here".
- `flood_view.cpp`: hands rooms and looks to the renderer. `dive_sound.*`: the mix state.
- `flood_calls.cpp`: `water.depth/room/opening` for scripts.
- Tests: `tests/agent_diving.py`, `tests/agent_swim.py`.
