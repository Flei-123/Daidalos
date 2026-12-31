#include "rhi_vulkan_underwater.hpp"
#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_sea.hpp"

#include "dai_underwater.h"

#include <algorithm>

namespace {

const float NEAR_WATER = 1.0f;      // metres above the crests from which the near plane may dip in
const uint32_t kImages = 2, kBlock = 2, kSea = 6, kBindings = 4;    // scene, depth, values, sea

// Mirrors the Water block in shaders/underwater.frag.
struct UnderwaterUBO {
    float extent[4], surface[4], shallow[4], deep[4];
    float sea_tile[DAI_SEA_TILES][4];
    float state[4];
    float room_lo[DAI_WATER_ROOMS][4], room_hi[DAI_WATER_ROOMS][4];
    float room_color[DAI_WATER_ROOMS][4], room_deep[DAI_WATER_ROOMS][4];
};

void set4(float out[4], float x, float y, float z, float w) { out[0] = x; out[1] = y; out[2] = z; out[3] = w; }

} // namespace

struct dai_underwater {
    bool on = false;
    std::vector<dai_water_room> rooms;
    dai_water_look open{};
    float deep_at = 8.0f, time = 0.0f;

    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set[FRAMES_IN_FLIGHT] = {};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
    GpuBuffer ubo[FRAMES_IN_FLIGHT];
};

namespace {

bool wet(const dai_water_room &room) { return room.level > room.lo.y + 0.001f; }

bool eye_near_sea(const dai_renderer *r, const float eye[3]) {
    if (!r->water_on) return false;
    const dai_water_desc &w = r->water_desc;
    SeaValues sea{};
    if (vk_sea_active(r)) vk_sea_values(r, &sea);
    return eye[0] >= w.min_x && eye[0] <= w.max_x && eye[2] >= w.min_z && eye[2] <= w.max_z &&
           eye[1] < w.level + sea.sea[0] + NEAR_WATER;
}

bool build(dai_renderer *r, dai_underwater *u) {
    const VkDescriptorSetLayoutBinding b[kBindings] = {
        { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { kBlock, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { kSea, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
    };
    VkDescriptorSetLayoutCreateInfo dlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    dlc.bindingCount = kBindings; dlc.pBindings = b;
    if (vkCreateDescriptorSetLayout(r->dev, &dlc, nullptr, &u->dsl) != VK_SUCCESS) return false;
    const VkDescriptorPoolSize ps[2] = {
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, (kImages + 1) * FRAMES_IN_FLIGHT },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, FRAMES_IN_FLIGHT } };
    VkDescriptorPoolCreateInfo dpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpc.maxSets = FRAMES_IN_FLIGHT; dpc.poolSizeCount = 2; dpc.pPoolSizes = ps;
    if (vkCreateDescriptorPool(r->dev, &dpc, nullptr, &u->pool) != VK_SUCCESS) return false;
    const std::vector<VkDescriptorSetLayout> layouts(FRAMES_IN_FLIGHT, u->dsl);
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    dsa.descriptorPool = u->pool; dsa.descriptorSetCount = FRAMES_IN_FLIGHT; dsa.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(r->dev, &dsa, u->set) != VK_SUCCESS) return false;

    const VkDescriptorSetLayout sets[2] = { r->dsl, u->dsl };
    const VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, 4 * sizeof(float) };
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 2; plci.pSetLayouts = sets;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(r->dev, &plci, nullptr, &u->layout) != VK_SUCCESS) return false;
    PipelineSpec s;
    s.vert = "post.vert.spv"; s.frag = "underwater.frag.spv";
    s.layout = u->layout;
    s.depth_test = s.depth_write = false;
    s.depth = VK_FORMAT_UNDEFINED;
    s.color = r->hdr_format;
    if (!vk_build_pipeline(r, s, &u->pipe)) return false;
    for (GpuBuffer &ubo : u->ubo)
        if (!vk_make_buffer(r, sizeof(UnderwaterUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, HOST_MEMORY, &ubo, true))
            return false;
    return true;
}

void fill(const dai_renderer *r, const dai_underwater &u, UnderwaterUBO *out) {
    *out = UnderwaterUBO{};
    SeaValues sea{};
    if (vk_sea_active(r)) vk_sea_values(r, &sea);
    const dai_water_desc &w = r->water_desc;
    set4(out->extent, w.min_x, w.min_z, w.max_x, w.max_z);
    set4(out->surface, w.level, u.deep_at, u.open.clarity, vk_sea_active(r) ? sea.sea[0] : 0.0f);
    set4(out->shallow, u.open.color.x, u.open.color.y, u.open.color.z, u.open.motes);
    set4(out->deep, u.open.deep_color.x, u.open.deep_color.y, u.open.deep_color.z, u.open.caustics);
    std::memcpy(out->sea_tile, sea.tile, sizeof(out->sea_tile));
    set4(out->state, r->water_on ? 1.0f : 0.0f, u.time, (float)u.rooms.size(), 0.0f);
    for (size_t i = 0; i < u.rooms.size(); ++i) {
        const dai_water_room &m = u.rooms[i];
        set4(out->room_lo[i], m.lo.x, m.lo.y, m.lo.z, m.level);
        set4(out->room_hi[i], m.hi.x, m.hi.y, m.hi.z, m.look.clarity);
        set4(out->room_color[i], m.look.color.x, m.look.color.y, m.look.color.z, m.look.motes);
        set4(out->room_deep[i], m.look.deep_color.x, m.look.deep_color.y, m.look.deep_color.z, m.look.caustics);
    }
}

