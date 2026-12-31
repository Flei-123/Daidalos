// The one WebGPU device behind the Vulkan subset, and the way to wait for its answers.
#ifndef DAI_WEBGPU_CONTEXT_HPP
#define DAI_WEBGPU_CONTEXT_HPP

#include <webgpu/webgpu.h>
#include <cstdint>
#include <cstdio>
#include <string>

namespace daiweb {

struct Context {
    WGPUInstance instance = nullptr;
    WGPUAdapter adapter = nullptr;
    WGPUDevice device = nullptr;
    WGPUQueue queue = nullptr;
    WGPULimits limits = WGPU_LIMITS_INIT;       // what the adapter offers, all of it is asked for
    WGPUAdapterType type = WGPUAdapterType_Unknown;
    std::string name;
    uint32_t errors = 0;                        // validation errors so far, read by the gates
};

Context &context();

bool adapter_open();
bool device_open();
bool has_feature(WGPUFeatureName feature);

// Suspends the wasm stack (JSPI) until the browser has settled the future.
void wait(WGPUFuture future);

inline WGPUStringView text(const char *s) { return { s, WGPU_STRLEN }; }
std::string text_of(WGPUStringView s);

// Every refusal of this layer goes through here, so none of them is silent.
void report(const char *what, const std::string &detail = std::string());

} // namespace daiweb

#endif
