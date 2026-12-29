// The swapchain of a window against a stand-in for the driver: a minimised window
// and a failed rebuild cannot be provoked on a headless X server.
//
//   ./build/test_present_swapchain

#include "rhi_vulkan_present.hpp"

#include <cstdint>
#include <cstdio>
#include <set>

namespace {

struct FakeDriver {
    VkExtent2D window{ 640, 400 };
    bool refuse_swapchain = false;
    bool refuse_semaphore = false;
    std::set<uint64_t> swapchains, semaphores, retired;
    uint64_t next = 1;
    int presented = 0;
    int misuse = 0;             // calls the specification forbids
} g_fake;

template <class Handle> Handle handle(uint64_t id) { return (Handle)(uintptr_t)id; }
template <class Handle> uint64_t id_of(Handle h) { return (uint64_t)(uintptr_t)h; }

bool usable(VkSwapchainKHR s) { return g_fake.swapchains.count(id_of(s)) && !g_fake.retired.count(id_of(s)); }

int g_fail = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_fail; std::printf("  FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

} // namespace

extern "C" {

VkResult vkGetPhysicalDeviceSurfaceSupportKHR(VkPhysicalDevice, uint32_t, VkSurfaceKHR, VkBool32 *out) {
    *out = VK_TRUE;
    return VK_SUCCESS;
}
VkResult vkGetPhysicalDeviceSurfaceCapabilitiesKHR(VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR *out) {
    *out = VkSurfaceCapabilitiesKHR{};
    out->currentExtent = g_fake.window;
    out->minImageCount = 2;
    return VK_SUCCESS;
}
VkResult vkGetPhysicalDeviceSurfaceFormatsKHR(VkPhysicalDevice, VkSurfaceKHR, uint32_t *n, VkSurfaceFormatKHR *) {
    *n = 0;
    return VK_SUCCESS;
}
VkResult vkCreateSwapchainKHR(VkDevice, const VkSwapchainCreateInfoKHR *info, const VkAllocationCallbacks *,
                              VkSwapchainKHR *out) {
    if (info->oldSwapchain) {
        if (!usable(info->oldSwapchain)) ++g_fake.misuse;
        g_fake.retired.insert(id_of(info->oldSwapchain));
    }
    if (g_fake.refuse_swapchain) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    g_fake.swapchains.insert(g_fake.next);
    *out = handle<VkSwapchainKHR>(g_fake.next++);
    return VK_SUCCESS;
}
void vkDestroySwapchainKHR(VkDevice, VkSwapchainKHR s, const VkAllocationCallbacks *) {
    g_fake.swapchains.erase(id_of(s));
}
VkResult vkGetSwapchainImagesKHR(VkDevice, VkSwapchainKHR, uint32_t *n, VkImage *) {
    *n = 3;
    return VK_SUCCESS;
}
VkResult vkCreateSemaphore(VkDevice, const VkSemaphoreCreateInfo *, const VkAllocationCallbacks *, VkSemaphore *out) {
    if (g_fake.refuse_semaphore) return VK_ERROR_OUT_OF_HOST_MEMORY;
    g_fake.semaphores.insert(g_fake.next);
    *out = handle<VkSemaphore>(g_fake.next++);
    return VK_SUCCESS;
}
void vkDestroySemaphore(VkDevice, VkSemaphore s, const VkAllocationCallbacks *) {
    g_fake.semaphores.erase(id_of(s));
}
VkResult vkAcquireNextImageKHR(VkDevice, VkSwapchainKHR s, uint64_t, VkSemaphore, VkFence, uint32_t *index) {
    if (!usable(s)) ++g_fake.misuse;
    *index = 0;
    return g_fake.window.width ? VK_SUCCESS : VK_ERROR_OUT_OF_DATE_KHR;
}
VkResult vkQueuePresentKHR(VkQueue, const VkPresentInfoKHR *) {
    ++g_fake.presented;
    return VK_SUCCESS;
}
VkResult vkDeviceWaitIdle(VkDevice) { return VK_SUCCESS; }
VkResult vkAllocateCommandBuffers(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *out) {
    *out = handle<VkCommandBuffer>(g_fake.next++);
    return VK_SUCCESS;
}
void vkFreeCommandBuffers(VkDevice, VkCommandPool, uint32_t, const VkCommandBuffer *) {}
VkResult vkResetCommandBuffer(VkCommandBuffer, VkCommandBufferResetFlags) { return VK_SUCCESS; }
VkResult vkBeginCommandBuffer(VkCommandBuffer, const VkCommandBufferBeginInfo *) { return VK_SUCCESS; }
VkResult vkEndCommandBuffer(VkCommandBuffer) { return VK_SUCCESS; }
void vkCmdBlitImage(VkCommandBuffer, VkImage, VkImageLayout, VkImage, VkImageLayout, uint32_t,
                    const VkImageBlit *, VkFilter) {}
VkResult vkCreateFence(VkDevice, const VkFenceCreateInfo *, const VkAllocationCallbacks *, VkFence *out) {
    *out = handle<VkFence>(g_fake.next++);
    return VK_SUCCESS;
}
void vkDestroyFence(VkDevice, VkFence, const VkAllocationCallbacks *) {}
VkResult vkResetFences(VkDevice, uint32_t, const VkFence *) { return VK_SUCCESS; }
VkResult vkWaitForFences(VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t) { return VK_SUCCESS; }
VkResult vkQueueSubmit(VkQueue, uint32_t, const VkSubmitInfo *, VkFence) { return VK_SUCCESS; }
void vkDestroySurfaceKHR(VkInstance, VkSurfaceKHR, const VkAllocationCallbacks *) {}

} // extern "C"

void vk_barrier(VkCommandBuffer, VkImage, VkImageAspectFlags, VkImageLayout, VkImageLayout,
                VkPipelineStageFlags2, VkAccessFlags2, VkPipelineStageFlags2, VkAccessFlags2, uint32_t) {}
void vk_trace_mark(const dai_renderer *, VkCommandBuffer, const char *) {}
bool vk_accepted(dai_renderer *, VkResult result) { return result == VK_SUCCESS; }
VkImage vk_present_image(dai_renderer *) { return VK_NULL_HANDLE; }

namespace {

void test_opened_minimised(dai_renderer *r) {
    g_fake = FakeDriver();
    g_fake.window = { 0, 0 };
    Presenter p;
    p.r = r;
    CHECK(vk_presenter_open(&p) == nullptr);
    CHECK(vk_present(&p) == DAI_OK);
    CHECK(g_fake.presented == 0);
    g_fake.window = { 640, 400 };
    CHECK(vk_present(&p) == DAI_OK);
    CHECK(g_fake.presented == 1 && p.width == 640);
    g_fake.window = { 0, 0 };       // and minimised again, with a swapchain in hand
    CHECK(vk_present(&p) == DAI_OK);
    vk_presenter_close(&p);
    CHECK(g_fake.swapchains.empty() && g_fake.semaphores.empty() && !g_fake.misuse);
}

// `refuse` makes one call of a rebuild fail.
void test_failed_rebuild(dai_renderer *r, bool FakeDriver::*refuse) {
    g_fake = FakeDriver();
    Presenter p;
    p.r = r;
    CHECK(vk_presenter_open(&p) == nullptr);
    g_fake.*refuse = true;
    CHECK(vk_presenter_rebuild(&p) == Swapchain::FAILED);
    CHECK(vk_present(&p) == DAI_ERR_STATE);
    g_fake.*refuse = false;
    CHECK(vk_present(&p) == DAI_OK);
    CHECK(p.blitted.size() == p.images.size());
    vk_presenter_close(&p);
    CHECK(g_fake.swapchains.empty() && g_fake.semaphores.empty() && !g_fake.misuse);
}

} // namespace

int main() {
    dai_renderer *r = new dai_renderer();   // never deleted: its teardown needs the whole renderer
    r->dev = handle<VkDevice>(1);
    r->have_frame = true;
    r->width = 640;
    r->height = 400;
    test_opened_minimised(r);
    test_failed_rebuild(r, &FakeDriver::refuse_swapchain);
    test_failed_rebuild(r, &FakeDriver::refuse_semaphore);
    std::printf("%d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
