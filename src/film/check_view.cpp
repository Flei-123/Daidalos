#include "check_view.hpp"

#include "staging.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace daifilm {
namespace {

const float PI = 3.14159265f;
// Boxes larger than this surround a set (a room): being in them is no fault.
const float LARGEST_OBSTACLE = 3.0f;    // metres, half size

struct V { float x, y, z; };
V operator-(V a, V b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V a, V b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
V unit(V v) {
    const float length = std::sqrt(dot(v, v));
    return length > 0 ? V{ v.x / length, v.y / length, v.z / length } : v;
}
V of(dai_vec3 v) { return { v.x, v.y, v.z }; }

V turn(const dai_quat &q, V v) {
    const V u{ q.x, q.y, q.z };
    const V a = cross(u, v), b = cross(u, a);
    return { v.x + 2 * (q.w * a.x + b.x), v.y + 2 * (q.w * a.y + b.y), v.z + 2 * (q.w * a.z + b.z) };
}

float distance_to(const daigame::NodeBox &box, V point) {
    const dai_quat back{ -box.rotation.x, -box.rotation.y, -box.rotation.z, box.rotation.w };
    const V local = turn(back, point - of(box.centre));
    const float x = std::max(std::fabs(local.x) - box.half.x, 0.0f), y = std::max(std::fabs(local.y) - box.half.y, 0.0f);
    const float z = std::max(std::fabs(local.z) - box.half.z, 0.0f);
    return std::sqrt(x * x + y * y + z * z);
}

}  // namespace

std::string camera_in(const daigame::Camera &camera) {
    const dai_doc *doc = daigame::document();
    std::vector<dai_node> ids(dai_doc_count(doc));
    if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    for (dai_node n : ids) {
        daigame::NodeBox box;
        dai_node_desc r{};
        if (dai_doc_get(doc, n, &r) != DAI_OK || r.camera || r.light || dai_node_is_land(&r) ||
            !daigame::node_box(n, &box)) continue;
        if (std::max({ box.half.x, box.half.y, box.half.z }) > LARGEST_OBSTACLE) continue;
        if (distance_to(box, of(camera.eye)) <= camera.near_plane) return r.name;
    }
    return "";
}

std::string camera_under(const daigame::Camera &camera, float aspect) {
    const V eye = of(camera.eye), forward = unit(of(camera.look) - eye);
    const V right = unit(cross(forward, of(daigame::camera_up(camera)))), up = cross(right, forward);
    const float reach = camera.near_plane, tall = reach * std::tan(camera.fov * PI / 360), wide = tall * aspect;
    std::vector<V> points{ eye };
    for (int corner = 0; corner < 4; ++corner) {
        const float x = corner & 1 ? wide : -wide, y = (camera.shift + (corner & 2 ? 1 : -1)) * tall;
        points.push_back({ eye.x + forward.x * reach + right.x * x + up.x * y,
                           eye.y + forward.y * reach + right.y * x + up.y * y,
                           eye.z + forward.z * reach + right.z * x + up.z * y });
    }
    float surface = 0;
    for (const V &p : points)
        if (daigame::ground_height(p.x, p.z, &surface) && p.y < surface) return "the ground";
    for (const V &p : points)
        if (daigame::water_height(p.x, p.z, &surface) && p.y < surface) return "the water";
    return "";
}

Framing framing_of(const daigame::Camera &camera, float aspect, const std::string &node) {
    const dai_node n = dai_doc_find(daigame::document(), node.c_str());
    daigame::NodeBox box;
    if (!n || !daigame::node_box(n, &box)) return Framing::UNKNOWN;
    const V eye = of(camera.eye), forward = unit(of(camera.look) - eye);
    const V right = unit(cross(forward, of(daigame::camera_up(camera)))), up = cross(right, forward);
    const float tan_v = std::tan(camera.fov * PI / 360), tan_h = tan_v * aspect;
    const auto project = [&](V point, float *x, float *y) {
        const V d = point - eye;
        const float depth = dot(d, forward);
        if (depth <= camera.near_plane) return false;
        *x = dot(d, right) / (depth * tan_h);
        *y = dot(d, up) / (depth * tan_v) - camera.shift;
        return true;
    };
    float cx = 0, cy = 0, low_x = 1e9f, high_x = -1e9f, low_y = 1e9f, high_y = -1e9f;
    if (!project(of(box.centre), &cx, &cy) || std::fabs(cx) > 1 || std::fabs(cy) > 1) return Framing::OUT;
    for (int corner = 0; corner < 8; ++corner) {
        const V local{ corner & 1 ? box.half.x : -box.half.x, corner & 2 ? box.half.y : -box.half.y,
                       corner & 4 ? box.half.z : -box.half.z };
        const V turned = turn(box.rotation, local);
        float x = 0, y = 0;
        if (!project({ box.centre.x + turned.x, box.centre.y + turned.y, box.centre.z + turned.z }, &x, &y))
            return Framing::WHOLE;      // a close up: the subject is bigger than the picture
        low_x = std::min(low_x, x); high_x = std::max(high_x, x);
        low_y = std::min(low_y, y); high_y = std::max(high_y, y);
    }
    // bigger than the picture is a close up, not a mistake
    const bool fits = high_x - low_x < 2 && high_y - low_y < 2;
    const bool outside = low_x < -1.02f || high_x > 1.02f || low_y < -1.02f || high_y > 1.02f;
    return fits && outside ? Framing::CUT_OFF : Framing::WHOLE;
}

}  // namespace daifilm
