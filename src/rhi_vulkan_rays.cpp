#include "rhi_vulkan_rays.hpp"
#include "rhi_vulkan_lod.hpp"
#include "rhi_vulkan_ray_units.hpp"

#include "dai_vecmath.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_image.hpp"
#include "rhi_vulkan_picture_layers.hpp"
#include "rhi_vulkan_upload.hpp"

#include <algorithm>

namespace {

using namespace dairays;

// set 2, see shaders/include/rays.glsl
enum Binding { NODES, TRIANGLES, INSTANCES, MATERIALS, VERTICES, INDICES, PICTURES, BINDINGS };
const uint32_t SCENE = BINDINGS;        // one more where the card has units for rays

// One frame in flight. Nodes and triangles that stay are written once, those of
// the frame behind them.
struct Slot {
    GpuBuffer buffers[VERTICES];
    VkDescriptorSet set = VK_NULL_HANDLE;
    uint32_t round = 0;                 // of Meshes
    size_t nodes = 0, triangles = 0;    // how many of those that stay are in the buffers
};

} // namespace

struct dai_rays {
    Meshes meshes;
    Node bounds{};                      // of everything rays can meet
    std::vector<Instance> instances;
    std::vector<Material> materials;
    std::vector<Placed> placed;         // what `instances` were made from
    PictureLayers *pictures = nullptr;
    Structures *structures = nullptr;   // for the card's ray units, if it has any
    VkDescriptorPool pool = VK_NULL_HANDLE;
    Slot slots[FRAMES_IN_FLIGHT];
};

