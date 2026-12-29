#include "rhi_vulkan_reflection_probes.hpp"
#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_pipeline.hpp"

namespace {

struct FilterPush {
    int32_t face;
    float roughness;
};

uint32_t raw_levels(uint32_t size) {
    uint32_t n = 1;
    while (size >> n) ++n;
    return n;
}

bool build_set(dai_renderer *r, ReflectionFilter *f) {
    const VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 };
    VkDescriptorPoolCreateInfo dpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpc.maxSets = 1; dpc.poolSizeCount = 1; dpc.pPoolSizes = &ps;
    if (vkCreateDescriptorPool(r->dev, &dpc, nullptr, &f->pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    dsa.descriptorPool = f->pool; dsa.descriptorSetCount = 1; dsa.pSetLayouts = &r->post_dsl;
    if (vkAllocateDescriptorSets(r->dev, &dsa, &f->set) != VK_SUCCESS) return false;
    vk_write_image_set(r, f->set, f->sampler, f->raw.view);
    return true;
}

bool build_pipeline(dai_renderer *r) {
    ReflectionFilterPipeline &shared = r->reflection_filter;
    if (shared.pipe) return true;
    const VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(FilterPush) };
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 1; plci.pSetLayouts = &r->post_dsl;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    if (!shared.layout && vkCreatePipelineLayout(r->dev, &plci, nullptr, &shared.layout) != VK_SUCCESS) return false;
    PipelineSpec s;
    s.vert = "post.vert.spv"; s.frag = "reflection_filter.frag.spv";
    s.layout = shared.layout;
    s.depth_test = s.depth_write = false;
    s.depth = VK_FORMAT_UNDEFINED;
    s.color = r->hdr_format;
    return vk_build_pipeline(r, s, &shared.pipe);
}

// GENERAL to GENERAL is a plain barrier: each level is read as soon as it is
// written.
void halve_levels(dai_renderer *r, const ReflectionFilter &f) {
    const VkImageLayout any = VK_IMAGE_LAYOUT_GENERAL;
    for (uint32_t level = 1; level < raw_levels(f.size); ++level) {
        const int32_t from = (int32_t)(f.size >> (level - 1)), to = (int32_t)(f.size >> level);
        VkImageBlit b{};
        b.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, kCubeFaces };
        b.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, kCubeFaces };
        b.srcOffsets[1] = { from, from, 1 };
        b.dstOffsets[1] = { to, to, 1 };
        vkCmdBlitImage(r->cmd, f.raw.image, any, f.raw.image, any, 1, &b, VK_FILTER_LINEAR);
        vk_image_transition(r->cmd, f.raw.image, any, any);
    }
}

VkImageView one_face(dai_renderer *r, const Image &pictures, uint32_t layer, uint32_t level) {
    VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = pictures.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = r->hdr_format;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, level, 1, layer, 1 };
    VkImageView view = VK_NULL_HANDLE;
    vkCreateImageView(r->dev, &vi, nullptr, &view);
    return view;
}

void draw_face(dai_renderer *r, const ReflectionFilter &f, VkImageView target, uint32_t face, uint32_t level) {
    const uint32_t size = f.size >> level;
    const FilterPush push{ (int32_t)face, (float)level / (float)(kReflectionLevels - 1) };
    FullscreenPass p;
    p.target = target;
    p.area = { { 0, 0 }, { size, size } };
    p.pipe = r->reflection_filter.pipe;
    p.layout = r->reflection_filter.layout;
    p.sets = &f.set; p.set_count = 1;
    p.push = &push; p.push_size = sizeof(push);
    vk_fullscreen_pass(r, p);
}

} // namespace

bool vk_reflection_filter_ensure(dai_renderer *r) { return build_pipeline(r); }

void vk_reflection_filter_shared_destroy(dai_renderer *r) {
    ReflectionFilterPipeline &shared = r->reflection_filter;
    if (shared.pipe) vkDestroyPipeline(r->dev, shared.pipe, nullptr);
    if (shared.layout) vkDestroyPipelineLayout(r->dev, shared.layout, nullptr);
    shared = {};
}

bool vk_reflection_filter_create(dai_renderer *r, uint32_t size, ReflectionFilter *f) {
    f->size = size;
    ImageSpec s;
    s.type = VK_IMAGE_VIEW_TYPE_CUBE;
    s.format = kRawFormat;
    s.width = s.height = size;
    s.layers = kCubeFaces; s.mips = raw_levels(size);
    s.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    f->sampler = vk_smooth_sampler(r);
    return f->sampler && vk_image_create(r, s, &f->raw) && build_set(r, f) && build_pipeline(r);
}

void vk_reflection_filter_destroy(dai_renderer *r, ReflectionFilter *f) {
    vk_image_destroy(r, &f->raw);
    if (f->pool) vkDestroyDescriptorPool(r->dev, f->pool, nullptr);
    if (f->sampler) vkDestroySampler(r->dev, f->sampler, nullptr);
    *f = ReflectionFilter();
}

bool vk_reflection_filter_run(dai_renderer *r, const ReflectionFilter &f, const Image &pictures, uint32_t index) {
    std::vector<VkImageView> views;
    bool ok = true;
    {
        OutsideFrame commands(r);
        halve_levels(r, f);
        vk_image_transition(r->cmd, f.raw.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        vk_image_transition(r->cmd, pictures.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        for (uint32_t i = 0; i < kReflectionLevels * kCubeFaces && ok; ++i) {
            const uint32_t level = i / kCubeFaces, face = i % kCubeFaces;
            views.push_back(one_face(r, pictures, index * kCubeFaces + face, level));
            ok = views.back() != VK_NULL_HANDLE;
            if (ok) draw_face(r, f, views.back(), face, level);
        }
        vk_image_transition(r->cmd, pictures.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    for (VkImageView v : views)
        if (v) vkDestroyImageView(r->dev, v, nullptr);
    return ok;
}
