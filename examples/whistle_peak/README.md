# examples/whistle_peak

An amusement park in the snow as a grey-box: real scale, simple shapes, four scenes,
seen through the visitor's eyes and playable from the bus stop to the last scene. Built
only with the commands an agent has.

**The words (`texts/`), the behaviours (`scripts/`) and the last two places give the
story away. Play first, read later.**

    python3 examples/whistle_peak/build.py
    build/daidalos_runtime examples/whistle_peak/project
    build/dai playtest project=examples/whistle_peak/project styles='["goal"]' ticks=22000

- WASD or the left stick walks, the mouse or the right stick looks, shift runs, C ducks,
  E uses. The tunes: `docs/GAME_API.md`, `kit.whistle`.
- Language: *Settings > Project > Language*, `en` or `de`.
- Take a key thing away (`build/dai scene.remove project=... scene=scenes/theatre.daidalos
  name=Fuse`) and the playtest bot says that nobody can finish the park, and why.
- `greybox.py` knows walls, rooms, doors, lamps and televisions; each `place_*.py` puts
  one scene together from them; `scripts/chapter.js` holds the order of the goals.
  Scripts hold no coordinates.
- Shapes only: models, materials and recorded sounds come later. The two figures are
  built by `examples/models/`.
- Test: `tests/park_check.py`, own line in `tools/run_tests.sh` (about ten minutes, so
  not part of `tests/test_agent.py`).
