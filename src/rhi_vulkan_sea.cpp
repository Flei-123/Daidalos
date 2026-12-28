// Waves on the card (rhi_vulkan_sea.hpp). The host gives points, this makes smaller
// levels of them and copies all into two layered pictures. The grid they move is a set
// of square rings around the eye, each twice as coarse as the one inside it.

#include "rhi_vulkan_sea.hpp"
#include "rhi_vulkan_image.hpp"
#include "rhi_vulkan_upload.hpp"

#include "half_float.hpp"

#include <algorithm>

namespace {

const uint32_t kLargestSide = 256;
const VkFormat kFormat = VK_FORMAT_R16G16B16A16_SFLOAT;     // every card filters it
const int kCells = 96;                  // of a ring per side; a multiple of 4
const float kFinest = 0.25f;            // metres between points beside the eye
const float kFinestUpTo = 20.0f;        // metres above the water up to which it is that fine
const int kMostRings = 18;
const float kMirrorUpTo = 0.35f, kNoMirrorFrom = 1.1f;      // metres of wave height

struct IndexRange { uint32_t first = 0, count = 0; };

} // namespace

struct dai_sea {
    bool on = false, fresh = false, filled = false;
    dai_sea_desc desc{};
    uint32_t side = 0, mips = 0;        // of what the pictures were made for
    Image moved, slopes;
    std::vector<uint16_t> texels;       // both pictures, all levels
    GpuBuffer staging[FRAMES_IN_FLIGHT];
    GpuBuffer vertices, indices;
    IndexRange whole, ring[2][2];       // ring[x][z]: the hole is one cell further along x, z
};

namespace {

uint32_t levels_of(uint32_t side) {
    uint32_t n = 1;
    while (side > 1) { side /= 2; ++n; }
    return n;
}

// Each point the mean of four.
void halve(const std::vector<float> &from, uint32_t side, std::vector<float> *out) {
    const uint32_t half = side / 2;
    out->resize((size_t)half * half * 4);
    for (uint32_t z = 0; z < half; ++z) {
        const float *a = &from[(size_t)(2 * z) * side * 4], *b = a + side * 4;
        float *to = &(*out)[(size_t)z * half * 4];
        for (uint32_t x = 0; x < half; ++x, a += 8, b += 8, to += 4)
            for (int c = 0; c < 4; ++c) to[c] = 0.25f * (a[c] + a[c + 4] + b[c] + b[c + 4]);
    }
}

// All levels of a tile one after the other; that is also the order of copy_regions().
void append_tile(const float *points, uint32_t side, std::vector<uint16_t> *out) {
    std::vector<float> level(points, points + (size_t)side * side * 4), smaller;
    for (;; side /= 2) {
        const size_t at = out->size();
        out->resize(at + level.size());
        half_floats(level.data(), out->data() + at, level.size());
        if (side == 1) return;
        halve(level, side, &smaller);
        level.swap(smaller);
    }
}

std::vector<VkBufferImageCopy> copy_regions(uint32_t side, VkDeviceSize *at) {
    std::vector<VkBufferImageCopy> regions;
    for (uint32_t tile = 0; tile < DAI_SEA_TILES; ++tile)
        for (uint32_t mip = 0, size = side; size; ++mip, size /= 2) {
            VkBufferImageCopy c{};
            c.bufferOffset = *at;
            c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, mip, tile, 1 };
            c.imageExtent = { size, size, 1 };
            regions.push_back(c);
            *at += (VkDeviceSize)size * size * 4 * sizeof(uint16_t);
        }
    return regions;
}

void turn_picture(VkCommandBuffer cmd, const Image &image, uint32_t mips, bool to_write, bool filled) {
    VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    const VkPipelineStageFlags2 SHADERS = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    b.srcStageMask = to_write ? SHADERS : VK_PIPELINE_STAGE_2_COPY_BIT;
    b.srcAccessMask = to_write ? 0 : VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = to_write ? VK_PIPELINE_STAGE_2_COPY_BIT : SHADERS;
    b.dstAccessMask = to_write ? VK_ACCESS_2_TRANSFER_WRITE_BIT : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    b.oldLayout = !to_write ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
                            : filled ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = to_write ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image.image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, DAI_SEA_TILES };
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
}

