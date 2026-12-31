// Daidalos - render effects (include/dai_effects.h).
//
//   DAI_SHADER_DIR=shaders ./build/test_effects
//
//   [1] names, levels and texts are understood
//   [2] switched off, the picture is the one from before the effects existed
//   [3] occlusion shades corners and leaves open floor alone
//   [4] reflections show on a smooth floor and are spread out on a rough one
//   [5] a spot light casts shadows, and a resting one costs nothing
//   [6] edges are smoothed at rest and in motion, overlays are not, and a still
//       picture is repeatable
//   [7] depth of field blurs behind the focus only
//   [8] night vision greys what is dark
//   [10] all of it together survives resizing, two views and water

#include "effects_scene.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace effects_scene;

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

typedef std::vector<uint8_t> Picture;   // RGBA

struct Rect { uint32_t x, y, w, h; };

const Rect kOpenFloor = { 70, 76, 20, 8 };          // no wall or crate within a metre
const Rect kCrateFoot = { 60, 56, 12, 2 };          // where the crate stands on the floor
const Rect kFloorAtGlow = { 98, 58, 8, 4 };        // in front of the glowing block

dai_renderer *create_renderer(int msaa) {
    dai_render_desc desc = {};
    desc.width = kWidth;
    desc.height = kHeight;
    desc.shadow_size = 512;
    desc.msaa = msaa;
    desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) std::printf("renderer: %s\n", err);
    return r;
}

void set_effects(dai_renderer *r, const char *text) {
    dai_effects fx = {};
    int quality = DAI_QUALITY_MEDIUM;
    char err[128] = { 0 };
    CHECK(dai_effects_parse(text, &fx, &quality, err, sizeof(err)), "%s", err);
    dai_render_quality(r, quality);
    dai_render_effects(r, &fx);
}

Picture draw(dai_renderer *r, const Room &room, float side_step = 0.0f) {
    set_view(r, room, side_step);
    CHECK(dai_render_frame(r, room.parts.data(), (uint32_t)room.parts.size()) == DAI_OK, "frame: %s",
          dai_render_last_error(r));
    Picture px((size_t)dai_render_width(r) * dai_render_height(r) * 4);
    dai_render_readback(r, px.data(), px.size());
    return px;
}

Picture draw_with(dai_renderer *r, const Room &room, const char *effects) {
    set_effects(r, effects);
    return draw(r, room);
}

double mean(const Picture &px, const Rect &at, int channel) {
    double sum = 0;
    for (uint32_t y = at.y; y < at.y + at.h; ++y)
        for (uint32_t x = at.x; x < at.x + at.w; ++x) sum += px[((size_t)y * kWidth + x) * 4 + (size_t)channel];
    return sum / (at.w * at.h);
}

double brightness(const Picture &px, const Rect &at) {
    return (mean(px, at, 0) + mean(px, at, 1) + mean(px, at, 2)) / 3.0;
}

int largest_difference(const Picture &a, const Picture &b) {
    int worst = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i)
        if (i % 4 != 3) worst = std::max(worst, std::abs((int)a[i] - (int)b[i]));
    return worst;
}

const char *const kNone = "occlusion=off reflections=off spot_shadows=off antialias=off bloom=off";

