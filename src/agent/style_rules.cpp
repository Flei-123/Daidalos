#include "style_rules.hpp"

#include "text_file.hpp"

#include "dai_material.h"
#include "gputex/picture.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace daiagent {
namespace {

const int SUN = 3;           // dai_node_desc::light

bool hex_color(const std::string &text, dai_vec3 *out) {
    unsigned r, g, b;
    char tail;
    if (text.size() != 7 || std::sscanf(text.c_str(), "#%2x%2x%2x%c", &r, &g, &b, &tail) != 3) return false;
    *out = dai_vec3{ (float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f };
    return true;
}

bool read_range(const daijson::Value *value, Range *out) {
    if (value->type != daijson::Value::ARRAY || value->size() != 2) return false;
    *out = Range{ value->at(0)->num(), value->at(1)->num(), true };
    return out->min <= out->max;
}

void report(Json &list, const char *node, const char *rule, const char *format, double value, const Range &range) {
    char text[160];
    std::snprintf(text, sizeof(text), format, value, range.min, range.max);
    Json item = Json::object();
    item.set("node", node).set("rule", rule).set("message", text);
    list.push(item);
}

double nearest_distance(const std::vector<dai_vec3> &palette, const dai_vec3 &c) {
    double best = 1e9;
    for (const dai_vec3 &p : palette)
        best = std::min(best, std::sqrt((double)((p.x - c.x) * (p.x - c.x) + (p.y - c.y) * (p.y - c.y) +
                                                 (p.z - c.z) * (p.z - c.z))));
    return best;
}

// Full edge lengths of the drawn box in the world.
dai_vec3 world_size(const dai_doc *doc, dai_node n, const dai_node_desc &r) {
    dai_vec3 pos{}, scale{ 1, 1, 1 };
    dai_quat rot{ 0, 0, 0, 1 };
    dai_doc_world_transform(doc, n, &pos, &rot, &scale);
    const bool own = r.render_extent.x || r.render_extent.y || r.render_extent.z;
    const dai_vec3 half = own ? r.render_extent : r.half_extent;
    return dai_vec3{ std::fabs(2 * half.x * scale.x), std::fabs(2 * half.y * scale.y),
                     std::fabs(2 * half.z * scale.z) };
}

// Width of a material's colour map in pixels; 0 when there is none to read.
uint32_t map_width(const std::string &assets, const dai_matfile &m) {
    std::string bytes, error;
    if (!m.base_color_map[0] || !read_text(assets + m.base_color_map, &bytes)) return 0;
    gputex::Picture picture;
    return gputex::read_picture((const uint8_t *)bytes.data(), bytes.size(), &picture, &error) ? picture.w : 0;
}

// Pixels per metre of every .daimat a node wears.
void check_density(Json &list, const std::string &assets, const dai_node_desc &r, double largest_edge,
                   const Range &range) {
    const std::string slots = r.materials;
    for (size_t at = 0; at < slots.size();) {
        const size_t end = std::min(slots.find(';', at), slots.size());
        const std::string path = slots.substr(at, end - at);
        at = end + 1;
        dai_matfile m{};
        char error[160];
        if (!dai_matfile_is_file(path.c_str()) ||
            dai_matfile_load(&m, (assets + path).c_str(), error, sizeof(error)) != DAI_OK) continue;
        // World projection repeats every triplanar_scale metres, a UV map once per face.
        const double metres = m.triplanar ? m.triplanar_scale : largest_edge;
        const uint32_t width = map_width(assets, m);
        if (width && metres > 0 && !range.holds(width / metres))
            report(list, r.name, "texels_per_metre", "%.0f texels per metre, allowed %.0f..%.0f",
                   width / metres, range);
    }
}

}  // namespace

Result StyleRules::parse(const std::string &text) {
    daijson::Document doc;
    std::string error;
    if (!doc.parse(text.data(), text.size(), &error)) return Result::fail(code::BAD_PARAM, "style.json: " + error);
    for (const daijson::Member &m : doc.root()->members) {
        const daijson::Value *v = m.value;
        bool ok = true;
        if (m.key == "palette") {
            ok = v->type == daijson::Value::ARRAY;
            for (const daijson::Value *item : v->items) {
                dai_vec3 color{};
                ok = ok && hex_color(item->string(), &color);
                palette.push_back(color);
            }
        } else if (m.key == "palette_tolerance") {
            ok = v->type == daijson::Value::NUMBER;
            palette_tolerance = v->num();
        } else if (m.key == "sun_intensity") ok = read_range(v, &sun_intensity);
        else if (m.key == "object_size") ok = read_range(v, &object_size);
        else if (m.key == "texels_per_metre") ok = read_range(v, &texels_per_metre);
        else ok = false;
        if (!ok) return Result::fail(code::BAD_PARAM, "style.json: cannot use '" + m.key + "' (docs/GAME_API.md)");
    }
    return Result();
}

Json StyleRules::deviations(const SceneFile &scene) const {
    Json list = Json::array();
    const std::string assets = scene.ref().project + "/assets/";
    for (dai_node n : scene.nodes()) {
        dai_node_desc r{};
        if (dai_doc_get(scene.doc(), n, &r) != DAI_OK || r.hidden) continue;
        const double brightness = r.light_intensity ? r.light_intensity : 1;     // 0 means 1
        if (r.light == SUN && !sun_intensity.holds(brightness))
            report(list, r.name, "sun_intensity", "sun intensity %.2f, allowed %.2f..%.2f",
                   brightness, sun_intensity);
        if (r.light || r.camera || r.no_body) continue;      // nothing drawn with a size of its own
        const dai_vec3 size = world_size(scene.doc(), n, r);
        const double largest = std::max({ size.x, size.y, size.z });
        if (!object_size.holds(largest))
            report(list, r.name, "object_size", "largest edge %.2f m, allowed %.2f..%.2f", largest, object_size);
        const bool colored = r.color.x || r.color.y || r.color.z;
        if (colored && !palette.empty() && nearest_distance(palette, r.color) > palette_tolerance)
            report(list, r.name, "palette", "colour is %.2f away from the palette, allowed %.2f..%.2f",
                   nearest_distance(palette, r.color), Range{ 0, palette_tolerance, true });
        if (texels_per_metre.set) check_density(list, assets, r, largest, texels_per_metre);
    }
    return list;
}

}  // namespace daiagent
