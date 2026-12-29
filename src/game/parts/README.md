# src/game/parts

Parts of a world: scene files attached under an anchor node while the game runs
(docs/STREAMING.md).

- `parts.cpp` when a part is wanted and on which ticks it arrives or leaves.
- `part_read.cpp` disk and parsing on a worker thread; touches no game state.
- `part_nodes.cpp` nodes into the document, remembered changes, out again.
- `part_refresh.cpp` caches that look at the node list.
- `part_calls.cpp` `kit.parts` (include/kit/parts.inl).

Callers: `game.cpp` (start, tick, end), `game_renderer.cpp` (model prewarm),
`game_baked_light.cpp` reads `PartsRun` to put the light maps together.
Test: `tests/agent_parts.py`.