void drop_pictures(dai_renderer *r, dai_sea *s) {
    vk_image_destroy(r, &s->moved);
    vk_image_destroy(r, &s->slopes);
    for (GpuBuffer &b : s->staging) vk_free_buffer(r, &b);
    s->side = 0;
    s->filled = false;
}

bool make_pictures(dai_renderer *r, dai_sea *s, uint32_t side) {
    if (s->side == side) return true;
    if (s->side) vkDeviceWaitIdle(r->dev);
    drop_pictures(r, s);
    ImageSpec spec;
    spec.type = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    spec.format = kFormat;
    spec.width = spec.height = side;
    spec.layers = DAI_SEA_TILES;
    spec.mips = levels_of(side);
    VkDeviceSize bytes = 0;
    copy_regions(side, &bytes);
    bool ok = vk_image_create(r, spec, &s->moved) && vk_image_create(r, spec, &s->slopes);
    for (GpuBuffer &b : s->staging)
        ok = ok && vk_make_buffer(r, 2 * bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, HOST_MEMORY, &b, true);
    if (!ok) {
        drop_pictures(r, s);
        return false;
    }
    s->side = side;
    s->mips = spec.mips;
    return true;
}

IndexRange add_cells(std::vector<uint32_t> *indices, int hole_x, int hole_z, int hole) {
    IndexRange range;
    range.first = (uint32_t)indices->size();
    for (int z = 0; z < kCells; ++z)
        for (int x = 0; x < kCells; ++x) {
            if (x >= hole_x && x < hole_x + hole && z >= hole_z && z < hole_z + hole) continue;
            const uint32_t a = (uint32_t)(z * (kCells + 1) + x), b = a + 1, c = a + kCells + 1, d = c + 1;
            indices->insert(indices->end(), { a, c, b, b, c, d });
        }
    range.count = (uint32_t)indices->size() - range.first;
    return range;
}

bool make_grid(dai_renderer *r, dai_sea *s) {
    if (s->indices.buf) return true;
    std::vector<float> vertices;
    for (int z = 0; z <= kCells; ++z)
        for (int x = 0; x <= kCells; ++x) vertices.insert(vertices.end(), { (float)x, (float)z });
    std::vector<uint32_t> indices;
    s->whole = add_cells(&indices, 0, 0, 0);
    for (int x = 0; x < 2; ++x)
        for (int z = 0; z < 2; ++z) s->ring[x][z] = add_cells(&indices, kCells / 4 + x, kCells / 4 + z, kCells / 2);
    return vk_make_filled_buffer(r, vertices.data(), vertices.size() * sizeof(float), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                 &s->vertices) &&
           vk_make_filled_buffer(r, indices.data(), indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                 &s->indices);
}

// Where the ring with these cells lies: always on the points of the next coarser one.
float centre(float eye, float cell) { return floorf(eye / (2.0f * cell)) * 2.0f * cell; }

} // namespace

bool vk_sea_make(dai_renderer *r) {
    if (!r->sea) r->sea = new dai_sea();
    dai_sea *s = r->sea;
    // calm water has them too, as small as can be: its descriptors have to point at something
    return make_pictures(r, s, s->on ? s->desc.side : std::max(s->side, 1u)) && make_grid(r, s);
}

bool vk_sea_active(const dai_renderer *r) { return r->water_on && r->sea && r->sea->on; }

float vk_sea_mirror_share(const dai_renderer *r) {
    if (!vk_sea_active(r)) return 1.0f;
    const float t = (kNoMirrorFrom - r->sea->desc.height) / (kNoMirrorFrom - kMirrorUpTo);
    return std::min(std::max(t, 0.0f), 1.0f);
}

