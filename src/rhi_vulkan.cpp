// Daidalos - Vulkan 1.3 backend: device creation and teardown.
//
// Dynamic rendering (core in 1.3): no VkRenderPass, no VkFramebuffer anywhere.
// Renders offscreen into an image that can be read back, so the renderer is
// testable without a display - here through Mesa lavapipe, on a real GPU the
// exact same code path.

#include "rhi_vulkan_pipeline_cache.hpp"
#include "rhi_vulkan_reflection_probes.hpp"
#include "rhi_vulkan_particles.hpp"
#include "rhi_vulkan_resolution.hpp"
#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_glass.hpp"
#include "rhi_vulkan_decals.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_gather.hpp"
#include "rhi_vulkan_ray_units.hpp"
#include "rhi_vulkan_readback.hpp"
#include "rhi_vulkan_scatter.hpp"
#include "rhi_vulkan_side_view.hpp"
#include "rhi_vulkan_terrain.hpp"
#include "rhi_vulkan_water.hpp"
#include "rhi_vulkan_underwater.hpp"
#include "dai_meshgen.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

// ---------------------------------------------------------------- API

extern "C" {

dai_renderer *dai_render_create(const dai_render_desc *desc, char *err, size_t err_len) {
    auto fail = [&](const char *m) -> dai_renderer * {
        if (err && err_len) std::snprintf(err, err_len, "%s", m);
        return nullptr;
    };
    dai_renderer *r = new dai_renderer();
    if (desc) {
        if (desc->width)  r->width  = r->shown.width  = desc->width;
        if (desc->height) r->height = r->shown.height = desc->height;
        if (desc->shadow_size > 0) r->shadow_size = (uint32_t)desc->shadow_size;
        if (desc->shadow_size < 0) r->shadows = false;
        if (desc->msaa == 1) r->msaa = VK_SAMPLE_COUNT_1_BIT;
        else if (desc->msaa == 2) r->msaa = VK_SAMPLE_COUNT_2_BIT;
        else if (desc->msaa == 8) r->msaa = VK_SAMPLE_COUNT_8_BIT;
    }

    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
    app.pApplicationName = "daidalos";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ici.pApplicationInfo = &app;

    // Surface extensions are requested whenever the loader has them: headless
    // rendering does not need them, but asking costs nothing and a window
    // cannot be opened later if the instance was built without them.
    uint32_t ext_n = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &ext_n, nullptr);
    std::vector<VkExtensionProperties> exts(ext_n);
    vkEnumerateInstanceExtensionProperties(nullptr, &ext_n, exts.data());
    auto have_ext = [&](const char *name) {
        for (const auto &e : exts) if (!std::strcmp(e.extensionName, name)) return true;
        return false;
    };
    // Ask for every platform surface the loader knows about. Which window
    // backend is actually linked is a build choice; the instance simply has to
    // be capable of whichever one it is.
    std::vector<const char *> want;
    if (have_ext("VK_KHR_surface")) {
        bool any = false;
        want.push_back("VK_KHR_surface");
        if (have_ext("VK_KHR_xlib_surface")) { want.push_back("VK_KHR_xlib_surface"); any = true; }
        if (have_ext("VK_KHR_wayland_surface")) { want.push_back("VK_KHR_wayland_surface"); any = true; }
        if (have_ext("VK_KHR_win32_surface")) { want.push_back("VK_KHR_win32_surface"); any = true; }
        if (any) r->has_surface_ext = true;
        else want.clear();
    }
    ici.enabledExtensionCount = (uint32_t)want.size();
    ici.ppEnabledExtensionNames = want.empty() ? nullptr : want.data();

    const char *layers[] = { "VK_LAYER_KHRONOS_validation" };
    if (desc && desc->validation) { ici.enabledLayerCount = 1; ici.ppEnabledLayerNames = layers; }
    if (vkCreateInstance(&ici, nullptr, &r->instance) != VK_SUCCESS) {
        ici.enabledLayerCount = 0;
        if (vkCreateInstance(&ici, nullptr, &r->instance) != VK_SUCCESS)
            { delete r; return fail("vkCreateInstance failed (no Vulkan 1.3 loader/driver?)"); }
    }

    uint32_t n = 0; vkEnumeratePhysicalDevices(r->instance, &n, nullptr);
    if (n == 0) { dai_render_destroy(r); return fail("no Vulkan device found"); }
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(r->instance, &n, devs.data());
    r->phys = devs[0];
    for (VkPhysicalDevice d : devs) {
        VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(d, &p);
        if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { r->phys = d; break; }
    }
    VkPhysicalDeviceProperties props; vkGetPhysicalDeviceProperties(r->phys, &props);
    r->discrete = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
    std::snprintf(r->device_name, sizeof(r->device_name), "%s (Vulkan %u.%u.%u)",
        props.deviceName, VK_API_VERSION_MAJOR(props.apiVersion),
        VK_API_VERSION_MINOR(props.apiVersion), VK_API_VERSION_PATCH(props.apiVersion));

    // clamp MSAA to what the device can actually do for both attachments
    VkSampleCountFlags sup = props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts;
    while (r->msaa != VK_SAMPLE_COUNT_1_BIT && !(sup & r->msaa))
        r->msaa = (VkSampleCountFlagBits)(r->msaa >> 1);
    r->samples = r->msaa;

    uint32_t qn = 0; vkGetPhysicalDeviceQueueFamilyProperties(r->phys, &qn, nullptr);
    std::vector<VkQueueFamilyProperties> qs(qn);
    vkGetPhysicalDeviceQueueFamilyProperties(r->phys, &qn, qs.data());
    bool found = false;
    for (uint32_t i = 0; i < qn; ++i)
        if (qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { r->qfam = i; found = true; break; }
    if (!found) { dai_render_destroy(r); return fail("no graphics queue family"); }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    qci.queueFamilyIndex = r->qfam; qci.queueCount = 1; qci.pQueuePriorities = &prio;
    VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    f13.dynamicRendering = VK_TRUE; f13.synchronization2 = VK_TRUE;
    VkPhysicalDeviceFeatures2 f2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    f2.pNext = &f13;
    f2.features.depthClamp = VK_TRUE;
    f2.features.imageCubeArray = VK_TRUE;       // reflection probes
    f2.features.dualSrcBlend = VK_TRUE;         // glass dims each colour by a share of its own
    VkPhysicalDeviceFeatures has{};
    vkGetPhysicalDeviceFeatures(r->phys, &has);
    f2.features.textureCompressionBC = has.textureCompressionBC;
    // Software rasterizers walk the stretched footprint texel by texel; lavapipe
    // can stay in that loop for good and the frame never ends.
    const bool anisotropy = has.samplerAnisotropy && props.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU;
    f2.features.samplerAnisotropy = anisotropy;
    r->block_compression = has.textureCompressionBC == VK_TRUE;
    uint32_t dext_n = 0;
    vkEnumerateDeviceExtensionProperties(r->phys, nullptr, &dext_n, nullptr);
    std::vector<VkExtensionProperties> dexts(dext_n);
    vkEnumerateDeviceExtensionProperties(r->phys, nullptr, &dext_n, dexts.data());
    std::vector<const char *> dwant;
    for (const auto &e : dexts)
        if (!std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            dwant.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            r->has_swapchain_ext = true;
        }
    if (const char *trace = vk_trace_extension(dexts)) dwant.push_back(trace);
    RayUnitsFeatures ray_features;
    const bool ray_units = vk_ray_units_ask(r->phys, dexts, &dwant, &ray_features);
    if (ray_units) f13.pNext = &ray_features.addresses;

    VkDeviceCreateInfo dci{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    dci.pNext = &f2; dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = (uint32_t)dwant.size();
    dci.ppEnabledExtensionNames = dwant.empty() ? nullptr : dwant.data();
    if (vkCreateDevice(r->phys, &dci, nullptr, &r->dev) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("vkCreateDevice failed (dynamicRendering/sync2 missing?)"); }
    vkGetDeviceQueue(r->dev, r->qfam, 0, &r->queue);
    vk_pipeline_cache_open(r);
    vk_trace_init(r);
    if (ray_units) vk_ray_units_init(r);

    VkCommandPoolCreateInfo pci{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = r->qfam;
    if (vkCreateCommandPool(r->dev, &pci, nullptr, &r->pool) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("vkCreateCommandPool failed"); }
    vk_timing_init(r, qs[r->qfam].timestampValidBits, props.limits.timestampPeriod);

    // ---- targets
    r->hdr_format = desc && desc->fine_light ? VK_FORMAT_R16G16B16A16_SFLOAT : vk_pick_hdr_format(r->phys);
    r->sum_format = vk_pick_sum_format(r->phys);
    if (!vk_targets_create(r)) { dai_render_destroy(r); return fail("frame targets could not be created"); }

    if (!r->shadows) r->cascades = 1;
    if (!vk_shadow_maps_create(r, r->shadows ? r->shadow_size : 1, r->cascades, &r->sun_maps))
        { dai_render_destroy(r); return fail("shadow maps failed"); }

    VkSamplerCreateInfo sci{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.compareEnable = VK_TRUE; sci.compareOp = DAI_DEPTH_NEARER_OR_EQUAL;
    if (vkCreateSampler(r->dev, &sci, nullptr, &r->shadow_sampler) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("shadow sampler failed"); }
    sci.compareEnable = VK_FALSE;
    sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
    if (vkCreateSampler(r->dev, &sci, nullptr, &r->depth_sampler) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("depth sampler failed"); }

    // ---- descriptors
    VkDescriptorSetLayoutBinding lb[23]{};
    lb[0].binding = 0; lb[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; lb[0].descriptorCount = 1;
    lb[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[1].binding = 1; lb[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lb[1].descriptorCount = 1;
    lb[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[2].binding = 2; lb[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lb[2].descriptorCount = 1;
    lb[2].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    lb[3].binding = 3; lb[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lb[3].descriptorCount = 1;
    lb[3].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[4] = lb[1];
    lb[4].binding = 4;      // spot shadow maps
    // 5..8: light map, its directions, probes, its rectangles (rhi_vulkan_baked_light.cpp)
    for (uint32_t b = 5; b < 8; ++b) { lb[b] = lb[1]; lb[b].binding = b; }
    lb[7].descriptorCount = 4;      // the fourth is what the live grid knows of walls
    lb[8] = lb[2];
    lb[8].binding = 8;
    lb[8].stageFlags |= VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[9] = lb[1];
    lb[9].binding = 9;      // reflection probes and their boxes
    lb[10] = lb[3];
    lb[10].binding = 10;
    lb[11] = lb[1];
    lb[11].binding = 11;    // the photographed sky
    lb[12] = lb[1];
    lb[12].binding = 12;    // what is open to the rain
    lb[12].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    lb[13] = lb[14] = lb[1];
    lb[13].binding = 13;    // the highlights of area lamps
    lb[14].binding = 14;    // spot shadow maps, to read
    lb[15] = lb[1];
    lb[15].binding = 15;    // the shadow of smoke
    lb[16] = lb[3];
    lb[16].binding = 16;    // decals and, in 17..19, their pictures (rhi_vulkan_decals.cpp)
    lb[16].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // They share one sampler (20): a driver may allow as few as 32 per stage, and the
    // ground's layout is close to that with every picture counted on its own.
    for (uint32_t b = 17; b <= 20; ++b) {
        lb[b] = lb[1];
        lb[b].binding = b;
        lb[b].descriptorType = b < 20 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLER;
    }
    // particles are lit per corner: sun, lamps, probes and smoke
    for (uint32_t b : { 1u, 4u, 7u, 15u }) lb[b].stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
    lb[21] = lb[22] = lb[2];
    lb[21].binding = 21;    // the shapes of faces and how far they are in use (rhi_vulkan_morphs.cpp)
    lb[22].binding = 22;
    dlc.bindingCount = 23; dlc.pBindings = lb;
    if (vkCreateDescriptorSetLayout(r->dev, &dlc, nullptr, &r->dsl) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("descriptor layout failed"); }
    if (!vk_frames_create(r)) { dai_render_destroy(r); return fail("frame buffers failed"); }
    if (!vk_baked_light_init(r)) { dai_render_destroy(r); return fail("baked light images failed"); }
    if (!vk_sky_init(r)) { dai_render_destroy(r); return fail("sky image failed"); }
    if (!vk_reflection_probes_init(r)) { dai_render_destroy(r); return fail("reflection probe images failed"); }
    if (!vk_area_lamps_init(r)) { dai_render_destroy(r); return fail("area lamp table failed"); }

    // ---- material descriptors: the maps, one sampler each, parameters go in
    //      push constants so switching material is one bind and no upload
    VkDescriptorSetLayoutBinding mb[MATERIAL_MAPS]{};
    for (uint32_t i = 0; i < MATERIAL_MAPS; ++i) {
        mb[i].binding = (uint32_t)i;
        mb[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        mb[i].descriptorCount = 1;
        mb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo mlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    mlc.bindingCount = MATERIAL_MAPS; mlc.pBindings = mb;
    if (vkCreateDescriptorSetLayout(r->dev, &mlc, nullptr, &r->mat_dsl) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("material descriptor layout failed"); }
    // Materials and the UI's per texture sets share this pool, so it has room
    // for both, and for the particles. A font atlas needs a set and belongs to no material.
    const uint32_t max_sets = DAI_MAX_MATERIALS + DAI_MAX_UI_TEXTURES + DAI_PARTICLE_SETS;
    VkDescriptorPoolSize mps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MATERIAL_MAPS * max_sets };
    VkDescriptorPoolCreateInfo mpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    mpc.maxSets = max_sets; mpc.poolSizeCount = 1; mpc.pPoolSizes = &mps;
    if (vkCreateDescriptorPool(r->dev, &mpc, nullptr, &r->mat_pool) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("material descriptor pool failed"); }

    VkSamplerCreateInfo tsi{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    tsi.magFilter = tsi.minFilter = VK_FILTER_LINEAR;
    tsi.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    tsi.addressModeU = tsi.addressModeV = tsi.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    tsi.maxLod = VK_LOD_CLAMP_NONE;
    // Without it a floor or a road seen at a flat angle turns to mush a few
    // metres away: one mip level has to serve a long, thin footprint.
    tsi.anisotropyEnable = anisotropy;
    tsi.maxAnisotropy = std::min(MAX_ANISOTROPY, props.limits.maxSamplerAnisotropy);
    if (vkCreateSampler(r->dev, &tsi, nullptr, &r->tex_sampler) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("texture sampler failed"); }
    // Heights are read in the vertex stage, which has no footprint to stretch:
    // there an anisotropic sampler may return a wrong height and tear the terrain.
    tsi.anisotropyEnable = VK_FALSE;
    if (vkCreateSampler(r->dev, &tsi, nullptr, &r->data_sampler) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("data sampler failed"); }

    if (!vk_decals_init(r)) { dai_render_destroy(r); return fail("decals failed"); }
    if (!vk_rays_init(r)) { dai_render_destroy(r); return fail("ray descriptor layout failed"); }
    if (!vk_glass_init(r)) { dai_render_destroy(r); return fail("glass descriptors failed"); }

    // ---- pipelines
    VkDescriptorSetLayout sets[4] = { r->dsl, r->mat_dsl, r->rays_dsl, r->behind_dsl };
    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.size = sizeof(MaterialPush);
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 4; plci.pSetLayouts = sets;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    vkCreatePipelineLayout(r->dev, &plci, nullptr, &r->layout);

    if (!vk_init_world_pipelines(r) || !vk_particles_init(r) || !vk_smoke_shadow_init(r) || !vk_weather_init(r) ||
        !vk_output_init(r))
        { dai_render_destroy(r); return fail("pipelines failed (SPIR-V missing? set DAI_SHADER_DIR)"); }

    // ---- built in meshes, in the order of the DAI_MESH_* enum
    daimesh::Mesh gen[DAI_MESH_BUILTIN_COUNT];
    gen[DAI_MESH_BOX] = daimesh::box();
    gen[DAI_MESH_SPHERE] = daimesh::sphere();
    gen[DAI_MESH_CAPSULE] = daimesh::capsule();
    gen[DAI_MESH_CYLINDER] = daimesh::cylinder();
    gen[DAI_MESH_CONE] = daimesh::cone();
    gen[DAI_MESH_PLANE] = daimesh::plane();
    for (int i = 0; i < DAI_MESH_BUILTIN_COUNT; ++i)
        dai_render_mesh_create(r, gen[i].verts.data(), (uint32_t)gen[i].verts.size(),
                               gen[i].idx.data(), (uint32_t)gen[i].idx.size());

    if (!vk_init_default_material(r)) { dai_render_destroy(r); return fail("default material failed"); }

    // Post processing. A failure here is NOT fatal: the chain is off by
    // default, so a device that could not build it still renders every frame
    // the same way it did before the feature existed. post_ready is what
    // dai_render_postfx checks, and a host that switches the chain on without
    // it simply gets the plain frame.
    r->post_ready = vk_post_init(r) && vk_post_make_targets(r);

    return r;
}

void dai_render_destroy(dai_renderer *r) {
    if (!r) return;
    if (r->dev) {
        vk_texture_uploads_finish(r);
        vk_warm_end(r);
        vkDeviceWaitIdle(r->dev);
        vk_reflection_filter_shared_destroy(r);
        vk_pipeline_cache_destroy(r);
        for (ScenePipeline **p : { &r->pipe_shadow, &r->pipe_shadow_holes, &r->pipe_depth, &r->pipe_holes, &r->pipe_known,
                                  &r->pipe_mesh, &r->pipe_glass, &r->pipe_sky, &r->pipe_ui, &r->pipe_lines }) vk_destroy_scene_pipeline(r, p);
        vk_display_destroy(r);
        vk_water_destroy(r);
        vk_underwater_destroy(r);
        vk_weather_destroy(r);
        vk_particles_destroy(r);
        vk_side_view_destroy(r);
        vk_magnify_destroy(r);
        vk_glass_destroy(r);
        vk_decals_destroy(r);
        vk_smoke_shadow_destroy(r);
        vk_baked_light_destroy(r);
        vk_reflection_probes_destroy(r);
        vk_kept_sky_destroy(r);
        vk_sky_destroy(r);
        vk_area_lamps_destroy(r);
        vk_rays_destroy(r);
        vk_no_rays_destroy(r);
        vk_bounce_destroy(r);
        vk_terrain_destroy(r);
        vk_scatter_destroy(r);
        if (r->layout) vkDestroyPipelineLayout(r->dev, r->layout, nullptr);
        vk_frames_destroy(r);
        if (r->dsl) vkDestroyDescriptorSetLayout(r->dev, r->dsl, nullptr);
        vk_free_buffer(r, &r->vbo); vk_free_buffer(r, &r->ibo);
        if (r->shadow_sampler) vkDestroySampler(r->dev, r->shadow_sampler, nullptr);
        if (r->depth_sampler) vkDestroySampler(r->dev, r->depth_sampler, nullptr);
        if (r->tex_sampler) vkDestroySampler(r->dev, r->tex_sampler, nullptr);
        if (r->data_sampler) vkDestroySampler(r->dev, r->data_sampler, nullptr);
        if (r->mat_pool) vkDestroyDescriptorPool(r->dev, r->mat_pool, nullptr);
        if (r->mat_dsl) vkDestroyDescriptorSetLayout(r->dev, r->mat_dsl, nullptr);
        if (r->rays_dsl) vkDestroyDescriptorSetLayout(r->dev, r->rays_dsl, nullptr);
        for (TextureEntry &t : r->textures) {
            if (t.view) vkDestroyImageView(r->dev, t.view, nullptr);
            if (t.image) vkDestroyImage(r->dev, t.image, nullptr);
            if (t.mem) vkFreeMemory(r->dev, t.mem, nullptr);
        }
        // Before the colour targets: the post sets point at color_rt's view.
        vk_effects_destroy(r);
        vk_post_destroy(r);
        vk_output_destroy(r);
        vk_targets_destroy(r);
        vk_readbacks_destroy(r);
        vk_shadow_maps_destroy(r, &r->sun_maps);
        for (ShadowMaps &maps : r->side_sun_maps) vk_shadow_maps_destroy(r, &maps);
        vk_shadow_maps_destroy(r, &r->lamp_maps);
        for (ShadowMaps &maps : r->side_lamp_maps) vk_shadow_maps_destroy(r, &maps);
        if (r->pool) vkDestroyCommandPool(r->dev, r->pool, nullptr);
        vk_ray_units_destroy(r);
        vkDestroyDevice(r->dev, nullptr);
    }
    if (r->instance) vkDestroyInstance(r->instance, nullptr);
    delete r;
}

const char *dai_render_device_name(dai_renderer *r) { return r ? r->device_name : "none"; }
const char *dai_render_last_error(dai_renderer *r) { return r ? r->err : "no renderer"; }
uint32_t dai_render_width(dai_renderer *r) { return r ? r->shown.width : 0; }
uint32_t dai_render_height(dai_renderer *r) { return r ? r->shown.height : 0; }
uint32_t dai_render_scene_height(dai_renderer *r) { return r ? r->height : 0; }
double dai_render_last_ms(dai_renderer *r) { return r ? r->last_ms : 0.0; }
uint32_t dai_render_last_draws(dai_renderer *r) { return r ? r->last_draws : 0; }

} // extern "C"
