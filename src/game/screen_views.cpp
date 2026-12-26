#include "screen_views.hpp"

#include "dai_baked_light.h"
#include "staging.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float RADIANS = 3.14159265f / 180.0f;
const int LARGEST_SCREEN = 4096;
const uint32_t MOST_PIECES = 256;           // of one node
const float PORTRAIT_FOV = 30.0f;           // narrow, as portraits are taken
const float PORTRAIT_ROOM = 1.08f;          // around the thing
const float FLAT_ENOUGH = 0.8f;             // a tube's front is, a ball is not
const float SMALLEST_SEEN = 2.0f;           // pixels from its middle to its rim

dai_vec3 sum(const dai_vec3 &a, const dai_vec3 &b) { return dai_vec3{ a.x + b.x, a.y + b.y, a.z + b.z }; }
dai_vec3 difference(const dai_vec3 &a, const dai_vec3 &b) { return dai_vec3{ a.x - b.x, a.y - b.y, a.z - b.z }; }
dai_vec3 scaled(const dai_vec3 &v, float k) { return dai_vec3{ v.x * k, v.y * k, v.z * k }; }
float dot(const dai_vec3 &a, const dai_vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(const dai_vec3 &v) { return std::sqrt(dot(v, v)); }
dai_vec3 cross(const dai_vec3 &a, const dai_vec3 &b) {
    return dai_vec3{ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
dai_vec3 unit(const dai_vec3 &v) {
    const float l = length(v);
    return l > 0 ? scaled(v, 1 / l) : v;
}

// A node and everything below it.
void collect_nodes(dai_node node, std::vector<dai_node> *out) {
    out->push_back(node);
    std::vector<dai_node> below(dai_doc_children(state().doc, node, nullptr, 0));
    if (below.empty()) return;
    dai_doc_children(state().doc, node, below.data(), (uint32_t)below.size());
    for (dai_node child : below) collect_nodes(child, out);
}

void collect_pieces(dai_node node, std::vector<dai_render_instance> *out) {
    State &g = state();
    const auto posed = g.poses.find(node);
    if (posed != g.poses.end()) {
        const dai_render_instance *first = g.instances.data() + posed->second.first;
        out->insert(out->end(), first, first + posed->second.count);
        return;
    }
    dai_render_instance pieces[MOST_PIECES];
    const dai_entity entity = dai_doc_sync_entity(g.sync, node);
    if (entity) out->insert(out->end(), pieces, pieces + dai_scene_entity_instances(g.scene, entity, pieces, MOST_PIECES));
}

// How far a thing reaches from `middle` along an axis, both ways.
struct Reach {
    float lowest = 1e9f, highest = -1e9f;
    void add(const NodeBox &box, const dai_vec3 &axis) {
        const float at = dot(box.centre, axis);
        const float half = box.half.x * std::fabs(dot(rotate(box.rotation, dai_vec3{ 1, 0, 0 }), axis)) +
                           box.half.y * std::fabs(dot(rotate(box.rotation, dai_vec3{ 0, 1, 0 }), axis)) +
                           box.half.z * std::fabs(dot(rotate(box.rotation, dai_vec3{ 0, 0, 1 }), axis));
        lowest = std::min(lowest, at - half);
        highest = std::max(highest, at + half);
    }
    float middle() const { return (lowest + highest) * 0.5f; }
    float half() const { return (highest - lowest) * 0.5f; }
};

// From in front of the thing, which is +z of its node, as large as it fits.
Camera portrait(dai_node node, const std::vector<NodeBox> &boxes, float aspect) {
    dai_vec3 at{};
    dai_quat turn{ 0, 0, 0, 1 };
    live_transform(node, &at, &turn);
    const dai_vec3 right = rotate(turn, dai_vec3{ 1, 0, 0 }), up = rotate(turn, dai_vec3{ 0, 1, 0 });
    const dai_vec3 front = rotate(turn, dai_vec3{ 0, 0, 1 });
    Reach across, upward, deep;
    for (const NodeBox &box : boxes) {
        across.add(box, right);
        upward.add(box, up);
        deep.add(box, front);
    }
    Camera camera;
    camera.fov = PORTRAIT_FOV;
    const float half = std::max(upward.half(), across.half() / aspect) * PORTRAIT_ROOM;
    const float distance = half / std::tan(PORTRAIT_FOV * 0.5f * RADIANS) + deep.half();
    camera.look = sum(sum(scaled(right, across.middle()), scaled(up, upward.middle())), scaled(front, deep.middle()));
    camera.eye = sum(camera.look, scaled(front, distance));
    camera.near_plane = std::max((distance - deep.half()) * 0.5f, 0.01f);
    camera.far_plane = distance + deep.half() * 2 + 1;
    return camera;
}

void look_through(const Camera &camera, const dai_vec3 &up, ScreenView *out) {
    out->camera = camera;
    dai_side_view &v = out->view;
    v.scene = 1;
    v.eye = camera.eye;
    v.target = camera.look;
    v.up = up;
    v.fov = camera.fov;
    v.shift = camera.shift;
    v.nearest = camera.near_plane;
    v.farthest = camera.far_plane;
}

// A camera says so or shows nothing of its own; anything else is the thing to be seen.
bool is_camera(const dai_node_desc &r, const std::vector<NodeBox> &boxes) {
    return r.camera || is_main_camera(r) || boxes.empty();
}

void show_source(dai_node source, const dai_node_desc &r, float aspect, ScreenView *out) {
    std::vector<dai_node> nodes;
    collect_nodes(source, &nodes);
    std::vector<NodeBox> boxes;
    for (dai_node n : nodes) {
        NodeBox box;
        if (node_box(n, &box)) boxes.push_back(box);
    }
    if (is_camera(r, boxes)) {
        dai_quat turn{ 0, 0, 0, 1 };
        live_transform(source, nullptr, &turn);
        look_through(camera_of(source), rotate(turn, dai_vec3{ 0, 1, 0 }), out);
        return;
    }
    dai_quat turn{ 0, 0, 0, 1 };
    live_transform(source, nullptr, &turn);
    look_through(portrait(source, boxes, aspect), rotate(turn, dai_vec3{ 0, 1, 0 }), out);
    out->view.alone = 1;
    for (dai_node n : nodes) collect_pieces(n, &out->own);
}

// Of one part in the space of the model: sums over its triangles.
struct Surface {
    dai_vec3 lowest{ 1e9f, 1e9f, 1e9f }, highest{ -1e9f, -1e9f, -1e9f };
    dai_vec3 facing{};      // area times normal
    float area = 0;

    void add(const dai_render_part &part) {
        dai_renderer *r = state().renderer;
        uint32_t vertex_count = 0, index_count = 0;
        if (!dai_render_mesh_read(r, part.mesh, 0, nullptr, &vertex_count, nullptr, &index_count, nullptr)) return;
        std::vector<dai_vertex> vertices(vertex_count);
        std::vector<uint32_t> indices(index_count);
        if (!dai_render_mesh_read(r, part.mesh, 0, vertices.data(), &vertex_count, indices.data(), &index_count, nullptr)) return;
        std::vector<dai_vec3> points;
        for (const dai_vertex &v : vertices) {
            const dai_vec3 sized{ v.position.x * part.scale.x, v.position.y * part.scale.y, v.position.z * part.scale.z };
            points.push_back(sum(part.position, rotate(part.rotation, sized)));
            grow(points.back());
        }
        for (size_t i = 0; i + 2 < indices.size(); i += 3) {
            const dai_vec3 &a = points[indices[i]];
            const dai_vec3 n = cross(difference(points[indices[i + 1]], a), difference(points[indices[i + 2]], a));
            facing = sum(facing, n);
            area += length(n);
        }
    }
    void grow(const dai_vec3 &p) {
        lowest = dai_vec3{ std::min(lowest.x, p.x), std::min(lowest.y, p.y), std::min(lowest.z, p.z) };
        highest = dai_vec3{ std::max(highest.x, p.x), std::max(highest.y, p.y), std::max(highest.z, p.z) };
    }
};

}  // namespace

void screen_size(const dai_node_desc &screen, uint32_t *width, uint32_t *height) {
    *width = (uint32_t)std::min(std::max(screen.screen_width, 1), LARGEST_SCREEN);
    *height = (uint32_t)std::min(std::max(screen.screen_height, 1), LARGEST_SCREEN);
}

ScreenView screen_view(const dai_node_desc &screen) {
    ScreenView out;
    screen_size(screen, &out.view.width, &out.view.height);
    out.view.background = screen.screen_background;
    dai_node_desc r{};
    const dai_node source = screen.screen_source[0] ? dai_doc_find(state().doc, screen.screen_source) : DAI_INVALID_NODE;
    if (source != DAI_INVALID_NODE && dai_doc_get(state().doc, source, &r) == DAI_OK)
        show_source(source, r, (float)out.view.width / (float)out.view.height, &out);
    return out;
}

ScreenFace read_screen_face(const std::vector<dai_render_part> &parts) {
    Surface all;
    for (const dai_render_part &part : parts) all.add(part);
    ScreenFace face;
    if (all.area <= 0) return face;
    face.known = true;
    face.middle = scaled(sum(all.lowest, all.highest), 0.5f);
    face.radius = length(difference(all.highest, all.lowest)) * 0.5f;
    if (length(all.facing) > FLAT_ENOUGH * all.area) face.front = unit(all.facing);
    return face;
}

ScreenFace face_in_world(dai_node node, const ScreenFace &face) {
    ScreenFace out = face;
    NodeBox box;
    if (!face.known) {
        out.known = node_box(node, &box);
        out.middle = box.centre;
        out.radius = length(box.half);
        return out;
    }
    dai_vec3 at{}, scale{ 1, 1, 1 };
    dai_quat turn{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, node, &at, &turn, &scale);
    live_transform(node, &at, &turn);
    out.middle = sum(at, rotate(turn, dai_vec3{ face.middle.x * scale.x, face.middle.y * scale.y, face.middle.z * scale.z }));
    out.radius = face.radius * std::max({ std::fabs(scale.x), std::fabs(scale.y), std::fabs(scale.z) });
    out.front = rotate(turn, face.front);
    return out;
}

bool screen_seen(const ScreenFace &face, const Camera &camera, float picture_width, float picture_height) {
    const dai_vec3 to = difference(face.middle, camera.eye);
    const float radius = face.radius;
    // its glass may be bulged, so the rim is seen a little from behind
    if (dot(face.front, to) > radius * 0.5f) return false;

    const dai_vec3 forward = unit(difference(camera.look, camera.eye));
    const dai_vec3 right = unit(cross(forward, camera_up(camera))), up = cross(right, forward);
    const float deep = dot(to, forward);
    if (deep < -radius) return false;
    const float tall = std::tan(camera.fov * 0.5f * RADIANS), wide = tall * picture_width / picture_height;
    if (std::fabs(dot(to, right)) > std::max(deep, 0.0f) * wide + radius * std::sqrt(1 + wide * wide)) return false;
    const float above = dot(to, up) + deep * tall * camera.shift;
    if (std::fabs(above) > std::max(deep, 0.0f) * tall + radius * std::sqrt(1 + tall * tall)) return false;
    return deep <= radius || radius / (deep * tall) * picture_height * 0.5f > SMALLEST_SEEN;
}

}  // namespace daigame
