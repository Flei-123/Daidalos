// Heightmap terrain: GPU resources and drawing. Level selection and the other
// arithmetic live in dai_terrain_lod.cpp.

#include "dai_beside.hpp"
#include "rhi_vulkan_terrain.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_rays.hpp"
#include "dai_terrain_lod.hpp"

#include <algorithm>
#include <cstdio>

using daiterrain::Node;

namespace {

const uint32_t kNoiseSize = 256;
const float kRoomBelow = 12, kRoomAbove = 6;   // metres a crater and its rim may add
const int kViews = 3;
const uint32_t LAYER_MAPS = 3 * DAI_TERRAIN_LAYERS;
const uint32_t TERRAIN_BINDINGS = 5, LAYER_BINDING = 3, PARAMS_BINDING = 4;

// Mirrors the Terrain block in shaders/include/terrain.glsl.
struct TerrainUBO {
    float origin[4];
    float range[4];
    float layer[DAI_TERRAIN_LAYERS][4];
    float tiles[4];
    float bumps[4];
    GroundValues ground;
};

struct TerrainPush {
    float eye[4];
    float morph[4];
};

} // namespace

struct dai_terrain {
    std::vector<float> heights;
    daiterrain::Grid grid;
    daiterrain::Tree tree;
    TerrainUBO params{};
    float lod_distance = 0.0f;
    uint64_t version = 0;
    uint32_t layer_tex[LAYER_MAPS] = {};      // layer by layer: colour, normal, occlusion and roughness
    dai_texture height_tex = 0, weight_tex = 0, noise_tex = 0;

    std::vector<Node> nodes;                  // all views, back to back
    uint32_t first[kViews] = {}, count[kViews] = {};
    uint64_t shadow_hash = 0;

    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set[FRAMES_IN_FLIGHT] = {};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    ScenePipeline *pipe = nullptr;
    VkPipeline pipe_shadow = VK_NULL_HANDLE;
    GpuBuffer ubo[FRAMES_IN_FLIGHT], grid_vbo, grid_ibo;
    uint32_t grid_indices = 0;
};

