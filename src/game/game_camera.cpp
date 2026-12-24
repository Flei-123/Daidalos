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
        dai_node_desc r{};
        if (dai_doc_get(doc, n, &r) == DAI_OK && std::strcmp(r.tag, CAMERA_TAG) == 0) return n;
    }
    // Scenes written before the format carried `tag` lost it on save; the
    // camera's name survived.
    for (dai_node n : nodes) {
        dai_node_desc r{};
        if (dai_doc_get(doc, n, &r) != DAI_OK) continue;
        if (r.no_body && std::strstr(r.name, "Camera")) {
            log("no '%s' tag; using the node named '%s'", CAMERA_TAG, r.name);
            return n;
        }
    }
    return DAI_INVALID_NODE;
}

}  // namespace

// A shipped game showing a black window tells the player nothing, so without a
// camera the scene is framed from its bounds.
Camera framing_camera() {
    dai_vec3 lo{ 1e9f, 1e9f, 1e9f }, hi{ -1e9f, -1e9f, -1e9f };
    bool any = false;
    for (dai_node n : all_nodes(state().doc)) {
        dai_vec3 p{};
        dai_node_desc r{};
        if (dai_doc_get(state().doc, n, &r) != DAI_OK || !live_transform(n, &p, nullptr)) continue;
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
    return cam;
}

Camera game_camera() {
    State &g = state();
    if (g.camera == DAI_INVALID_NODE || !dai_doc_valid(g.doc, g.camera))
        g.camera = find_camera_node();
    if (g.camera == DAI_INVALID_NODE) return framing_camera();
    Camera cam;
    dai_quat q{ 0, 0, 0, 1 };
    live_transform(g.camera, &cam.eye, &q);
    const dai_vec3 d = rotate(q, dai_vec3{ 0, 0, -1 });
    cam.look = dai_vec3{ cam.eye.x + d.x, cam.eye.y + d.y, cam.eye.z + d.z };
    return cam;
}

}  // namespace daigame
