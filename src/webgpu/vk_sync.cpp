// Submitting, waiting, fences and queries.
#include "commands.hpp"

using namespace daiweb;

namespace {

// Readbacks of submissions that had no fence; a wait for the queue collects them.
std::vector<Readback> unfenced;

void hand_over(const CommandBuffer &cb) {
    const WGPUQueue queue = context().queue;
    for (const Buffer *b : cb.whole_uploads) wgpuQueueWriteBuffer(queue, b->gpu, 0, b->host(), (size_t)b->size);
    for (const auto &u : cb.range_uploads)
        wgpuQueueWriteBuffer(queue, u.first->gpu, u.second.first, u.first->host() + u.second.first,
                             (size_t)((u.second.second + 3) & ~3ull));
    for (const auto &p : cb.pushed) wgpuQueueWriteBuffer(queue, push_ring(), p.first, p.second.data(), p.second.size());
}

void mapped(WGPUMapAsyncStatus status, WGPUStringView message, void *, void *) {
    if (status != WGPUMapAsyncStatus_Success) report("a picture did not come back", text_of(message));
}

void start_reading(Readback *r) {
    WGPUBufferMapCallbackInfo answer = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    answer.mode = WGPUCallbackMode_WaitAnyOnly;
    answer.callback = mapped;
    r->mapped = wgpuBufferMapAsync(r->staging, WGPUMapMode_Read, 0, (size_t)r->bytes, answer);
}

void collect(std::vector<Readback> *all) {
    for (Readback &r : *all) {
        wait(r.mapped);
        const uint8_t *from = static_cast<const uint8_t *>(wgpuBufferGetConstMappedRange(r.staging, 0, (size_t)r.bytes));
        for (uint32_t row = 0; from && row < r.rows; ++row)
            std::memcpy(r.to + (size_t)row * r.row, from + (size_t)row * r.padded_row, r.row);
        wgpuBufferUnmap(r.staging);
        wgpuBufferRelease(r.staging);
    }
    all->clear();
}

void work_done(WGPUQueueWorkDoneStatus, WGPUStringView, void *, void *) {}

} // namespace

VKAPI_ATTR VkResult VKAPI_CALL vkQueueSubmit(VkQueue, uint32_t count, const VkSubmitInfo *submits, VkFence fence) {
    Fence *f = object<Fence>(fence);
    std::vector<Readback> &waiting = f ? f->readbacks : unfenced;
    for (uint32_t s = 0; s < count; ++s) {
        for (uint32_t i = 0; i < submits[s].commandBufferCount; ++i) {
            CommandBuffer *cb = commands(submits[s].pCommandBuffers[i]);
            if (!cb->finished) return VK_ERROR_UNKNOWN;
            hand_over(*cb);
            wgpuQueueSubmit(context().queue, 1, &cb->finished);
            wgpuCommandBufferRelease(cb->finished);
            cb->finished = nullptr;
            for (Readback &r : cb->readbacks) {
                start_reading(&r);
                waiting.push_back(r);
            }
            cb->readbacks.clear();      // the fence owns them now
        }
    }
    if (f) f->signaled = true;
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkQueueWaitIdle(VkQueue) {
    WGPUQueueWorkDoneCallbackInfo answer = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
    answer.mode = WGPUCallbackMode_WaitAnyOnly;
    answer.callback = work_done;
    wait(wgpuQueueOnSubmittedWorkDone(context().queue, answer));
    collect(&unfenced);
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkDeviceWaitIdle(VkDevice) { return vkQueueWaitIdle(VK_NULL_HANDLE); }

VKAPI_ATTR VkResult VKAPI_CALL vkCreateFence(VkDevice, const VkFenceCreateInfo *info, const VkAllocationCallbacks *, VkFence *out) {
    Fence *f = new Fence();
    f->signaled = (info->flags & VK_FENCE_CREATE_SIGNALED_BIT) != 0;
    *out = handle<VkFence>(f);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyFence(VkDevice, VkFence fence, const VkAllocationCallbacks *) {
    Fence *f = object<Fence>(fence);
    if (f) collect(&f->readbacks);
    delete f;
}

VKAPI_ATTR VkResult VKAPI_CALL vkResetFences(VkDevice, uint32_t count, const VkFence *fences) {
    for (uint32_t i = 0; i < count; ++i) object<Fence>(fences[i])->signaled = false;
    return VK_SUCCESS;
}

// The browser orders submissions itself; only what comes back to the CPU needs a wait.
VKAPI_ATTR VkResult VKAPI_CALL vkWaitForFences(VkDevice, uint32_t count, const VkFence *fences, VkBool32, uint64_t) {
    for (uint32_t i = 0; i < count; ++i) collect(&object<Fence>(fences[i])->readbacks);
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateSemaphore(VkDevice, const VkSemaphoreCreateInfo *, const VkAllocationCallbacks *,
                                                 VkSemaphore *out) {
    *out = VK_NULL_HANDLE;
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroySemaphore(VkDevice, VkSemaphore, const VkAllocationCallbacks *) {}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateQueryPool(VkDevice, const VkQueryPoolCreateInfo *info, const VkAllocationCallbacks *,
                                                 VkQueryPool *out) {
    QueryPool *q = new QueryPool();
    q->type = info->queryType;
    q->count = info->queryCount;
    *out = handle<VkQueryPool>(q);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyQueryPool(VkDevice, VkQueryPool pool, const VkAllocationCallbacks *) {
    delete object<QueryPool>(pool);
}

// Not measured yet: whatever is asked about counts as seen, so nothing is skipped by mistake.
VKAPI_ATTR VkResult VKAPI_CALL vkGetQueryPoolResults(VkDevice, VkQueryPool pool, uint32_t, uint32_t count, size_t size,
                                                     void *data, VkDeviceSize stride, VkQueryResultFlags) {
    if (object<QueryPool>(pool)->type != VK_QUERY_TYPE_OCCLUSION) return VK_NOT_READY;
    for (uint32_t i = 0; i < count && i * stride + sizeof(uint32_t) <= size; ++i)
        *reinterpret_cast<uint32_t *>(static_cast<char *>(data) + i * stride) = 1;
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkCmdResetQueryPool(VkCommandBuffer, VkQueryPool, uint32_t, uint32_t) {}
VKAPI_ATTR void VKAPI_CALL vkCmdBeginQuery(VkCommandBuffer, VkQueryPool, uint32_t, VkQueryControlFlags) {}
VKAPI_ATTR void VKAPI_CALL vkCmdEndQuery(VkCommandBuffer, VkQueryPool, uint32_t) {}
VKAPI_ATTR void VKAPI_CALL vkCmdWriteTimestamp2(VkCommandBuffer, VkPipelineStageFlags2, VkQueryPool, uint32_t) {}
