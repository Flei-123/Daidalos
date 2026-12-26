// Which displays the frame really shows: one occlusion query around every draw of a
// material that wears one. The depth pass has run by then, so a wall in front of a
// screen leaves no pixel of it. The answer is known when the GPU is done with the
// frame, one or two frames later.

#include "rhi_vulkan.hpp"

void vk_sight_create(dai_renderer *r, SightQueries *s) {
    VkQueryPoolCreateInfo qc{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
    qc.queryType = VK_QUERY_TYPE_OCCLUSION;
    qc.queryCount = MAX_SIGHT_QUERIES;
    if (vkCreateQueryPool(r->dev, &qc, nullptr, &s->pool) != VK_SUCCESS) s->pool = VK_NULL_HANDLE;
}

void vk_sight_begin(dai_renderer *r) {
    SightQueries &s = r->frame->sight;
    s.count = 0;
    s.side_view = r->side_view;
    if (s.pool) vkCmdResetQueryPool(r->cmd, s.pool, 0, MAX_SIGHT_QUERIES);
}

bool vk_sight_ask(dai_renderer *r, const MaterialEntry &material) {
    SightQueries &s = r->frame->sight;
    const dai_texture display = material.tex[MAP_EMISSIVE];
    // what a side view sees is not what the player sees
    if (!s.pool || s.side_view || s.count == MAX_SIGHT_QUERIES || !vk_is_display(r, display)) return false;
    s.displays[s.count] = display;
    vkCmdBeginQuery(r->cmd, s.pool, s.count, 0);
    return true;
}

void vk_sight_asked(dai_renderer *r) {
    SightQueries &s = r->frame->sight;
    vkCmdEndQuery(r->cmd, s.pool, s.count++);
}

void vk_sight_collect(dai_renderer *r, const SightQueries &s) {
    if (s.side_view) return;
    r->hidden_displays.clear();
    if (!s.pool || !s.count) return;
    uint32_t pixels[MAX_SIGHT_QUERIES] = {};
    if (vkGetQueryPoolResults(r->dev, s.pool, 0, s.count, sizeof(pixels), pixels, sizeof(pixels[0]), 0) != VK_SUCCESS) return;
    // one display may be on several things, and one of them in sight is enough
    r->hidden_displays.insert(s.displays, s.displays + s.count);
    for (uint32_t i = 0; i < s.count; ++i)
        if (pixels[i]) r->hidden_displays.erase(s.displays[i]);
}

void vk_sight_destroy(dai_renderer *r, SightQueries *s) {
    if (s->pool) vkDestroyQueryPool(r->dev, s->pool, nullptr);
    *s = SightQueries{};
}

extern "C" int dai_render_display_hidden(dai_renderer *r, dai_texture display) {
    return r && r->hidden_displays.count(display) ? 1 : 0;
}
