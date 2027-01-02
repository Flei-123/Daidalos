// Contact occlusion, light shafts, particles, depth of field and night vision: what
// happens to the lit scene between the scene pass and tone mapping.
//
// Nothing is created until a host switches effects on, and a frame without
// them records nothing from this file but one barrier.

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_denoise.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_gather.hpp"
#include "rhi_vulkan_motion.hpp"
#include "rhi_vulkan_particles.hpp"
#include "rhi_vulkan_resolution.hpp"
#include "rhi_vulkan_underwater.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <algorithm>

namespace {

const uint32_t kInputs = 4;
const VkFormat kDenoiseFormat = VK_FORMAT_R16G16B16A16_SFLOAT;     // its guide and results

bool has_lens(const dai_effects &fx) { return fx.depth_of_field == DAI_EFFECT_ON || fx.night_vision > 0.0f; }
bool has_occlusion(const dai_effects &fx) { return fx.occlusion > DAI_OCCLUSION_OFF; }
bool has_shafts(const dai_renderer *r) { return r->active.light_shafts == DAI_EFFECT_ON && vk_has_haze(r); }
bool multisampled(const dai_renderer *r) { return r->samples != VK_SAMPLE_COUNT_1_BIT; }

bool build_descriptors(dai_renderer *r, dai_scene_effects *e) {
    VkDescriptorSetLayoutBinding b[kInputs]{};
    for (uint32_t i = 0; i < kInputs; ++i)
        b[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo dlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    dlc.bindingCount = kInputs; dlc.pBindings = b;
    if (vkCreateDescriptorSetLayout(r->dev, &dlc, nullptr, &e->dsl) != VK_SUCCESS) return false;
    const uint32_t count = FRAMES_IN_FLIGHT * kEffectSlots;
    VkDescriptorPoolSize ps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kInputs * count };
    VkDescriptorPoolCreateInfo dpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpc.maxSets = count; dpc.poolSizeCount = 1; dpc.pPoolSizes = &ps;
    if (vkCreateDescriptorPool(r->dev, &dpc, nullptr, &e->pool) != VK_SUCCESS) return false;
    const std::vector<VkDescriptorSetLayout> layouts(count, e->dsl);
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    dsa.descriptorPool = e->pool; dsa.descriptorSetCount = count; dsa.pSetLayouts = layouts.data();
    return vkAllocateDescriptorSets(r->dev, &dsa, e->sets[0]) == VK_SUCCESS;
}

// What an antialiased picture is stored in: with 8 bits an average over many
// frames stops moving several steps away from its goal.
const VkFormat kHistoryFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

bool build_pipelines(dai_renderer *r, dai_scene_effects *e) {
    VkDescriptorSetLayout sets[2] = { r->dsl, e->dsl };
    VkPushConstantRange pcr{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(EffectPush) };
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 2; plci.pSetLayouts = sets;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(r->dev, &plci, nullptr, &e->layout) != VK_SUCCESS) return false;

    const struct { const char *frag; VkFormat target; uint32_t bits = 0; Blend blend = Blend::Opaque; } passes[PASS_COUNT] = {
        { "occlusion.frag.spv", VK_FORMAT_R8_UNORM },
        { "noise_blur.frag.spv", VK_FORMAT_R8_UNORM },
        { "surface_effects.frag.spv", r->hdr_format },
        { "lens.frag.spv", r->hdr_format },
        { "fxaa.frag.spv", kHistoryFormat },
        { "temporal.frag.spv", kHistoryFormat },
        { "temporal.frag.spv", kHistoryFormat, SCENE_RAYS },
        { "bloom_down.frag.spv", r->hdr_format },
        { "bloom_up.frag.spv", r->hdr_format },
        { "light_shafts.frag.spv", r->hdr_format },
        { "noise_blur.frag.spv", r->hdr_format },
        { "surface_effects.frag.spv", r->hdr_format, SCENE_AIR },
        { "light_shafts.frag.spv", r->hdr_format, SCENE_AIR },
        { "gather.frag.spv", r->sum_format },
        { "gather.frag.spv", r->sum_format, 0, Blend::Sum },
        { "gather_spread.frag.spv", r->sum_format },
        { "gather_spread.frag.spv", r->sum_format, 0, Blend::Sum },
        { "denoise_guide.frag.spv", kDenoiseFormat },
        { "denoise.frag.spv", kDenoiseFormat },
        { "motion_camera.frag.spv", WAYS_FORMAT },
        { "motion_longest.frag.spv", WAYS_FORMAT },
        { "motion_longest.frag.spv", WAYS_FORMAT },
        { "motion_smear.frag.spv", r->hdr_format },
    };
    for (int i = 0; i < PASS_COUNT; ++i) {
        PipelineSpec s;
        s.vert = "post.vert.spv"; s.frag = passes[i].frag;
        s.layout = e->layout;
        s.depth_test = s.depth_write = false;
        s.depth = VK_FORMAT_UNDEFINED;
        s.color = passes[i].target;
        s.pass = passes[i].bits;
        s.blend = passes[i].blend;
        if (!vk_build_pipeline(r, s, &e->pipes[i])) return false;
    }
    return true;
}

