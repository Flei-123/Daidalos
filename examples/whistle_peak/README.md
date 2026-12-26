# examples/whistle_peak

An amusement park in the snow, seen through the visitor's eyes and playable from the bus
stop to the last scene: real scale, four scenes. Road, gate and main street are dressed,
the rest is still a grey-box. Built only with the commands an agent has.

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
- `dress_road.py` and `dress_street.py` put the models of `examples/models/park_kit` over
  the shapes of places 1 and 2: the shapes turn invisible and stay what the visitor bumps
  into. `dressing.py` puts one house together from ground floor, upper floor, sign and
  goods. `surroundings.py` makes up the valley: mountains, forest, snowfall.
- Lights come in groups: one node with `lamps.js`, below it glowing bulbs and two or three
  real lamps per house. The group wakes, stutters and sleeps as one.
- `walk_film.py` writes `walk.film` into the project, 15 seconds through gate and street:
  `build/dai film.render project=examples/whistle_peak/project film=walk.film out=walk.mp4`
- Budget: 1080p `high` under 8 ms on an RTX 3060 (`scenes/*.budget.json`).
- Test: `tests/park_check.py`, own line in `tools/run_tests.sh` (about ten minutes, so
  not part of `tests/test_agent.py`).