void vk_sea_values(const dai_renderer *r, SeaValues *out) {
    *out = SeaValues{};
    if (!vk_sea_active(r)) return;
    const dai_sea_desc &d = r->sea->desc;
    const float sea[4] = { std::max(d.height, 0.01f), d.foam, 1.0f / std::max(d.calm_depth, 0.01f), vk_sea_mirror_share(r) };
    std::memcpy(out->sea, sea, sizeof(sea));
    for (int t = 0; t < DAI_SEA_TILES; ++t) {
        const float tile[4] = { cosf(d.turn[t]), sinf(d.turn[t]), 1.0f / d.metres[t], (float)d.side / d.metres[t] };
        std::memcpy(out->tile[t], tile, sizeof(tile));
    }
}

void vk_sea_record(dai_renderer *r) {
    dai_sea *s = r->sea;
    if (s->filled && !s->fresh) return;
    VkDeviceSize bytes = 0;
    const std::vector<VkBufferImageCopy> moved = copy_regions(s->side, &bytes), slopes = copy_regions(s->side, &bytes);
    s->texels.resize(bytes / sizeof(uint16_t));     // zeros while the water is calm
    GpuBuffer &staging = s->staging[r->slot];
    std::memcpy(staging.mapped, s->texels.data(), bytes);
    const struct { const Image &image; const std::vector<VkBufferImageCopy> &regions; } both[] = {
        { s->moved, moved }, { s->slopes, slopes } };
    for (const auto &p : both) {
        turn_picture(r->cmd, p.image, s->mips, true, s->filled);
        vkCmdCopyBufferToImage(r->cmd, staging.buf, p.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               (uint32_t)p.regions.size(), p.regions.data());
        turn_picture(r->cmd, p.image, s->mips, false, true);
    }
    s->filled = true;
    s->fresh = false;
}

VkImageView vk_sea_moved(const dai_renderer *r) { return r->sea->moved.view; }
VkImageView vk_sea_slopes(const dai_renderer *r) { return r->sea->slopes.view; }

void vk_sea_draw(dai_renderer *r, VkPipelineLayout layout, const float eye[3], float height_above, float reach) {
    const dai_sea *s = r->sea;
    const VkDeviceSize start = 0;
    vkCmdBindVertexBuffers(r->cmd, 0, 1, &s->vertices.buf, &start);
    vkCmdBindIndexBuffer(r->cmd, s->indices.buf, 0, VK_INDEX_TYPE_UINT32);
    float cell = kFinest;
    // from high up the finest rings would be smaller than pixels
    while (height_above > kFinestUpTo * cell / kFinest) cell *= 2.0f;
    for (int ring = 0; ring < kMostRings; ++ring, cell *= 2.0f) {
        const float x = centre(eye[0], cell), z = centre(eye[2], cell), half = cell * (float)(kCells / 2);
        const SeaLevel level{ x - half, z - half, cell, 0 };
        IndexRange range = s->whole;
        if (ring > 0)
            range = s->ring[centre(eye[0], cell * 0.5f) - x > cell * 0.5f][centre(eye[2], cell * 0.5f) - z > cell * 0.5f];
        vkCmdPushConstants(r->cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(level), &level);
        vkCmdDrawIndexed(r->cmd, range.count, 1, range.first, 0, 0);
        if (half > reach) return;
    }
}

void vk_sea_destroy(dai_renderer *r) {
    dai_sea *s = r->sea;
    if (!s) return;
    vkDeviceWaitIdle(r->dev);
    drop_pictures(r, s);
    vk_free_buffer(r, &s->vertices);
    vk_free_buffer(r, &s->indices);
    delete s;
    r->sea = nullptr;
}

extern "C" void dai_render_sea(dai_renderer *r, const dai_sea_desc *desc) {
    if (!r || (!desc && !r->sea)) return;
    if (!r->sea) r->sea = new dai_sea();
    dai_sea *s = r->sea;
    const uint32_t side = desc ? desc->side : 0;
    s->on = desc && desc->moved && desc->slopes && side && side <= kLargestSide && !(side & (side - 1));
    if (!s->on) return;
    s->desc = *desc;
    s->texels.clear();
    for (const float *picture : { desc->moved, desc->slopes })
        for (size_t t = 0; t < DAI_SEA_TILES; ++t) append_tile(picture + t * side * side * 4, side, &s->texels);
    s->desc.moved = s->desc.slopes = nullptr;       // the host's, gone after this call
    s->fresh = true;
}
