#include "reflect.hpp"

#include <cstdio>
#include <cstring>

namespace daiweb {
namespace {

bool starts(const std::string &s, const char *with) { return s.rfind(with, 0) == 0; }

WGPUTextureViewDimension dimension_of(const std::string &type) {
    if (type.find("cube_array") != std::string::npos) return WGPUTextureViewDimension_CubeArray;
    if (type.find("cube") != std::string::npos) return WGPUTextureViewDimension_Cube;
    if (type.find("2d_array") != std::string::npos) return WGPUTextureViewDimension_2DArray;
    if (type.find("_3d") != std::string::npos) return WGPUTextureViewDimension_3D;
    return WGPUTextureViewDimension_2D;
}

void read_texture(const std::string &type, Declared *d) {
    d->kind = Kind::Texture;
    d->dimension = dimension_of(type);
    d->multisampled = type.find("multisampled") != std::string::npos;
    if (starts(type, "texture_depth")) d->sample = WGPUTextureSampleType_Depth;
    else if (type.find("<u32>") != std::string::npos) d->sample = WGPUTextureSampleType_Uint;
    else if (type.find("<i32>") != std::string::npos) d->sample = WGPUTextureSampleType_Sint;
}

// "var<uniform> name: Type;" or "var name: texture_2d<f32>;"
bool read_variable(const std::string &line, Declared *d) {
    const size_t colon = line.find(": ");
    if (!starts(line, "var") || colon == std::string::npos) return false;
    const std::string type = line.substr(colon + 2);
    const std::string name = line.substr(0, colon);
    if (starts(line, "var<uniform>")) d->kind = Kind::Uniform;
    else if (starts(line, "var<storage")) d->kind = Kind::Storage;
    else if (starts(type, "sampler_comparison")) d->kind = Kind::Comparison;
    else if (starts(type, "sampler")) d->kind = Kind::Sampler;
    else read_texture(type, d);
    // by name, as the type says float: the renderer's depth pictures are all called so
    d->unfiltered = name.find("Depth") != std::string::npos && d->sample != WGPUTextureSampleType_Depth;
    if (d->unfiltered && d->kind == Kind::Texture) d->sample = WGPUTextureSampleType_UnfilterableFloat;
    return true;
}

} // namespace

Reflection reflect(const std::string &wgsl) {
    Reflection found;
    Declared next;
    bool pending = false;
    for (size_t at = 0, end; at < wgsl.size(); at = end + 1) {
        end = wgsl.find('\n', at);
        if (end == std::string::npos) end = wgsl.size();
        const std::string line = wgsl.substr(at, end - at);
        uint32_t a = 0, b = 0, c = 0;
        if (std::sscanf(line.c_str(), "@group(%u) @binding(%u)", &a, &b) == 2) {
            next = Declared();
            next.group = a;
            next.binding = b;
            pending = true;
        } else if (pending) {
            if (read_variable(line, &next)) found.declared.push_back(next);
            pending = false;
        } else if (std::sscanf(line.c_str(), "@id(%u) override", &a) == 1) {
            found.constants.push_back(a);
        } else if (std::sscanf(line.c_str(), "// shared_sampler %u %u %u", &a, &b, &c) == 3) {
            found.shared.push_back({ a, b, c });
        }
    }
    return found;
}

} // namespace daiweb
