// The driver's compiled pipelines, kept on disk so a second start builds them in no time.
#ifndef DAI_RHI_VULKAN_PIPELINE_CACHE_HPP
#define DAI_RHI_VULKAN_PIPELINE_CACHE_HPP

#include "rhi_vulkan.hpp"

void vk_pipeline_cache_open(dai_renderer *r);       // empty when there is no file yet
void vk_pipeline_cache_save(dai_renderer *r);
void vk_pipeline_cache_destroy(dai_renderer *r);    // saves first

#endif
