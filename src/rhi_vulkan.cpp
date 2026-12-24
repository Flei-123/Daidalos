// Daidalos - Vulkan 1.3 backend: device creation and teardown.
//
// Dynamic rendering (core in 1.3): no VkRenderPass, no VkFramebuffer anywhere.
// Renders offscreen into an image that can be read back, so the renderer is
// testable without a display - here through Mesa lavapipe, on a real GPU the
// exact same code path.

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_terrain.hpp"
#include "rhi_vulkan_water.hpp"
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
        if (desc->width)  r->width  = desc->width;
        if (desc->height) r->height = desc->height;
        if (desc->shadow_size > 0) r->shadow_size = (uint32_t)desc->shadow_size;
        if (desc->shadow_size < 0) r->shadows = false;
        if (desc->msaa == 1) r->samples = VK_SAMPLE_COUNT_1_BIT;
        else if (desc->msaa == 2) r->samples = VK_SAMPLE_COUNT_2_BIT;
        else if (desc->msaa == 8) r->samples = VK_SAMPLE_COUNT_8_BIT;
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
    std::snprintf(r->device_name, sizeof(r->device_name), "%s (Vulkan %u.%u.%u)",
        props.deviceName, VK_API_VERSION_MAJOR(props.apiVersion),
        VK_API_VERSION_MINOR(props.apiVersion), VK_API_VERSION_PATCH(props.apiVersion));

    // clamp MSAA to what the device can actually do for both attachments
    VkSampleCountFlags sup = props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts;
    while (r->samples != VK_SAMPLE_COUNT_1_BIT && !(sup & r->samples))
        r->samples = (VkSampleCountFlagBits)(r->samples >> 1);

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

    VkDeviceCreateInfo dci{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    dci.pNext = &f2; dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = (uint32_t)dwant.size();
    dci.ppEnabledExtensionNames = dwant.empty() ? nullptr : dwant.data();
    if (vkCreateDevice(r->phys, &dci, nullptr, &r->dev) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("vkCreateDevice failed (dynamicRendering/sync2 missing?)"); }
    vkGetDeviceQueue(r->dev, r->qfam, 0, &r->queue);

    VkCommandPoolCreateInfo pci{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = r->qfam;
    if (vkCreateCommandPool(r->dev, &pci, nullptr, &r->pool) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("vkCreateCommandPool failed"); }
    VkCommandBufferAllocateInfo cbi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    cbi.commandPool = r->pool; cbi.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cbi.commandBufferCount = 1;
    vkAllocateCommandBuffers(r->dev, &cbi, &r->cmd);
    VkFenceCreateInfo fci{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    vkCreateFence(r->dev, &fci, nullptr, &r->fence);

    vk_timing_init(r, qs[r->qfam].timestampValidBits, props.limits.timestampPeriod);

    // ---- targets
    r->hdr_format = vk_pick_hdr_format(r->phys);
    if (!vk_targets_create(r)) { dai_render_destroy(r); return fail("frame targets could not be created"); }

    if (!r->shadows) r->cascades = 1;
    if (!vk_shadow_maps_create(r, r->shadows ? r->shadow_size : 1, r->cascades, &r->sun_maps))
        { dai_render_destroy(r); return fail("shadow maps failed"); }

    VkSamplerCreateInfo sci{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.compareEnable = VK_TRUE; sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    sci.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    if (vkCreateSampler(r->dev, &sci, nullptr, &r->shadow_sampler) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("shadow sampler failed"); }

    // ---- buffers
    VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    // Two view slots in one buffer: Scene and Game can share a frame. The
    // descriptor is DYNAMIC, so each view's draws bind their slot by offset -
    // the shader never changes.
    VkPhysicalDeviceProperties pd{};
    vkGetPhysicalDeviceProperties(r->phys, &pd);
    VkDeviceSize ualign = pd.limits.minUniformBufferOffsetAlignment;
    if (ualign < 16) ualign = 16;
    r->ubo_stride = (uint32_t)((sizeof(FrameUBO) + ualign - 1) / ualign * ualign);
    if (!vk_make_buffer(r, (VkDeviceSize)r->ubo_stride * DAI_UBO_SLOTS, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, host, &r->ubo, true))
        { dai_render_destroy(r); return fail("uniform buffer failed"); }
    r->inst_capacity = 1024;
    if (!vk_make_buffer(r, (VkDeviceSize)r->inst_capacity * sizeof(dai_render_instance),
                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, host, &r->inst, true))
        { dai_render_destroy(r); return fail("instance buffer failed"); }

    // ---- descriptors
    VkDescriptorSetLayoutBinding lb[13]{};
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
    lb[7].descriptorCount = 3;
    lb[8] = lb[2];
    lb[8].binding = 8;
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
    dlc.bindingCount = 13; dlc.pBindings = lb;
    if (vkCreateDescriptorSetLayout(r->dev, &dlc, nullptr, &r->dsl) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("descriptor layout failed"); }
    VkDescriptorPoolSize ps[3] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1 },
                                   { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 10 },
                                   { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 } };
    VkDescriptorPoolCreateInfo dpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpc.maxSets = 1; dpc.poolSizeCount = 3; dpc.pPoolSizes = ps;
    if (vkCreateDescriptorPool(r->dev, &dpc, nullptr, &r->dpool) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("descriptor pool failed"); }
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    dsa.descriptorPool = r->dpool; dsa.descriptorSetCount = 1; dsa.pSetLayouts = &r->dsl;
    if (vkAllocateDescriptorSets(r->dev, &dsa, &r->dset) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("descriptor set failed"); }

    // joint matrices: one storage buffer for every skinned character in the
    // frame. 1024 joints is ~64 KB and covers a crowd of typical rigs.
    r->joint_capacity = 1024;
    if (!vk_make_buffer(r, (VkDeviceSize)r->joint_capacity * 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        host, &r->joints, true))
        { dai_render_destroy(r); return fail("joint buffer failed"); }
    {   // identity so an unskinned draw through a skinned pipeline is harmless
        float *m = (float *)r->joints.mapped;
        for (uint32_t i = 0; i < r->joint_capacity; ++i) {
            std::memset(m + i * 16, 0, 64);
            m[i*16 + 0] = m[i*16 + 5] = m[i*16 + 10] = m[i*16 + 15] = 1.0f;
        }
    }

    r->light_capacity = DAI_MAX_LIGHTS;
    if (!vk_make_buffer(r, (VkDeviceSize)r->light_capacity * sizeof(GpuLight),
                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host, &r->lights, true))
        { dai_render_destroy(r); return fail("light buffer failed"); }
    std::memset(r->lights.mapped, 0, (size_t)r->light_capacity * sizeof(GpuLight));

    VkDescriptorBufferInfo dbi{ r->ubo.buf, 0, sizeof(FrameUBO) };
    VkDescriptorBufferInfo jbi{ r->joints.buf, 0, VK_WHOLE_SIZE };
    VkDescriptorBufferInfo lbi{ r->lights.buf, 0, VK_WHOLE_SIZE };
    VkDescriptorImageInfo dii{ r->shadow_sampler, r->sun_maps.array, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet wr[4]{};
    wr[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr[0].dstSet = r->dset; wr[0].dstBinding = 0; wr[0].descriptorCount = 1;
    wr[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; wr[0].pBufferInfo = &dbi;
    wr[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr[1].dstSet = r->dset; wr[1].dstBinding = 1; wr[1].descriptorCount = 1;
    wr[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wr[1].pImageInfo = &dii;
    wr[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr[2].dstSet = r->dset; wr[2].dstBinding = 2; wr[2].descriptorCount = 1;
    wr[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[2].pBufferInfo = &jbi;
    wr[3] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr[3].dstSet = r->dset; wr[3].dstBinding = 3; wr[3].descriptorCount = 1;
    wr[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[3].pBufferInfo = &lbi;
    vkUpdateDescriptorSets(r->dev, 4, wr, 0, nullptr);
    vk_spot_shadow_unbind(r);
    if (!vk_baked_light_init(r)) { dai_render_destroy(r); return fail("baked light images failed"); }
    if (!vk_sky_init(r)) { dai_render_destroy(r); return fail("sky image failed"); }
    if (!vk_reflection_probes_init(r)) { dai_render_destroy(r); return fail("reflection probe images failed"); }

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
    // for both. A font atlas needs a set and belongs to no material.
    const uint32_t max_sets = DAI_MAX_MATERIALS + DAI_MAX_UI_TEXTURES;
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

    // ---- pipelines
    VkDescriptorSetLayout sets[2] = { r->dsl, r->mat_dsl };
    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.size = sizeof(MaterialPush);
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 2; plci.pSetLayouts = sets;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    vkCreatePipelineLayout(r->dev, &plci, nullptr, &r->layout);

    if (!vk_init_world_pipelines(r) || !vk_weather_init(r) || !vk_output_init(r))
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
        vkDeviceWaitIdle(r->dev);
        for (ScenePipeline **p : { &r->pipe_mesh, &r->pipe_glass, &r->pipe_sky, &r->pipe_particle }) vk_destroy_scene_pipeline(r, p);
        if (r->pipe_shadow) vkDestroyPipeline(r->dev, r->pipe_shadow, nullptr);
        if (r->pipe_ui) vkDestroyPipeline(r->dev, r->pipe_ui, nullptr);
        if (r->pipe_lines) vkDestroyPipeline(r->dev, r->pipe_lines, nullptr);
        vk_water_destroy(r);
        vk_weather_destroy(r);
        vk_baked_light_destroy(r);
        vk_reflection_probes_destroy(r);
        vk_sky_destroy(r);
        vk_terrain_destroy(r);
        vk_free_buffer(r, &r->lines);
        vk_free_buffer(r, &r->ui_verts);
        vk_free_buffer(r, &r->particles);
        if (r->layout) vkDestroyPipelineLayout(r->dev, r->layout, nullptr);
        if (r->dpool) vkDestroyDescriptorPool(r->dev, r->dpool, nullptr);
        if (r->dsl) vkDestroyDescriptorSetLayout(r->dev, r->dsl, nullptr);
        vk_free_buffer(r, &r->vbo); vk_free_buffer(r, &r->ibo);
        vk_free_buffer(r, &r->inst); vk_free_buffer(r, &r->ubo);
        vk_free_buffer(r, &r->joints);
        vk_free_buffer(r, &r->lights);
        if (r->shadow_sampler) vkDestroySampler(r->dev, r->shadow_sampler, nullptr);
        if (r->tex_sampler) vkDestroySampler(r->dev, r->tex_sampler, nullptr);
        if (r->data_sampler) vkDestroySampler(r->dev, r->data_sampler, nullptr);
        if (r->mat_pool) vkDestroyDescriptorPool(r->dev, r->mat_pool, nullptr);
        if (r->mat_dsl) vkDestroyDescriptorSetLayout(r->dev, r->mat_dsl, nullptr);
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
        vk_shadow_maps_destroy(r, &r->sun_maps);
        vk_shadow_maps_destroy(r, &r->spot_maps);
        vk_timing_destroy(r);
        if (r->fence) vkDestroyFence(r->dev, r->fence, nullptr);
        if (r->pool) vkDestroyCommandPool(r->dev, r->pool, nullptr);
        vkDestroyDevice(r->dev, nullptr);
    }
    if (r->instance) vkDestroyInstance(r->instance, nullptr);
    delete r;
}

const char *dai_render_device_name(dai_renderer *r) { return r ? r->device_name : "none"; }
const char *dai_render_last_error(dai_renderer *r) { return r ? r->err : "no renderer"; }
uint32_t dai_render_width(dai_renderer *r) { return r ? r->width : 0; }
uint32_t dai_render_height(dai_renderer *r) { return r ? r->height : 0; }
double dai_render_last_ms(dai_renderer *r) { return r ? r->last_ms : 0.0; }
double dai_render_last_gpu_ms(dai_renderer *r) { return r ? r->last_gpu_ms : -1.0; }
uint32_t dai_render_last_draws(dai_renderer *r) { return r ? r->last_draws : 0; }

} // extern "C"
