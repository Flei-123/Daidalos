#include "studio.hpp"

#include "dai_effects.h"

namespace daiagent {
namespace {
const uint32_t SHADOW_SIZE = 4096;
}  // namespace

dai_renderer *open_studio(uint32_t width, uint32_t height, std::string *error) {
    dai_render_desc desc{};
    desc.width = width;
    desc.height = height;
    desc.msaa = 4;
    desc.shadow_size = SHADOW_SIZE;
    char message[256] = { 0 };
    dai_renderer *renderer = dai_render_create(&desc, message, sizeof(message));
    if (!renderer) *error = message;
    return renderer;
}

void light_studio(dai_renderer *renderer, float shadow_extent) {
    dai_render_sun(renderer, dai_vec3{ 0.45f, 0.75f, 0.5f }, dai_vec3{ 1.0f, 0.95f, 0.86f }, 1.7f);
    dai_render_ambient(renderer, dai_vec3{ 0.55f, 0.66f, 0.85f }, dai_vec3{ 0.28f, 0.24f, 0.2f }, 0.6f);
    dai_render_sky(renderer, 0);
    dai_render_clear_color(renderer, 0.32f, 0.38f, 0.46f);
    dai_render_fog(renderer, 0.0f, dai_vec3{ 0, 0, 0 });
    dai_render_exposure(renderer, 1.0f);
    dai_render_shadow_extent(renderer, shadow_extent);
}

bool set_studio_effects(dai_renderer *renderer, const std::string &text, std::string *error) {
    dai_effects effects = {};
    int quality = DAI_QUALITY_MEDIUM;
    char message[256] = { 0 };
    if (!dai_effects_parse(text.c_str(), &effects, &quality, message, sizeof(message))) {
        *error = message;
        return false;
    }
    dai_render_quality(renderer, quality);
    dai_render_effects(renderer, &effects);
    return true;
}

bool read_studio(dai_renderer *renderer, std::vector<uint8_t> &rgba) {
    rgba.resize((size_t)dai_render_width(renderer) * dai_render_height(renderer) * 4);
    return dai_render_readback(renderer, rgba.data(), rgba.size()) == DAI_OK;
}

}  // namespace daiagent
