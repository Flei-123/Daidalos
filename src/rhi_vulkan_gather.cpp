// The places a gathered picture is taken from are spread evenly over the lens and
// around the middle of the pixel. The frames take those of the lens in a shuffled
// order: what moves must not end up blurred towards one side.

#include "rhi_vulkan_gather.hpp"

#include "halton.hpp"
#include "rhi_vulkan_denoise.hpp"
#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"

#include <algorithm>
#include <vector>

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

// Which of the spots this frame takes.
uint32_t shuffled(const Gather &g) {
    const uint32_t BASE = 7;
    const float own = halton(g.index + 1, BASE);
    uint32_t rank = 0;
    for (uint32_t i = 0; i < g.count; ++i) rank += halton(i + 1, BASE) < own;
    return rank;
}

std::vector<Spot> spiral(uint32_t count, float (*radius)(float share)) {
    std::vector<Spot> spots(count);
    for (uint32_t i = 0; i < count; ++i) spots[i] = at_angle(radius(((float)i + 0.5f) / (float)count), i);
    return spots;
}

// Few spots of a spiral lie more to one side, and farther apart in one direction: a lamp out of
// focus would be longer than wide. Turned into places around the middle that spread evenly.
std::vector<Spot> evened(std::vector<Spot> spots, float spread) {
    const float share = 1.0f / (float)spots.size();
    Spot middle{ 0, 0 };
    for (const Spot &s : spots) { middle.x += s.x * share; middle.y += s.y * share; }
    float xx = 0, xy = 0, yy = 0;
    for (Spot &s : spots) {
        s.x -= middle.x; s.y -= middle.y;
        xx += s.x * s.x * share; xy += s.x * s.y * share; yy += s.y * s.y * share;
    }
    // times the inverse of the root of their covariance
    const float root = sqrtf(std::max(xx * yy - xy * xy, 0.0f)), size = root * sqrtf(xx + yy + 2.0f * root);
    const bool on_a_line = size < 1e-6f;        // two frames
    for (Spot &s : spots)
        s = on_a_line ? Spot{ s.x * spread, s.y * spread }
                      : Spot{ spread * ((yy + root) * s.x - xy * s.y) / size, spread * ((xx + root) * s.y - xy * s.x) / size };
    return spots;
}

Spot spot_of_lens(const Gather &g) {
    const float SPREAD = 0.5f;      // of a full disc
    return evened(spiral(g.count, [](float share) { return sqrtf(share); }), SPREAD)[shuffled(g)];
}

// Normally distributed: a filter without an edge of its own. The frames go round the middle,
// two in a row close to each other: where they jump, the trail of a spark has joints.
Spot spot_of_pixel(const Gather &g) {
    std::vector<Spot> spots = evened(spiral(g.count, [](float share) { return sqrtf(-2.0f * logf(1.0f - share)); }), PIXEL_SPREAD);
    std::sort(spots.begin(), spots.end(), [](const Spot &a, const Spot &b) { return atan2f(a.y, a.x) < atan2f(b.y, b.x); });
    return spots[g.index];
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

void vk_gather_shift(const dai_renderer *r, float shift[2]) {
    const Spot spot = spot_of_pixel(r->gather);
    shift[0] = spot.x / PIXEL_SPREAD;
    shift[1] = spot.y / PIXEL_SPREAD;
}

float vk_gather_brightest(const dai_renderer *r) { return BRIGHTEST / r->exposure; }

float vk_gather_share(const dai_renderer *r) {
    return vk_gathers(r) ? 1.0f / (float)r->gather.count : 1.0f;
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
    run.push.settings[1] = vk_gather_brightest(r);
    vk_effect_run(r, run);
    if (!r->gather.last()) return nullptr;
    return vk_denoises(r) ? vk_denoise_record(r, sum) : &sum;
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
