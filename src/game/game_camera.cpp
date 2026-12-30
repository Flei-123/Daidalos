// The camera of the running scene.
#include "game_state.hpp"

#include <cmath>
#include <cstring>

namespace daigame {
namespace {

const char *const CAMERA_TAG = "MainCamera";

dai_node find_camera_node() {
    const dai_doc *doc = state().doc;
    std::vector<dai_node> nodes = all_nodes(doc);
    for (dai_node n : nodes) {
        const dai_node_desc *r = dai_doc_peek(doc, n);
        if (r && is_main_camera(*r)) return n;
    }
    // Scenes written before the format carried `tag` lost it on save; the
    // camera's name survived.
    for (dai_node n : nodes) {
        const dai_node_desc *record = dai_doc_peek(doc, n);
        if (!record) continue;
        const dai_node_desc &r = *record;
        if (r.no_body && std::strstr(r.name, "Camera")) {
            log("no '%s' tag; using the node named '%s'", CAMERA_TAG, r.name);
            return n;
        }
    }
    return DAI_INVALID_NODE;
}

}  // namespace

bool is_main_camera(const dai_node_desc &node) { return std::strcmp(node.tag, CAMERA_TAG) == 0; }

// A shipped game showing a black window tells the player nothing, so without a
// camera the scene is framed from its bounds.
Camera framing_camera() {
    dai_vec3 lo{ 1e9f, 1e9f, 1e9f }, hi{ -1e9f, -1e9f, -1e9f };
    bool any = false;
    for (dai_node n : all_nodes(state().doc)) {
        dai_vec3 p{};
        const dai_node_desc *record = dai_doc_peek(state().doc, n);
        if (!record || !live_transform(n, &p, nullptr)) continue;
        const dai_node_desc &r = *record;
        // Visible nodes count with their size, or a wide floor would be cut off.
        const dai_vec3 half = r.hidden ? dai_vec3{ 0, 0, 0 } : r.half_extent;
        lo.x = std::fmin(lo.x, p.x - half.x); hi.x = std::fmax(hi.x, p.x + half.x);
        lo.y = std::fmin(lo.y, p.y - half.y); hi.y = std::fmax(hi.y, p.y + half.y);
        lo.z = std::fmin(lo.z, p.z - half.z); hi.z = std::fmax(hi.z, p.z + half.z);
        any = true;
    }
    if (!any) { lo = dai_vec3{ -1, -1, -1 }; hi = dai_vec3{ 1, 1, 1 }; }
    Camera cam;
    cam.look = dai_vec3{ (lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f };
    const float rx = hi.x - lo.x, ry = hi.y - lo.y, rz = hi.z - lo.z;
    const float radius = std::sqrt(rx * rx + ry * ry + rz * rz) * 0.5f + 2.0f;
    cam.eye = dai_vec3{ cam.look.x + radius * 1.1f, cam.look.y + radius * 0.75f,
                        cam.look.z + radius * 1.6f };
    cam.far_plane = std::fmax(cam.far_plane, land_reach(cam.eye));
    return cam;
}

Camera game_camera() {
    Camera sequence;
    return cutscene_view(&sequence) ? sequence : node_camera();
}

Camera node_camera() {
    State &g = state();
    if (g.camera == DAI_INVALID_NODE || !dai_doc_valid(g.doc, g.camera))
        g.camera = find_camera_node();
    return g.camera == DAI_INVALID_NODE ? framing_camera() : camera_of(g.camera);
}

Camera camera_of(dai_node camera) {
    Camera cam;
    dai_quat q{ 0, 0, 0, 1 };
    live_transform(camera, &cam.eye, &q);
    const dai_vec3 d = rotate(q, dai_vec3{ 0, 0, -1 });
    cam.look = dai_vec3{ cam.eye.x + d.x, cam.eye.y + d.y, cam.eye.z + d.z };
    dai_node_desc node{};
    cam.far_plane = std::fmax(cam.far_plane, land_reach(cam.eye));
    if (dai_doc_get(state().doc, camera, &node) != DAI_OK) return cam;
    // zero in the document means "not said"
    if (node.camera_fov > 0) cam.fov = node.camera_fov;
    cam.shift = node.camera_shift;
    if (node.camera_near > 0) cam.near_plane = node.camera_near;
    if (node.camera_far > 0) cam.far_plane = node.camera_far;
    return cam;
}

dai_vec3 camera_up(const Camera &camera) {
    const dai_vec3 up{ 0, 1, 0 };
    if (camera.roll == 0.0f) return up;
    dai_vec3 f{ camera.look.x - camera.eye.x, camera.look.y - camera.eye.y, camera.look.z - camera.eye.z };
    const float length = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
    if (length <= 0) return up;
    f = dai_vec3{ f.x / length, f.y / length, f.z / length };
    // Rodrigues rotation of the world up around the view direction
    const float a = camera.roll * 3.14159265f / 180.0f, c = std::cos(a), s = std::sin(a);
    const float dot = f.y;
    const dai_vec3 cross{ f.y * up.z - f.z * up.y, f.z * up.x - f.x * up.z, f.x * up.y - f.y * up.x };
    return dai_vec3{ up.x * c + cross.x * s + f.x * dot * (1 - c), up.y * c + cross.y * s + f.y * dot * (1 - c),
                     up.z * c + cross.z * s + f.z * dot * (1 - c) };
}

}  // namespace daigame
