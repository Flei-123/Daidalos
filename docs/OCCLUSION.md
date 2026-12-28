# Occlusion culling

What is wholly behind a wall or a hill is not drawn for the camera. On by
default; code in `src/cull/` and `src/rhi_vulkan_occlusion.cpp`.

- **What hides:** meshes that are solid boxes (blockout walls, floors, boxes,
  any model piece whose surface is its bounding box), opaque, not skinned, and
  the terrain. Glass, cut-out materials and everything else never hide.
  Boxes that stand side by side count as one, so modular walls have no seams.
- **How:** each frame the CPU draws the largest of them into a picture 216
  lines high, only where they cover a pixel completely; an instance is left out
  if every pixel its bounding box touches has something nearer. No frame of
  delay: nothing pops in, however fast the camera turns.
- **Not culled:** shadows, the water's mirror, reflection probes, screens with
  a second view (all are culled off while one is drawn), orthographic cameras.
- **Off and counters:** `occlusion=false` on `perf` and `shot`;
  `perf` reports `drawn`, `hidden`, `draw_calls`.

For walls to hide, build them from boxes: a wall with a door hole cut by csg is
not a box and hides nothing, three boxes around the hole do.
