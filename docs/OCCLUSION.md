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
- **Always drawn:** what wears a screen or mirror, so that its sight query is answered.
- **Not culled:** shadows, the water's mirror, reflection probes, screens and mirrors
  (their pictures are drawn whole), orthographic cameras.
- **Off and counters:** `occlusion=false` on `perf` and `shot`;
  `perf` reports `drawn`, `hidden`, `draw_calls`.

For walls to hide, build them from boxes: a wall with a door hole cut by csg is
not a box and hides nothing, three boxes around the hole do.

**What it is worth** depends on what is behind the wall: many cheap boxes cost
less to draw than to test, detailed models are worth hiding.

**Glass:** only three pictures of the background are taken per frame for bending
glass. Hidden glass no longer uses them up, so glass seen through a doorway can
look more refracted with culling than without it.