namespace {

bool build_grid_mesh(dai_renderer *r, dai_terrain *t) {
    const uint32_t q = daiterrain::kNodeQuads, side = q + 1;
    std::vector<float> verts;
    std::vector<uint32_t> idx;
    for (uint32_t z = 0; z < side; ++z)
        for (uint32_t x = 0; x < side; ++x) { verts.push_back((float)x); verts.push_back((float)z); }
    // Diagonal from (x+1,z) to (x,z+1): the triangulation Talos' heightfield
    // collides with, and the one the morph collapses cleanly onto.
    for (uint32_t z = 0; z < q; ++z)
        for (uint32_t x = 0; x < q; ++x) {
            uint32_t a = z * side + x, b = a + 1, c = a + side, d = c + 1;
            for (uint32_t i : { a, c, b, b, c, d }) idx.push_back(i);
        }
    t->grid_indices = (uint32_t)idx.size();
    return vk_make_filled_buffer(r, verts.data(), verts.size() * sizeof(float), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                 &t->grid_vbo) &&
           vk_make_filled_buffer(r, idx.data(), idx.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                 &t->grid_ibo);
}

bool build_descriptors(dai_renderer *r, dai_terrain *t) {
    VkDescriptorSetLayoutBinding b[TERRAIN_BINDINGS]{};
    for (uint32_t i = 0; i < TERRAIN_BINDINGS; ++i)
        b[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    b[0].stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
    b[LAYER_BINDING].descriptorCount = LAYER_MAPS;
    b[PARAMS_BINDING].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    b[PARAMS_BINDING].stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
    VkDescriptorSetLayoutCreateInfo dlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    dlc.bindingCount = TERRAIN_BINDINGS; dlc.pBindings = b;
    if (vkCreateDescriptorSetLayout(r->dev, &dlc, nullptr, &t->dsl) != VK_SUCCESS) return false;
    VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, (3 + LAYER_MAPS) * FRAMES_IN_FLIGHT },
                                   { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, FRAMES_IN_FLIGHT } };
    VkDescriptorPoolCreateInfo dpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpc.maxSets = FRAMES_IN_FLIGHT; dpc.poolSizeCount = 2; dpc.pPoolSizes = ps;
    if (vkCreateDescriptorPool(r->dev, &dpc, nullptr, &t->pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    const std::vector<VkDescriptorSetLayout> layouts(FRAMES_IN_FLIGHT, t->dsl);
    dsa.descriptorPool = t->pool; dsa.descriptorSetCount = FRAMES_IN_FLIGHT; dsa.pSetLayouts = layouts.data();
    return vkAllocateDescriptorSets(r->dev, &dsa, t->set) == VK_SUCCESS;
}

bool build_pipelines(dai_renderer *r, dai_terrain *t) {
    VkDescriptorSetLayout sets[3] = { r->dsl, t->dsl, r->rays_dsl };
    VkPushConstantRange pcr{ VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(TerrainPush) };
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 3; plci.pSetLayouts = sets;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(r->dev, &plci, nullptr, &t->layout) != VK_SUCCESS) return false;

    VkVertexInputBindingDescription binds[2] = {
        { 0, 2 * sizeof(float), VK_VERTEX_INPUT_RATE_VERTEX },
        { 1, sizeof(Node), VK_VERTEX_INPUT_RATE_INSTANCE } };
    VkVertexInputAttributeDescription attrs[2] = {
        { 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 },
        { 1, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0 } };
    PipelineSpec s;
    s.vert = "terrain.vert.spv"; s.frag = "terrain.frag.spv";
    s.rays = true;
    s.layout = t->layout;
    s.binds = binds; s.bind_count = 2;
    s.attrs = attrs; s.attr_count = 2;
    s.cull = VK_CULL_MODE_BACK_BIT;
    s.color = r->hdr_format;
    t->pipe = vk_create_scene_pipeline(r, s, SCENE_SPOT_SHADOWS | SCENE_RAYS | SCENE_BAKED_LIGHT | SCENE_LIVE_PROBES | SCENE_WET | SCENE_HAZE |
                                             SCENE_AREA_LAMPS | SCENE_PAINTED_SKY | SCENE_KEPT_SKY | SCENE_AIR | SCENE_DETAILED_GROUND |
                                             SCENE_SMOKE_SHADOW | SCENE_DECALS);
    if (!t->pipe) return false;
    s.frag = nullptr;
    s.cull = VK_CULL_MODE_NONE;
    s.depth_clamp = true;
    s.color = VK_FORMAT_UNDEFINED;
    s.samples = VK_SAMPLE_COUNT_1_BIT;
    return vk_build_pipeline(r, s, &t->pipe_shadow);
}

// Bindings as in shaders/include/terrain.glsl and ground_maps.glsl.
void write_set(dai_renderer *r, dai_terrain *t, uint32_t slot) {
    const uint32_t own[3] = { t->height_tex, t->weight_tex, t->noise_tex };
    VkDescriptorImageInfo info[3 + LAYER_MAPS];
    for (uint32_t i = 0; i < 3 + LAYER_MAPS; ++i) {
        const uint32_t tex = i < 3 ? own[i] : t->layer_tex[i - 3];
        const uint32_t id = tex < r->textures.size() ? tex : 0;
        info[i] = { i == 0 ? r->data_sampler : r->tex_sampler, r->textures[id].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    }
    const VkDescriptorBufferInfo bi{ t->ubo[slot].buf, 0, sizeof(TerrainUBO) };
    VkWriteDescriptorSet w[TERRAIN_BINDINGS]{};
    for (uint32_t i = 0; i < TERRAIN_BINDINGS; ++i) {
        w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w[i].dstSet = t->set[slot]; w[i].dstBinding = i;
        w[i].descriptorCount = i == LAYER_BINDING ? LAYER_MAPS : 1;
        w[i].descriptorType = i == PARAMS_BINDING ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        if (i == PARAMS_BINDING) w[i].pBufferInfo = &bi;
        else w[i].pImageInfo = &info[i];
    }
    vkUpdateDescriptorSets(r->dev, TERRAIN_BINDINGS, w, 0, nullptr);
}

void write_sets(dai_renderer *r, dai_terrain *t) {
    vk_frames_wait(r);
    for (uint32_t slot = 0; slot < FRAMES_IN_FLIGHT; ++slot) write_set(r, t, slot);
}

bool make_uniforms(dai_renderer *r, dai_terrain *t) {
    for (GpuBuffer &ubo : t->ubo)
        if (!vk_make_buffer(r, sizeof(TerrainUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, HOST_MEMORY, &ubo, true)) return false;
    return true;
}

dai_terrain *create_terrain(dai_renderer *r) {
    dai_terrain *t = new dai_terrain();
    r->terrain = t;
    if (build_grid_mesh(r, t) && build_descriptors(r, t) && make_uniforms(r, t)) return t;
    vk_terrain_destroy(r);
    return nullptr;
}

dai_texture upload_grid(dai_renderer *r, VkFormat format, const void *samples, uint32_t n, size_t bytes_each) {
    gputex::Level level;
    level.w = level.h = n;
    level.size = (size_t)n * n * bytes_each;
    return vk_texture_upload(r, format, samples, level.size, { level });
}

// Heights go to the GPU as 16 bit of their own range: linear filtering of that
// format is guaranteed everywhere, unlike 32 bit float.
std::vector<uint16_t> quantize_heights(const std::vector<float> &h, float low, float span) {
    std::vector<uint16_t> q(h.size());
    for (size_t i = 0; i < h.size(); ++i) q[i] = (uint16_t)std::lround((h[i] - low) / span * 65535.0f);
    return q;
}

// With room below and above: craters dug later usually fit without moving the range.
void range_of(const std::vector<float> &h, float *low, float *span) {
    const auto ends = std::minmax_element(h.begin(), h.end());
    *low = *ends.first - kRoomBelow;
    *span = *ends.second + kRoomAbove - *low;
}

dai_texture upload_heights(dai_renderer *r, const std::vector<uint16_t> &q, uint32_t n) {
    return upload_grid(r, VK_FORMAT_R16_UNORM, q.data(), n, sizeof(q[0]));
}

void fill_params(dai_terrain *t, const dai_terrain_desc &d, float low, float span) {
    TerrainUBO &p = t->params;
    p.origin[0] = d.origin.x; p.origin[1] = d.origin.y; p.origin[2] = d.origin.z; p.origin[3] = d.spacing;
    p.range[0] = low; p.range[1] = span; p.range[2] = (float)d.samples;
    for (int i = 0; i < DAI_TERRAIN_LAYERS; ++i) {
        const dai_terrain_layer &l = d.layers[i];
        p.layer[i][0] = l.color.x; p.layer[i][1] = l.color.y; p.layer[i][2] = l.color.z;
        p.layer[i][3] = l.roughness > 0.0f ? l.roughness : 0.95f;
        p.tiles[i] = l.tile > 0.0f ? l.tile : 4.0f;
        p.bumps[i] = !l.normal ? 0.0f : l.bumps > 0.0f ? l.bumps : 1.0f;
        t->layer_tex[3 * i] = l.texture;
        t->layer_tex[3 * i + 1] = l.normal;
        t->layer_tex[3 * i + 2] = l.orm;
    }
}

void release_textures(dai_renderer *r, dai_terrain *t) {
    for (dai_texture *tex : { &t->height_tex, &t->weight_tex, &t->noise_tex }) {
        dai_render_texture_destroy(r, *tex);
        *tex = 0;
    }
}

bool load_terrain(dai_renderer *r, dai_terrain *t, const dai_terrain_desc &d) {
    size_t total = (size_t)d.samples * d.samples;
    t->heights.assign(d.heights, d.heights + total);
    t->grid = { t->heights.data(), d.samples, d.spacing, { d.origin.x, d.origin.y, d.origin.z } };
    float low = 0, span = 0;
    std::vector<uint8_t> w, noise;
    std::vector<uint16_t> heights;
    const auto shape = [&] {
        t->tree = daiterrain::build_tree(t->grid);
        range_of(t->heights, &low, &span);
        fill_params(t, d, low, span);
        heights = quantize_heights(t->heights, low, span);   // millions of texels: not on the drawing thread
        t->lod_distance = d.lod_distance > 0.0f ? d.lod_distance : 96.0f * d.spacing;
        w = d.weights ? std::vector<uint8_t>(d.weights, d.weights + total * 4)
                      : daiterrain::auto_weights(t->grid, { d.shore_height, d.rock_from, d.rock_full });
        noise = daiterrain::detail_noise(kNoiseSize);
    };
    if (r->loading_step) dai::run_beside(shape, [r] { dai_render_loading_step(r); });
    else shape();
    release_textures(r, t);
    dai_render_loading_step(r);
    t->height_tex = upload_heights(r, heights, d.samples);
    dai_render_loading_step(r);
    t->weight_tex = upload_grid(r, VK_FORMAT_R8G8B8A8_UNORM, w.data(), d.samples, 4);
    dai_render_loading_step(r);
    t->noise_tex = dai_render_texture_create(r, noise.data(), kNoiseSize, kNoiseSize, 0);
    if (!t->height_tex || !t->weight_tex || !t->noise_tex) return false;
    dai_render_loading_step(r);
    write_sets(r, t);
    t->version++;
    return true;
}

float finest_range(const dai_renderer *r, const dai_terrain *t) {
    const float scale[] = { 0.75f, 1.0f, 1.5f, 1.5f };   // by dai_quality
    return fmaxf(t->lod_distance * scale[r->quality], daiterrain::min_range(t->grid.spacing));
}

} // namespace

// Not with the terrain itself: it is made while the scene is set up, before the loading screen.
bool vk_terrain_make_pipelines(dai_renderer *r) {
    dai_terrain *t = r->terrain;
    return !t || t->layout || build_pipelines(r, t);
}

bool vk_terrain_prepare(dai_renderer *r, const Mat4 &camera, const Mat4 *reflection) {
    dai_terrain *t = r->terrain;
    if (!t) return true;
    if (!vk_terrain_make_pipelines(r) || !t->pipe) return false;
    t->params.range[3] = finest_range(r, t);
    t->params.ground = vk_ground_values(r);
    std::memcpy(t->ubo[r->slot].mapped, &t->params, sizeof(TerrainUBO));

    Frustum cam(camera), refl(reflection ? *reflection : camera);
    t->nodes.clear();
    for (int v = 0; v < kViews; ++v) {
        t->first[v] = (uint32_t)t->nodes.size();
        daiterrain::Selection s{ r->eye, nullptr, t->params.range[3] };
        // Shadows need casters outside the view, and a second view looks
        // elsewhere: both take the whole terrain.
        if (v == (int)TerrainView::Camera && r->culling && !r->view2_active) s.planes = cam.planes;
        if (v == (int)TerrainView::Reflection && r->culling) s.planes = refl.planes;
        if (v != (int)TerrainView::Reflection || reflection) daiterrain::select(t->grid, t->tree, s, &t->nodes);
        t->count[v] = (uint32_t)t->nodes.size() - t->first[v];
    }
    t->shadow_hash = vk_hash(t->nodes.data(), (size_t)t->count[0] * sizeof(Node), kHashSeed ^ t->version);
    return vk_frame_upload(r, &r->frame->terrain, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, t->nodes.data(),
                           t->nodes.size() * sizeof(Node));
}

void vk_terrain_draw(dai_renderer *r, TerrainView view, int shadow_view, uint32_t ubo_offset) {
    dai_terrain *t = r->terrain;
    if (!t || !t->count[(int)view]) return;
    if (shadow_view >= 0 && !t->pipe_shadow) return;      // it could not be built, told by then
    if (shadow_view >= 0) vkCmdBindPipeline(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, t->pipe_shadow);
    else if (!vk_bind_scene_pipeline(r, t->pipe)) return;
    VkDescriptorSet sets[2] = { r->frame->dset, t->set[r->slot] };
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, t->layout, 0, 2, sets, 1, &ubo_offset);
    if (shadow_view < 0) vk_rays_bind(r, t->layout, r->scene_pass & SCENE_RAYS);
    TerrainPush push{ { r->eye[0], r->eye[1], r->eye[2], (float)shadow_view }, { daiterrain::kMorphStart, 0, 0, 0 } };
    vkCmdPushConstants(r->cmd, t->layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
    VkDeviceSize off[2] = { 0, 0 };
    VkBuffer bufs[2] = { t->grid_vbo.buf, r->frame->terrain.buf };
    vkCmdBindVertexBuffers(r->cmd, 0, 2, bufs, off);
    vkCmdBindIndexBuffer(r->cmd, t->grid_ibo.buf, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(r->cmd, t->grid_indices, t->count[(int)view], 0, 0, t->first[(int)view]);
}

uint64_t vk_terrain_signature(const dai_renderer *r) { return r->terrain ? r->terrain->shadow_hash : 0; }

void vk_terrain_statistics(const dai_renderer *r, uint32_t *draws, uint32_t *triangles) {
    const dai_terrain *t = r->terrain;
    if (!t || !t->count[(int)TerrainView::Camera]) return;
    *draws += 1;
    *triangles += t->grid_indices / 3 * t->count[(int)TerrainView::Camera];
}

void vk_terrain_forget_texture(dai_renderer *r, dai_texture tex) {
    dai_terrain *t = r->terrain;
    if (!t) return;
    bool hit = false;
    for (uint32_t i = 0; i < LAYER_MAPS; ++i) {
        if (t->layer_tex[i] != tex) continue;
        t->layer_tex[i] = 0;
        if (i % 3 == 1) t->params.bumps[i / 3] = 0.0f;
        hit = true;
    }
    if (hit) write_sets(r, t);
}

bool vk_terrain_footprint(const dai_renderer *r, TerrainFootprint *out) {
    const dai_terrain *t = r->terrain;
    if (!t) return false;
    out->origin_x = t->params.origin[0];
    out->origin_z = t->params.origin[2];
    out->spacing = t->grid.spacing;
    out->low = t->params.range[0] + t->params.origin[1];
    out->span = t->params.range[1];
    out->samples = t->grid.samples;
    out->height = t->height_tex;
    out->weights = t->weight_tex;
    std::memcpy(out->layer, t->params.layer, sizeof(out->layer));
    for (int i = 0; i < DAI_TERRAIN_LAYERS; ++i) {
        const uint32_t picture = t->layer_tex[3 * i];
        if (picture >= r->textures.size()) continue;
        for (int c = 0; c < 3; ++c) out->layer[i][c] *= r->textures[picture].average[c];
    }
    return true;
}

void vk_terrain_destroy(dai_renderer *r) {
    dai_terrain *t = r->terrain;
    if (!t) return;
    r->terrain = nullptr;    // texture destruction must not call back into it
    vkDeviceWaitIdle(r->dev);
    release_textures(r, t);
    for (GpuBuffer &ubo : t->ubo) vk_free_buffer(r, &ubo);
    vk_free_buffer(r, &t->grid_vbo);
    vk_free_buffer(r, &t->grid_ibo);
    vk_destroy_scene_pipeline(r, &t->pipe);
    if (t->pipe_shadow) vkDestroyPipeline(r->dev, t->pipe_shadow, nullptr);
    if (t->layout) vkDestroyPipelineLayout(r->dev, t->layout, nullptr);
    if (t->pool) vkDestroyDescriptorPool(r->dev, t->pool, nullptr);
    if (t->dsl) vkDestroyDescriptorSetLayout(r->dev, t->dsl, nullptr);
    delete t;
}

// Cells of the height field as triangles that lie below every height around them.
void vk_terrain_occluders(const dai_renderer *r, daicull::Occlusion *into) {
    const uint32_t CELLS = 48;      // along a side: hills hide, small bumps do not matter
    const dai_terrain *t = r->terrain;
    if (!t || t->grid.samples < 2) return;
    const daiterrain::Grid &g = t->grid;
    const uint32_t step = std::max(1u, (g.samples - 1) / CELLS);
    const uint32_t side = (g.samples - 1) / step + 1;
    std::vector<dai_vec3> at(side * side);
    for (uint32_t z = 0; z < side; ++z)
        for (uint32_t x = 0; x < side; ++x) {
            const uint32_t cx = x * step, cz = z * step;
            float low = g.heights[cz * g.samples + cx];
            for (uint32_t j = cz > step ? cz - step : 0; j <= std::min(cz + step, g.samples - 1); ++j)
                for (uint32_t i = cx > step ? cx - step : 0; i <= std::min(cx + step, g.samples - 1); ++i)
                    low = std::min(low, g.heights[j * g.samples + i]);
            at[z * side + x] = { g.origin[0] + (float)cx * g.spacing, g.origin[1] + low,
                                 g.origin[2] + (float)cz * g.spacing };
        }
    for (uint32_t z = 0; z + 1 < side; ++z)
        for (uint32_t x = 0; x + 1 < side; ++x) {
            const uint32_t n = z * side + x;
            into->add_under_surface(at[n], at[n + 1], at[n + side + 1]);
            into->add_under_surface(at[n], at[n + side + 1], at[n + side]);
        }
}

extern "C" dai_result dai_render_terrain_heights(dai_renderer *r, const float *heights) {
    if (!r || !heights) return DAI_ERR_INVALID_ARG;
    dai_terrain *t = r->terrain;
    if (!t) return DAI_ERR_STATE;
    t->heights.assign(heights, heights + t->heights.size());
    t->grid.heights = t->heights.data();
    t->tree = daiterrain::build_tree(t->grid);
    float low = 0, span = 0;
    range_of(t->heights, &low, &span);
    // Keep the old range while it still holds everything.
    const float was_low = t->params.range[0], was_high = was_low + t->params.range[1];
    if (low + kRoomBelow < was_low || low + span - kRoomAbove > was_high) {
        t->params.range[0] = low;
        t->params.range[1] = span;
    }
    const std::vector<uint16_t> quantized = quantize_heights(t->heights, t->params.range[0], t->params.range[1]);
    vkDeviceWaitIdle(r->dev);
    dai_render_texture_destroy(r, t->height_tex);
    t->height_tex = upload_heights(r, quantized, t->grid.samples);
    if (!t->height_tex) return DAI_ERR_OUT_OF_MEMORY;
    write_sets(r, t);
    t->version++;
    return DAI_OK;
}

extern "C" dai_result dai_render_terrain(dai_renderer *r, const dai_terrain_desc *desc) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (!desc) { vk_terrain_destroy(r); return DAI_OK; }
    if (!desc->heights || desc->samples < 2 || desc->samples > 4097 || !(desc->spacing > 0.0f)) {
        std::snprintf(r->err, sizeof(r->err), "invalid terrain description");
        return DAI_ERR_INVALID_ARG;
    }
    vkDeviceWaitIdle(r->dev);
    dai_terrain *t = r->terrain ? r->terrain : create_terrain(r);
    if (t && load_terrain(r, t, *desc)) return DAI_OK;
    std::snprintf(r->err, sizeof(r->err), "terrain could not be created");
    vk_terrain_destroy(r);
    return DAI_ERR_OUT_OF_MEMORY;
}
