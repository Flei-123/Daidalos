// What a translated shader declares. Pipeline layouts come from this and not from the
// Vulkan set layouts, which also name what a shader never reads.
#ifndef DAI_WEBGPU_REFLECT_HPP
#define DAI_WEBGPU_REFLECT_HPP

#include <webgpu/webgpu.h>
#include <string>
#include <vector>

namespace daiweb {

enum class Kind { Uniform, Storage, Texture, Sampler, Comparison };

struct Declared {
    uint32_t group = 0, binding = 0;
    Kind kind = Kind::Uniform;
    WGPUTextureViewDimension dimension = WGPUTextureViewDimension_2D;
    WGPUTextureSampleType sample = WGPUTextureSampleType_Float;
    bool multisampled = false;
    // Reads depth through a float texture: WebGPU forbids filtering there.
    bool unfiltered = false;
};

// `lender` also serves the descriptor at `borrower`, see tools/web/shaders/shared_samplers.py.
struct SharedSampler {
    uint32_t group, borrower, lender;
};

struct Reflection {
    std::vector<Declared> declared;
    std::vector<SharedSampler> shared;
    std::vector<uint32_t> constants;    // ids of the overrides a pipeline may set
};

Reflection reflect(const std::string &wgsl);

} // namespace daiweb

#endif
