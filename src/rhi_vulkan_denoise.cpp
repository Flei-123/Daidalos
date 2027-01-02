#include "rhi_vulkan_denoise.hpp"

#include "rhi_vulkan_gather.hpp"
#include "rhi_vulkan_rays.hpp"

namespace {

// Fewer frames tell too little about how much they would disagree: the fit in
// denoise_guide.frag spends three of them, and what is left from four or five
// guesses noise so wildly that small dark details get averaged away.
const uint32_t FEWEST_FRAMES = 8;

// A close look at every neighbour, then a wider one at every third of what that
// has left: together a square of 19 pixels for the price of 74 looks. Wider
// rounds than these smear the borders of reflections.
struct Round { float step, reach; };
const Round kRounds[] = { { 1, 3 }, { 3, 2 } };

}

// Rain is drawn with the scene, and a streak that only some frames see looks like
// grain to the filter: it would wash the rain away.
bool vk_denoises(const dai_renderer *r) {
    return vk_gathers(r) && r->gather.count >= FEWEST_FRAMES && vk_rays_active(r) &&
           r->active.denoise == DAI_EFFECT_ON && r->rain <= 0.0f;
}

void vk_denoise_collect(dai_renderer *r, const Image &scene) {
    EffectRun run{ r->gather.index ? PASS_SPREAD : PASS_SPREAD_FIRST, &r->scene_effects->roots };
    run.adds = r->gather.index > 0;
    run.inputs[0] = scene.view;
    run.push.settings[0] = 1.0f / (float)r->gather.count;
    run.push.settings[1] = vk_gather_brightest(r);
    vk_gather_shift(r, run.push.settings + 2);
    vk_effect_run(r, run);
}

const Image *vk_denoise_record(dai_renderer *r, const Image &sum) {
    dai_scene_effects *e = r->scene_effects;
    EffectRun guide{ PASS_DENOISE_GUIDE, &e->guide };
    guide.inputs[0] = sum.view;
    guide.inputs[1] = e->roots.view;
    guide.push.settings[0] = (float)r->gather.count;
    guide.push.settings[1] = r->exposure;
    vk_effect_run(r, guide);

    const Image *picture = &sum;
    for (uint32_t i = 0; i < 2; ++i) {
        EffectRun run{ PASS_DENOISE, i ? &e->calm : &e->calmed };
        run.slot = i ? kSecondDenoiseSlot : (uint32_t)PASS_DENOISE;
        run.inputs[0] = picture->view;
        run.inputs[1] = e->guide.view;
        run.push.settings[0] = kRounds[i].step;
        run.push.settings[1] = kRounds[i].reach;
        vk_effect_run(r, run);
        picture = run.target;
    }
    return picture;
}
