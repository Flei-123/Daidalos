#include "subject.hpp"

#include "staging.hpp"
#include "vec.hpp"

#include <algorithm>

namespace daifilm {
namespace direction {
namespace {

const float EYES_UP_THE_HEAD = 0.2f;            // without eye joints: part of the head above its joint
const float PLACE_SIZE = 0.3f;                  // of a node that shows nothing
const float LEAST_HEAD = 0.12f;                 // part of the body, for one that lies: its top is no longer above

void body_of(dai_node node, Subject *s) {
    daigame::NodeBox box;
    if (!daigame::node_box(node, &box)) {
        dai_vec3 at{ 0, 0, 0 };
        dai_quat q{ 0, 0, 0, 1 };
        daigame::live_transform(node, &at, &q) || dai_doc_world_transform(daigame::document(), node, &at, &q, nullptr) == DAI_OK;
        box = { at, q, { PLACE_SIZE / 2, PLACE_SIZE / 2, PLACE_SIZE / 2 } };
    }
    // the box of a turned node: how tall it stands and how wide it is seen
    const dai_vec3 x = rotate_by(box.rotation, { box.half.x, 0, 0 }), y = rotate_by(box.rotation, { 0, box.half.y, 0 });
    const dai_vec3 z = rotate_by(box.rotation, { 0, 0, box.half.z });
    const float half_height = std::fabs(x.y) + std::fabs(y.y) + std::fabs(z.y);
    s->height = std::max(0.05f, 2 * half_height);
    s->width = 2 * std::max(box.half.x, box.half.z);
    s->base = { box.centre.x, box.centre.y - half_height, box.centre.z };
    s->eyes = box.centre;
    s->facing = heading_of(rotate_by(box.rotation, { 0, 0, 1 }));
}

void spread_points(Subject *s) {
    s->points = { s->eyes };
    const dai_vec3 side = heading(s->facing + 90) * (s->width * (s->person ? 0.25f : 0.35f));
    const float levels[] = { 0.82f, 0.68f, 0.5f, 0.28f, 0.1f };
    for (float level : levels) {
        const dai_vec3 at = s->base + dai_vec3{ 0, s->height * level, 0 };
        s->points.push_back(at + side);
        s->points.push_back(at - side);
    }
}

// Around one joint only what belongs to it has to be seen.
void joint_points(Subject *s) {
    const float reach = s->height * 0.05f;
    const dai_vec3 side = heading(s->facing + 90) * reach;
    s->points = { s->eyes, s->eyes + side, s->eyes - side, s->eyes + dai_vec3{ 0, reach, 0 },
                  s->eyes - dai_vec3{ 0, reach, 0 } };
}

// Big headed figures carry their eyes far above the head joint.
dai_vec3 eyes_of(dai_node node, dai_vec3 head, float extent) {
    dai_vec3 left{}, right{};
    if (daigame::joint_position(node, "eye_l", &left) && daigame::joint_position(node, "eye_r", &right))
        return (left + right) * 0.5f;
    return head + dai_vec3{ 0, EYES_UP_THE_HEAD * extent, 0 };
}

}  // namespace

bool find_subject(const std::string &name, Subject *out, std::string *error) {
    const size_t dot_at = name.find('.');
    const std::string node_name = name.substr(0, dot_at);
    Subject s;
    s.name = name;
    s.node = dai_doc_find(daigame::document(), node_name.c_str());
    if (!s.node) {
        *error = "no node '" + node_name + "'";
        return false;
    }
    body_of(s.node, &s);
    dai_vec3 head{};
    s.person = daigame::joint_position(s.node, "head", &head);
    if (s.person) {
        s.head = std::max(LEAST_HEAD * std::max(s.height, s.width), s.base.y + s.height - head.y);
        s.eyes = eyes_of(s.node, head, s.head);
    }
    if (dot_at != std::string::npos) {
        const std::string joint = name.substr(dot_at + 1);
        dai_vec3 at{};
        if (!daigame::joint_position(s.node, joint, &at)) {
            *error = "'" + node_name + "' has no joint '" + joint + "'";
            return false;
        }
        s.joint = true;
        if (joint != "head") s.eyes = at;
        joint_points(&s);
    } else {
        spread_points(&s);
    }
    *out = s;
    return true;
}

}  // namespace direction
}  // namespace daifilm
