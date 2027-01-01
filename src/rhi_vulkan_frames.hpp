// Frames in flight: what the CPU writes for one frame while the GPU still draws
// the one before it.
//
// What keeps the overlap safe:
//   * the setters of dai_render.h only touch CPU copies; dai_render_frame()
//     uploads them into its own slot, after the GPU has finished with that slot
//   * images that are rendered into exist once: every frame starts with a full
//     barrier (vk_frame_begin)
//   * whoever else rewrites memory or a descriptor set that the GPU may be
//     reading calls vk_frames_wait() first
#ifndef DAI_RHI_VULKAN_FRAMES_HPP
#define DAI_RHI_VULKAN_FRAMES_HPP

#include <cstddef>
#include <cstdint>
#include <vector>
#include <vulkan/vulkan.h>

struct dai_renderer;

struct GpuBuffer {
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    void *mapped = nullptr;
    VkDeviceSize size = 0;
};

const uint32_t MAX_GPU_PASSES = 16;

struct GpuPassTime {
    const char *name;
    double ms;
};

// The timestamps of one frame; `pool` is null when the queue has none.
struct GpuTimer {
    VkQueryPool pool = VK_NULL_HANDLE;
    const char *names[MAX_GPU_PASSES] = {};
    uint32_t count = 0;
    bool side_view = false;     // its time belongs to the frame that shows it
};

const uint32_t MAX_SIGHT_QUERIES = 64;

// Whether anything is left of the displays a frame draws (src/rhi_vulkan_sight.cpp).
struct SightQueries {
    VkQueryPool pool = VK_NULL_HANDLE;
    uint32_t displays[MAX_SIGHT_QUERIES] = {};      // dai_texture, one per query
    uint32_t count = 0;
    bool side_view = false;
};

// One is drawn while the next is prepared. A third would only add delay between
// input and picture.
const uint32_t FRAMES_IN_FLIGHT = 2;

struct FrameSlot {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    bool in_flight = false;
    VkDescriptorSet dset = VK_NULL_HANDLE;                      // set 0 of every scene shader
    GpuBuffer ubo, joints, faces, lights;                       // fixed size: `dset` points at them
    GpuBuffer instances, terrain, particles, ui_verts, lines;   // grow on demand
    GpuBuffer staging;                                          // what vk_upload() was given
    std::vector<GpuBuffer> retired;                             // replaced buffers, freed with the frame
    GpuTimer timer;
    SightQueries sight;
};

// Needs the device, the command pool, the layout of set 0 and the sun's maps.
bool vk_frames_create(dai_renderer *r);
void vk_frames_destroy(dai_renderer *r);
// Blocks until the GPU has finished every frame.
void vk_frames_wait(dai_renderer *r);

// Moves r->frame to the slot of the new frame and waits until it is free.
void vk_frame_next(dai_renderer *r);
void vk_frame_begin(dai_renderer *r, size_t upload_limit = SIZE_MAX);       // opens r->cmd
bool vk_frame_submit(dai_renderer *r);      // starts the GPU, does not wait
// Room for `bytes` in a buffer of the current slot; old contents may be lost.
bool vk_frame_reserve(dai_renderer *r, GpuBuffer *buffer, VkBufferUsageFlags usage, size_t bytes);
// The same, filled with `data`.
bool vk_frame_upload(dai_renderer *r, GpuBuffer *buffer, VkBufferUsageFlags usage, const void *data, size_t bytes);
// Writes into set 0 of every slot. `dstSet` is filled in here.
void vk_frame_sets_write(dai_renderer *r, VkWriteDescriptorSet *writes, uint32_t count);

#endif
