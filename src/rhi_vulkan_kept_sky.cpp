// The painted sky kept as pictures (shaders/include/kept_sky.glsl). Three of them: the frame
// shows the first fading into the second and paints a strip of the third. Once that is done
// each moves up one place, so a cloud changes shape without a step and no frame pays for
// more than a strip. What the wind does to the layer meanwhile the shader works out.
//
// Films see the sky itself: their frames are gathered, and time does not matter.

#include "dai_sky.h"
#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_gather.hpp"
#include "rhi_vulkan_image.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

const uint32_t PICTURES = 3;
const uint32_t WIDTH = 3072, HEIGHT = 768;      // about a pixel of a 1080p view of 70 degrees
const uint32_t STRIPS = 64;                     // frames a picture takes
const uint32_t HASTE = 6;                       // strips per frame at most, while the colours change
const float NOTICED = 0.1f;                     // share by which a colour may be behind before all haste is made
const float CUT = 0.25f;                        // more at once is where another scene begins
const float WIND_CUT = 0.3f;                    // the same for the clouds, 1 = the height of their layer
const VkFormat FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;

struct Look { dai_painted_sky sky; float sun[3]; };

struct Push { float clouds[4], area[4], sun[4]; };      // Part in kept_sky.frag

} // namespace

struct dai_kept_sky {
    Image pictures;
    VkImageView layer[PICTURES] = {};
    VkSampler sampler = VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
    float shape[PICTURES][4] = {};      // FrameUBO::cloud_shape when each was begun
    Look look[PICTURES] = {};           // the same of its colours
    Look last{};                        // of the last frame
    uint32_t from = 0, to = 1, next = 2;
    uint32_t done = 0;                  // strips of `next`
    uint32_t due = 0;                   // strips this frame paints
    bool all_due = true;                // `to` is painted whole by this frame ...
    bool alone = true;                  // ... and shown alone until `next` is done
    bool bound = false;
};

namespace {

bool make_pictures(dai_renderer *r, dai_kept_sky *k) {
    ImageSpec spec;
    spec.type = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    spec.format = FORMAT;
    spec.width = WIDTH; spec.height = HEIGHT; spec.layers = PICTURES;
    spec.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (!vk_image_create(r, spec, &k->pictures)) return false;
    for (uint32_t i = 0; i < PICTURES; ++i) {
        VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = k->pictures.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = FORMAT;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, i, 1 };
        if (vkCreateImageView(r->dev, &vi, nullptr, &k->layer[i]) != VK_SUCCESS) return false;
    }
    OutsideFrame now(r);
    vk_image_transition(r->cmd, k->pictures.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return true;
}

bool make_pipe(dai_renderer *r, dai_kept_sky *k) {
    PipelineSpec p;
    p.vert = "post.vert.spv"; p.frag = "kept_sky.frag.spv";
    p.layout = r->layout;
    p.depth_test = p.depth_write = false;
    p.depth = VK_FORMAT_UNDEFINED;
    p.color = FORMAT;
    p.pass = SCENE_PAINTED_SKY;
    return vk_build_pipeline(r, p, &k->pipe);        // a warm up builds it off the main thread
}

bool make(dai_renderer *r) {
    dai_kept_sky *k = r->kept_sky = new dai_kept_sky();
    k->sampler = vk_smooth_sampler(r, VK_SAMPLER_ADDRESS_MODE_REPEAT);
    if (k->sampler && make_pictures(r, k) && make_pipe(r, k)) return true;
    vk_kept_sky_destroy(r);
    return false;
}

// A strike of lightning takes the place of the sun for some frames. The shader lights clouds
// with it on its own, so the pictures stay with the sun of before.
Look look_of(const dai_renderer *r, const Look &before) {
    Look l{ r->painted_sky, {} };
    std::memcpy(l.sun, r->storm.lightning.glow > 0 ? before.sun : r->sun_dir, sizeof(l.sun));
    return l;
}

float change_of(const dai_vec3 &a, const dai_vec3 &b) {
    const float off = std::max({ std::fabs(a.x - b.x), std::fabs(a.y - b.y), std::fabs(a.z - b.z) });
    return off / std::max({ a.x, a.y, a.z, b.x, b.y, b.z, 1e-5f });
}

float change_of(const dai_sky_stop *a, const dai_sky_stop *b, uint32_t count) {
    float most = 0;
    for (uint32_t i = 0; i < count; ++i) most = std::max(most, change_of(a[i].color, b[i].color));
    return most;
}

// The share by which that differs most which differs most, 1 = another sky.
float change_of(const Look &a, const Look &b) {
    const dai_painted_sky &x = a.sky, &y = b.sky;
    if (x.sunward_count != y.sunward_count || x.away_count != y.away_count) return 1;
    const float sun = std::max({ std::fabs(a.sun[0] - b.sun[0]), std::fabs(a.sun[1] - b.sun[1]), std::fabs(a.sun[2] - b.sun[2]) });
    return std::max({ change_of(x.sunward_stops, y.sunward_stops, x.sunward_count), change_of(x.away_stops, y.away_stops, x.away_count),
                      change_of(x.cloud_low, y.cloud_low), change_of(x.cloud_high, y.cloud_high),
                      std::fabs(x.clouds - y.clouds), std::fabs(x.heaps - y.heaps), sun });
}

void moved_since(const float now[4], const float then[4], float out[2]) {
    out[0] = now[1] - then[1];
    out[1] = now[2] - then[2];
}

void shape_now(const dai_renderer *r, float out[4]) {
    FrameUBO u{};
    vk_painted_sky_uniforms(r, &u);
    std::memcpy(out, u.cloud_shape, sizeof(u.cloud_shape));
}

void to_layout(dai_renderer *r, const dai_kept_sky &k, uint32_t layer, bool target) {
    VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    const VkImageLayout reads = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, writes = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b.oldLayout = target ? reads : writes; b.newLayout = target ? writes : reads;
    b.srcStageMask = target ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    b.srcAccessMask = target ? 0 : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    b.dstStageMask = target ? VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    b.dstAccessMask = target ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = k.pictures.image; b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, layer, 1 };
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(r->cmd, &d);
}

