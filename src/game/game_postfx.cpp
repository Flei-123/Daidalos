// The fx.* global: bloom, grain, vignette and the hit flash. The render effects
// it also takes are kept in game_effects.cpp.
#include "game_state.hpp"

namespace daigame {
namespace {

void fx_set(const double *bloom, const double *threshold, const double *knee,
            const double *vignette, const double *grain, const double *aberration,
            const double *scanlines, void *) {
    dai_postfx &fx = state().fx;
    if (bloom)      fx.bloom_intensity = (float)*bloom;
    if (threshold)  fx.bloom_threshold = (float)*threshold;
    if (knee)       fx.bloom_knee      = (float)*knee;
    if (vignette)   fx.vignette        = (float)*vignette;
    if (grain)      fx.grain           = (float)*grain;
    if (aberration) fx.aberration      = (float)*aberration;
    if (scanlines)  fx.scanlines       = (float)*scanlines;
    // A game asking for bloom without saying where it starts would otherwise
    // get a threshold of 0, which makes the whole picture glow.
    if (bloom && fx.bloom_intensity > 0.0f && fx.bloom_threshold <= 0.0f) {
        fx.bloom_threshold = 0.7f;
        fx.bloom_knee      = 0.3f;
    }
    fx.enabled = 1;
    state().fx_on = true;
}

void fx_flash(double r, double g, double b, double amount, void *) {
    dai_postfx &fx = state().fx;
    fx.flash_color[0] = (float)r;
    fx.flash_color[1] = (float)g;
    fx.flash_color[2] = (float)b;
    fx.flash_amount   = (float)amount;
    // The renderer has no clock, so the fade lives here: ~0.2 s at 60 Hz.
    state().flash_decay = (float)amount * 5.0f;
    fx.enabled = 1;
    state().fx_on = true;
}

void fx_off(void *) {
    state().fx.enabled = 0;
    state().fx_on = false;
    clear_script_effects();
}

const dai_script_fx_host g_fx_host = { fx_set, fx_flash, fx_off, set_script_effect, nullptr };

}  // namespace

const dai_script_fx_host *fx_host() { return &g_fx_host; }

// Once per behaviour frame, not per rendered picture, so that looking at a
// frame changes nothing. The grain is seeded from the counter, never the clock.
void advance_postfx(double dt) {
    State &g = state();
    if (!g.fx_on) return;
    if (g.fx.flash_amount > 0.0f) {
        g.fx.flash_amount -= g.flash_decay * (float)dt;
        if (g.fx.flash_amount < 0.0f) g.fx.flash_amount = 0.0f;
    }
    g.fx.frame_index++;
}

}  // namespace daigame
