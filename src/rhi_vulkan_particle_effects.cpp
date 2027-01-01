// Particle shaders a game brings (docs/EFFECTS.md): their source frame, their code and
// one pipeline for each way particles are drawn.

#include "rhi_vulkan_particles.hpp"

#include "dai_shaders_embed.h"
#include "rhi_vulkan_pipeline.hpp"

#include <cstring>

extern "C" size_t dai_render_effect_source(const char *game_glsl, char *out, size_t size) {
    if (!game_glsl) return 0;
    const std::string text = std::string("#version 450\n#extension GL_GOOGLE_include_directive : require\n")
        + reinterpret_cast<const char *>(dai_effect_prelude) + "\n#line 1\n" + game_glsl + "\n"
        + reinterpret_cast<const char *>(dai_effect_main);
    if (out && size > text.size()) std::memcpy(out, text.c_str(), text.size() + 1);
    return text.size();
}

extern "C" int dai_render_particle_effect(dai_renderer *r, const char *name, const void *spirv, size_t bytes) {
    const uint32_t magic = 0x07230203;
    if (!r || !r->particle_pass || !name || !spirv || bytes < 20 || bytes % 4 || std::memcmp(spirv, &magic, 4)) return -1;
    const std::string key = std::string("effect:") + name;
    std::vector<uint32_t> code(bytes / 4);
    std::memcpy(code.data(), spirv, bytes);
    auto &kept = r->game_shaders[key];
    if (kept == code && vk_particle_effect_index(r, key) >= 0) return DAI_BLEND_FIRST_EFFECT + vk_particle_effect_index(r, key);
    kept = std::move(code);
    const int index = vk_particle_effect_build(r, key);
    return index < 0 ? -1 : DAI_BLEND_FIRST_EFFECT + index;
}
