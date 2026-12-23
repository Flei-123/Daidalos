# shaders/include

GLSL shared by several stages, pulled in with
`#include "include/<file>"` (`GL_GOOGLE_include_directive`). Not compiled on
their own; `build.sh` compiles every `shaders/*.vert|*.frag`.

- `frame.glsl` - per frame uniforms, mirrors `FrameUBO` in `src/rhi_vulkan.hpp`
