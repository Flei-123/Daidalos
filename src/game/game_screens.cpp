// Screens in the scene (docs/SCREENS.md): each wears a material of its own that shows
// a display, and the picture on it is taken anew when it is due and somebody sees it.
// Screens with the same source, size and nothing else on them share one picture.
#include "mirrors.hpp"
#include "screen_views.hpp"

#include "dai_baked_light.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace daigame {
namespace {

const float SCREEN_WHITE = 0.92f;           // how bright white comes out on screen
const float SHAPE_ROUGHNESS = 0.25f;
const uint32_t TUBE_DETAIL = 4;             // display pixels per line, or the lines of a tube cannot be drawn
const uint32_t TUBE_HEIGHT = 960;

// A screen whose picture is due.
struct Due {
    WornScreen *worn;
    dai_node_desc record;
    UiPicture ui;
    bool taken = false;
};

std::string key_of(const dai_node_desc &r) {
    char key[512];
    std::snprintf(key, sizeof(key), "%s|%s|%d|%d|%d|%d", r.asset, r.screen_material, r.screen_mirror, r.screen_width, r.screen_height, r.screen_tube > 0);
    return key;
}

dai_texture make_display(const dai_node_desc &r, const WornScreen &worn) {
    uint32_t width = 0, height = 0;
    screen_size(r, &width, &height);
    if (r.screen_mirror) width = mirror_width(pane_in_world(worn.node, worn.pane), height);
    const uint32_t detail = r.screen_tube > 0 ? std::min(TUBE_DETAIL, std::max(TUBE_HEIGHT / height, 1u)) : 1;
    return dai_render_display_create(state().renderer, width * detail, height * detail, SCREEN_WHITE);
}

// The model's own screen, or all of it, in a material of this node alone.
std::vector<dai_render_part> take_screen_parts(const dai_node_desc &r, WornScreen *worn, dai_material_desc *look) {
    std::vector<dai_render_part> shining;
    worn->parts = model_parts(r.asset);
    for (dai_render_part &part : worn->parts) {
        if (r.screen_material[0] && std::strcmp(dai_render_material_name(state().renderer, part.material), r.screen_material)) continue;
        dai_material_surface surface{};
        dai_render_material_surface(state().renderer, part.material, &surface);
        look->base_color = surface.albedo;
        look->roughness = surface.roughness;
        shining.push_back(part);
    }
    if (shining.empty()) log("screen '%s': '%s' has no material '%s'", r.name, r.asset, r.screen_material);
    return shining;
}

void put_on(const std::vector<dai_render_part> &shining, WornScreen *worn) {
    for (dai_render_part &part : worn->parts)
        for (const dai_render_part &s : shining)
            if (part.material == s.material) part.material = worn->material;
}

void cut_glass(const dai_node_desc &r, WornScreen *worn) {
    std::vector<dai_render_part *> glass;
    for (dai_render_part &part : worn->parts)
        if (part.material == worn->material) glass.push_back(&part);
    if (!lay_mirror(glass, &worn->pane, &worn->glass)) log("mirror '%s': '%s' has no flat side", r.name, r.asset);
    worn->face.front = worn->pane.front;
}

void dress(const dai_node_desc &r, WornScreen *worn) {
    dai_material_desc look = dai_material_desc_default();
    look.base_color = dai_vec3{ 0, 0, 0 };
    look.roughness = SHAPE_ROUGHNESS;
    worn->name = "live screen " + std::to_string(worn->node);
    look.name = worn->name.c_str();
    std::vector<dai_render_part> shining;
    if (r.asset[0]) {
        shining = take_screen_parts(r, worn, &look);
        worn->face = read_screen_face(shining);
        if (r.screen_mirror) look.base_color = dai_vec3{ 0, 0, 0 };
    } else {
        // the built-in shapes have the first row of a picture at their feet
        look.uv_scale.y = -1;
        look.uv_offset.y = 1;
        if (r.screen_mirror) {
            look.uv_scale.x = -1;
            look.uv_offset.x = 1;
        }
    }
    if (r.screen_mirror) look.roughness = 1;            // its gloss is the picture
    worn->material = dai_render_material_create(state().renderer, &look);
    put_on(shining, worn);
    if (r.screen_mirror && !shining.empty()) cut_glass(r, worn);
    worn->display = make_display(r, *worn);
    dai_render_material_show(state().renderer, worn->name.c_str(), worn->display);
}

// Every frame: whenever the scene rebuilds the entity it wears its own look again.
void wear(const WornScreen &worn) {
    State &g = state();
    const dai_entity e = dai_doc_sync_entity(g.sync, worn.node);
    if (!e) return;
    if (worn.parts.empty()) dai_scene_set_material(g.scene, e, worn.material);
    else dai_scene_set_parts(g.scene, e, worn.parts.data(), (uint32_t)worn.parts.size());
}

void release(WornScreen *worn) {
    dai_renderer *r = state().renderer;
    if (r && worn->display) dai_render_texture_destroy(r, worn->display);
    if (r && worn->material) dai_render_material_destroy(r, worn->material);
    for (dai_mesh mesh : worn->glass)
        if (r) dai_render_mesh_destroy(r, mesh);
    *worn = WornScreen();
}

void take_off(WornScreen *worn) {
    State &g = state();
    dai_node_desc r{};
    const dai_entity e = dai_doc_sync_entity(g.sync, worn->node);
    if (e && dai_doc_get(g.doc, worn->node, &r) == DAI_OK) {
        const std::vector<dai_render_part> plain = model_parts(r.asset);
        if (worn->parts.empty()) dai_scene_set_material(g.scene, e, 0);
        else dai_scene_set_parts(g.scene, e, plain.data(), (uint32_t)plain.size());
        g.sync_changed = true;              // its own paint comes back with the next frame
    }
    release(worn);
}

bool seen(const WornScreen &worn, const Camera &camera) {
    const float width = (float)dai_render_width(state().renderer), height = (float)dai_render_height(state().renderer);
    const ScreenFace now = face_in_world(worn.node, worn.face);
    return now.known && screen_seen(now, camera, width, height);
}

// The number of the picture that belongs on a screen now.
long long picture_number(const dai_node_desc &r, double seconds, const WornScreen &worn) {
    if (r.screen_fps <= 0 || r.screen_mirror) return worn.shown + 1;
    const double ROUNDING = 1e-6;           // or a picture right on time would be late
    return (long long)std::floor(std::max(seconds, 0.0) * r.screen_fps + ROUNDING);
}

// A still has to show what its moment looks like, whatever was in sight before: only
// a game may go by the frame it drew last.
std::vector<Due> find_due(const Camera &camera, double seconds, bool still) {
    std::vector<Due> due;
    for (WornScreen &worn : state().screens) {
        dai_node_desc r{};
        if (dai_doc_get(state().doc, worn.node, &r) != DAI_OK) continue;
        const long long number = picture_number(r, seconds, worn);
        if (number == worn.shown || !seen(worn, camera)) continue;
        if (!still && dai_render_display_hidden(state().renderer, worn.display)) continue;
        worn.shown = number;
        due.push_back(Due{ &worn, r, UiPicture() });
    }
    return due;
}

bool same_picture(const Due &a, const Due &b) {
    if (a.record.screen_mirror || b.record.screen_mirror) return false;
    const dai_vec3 &p = a.record.screen_background, &q = b.record.screen_background;
    return a.ui.counts.empty() && b.ui.counts.empty() && !std::strcmp(a.record.screen_source, b.record.screen_source) &&
           a.record.screen_width == b.record.screen_width && a.record.screen_height == b.record.screen_height &&
           p.x == q.x && p.y == q.y && p.z == q.z;
}

bool view_of(const Due &due, const Camera &camera, ScreenView *out) {
    if (!due.record.screen_mirror) {
        *out = screen_view(due.record);
        return true;
    }
    uint32_t width = 0, height = 0;
    screen_size(due.record, &width, &height);
    return mirror_view(pane_in_world(due.worn->node, due.worn->pane), camera, height, out);
}

void take_picture(const Due &first, const std::vector<dai_screen_look> &looks, const Camera &camera, float alpha, uint32_t count) {
    State &g = state();
    ScreenView shown;
    if (!view_of(first, camera, &shown)) return;
    shown.view.number = (uint32_t)(first.worn - g.screens.data());
    ++g.times.screen_pictures;
    if (shown.view.scene && !shown.view.alone) draw_particles(shown.camera, alpha);
    draw_ui(first.ui);
    const dai_render_instance *instances = shown.view.alone ? shown.own.data() : g.instances.data();
    const uint32_t n = shown.view.alone ? (uint32_t)shown.own.size() : count;
    if (dai_render_side_view(g.renderer, &shown.view, instances, shown.view.scene ? n : 0, looks.data(), (uint32_t)looks.size()) != DAI_OK)
        log("screen '%s': %s", first.record.name, dai_render_last_error(g.renderer));
}

}  // namespace

