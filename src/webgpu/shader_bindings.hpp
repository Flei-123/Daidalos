// The numbering tools/web/shaders gives the resources of a translated shader.
#ifndef DAI_WEBGPU_SHADER_BINDINGS_HPP
#define DAI_WEBGPU_SHADER_BINDINGS_HPP

#include <cstdint>

namespace daiweb {

// One GLSL binding owns this many WGSL bindings, one per element of a texture array.
constexpr uint32_t ARRAY_ROOM = 16;
// A combined image sampler's sampler lies this far above its texture.
constexpr uint32_t SAMPLER_BINDINGS = 500;
// Push constants: a uniform block with a dynamic offset (push_constants.py).
constexpr uint32_t PUSH_GROUP = 3;
constexpr uint32_t PUSH_BINDING = 900;

} // namespace daiweb

#endif
