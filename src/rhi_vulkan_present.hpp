// Showing finished frames in a window: the swapchain and the copy into it. The
// same for every platform; the rhi_vulkan_window_* files only make the surface.
#ifndef DAI_RHI_VULKAN_PRESENT_HPP
#define DAI_RHI_VULKAN_PRESENT_HPP

#include "rhi_vulkan.hpp"

struct Presenter {
    dai_renderer *r = nullptr;
    uint32_t width = 0, height = 0;     // of the window, in pixels

    // Which part of the frame this window shows; 0 width or height means all of
    // it. Panels torn off the editor each show a strip of the same frame.
    int src_x = 0, src_y = 0, src_w = 0, src_h = 0;

    VkSurfaceKHR vk_surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    // Of its images. The window changes its size on its own, up to a whole frame
    // earlier, and a copy past the edge of an image can lose the device.
    VkExtent2D extent{};
    std::vector<VkImage> images;
    // One per swapchain image: the display may still wait for the semaphore of
    // the picture it shows when the next one is ready.
    std::vector<VkSemaphore> blitted;

    // One per frame in flight, for the same reason as FrameSlot.
    struct Blit {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkSemaphore acquired = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        bool pending = false;
    } blits[FRAMES_IN_FLIGHT];
    uint32_t blit = 0;
};

// MINIMISED: the window has no pixels, so there is no swapchain to make yet.
enum class Swapchain { READY, MINIMISED, FAILED };

// Takes over a `vk_surface` that was just made. Returns null, or what failed.
const char *vk_presenter_open(Presenter *p);
// After the window changed its size.
Swapchain vk_presenter_rebuild(Presenter *p);
// Queues the last frame for display and waits until the one before it is out.
// DAI_OK without showing anything while the window is minimised.
dai_result vk_present(Presenter *p);
// Frees everything, the surface as well.
void vk_presenter_close(Presenter *p);

#endif
