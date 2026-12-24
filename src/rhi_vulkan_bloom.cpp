// The glow around bright light: the lit scene, halved again and again and laid
// back over itself, so that a lamp gets a tight core and a wide, faint halo.
//
// It works on linear light before tone mapping, where a lamp is hundreds of
// times brighter than the wall next to it. The tone mapping pass mixes in a
// small share of the result (shaders/tonemap.frag); there is no threshold.

#include "rhi_vulkan_effects.hpp"

namespace {

const float kWider = 0.72f;     // what a level takes over from the wider one below

uint32_t divisor_of(uint32_t level) { return 2u << level; }

bool ensure_level(dai_renderer *r, Image *img, uint32_t level) {
    if (img->image) return true;
    const uint32_t d = divisor_of(level);
    return make_image(r, (r->width + d - 1) / d, (r->height + d - 1) / d, r->hdr_format, VK_SAMPLE_COUNT_1_BIT,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                      &img->image, &img->mem, &img->view);
}

EffectRun level_run(EffectPass pass, uint32_t slot, const Image *target, uint32_t level) {
    EffectRun run{ pass, target };
    run.slot = slot;
    run.divisor = divisor_of(level);
    return run;
}

} // namespace

bool vk_bloom_ensure(dai_renderer *r) {
    if (r->active.bloom != DAI_EFFECT_ON) return true;
    dai_scene_effects *e = r->scene_effects;
    for (uint32_t level = 0; level < kBloomLevels; ++level)
        if (!ensure_level(r, &e->bloom_down[level], level) ||
            (level + 1 < kBloomLevels && !ensure_level(r, &e->bloom_up[level], level))) return false;
    return true;
}

const Image *vk_bloom_record(dai_renderer *r, const Image &scene) {
    if (r->active.bloom != DAI_EFFECT_ON) return nullptr;
    dai_scene_effects *e = r->scene_effects;
    uint32_t slot = PASS_COUNT;
    const Image *source = &scene;
    for (uint32_t level = 0; level < kBloomLevels; ++level) {
        EffectRun run = level_run(PASS_BLOOM_DOWN, slot++, &e->bloom_down[level], level);
        run.inputs[0] = source->view;
        run.push.settings[0] = (float)divisor_of(level) * 0.5f;
        run.push.settings[1] = level == 0 ? r->exposure : 0.0f;
        vk_effect_run(r, run);
        source = run.target;
    }
    for (uint32_t level = kBloomLevels - 1; level-- > 0;) {
        EffectRun run = level_run(PASS_BLOOM_UP, slot++, &e->bloom_up[level], level);
        run.inputs[0] = source->view;
        run.inputs[1] = e->bloom_down[level].view;
        run.push.settings[0] = (float)divisor_of(level + 1);
        run.push.settings[2] = kWider;
        vk_effect_run(r, run);
        source = run.target;
    }
    return source;
}
