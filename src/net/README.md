# src/net

Co-op rooms over UDP (docs/NETWORK.md). No game code in here: it speaks of
slots, poses and ids.

- Entry point: `session.hpp` (`Session::host`, `Session::join`, `receive`,
  `send`), used by `src/game/game_net.cpp`.
- `session_host.cpp`, `session_guest.cpp`: the two sides.
- `transport.hpp`: datagrams; `udp.cpp` sockets, `line.cpp` delay, jitter and
  loss for tests. A relay would be another `Transport`.
- `protocol.*`, `wire.hpp`: the only door for bytes from the network.
- `reliable.*` ordered events, `interpolation.*` smooth remote motion,
  `lobby.*` codes and LAN discovery.
- Tests: `tests/test_net.cpp` (parts and two sessions in one process),
  `tests/agent_coop.py` (two processes, the stutter gate).
