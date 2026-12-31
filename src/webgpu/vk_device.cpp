// Instance, the one physical device, the logical device and its one queue.
#include "objects.hpp"

#include <cstdio>

using namespace daiweb;

namespace {

int the_instance, the_physical_device, the_device, the_queue;   // only their addresses matter

VkDeviceSize at_least(uint64_t value, VkDeviceSize floor) { return value < floor ? floor : value; }

void fill_properties(VkPhysicalDeviceProperties *p) {
    const Context &c = context();
    *p = VkPhysicalDeviceProperties{};
    p->apiVersion = VK_API_VERSION_1_3;
    p->deviceType = c.type == WGPUAdapterType_DiscreteGPU ? VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU
                  : c.type == WGPUAdapterType_CPU ? VK_PHYSICAL_DEVICE_TYPE_CPU
                                                  : VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
    std::snprintf(p->deviceName, sizeof(p->deviceName), "WebGPU %s", c.name.c_str());
    p->limits.framebufferColorSampleCounts = VK_SAMPLE_COUNT_1_BIT | VK_SAMPLE_COUNT_4_BIT;
    p->limits.framebufferDepthSampleCounts = VK_SAMPLE_COUNT_1_BIT | VK_SAMPLE_COUNT_4_BIT;
    p->limits.minUniformBufferOffsetAlignment = at_least(c.limits.minUniformBufferOffsetAlignment, 256);
    p->limits.maxSamplerAnisotropy = 16.0f;
    p->limits.timestampPeriod = 1.0f;       // WebGPU counts in nanoseconds
    p->limits.maxImageDimension2D = c.limits.maxTextureDimension2D;
    p->limits.maxImageDimension3D = c.limits.maxTextureDimension3D;
    p->limits.maxImageArrayLayers = c.limits.maxTextureArrayLayers;
    p->limits.maxPushConstantsSize = 256;
}

void fill_features(VkPhysicalDeviceFeatures *f) {
    *f = VkPhysicalDeviceFeatures{};
    f->depthClamp = has_feature(WGPUFeatureName_DepthClipControl);
    f->dualSrcBlend = has_feature(WGPUFeatureName_DualSourceBlending);
    f->textureCompressionBC = has_feature(WGPUFeatureName_TextureCompressionBC);
    f->imageCubeArray = VK_TRUE;
    f->samplerAnisotropy = VK_TRUE;
    f->independentBlend = VK_TRUE;
}

} // namespace

VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateInstanceExtensionProperties(const char *, uint32_t *count, VkExtensionProperties *) {
    *count = 0;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateInstance(const VkInstanceCreateInfo *, const VkAllocationCallbacks *, VkInstance *out) {
    if (!adapter_open()) return VK_ERROR_INITIALIZATION_FAILED;
    *out = handle<VkInstance>(&the_instance);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyInstance(VkInstance, const VkAllocationCallbacks *) {}

VKAPI_ATTR VkResult VKAPI_CALL vkEnumeratePhysicalDevices(VkInstance, uint32_t *count, VkPhysicalDevice *devices) {
    if (devices && *count) devices[0] = handle<VkPhysicalDevice>(&the_physical_device);
    *count = 1;
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceProperties(VkPhysicalDevice, VkPhysicalDeviceProperties *p) {
    fill_properties(p);
}

VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceProperties2(VkPhysicalDevice, VkPhysicalDeviceProperties2 *p) {
    fill_properties(&p->properties);
}

VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceFeatures(VkPhysicalDevice, VkPhysicalDeviceFeatures *f) { fill_features(f); }

// Chained structs keep what the caller put there: nothing of them is offered here.
VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceFeatures2(VkPhysicalDevice, VkPhysicalDeviceFeatures2 *f) {
    fill_features(&f->features);
}

VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceFormatProperties(VkPhysicalDevice, VkFormat format, VkFormatProperties *p) {
    *p = VkFormatProperties{};
    p->optimalTilingFeatures = format_features(format);
}

VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties *p) {
    *p = VkPhysicalDeviceMemoryProperties{};
    p->memoryHeapCount = 1;
    p->memoryHeaps[0] = { 2ull << 30, VK_MEMORY_HEAP_DEVICE_LOCAL_BIT };
    p->memoryTypeCount = 2;
    p->memoryTypes[0] = { VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0 };
    p->memoryTypes[1] = { VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                          VK_MEMORY_PROPERTY_HOST_CACHED_BIT, 0 };
}

VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice, uint32_t *count, VkQueueFamilyProperties *p) {
    if (p && *count) {
        p[0] = VkQueueFamilyProperties{};
        p[0].queueFlags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_TRANSFER_BIT;
        p[0].queueCount = 1;
        p[0].timestampValidBits = has_feature(WGPUFeatureName_TimestampQuery) ? 64 : 0;
    }
    *count = 1;
}

VKAPI_ATTR VkResult VKAPI_CALL vkEnumerateDeviceExtensionProperties(VkPhysicalDevice, const char *, uint32_t *count,
                                                                    VkExtensionProperties *) {
    *count = 0;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateDevice(VkPhysicalDevice, const VkDeviceCreateInfo *, const VkAllocationCallbacks *,
                                              VkDevice *out) {
    if (!device_open()) return VK_ERROR_INITIALIZATION_FAILED;
    *out = handle<VkDevice>(&the_device);
    return VK_SUCCESS;
}

// The WebGPU device outlives it: a page opens it once.
VKAPI_ATTR void VKAPI_CALL vkDestroyDevice(VkDevice, const VkAllocationCallbacks *) {}

VKAPI_ATTR void VKAPI_CALL vkGetDeviceQueue(VkDevice, uint32_t, uint32_t, VkQueue *out) { *out = handle<VkQueue>(&the_queue); }

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetDeviceProcAddr(VkDevice, const char *) { return nullptr; }
