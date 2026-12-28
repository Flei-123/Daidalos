// gui.* calls of behaviours plus the document's HUD, drawn after the world.
#include "game_state.hpp"
#include "screen_views.hpp"
#include "dai_hud.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace daigame {
namespace {

// Sizes of a game are meant for a picture this high; on a taller one they grow with it.
float growth_at(float height) { return std::max(1.0f, height / 1080.0f); }

static const char *hud_resolve(const char *text, void *) {
    static char buf[256];
    return dai_strings_resolve(state().strings, text, buf, sizeof(buf));
}

static void ask_for(GuiCmd c) {
    c.screen = state().gui_screen;
    state().gui_cmds.push_back(c);
}

static uint32_t rt_gui_col(double v) {
    if (!(v >= 0.0)) return 0xFFFFFFFFu;
    if (v > 4294967295.0) return 0xFFFFFFFFu;
    return (uint32_t)v;
}
static void rt_gui_text(double x, double y, const char *t, double size, double rgba, void *) {
    GuiCmd c{}; c.kind = 0; c.x = (float)x; c.y = (float)y;
    c.size = size > 0 ? (float)size : 24.0f; c.color = rt_gui_col(rgba); c.text = hud_resolve(t ? t : "", nullptr);
    ask_for(c);
}
static void rt_gui_rect(double x, double y, double w, double h, double rgba, void *) {
    GuiCmd c{}; c.kind = 1; c.x = (float)x; c.y = (float)y; c.w = (float)w; c.h = (float)h;
    c.color = rt_gui_col(rgba);
    ask_for(c);
}
static void rt_gui_image(double x, double y, double w, double h, const char *path,
                         double rgba, void *) {
    GuiCmd c{}; c.kind = 2; c.x = (float)x; c.y = (float)y; c.w = (float)w; c.h = (float)h;
    c.color = rt_gui_col(rgba); c.text = path ? path : "";
    ask_for(c);
}
static int rt_gui_button(double, double, double, double, const char *, void *) {
    return 0;   /* a game reads the mouse itself; no pointer UI in the runtime */
}
static void rt_gui_size(double *w, double *h, void *) {
    float width = state().gui_w, height = state().gui_h;
    dai_node_desc r{};
    if (state().gui_screen != DAI_INVALID_NODE && dai_doc_get(state().doc, state().gui_screen, &r) == DAI_OK) {
        uint32_t across = 0, down = 0;
        screen_size(r, &across, &down);
        width = (float)across;
        height = (float)down;
    }
    if (w) *w = width;
    if (h) *h = height;
}
static int rt_gui_screen(const char *name, void *) {
    State &g = state();
    g.gui_screen = DAI_INVALID_NODE;
    if (!name || !name[0]) return 1;
    dai_node_desc r{};
    const dai_node node = dai_doc_find(g.doc, name);
    if (node == DAI_INVALID_NODE || dai_doc_get(g.doc, node, &r) != DAI_OK || !r.screen) return 0;
    g.gui_screen = node;
    return 1;
}
static double rt_gui_text_width(const char *t, double size, void *) {
    const double base = state().ui && dai_ui_text_height(state().ui) > 0.0f ? dai_ui_text_height(state().ui) : 13.0;
    if (!t) return 0.0;
    const char *words = hud_resolve(t, nullptr);
    if (!state().ui) return std::strlen(words) * 0.6 * size;
    return dai_ui_text_width(state().ui, words) * size / base;
}
static dai_script_gui_host g_gui_host = {
    rt_gui_text, rt_gui_rect, rt_gui_image, rt_gui_button, rt_gui_size, nullptr, rt_gui_text_width, rt_gui_screen
};

// Under assets/, where the exporter puts everything from the project's asset
// folder - the same prefix the script loader uses.
const std::string STRINGS_FOLDER = "assets/Strings/", STRINGS_ENDING = ".daistr";

// The table of a project that never picked a language, "" without any: the
// first one, the same rule as the editor's preview.
std::string first_string_table() {
    const uint32_t STRIDE = DAI_VFS_PATH_MAX, count = dai_vfs_list(nullptr, 0, STRIDE);
    std::vector<char> paths((size_t)count * STRIDE);
    dai_vfs_list(paths.data(), count, STRIDE);
    for (uint32_t i = 0; i < count; ++i) {
        const std::string path = &paths[(size_t)i * STRIDE];
        const size_t ending = path.rfind(STRINGS_ENDING);
        if (path.compare(0, STRINGS_FOLDER.size(), STRINGS_FOLDER) == 0 && ending != std::string::npos &&
            ending + STRINGS_ENDING.size() == path.size()) return path;
    }
    return std::string();
}

}  // namespace

