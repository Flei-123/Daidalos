// What the card's ray units search. A mesh gets its structure once and keeps it; figures
// that bend, and the structure over everything that stands somewhere, are made anew for
// every frame.

#include "rhi_vulkan_ray_units.hpp"
#include "rhi_vulkan_upload.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

namespace dairays {

namespace {

// As in shaders/include/ray_query.glsl.
enum RayMask : uint32_t { EVERYTHING = 1, CASTERS = 2 };

const VkDeviceSize PIECE = 256;             // structures begin at multiples of it
const VkDeviceSize BLOCK = 16u << 20;
const VkDeviceSize MOST_SCRATCH = 64u << 20;    // built at once, unless a single one needs more

VkDeviceSize round_up(VkDeviceSize size, VkDeviceSize step) { return (size + step - 1) / step * step; }

VkDeviceAddress address_of(const dai_renderer *r, const GpuBuffer &b) {
    VkBufferDeviceAddressInfo info{ VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO };
    info.buffer = b.buf;
    return vkGetBufferDeviceAddress(r->dev, &info);
}

// Memory for structures, given out piece by piece and taken back all at once.
class Room {
public:
    VkAccelerationStructureKHR place(dai_renderer *r, VkAccelerationStructureTypeKHR type, VkDeviceSize size) {
        while (block_ < blocks_.size() && used_ + size > blocks_[block_].size) { ++block_; used_ = 0; }
        if (block_ == blocks_.size() && !grow(r, size)) return VK_NULL_HANDLE;
        VkAccelerationStructureCreateInfoKHR ci{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR };
        ci.buffer = blocks_[block_].buf; ci.offset = used_; ci.size = size; ci.type = type;
        VkAccelerationStructureKHR made = VK_NULL_HANDLE;
        if (r->ray_units->create(r->dev, &ci, nullptr, &made) != VK_SUCCESS) return VK_NULL_HANDLE;
        used_ += round_up(size, PIECE);
        made_.push_back(made);
        return made;
    }

    // The card must be done with all of it.
    void empty(dai_renderer *r) {
        for (VkAccelerationStructureKHR s : made_) r->ray_units->destroy(r->dev, s, nullptr);
        made_.clear();
        block_ = 0;
        used_ = 0;
    }

    void destroy(dai_renderer *r) {
        empty(r);
        for (GpuBuffer &b : blocks_) vk_free_buffer(r, &b);
        blocks_.clear();
    }

private:
    bool grow(dai_renderer *r, VkDeviceSize size) {
        GpuBuffer b;
        if (!vk_make_card_buffer(r, std::max(size, BLOCK), VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                                 VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, &b)) {
            vk_free_buffer(r, &b);
            return false;
        }
        blocks_.push_back(b);
        used_ = 0;
        return true;
    }

    std::vector<GpuBuffer> blocks_;
    std::vector<VkAccelerationStructureKHR> made_;
    size_t block_ = 0;
    VkDeviceSize used_ = 0;     // of blocks_[block_]
};

// A structure that has its place and is still to be filled.
struct Build {
    VkAccelerationStructureKHR into = VK_NULL_HANDLE;
    bool scene = false;
    bool moves = false;
    uint32_t first = 0, count = 0;      // triangles, or things of the scene
    VkDeviceSize scratch = 0;
};

// `from`: the first of its triangles or things.
struct Description {
    VkAccelerationStructureGeometryKHR what{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR };
    VkAccelerationStructureBuildGeometryInfoKHR how{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR };

