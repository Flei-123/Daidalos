// The obstacles of the loaded scene.
#include "sight.hpp"

#include "vec.hpp"

#include <algorithm>

namespace daifilm {
namespace direction {
namespace {

bool belongs_to(const dai_doc *doc, dai_node node, const std::vector<Subject> &subjects) {
    for (int depth = 0; node && depth < 32; ++depth) {
        for (const Subject &s : subjects)
            if (s.node == node) return true;
        dai_node_desc r{};
        if (dai_doc_get(doc, node, &r) != DAI_OK) break;
        node = r.parent;
    }
    return false;
}

const char *surface_above(dai_vec3 p) {
    float surface = 0;
    if (daigame::ground_height(p.x, p.z, &surface) && p.y < surface) return "the ground";
    if (daigame::water_height(p.x, p.z, &surface) && p.y < surface) return "the water";
    return nullptr;
}

bool surrounds(const daigame::NodeBox &box, dai_vec3 point) {
    const dai_quat back{ -box.rotation.x, -box.rotation.y, -box.rotation.z, box.rotation.w };
    const dai_vec3 l = rotate_by(back, point - box.centre);
    return std::fabs(l.x) <= box.half.x && std::fabs(l.y) <= box.half.y && std::fabs(l.z) <= box.half.z;
}

}  // namespace

void Obstacles::gather(const std::vector<Subject> &subjects) {
    blocks_.clear();
    below_ = surface_above;
    const dai_doc *doc = daigame::document();
    std::vector<dai_node> ids(dai_doc_count(doc));
    if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    for (dai_node n : ids) {
        dai_node_desc r{};
        if (dai_doc_get(doc, n, &r) != DAI_OK || r.camera || r.light || r.trigger || dai_node_is_land(&r) ||
            belongs_to(doc, n, subjects))
            continue;
        for (const daigame::NodeBox &box : daigame::node_boxes(n)) {
            // a box around the subject is the set it stands in (a room as one model)
            const bool around = std::any_of(subjects.begin(), subjects.end(),
                                            [&](const Subject &s) { return surrounds(box, s.eyes); });
            if (!around) add(r.name, box);
        }
    }
}

}  // namespace direction
}  // namespace daifilm
