// The places a gathered picture is taken from are spread evenly over the lens and
// around the middle of the pixel. The frames take them in two shuffled orders: what
// moves must not end up blurred towards one side of the lens.

#include "rhi_vulkan_gather.hpp"

#include "halton.hpp"
#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"

#include <algorithm>

namespace {

const uint32_t SMOOTH_EDGES = 4;        // frames whose shifts leave nothing to do for FXAA
const uint32_t SMOOTH_ALONE = 8;        // ... nor for multisampling
const float GOLDEN_ANGLE = 2.39996323f;
const float PIXEL_SPREAD = 0.42f;       // standard deviation in pixels: less shows stairs, more is soft
const float BRIGHTEST = 8.0f;           // light after exposure up to which one frame counts in full: white
const float OVERLAP = 1.25f;            // of the small blurs, or the spots of the lens show between them

struct Spot { float x, y; };

Spot at_angle(float radius, uint32_t place) {
    const float angle = GOLDEN_ANGLE * (float)place;
    return { radius * cosf(angle), radius * sinf(angle) };
}

float share_within(uint32_t place, uint32_t count) { return ((float)place + 0.5f) / (float)count; }

// The rank of this frame's number among those of all frames.
uint32_t shuffled(const Gather &g, uint32_t base) {
    const float own = halton(g.index + 1, base);
    uint32_t rank = 0;
    for (uint32_t i = 0; i < g.count; ++i) rank += halton(i + 1, base) < own;
    return rank;
}

Spot spot_of_lens(const Gather &g) {
    const uint32_t place = shuffled(g, 7);
    return at_angle(sqrtf(share_within(place, g.count)), place);
}

// Normally distributed: a filter without an edge of its own.
Spot spot_of_pixel(const Gather &g) {
    const uint32_t place = shuffled(g, 5);
    return at_angle(PIXEL_SPREAD * sqrtf(-2.0f * logf(1.0f - share_within(place, g.count))), place);
}

// Sideways by a part of the opening, and turned back so that what is in focus stays
// where it is.
void look_through(const dai_renderer *r, Spot spot, Viewpoint *c) {
    const float focus = r->active.focus_distance;
    // blur_size is the blur of what is infinitely far, in 1/1000 of the height
    const float opening = r->active.blur_size * 0.002f * focus / fabsf(c->proj.m[5]);
    const float right = spot.x * opening, up = spot.y * opening;
    for (int i = 0; i < 3; ++i) c->eye[i] += c->view.m[i * 4] * right + c->view.m[i * 4 + 1] * up;
    c->view.m[12] -= right;
    c->view.m[13] -= up;
    c->proj.m[8] -= c->proj.m[0] * right / focus;
    c->proj.m[9] -= c->proj.m[5] * up / focus;
}

} // namespace

bool vk_gathers(const dai_renderer *r) {
    return r->gather.count > 1 && !vk_picture_aside(r);
}

void vk_gather_adapt(const dai_renderer *r, dai_effects *fx) {
    if (!vk_gathers(r)) return;
    if (r->gather.count >= SMOOTH_EDGES) fx->antialias = DAI_ANTIALIAS_OFF;
    else if (fx->antialias == DAI_ANTIALIAS_TAA) fx->antialias = DAI_ANTIALIAS_FXAA;    // its average would be one of averages
}

bool vk_gather_smooths(const dai_renderer *r) { return r->gather.count >= SMOOTH_ALONE; }

void vk_gather_camera(const dai_renderer *r, Viewpoint *camera) {
    if (!vk_gathers(r)) return;
    if (r->active.depth_of_field == DAI_EFFECT_ON && r->ortho_size <= 0.0f)
        look_through(r, spot_of_lens(r->gather), camera);
    const Spot shift = spot_of_pixel(r->gather);
    const float pixels[2] = { shift.x, shift.y };
    vk_shift_picture(r, pixels, &camera->proj);
}

float vk_gather_blur_share(const dai_renderer *r) {
    return vk_gathers(r) ? std::min(1.0f, OVERLAP / sqrtf((float)r->gather.count)) : 1.0f;
}

const Image *vk_gather_record(dai_renderer *r, const Image &lit) {
    const Image &sum = r->scene_effects->sum;
    EffectRun run{ r->gather.index ? PASS_GATHER : PASS_GATHER_FIRST, &sum };
    run.adds = r->gather.index > 0;
    run.inputs[0] = lit.view;
    run.push.settings[0] = 1.0f / (float)r->gather.count;
    run.push.settings[1] = BRIGHTEST / r->exposure;
    vk_effect_run(r, run);
    return r->gather.last() ? &sum : nullptr;
}

VkFormat vk_pick_sum_format(VkPhysicalDevice phys) {
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
                                      VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    VkFormatProperties p;
    vkGetPhysicalDeviceFormatProperties(phys, VK_FORMAT_R32G32B32A32_SFLOAT, &p);
    return (p.optimalTilingFeatures & need) == need ? VK_FORMAT_R32G32B32A32_SFLOAT : VK_FORMAT_R16G16B16A16_SFLOAT;
}

extern "C" void dai_render_gather(dai_renderer *r, uint32_t index, uint32_t count) {
    if (r) r->gather = count > 1 && index < count ? Gather{ index, count } : Gather{};
}