void paint(dai_renderer *r, const dai_kept_sky &k, uint32_t picture, uint32_t first, uint32_t strips) {
    const uint32_t wide = WIDTH / STRIPS, main_view = 0;
    Push push{};
    std::memcpy(push.clouds, k.shape[picture], sizeof(push.clouds));
    push.area[0] = (float)first / STRIPS; push.area[2] = (float)strips / STRIPS; push.area[3] = 1.0f;
    std::memcpy(push.sun, k.look[picture].sun, sizeof(k.look[picture].sun));
    push.sun[3] = 6.2831853f / WIDTH;
    FullscreenPass p;
    p.target = k.layer[picture];
    p.area = { { (int32_t)(first * wide), 0 }, { strips * wide, HEIGHT } };
    p.pipe = k.pipe;
    p.layout = r->layout;
    p.sets = &r->frame->dset; p.set_count = 1;
    p.dynamic_offset = &main_view;
    p.push_stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    p.push = &push; p.push_size = sizeof(push);
    to_layout(r, k, picture, true);
    vk_fullscreen_pass(r, p);
    to_layout(r, k, picture, false);
}

void begin(const dai_renderer *r, dai_kept_sky *k, uint32_t picture, const Look &look) {
    k->look[picture] = look;
    shape_now(r, k->shape[picture]);
}

} // namespace

bool vk_kept_sky_active(const dai_renderer *r) { return vk_painted_sky_active(r) && !vk_gathers(r); }

void vk_kept_sky_ensure(dai_renderer *r) {
    if (vk_kept_sky_active(r) && !r->kept_sky) make(r);     // a failure shows again in the frame
}

bool vk_kept_sky_prepare(dai_renderer *r) {
    if (!vk_kept_sky_active(r)) return true;
    if (!r->kept_sky && !make(r)) return false;
    dai_kept_sky *k = r->kept_sky;
    if (!k->bound) vk_sky_bind(r, k->sampler, k->pictures.view);
    k->bound = true;
    k->due = 0;
    if (r->side_view && !k->all_due) return true;       // drawn beside a frame, which paints its own strip

    const Look look = look_of(r, k->last);
    float shape[4], moved[2];
    shape_now(r, shape);
    moved_since(shape, k->shape[k->alone ? k->to : k->from], moved);
    if (std::max(std::fabs(moved[0]), std::fabs(moved[1])) > WIND_CUT || change_of(look, k->last) > CUT) k->all_due = true;
    k->last = look;
    if (k->all_due) begin(r, k, k->to, look);
    else if (k->done == STRIPS) {
        const uint32_t oldest = k->from;
        k->from = k->to; k->to = k->next; k->next = oldest;
    }
    if (k->all_due || k->done == STRIPS) {
        k->alone = k->all_due;
        k->done = 0;
        begin(r, k, k->next, look);
    }
    const uint32_t haste = 1 + (uint32_t)((HASTE - 1) * std::min(change_of(look, k->look[k->to]) / NOTICED, 1.0f));
    if (!k->all_due) k->due = std::min(haste, STRIPS - k->done);
    return true;
}

void vk_kept_sky_uniforms(const dai_renderer *r, FrameUBO *u) {
    const dai_kept_sky *k = r->kept_sky;
    if (!k || !vk_kept_sky_active(r)) return;
    const uint32_t from = k->alone ? k->to : k->from;
    u->kept_sky[0] = (float)from;
    u->kept_sky[1] = (float)k->to;
    u->kept_sky[2] = (float)k->done / STRIPS;
    moved_since(u->cloud_shape, k->shape[from], u->kept_moved);
    moved_since(u->cloud_shape, k->shape[k->to], u->kept_moved + 2);
}

void vk_kept_sky_record(dai_renderer *r) {
    dai_kept_sky *k = r->kept_sky;
    if (!k || !vk_kept_sky_active(r)) return;
    if (k->all_due) paint(r, *k, k->to, 0, STRIPS);
    else if (k->due) paint(r, *k, k->next, k->done, k->due);
    k->done += k->due;
    if (k->all_due || k->due) vk_timing_mark(r, "clouds");
    k->all_due = false;
}

void vk_kept_sky_again(dai_renderer *r) { if (r->kept_sky) r->kept_sky->all_due = true; }

void vk_kept_sky_unbound(dai_renderer *r) { if (r->kept_sky) r->kept_sky->bound = false; }

void vk_kept_sky_destroy(dai_renderer *r) {
    dai_kept_sky *k = r->kept_sky;
    if (!k) return;
    if (k->pipe) vkDestroyPipeline(r->dev, k->pipe, nullptr);
    if (k->sampler) vkDestroySampler(r->dev, k->sampler, nullptr);
    for (VkImageView view : k->layer) if (view) vkDestroyImageView(r->dev, view, nullptr);
    vk_image_destroy(r, &k->pictures);
    delete k;
    r->kept_sky = nullptr;
}