namespace {

bool create_pool(dai_renderer *r, uint32_t sets, VkDescriptorPool *out) {
    const VkDescriptorPoolSize sizes[3] = { { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, PICTURES * sets },
                                            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets },
                                            { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, sets } };
    VkDescriptorPoolCreateInfo pi{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pi.maxSets = sets; pi.poolSizeCount = r->ray_units ? 3 : 2; pi.pPoolSizes = sizes;
    return vkCreateDescriptorPool(r->dev, &pi, nullptr, out) == VK_SUCCESS;
}

bool allocate_set(dai_renderer *r, VkDescriptorPool pool, VkDescriptorSet *out) {
    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = pool; ai.descriptorSetCount = 1; ai.pSetLayouts = &r->rays_dsl;
    return vkAllocateDescriptorSets(r->dev, &ai, out) == VK_SUCCESS;
}

bool create(dai_renderer *r) {
    dai_rays *s = r->rays = new dai_rays();
    s->meshes.trees = !r->ray_units;
    if (r->ray_units) s->structures = structures_create();
    if (!create_pool(r, FRAMES_IN_FLIGHT, &s->pool)) return false;
    for (Slot &slot : s->slots)
        if (!allocate_set(r, s->pool, &slot.set)) return false;
    s->pictures = vk_picture_layers_create(r, {});
    return s->pictures != nullptr;
}

// The inverse of what shaders/mesh.vert does to a vertex: scale, turn, move.
void set_matrix(const dai_render_instance &in, Instance *out) {
    const dai_vec3 axes[3] = { daimath::rotate(in.rotation, { 1, 0, 0 }), daimath::rotate(in.rotation, { 0, 1, 0 }),
                               daimath::rotate(in.rotation, { 0, 0, 1 }) };
    const float scale[3] = { in.scale.x, in.scale.y, in.scale.z };
    for (int i = 0; i < 3; ++i) {
        const float size = solid_scale(scale[i]);
        float *row = out->to_mesh[i];
        row[0] = axes[i].x / size; row[1] = axes[i].y / size; row[2] = axes[i].z / size;
        row[3] = -(row[0] * in.position.x + row[1] * in.position.y + row[2] * in.position.z);
    }
}

Box world_box(const dai_render_instance &in, const Node &root) {
    Box box;
    for (int k = 0; k < 8; ++k) {
        const dai_vec3 corner{ (k & 1 ? root.hi : root.lo)[0] * in.scale.x, (k & 2 ? root.hi : root.lo)[1] * in.scale.y,
                               (k & 4 ? root.hi : root.lo)[2] * in.scale.z };
        const dai_vec3 at = daimath::rotate(in.rotation, corner);
        const float p[3] = { at.x + in.position.x, at.y + in.position.y, at.z + in.position.z };
        box.add(p);
    }
    return box;
}

// Rays go through glass: it neither shows in a mirror nor throws a shadow.
bool is_solid(const dai_renderer *r, uint32_t material) { return r->materials[material].p.scalars[3] <= 0.0f; }
// As ray_hole() in shaders/include/rays.glsl.
bool has_holes(const MaterialEntry &m) { return m.p.base_color[3] > 0.0f && m.tex[MAP_BASE_COLOR]; }

Instance describe(const dai_renderer *r, const dai_render_instance &in, uint32_t material, uint32_t mesh) {
    Instance out{};
    set_matrix(in, &out);
    out.color[0] = in.color.x; out.color[1] = in.color.y; out.color[2] = in.color.z;
    out.roughness = in.roughness > 0.0f ? in.roughness : 1.0f;
    out.uv[0] = in.uv_scale.x; out.uv[1] = in.uv_scale.y;
    out.uv[2] = in.uv_offset.x; out.uv[3] = in.uv_offset.y;
    out.vertices = (uint32_t)r->meshes[mesh].vertex_offset;
    out.material = material;
    out.flags = (in.flags & DAI_RI_NO_SHADOW ? 0 : CASTS_SHADOW) | (in.flags & DAI_RI_CHECKER ? CHECKER : 0) |
                (in.joint_count ? POSED : 0);
    out.emissive = in.emissive;
    out.light_map = in.light_map;
    return out;
}

// Fills the instances in the order of the leaves; their tree ends up behind
// everything else, and instance 0 knows its root.
void gather(dai_renderer *r, const dai_render_instance *inst, uint32_t count) {
    dai_rays &s = *r->rays;
    std::vector<Instance> found;
    std::vector<Placed> placed;
    std::vector<Box> boxes;
    s.meshes.begin(r);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t material = inst[i].material < r->materials.size() ? inst[i].material : 0;
        if (!is_solid(r, material)) continue;
        const uint32_t mesh = vk_select_lod(r, inst[i]);
        Shape *shape = s.meshes.find(r, inst[i], mesh);
        if (!shape) continue;
        found.push_back(describe(r, inst[i], material, mesh));
        placed.push_back({ &inst[i], shape, has_holes(r->materials[material]) });
        boxes.push_back(world_box(inst[i], shape->tree.nodes[0]));
    }
    s.meshes.finish();
    const Tree top = build_tree(boxes, s.meshes.trees ? 1 : (uint32_t)boxes.size());
    s.bounds = found.empty() ? Node{} : top.nodes[0];
    s.instances.clear();
    s.placed.clear();
    for (uint32_t i : top.order) {
        s.placed.push_back(placed[i]);
        s.instances.push_back(found[i]);
        s.instances.back().root = placed[i].shape->root;
        s.instances.back().first_triangle = placed[i].shape->first_triangle;
    }
    const uint32_t base = (uint32_t)(s.meshes.nodes.size() + s.meshes.moving_nodes.size());
    if (s.instances.empty()) s.instances.push_back(Instance{});
    s.instances[0].scene_root = base;
    for (Node n : top.nodes) {
        if (!n.count) n.first += base;
        s.meshes.moving_nodes.push_back(n);
    }
    if (found.empty()) s.meshes.moving_nodes.back() = Node{ { 1, 1, 1 }, 0, { 0, 0, 0 }, 1 };   // no ray enters this
}

void set_picture(const dai_renderer *r, dai_texture texture, float rgb[3], float *layer) {
    *layer = vk_picture_layers_layer(r->rays->pictures, texture);
    if (*layer >= 0.0f || texture >= r->textures.size()) return;
    for (int c = 0; c < 3; ++c) rgb[c] *= r->textures[texture].average[c];
}

