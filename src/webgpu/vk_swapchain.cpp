// A canvas as a swapchain. The browser shows the picture by itself once the program
// yields, so presenting only hands the texture back.
#include "objects.hpp"
#include "surface.hpp"

using namespace daiweb;

namespace {

struct Surface {
    WGPUSurface surface = nullptr;
    WGPUTextureFormat format = WGPUTextureFormat_BGRA8Unorm;
};

struct Swapchain {
    Surface *surface = nullptr;
    Image image;        // its texture is the canvas' current one, replaced at every acquire
};

VkFormat vk_of(WGPUTextureFormat f) {
    return f == WGPUTextureFormat_RGBA8Unorm ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_B8G8R8A8_UNORM;
}

// The first one listed is the one the display takes without a copy.
WGPUTextureFormat preferred_format(WGPUSurface surface) {
    WGPUSurfaceCapabilities offered = WGPU_SURFACE_CAPABILITIES_INIT;
    if (wgpuSurfaceGetCapabilities(surface, context().adapter, &offered) != WGPUStatus_Success || !offered.formatCount)
        return WGPUTextureFormat_BGRA8Unorm;
    const WGPUTextureFormat first = offered.formats[0];
    wgpuSurfaceCapabilitiesFreeMembers(offered);
    return first;
}

void release_current(Swapchain *s) {
    if (s->image.texture) wgpuTextureRelease(s->image.texture);
    s->image.texture = nullptr;
}

} // namespace

namespace daiweb {

VkSurfaceKHR canvas_surface(const char *selector) {
    WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas = WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
    canvas.selector = text(selector);
    WGPUSurfaceDescriptor d = WGPU_SURFACE_DESCRIPTOR_INIT;
    d.nextInChain = &canvas.chain;
    Surface *s = new Surface();
    s->surface = wgpuInstanceCreateSurface(context().instance, &d);
    if (!s->surface) { delete s; return VK_NULL_HANDLE; }
    s->format = preferred_format(s->surface);
    return handle<VkSurfaceKHR>(s);
}

} // namespace daiweb

VKAPI_ATTR void VKAPI_CALL vkDestroySurfaceKHR(VkInstance, VkSurfaceKHR surface, const VkAllocationCallbacks *) {
    Surface *s = object<Surface>(surface);
    if (!s) return;
    wgpuSurfaceRelease(s->surface);
    delete s;
}

VKAPI_ATTR VkResult VKAPI_CALL vkGetPhysicalDeviceSurfaceSupportKHR(VkPhysicalDevice, uint32_t, VkSurfaceKHR, VkBool32 *out) {
    *out = VK_TRUE;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkGetPhysicalDeviceSurfaceCapabilitiesKHR(VkPhysicalDevice, VkSurfaceKHR,
                                                                         VkSurfaceCapabilitiesKHR *out) {
    *out = VkSurfaceCapabilitiesKHR{};
    out->minImageCount = 1;
    out->maxImageCount = 1;
    out->currentExtent = { UINT32_MAX, UINT32_MAX };        // the swapchain's size sets the canvas'
    out->minImageExtent = { 1, 1 };
    out->maxImageExtent = { context().limits.maxTextureDimension2D, context().limits.maxTextureDimension2D };
    out->maxImageArrayLayers = 1;
    out->currentTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkGetPhysicalDeviceSurfaceFormatsKHR(VkPhysicalDevice, VkSurfaceKHR surface, uint32_t *count,
                                                                    VkSurfaceFormatKHR *out) {
    if (out && *count) out[0] = { vk_of(object<Surface>(surface)->format), VK_COLOR_SPACE_SRGB_NONLINEAR_KHR };
    *count = 1;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateSwapchainKHR(VkDevice, const VkSwapchainCreateInfoKHR *info,
                                                    const VkAllocationCallbacks *, VkSwapchainKHR *out) {
    Swapchain *s = new Swapchain();
    s->surface = object<Surface>(info->surface);
    s->image.format = format_of(info->imageFormat);
    s->image.info.imageType = VK_IMAGE_TYPE_2D;
    s->image.info.format = info->imageFormat;
    s->image.info.extent = { info->imageExtent.width, info->imageExtent.height, 1 };
    s->image.info.mipLevels = s->image.info.arrayLayers = 1;
    s->image.info.samples = VK_SAMPLE_COUNT_1_BIT;
    WGPUSurfaceConfiguration c = WGPU_SURFACE_CONFIGURATION_INIT;
    c.device = context().device;
    c.format = s->surface->format;
    c.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopyDst;
    c.width = info->imageExtent.width;
    c.height = info->imageExtent.height;
    c.alphaMode = WGPUCompositeAlphaMode_Opaque;
    c.presentMode = WGPUPresentMode_Fifo;
    wgpuSurfaceConfigure(s->surface->surface, &c);
    *out = handle<VkSwapchainKHR>(s);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroySwapchainKHR(VkDevice, VkSwapchainKHR swapchain, const VkAllocationCallbacks *) {
    Swapchain *s = object<Swapchain>(swapchain);
    if (!s) return;
    release_current(s);
    delete s;
}

VKAPI_ATTR VkResult VKAPI_CALL vkGetSwapchainImagesKHR(VkDevice, VkSwapchainKHR swapchain, uint32_t *count, VkImage *out) {
    if (out && *count) out[0] = handle<VkImage>(&object<Swapchain>(swapchain)->image);
    *count = 1;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkAcquireNextImageKHR(VkDevice, VkSwapchainKHR swapchain, uint64_t, VkSemaphore, VkFence,
                                                     uint32_t *index) {
    Swapchain *s = object<Swapchain>(swapchain);
    release_current(s);
    WGPUSurfaceTexture current = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(s->surface->surface, &current);
    if (!current.texture) return VK_ERROR_OUT_OF_DATE_KHR;
    s->image.texture = current.texture;
    *index = 0;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkQueuePresentKHR(VkQueue, const VkPresentInfoKHR *) { return VK_SUCCESS; }