// The exported game reads its string table out of the pack, like everything
// else: dai_vfs, not the file system. A game that looks for Assets/Strings on
// the player's disk is a game that has no strings on the player's disk.
void load_strings(const std::string &language) {
    if (!state().strings) state().strings = dai_strings_create();
    const std::string path = language.empty() ? first_string_table() : STRINGS_FOLDER + language + STRINGS_ENDING;
    if (path.empty()) return;
    size_t n = 0;
    void *bytes = dai_vfs_read(path.c_str(), &n);
    if (!bytes || !n) { log("no string table %s", path.c_str()); return; }
    char err[256] = { 0 };
    if (dai_strings_parse(state().strings, (const char *)bytes, n, err, sizeof(err)) != DAI_OK)
        log("string table %s: %s", path.c_str(), err);
    else
        log("string table %s: %u entries", path.c_str(), (unsigned)dai_strings_count(state().strings));
    dai_vfs_free(bytes);
}

namespace {

void draw_asked_for(dai_ui *ui, dai_node screen) {
    const float base = dai_ui_text_height(ui) > 0.0f ? dai_ui_text_height(ui) : 13.0f;
    for (const GuiCmd &c : state().gui_cmds) {
        if (c.screen != screen) continue;
        if (c.kind == 1) {
            dai_ui_rect(ui, c.x, c.y, c.w, c.h, c.color);
        } else if (c.kind == 0) {
            const float k = c.size / base;
            // the shadow first: white text on a bright wall is unreadable without it
            dai_ui_text_scaled(ui, c.x + 1.0f, c.y + 1.0f, c.text.c_str(), 0xB0000000u, k);
            dai_ui_text_scaled(ui, c.x, c.y, c.text.c_str(), c.color, k);
        }
    }
}

UiPicture copy_of(dai_ui *ui) {
    UiPicture out;
    const dai_ui_draw *draws = nullptr;
    const uint32_t count = dai_ui_draws(ui, &draws);
    for (uint32_t i = 0; i < count; ++i) {
        if (!draws[i].vertices || !draws[i].count) continue;
        out.vertices.insert(out.vertices.end(), draws[i].vertices, draws[i].vertices + draws[i].count);
        out.counts.push_back(draws[i].count);
        out.textures.push_back(draws[i].texture);
    }
    return out;
}

}  // namespace

UiPicture lay_out_ui(dai_node screen, float w, float h) {
    State &g = state();
    if (!g.ui || !g.renderer || !g.doc) return UiPicture();
    const dai_ui_input nobody{};      // no pointer, no keys: a HUD is drawn, not operated
    const float grown = screen == DAI_INVALID_NODE ? growth_at(h) : 1.0f;
    w /= grown;
    h /= grown;
    dai_ui_scale_set(g.ui, grown);
    dai_ui_begin(g.ui, w, h, &nobody);
    if (screen == DAI_INVALID_NODE) {
        g.gui_w = w; g.gui_h = h;
        dai_hud_draw(g.ui, g.doc, 0.0f, 0.0f, w, h, 1.0f, hud_resolve, nullptr);
    } else {
        dai_hud_draw_screen(g.ui, g.doc, screen, w, h, hud_resolve, nullptr);
    }
    draw_asked_for(g.ui, screen);
    dai_ui_end(g.ui);
    return copy_of(g.ui);
}

// An empty picture is sent too: the renderer keeps the last one until it is told.
void draw_ui(const UiPicture &ui) {
    dai_render_ui(state().renderer, ui.vertices.data(), (uint32_t)ui.vertices.size(), ui.counts.data(),
                  ui.textures.data(), (uint32_t)ui.counts.size());
}

void set_picture_size(int w, int h) {
    state().gui_w = (float)w / growth_at((float)h);
    state().gui_h = (float)h / growth_at((float)h);
}

const dai_script_gui_host *gui_host() { return &g_gui_host; }

}  // namespace daigame