struct Wanted {
    Image dai_scene_effects::*image;
    bool needed;
    VkFormat format;
    uint32_t divisor;
    VkSampleCountFlagBits samples;
};

bool ensure_image(dai_renderer *r, const Wanted &w) {
    Image &img = r->scene_effects->*w.image;
    if (!w.needed || img.image) return true;
    const bool depth = w.format == VK_FORMAT_D32_SFLOAT;
    VkImageUsageFlags usage = depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (w.samples == VK_SAMPLE_COUNT_1_BIT) usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
    return make_image(r, (r->width + w.divisor - 1) / w.divisor, (r->height + w.divisor - 1) / w.divisor,
                      w.format, w.samples, usage, depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT,
                      &img.image, &img.mem, &img.view);
}

bool ensure_history(dai_renderer *r) {
    dai_scene_effects *e = r->scene_effects;
    if (r->active.antialias < DAI_ANTIALIAS_FXAA) return true;
    for (Image &img : e->history)
        if (!img.image && !make_image(r, r->width, r->height, kHistoryFormat, VK_SAMPLE_COUNT_1_BIT,
                                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                      VK_IMAGE_ASPECT_COLOR_BIT, &img.image, &img.mem, &img.view)) return false;
    return true;
}

bool ensure_targets(dai_renderer *r) {
    const dai_effects &fx = r->active;
    const VkSampleCountFlagBits one = VK_SAMPLE_COUNT_1_BIT;
    const bool ms = multisampled(r), moves = vk_motion_on(r);
    const Wanted wanted[] = {
        { &dai_scene_effects::depth, ms && vk_effects_need_depth(r), VK_FORMAT_D32_SFLOAT, 1, one },
        { &dai_scene_effects::occlusion_raw, has_occlusion(fx), VK_FORMAT_R8_UNORM, 2, one },
        { &dai_scene_effects::occlusion, has_occlusion(fx), VK_FORMAT_R8_UNORM, 2, one },
        { &dai_scene_effects::shafts_raw, has_shafts(r), r->hdr_format, 2, one },
        { &dai_scene_effects::shafts, has_shafts(r), r->hdr_format, 2, one },
        { &dai_scene_effects::ways, moves, WAYS_FORMAT, 1, one },
        { &dai_scene_effects::tile_ways, moves, WAYS_FORMAT, vk_motion_tile(r), one },
        { &dai_scene_effects::near_ways, moves, WAYS_FORMAT, vk_motion_tile(r), one },
        { &dai_scene_effects::scene, has_occlusion(fx) || has_shafts(r) || has_lens(fx) || moves || vk_underwater_active(r),
          r->hdr_format, 1, one },
        { &dai_scene_effects::sum, vk_gathers(r), r->sum_format, 1, one },
        { &dai_scene_effects::roots, vk_denoises(r), r->sum_format, 1, one },
        { &dai_scene_effects::guide, vk_denoises(r), kDenoiseFormat, 1, one },
        { &dai_scene_effects::calmed, vk_denoises(r), kDenoiseFormat, 1, one },
        { &dai_scene_effects::calm, vk_denoises(r), kDenoiseFormat, 1, one },
        { &dai_scene_effects::picture, fx.antialias >= DAI_ANTIALIAS_FXAA, DAI_DISPLAY_FORMAT, 1, one },
    };
    for (const Wanted &w : wanted)
        if (!ensure_image(r, w)) return false;
    return ensure_history(r) && vk_bloom_ensure(r) && vk_motion_ensure(r);
}

bool create_effects(dai_renderer *r) {
    r->scene_effects = new dai_scene_effects();
    if (r->post_sampler && build_descriptors(r, r->scene_effects) && build_pipelines(r, r->scene_effects)) return true;
    vk_effects_destroy(r);
    return false;
}