void check_names() {
    std::printf("[1] names, levels, texts\n");
    dai_effects fx = {};
    dai_effects on = dai_effects_resolve(&fx, DAI_QUALITY_ULTRA);
    CHECK(on.occlusion == DAI_OCCLUSION_OFF && on.antialias == DAI_ANTIALIAS_OFF && on.spot_shadows == DAI_EFFECT_OFF,
          "a zeroed struct switches something on");
    fx.enabled = 1;
    const struct { int quality, occlusion, reflections, spots, antialias; } levels[] = {
        { DAI_QUALITY_LOW, DAI_OCCLUSION_OFF, DAI_EFFECT_OFF, DAI_EFFECT_OFF, DAI_ANTIALIAS_OFF },
        { DAI_QUALITY_MEDIUM, DAI_OCCLUSION_SSAO, DAI_EFFECT_OFF, DAI_EFFECT_ON, DAI_ANTIALIAS_FXAA },
        { DAI_QUALITY_HIGH, DAI_OCCLUSION_GTAO, DAI_EFFECT_OFF, DAI_EFFECT_ON, DAI_ANTIALIAS_TAA },
        { DAI_QUALITY_ULTRA, DAI_OCCLUSION_GTAO, DAI_EFFECT_ON, DAI_EFFECT_ON, DAI_ANTIALIAS_TAA },
    };
    for (const auto &l : levels) {
        on = dai_effects_resolve(&fx, l.quality);
        CHECK(on.occlusion == l.occlusion && on.reflections == l.reflections && on.spot_shadows == l.spots &&
              on.antialias == l.antialias, "level %d resolves wrongly", l.quality);
        CHECK(on.depth_of_field == DAI_EFFECT_OFF && on.night_vision == 0.0f, "level %d changes the look", l.quality);
    }
    int quality = DAI_QUALITY_LOW;
    char err[128] = { 0 };
    dai_effects parsed = {};
    CHECK(dai_effects_parse("quality=high, occlusion=ssao depth_of_field=on focus_distance=4.5", &parsed, &quality, err,
                            sizeof(err)), "%s", err);
    CHECK(quality == DAI_QUALITY_HIGH && parsed.enabled && parsed.occlusion == DAI_OCCLUSION_SSAO &&
          parsed.depth_of_field == DAI_EFFECT_ON && parsed.focus_distance == 4.5f, "text read wrongly");
    CHECK(dai_effects_parse("grain=0.5 look=lamplight vignette=0", &parsed, &quality, err, sizeof(err)), "%s", err);
    CHECK(parsed.warmth > 0 && parsed.vignette == 0.0f && parsed.grain > 0 && parsed.grain < 0.5f,
          "a look replaces what stands before it, what stands behind wins");
    for (int i = 0; dai_look_name(i); ++i) {
        const std::string text = std::string("look=") + dai_look_name(i);
        CHECK(dai_effects_parse(text.c_str(), &parsed, &quality, err, sizeof(err)), "%s: %s", text.c_str(), err);
    }
    for (const char *bad : { "look=shiny", "occlusion=lots", "bloom=1", "quality", "night_vision=dark" }) {
        dai_effects before = parsed;
        CHECK(!dai_effects_parse(bad, &parsed, &quality, err, sizeof(err)) && err[0], "accepted '%s'", bad);
        CHECK(!std::memcmp(&before, &parsed, sizeof(before)), "'%s' changed something", bad);
    }
}

bool read_reference(Picture *out) {
    const char *dir = std::getenv("DAI_TEST_DATA");
    const std::string path = std::string(dir ? dir : "tests/data") + "/effects_off.ppm";
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgb((size_t)kWidth * kHeight * 3);
    const bool ok = std::fscanf(f, "P6 %u %u 255", &w, &h) == 2 && std::fgetc(f) != EOF && w == kWidth &&
                    h == kHeight && std::fread(rgb.data(), 1, rgb.size(), f) == rgb.size();
    std::fclose(f);
    out->assign((size_t)kWidth * kHeight * 4, 255);
    for (size_t i = 0; i < rgb.size(); ++i) (*out)[i / 3 * 4 + i % 3] = rgb[i];
    return ok;
}

void check_off(dai_renderer *r, const Room &room) {
    std::printf("[2] off is the old picture\n");
    Picture reference;
    const bool found = read_reference(&reference);
    CHECK(found, "tests/data/effects_off.ppm is missing (run from the repository or set DAI_TEST_DATA)");
    if (!found) return;               // there is nothing to compare with
    dai_render_effects(r, nullptr);
    dai_render_quality(r, DAI_QUALITY_MEDIUM);
    const Picture off = draw(r, room);
    // drivers round differently, and an edge pixel may fall to the other side
    int moved = 0;
    for (size_t i = 0; i < off.size(); ++i) moved += std::abs((int)off[i] - (int)reference[i]) > 2;
    CHECK(moved <= (int)(kWidth * kHeight / 100), "%d values differ from the old renderer", moved);
    CHECK(largest_difference(off, draw_with(r, room, kNone)) == 0, "every effect off is not the same as no effects");
    set_effects(r, "quality=high");
    set_effects(r, "quality=low");
    const Picture low = draw(r, room);
    dai_render_effects(r, nullptr);
    CHECK(largest_difference(low, draw(r, room)) == 0, "the low level adds something");
}

