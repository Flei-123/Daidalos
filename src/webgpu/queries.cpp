// Query pools. Timestamps are real; occlusion is not measured yet.
#include "commands.hpp"

using namespace daiweb;

namespace daiweb {

void resolve_timestamps(CommandBuffer &cb) {
    for (QueryPool *q : cb.timed) {
        const uint64_t bytes = (uint64_t)q->count * sizeof(uint64_t);
        Readback back;
        WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
        d.size = bytes;
        d.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
        back.staging = wgpuDeviceCreateBuffer(context().device, &d);
        back.bytes = bytes;
        back.row = back.padded_row = (uint32_t)bytes;
        back.rows = 1;
        back.to = reinterpret_cast<uint8_t *>(q->times.data());
        wgpuCommandEncoderResolveQuerySet(cb.encoder, q->set, 0, q->count, q->resolved, 0);
        wgpuCommandEncoderCopyBufferToBuffer(cb.encoder, q->resolved, 0, back.staging, 0, bytes);
        cb.readbacks.push_back(back);
    }
    cb.timed.clear();
}

} // namespace daiweb

VKAPI_ATTR VkResult VKAPI_CALL vkCreateQueryPool(VkDevice, const VkQueryPoolCreateInfo *info, const VkAllocationCallbacks *,
                                                 VkQueryPool *out) {
    QueryPool *q = new QueryPool();
    q->type = info->queryType;
    q->count = info->queryCount;
    if (q->type == VK_QUERY_TYPE_TIMESTAMP) {
        WGPUQuerySetDescriptor s = WGPU_QUERY_SET_DESCRIPTOR_INIT;
        s.type = WGPUQueryType_Timestamp;
        s.count = q->count + 1;         // the spare one, see vkCmdWriteTimestamp2
        q->set = wgpuDeviceCreateQuerySet(context().device, &s);
        WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
        d.size = (uint64_t)q->count * sizeof(uint64_t);
        d.usage = WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc;
        q->resolved = wgpuDeviceCreateBuffer(context().device, &d);
        q->times.assign(q->count, 0);
        q->stamped.assign(q->count, false);
    }
    *out = handle<VkQueryPool>(q);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyQueryPool(VkDevice, VkQueryPool pool, const VkAllocationCallbacks *) {
    QueryPool *q = object<QueryPool>(pool);
    if (!q) return;
    if (q->set) wgpuQuerySetRelease(q->set);
    if (q->resolved) wgpuBufferRelease(q->resolved);
    delete q;
}

VKAPI_ATTR void VKAPI_CALL vkCmdResetQueryPool(VkCommandBuffer, VkQueryPool pool, uint32_t first, uint32_t count) {
    QueryPool *q = object<QueryPool>(pool);
    for (uint32_t i = first; i < first + count && i < q->stamped.size(); ++i) q->stamped[i] = false;
}

VKAPI_ATTR void VKAPI_CALL vkCmdWriteTimestamp2(VkCommandBuffer buffer, VkPipelineStageFlags2, VkQueryPool pool, uint32_t query) {
    CommandBuffer &cb = *commands(buffer);
    QueryPool *q = object<QueryPool>(pool);
    if (cb.pass || !q->set) return;
    WGPUPassTimestampWrites writes = WGPU_PASS_TIMESTAMP_WRITES_INIT;
    writes.querySet = q->set;
    writes.beginningOfPassWriteIndex = query;
    // emdawnwebgpu hands "no end index" on as a number out of range, so the end goes to the spare
    writes.endOfPassWriteIndex = q->count;
    WGPUComputePassDescriptor d = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
    d.timestampWrites = &writes;
    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(cb.encoder, &d);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);
    q->stamped[query] = true;
    cb.timed.insert(q);
}

VKAPI_ATTR VkResult VKAPI_CALL vkGetQueryPoolResults(VkDevice, VkQueryPool pool, uint32_t first, uint32_t count, size_t size,
                                                     void *data, VkDeviceSize stride, VkQueryResultFlags flags) {
    const QueryPool *q = object<QueryPool>(pool);
    const bool wide = (flags & VK_QUERY_RESULT_64_BIT) != 0;
    uint64_t last = 0;
    for (uint32_t i = 0; i < count && i * stride + (wide ? 8 : 4) <= size; ++i) {
        uint64_t value = 1;                 // occlusion: whatever is asked about counts as seen
        if (q->set) {
            // a mark that could not be stamped ends where the one before did
            if (q->stamped[first + i]) last = q->times[first + i];
            value = last;
        }
        char *to = static_cast<char *>(data) + i * stride;
        if (wide) std::memcpy(to, &value, 8);
        else { const uint32_t narrow = (uint32_t)value; std::memcpy(to, &narrow, 4); }
    }
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkCmdBeginQuery(VkCommandBuffer, VkQueryPool, uint32_t, VkQueryControlFlags) {}
VKAPI_ATTR void VKAPI_CALL vkCmdEndQuery(VkCommandBuffer, VkQueryPool, uint32_t) {}
