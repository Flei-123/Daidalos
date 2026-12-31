// The probe pass of the live grid: which probes are due, and the draw that
// computes them.

#include "rhi_vulkan_bounce.hpp"
#include "rhi_vulkan_bounce_images.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_rays.hpp"

#include <algorithm>

struct dai_bounce {
    ProbeImages images;
    ScenePipeline *pipe = nullptr;
    ProbeGrid grid;
    bool bound = false;         // set 0 shows the live volumes
    bool settle = true;         // the next pass computes everything from nothing
    bool still = false;         // a picture is being drawn that must not change
    int  next_slice = 0;
    uint32_t turn = 0;
};

namespace {

const uint32_t SHADER_BITS = SCENE_RAYS | SCENE_BAKED_LIGHT | SCENE_LIVE_PROBES;
const float LIVE_KEEP = 0.6f;   // of the old value: higher is calmer, lower follows a lamp sooner
// From nothing: each of the first rounds brings one more bounce, the others are averaged.
const int SETTLE_ROUNDS = 6, BOUNCE_ROUNDS = 3;

struct Push { int32_t round, fresh; float keep; int32_t rays; };

bool create(dai_renderer *r) {
    dai_bounce *b = r->bounce = new dai_bounce();
    PipelineSpec p;
    p.vert = "post.vert.spv"; p.frag = "bounce.frag.spv";
    p.rays = true;
    p.layout = r->layout;
    p.depth_test = p.depth_write = false;
    p.depth = VK_FORMAT_UNDEFINED;
    p.color = VK_FORMAT_R16G16B16A16_SFLOAT;
    p.color_count = PROBE_IMAGES;
    p.pass = SHADER_BITS;
    p.resolved = true;
    b->pipe = vk_create_scene_pipeline(r, p, SHADER_BITS | SCENE_SPOT_SHADOWS | SCENE_AREA_LAMPS | SCENE_PAINTED_SKY);
    if (b->pipe && vk_probe_images_create(r, probe_level(true), &b->images)) return true;
    vk_bounce_destroy(r);
    r->pipeline_missing = true;
    return false;
}

void release_binding(dai_renderer *r) {
    dai_bounce *b = r->bounce;
    if (!b || !b->bound) return;
    vk_baked_light_bind(r);
    b->bound = false;
    b->settle = true;
}

void place(dai_renderer *r, const ProbeLevel &level) {
    dai_bounce *b = r->bounce;
    float low[3], high[3];
    vk_rays_bounds(r, low, high);
    const bool anew = b->still && r->gather.index == 0;
    const ProbeGrid next = place_probes(level, low, high, r->eye, anew ? ProbeGrid{} : b->grid);
    if (probe_grid_replaced(b->grid, next)) b->settle = true;
    b->grid = next;
}

void draw_slices(dai_renderer *r, int first, int slices, const Push &push) {
    dai_bounce *b = r->bounce;
    VkRenderingAttachmentInfo colors[PROBE_IMAGES];
    for (int i = 0; i < PROBE_IMAGES; ++i) {
        colors[i] = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colors[i].imageView = b->images.atlas[i].view;
        colors[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colors[i].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; colors[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    const VkRect2D area{ { 0, first * b->grid.count[1] },
                         { (uint32_t)b->grid.count[0], (uint32_t)(slices * b->grid.count[1]) } };
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = area;
    ri.layerCount = 1; ri.colorAttachmentCount = PROBE_IMAGES; ri.pColorAttachments = colors;
    vk_probe_atlas_to_target(r, b->images);
    vkCmdBeginRendering(r->cmd, &ri);
    vk_set_full_viewport(r->cmd, probe_level(true).most[0], probe_level(true).most[1] * probe_level(true).most[2]);
    vkCmdSetScissor(r->cmd, 0, 1, &area);
    if (vk_bind_scene_pipeline(r, b->pipe, SHADER_BITS)) {
        const uint32_t main_view = 0;
        vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &r->frame->dset, 1, &main_view);
        vk_rays_bind(r, r->layout, true);
        vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(push), &push);
        vkCmdDraw(r->cmd, 3, 1, 0, 0);
    }
    vkCmdEndRendering(r->cmd);
    vk_probe_atlas_publish(r, b->images, b->grid, first, slices);
}

void settle(dai_renderer *r, const ProbeLevel &level) {
    for (int round = 0; round < SETTLE_ROUNDS; ++round) {
        // a running mean from the last of the bounce rounds on
        const int averaged = std::max(0, round - BOUNCE_ROUNDS + 1);
        const Push push{ round, round == 0, averaged / (averaged + 1.0f), level.rays };
        draw_slices(r, 0, r->bounce->grid.count[2], push);
    }
    r->bounce->settle = false;
    r->bounce->next_slice = 0;
}

void advance(dai_renderer *r, const ProbeLevel &level) {
    dai_bounce *b = r->bounce;
    const int total = b->grid.count[2], per_slice = b->grid.count[0] * b->grid.count[1];
    const int first = b->next_slice < total ? b->next_slice : 0;
    const int slices = std::min(total - first, std::max(1, level.probes_per_frame / per_slice));
    draw_slices(r, first, slices, Push{ (int32_t)(++b->turn % 1024), 0, LIVE_KEEP, level.rays });
    b->next_slice = first + slices;
}

} // namespace

bool vk_bounce_active(const dai_renderer *r) {
    return r->active.bounce >= DAI_BOUNCE_MEDIUM && !vk_reflection_probes_capturing(r);
}

uint32_t vk_bounce_prepare(dai_renderer *r, bool rays_ready) {
    const uint32_t bits = SCENE_BAKED_LIGHT | SCENE_LIVE_PROBES;
    if (r->side_view) return r->bounce && r->bounce->bound ? bits : 0;      // reads what the main view made
    if (!vk_bounce_active(r) || !rays_ready || (!r->bounce && !create(r))) {
        release_binding(r);
        return 0;
    }
    place(r, probe_level(r->active.bounce == DAI_BOUNCE_HIGH));
    if (!r->bounce->bound) {
        vk_probe_images_bind(r, r->bounce->images);
        r->bounce->bound = true;
    }
    return bits;
}

void vk_bounce_record(dai_renderer *r) {
    dai_bounce *b = r->bounce;
    if (!b || !b->bound || r->side_view || ((b->still || r->light_held) && !b->settle)) return;
    const ProbeLevel &level = probe_level(r->active.bounce == DAI_BOUNCE_HIGH);
    if (b->settle) settle(r, level);
    else advance(r, level);
}

void vk_bounce_uniforms(const dai_renderer *r, FrameUBO *u) {
    const dai_bounce *b = r->bounce;
    if (!b || !b->bound) return;
    for (int a = 0; a < 3; ++a) {
        u->probe_origin[a] = b->grid.first[a] * b->grid.spacing;
        u->probe_scale[a] = (float)b->grid.count[a];
    }
    u->probe_origin[3] = 1.0f;
    u->probe_scale[3] = b->grid.spacing;
}

extern "C" void dai_render_hold_light(dai_renderer *r, int hold) {
    if (r) r->light_held = hold != 0;
}

void vk_bounce_still(dai_renderer *r, bool still) {
    // made here as well: the first picture of all can be a still one
    if (!r->bounce && (!vk_bounce_active(r) || !create(r))) return;
    r->bounce->still = still;
    // the light of one picture is worked out once, however many frames it has
    if (still && r->gather.index == 0) r->bounce->settle = true;
}

void vk_bounce_again(dai_renderer *r) {
    if (r->bounce) r->bounce->settle = true;
}

void vk_bounce_unbound(dai_renderer *r) {
    if (r->bounce) r->bounce->bound = false;
}

void vk_bounce_destroy(dai_renderer *r) {
    dai_bounce *b = r->bounce;
    if (!b) return;
    vk_destroy_scene_pipeline(r, &b->pipe);
    vk_probe_images_destroy(r, &b->images);
    delete b;
    r->bounce = nullptr;
}
