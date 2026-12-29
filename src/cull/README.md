# src/cull

CPU occlusion culling (docs/OCCLUSION.md). No Vulkan, no game state.

- `occlusion.*` the small depth picture: draws boxes and lowered ground,
  answers whether a box is hidden.
- `solid_box.*` which meshes are solid boxes; joins boxes standing side by side.
- `quat.hpp` two rotations.

Caller: `src/rhi_vulkan_occlusion.cpp`. Test: `tests/test_occlusion.cpp`.
