# src/particles

What particles need besides the list of them in `src/dai_particles.cpp`.

- `air_current.hpp` wind with eddies that carries smoke, sparks and flakes.
- `fair_share.hpp` what each emitter may use of a pool that is too small for all.
- `flame_gas.hpp` burning gas on a grid, seen from the side: the simulation the pictures of
  flames are taken from.
- `puff_pictures.cpp`, `flame_pictures.cpp` compute the pictures of smoke puffs (which way
  their surface faces, how thick they are) and of flames, once, in the background, when a
  scene with an emitter of that look is loaded (`dai_render_particles_expect`).
  `pictures.hpp` is their entry point, `kept_pictures.hpp` the one that keeps them in the
  texture cache, called by `src/rhi_vulkan_particles.cpp`. Whoever changes what they
  compute raises `PICTURES_VERSION`;
  `lattice_noise.hpp` is the noise both are made of.
- What a scene can say about it: `docs/EFFECTS.md`.
- Tests: `tests/test_particles.cpp`, `tests/test_smoke.cpp`, `tests/test_first_picture.cpp` (keeping them).
