#include "lamps.hpp"

#include "vec.hpp"
#include "vocabulary.hpp"

#include <algorithm>
#include <cstdio>

namespace daifilm {
namespace direction {
namespace {

const float USUAL_PERSON = 1.75f;
// Intensity of a key lamp one metre away; lamps lose with the square of the distance.
const float KEY_AT_ONE_METRE = 1.6f;
const int AREA_LAMP = 4;
const float OFF_THE_WALL = 0.85f;       // part of the way to what is in between

// 1: the key comes from the right of the picture.
float key_side(const LightSpec &spec, const Subject &s, dai_vec3 camera) {
    if (spec.side) return (float)spec.side;
    // from the side the face is turned to, so the shadows fall towards the camera
    return dot(heading(s.facing), right_of(s.eyes - camera)) < -0.1f ? -1.0f : 1.0f;
}

}  // namespace

void plan_lamps(const LightSpec &spec, const Subject &s, dai_vec3 camera, const Obstacles &obstacles,
                std::vector<Lamp> *out) {
    const LightStyle &style = light_styles()[(size_t)spec.style];
    const float ratio = spec.ratio.value_or(style.ratio);
    const float to_camera = heading_of(camera - s.eyes), side = key_side(spec, s, camera);
    const float scale = s.person || s.joint ? s.height / USUAL_PERSON : std::max(s.height, s.width) / USUAL_PERSON;
    for (const LampRule &rule : style.lamps) {
        const float yaw = to_camera + rule.azimuth * side, up = radians(rule.elevation);
        const dai_vec3 way = heading(yaw) * std::cos(up) + dai_vec3{ 0, std::sin(up), 0 };
        float far_off = rule.distance * std::max(0.3f, scale);
        float free = 1;
        if (!obstacles.blocks(s.eyes, s.eyes + way * far_off, &free).empty()) far_off *= std::max(0.2f, free * OFF_THE_WALL);
        Lamp lamp;
        lamp.towards = s.eyes;
        lamp.at = s.eyes + way * far_off;
        lamp.width = rule.width * std::max(0.3f, scale);
        lamp.height = rule.height * std::max(0.3f, scale);
        // a lamp that had to come closer is dimmed, so the face keeps its exposure
        lamp.intensity = KEY_AT_ONE_METRE * far_off * far_off * rule.power * spec.power / (rule.fill ? ratio : 1);
        const float own[3] = { rule.r, rule.g, rule.b };
        for (int i = 0; i < 3; ++i) lamp.color[i] = spec.color[i] && !rule.fill ? *spec.color[i] : own[i];
        out->push_back(lamp);
    }
}

std::vector<dai_node> set_lamps(const std::vector<Lamp> &lamps) {
    std::vector<dai_node> nodes;
    for (const Lamp &lamp : lamps) {
        dai_node_desc d{};
        std::snprintf(d.name, sizeof(d.name), "film_lamp_%zu", nodes.size());
        d.position = lamp.at;
        d.rotation = { 0, 0, 0, 1 };
        d.scale = { 1, 1, 1 };
        d.no_body = d.no_collider = 1;
        d.light = AREA_LAMP;
        d.light_color = { lamp.color[0], lamp.color[1], lamp.color[2] };
        d.light_intensity = std::max(0.001f, lamp.intensity);
        d.light_range = length(lamp.at - lamp.towards) * 3 + 3;
        d.light_width = lamp.width;
        d.light_height = lamp.height;
        const dai_node node = dai_doc_add(daigame::document(), &d);
        const float point[3] = { lamp.towards.x, lamp.towards.y, lamp.towards.z };
        daigame::aim_node(node, point);
        nodes.push_back(node);
    }
    daigame::show_changes();
    return nodes;
}

}  // namespace direction
}  // namespace daifilm
