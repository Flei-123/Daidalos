// Which rectangle each node drew, and the host hooks the HUD reads through.
#include "hud_internal.hpp"

namespace {

using daihud::Rect;

std::vector<Rect> g_hud_rects;
std::vector<Rect> g_hud_rects_prev;
// The HUD is drawn more than once per frame now - once over the Scene view so
// it can be edited where the rest of the scene is edited, once into the Game
// view because that is what the player sees. Both have to end up in the SAME
// list, or the second call throws the first one's rectangles away and half the
// UI stops being clickable depending on which panel is open.
bool g_hud_frame_open = false;
// Set by the host around the draw that is being EDITED (the Scene view's).
int g_hud_editable = 0;
dai_hud_var_fn   g_hud_var = nullptr;
void            *g_hud_var_user = nullptr;
dai_hud_image_fn g_hud_image = nullptr;
void            *g_hud_image_user = nullptr;

}  // namespace

void dai_hud_editable(int on) { g_hud_editable = on ? 1 : 0; }

void dai_hud_frame(void) { g_hud_frame_open = false; }

// What is under the pointer, topmost first: a later node draws over an earlier
// one, so the search runs backwards. Uses the PREVIOUS frame's rectangles -
// the current frame's are still being built when input is read.
int dai_hud_pick(float mx, float my, dai_node *out) {
    for (size_t i = g_hud_rects_prev.size(); i-- > 0; ) {
        const Rect &r = g_hud_rects_prev[i];
        if (!r.editable) continue;
        if (r.w <= 0.0f || r.h <= 0.0f) continue;
        if (mx < r.x - 2.0f || mx >= r.x + r.w + 2.0f) continue;
        if (my < r.y - 2.0f || my >= r.y + r.h + 2.0f) continue;
        if (out) *out = r.n;
        return 1;
    }
    return 0;
}

// Every rectangle a node has, oldest first. `index` 0 is its Image, 1 its
// Text - or 0 is the Text when there is no Image. Returns 0 past the end, so
// a caller loops until it stops.
int dai_hud_rect_nth(dai_node n, int index, int *kind,
                     float *x, float *y, float *w, float *h) {
    int seen = 0;
    for (const Rect &r : g_hud_rects_prev) {
        if (r.n != n || !r.editable) continue;
        if (seen++ != index) continue;
        if (kind) *kind = r.kind;
        if (x) *x = r.x;
        if (y) *y = r.y;
        if (w) *w = r.w;
        if (h) *h = r.h;
        return 1;
    }
    return 0;
}

int dai_hud_rect_of(dai_node n, float *x, float *y, float *w, float *h) {
    for (const Rect &r : g_hud_rects_prev) {
        if (r.n != n || !r.editable) continue;
        if (x) *x = r.x;
        if (y) *y = r.y;
        if (w) *w = r.w;
        if (h) *h = r.h;
        return 1;
    }
    return 0;
}

void dai_hud_vars(dai_hud_var_fn fn, void *user) { g_hud_var = fn; g_hud_var_user = user; }

void dai_hud_images(dai_hud_image_fn fn, void *user) {
    g_hud_image = fn; g_hud_image_user = user;
}

namespace daihud {

void begin_draw() {
    if (g_hud_frame_open) return;
    g_hud_rects_prev.swap(g_hud_rects);
    g_hud_rects.clear();
    g_hud_frame_open = true;
}

void add_rect(dai_node n, int kind, float x, float y, float w, float h) {
    g_hud_rects.push_back(Rect{ n, kind, g_hud_editable, x, y, w, h });
}

bool image_texture(const char *path, uint32_t *tex, float *w, float *h) {
    if (!g_hud_image) return false;
    *tex = g_hud_image(path, w, h, g_hud_image_user);
    return true;
}

// ---- {variables} in a label -----------------------------------------
// "Points: {score}" is the thing every HUD wants and the thing every engine
// makes you write a script for. The host resolves the name against the
// script running on THAT node; anything it does not know is left standing,
// so in the editor you see the placeholder where the number will be.
void expand_vars(dai_node n, const char *src, std::string &out) {
    out.clear();
    for (size_t i = 0; src[i]; ) {
        if (src[i] != '{') { out += src[i++]; continue; }
        size_t j = i + 1;
        while (src[j] && src[j] != '}' && src[j] != '{' && j - i < 64) ++j;
        if (src[j] != '}' || j == i + 1) { out += src[i++]; continue; }
        std::string name(src + i + 1, src + j);
        char val[128] = { 0 };
        if (g_hud_var && g_hud_var(n, name.c_str(), val, sizeof(val), g_hud_var_user)) {
            out += val;
        } else {
            out.append(src + i, src + j + 1);   // unknown: leave it visible
        }
        i = j + 1;
    }
}

}  // namespace daihud
