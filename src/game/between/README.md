# src/game/between

What the world looks like between two ticks. The game ticks 60 times a second; a
film takes many frames for one picture, and in slow motion many pictures within
one tick.

- `blend.*` two lists of drawn things and how far between them, without a game.
- `between_ticks.*` the last two ticks of the running game. `src/film/stage.cpp`
  keeps them (`keep_tick` in `staging.hpp`), `render_frame` draws what lies
  between, `shown_transform` is where a watched node is at that moment, for the
  camera.
- `last_frame.*` what the last frame drew, kept while motion blur is on: the
  renderer needs to know where each thing was (`dai_render_motion`). A film says
  with `open_shutter` how much of the way is smeared, a game with the effect
  `motion_blur`.

Everything that is drawn as an instance goes through here: bodies, nodes that
behaviours move, the joints of figures. What knows its own time (water, particles,
weather, tracks of a film) is asked for the moment itself (`since_tick`), and the
shake of the camera blends its last two ticks. A hit stop has nothing between them.

Tests: `tests/test_between.cpp`, `tests/test_motion_blur.cpp`, in a film `tests/agent_film_motion.py`.