// Trying again every frame would only stall it.
bool give_up(dai_renderer *r) {
    r->effects = dai_effects{};
    r->active = dai_effects_resolve(nullptr, r->quality);
    r->particle_count = 0;      // they need the depth of the scene
    return false;
}

// A view on a screen or a probe's face is a small picture between two frames: whatever
// remembers the frame before would mix the two.
void keep_it_plain(dai_effects *fx) {
    fx->reflections = DAI_EFFECT_OFF;
    fx->occlusion = DAI_OCCLUSION_OFF;
    fx->antialias = DAI_ANTIALIAS_OFF;
    fx->light_shafts = fx->bloom = fx->depth_of_field = DAI_EFFECT_OFF;
    fx->night_vision = fx->motion_blur = 0.0f;
}

void bind_inputs(dai_renderer *r, const EffectRun &run) {
    VkDescriptorImageInfo info[kInputs];
    VkWriteDescriptorSet write[kInputs]{};
    for (uint32_t i = 0; i < kInputs; ++i) {
        // depth may not support linear filtering, and must not be filtered anyway
        const bool depth = run.inputs[i] && run.inputs[i] == vk_effects_depth(r);
        info[i] = { depth ? r->output_sampler : r->post_sampler,
                    run.inputs[i] ? run.inputs[i] : r->textures[0].view,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        write[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        write[i].dstSet = r->scene_effects->sets[r->slot][run.slot]; write[i].dstBinding = i;
        write[i].descriptorCount = 1;
        write[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write[i].pImageInfo = &info[i];
    }
    vkUpdateDescriptorSets(r->dev, kInputs, write, 0, nullptr);
}

// The multisampled depth is resolved by the scene pass; a single sampled one is
// read directly, which takes it out of its attachment layout for a while.
void depth_layout(dai_renderer *r, bool readable) {
    const bool ms = multisampled(r);
    if (ms && !readable) return;    // the resolved copy is not attached again
    VkImage image = ms ? r->scene_effects->depth.image : r->depth.image;
    const VkImageLayout attached = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                        sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    if (readable)
        // depth resolves are done by the colour output stage
        vk_barrier(r->cmd, image, VK_IMAGE_ASPECT_DEPTH_BIT, attached, sampled,
                   VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                   VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                   VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    else
        vk_barrier(r->cmd, image, VK_IMAGE_ASPECT_DEPTH_BIT, sampled, attached,
                   VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                   VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
}

void record_occlusion(dai_renderer *r) {
    dai_scene_effects *e = r->scene_effects;
    EffectRun trace{ PASS_OCCLUSION, &e->occlusion_raw };
    trace.divisor = 2;
    trace.inputs[0] = vk_effects_depth(r);
    trace.push.settings[0] = r->active.occlusion_radius;
    trace.push.settings[1] = r->active.occlusion == DAI_OCCLUSION_GTAO ? 1.0f : 0.0f;
    vk_effect_run(r, trace);
    EffectRun blur{ PASS_OCCLUSION_BLUR, &e->occlusion };
    blur.divisor = 2;
    blur.inputs[0] = e->occlusion_raw.view;
    blur.inputs[1] = vk_effects_depth(r);
    vk_effect_run(r, blur);
}

void record_shafts(dai_renderer *r) {
    dai_scene_effects *e = r->scene_effects;
    EffectRun trace{ r->air_on ? PASS_SHAFTS_AIR : PASS_SHAFTS, &e->shafts_raw };
    trace.divisor = 2;
    trace.inputs[0] = vk_effects_depth(r);
    trace.push.settings[0] = r->active.shaft_strength;
    trace.push.settings[1] = vk_antialias_noise(r);
    vk_effect_run(r, trace);
    EffectRun blur{ PASS_SHAFTS_BLUR, &e->shafts };
    blur.divisor = 2;
    blur.inputs[0] = e->shafts_raw.view;
    blur.inputs[1] = vk_effects_depth(r);
    vk_effect_run(r, blur);
}

EffectRun surface_run(dai_renderer *r) {
    dai_scene_effects *e = r->scene_effects;
    EffectRun run{ r->air_on ? PASS_SURFACE_AIR : PASS_SURFACE, nullptr };
    run.inputs[1] = vk_effects_depth(r);
    if (has_occlusion(r->active)) {
        run.inputs[2] = e->occlusion.view;
        run.push.settings[0] = r->active.occlusion_strength;
    }
    if (has_shafts(r)) {
        run.inputs[3] = e->shafts.view;
        run.push.settings[1] = 1.0f;
    }
    return run;
}

// In 1/1000 of the picture's height, of what is infinitely far.
float blur_of_lens(const dai_renderer *r, float fstop, float focus) {
    const float half = tanf(r->fov * 3.14159265f / 360.0f);
    return 1000.0f * DAI_SENSOR_HEIGHT / (8.0f * fstop * focus * half * half);
}

EffectRun lens_run(dai_renderer *r) {
    const dai_effects &fx = r->active;
    EffectRun run{ PASS_LENS, nullptr };
    run.inputs[1] = vk_effects_depth(r);
    if (fx.depth_of_field == DAI_EFFECT_ON)
        run.push.settings[0] = fx.blur_size * 0.001f * (float)r->height * vk_gather_blur_share(r);
    run.push.settings[1] = fx.focus_distance;
    run.push.settings[2] = vk_gathers(r) || fx.fstop > 0.0f ? 0.0f : fx.focus_range;
    run.push.settings[3] = fx.night_vision;
    run.push.light[0] = r->exposure;
    run.push.light[1] = vk_antialias_noise(r);
    return run;
}

void free_image(dai_renderer *r, Image *i) {
    if (i->view) vkDestroyImageView(r->dev, i->view, nullptr);
    if (i->image) vkDestroyImage(r->dev, i->image, nullptr);
    if (i->mem) vkFreeMemory(r->dev, i->mem, nullptr);
    *i = Image{};
}

} // namespace

VkRect2D vk_effect_area(const dai_renderer *r, int view, uint32_t divisor, float rect[4]) {
    vk_view_pixels(r, view, rect);
    const float d = (float)divisor;
    const int32_t x0 = (int32_t)floorf(rect[0] / d), y0 = (int32_t)floorf(rect[1] / d);
    int32_t x1 = (int32_t)ceilf((rect[0] + rect[2]) / d), y1 = (int32_t)ceilf((rect[1] + rect[3]) / d);
    const int32_t w = (int32_t)((r->width + divisor - 1) / divisor), h = (int32_t)((r->height + divisor - 1) / divisor);
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    return { { x0, y0 }, { (uint32_t)(x1 > x0 ? x1 - x0 : 0), (uint32_t)(y1 > y0 ? y1 - y0 : 0) } };
}

VkImageView vk_effects_depth(const dai_renderer *r) {
    return multisampled(r) ? r->scene_effects->depth.view : r->depth.view;
}

bool vk_effects_need_depth(const dai_renderer *r) {
    return has_occlusion(r->active) || has_lens(r->active) || has_shafts(r) || vk_motion_on(r) ||
           r->active.antialias == DAI_ANTIALIAS_TAA || r->particle_count > 0 || vk_underwater_active(r);
}

bool vk_effects_prepare(dai_renderer *r) {
    r->active = dai_effects_resolve(&r->effects, r->quality);
    // the suggestion for this machine: its bounce costs more than it has to spare
    if (!r->discrete && r->effects.bounce == DAI_BOUNCE_AUTO) r->active.bounce = DAI_BOUNCE_OFF;
    if (r->motion.share >= 0.0f) r->active.motion_blur = std::min(r->motion.share, 1.0f);
    if (r->active.fstop > 0.0f) r->active.blur_size = blur_of_lens(r, r->active.fstop, r->active.focus_distance);
    vk_gather_adapt(r, &r->active);
    const VkExtent2D scene = vk_scene_extent(r);
    const bool magnified = scene.width != r->shown.width || scene.height != r->shown.height;
    // steps along edges would be magnified too; several samples per pixel cost what fewer pixels save
    if (magnified) r->active.antialias = std::max(r->active.antialias, (int)DAI_ANTIALIAS_FXAA);
    if (magnified && !vk_magnify_ready(r)) return give_up(r);
    const bool one = magnified || vk_antialias_averages(r) || vk_gather_smooths(r);
    const VkSampleCountFlagBits samples = one ? VK_SAMPLE_COUNT_1_BIT : r->msaa;
    const bool as_they_are = samples == r->samples && scene.width == r->width && scene.height == r->height;
    if (!as_they_are && vk_targets_rebuild(r, r->shown, scene, samples) != DAI_OK) return give_up(r);
    if (vk_picture_aside(r)) keep_it_plain(&r->active);    // after the samples: another count would rebuild all targets
    const bool any = vk_effects_need_depth(r) || r->active.antialias >= DAI_ANTIALIAS_FXAA ||
                     r->active.bloom == DAI_EFFECT_ON || vk_gathers(r);
    if (!any) return true;
    if ((r->scene_effects || create_effects(r)) && ensure_targets(r)) return true;
    return give_up(r);
}

bool vk_effects_ensure(dai_renderer *r) { return r->scene_effects || create_effects(r); }

void vk_effect_run(dai_renderer *r, EffectRun run) {
    bind_inputs(r, run);
    (run.adds ? vk_color_back_to_target : vk_color_to_target)(r, run.target->image);
    for (int view = 0; view < vk_view_count(r); ++view) {
        FullscreenPass p;
        p.area = vk_effect_area(r, view, run.divisor, run.push.view);
        if (!p.area.extent.width || !p.area.extent.height) continue;
        const uint32_t offset = (uint32_t)view * r->ubo_stride;
        const VkDescriptorSet sets[2] = { r->frame->dset, r->scene_effects->sets[r->slot][run.slot] };
        p.target = run.target->view;
        p.pipe = r->scene_effects->pipes[run.pass];
        p.layout = r->scene_effects->layout;
        p.sets = sets; p.set_count = 2;
        p.dynamic_offset = &offset;
        p.push = &run.push; p.push_size = sizeof(run.push);
        p.adds = run.adds;
        vk_fullscreen_pass(r, p);
    }
    vk_color_to_sampled(r, run.target->image);
}

const Image *vk_effects_record(dai_renderer *r, const MovingThings &moving) {
    vk_color_to_sampled(r, r->hdr.image);
    if (vk_denoises(r)) vk_denoise_collect(r, r->hdr);
    if (!vk_effects_need_depth(r)) return &r->hdr;
    dai_scene_effects *e = r->scene_effects;
    depth_layout(r, true);
    if (has_occlusion(r->active)) {
        record_occlusion(r);
        vk_timing_mark(r, "occlusion");
    }
    if (has_shafts(r)) {
        record_shafts(r);
        vk_timing_mark(r, "shafts");
    }

    const Image *lit = &r->hdr, *spare = &e->scene;
    const auto apply = [&](EffectRun run, const char *name) {
        run.target = spare;
        run.inputs[0] = lit->view;
        vk_effect_run(r, run);
        spare = lit;
        lit = run.target;
        vk_timing_mark(r, name);
    };
    if (has_occlusion(r->active) || has_shafts(r)) apply(surface_run(r), "surface");
    if (r->particle_count) {
        vk_particles_draw_over(r, *lit);
        vk_timing_mark(r, "particles");
    }
    // before the lens, which blurs and amplifies what the water has left
    if (vk_underwater_active(r) && vk_underwater_prepare(r)) {
        vk_underwater_run(r, *lit, *spare);
        const Image *swapped = spare;
        spare = lit;
        lit = swapped;
        vk_timing_mark(r, "underwater");
    }
    if (has_lens(r->active)) apply(lens_run(r), "lens");
    if (vk_motion_on(r)) {
        vk_motion_ways(r, moving);
        apply(vk_motion_smear(r), "motion");
    }
    return lit;
}

void vk_effects_finish(dai_renderer *r) {
    if (vk_effects_need_depth(r)) depth_layout(r, false);
}

void vk_effects_free_targets(dai_renderer *r) {
    dai_scene_effects *e = r->scene_effects;
    if (!e) return;
    for (Image *i : { &e->depth, &e->occlusion_raw, &e->occlusion, &e->shafts_raw, &e->shafts, &e->ways, &e->tile_ways,
                      &e->near_ways, &e->scene, &e->sum, &e->roots, &e->guide,
                      &e->calmed, &e->calm, &e->picture, &e->history[0], &e->history[1] })
        free_image(r, i);
    for (Image &i : e->bloom_down) free_image(r, &i);
    for (Image &i : e->bloom_up) free_image(r, &i);
    e->history_valid = false;
}

void vk_effects_destroy(dai_renderer *r) {
    dai_scene_effects *e = r->scene_effects;
    if (!e) return;
    vk_effects_free_targets(r);
    for (VkPipeline p : e->pipes)
        if (p) vkDestroyPipeline(r->dev, p, nullptr);
    vk_destroy_scene_pipeline(r, &e->moving_things);
    if (e->layout) vkDestroyPipelineLayout(r->dev, e->layout, nullptr);
    if (e->pool) vkDestroyDescriptorPool(r->dev, e->pool, nullptr);
    if (e->dsl) vkDestroyDescriptorSetLayout(r->dev, e->dsl, nullptr);
    delete e;
    r->scene_effects = nullptr;
}

extern "C" void dai_render_effects(dai_renderer *r, const dai_effects *fx) {
    if (r) r->effects = fx ? *fx : dai_effects{};
}
