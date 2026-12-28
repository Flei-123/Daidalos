#include "rhi_vulkan_light_groups.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// A light map's page travels to the shader as page + PAGE_STEP * rectangle, so
// that the fragment knows its rectangle without a varying of its own. Exact in
// a float up to 2^24.
const uint32_t PAGE_STEP = 64;

// Whether a group's layer holds anything inside this rectangle: shaders skip
// the others, so a floor pays only for the lamps that reach it.
bool lit_by(const dai_baked_light &l, const dai_light_rect &rect, uint32_t group) {
    const float size = (float)l.page_size;
    const uint32_t x0 = (uint32_t)std::floor(rect.offset[0] * size), y0 = (uint32_t)std::floor(rect.offset[1] * size);
    const uint32_t x1 = std::min(l.page_size, (uint32_t)std::ceil((rect.offset[0] + rect.scale[0]) * size));
    const uint32_t y1 = std::min(l.page_size, (uint32_t)std::ceil((rect.offset[1] + rect.scale[1]) * size));
    const size_t page = (size_t)l.page_size * l.page_size;
    const uint32_t *layer = l.group_irradiance + (group * (size_t)l.pages + (size_t)rect.page) * page;
    for (uint32_t y = y0; y < y1; ++y)
        for (uint32_t x = x0; x < x1; ++x)
            if (layer[(size_t)y * l.page_size + x] & 0x07FFFFFFu) return true;  // any mantissa bit
    return false;
}

dai_light_rect encoded(const dai_baked_light &l, uint32_t index) {
    dai_light_rect rect = l.rects[index];
    uint32_t mask = 0;
    for (uint32_t g = 0; g < l.group_count; ++g)
        if (lit_by(l, rect, g)) mask |= 1u << g;
    std::memcpy(&rect.unused[0], &mask, sizeof(mask));
    if (l.group_count) rect.page += (float)(PAGE_STEP * index);
    return rect;
}

} // namespace

VkLightGroupHeader vk_light_group_header(const float *factors, uint32_t count, uint32_t groups) {
    VkLightGroupHeader header{};
    header.groups = groups;
    for (uint32_t g = 0; g < DAI_LIGHT_GROUPS; ++g) header.factors[g] = g < count ? factors[g] : 1.0f;
    return header;
}

std::vector<uint8_t> vk_light_table(const dai_baked_light &l) {
    VkLightGroupHeader header = vk_light_group_header(nullptr, 0, l.group_count);
    header.pages = l.pages;
    std::vector<uint8_t> table(sizeof(header) + l.rect_count * sizeof(dai_light_rect));
    std::memcpy(table.data(), &header, sizeof(header));
    for (uint32_t i = 0; i < l.rect_count; ++i) {
        const dai_light_rect rect = encoded(l, i);
        std::memcpy(table.data() + sizeof(header) + i * sizeof(rect), &rect, sizeof(rect));
    }
    return table;
}

std::vector<uint32_t> vk_group_pages(const dai_baked_light &l) {
    const size_t plain = (size_t)l.page_size * l.page_size * l.pages;
    std::vector<uint32_t> all(l.irradiance, l.irradiance + plain);
    if (l.group_count) all.insert(all.end(), l.group_irradiance, l.group_irradiance + plain * l.group_count);
    return all;
}
