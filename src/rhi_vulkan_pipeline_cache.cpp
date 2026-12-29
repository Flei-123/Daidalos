#include "rhi_vulkan_pipeline_cache.hpp"

#include "dai_cache_dir.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {

// One file per card and driver: the driver rejects foreign data anyway.
std::string cache_file(const dai_renderer *r) {
    const std::string dir = daicache::user_dir("pipelines");
    if (dir.empty()) return "";
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(r->phys, &props);
    char name[64];
    std::snprintf(name, sizeof(name), "/%04x-%04x-%08x.bin", props.vendorID, props.deviceID, props.driverVersion);
    return dir + name;
}

} // namespace

void vk_pipeline_cache_open(dai_renderer *r) {
    std::vector<char> data;
    const std::string file = cache_file(r);
    if (!file.empty()) {
        std::ifstream in(file, std::ios::binary);
        data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    VkPipelineCacheCreateInfo info{ VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
    info.initialDataSize = data.size();
    info.pInitialData = data.data();
    // without a cache everything still works, only slower
    if (vkCreatePipelineCache(r->dev, &info, nullptr, &r->pipeline_cache) != VK_SUCCESS) r->pipeline_cache = VK_NULL_HANDLE;
}

void vk_pipeline_cache_save(dai_renderer *r) {
    const std::string file = cache_file(r);
    size_t size = 0;
    if (file.empty() || !r->pipeline_cache ||
        vkGetPipelineCacheData(r->dev, r->pipeline_cache, &size, nullptr) != VK_SUCCESS || !size) return;
    std::vector<char> data(size);
    if (vkGetPipelineCacheData(r->dev, r->pipeline_cache, &size, data.data()) != VK_SUCCESS) return;
    std::error_code failed;
    std::filesystem::create_directories(std::filesystem::path(file).parent_path(), failed);
    const std::string half = file + ".part";       // a game killed while writing leaves the old one
    {
        std::ofstream out(half, std::ios::binary | std::ios::trunc);
        if (!out.write(data.data(), (std::streamsize)size)) {
            std::fprintf(stderr, "pipeline cache: cannot write %s\n", half.c_str());
            return;
        }
    }
    std::filesystem::rename(half, file, failed);
    if (failed) std::fprintf(stderr, "pipeline cache: cannot replace %s: %s\n", file.c_str(), failed.message().c_str());
}

void vk_pipeline_cache_destroy(dai_renderer *r) {
    if (!r->pipeline_cache) return;
    vk_pipeline_cache_save(r);
    vkDestroyPipelineCache(r->dev, r->pipeline_cache, nullptr);
    r->pipeline_cache = VK_NULL_HANDLE;
}
