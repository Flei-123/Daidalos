# Third party material in Daidalos

Three small libraries are committed under `thirdparty/`, unmodified, so that the
build needs no download:

| Library | Used for | Licence | Version |
|---|---|---|---|
| meshoptimizer (`thirdparty/meshoptimizer`, simplifier + allocator only) | triangle budgets and LODs | MIT, (c) 2016-2026 Arseny Kapoulkine | v1.3, commit 9e1f07b |
| xatlas (`thirdparty/xatlas`) | UV unwrap | MIT, (c) 2018-2020 Jonathan Young | commit f700c77 |
| Clay (`thirdparty/clay`, one header) | UI layout, behind `src/uikit/layout.hpp` | zlib, (c) 2024 Nic Barker | v0.14 |

Why these: both are dependency free, widely used (xatlas in Godot and others,
meshoptimizer in most game engines), deterministic when run single threaded,
and replace what would have been the two weakest hand written parts. MIT is
compatible with the GPL-3.0; the licence files lie next to the code.

One table of numbers is committed as well, converted to half floats:

| Data | Used for | Licence | Source |
|---|---|---|---|
| LTC GGX table (`thirdparty/ltc`) | shine of area lamps (`src/rhi_vulkan_area_lamps.cpp`) | BSD style, licence next to it, (c) 2017 Eric Heitz, Jonathan Dupuy, Stephen Hill, David Neubelt | `fit/results/ltc.js` of github.com/selfshadow/ltc_code |

It belongs to the paper "Real-Time Polygonal-Light Shading with Linearly
Transformed Cosines" (Heitz, Dupuy, Hill, Neubelt, ACM SIGGRAPH 2016).

Three fonts for the signs of the example park lie in `examples/models/fonts`, unmodified,
under the SIL Open Font License 1.1 (licence next to each):

| Font | Author |
|---|---|
| Chango | Fontstage |
| Oleo Script | Soytutype |
| Righteous | Astigmatic |

The other external libraries are fetched at build time and keep their own
licences:

| Library | Used for | Licence |
|---|---|---|
| Vulkan headers / loader | renderer (`thirdparty/win/vulkan-1.def`) | Apache-2.0 (headers), MIT-style loader |
| QuickJS-ng (`extern/quickjs`) | runs the scripts of a game | MIT, (c) Fabrice Bellard, Charlie Gordon and others |
| Aulos | sound (`src/dai_audio*.cpp`); brings miniaudio for the sound device (public domain or MIT-0) and part of the CMU Pronouncing Dictionary (BSD 2-clause) | MPL-2.0, same author |
| Talos | the physics engine (`src/physics_talos.cpp`) | MPL-2.0, same author |

The Daidalos source itself is GPL-3.0-or-later with the attribution term of
GPL section 7(b) -- see LICENSE and NOTICE.

Note: the engine no longer ships a Jolt backend. Physics is Talos, the
author's own deterministic engine, under the same licence.
