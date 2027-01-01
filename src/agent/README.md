# src/agent

`build/dai`, the single way an agent drives the engine: one-shot CLI, or JSON
lines on `dai serve` (used by `tools/dai_mcp.py`). No editor code.

- Entry points: `main.cpp` (command line), `protocol.cpp` (answers; stdout is
  reserved for them), `registry.hpp` (the command table), `session.cpp` (the
  running game).
- `playtest_milestones.*` each new objective with tick and picture
- `playtest_run.*` one playthrough of the `playtest` command: `playtest_bot.*`
  its hands, `playtest_plan.*` what it goes for next, `playtest_steer.*`
  directions into keys, `playtest_caution.*` keeping out of the sight of creatures
  (tests `agent_tools.py`, `agent_bot.py`, `agent_story.py`). `perf_probe.*`
  measurement and budget (also `perf`), `style_rules.*` the `style.check` rules.
- Pictures outside a game: `studio.hpp` (renderer and light), `model_stage.hpp`
  (`model.render`), `texture_stage.hpp` (`texture.render`).
- `studio_bridge.*` reaches the Aulos studio for `music.*` and `sound.*`
  (docs/SOUND.md; test `tests/agent_sound.py`); `cmd_voice.cpp`, `cmd_sound_bank.cpp` edits the
  bank entries that have no recipe (test `tests/agent_sound_events.py`).
- `light_stage.*` hands the running game to the light baker (`light.*`).
- One command family per file in `commands/`. The API description (`dai api`,
  `dai help`, `docs/AGENT_API.md`, `api/ACTIONS`, MCP tool schemas) is generated
  from the registry; after changing a command run
  `python3 tools/check_actions.py --write`.

## Adding a command

Drop `commands/cmd_<area>.cpp` in place; the build picks it up.

```cpp
static daiagent::Result run_hello(const daiagent::Args &args) {
    daiagent::Json out = daiagent::Json::object();
    out.set("hello", args.str("name"));
    return daiagent::Result::success(out);
}
static void register_hello() {
    daiagent::add_command({ "hello.say", "Greets someone.",
        { { "name", daiagent::STRING, true, "who" } }, run_hello, false /* writes */ });
}
DAI_COMMAND_MODULE(register_hello)
```

Scene files are edited through `SceneFile` (`scene_file.hpp`), a running game
through `ensure_session()` (`session.hpp`) and `daigame::` (`src/game/game.hpp`).

- Tests: `tests/test_agent.py` (builds a game from nothing and exports it),
  `tools/check_actions.py`.