    Description(const Build &b, VkDeviceAddress from) {
        if (b.scene) things(from);
        else triangles(from, b.count);
        how.type = b.scene ? VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR : VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        how.flags = b.moves ? VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR
                            : VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        how.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        how.dstAccelerationStructure = b.into;
        how.geometryCount = 1;
        how.pGeometries = &what;
    }
    Description(const Description &) = delete;      // `how` points into it

private:
    void things(VkDeviceAddress from) {
        what.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
        VkAccelerationStructureGeometryInstancesDataKHR &i = what.geometry.instances;
        i = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR };
        i.data.deviceAddress = from;
    }
    void triangles(VkDeviceAddress from, uint32_t count) {
        what.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        what.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;    // where there are holes the instance says so
        VkAccelerationStructureGeometryTrianglesDataKHR &t = what.geometry.triangles;
        t = { VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR };
        t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        t.vertexData.deviceAddress = from;
        t.vertexStride = sizeof(Triangle) / 3;
        t.maxVertex = count * 3 - 1;
        t.indexType = VK_INDEX_TYPE_NONE_KHR;
    }
};

void barrier(VkCommandBuffer cmd, VkPipelineStageFlags2 readers, VkAccessFlags2 access) {
    VkMemoryBarrier2 built{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    built.srcStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;
    built.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    built.dstStageMask = readers;
    built.dstAccessMask = access;
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.memoryBarrierCount = 1; d.pMemoryBarriers = &built;
    vkCmdPipelineBarrier2(cmd, &d);
}

// Also what comes after may write the same scratch memory.
void wait_for_builds(VkCommandBuffer cmd) {
    barrier(cmd, VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
            VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR);
}

// The inverse of what set_matrix() in rhi_vulkan_rays.cpp writes down.
VkTransformMatrixKHR matrix_of(const dai_render_instance &in) {
    const dai_vec3 x = daimath::rotate(in.rotation, { 1, 0, 0 }), y = daimath::rotate(in.rotation, { 0, 1, 0 }),
                   z = daimath::rotate(in.rotation, { 0, 0, 1 });
    const float a = solid_scale(in.scale.x), b = solid_scale(in.scale.y), c = solid_scale(in.scale.z);
    return { { { x.x * a, y.x * b, z.x * c, in.position.x },
               { x.y * a, y.y * b, z.y * c, in.position.y },
               { x.z * a, y.z * b, z.z * c, in.position.z } } };
}

VkAccelerationStructureInstanceKHR entry_of(const Placed &p, uint32_t index) {
    VkAccelerationStructureInstanceKHR e{};
    e.transform = matrix_of(*p.in);
    e.instanceCustomIndex = index;
    e.mask = EVERYTHING | (p.in->flags & DAI_RI_NO_SHADOW ? 0 : CASTERS);
    e.flags = p.holes ? VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR : 0;
    e.accelerationStructureReference = p.shape->structure;
    return e;
}

} // namespace

struct Slot {
    Room room;                      // for figures that bend and the scene
    std::vector<Build> builds;      // the scene last
    VkAccelerationStructureKHR scene = VK_NULL_HANDLE;
    GpuBuffer things, scratch;
};

struct Structures {
    Room room;                      // for meshes, until Meshes::round changes
    std::vector<Build> builds;      // until they are recorded, which a frame may fail to do
    uint32_t round = 0;
    Slot slots[FRAMES_IN_FLIGHT];
};

namespace {

VkAccelerationStructureKHR place(dai_renderer *r, Room *room, Build b, std::vector<Build> *builds) {
    const Description d(b, 0);
    VkAccelerationStructureBuildSizesInfoKHR sizes{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR };
    r->ray_units->sizes(r->dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &d.how, &b.count, &sizes);
    b.into = room->place(r, d.how.type, sizes.accelerationStructureSize);
    b.scratch = round_up(sizes.buildScratchSize, r->ray_units->scratch_alignment);
    if (b.into) builds->push_back(b);
    return b.into;
}

bool place_shape(dai_renderer *r, Structures *s, Shape *shape) {
    Slot &slot = s->slots[r->slot];
    Build b;
    b.moves = shape->moves;
    b.first = shape->first_triangle;
    b.count = (uint32_t)shape->triangles.size();
    const VkAccelerationStructureKHR made = place(r, b.moves ? &slot.room : &s->room, b, b.moves ? &slot.builds : &s->builds);
    if (!made) return false;
    VkAccelerationStructureDeviceAddressInfoKHR info{ VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR };
    info.accelerationStructure = made;
    shape->structure = r->ray_units->address(r->dev, &info);
    return true;
}

bool place_scene(dai_renderer *r, Slot *slot, const std::vector<Placed> &placed) {
    std::vector<VkAccelerationStructureInstanceKHR> things;
    for (const Placed &p : placed) things.push_back(entry_of(p, (uint32_t)things.size()));
    const size_t bytes = std::max<size_t>(1, things.size()) * sizeof(things[0]);
    if (!vk_reserve_card_buffer(r, &slot->things, bytes, RAY_STRUCTURE_INPUT)) return false;
    vk_upload(r, slot->things, 0, things.data(), things.size() * sizeof(things[0]));
    Build b;
    b.scene = true;
    b.count = (uint32_t)things.size();
    slot->scene = place(r, &slot->room, b, &slot->builds);
    return slot->scene != VK_NULL_HANDLE;
}

bool reserve_scratch(dai_renderer *r, const Structures &s, Slot *slot) {
    VkDeviceSize all = 0, largest = 0;
    const auto add = [&](const std::vector<Build> &list) {
        for (const Build &b : list) { all += b.scratch; largest = std::max(largest, b.scratch); }
    };
    add(s.builds);
    add(slot->builds);
    // its address is not aligned as a whole
    const VkDeviceSize bytes = std::max(largest, std::min(all, MOST_SCRATCH)) + r->ray_units->scratch_alignment;
    return vk_reserve_card_buffer(r, &slot->scratch, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT);
}

void build(dai_renderer *r, const Build &b, VkDeviceAddress from, VkDeviceAddress scratch) {
    Description d(b, from);
    d.how.scratchData.deviceAddress = scratch;
    const VkAccelerationStructureBuildRangeInfoKHR range{ b.count, 0, 0, 0 }, *ranges = &range;
    r->ray_units->build(r->cmd, 1, &d.how, &ranges);
}

} // namespace

Structures *structures_create() { return new Structures(); }

bool structures_prepare(dai_renderer *r, Structures *s, const Meshes &meshes, const std::vector<Placed> &placed) {
    Slot &slot = s->slots[r->slot];
    slot.builds.clear();
    slot.room.empty(r);
    if (s->round != meshes.round) {
        vk_frames_wait(r);
        s->room.empty(r);
        s->builds.clear();
        s->round = meshes.round;
    }
    for (const Placed &p : placed)
        if (!p.shape->structure && !place_shape(r, s, p.shape)) return false;
    return place_scene(r, &slot, placed) && reserve_scratch(r, *s, &slot);
}

void structures_record(dai_renderer *r, Structures *s, const GpuBuffer &triangles) {
    Slot &slot = s->slots[r->slot];
    const VkDeviceAddress first_triangle = address_of(r, triangles), things = address_of(r, slot.things),
                          whole = address_of(r, slot.scratch), scratch = round_up(whole, r->ray_units->scratch_alignment);
    const VkDeviceSize room = slot.scratch.size - (scratch - whole);
    VkDeviceSize used = 0;
    for (std::vector<Build> *list : { &s->builds, &slot.builds }) {
        for (const Build &b : *list) {
            // the scene is made of all the others
            if (b.scene || used + b.scratch > room) { wait_for_builds(r->cmd); used = 0; }
            build(r, b, b.scene ? things : first_triangle + b.first * sizeof(Triangle), scratch + used);
            used += b.scratch;
        }
        list->clear();
    }
    barrier(r->cmd, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR);
}

VkAccelerationStructureKHR structures_scene(const dai_renderer *r, const Structures *s) {
    return s->slots[r->slot].scene;
}

void structures_destroy(dai_renderer *r, Structures *s) {
    s->room.destroy(r);
    for (Slot &slot : s->slots) {
        slot.room.destroy(r);
        vk_free_buffer(r, &slot.things);
        vk_free_buffer(r, &slot.scratch);
    }
    delete s;
}

} // namespace dairays
