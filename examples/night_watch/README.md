# examples/night_watch

A small level that uses what a story game needs: a yard and two rooms, a key, a
locked door, a lever that opens a gate, a guard that patrols, sees, hears, chases
and gives up, and stairs into a second scene. Built only with the commands an
agent has; the behaviours in `scripts/` hold no coordinates.

    python3 examples/night_watch/build.py
    build/dai playtest project=examples/night_watch/project
    build/dai nav.map project=examples/night_watch/project out=ground.png

- `build.py OUT --broken` cages the key. The playtest bot must report
  `unreachable`.
- Play it: WASD, shift runs, C sneaks, E uses; or a gamepad.
- Test: `tests/agent_bot.py` (part of `tests/test_agent.py`). API:
  `docs/GAME_API.md`.
