# examples/whistle_peak

An amusement park in the snow, seen through the visitor's eyes and playable from the bus
stop to the last scene: real scale, four scenes. Built only with the commands an agent has.

**The words (`texts/`), the behaviours (`scripts/`) and the last two places give the
story away. Play first, read later.**

    python3 examples/whistle_peak/build.py
    build/daidalos_runtime examples/whistle_peak/project
    build/dai playtest project=examples/whistle_peak/project styles='["goal"]' ticks=22000

- The park opens on its title; escape pauses (`kit.gameMenu` in `scripts/player.js`).
- Indoors the torch is on by itself (`scripts/player.js`), F switches it.
- WASD or the left stick walks, the mouse or the right stick looks, shift runs, C ducks,
  E uses. The tunes: `docs/GAME_API.md`, `kit.whistle`.
- Language: *Settings > Project > Language*, `en` or `de`.
- Take a key thing away (`build/dai scene.remove project=... scene=scenes/theatre.daidalos
  name=Fuse`) and the playtest bot says that nobody can finish the park, and why.
- `greybox.py` knows walls, rooms, doors, lamps and televisions; each `place_*.py` puts
  one scene together from them; `scripts/chapter.js` holds the order of the goals.
  Scripts hold no coordinates.
- Puzzle parts: `search.js` (a spot on furniture that yields an item), `relay.js` (several
  switches give one item), `scare.js` (a fright that happens once). Locks, doors, crank and
  levers take "a+b" where two things are needed. Each scene places its own in `errands()`;
  `greybox.spot` makes spots without a shape, so the draw budget of the park stays untouched.
  A new key item also goes into `KEY_THINGS` of `tests/park_check.py`.
- `soundscape/` ambience, footsteps and music (its own README); `scripts/mood.js` picks them.
- `dress_*.py` put the models of `examples/models/park_kit` over the shapes: the shapes turn
  invisible and stay what the visitor bumps into. One file per place: road, street, square,
  theatre, lake, station. `dressing.py` puts one house together from ground floor, upper
  floor, sign and goods, panels a wall and names what plain walls wear.
- `rides.py` the big wheel and the chair swing on the meadow east of the square (park and lake
  see the same ones); `scripts/ride.js` turns every ride.
- `recipe_parts.py` is what the scripts that make recipes up share.
- `coaster.py` makes the timber, rails and wired bulbs along `TRACK` as recipes, for the lake and
  for the park. `surroundings.py` makes up the valley: mountains, forest, lake, snowfall; `ice.py` the floes on the lake.
- `greybox.glimpse` with `scripts/glimpse.js` shows a figure far off for a moment, once.
- Lights come in groups: one node with `lamps.js`, below it glowing bulbs and two or three
  real lamps per house. The group wakes, stutters and sleeps as one.
- `films.py` writes two films into the project: `walk.film`, 15 seconds through gate and
  street, and `visit.film`, on to the carousel, the theatre, the shore and the coaster:
  `build/dai film.render project=examples/whistle_peak/project film=visit.film out=visit.mp4`
- `build_film.py` adds the 40 s film `whistle_peak.film` with its own scenes (`film/`).
- Budget: 1080p `high` under 8 ms on an RTX 3060 (`scenes/*.budget.json`).
- Test: `tests/park_check.py`, own line in `tools/run_tests.sh` (about ten minutes, so
  not part of `tests/test_agent.py`).
