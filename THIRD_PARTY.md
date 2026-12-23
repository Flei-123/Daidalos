# Third party material in Daidalos

Two small libraries are committed under `thirdparty/`, unmodified, so that the
build needs no download:

| Library | Used for | Licence | Version |
|---|---|---|---|
| meshoptimizer (`thirdparty/meshoptimizer`, simplifier + allocator only) | triangle budgets and LODs | MIT, (c) 2016-2026 Arseny Kapoulkine | v1.3, commit 9e1f07b |
| xatlas (`thirdparty/xatlas`) | UV unwrap | MIT, (c) 2018-2020 Jonathan Young | commit f700c77 |

Why these: both are dependency free, widely used (xatlas in Godot and others,
meshoptimizer in most game engines), deterministic when run single threaded,
and replace what would have been the two weakest hand written parts. MIT is
compatible with the GPL-3.0; the licence files lie next to the code.

The other external libraries are fetched at build time and keep their own
licences:

| Library | Used for | Licence |
|---|---|---|
| Vulkan headers / loader | renderer (`thirdparty/win/vulkan-1.def`) | Apache-2.0 (headers), MIT-style loader |
| Talos | the physics engine (`src/physics_talos.cpp`) | MPL-2.0, same author |

The Daidalos source itself is GPL-3.0-or-later with the attribution term of
GPL section 7(b) -- see LICENSE and NOTICE.

Note: the engine no longer ships a Jolt backend. Physics is Talos, the
author's own deterministic engine, under the same licence.
