# tools/bench_behaviour

Feasibility of Firn as a gameplay language: one small behaviour (move along x,
turn round at the edges) in Firn, C++ and QuickJS, 1000 objects per frame,
through the C ABI in `include/dai_native.h`.

    ./run.sh

Not part of `build.sh` or `run_tests.sh`: it needs a Firn toolchain.
`behaviour.*` are the three implementations, `world.*` the host objects behind
the ABI, `script.*` the QuickJS binding, `host.cpp` the measurement.

## Result (23.12.2026, firnc 0.1.5342, server load about 90, three runs)

| Behaviour | median ms per frame |
|---|---|
| C++, `get_num`/`set_num` | 0.035 – 0.056 |
| Firn, `get_num`/`set_num` | 0.054 – 0.072 |
| C++, `get_position`/`set_position` | 0.040 – 0.051 |
| QuickJS | 0.81 – 0.89 |

Firn costs 1.3 to 1.5 times C++ for the same calls and is more than ten times
faster than QuickJS. Most of the time is the host's string keyed property
lookup, which all rows share.

## What is missing before Firn can be a gameplay language

- `std.cfn` wraps integer signatures only. `behaviour.fi` declares its own
  holders for `f64` calls, which depends on how Firn represents `fn` values.
- A C function pointer that takes or returns a float struct by value
  (`get_position`, `set_position`, `get_velocity`, `get_vec`, `add_impulse`)
  cannot be called: Firn passes such structs differently from C, and only
  exports get a C ABI thunk (Firn `docs/SHARED-OBJECTS.md`).
- The struct offsets are hard coded (checked by `static_assert` in `world.cpp`).
  `firn-bindgen` does parse `dai_native.h` (function pointers come out as `u64`),
  so a real integration would generate them.
- The shipped runtime does not load native behaviours at all; only the editor
  host does (`examples/editor_demo.cpp`).
