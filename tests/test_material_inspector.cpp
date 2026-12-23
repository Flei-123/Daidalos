// The inspector of a .daimat, used the way a person does: pick the file, press
// Save - and everything the panel does not show has to survive that.
//
//   ./build/test_material_inspector

#include "dai_doc.h"
#include "dai_editor.h"
#include "dai_editor_ui.h"
#include "dai_font.h"
#include "dai_material.h"
#include "dai_ui.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const float WIDTH = 1600, HEIGHT = 1400;

const char *const MATERIAL =
    "daidalos-material 1\n"
    "# scanned in the old quarry\n"
    "color 0.5 0.25 0.125\n"
    "roughness 0.75\n"
    "base_color_map textures/rock_basecolor.png\n"
    "triplanar 1\n"
    "triplanar_scale 1.5\n"
    "mirror 0.25\n"
    "detail_map textures/grit_detail.png\n"
    "detail_repeat 12\n"
    "anti_tile 1\n"
    "from_a_newer_editor 7\n";

std::string g_file = MATERIAL;
int g_writes = 0;

uint32_t read_asset(const char *, char *out, uint32_t max, void *) {
    std::snprintf(out, max, "%s", g_file.c_str());
    return (uint32_t)std::strlen(out);
}
int write_asset(const char *, const char *text, void *) {
    g_file = text;
    ++g_writes;
    return 1;
}

struct Panels {
    dai_ui *ui;
    dai_editor_ui *panels;

    void frame(float x, float y, int down) {
        dai_ui_input in{};
        in.mouse_x = x; in.mouse_y = y; in.mouse_down = down;
        dai_ui_begin(ui, WIDTH, HEIGHT, &in);
        dai_editor_ui_frame(panels, WIDTH, HEIGHT);
        dai_ui_end(ui);
    }
    // The middle of the first text that starts like this.
    bool find(const char *text, float *x, float *y) {
        dai_ui_text_record(ui, 1);
        frame(-1, -1, 0);
        dai_ui_text_rec rec;
        for (uint32_t i = 0; i < dai_ui_text_record_count(ui); ++i) {
            if (!dai_ui_text_record_at(ui, i, &rec) || std::strncmp(rec.text, text, std::strlen(text))) continue;
            *x = rec.x + rec.w * 0.5f;
            *y = rec.y + rec.h * 0.5f;
            return true;
        }
        return false;
    }
    bool click(const char *text) {
        float x = 0, y = 0;
        if (!find(text, &x, &y)) return false;
        frame(x, y, 0); frame(x, y, 1); frame(x, y, 0); frame(x, y, 0);
        return true;
    }
};

void test_save_keeps_the_file(Panels &p) {
    CHECK(p.click("rock"), "the material is not in the browser");
    float x, y;
    for (const char *row : { "Detail Repeat", "Detail Strength", "Hide the repeat", "Tiling (m)" })
        CHECK(p.find(row, &x, &y), "the inspector has no row \"%s\"", row);
    CHECK(p.click("Save material") && g_writes == 1, "Save wrote %d times", g_writes);
    dai_matfile before, after;
    dai_matfile_from_text(&before, MATERIAL, std::strlen(MATERIAL));
    CHECK(dai_matfile_from_text(&after, g_file.c_str(), g_file.size()) == DAI_OK, "Save broke the file");
    char a[2048], b[2048];
    dai_matfile_to_text_full(&before, a, sizeof(a));
    dai_matfile_to_text_full(&after, b, sizeof(b));
    CHECK(!std::strcmp(a, b), "Save changed the material:\n%s\n%s", a, b);
    for (const char *kept : { "# scanned in the old quarry\n", "from_a_newer_editor 7\n" })
        CHECK(g_file.find(kept) != std::string::npos, "Save threw away \"%s\"", kept);
}

}  // namespace

int main() {
    char err[256] = { 0 };
    dai_font *font = dai_font_load("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 18.0f, nullptr, 0, err, sizeof(err));
    CHECK(font != nullptr, "no font: %s", err);
    dai_config config{};
    config.tick_hz = 60; config.max_bodies = 16; config.physics_threads = 1;
    dai_world *world = nullptr;
    CHECK(dai_create(&config, &world) == DAI_OK, "no world");
    if (g_fail) return 1;
    dai_scene *scene = dai_scene_create(world);
    dai_doc *doc = dai_doc_create();
    dai_doc_sync *sync = dai_doc_sync_create(doc, scene);
    dai_editor *editor = dai_editor_create(doc, sync);
    Panels p = { dai_ui_create(font, 0), nullptr };
    p.panels = dai_editor_ui_create(editor, p.ui);
    const char *const assets[] = { "rock.daimat" };
    dai_editor_ui_asset_list(p.panels, assets, 1);
    dai_editor_ui_file_host(p.panels, read_asset, write_asset, nullptr);
    test_save_keeps_the_file(p);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
