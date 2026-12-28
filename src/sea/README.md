# src/sea

The waves of a sea as numbers: no scene, no renderer. Docs: `docs/SEA.md`.

- `spectrum.*` which waves a wind raises, in three squares of different size
- `fft.*` from waves to points; `sine.hpp` the same sine on every machine
- `field.*` `Field`: the surface at a moment, `surface_at()` its height above a place
- `picture.*` the same moment as the renderer takes it (`include/dai_sea.h`), with foam

A moment depends on the state of the sea and the second only, never on what was asked
before. Callers: `src/game/sea/`. Tests: `tests/test_sea.cpp`, `tests/test_sea_picture.cpp`.
