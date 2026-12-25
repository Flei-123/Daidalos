# tools/gorge

The dragon flight test view used to judge the renderer: gorge, lake, forest,
rocks, waterfalls, fog, low sun, third person camera. Fixed camera and fixed
placement, so pictures from two builds can be compared pixel for pixel.

- `gorge_shot.cpp` - renders it to a PNG and prints frame time and draw counts,
  with the camera flying down the gorge and standing still
  (`build/gorge_shot <out.png> [width height frames low|medium|high]`,
  built by `build.sh`)
- `gorge_scene.cpp` - layout, camera, light; the ground, the forest and the boulders are
  `src/land` and `dai_render_scatter_create`, as in a scene (docs/LAND.md)
- `gorge_meshes.cpp` - rock and conifer meshes with their levels of detail
- `gorge_land.hpp` - the height function everything samples