void gather_materials(dai_renderer *r) {
    dai_rays &s = *r->rays;
    std::vector<bool> used(r->materials.size(), false);
    for (const Instance &i : s.instances) used[i.material] = true;
    std::vector<dai_texture> wanted;
    for (size_t m = 0; m < used.size(); ++m) {
        if (!used[m]) continue;
        const MaterialEntry &e = r->materials[m];
        const bool glows = e.p.emissive[0] + e.p.emissive[1] + e.p.emissive[2] > 0.0f;
        for (dai_texture t : { e.tex[MAP_BASE_COLOR], glows ? e.tex[MAP_EMISSIVE] : 0 })
            if (t && t < r->textures.size() && std::find(wanted.begin(), wanted.end(), t) == wanted.end())
                wanted.push_back(t);
    }
    vk_picture_layers_prepare(r, s.pictures, wanted);

    s.materials.assign(r->materials.size(), Material{});
    for (size_t m = 0; m < used.size(); ++m) {
        if (!used[m]) continue;
        const MaterialEntry &e = r->materials[m];
        const float *orm = r->textures[e.tex[MAP_ORM] < r->textures.size() ? e.tex[MAP_ORM] : 0].average;
        Material &out = s.materials[m];
        std::copy_n(e.p.base_color, 4, out.base);
        std::copy_n(e.p.emissive, 3, out.emissive);
        out.surface[0] = e.p.scalars[0] * orm[2];
        out.surface[1] = e.p.scalars[1] * orm[1];
        set_picture(r, e.tex[MAP_BASE_COLOR], out.base, &out.surface[2]);
        set_picture(r, e.tex[MAP_EMISSIVE], out.emissive, &out.emissive[3]);
        std::copy_n(e.p.uv, 4, out.uv);
        std::copy_n(e.p.tri, 2, out.projection);
    }
}

// `written` of the first list are there already. A frame may still read the buffer of
// another slot, never this one.
template <class T>
bool upload(dai_renderer *r, GpuBuffer *b, const std::vector<T> &stays, const std::vector<T> &moves, size_t *written) {
    const size_t bytes = std::max<size_t>(1, stays.size() + moves.size()) * sizeof(T);
    if (b->size < bytes) *written = 0;      // it is about to be replaced
    if (!vk_reserve_card_buffer(r, b, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | (r->ray_units ? RAY_STRUCTURE_INPUT : 0))) return false;
    vk_upload(r, *b, *written * sizeof(T), stays.data() + *written, (stays.size() - *written) * sizeof(T));
    vk_upload(r, *b, stays.size() * sizeof(T), moves.data(), moves.size() * sizeof(T));
    *written = stays.size();
    return true;
}

bool upload_all(dai_renderer *r, Slot *slot) {
    const dai_rays &s = *r->rays;
    if (slot->round != s.meshes.round) {
        slot->round = s.meshes.round;
        slot->nodes = slot->triangles = 0;
    }
    size_t none = 0;
    return upload(r, &slot->buffers[NODES], s.meshes.nodes, s.meshes.moving_nodes, &slot->nodes) &&
           upload(r, &slot->buffers[TRIANGLES], s.meshes.triangles, s.meshes.moving_triangles, &slot->triangles) &&
           upload(r, &slot->buffers[INSTANCES], {}, s.instances, &none) &&
           upload(r, &slot->buffers[MATERIALS], {}, s.materials, &none);
}

// Every frame, not only what is new: a driver gives a new buffer or image the handle
// of one that is gone, so a known handle does not say that the set still fits.
void write_descriptors(dai_renderer *r, VkDescriptorSet set, const VkBuffer (&from)[PICTURES],
                       const VkDescriptorImageInfo &pictures) {
    VkDescriptorBufferInfo buffers[PICTURES];
    VkWriteDescriptorSet writes[BINDINGS];
    for (uint32_t b = 0; b < BINDINGS; ++b) {
        VkWriteDescriptorSet &w = writes[b];
        w = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w.dstSet = set; w.dstBinding = b; w.descriptorCount = 1;
        w.descriptorType = b == PICTURES ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        if (b == PICTURES) { w.pImageInfo = &pictures; continue; }
        buffers[b] = { from[b], 0, VK_WHOLE_SIZE };
        w.pBufferInfo = &buffers[b];
    }
    vkUpdateDescriptorSets(r->dev, BINDINGS, writes, 0, nullptr);
}

void write_scene(dai_renderer *r, VkDescriptorSet set, VkAccelerationStructureKHR scene) {
    VkWriteDescriptorSetAccelerationStructureKHR what{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR };
    what.accelerationStructureCount = 1; what.pAccelerationStructures = &scene;
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.pNext = &what;
    w.dstSet = set; w.dstBinding = SCENE; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    vkUpdateDescriptorSets(r->dev, 1, &w, 0, nullptr);
}