void check_occlusion(dai_renderer *r, const Room &room) {
    std::printf("[3] occlusion\n");
    const Picture off = draw_with(r, room, kNone);
    for (const char *mode : { "ssao", "gtao" }) {
        const Picture on = draw_with(r, room, (std::string(kNone) + " occlusion=" + mode).c_str());
        const double foot = brightness(on, kCrateFoot) / brightness(off, kCrateFoot);
        const double open = brightness(on, kOpenFloor) / brightness(off, kOpenFloor);
        CHECK(foot < 0.95, "%s: the crate's foot keeps %.3f of its light", mode, foot);
        CHECK(open > 0.985 && open < 1.005, "%s: open floor keeps %.3f", mode, open);
    }
}

void check_reflections(dai_renderer *r, const Room &room) {
    std::printf("[4] reflections\n");
    const std::string on = std::string(kNone) + " reflections=on";
    const double gain = mean(draw_with(r, room, on.c_str()), kFloorAtGlow, 0) - mean(draw_with(r, room, kNone), kFloorAtGlow, 0);
    CHECK(gain > 4.0, "the glowing block adds %.1f red to the floor", gain);
    Room rough = room;
    rough.parts[0].material = make_material(r, 0.8f);
    const double spread = mean(draw_with(r, rough, on.c_str()), kFloorAtGlow, 0) - mean(draw_with(r, rough, kNone), kFloorAtGlow, 0);
    CHECK(spread < 0.5 * gain, "a rough floor gets %.1f red in one place, a smooth one %.1f", spread, gain);
}

void check_spot_shadow(dai_renderer *r, const Room &room) {
    std::printf("[5] spot shadows\n");
    const std::string on = std::string(kNone) + " spot_shadows=on";
    const Picture off = draw_with(r, room, kNone), shadowed = draw_with(r, room, on.c_str());
    const Rect behind_crate = { 44, 50, 10, 4 };     // the lamp stands on the other side
    const double kept = brightness(shadowed, behind_crate) / brightness(off, behind_crate);
    CHECK(kept < 0.9, "behind the crate %.3f of the light is left", kept);
    CHECK(std::fabs(brightness(shadowed, kOpenFloor) - brightness(off, kOpenFloor)) < 1.0, "the lit floor changed");

    const uint32_t resting = (draw(r, room), dai_render_last_draws(r));
    Room moved = room;
    moved.lamp.position.x += 0.1f;
    draw(r, moved);
    CHECK(dai_render_last_draws(r) == resting + 1, "a moved lamp draws %u, a resting one %u", dai_render_last_draws(r), resting);

    Room ghost = room;
    for (dai_render_instance &part : ghost.parts) part.flags |= DAI_RI_NO_SHADOW;
    set_effects(r, kNone);
    const Picture ghost_off = draw(r, ghost);
    CHECK(largest_difference(ghost_off, draw_with(r, ghost, on.c_str())) == 0, "NO_SHADOW parts cast a shadow");
}

int changed_pixels(const Picture &a, const Picture &b, int least) {
    int n = 0;
    for (size_t i = 0; i < a.size(); i += 4) n += std::abs((int)a[i] - (int)b[i]) >= least;
    return n;
}

// The far away camera is a cut: nothing from before is left in the pictures.
Picture rest(dai_renderer *r, const Room &room, int frames) {
    draw(r, room, 3.0f);
    Picture px;
    for (int i = 0; i < frames; ++i) px = draw(r, room);
    return px;
}

double mean_difference(const Picture &a, const Picture &b) {
    double sum = 0;
    for (size_t i = 0; i < a.size(); ++i) sum += std::abs((int)a[i] - (int)b[i]);
    return sum / (double)a.size();
}

// A camera that walks into its place arrives with a picture nearly as clean as
// one that has always stood there, not with that of a single frame.
void check_motion(dai_renderer *r, const Room &room, const Picture &single, const Picture &rested) {
    const int steps = 24;
    draw(r, room, 3.0f);
    Picture arrived;
    for (int i = steps; i >= 0; --i) arrived = draw(r, room, 0.02f * (float)i);
    const double moving = mean_difference(arrived, rested), one = mean_difference(single, rested);
    CHECK(moving < one * 0.8, "in motion the picture is off by %.3f, a single one by %.3f", moving, one);
}

void check_still(dai_renderer *r, const Room &room, const Picture &single) {
    draw(r, room, 0.5f);
    set_view(r, room, 0.0f);
    Picture stills[2];
    for (Picture &px : stills) {
        CHECK(dai_render_still(r, room.parts.data(), (uint32_t)room.parts.size()) == DAI_OK, "still failed");
        px.resize(single.size());
        dai_render_readback(r, px.data(), px.size());
    }
    CHECK(largest_difference(stills[0], stills[1]) == 0, "a photo depends on what was drawn before");
    CHECK(largest_difference(stills[0], single) > 3, "a photo is one unfinished frame");
}