void hold_screens(bool held) { state().screens_held = held; }

// Kept by their key, like the glows.
void dress_screens() {
    State &g = state();
    if (g.lights.screens.empty() && g.screens.empty()) return;
    std::vector<WornScreen> kept;
    for (dai_node node : g.lights.screens) {
        const dai_node_desc *record = dai_doc_peek(g.doc, node);
        if (!record || !record->screen || record->hidden || record->disabled) continue;
        const dai_node_desc &r = *record;
        const std::string key = key_of(r);
        const auto known = std::find_if(g.screens.begin(), g.screens.end(),
                                        [&](const WornScreen &w) { return w.node == node && w.key == key; });
        kept.emplace_back();
        WornScreen &worn = kept.back();
        if (known != g.screens.end()) {
            std::swap(worn, *known);
        } else {
            worn.key = key;
            worn.node = node;
            dress(r, &worn);
        }
        wear(worn);
    }
    g.screens.swap(kept);
    for (WornScreen &gone : kept)
        if (!gone.key.empty()) take_off(&gone);
}

void refresh_screens(const Camera &camera, float alpha, uint32_t count, bool still) {
    State &g = state();
    if (g.screens.empty() || g.screens_held) return;
    const double seconds = land_seconds(since_tick(alpha));
    std::vector<Due> due = find_due(camera, seconds, still);
    for (Due &d : due) {
        if (d.record.screen_mirror) continue;
        uint32_t width = 0, height = 0;
        screen_size(d.record, &width, &height);
        d.ui = lay_out_ui(d.worn->node, (float)width, (float)height);
    }
    for (size_t i = 0; i < due.size(); ++i) {
        if (due[i].taken) continue;
        std::vector<dai_screen_look> looks;
        for (size_t k = i; k < due.size(); ++k) {
            if (due[k].taken || (k != i && !same_picture(due[i], due[k]))) continue;
            due[k].taken = true;
            looks.push_back(dai_screen_look{ due[k].worn->display, std::max(due[k].record.screen_brightness * power_level(due[k].worn->node), 1e-4f), due[k].record.screen_tube, (float)seconds });
        }
        take_picture(due[i], looks, camera, alpha, count);
    }
}

void release_screens() {
    for (WornScreen &worn : state().screens) release(&worn);
    state().screens.clear();
}

}  // namespace daigame