bool create_no_rays(dai_renderer *r) {
    NoRays &n = r->no_rays;
    const uint8_t black[4] = {};
    ImageSpec texel;
    texel.type = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    if (!create_pool(r, 1, &n.pool) || !allocate_set(r, n.pool, &n.set) || !vk_image_create(r, texel, &n.picture) ||
        !vk_image_fill(r, texel, n.picture, black, sizeof(black)) ||
        !vk_make_card_buffer(r, 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &n.nothing)) return false;
    const VkBuffer b = n.nothing.buf;
    write_descriptors(r, n.set, { b, b, b, b, b, b },
                      { r->tex_sampler, n.picture.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL });
    return true;
}

} // namespace

bool vk_rays_init(dai_renderer *r) {
    VkDescriptorSetLayoutBinding b[BINDINGS + 1]{};
    for (uint32_t i = 0; i < BINDINGS; ++i)
        b[i] = { i, i == PICTURES ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                 VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    b[SCENE] = { SCENE, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo li{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    li.bindingCount = r->ray_units ? BINDINGS + 1 : BINDINGS; li.pBindings = b;
    return vkCreateDescriptorSetLayout(r->dev, &li, nullptr, &r->rays_dsl) == VK_SUCCESS && create_no_rays(r);
}

bool vk_rays_active(const dai_renderer *r) {
    // a probe's picture is taken before there is anything to reflect in it
    return r->active.reflections == DAI_EFFECT_ON && !vk_reflection_probes_capturing(r);
}

bool vk_rays_prepare(dai_renderer *r, const dai_render_instance *inst, uint32_t count) {
    if (!r->rays && !create(r)) { vk_rays_destroy(r); return false; }
    gather(r, inst, count);
    gather_materials(r);
    Slot *slot = &r->rays->slots[r->slot];
    if (!upload_all(r, slot)) return false;
    Structures *structures = r->rays->structures;
    if (structures && !structures_prepare(r, structures, r->rays->meshes, r->rays->placed)) return false;
    const GpuBuffer *b = slot->buffers;
    write_descriptors(r, slot->set, { b[NODES].buf, b[TRIANGLES].buf, b[INSTANCES].buf, b[MATERIALS].buf, r->vbo.buf, r->ibo.buf },
                      vk_picture_layers_binding(r->rays->pictures));
    if (structures) write_scene(r, slot->set, structures_scene(r, structures));
    return true;
}

void vk_rays_bounds(const dai_renderer *r, float low[3], float high[3]) {
    std::copy_n(r->rays->bounds.lo, 3, low);
    std::copy_n(r->rays->bounds.hi, 3, high);
}

void vk_rays_record(dai_renderer *r) {
    dai_rays &s = *r->rays;
    vk_picture_layers_record(r, s.pictures);
    if (!s.structures) return;
    structures_record(r, s.structures, s.slots[r->slot].buffers[TRIANGLES]);
    vk_timing_mark(r, "ray structures");
}

void vk_rays_bind(dai_renderer *r, VkPipelineLayout layout, bool any) {
    const VkDescriptorSet *set = any ? &r->rays->slots[r->slot].set : &r->no_rays.set;
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 2, 1, set, 0, nullptr);
}

void vk_rays_uniforms(const dai_renderer *r, FrameUBO *u) {
    u->rays[0] = std::min(r->active.reflection_strength, 1.0f);
    u->rays[1] = r->sky_enabled ? 1.0f : 0.0f;
    u->rays[2] = 2.0f * std::tan(r->fov * 0.5f * 3.14159265f / 180.0f) / (float)r->height;
    u->rays[3] = r->active.reflection_rays;
}

void vk_rays_destroy(dai_renderer *r) {
    dai_rays *s = r->rays;
    if (!s) return;
    vk_picture_layers_destroy(r, s->pictures);
    if (s->structures) structures_destroy(r, s->structures);
    for (Slot &slot : s->slots)
        for (GpuBuffer &b : slot.buffers) vk_free_buffer(r, &b);
    if (s->pool) vkDestroyDescriptorPool(r->dev, s->pool, nullptr);
    delete s;
    r->rays = nullptr;
}

void vk_no_rays_destroy(dai_renderer *r) {
    vk_image_destroy(r, &r->no_rays.picture);
    vk_free_buffer(r, &r->no_rays.nothing);
    if (r->no_rays.pool) vkDestroyDescriptorPool(r->dev, r->no_rays.pool, nullptr);
    r->no_rays = NoRays{};
}