void write_set(dai_renderer *r, dai_underwater *u, VkImageView scene) {
    const VkImageLayout READ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkDescriptorImageInfo images[3] = { { r->post_sampler, scene, READ },
                                              { r->output_sampler, vk_effects_depth(r), READ },
                                              { r->data_sampler, vk_sea_moved(r), READ } };
    const VkDescriptorBufferInfo block{ u->ubo[r->slot].buf, 0, sizeof(UnderwaterUBO) };
    const uint32_t at[kBindings] = { 0, 1, kSea, kBlock };
    VkWriteDescriptorSet wr[kBindings]{};
    for (uint32_t i = 0; i < kBindings; ++i) {
        wr[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wr[i].dstSet = u->set[r->slot]; wr[i].dstBinding = at[i]; wr[i].descriptorCount = 1;
        wr[i].descriptorType = at[i] == kBlock ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                               : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        if (at[i] == kBlock) wr[i].pBufferInfo = &block;
        else wr[i].pImageInfo = &images[i];
    }
    vkUpdateDescriptorSets(r->dev, kBindings, wr, 0, nullptr);
}

} // namespace

bool vk_underwater_active(const dai_renderer *r) {
    const dai_underwater *u = r->underwater;
    if (!u || !u->on || r->ortho_size > 0.0f) return false;
    if (std::any_of(u->rooms.begin(), u->rooms.end(), wet)) return true;
    return eye_near_sea(r, r->eye) || (vk_view_count(r) > 1 && eye_near_sea(r, r->view2_eye));
}

bool vk_underwater_ensure(dai_renderer *r) {
    // only a world with water can be dived into; `on` stays false until the game says so
    if (!r->underwater && !r->water_on) return true;
    if (!r->underwater) r->underwater = new dai_underwater();
    return r->underwater->pipe || build(r, r->underwater);
}

bool vk_underwater_prepare(dai_renderer *r) {
    dai_underwater *u = r->underwater;
    if (!u->pipe && !build(r, u)) return false;
    // without any open water the shader still wants its (empty) pictures
    if (!vk_sea_make(r)) return false;
    vk_sea_record(r);
    UnderwaterUBO values;
    fill(r, *u, &values);
    std::memcpy(u->ubo[r->slot].mapped, &values, sizeof(values));
    return true;
}

void vk_underwater_run(dai_renderer *r, const Image &from, const Image &to) {
    dai_underwater *u = r->underwater;
    write_set(r, u, from.view);
    vk_color_to_target(r, to.image);
    for (int view = 0; view < vk_view_count(r); ++view) {
        float rect[4];
        FullscreenPass p;
        p.area = vk_effect_area(r, view, 1, rect);
        if (!p.area.extent.width || !p.area.extent.height) continue;
        const uint32_t offset = (uint32_t)view * r->ubo_stride;
        const VkDescriptorSet sets[2] = { r->frame->dset, u->set[r->slot] };
        p.target = to.view;
        p.pipe = u->pipe;
        p.layout = u->layout;
        p.sets = sets; p.set_count = 2;
        p.dynamic_offset = &offset;
        p.push = rect; p.push_size = sizeof(rect);
        vk_fullscreen_pass(r, p);
    }
    vk_color_to_sampled(r, to.image);
}

int vk_underwater_rooms(const dai_renderer *r, float lo[][4], float hi[][4]) {
    const dai_underwater *u = r->underwater;
    if (!u || !u->on) return 0;
    for (size_t i = 0; i < u->rooms.size(); ++i) {
        const dai_water_room &m = u->rooms[i];
        set4(lo[i], m.lo.x, m.lo.y, m.lo.z, 0.0f);
        set4(hi[i], m.hi.x, m.hi.y, m.hi.z, 0.0f);
    }
    return (int)u->rooms.size();
}

void vk_underwater_destroy(dai_renderer *r) {
    dai_underwater *u = r->underwater;
    if (!u) return;
    vkDeviceWaitIdle(r->dev);
    for (GpuBuffer &ubo : u->ubo) vk_free_buffer(r, &ubo);
    if (u->pipe) vkDestroyPipeline(r->dev, u->pipe, nullptr);
    if (u->layout) vkDestroyPipelineLayout(r->dev, u->layout, nullptr);
    if (u->pool) vkDestroyDescriptorPool(r->dev, u->pool, nullptr);
    if (u->dsl) vkDestroyDescriptorSetLayout(r->dev, u->dsl, nullptr);
    delete u;
    r->underwater = nullptr;
}

extern "C" void dai_render_underwater(dai_renderer *r, const dai_underwater_desc *desc) {
    if (!r || (!desc && !r->underwater)) return;
    if (!r->underwater) r->underwater = new dai_underwater();
    dai_underwater *u = r->underwater;
    u->on = desc != nullptr;
    u->rooms.clear();
    if (!desc) return;
    u->rooms.assign(desc->rooms, desc->rooms + std::max(desc->room_count, 0));
    // the shader has room for a few: those nearest to the eye
    const auto away = [r](const dai_water_room &m) {
        const float dx = std::max({ m.lo.x - r->eye[0], 0.0f, r->eye[0] - m.hi.x });
        const float dy = std::max({ m.lo.y - r->eye[1], 0.0f, r->eye[1] - m.hi.y });
        const float dz = std::max({ m.lo.z - r->eye[2], 0.0f, r->eye[2] - m.hi.z });
        return dx * dx + dy * dy + dz * dz;
    };
    if (u->rooms.size() > DAI_WATER_ROOMS) {
        std::stable_sort(u->rooms.begin(), u->rooms.end(),
                         [&](const dai_water_room &a, const dai_water_room &b) { return away(a) < away(b); });
        u->rooms.resize(DAI_WATER_ROOMS);
    }
    u->open = desc->open;
    u->deep_at = desc->deep_at;
    u->time = desc->time;
}
