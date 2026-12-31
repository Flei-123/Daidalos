// What the Vulkan handles of the subset point at.
#ifndef DAI_WEBGPU_OBJECTS_HPP
#define DAI_WEBGPU_OBJECTS_HPP

#include "context.hpp"
#include "formats.hpp"
#include "reflect.hpp"
#include "shader_bindings.hpp"

#include <vulkan/vulkan.h>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace daiweb {

template <class T, class H> T *object(H handle) { return reinterpret_cast<T *>((uintptr_t)handle); }
template <class H, class T> H handle(T *object) { return (H)(uintptr_t)object; }

struct Memory {
    VkDeviceSize size = 0;
    bool host_visible = false;
    std::vector<uint8_t> host;      // the shadow the CPU maps; empty for device memory
};

struct Buffer {
    VkDeviceSize size = 0;          // rounded up to 4, which every copy and write needs
    VkBufferUsageFlags usage = 0;
    WGPUBuffer gpu = nullptr;
    Memory *memory = nullptr;
    VkDeviceSize offset = 0;
    uint8_t *host() const { return memory && memory->host_visible ? memory->host.data() + offset : nullptr; }
};

struct Image {
    VkImageCreateInfo info{};
    const Format *format = nullptr;
    WGPUTexture texture = nullptr;
};

struct ImageView {
    Image *image = nullptr;
    WGPUTextureView view = nullptr;
    WGPUTextureViewDimension dimension = WGPUTextureViewDimension_2D;
    uint32_t mip = 0, mips = 1, layer = 0, layers = 1;
};

struct Sampler {
    WGPUSampler filtering = nullptr;    // as asked for
    WGPUSampler nearest = nullptr;      // for depth read as float, made on first use
    WGPUSamplerDescriptor descriptor{};
};

struct ShaderModule {
    WGPUShaderModule module = nullptr;
    Reflection reflection;
};

struct DescriptorSetLayout {
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    const VkDescriptorSetLayoutBinding *find(uint32_t binding) const {
        for (const auto &b : bindings)
            if (b.binding == binding) return &b;
        return nullptr;
    }
};

struct PipelineLayout {
    std::vector<DescriptorSetLayout *> sets;
    uint32_t push_size = 0;
};

struct Descriptor {
    VkDescriptorImageInfo image{};
    VkDescriptorBufferInfo buffer{};
};

const uint32_t GROUPS = 4;

struct DescriptorSet {
    DescriptorSetLayout *layout = nullptr;
    std::map<uint32_t, Descriptor> slots;               // binding * ARRAY_ROOM + element
    std::map<WGPUBindGroupLayout, WGPUBindGroup> groups;    // made from the slots, dropped on a write
    void forget_groups() {
        for (auto &g : groups) wgpuBindGroupRelease(g.second);
        groups.clear();
    }
};

struct DescriptorPool {
    std::vector<DescriptorSet *> sets;
};

struct GroupShape {
    WGPUBindGroupLayout layout = nullptr;       // shared by all pipelines declaring the same
    std::vector<Declared> entries;              // by binding
};

struct Pipeline {
    WGPURenderPipeline pipeline = nullptr;     // null while compiling, and when refused
    WGPUFuture future{};
    bool waiting = false;
    GroupShape groups[GROUPS];
    std::vector<SharedSampler> shared;
};

// Waits until the browser has answered for this pipeline; yields to the page.
void finish_pipeline(Pipeline *p);

struct CommandBuffer;

struct CommandPool {
    std::vector<CommandBuffer *> buffers;
};

// A picture or a range on its way back to the CPU.
struct Readback {
    WGPUBuffer staging = nullptr;
    uint64_t bytes = 0;
    uint8_t *to = nullptr;
    uint32_t row = 0, padded_row = 0, rows = 0;
    WGPUFuture mapped{};
};

struct Fence {
    bool signaled = false;
    std::vector<Readback> readbacks;
};

struct QueryPool {
    VkQueryType type = VK_QUERY_TYPE_OCCLUSION;
    uint32_t count = 0;
    WGPUQuerySet set = nullptr;         // timestamps only
    WGPUBuffer resolved = nullptr;
    std::vector<uint64_t> times;        // nanoseconds, as read back
    std::vector<bool> stamped;          // not every mark can be: none inside a render pass
};

} // namespace daiweb

#endif
