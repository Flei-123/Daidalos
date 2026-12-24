# shaders/include

GLSL shared by several stages, pulled in with
`#include "include/<file>"` (`GL_GOOGLE_include_directive`). Not compiled on
their own; `build.sh` compiles every `shaders/*.vert|*.frag`.

- `frame.glsl` - per frame uniforms, mirrors `FrameUBO` in `src/rhi_vulkan.hpp`
- `lamps.glsl` - the lamps as the host uploads them, and their reach
- `lighting.glsl` - shadow, lights, ambient and fog for every lit surface
- `history.glsl` - what the averaged picture remembers of the depth, for `fxaa.frag` and `temporal.frag`
- `fog.glsl` - haze and ground fog, for `lighting.glsl`, the sky and the effects
- `pyramid.glsl` - reading the levels of the bloom
- `rain_cover.glsl`, `wet.glsl` - what is open to the rain, and how wet surfaces look
- `sky.glsl` - the procedural sky colour (sky pass and reflections)
- `terrain.glsl` - terrain uniforms and height lookup, mirrors `TerrainUBO`
