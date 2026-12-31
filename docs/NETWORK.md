# Co-op over the network

Up to four players in one room, joined by a six character code. Code:
`src/net/` (no game code), `src/game/game_net.cpp`, `include/kit/net.inl`.
Example: `examples/coop_room`.

## Model

- **The host has the say.** It runs the world; guests are told where things are.
- **Own player: predicted.** A guest moves at once. The host checks each move
  (speed, at most about 3 m ahead, nothing solid in between) and puts a refused
  one back.
- **Everyone else: interpolated.** Poses arrive at 30 Hz and are shown 120 ms in
  the past, which covers jitter and lost datagrams. With 100 ms of line the other
  player is seen about 220 ms late, but evenly.
- **Uses** of a thing go to the host, which checks the distance. **Values** and
  uses are reliable and ordered; poses are not resent.

## From a behaviour

| call | what it does |
|---|---|
| `kit.net.host(opts)` | opens a room, answers the code |
| `kit.net.join(code, opts)` | asks the LAN; `opts.address` = `"192.168.1.20"` or `"ip:port"` asks one machine |
| `kit.net.status()` | `off`, `searching`, `hosting`, `joined`, `failed` |
| `kit.net.code()`, `me()`, `here(slot)`, `leave()` | the room |
| `kit.net.player(n)` | every frame on the own player, after it moved |
| `kit.net.avatar(n, slot)` | every frame on the player node of another slot |
| `kit.net.sync(n)` | every frame on a thing that moves (up to 32) |
| `kit.net.usable(n, opts)` | `kit.usable` shared: `"used"` arrives on the host |
| `kit.net.set(key, number)`, `get(key)` | host tells everybody (up to 128) |

Both machines run the same scene; **node names** say which node is meant, so
synced nodes need unique names.

## Testing

The same calls work headless through the CLI/MCP (`script.eval`).
`opts.lag`, `opts.jitter` (ms) and `opts.loss` (%) put a bad line on what
arrives. `tests/agent_coop.py` runs two processes with 100 ms, 20 ms and 2 % and
fails when the other player jumps more than 1.5 steps, stands while walking or is
more than 8 cm off; its control run without the buffer must fail that measure.

## LAN and internet

The guest sends its code to UDP ports 47810-47817 (broadcast and loopback);
only the host with that code answers. Windows asks once to let the program
through the firewall. Over the internet use `opts.address` with a forwarded
port. A relay is not built: it would be another `dainet::Transport`
(`src/net/transport.hpp`) plus a way to resolve a code; nothing else changes.

## Trust

Every datagram is length- and range-checked (`src/net/protocol.cpp`), a guest
is known by address and token, wrong codes are rate limited. Traffic is **not
encrypted** and the code is no password: meant for friends on a LAN.

## Limits

- No rewind, replay or save of what came over the line.
- Inventory and `needs` are checked by the one who presses, not by the host.
- Physics bodies are not predicted; a guest sees synced things 220 ms late.
- Players of one room must stay in the same scene; changing it together is up to
  the game.
