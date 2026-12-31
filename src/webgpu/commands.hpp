// What a command buffer keeps while it is recorded. Commands go straight into a
// WebGPU encoder; what the CPU wrote is handed over only at the submit.
#ifndef DAI_WEBGPU_COMMANDS_HPP
#define DAI_WEBGPU_COMMANDS_HPP

#include "objects.hpp"

#include <set>

namespace daiweb {

const uint32_t PUSH_SLOT = 256;         // WebGPU's alignment of a dynamic offset

struct BoundSet {
    DescriptorSet *set = nullptr;
    std::vector<uint32_t> offsets;      // of the dynamic bindings, in binding order
};

struct PassTargets {
    std::vector<WGPUTextureFormat> colors;
    WGPUTextureFormat depth = WGPUTextureFormat_Undefined;
    uint32_t samples = 1, width = 0, height = 0;
};

struct DepthResolve {
    ImageView *from = nullptr, *to = nullptr;
};

const uint32_t VERTEX_BUFFERS = 8;

struct VertexBinding {
    Buffer *buffer = nullptr;
    uint64_t offset = 0;
};

struct CommandBuffer {
    WGPUCommandEncoder encoder = nullptr;
    WGPURenderPassEncoder pass = nullptr;
    WGPUCommandBuffer finished = nullptr;
    Pipeline *pipeline = nullptr;
    BoundSet sets[GROUPS];
    uint8_t push[PUSH_SLOT] = {};
    bool push_changed = true, pipeline_changed = true, sets_changed = true;
    // Vulkan keeps these across render passes, a WebGPU pass starts empty: applied at the draw.
    VertexBinding vertices[VERTEX_BUFFERS], indices;
    WGPUIndexFormat index_format = WGPUIndexFormat_Uint32;
    VkViewport viewport{};
    VkRect2D scissor{};
    bool viewport_set = false, scissor_set = false;
    bool vertices_changed = true, viewport_changed = true, scissor_changed = true;
    uint32_t push_offset = 0;
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> pushed;     // offset in the ring, bytes
    std::set<Buffer *> whole_uploads;                                  // host buffers the GPU reads
    std::vector<std::pair<Buffer *, std::pair<uint64_t, uint64_t>>> range_uploads;
    std::vector<Readback> readbacks;
    std::set<QueryPool *> timed;
    PassTargets targets;
    DepthResolve depth_resolve;

    void reset();
    void uses(Buffer *buffer) {
        if (buffer && buffer->host()) whole_uploads.insert(buffer);
    }
};

inline CommandBuffer *commands(VkCommandBuffer cb) { return object<CommandBuffer>(cb); }

// queries.cpp: has the stamps of this buffer copied out behind its last command.
void resolve_timestamps(CommandBuffer &cb);

// bind_groups.cpp
WGPUBuffer push_ring();
void bind_for_draw(CommandBuffer &cb);

// passes.cpp: what Vulkan does with one command and WebGPU needs a small pass for.
struct BlitRect {
    float x0, y0, x1, y1;
};
void blit(CommandBuffer &cb, Image &from, uint32_t from_mip, uint32_t from_layer, const BlitRect &source,
          Image &to, uint32_t to_mip, uint32_t to_layer, const BlitRect &target, bool linear);
void clear_in_pass(CommandBuffer &cb, const float color[4], bool depth, float depth_value, const VkRect2D &area);
void resolve_depth(CommandBuffer &cb, const DepthResolve &what);

} // namespace daiweb

#endif
