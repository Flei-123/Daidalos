// Memory and buffers. Host visible memory is a shadow in the wasm heap.
#include "commands.hpp"

using namespace daiweb;

namespace {

const uint32_t HOST_TYPE = 1;       // as listed by vkGetPhysicalDeviceMemoryProperties
// A bind group must hold the shader's whole struct, even behind a stand-in nothing reads.
const VkDeviceSize SMALLEST_BUFFER = 256;

VkDeviceSize whole_words(VkDeviceSize size) { return (size + 3) & ~VkDeviceSize(3); }

WGPUBufferUsage usage_of(VkBufferUsageFlags usage) {
    WGPUBufferUsage out = WGPUBufferUsage_CopyDst | WGPUBufferUsage_CopySrc;
    if (usage & VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) out |= WGPUBufferUsage_Vertex;
    if (usage & VK_BUFFER_USAGE_INDEX_BUFFER_BIT) out |= WGPUBufferUsage_Index;
    if (usage & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) out |= WGPUBufferUsage_Uniform;
    if (usage & VK_BUFFER_USAGE_STORAGE_BUFFER_BIT) out |= WGPUBufferUsage_Storage;
    return out;
}

} // namespace

VKAPI_ATTR VkResult VKAPI_CALL vkAllocateMemory(VkDevice, const VkMemoryAllocateInfo *info, const VkAllocationCallbacks *,
                                                VkDeviceMemory *out) {
    Memory *m = new Memory();
    m->size = info->allocationSize;
    m->host_visible = info->memoryTypeIndex == HOST_TYPE;
    if (m->host_visible) m->host.assign((size_t)whole_words(m->size), 0);
    *out = handle<VkDeviceMemory>(m);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkFreeMemory(VkDevice, VkDeviceMemory memory, const VkAllocationCallbacks *) {
    delete object<Memory>(memory);
}

VKAPI_ATTR VkResult VKAPI_CALL vkMapMemory(VkDevice, VkDeviceMemory memory, VkDeviceSize offset, VkDeviceSize,
                                           VkMemoryMapFlags, void **out) {
    Memory *m = object<Memory>(memory);
    if (!m->host_visible) return VK_ERROR_MEMORY_MAP_FAILED;
    *out = m->host.data() + offset;
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkUnmapMemory(VkDevice, VkDeviceMemory) {}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateBuffer(VkDevice, const VkBufferCreateInfo *info, const VkAllocationCallbacks *,
                                              VkBuffer *out) {
    Buffer *b = new Buffer();
    b->size = whole_words(info->size < SMALLEST_BUFFER ? SMALLEST_BUFFER : info->size);
    b->usage = info->usage;
    WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
    d.size = b->size;
    d.usage = usage_of(info->usage);
    b->gpu = wgpuDeviceCreateBuffer(context().device, &d);
    if (!b->gpu) { delete b; return VK_ERROR_OUT_OF_DEVICE_MEMORY; }
    *out = handle<VkBuffer>(b);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyBuffer(VkDevice, VkBuffer buffer, const VkAllocationCallbacks *) {
    Buffer *b = object<Buffer>(buffer);
    if (!b) return;
    wgpuBufferRelease(b->gpu);      // released, not destroyed: submitted work may still read it
    delete b;
}

VKAPI_ATTR void VKAPI_CALL vkGetBufferMemoryRequirements(VkDevice, VkBuffer buffer, VkMemoryRequirements *out) {
    *out = { object<Buffer>(buffer)->size, 256, 3 };
}

VKAPI_ATTR VkResult VKAPI_CALL vkBindBufferMemory(VkDevice, VkBuffer buffer, VkDeviceMemory memory, VkDeviceSize offset) {
    Buffer *b = object<Buffer>(buffer);
    b->memory = object<Memory>(memory);
    b->offset = offset;
    return VK_SUCCESS;
}

VKAPI_ATTR VkDeviceAddress VKAPI_CALL vkGetBufferDeviceAddress(VkDevice, const VkBufferDeviceAddressInfo *) { return 0; }
