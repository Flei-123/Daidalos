# coop_room

Two players, one room, a lever that opens the door for both (docs/NETWORK.md).

- `scene.py` builds the project: `build(dai, project)`.
- `scripts/`: `lobby.js` (H hosts, J joins by code), `player.js`, `lever.js`,
  `door.js`.
- Test: `tests/agent_coop.py` runs it in two processes.