void check_antialias(dai_renderer *r, const Room &room) {
    std::printf("[6] edge smoothing\n");
    const std::string fxaa = std::string(kNone) + " antialias=fxaa", taa = std::string(kNone) + " antialias=taa";
    const Picture raw = draw_with(r, room, kNone), smooth = draw_with(r, room, fxaa.c_str());
    const int blended = changed_pixels(raw, smooth, 6);
    CHECK(blended > 8 && blended < 400, "fxaa blends %d pixels", blended);
    CHECK(std::fabs(brightness(smooth, kOpenFloor) - brightness(raw, kOpenFloor)) < 0.6, "fxaa changes flat floor");

    set_effects(r, taa.c_str());
    const Picture first = rest(r, room, 1);
    CHECK(largest_difference(first, smooth) == 0, "the first resting frame is not the fxaa picture");
    const Picture rested = rest(r, room, 24);
    CHECK(largest_difference(rested, first) > 3, "resting changes nothing");
    CHECK(largest_difference(rested, rest(r, room, 24)) == 0, "the same rest gives another picture");
    check_motion(r, room, first, rested);
    check_still(r, room, first);

    // lines are drawn after smoothing: one pixel wide stays one pixel wide
    const float line[6] = { -3, 1.7f, 0, 3, 1.7f, 0 };
    dai_render_lines(r, line, 2, 0, 1, 0, 1);
    const Picture lined = rest(r, room, 6);
    dai_render_lines(r, nullptr, 0, 0, 0, 0, 0);
    int green = 0;
    for (size_t i = 0; i < lined.size(); i += 4) green += lined[i + 1] == 255 && lined[i] == 0 && lined[i + 2] == 0;
    CHECK(green >= (int)kWidth - 2, "%d pure pixels of the line are left", green);
}

// Black and white specks: next to them every colour looks like it belongs there.
dai_material specks(dai_renderer *r) {
    const uint32_t size = 64;
    std::vector<uint8_t> px(size * size * 4, 255);
    for (uint32_t i = 0; i < size * size; ++i)
        px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = (i * 2654435761u >> 28) < 8 ? 0 : 255;
    dai_material_desc d = dai_material_desc_default();
    d.base_color_tex = dai_render_texture_create(r, px.data(), size, size, DAI_TEXTURE_COLOR_MAP);
    return dai_render_material_create(r, &d);
}

// Something hangs in front of the camera and is gone a moment later.
void check_moving_figure(dai_renderer *r, const Room &room) {
    std::printf("[6b] nothing drags behind a moving figure\n");
    set_effects(r, (std::string(kNone) + " antialias=taa").c_str());
    Room bare = room;
    dai_render_instance wall = dai_render_instance_default();
    wall.mesh = DAI_MESH_BOX;
    wall.position = { 0, 1, -1 };
    wall.scale = { 4, 3, 0.05f };
    wall.material = specks(r);
    bare.parts.push_back(wall);
    Room crowded = bare;
    dai_render_instance figure = wall;
    figure.position.z += 1.5f;
    figure.scale = { 0.5f, 0.5f, 0.05f };
    figure.material = 0;
    figure.color = { 0.8f, 0.2f, 0.2f };
    figure.emissive = 0.6f;
    figure.flags |= DAI_RI_NO_SHADOW;
    crowded.parts.push_back(figure);
    const Picture with = rest(r, crowded, 16), after = draw(r, bare);
    const auto red = [](const Picture &p) {
        int n = 0;
        for (size_t i = 0; i < p.size(); i += 4) n += (int)p[i] - (int)p[i + 1] > 12;
        return n;
    };
    const int before = red(rest(r, bare, 1)), covered = red(with) - before, stayed = red(after) - before;
    // its smoothed outline counts as the wall behind it and fades instead
    CHECK(covered > 300 && stayed < covered / 6, "%d of %d pixels still show the figure", stayed, covered);
}

