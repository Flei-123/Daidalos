#include "check_view.hpp"

#include "direction/screen.hpp"
#include "direction/sight.hpp"
#include "staging.hpp"

namespace daifilm {
namespace {

using namespace direction;

// Boxes larger than this surround a set (a room): being in them is no fault.
const float LARGEST_OBSTACLE = 3.0f;    // metres, half size
const float HARDLY_COVERED = 0.15f;     // of the picture: a rest of the subject at the edge
const float EDGE = 1.02f;               // -1..1, with a hair of tolerance

float distance_to(const daigame::NodeBox &box, dai_vec3 point) {
    const dai_quat back{ -box.rotation.x, -box.rotation.y, -box.rotation.z, box.rotation.w };
    const dai_vec3 local = rotate_by(back, point - box.centre);
    return length({ std::max(std::fabs(local.x) - box.half.x, 0.0f), std::max(std::fabs(local.y) - box.half.y, 0.0f),
                    std::max(std::fabs(local.z) - box.half.z, 0.0f) });
}

// Part of the picture a node fills.
float covered_by(const daigame::Camera &camera, float aspect, dai_node node) {
    const int columns = 16, rows = 9;
    Obstacles only;
    for (const daigame::NodeBox &box : daigame::node_boxes(node)) only.add("subject", box);
    int hits = 0;
    for (int i = 0; i < columns * rows; ++i) {
        const float x = (i % columns + 0.5f) / columns * 2 - 1, y = (i / columns + 0.5f) / rows * 2 - 1;
        hits += !only.blocks(camera.eye, camera.eye + look_through(camera, aspect, x, y) * camera.far_plane).empty();
    }
    return hits / (float)(columns * rows);
}

// Not its middle alone: a close up of a face leaves the middle of the body below the picture.
bool in_picture(const daigame::Camera &camera, float aspect, const Subject &subject) {
    if (!shown(camera, aspect, subject.points).empty()) return true;
    return !subject.joint && covered_by(camera, aspect, subject.node) >= HARDLY_COVERED;
}

bool too_near(const daigame::Camera &camera, dai_node node) {
    for (const daigame::NodeBox &box : daigame::node_boxes(node)) {
        const bool a_set = std::max({ box.half.x, box.half.y, box.half.z }) > LARGEST_OBSTACLE;
        if (!a_set && distance_to(box, camera.eye) <= camera.near_plane) return true;
    }
    return false;
}

}  // namespace

std::string camera_in(const daigame::Camera &camera) {
    const dai_doc *doc = daigame::document();
    std::vector<dai_node> ids(dai_doc_count(doc));
    if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    for (dai_node n : ids) {
        dai_node_desc r{};
        if (dai_doc_get(doc, n, &r) != DAI_OK || r.camera || r.light || dai_node_is_land(&r)) continue;
        if (too_near(camera, n)) return r.name;
    }
    return "";
}

std::string camera_under(const daigame::Camera &camera, float aspect) {
    std::vector<dai_vec3> points{ camera.eye };
    for (float x : { -1.0f, 1.0f })
        for (float y : { -1.0f, 1.0f })
            points.push_back(camera.eye + look_through(camera, aspect, x, y) * camera.near_plane);
    float surface = 0;
    for (const dai_vec3 &p : points)
        if (daigame::ground_height(p.x, p.z, &surface) && p.y < surface) return "the ground";
    for (const dai_vec3 &p : points)
        if (daigame::water_height(p.x, p.z, &surface) && p.y < surface) return "the water";
    return "";
}

Framing framing_of(const daigame::Camera &camera, float aspect, const std::string &node) {
    Subject subject;
    daigame::NodeBox box;
    std::string unused;
    if (!find_subject(node, &subject, &unused) || !daigame::node_box(subject.node, &box)) return Framing::UNKNOWN;
    if (!in_picture(camera, aspect, subject)) return Framing::OUT;
    if (subject.joint) return Framing::WHOLE;
    Frame2d f;
    for (int corner = 0; corner < 8; ++corner) {
        const dai_vec3 half{ corner & 1 ? box.half.x : -box.half.x, corner & 2 ? box.half.y : -box.half.y,
                             corner & 4 ? box.half.z : -box.half.z };
        float x = 0, y = 0;
        if (!project(camera, aspect, box.centre + rotate_by(box.rotation, half), &x, &y))
            return Framing::WHOLE;      // a close up: the subject is bigger than the picture
        f.take_in(x, y);
    }
    // bigger than the picture is a close up, not a mistake
    const bool fits = f.right - f.left < 2 && f.top - f.bottom < 2;
    const bool outside = f.left < -EDGE || f.right > EDGE || f.bottom < -EDGE || f.top > EDGE;
    return fits && outside ? Framing::CUT_OFF : Framing::WHOLE;
}

}  // namespace daifilm
