#include "context.hpp"

#include <vector>

namespace daiweb {

Context &context() {
    static Context c;
    return c;
}

std::string text_of(WGPUStringView s) {
    if (!s.data) return std::string();
    return s.length == WGPU_STRLEN ? std::string(s.data) : std::string(s.data, s.length);
}

void report(const char *what, const std::string &detail) {
    ++context().errors;
    std::fprintf(stderr, "webgpu: %s%s%s\n", what, detail.empty() ? "" : ": ", detail.c_str());
}

void wait(WGPUFuture future) {
    WGPUFutureWaitInfo info = WGPU_FUTURE_WAIT_INFO_INIT;
    info.future = future;
    if (wgpuInstanceWaitAny(context().instance, 1, &info, UINT64_MAX) != WGPUWaitStatus_Success)
        report("waiting for the browser failed");
}

namespace {

void adapter_arrived(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message, void *, void *) {
    if (status == WGPURequestAdapterStatus_Success) context().adapter = adapter;
    else report("no adapter", text_of(message));
}

void device_arrived(WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView message, void *, void *) {
    if (status == WGPURequestDeviceStatus_Success) context().device = device;
    else report("no device", text_of(message));
}

void uncaptured(const WGPUDevice *, WGPUErrorType, WGPUStringView message, void *, void *) {
    report("error", text_of(message));
}

void read_adapter() {
    Context &c = context();
    wgpuAdapterGetLimits(c.adapter, &c.limits);
    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    if (wgpuAdapterGetInfo(c.adapter, &info) != WGPUStatus_Success) return;
    c.type = info.adapterType;
    c.name = text_of(info.device);
    if (c.name.empty()) c.name = text_of(info.vendor) + " " + text_of(info.architecture);
    wgpuAdapterInfoFreeMembers(info);
}

} // namespace

bool adapter_open() {
    Context &c = context();
    if (c.adapter) return true;
    const WGPUInstanceFeatureName timed = WGPUInstanceFeatureName_TimedWaitAny;
    WGPUInstanceDescriptor instance = WGPU_INSTANCE_DESCRIPTOR_INIT;
    instance.requiredFeatureCount = 1;
    instance.requiredFeatures = &timed;
    c.instance = wgpuCreateInstance(&instance);
    if (!c.instance) return false;
    WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    options.powerPreference = WGPUPowerPreference_HighPerformance;
    WGPURequestAdapterCallbackInfo answer = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    answer.mode = WGPUCallbackMode_WaitAnyOnly;
    answer.callback = adapter_arrived;
    wait(wgpuInstanceRequestAdapter(c.instance, &options, answer));
    if (c.adapter) read_adapter();
    return c.adapter != nullptr;
}

bool has_feature(WGPUFeatureName feature) {
    return context().adapter && wgpuAdapterHasFeature(context().adapter, feature);
}

bool device_open() {
    Context &c = context();
    if (c.device) return true;
    std::vector<WGPUFeatureName> features;
    for (WGPUFeatureName f : { WGPUFeatureName_DepthClipControl, WGPUFeatureName_TextureCompressionBC,
                               WGPUFeatureName_RG11B10UfloatRenderable, WGPUFeatureName_Float32Filterable,
                               WGPUFeatureName_Float32Blendable, WGPUFeatureName_DualSourceBlending,
                               WGPUFeatureName_TimestampQuery })
        if (has_feature(f)) features.push_back(f);
    WGPUDeviceDescriptor device = WGPU_DEVICE_DESCRIPTOR_INIT;
    device.requiredFeatureCount = features.size();
    device.requiredFeatures = features.data();
    device.requiredLimits = &c.limits;
    device.uncapturedErrorCallbackInfo.callback = uncaptured;
    WGPURequestDeviceCallbackInfo answer = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    answer.mode = WGPUCallbackMode_WaitAnyOnly;
    answer.callback = device_arrived;
    wait(wgpuAdapterRequestDevice(c.adapter, &device, answer));
    if (!c.device) return false;
    c.queue = wgpuDeviceGetQueue(c.device);
    return true;
}

} // namespace daiweb