double contrast(const Picture &px, const Rect &at) {
    double worst = 0;
    for (uint32_t y = at.y; y < at.y + at.h; ++y)
        for (uint32_t x = at.x; x + 1 < at.x + at.w; ++x) {
            const size_t i = ((size_t)y * kWidth + x) * 4;
            worst = std::max(worst, (double)std::abs((int)px[i] - (int)px[i + 4]));
        }
    return worst;
}

void check_depth_of_field(dai_renderer *r, const Room &room) {
    std::printf("[7] depth of field\n");
    const std::string near_focus = std::string(kNone) + " depth_of_field=on focus_range=2 blur_size=30 focus_distance=1.5";
    const std::string far_focus = std::string(kNone) + " depth_of_field=on focus_range=2 blur_size=30 focus_distance=20";
    const Rect crate_edge = { 52, 42, 12, 10 };
    const Picture sharp = draw_with(r, room, kNone), blurred = draw_with(r, room, near_focus.c_str());
    CHECK(contrast(blurred, crate_edge) < 0.6 * contrast(sharp, crate_edge), "the crate's edge: %.0f, sharp %.0f",
          contrast(blurred, crate_edge), contrast(sharp, crate_edge));
    CHECK(largest_difference(sharp, draw_with(r, room, far_focus.c_str())) <= 1, "something in front of the focus is blurred");
}

double saturation(const Picture &px, const Rect &at) {
    const double red = mean(px, at, 0), green = mean(px, at, 1), blue = mean(px, at, 2);
    const double high = std::fmax(red, std::fmax(green, blue)), low = std::fmin(red, std::fmin(green, blue));
    return (high - low) / std::fmax(high, 1.0);
}

void check_night_vision(dai_renderer *r, Room room) {
    std::printf("[8] night vision\n");
    room.lamp.intensity = 0.0f;
    room.parts[2].color = { 0.10f, 0.02f, 0.01f };
    const Rect crate = { 60, 44, 10, 10 }, glow = { 100, 44, 6, 8 };
    const Picture day = draw_with(r, room, kNone);
    const Picture night = draw_with(r, room, (std::string(kNone) + " night_vision=1").c_str());
    CHECK(saturation(night, crate) < 0.7 * saturation(day, crate), "dark red stays %.2f saturated, was %.2f",
          saturation(night, crate), saturation(day, crate));
    CHECK(std::fabs(mean(night, glow, 0) - mean(day, glow, 0)) < 3.0, "a bright block changed");
}

void check_together(dai_renderer *r, const Room &room) {
    std::printf("[10] everything at once\n");
    const char *const all = "quality=ultra depth_of_field=on night_vision=0.5";
    dai_water_desc water = {};
    water.level = 0.05f;
    water.min_x = water.min_z = 2.0f;
    water.max_x = water.max_z = 6.0f;
    dai_render_water(r, &water);
    dai_postfx fx = {};
    fx.enabled = 1;
    fx.vignette = 0.5f;
    dai_render_postfx(r, &fx);
    for (uint32_t scale = 1; scale <= 2; ++scale) {
        CHECK(dai_render_resize(r, kWidth * scale + 1, kHeight * scale) == DAI_OK, "resize failed");
        draw_with(r, room, all);
        dai_render_camera2(r, { 3, 2, 3 }, { 0, 0, 0 }, { 0, 1, 0 }, 50);
        dai_render_world_clip(r, 0, 0, 70, 90);
        dai_render_world_clip2(r, 80, 0, 80, 90);
        draw(r, room);
        dai_render_world_clip(r, 0, 0, 0, 0);
        draw(r, room);
    }
    dai_render_water(r, nullptr);
    dai_render_postfx(r, nullptr);
    CHECK(dai_render_resize(r, kWidth, kHeight) == DAI_OK, "resize failed");
}

} // namespace

int main() {
    check_names();
    for (int msaa : { 4, 1 }) {
        dai_renderer *r = create_renderer(msaa);
        if (!r) return 1;
        std::printf("-- %s, %dx multisampling\n", dai_render_device_name(r), msaa);
        const Room room = build(r);
        if (msaa == 4) check_off(r, room);
        check_occlusion(r, room);
        check_reflections(r, room);
        check_spot_shadow(r, room);
        if (msaa == 1) check_antialias(r, room);
        check_moving_figure(r, room);
        check_depth_of_field(r, room);
        check_night_vision(r, room);
        check_together(r, room);
        dai_render_destroy(r);
    }
    std::printf("%d checks, %d failures\n", g_pass + g_fail, g_fail);
    return g_fail ? 1 : 0;
}
