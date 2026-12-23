# tools/gorge

The dragon flight test view used to judge the renderer: gorge, lake, forest,
rocks, waterfalls, fog, low sun, third person camera. Fixed camera and fixed
placement, so pictures from two builds can be compared pixel for pixel.

- `gorge_shot.cpp` - renders it to a PNG and prints frame time and draw counts
  (`build/gorge_shot <out.png> [width height frames]`)
- `gorge_scene.cpp` - layout, camera, light
- `gorge_meshes.cpp` - rock, conifer and ground meshes
- `gorge_land.hpp` - the height function everything samples
