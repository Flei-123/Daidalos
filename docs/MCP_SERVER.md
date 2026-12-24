# Daidalos for AI agents: CLI and MCP

One headless program, `build/dai`, is the way an agent drives the engine. It has
no editor code and no window. `tools/dai_mcp.py` puts the Model Context Protocol
in front of it. Both offer exactly the same commands.

The command reference is [AGENT_API.md](AGENT_API.md), generated from the
command registry (`src/agent/`). This file only explains how to connect.

## Command line

    ./build.sh                                   # builds build/dai
    build/dai help                               # all commands
    build/dai help scene.add                     # one command with its parameters
    build/dai project.create project=/tmp/g name=Tiny
    build/dai scene.add project=/tmp/g name=Floor size='[20,1,20]' motion=static
    build/dai '{"cmd":"scene.inspect","args":{"project":"/tmp/g"}}'

Every answer is one JSON object: `{"ok":true,"data":{...}}` or
`{"ok":false,"error":{"code":"E_...","message":"..."}}`. `--verbose` or
`verbose=true` adds details; the default is short.

## A game loop for an agent

`dai serve` reads one request per line and keeps the running game between
requests (`sim.start`, `sim.step`, `state.query`, `render.shot`). One-shot
commands start and drop their own session. Runs are deterministic: seeded
`Math.random`, a tick-based `Date.now` and recorded input, so `sim.seek` and
`state.load` land on the same state checksum (behaviour API, playtest bot,
budget and style: [GAME_API.md](GAME_API.md)).

    scene.add ...            build the scene
    script.write ...         give a node a behaviour
    sim.step ticks=60 hold=["d"]
    state.query / state.events / state.errors
    render.shot / render.sheet
    playtest out=findings    a bot plays it; sim.seek / state.load to the finding
    check                    run <project>/checks/*.json
    export out=/tmp/out      the finished game

## MCP

The server starts `build/dai serve` itself. Tool names are the command names
with `_` instead of `.` (`scene_add`, `sim_step`). A command that wrote a picture
returns it as an image.

    { "mcpServers": { "daidalos": {
        "command": "python3",
        "args": ["/root/projects/daidalos/tools/dai_mcp.py"],
        "cwd": "/root/projects/daidalos" } } }

JARVIS uses the same command in the `mcp_servers` section of its `config.json`.
Tool names listed there as allowed without confirmation must be the new ones,
e.g. `scene_inspect`, `state_query`, `render_shot`.

| Variable | Meaning |
|---|---|
| `DAI_BIN` | another build of `dai` |
| `DAI_MCP_TIMEOUT` | seconds before a stuck call is killed (default 300) |

## Limits

- Scripts have no execution time limit of their own; an endless loop is ended by
  the MCP timeout and the running game is lost.
- The editor bridge (`tools/daibridge.py`, [BRIDGE.md](BRIDGE.md)) remains for
  steering a running editor window. It is not an agent interface.
