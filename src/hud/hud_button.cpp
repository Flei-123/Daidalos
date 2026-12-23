// HUD buttons: hover/held state, click queue and tinting.
#include "hud_internal.hpp"

namespace {

int      g_hud_interactive = 0;
dai_node g_hud_held = DAI_INVALID_NODE;
std::vector<dai_node> g_hud_clicks;

static uint32_t tint_mul(uint32_t c, float f) {
    auto ch = [&](int sh) -> uint32_t {
        float v = (float)((c >> sh) & 0xFFu) * f;
        if (v > 255.0f) v = 255.0f;
        if (v < 0.0f) v = 0.0f;
        return (uint32_t)(v + 0.5f) << sh;
    };
    return (c & 0xFF000000u) | ch(0) | ch(8) | ch(16);
}

}  // namespace

// ---- buttons ---------------------------------------------------------
// Only ON while the game view is being drawn during Play. The same HUD is
// drawn a second time over the Scene view for editing, and a button that
// answered the pointer there would fire every time you tried to move it.
void dai_hud_interactive(int on) { g_hud_interactive = on ? 1 : 0; }

uint32_t dai_hud_take_clicks(dai_node *out, uint32_t max) {
    uint32_t n = (uint32_t)g_hud_clicks.size();
    if (n > max) n = max;
    if (out) for (uint32_t i = 0; i < n; ++i) out[i] = g_hud_clicks[i];
    g_hud_clicks.clear();
    return n;
}

namespace daihud {

uint32_t pack_rgb(const dai_vec3 &v) {
    auto ch = [](float x) -> uint32_t {
        float c = x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
        return (uint32_t)(c * 255.0f + 0.5f);
    };
    return 0xFF000000u | (ch(v.z) << 16) | (ch(v.y) << 8) | ch(v.x);
}
// 0 idle, 1 hovered, 2 held. Registers the click on RELEASE INSIDE - letting
// go somewhere else is a cancelled click, and that is not a detail: it is the
// only way out once a button has been pressed by accident.
int button_state(dai_ui *ui, dai_node id,
                            float bx, float by, float bw, float bh) {
    if (!g_hud_interactive) return 0;
    float mx = 0.0f, my = 0.0f;
    int down = 0, press = 0;
    dai_ui_mouse(ui, &mx, &my, &down, &press);
    bool over = mx >= bx && mx < bx + bw && my >= by && my < by + bh;
    if (press && over) g_hud_held = id;
    if (!down && g_hud_held == id) {
        if (over) g_hud_clicks.push_back(id);
        g_hud_held = DAI_INVALID_NODE;
    }
    if (!over) return 0;
    return (down && g_hud_held == id) ? 2 : 1;
}
// The tint a button wants, given the one it would have had. Without colours of
// its own it brightens under the pointer and darkens while held - what every
// toolkit does, and what nobody has to be told.
uint32_t button_tint(const dai_node_desc &r, int state, uint32_t base) {
    if (state == 1) {
        if (r.button_hover.x || r.button_hover.y || r.button_hover.z)
            return pack_rgb(r.button_hover);
        return tint_mul(base, 1.18f);
    }
    if (state == 2) {
        if (r.button_press.x || r.button_press.y || r.button_press.z)
            return pack_rgb(r.button_press);
        return tint_mul(base, 0.78f);
    }
    return base;
}

}  // namespace daihud
