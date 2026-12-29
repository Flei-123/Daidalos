// The fx.* global: grain, vignette and the hit flash. The render effects
// it also takes are kept in game_effects.cpp.
#include "game_state.hpp"
#include "staging.hpp"

namespace daigame {
namespace {

void fx_set(const double *vignette, const double *grain, const double *aberration, const double *scanlines, void *) {
    dai_postfx &fx = state().fx;
    if (vignette)   fx.vignette        = (float)*vignette;
    if (grain)      fx.grain           = (float)*grain;
    if (aberration) fx.aberration      = (float)*aberration;
    if (scanlines)  fx.scanlines       = (float)*scanlines;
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

void seed_grain(long number) {
    state().grain_number = number;
    if (state().renderer) dai_render_noise(state().renderer, number < 0 ? 0 : (uint32_t)number);
}

// A look named by the effects (scene, film, command line) wins over fx.*; the
// flash and the scanlines only exist there.
void apply_postfx() {
    State &g = state();
    dai_postfx fx = g.fx_on ? g.fx : dai_postfx{};
    const dai_effects &look = g.effects.resolved;
    if (look.vignette > 0.0f) fx.vignette = look.vignette;
    if (look.grain > 0.0f) fx.grain = look.grain;
    if (look.aberration > 0.0f) fx.aberration = look.aberration;
    fx.lids = look.lids;
    fx.gamma = look.gamma;
    fx.lift = look.lift;
    fx.contrast = look.contrast;
    fx.saturation = look.saturation;
    fx.warmth = look.warmth;
    fx.tint = look.tint;
    fx.split_tone = look.split_tone;
    const bool graded = look.gamma != 0.0f || look.lift != 0.0f || look.contrast != 0.0f || look.saturation != 0.0f ||
                        look.warmth != 0.0f || look.tint != 0.0f || look.split_tone != 0.0f;
    const bool named = look.vignette > 0.0f || look.grain > 0.0f || look.aberration > 0.0f || look.lids > 0.0f || graded;
    const bool wanted = g.fx_on || (look.enabled && named);
    fx.enabled = wanted ? 1 : 0;
    // never by the clock, so a picture at a time is always the same one
    fx.frame_index = g.grain_number >= 0 ? (uint32_t)g.grain_number : g.fx.frame_index + (uint32_t)run_tick();
    dai_render_postfx(g.renderer, wanted ? &fx : nullptr);
}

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
