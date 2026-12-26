// gui.* calls of behaviours plus the document's HUD, drawn after the world.
#include "game_state.hpp"
#include "dai_hud.h"

#include <cstdio>
#include <cstring>

namespace daigame {
namespace {

static const char *hud_resolve(const char *text, void *) {
    static char buf[256];
    return dai_strings_resolve(state().strings, text, buf, sizeof(buf));
}

static uint32_t rt_gui_col(double v) {
    if (!(v >= 0.0)) return 0xFFFFFFFFu;
    if (v > 4294967295.0) return 0xFFFFFFFFu;
    return (uint32_t)v;
}
static void rt_gui_text(double x, double y, const char *t, double size, double rgba, void *) {
    GuiCmd c{}; c.kind = 0; c.x = (float)x; c.y = (float)y;
    c.size = size > 0 ? (float)size : 24.0f; c.color = rt_gui_col(rgba); c.text = t ? t : "";
    state().gui_cmds.push_back(c);
}
static void rt_gui_rect(double x, double y, double w, double h, double rgba, void *) {
    GuiCmd c{}; c.kind = 1; c.x = (float)x; c.y = (float)y; c.w = (float)w; c.h = (float)h;
    c.color = rt_gui_col(rgba);
    state().gui_cmds.push_back(c);
}
static void rt_gui_image(double x, double y, double w, double h, const char *path,
                         double rgba, void *) {
    GuiCmd c{}; c.kind = 2; c.x = (float)x; c.y = (float)y; c.w = (float)w; c.h = (float)h;
    c.color = rt_gui_col(rgba); c.text = path ? path : "";
    state().gui_cmds.push_back(c);
}
static int rt_gui_button(double, double, double, double, const char *, void *) {
    return 0;   /* a game reads the mouse itself; no pointer UI in the runtime */
}
static void rt_gui_size(double *w, double *h, void *) {
    if (w) *w = state().gui_w;
    if (h) *h = state().gui_h;
}
static double rt_gui_text_width(const char *t, double size, void *) {
    const double base = state().ui && dai_ui_text_height(state().ui) > 0.0f ? dai_ui_text_height(state().ui) : 13.0;
    if (!state().ui || !t) return t ? std::strlen(t) * 0.6 * size : 0.0;
    return dai_ui_text_width(state().ui, t) * size / base;
}
static dai_script_gui_host g_gui_host = {
    rt_gui_text, rt_gui_rect, rt_gui_image, rt_gui_button, rt_gui_size, nullptr, rt_gui_text_width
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

void draw_hud(float w, float h) {
    dai_renderer *r = state().renderer;
    if (!state().ui || !r || !state().doc) return;
    dai_ui_input uin{};      // no pointer, no keys: a HUD is drawn, not operated
    state().gui_w = w; state().gui_h = h;
    dai_ui_begin(state().ui, w, h, &uin);
    dai_hud_draw(state().ui, state().doc, 0.0f, 0.0f, w, h, 1.0f, hud_resolve, nullptr);
    // ...and what the behaviours asked for, on top of it.
    if (!state().gui_cmds.empty()) {
        const float base = dai_ui_text_height(state().ui) > 0.0f ? dai_ui_text_height(state().ui) : 13.0f;
        for (const GuiCmd &c : state().gui_cmds) {
            if (c.kind == 1) {
                dai_ui_rect(state().ui, c.x, c.y, c.w, c.h, c.color);
            } else if (c.kind == 0) {
                float k = c.size / base;
                /* the shadow first: white text on a bright wall is unreadable
                 * without it, and a HUD that cannot be read is not a HUD */
                dai_ui_text_scaled(state().ui, c.x + 1.0f, c.y + 1.0f, c.text.c_str(), 0xB0000000u, k);
                dai_ui_text_scaled(state().ui, c.x, c.y, c.text.c_str(), c.color, k);
            }
        }
    }
    dai_ui_end(state().ui);
    const dai_ui_draw *draws = nullptr;
    uint32_t nb = dai_ui_draws(state().ui, &draws);
    std::vector<dai_ui_vertex> verts;
    std::vector<uint32_t> counts;
    std::vector<dai_texture> texes;
    for (uint32_t i = 0; i < nb; ++i) {
        if (!draws[i].vertices || !draws[i].count) continue;
        verts.insert(verts.end(), draws[i].vertices, draws[i].vertices + draws[i].count);
        counts.push_back(draws[i].count);
        texes.push_back(draws[i].texture);
    }
    if (!counts.empty())
        dai_render_ui(r, verts.data(), (uint32_t)verts.size(),
                      counts.data(), texes.data(), (uint32_t)counts.size());
}

const dai_script_gui_host *gui_host() { return &g_gui_host; }

}  // namespace daigame
