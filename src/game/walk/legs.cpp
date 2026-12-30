#include "legs.hpp"

#include "../pose_mix.hpp"

#include "../../motion/joints.hpp"
#include "../../motion/names.hpp"

#include <algorithm>
#include <string>

namespace daigame {
namespace {

const float ON_FLOOR = 0.3f;        // of a hind leg: a wrist no higher than this walks

int first_child(const daifigure::Skeleton &s, int node) {
    for (size_t i = 0; i < s.parents.size(); ++i)
        if (s.parents[i] == node) return (int)i;
    return node;
}

bool leg_of(const daifigure::Skeleton &s, const daimotion::NameMap &map, const daifigure::Pose &rest,
            const char *const names[3], const std::string &side, ModelLeg *out) {
    int nodes[3];
    for (int i = 0; i < 3; ++i) {
        const int house = daimotion::house_index(names[i] + side);
        nodes[i] = house < 0 ? -1 : map.node_of[(size_t)house];
        if (nodes[i] < 0) return false;
    }
    const dai_vec3 a = daifigure::placed(s, rest, nodes[0]).position, b = daifigure::placed(s, rest, nodes[1]).position,
                   c = daifigure::placed(s, rest, nodes[2]).position;
    *out = { nodes[0], nodes[1], nodes[2], first_child(s, nodes[2]),
             daifigure::length(daifigure::sub(b, a)) + daifigure::length(daifigure::sub(c, b)), c.y };
    return out->length > 0;
}

}  // namespace

std::vector<ModelLeg> model_legs(dai_model *model) {
    const daifigure::Skeleton s = skeleton_of(model);
    if (s.names.empty()) return {};
    const daimotion::NameMap map = daimotion::map_names(s.names, s.parents);
    daifigure::Pose rest{ std::vector<float>(s.names.size() * 10) };
    dai_model_sample(model, -1, 0, rest.trs.data(), (uint32_t)s.names.size());
    static const char *const HIND[3] = { "thigh", "knee", "ankle" }, *const FRONT[3] = { "shoulder", "elbow", "wrist" };
    std::vector<ModelLeg> out;
    ModelLeg leg;
    for (const char *side : { "_l", "_r" }) {
        if (!leg_of(s, map, rest, HIND, side, &leg)) return {};
        out.push_back(leg);
    }
    for (const char *side : { "_l", "_r" })
        if (leg_of(s, map, rest, FRONT, side, &leg) && leg.rest_height < out[0].rest_height + ON_FLOOR * out[0].length)
            out.push_back(leg);
    if (out.size() == 3) out.pop_back();
    return out;
}

daifigure::SolePoints sole_points(const daifigure::Skeleton &s, const daifigure::Pose &pose, const ModelLeg &leg) {
    return { { daifigure::placed(s, pose, leg.end).position, daifigure::placed(s, pose, leg.tip).position } };
}

void move_legs(const daifigure::Skeleton &s, const std::vector<ModelLeg> &legs, const std::vector<daifigure::FootShift> &shifts,
               daifigure::Pose *pose) {
    std::vector<daifigure::Reach> reaches;
    std::vector<dai_quat> turns;
    float most = 0;
    for (size_t i = 0; i < legs.size(); ++i) {
        const daifigure::Placed end = daifigure::placed(s, *pose, legs[i].end);
        reaches.push_back({ legs[i].root, legs[i].mid, legs[i].end, daifigure::add(end.position, shifts[i].offset) });
        const float half = shifts[i].turn / 2;
        turns.push_back(daimath::qmul(dai_quat{ 0, std::sin(half), 0, std::cos(half) }, end.rotation));
        most = std::max(most, MOST_HIP_DROP * legs[i].length);
    }
    daifigure::settle(s, pose, reaches, most);
    for (size_t i = 0; i < reaches.size(); ++i) {
        const daifigure::Reach &r = reaches[i];
        const dai_vec3 a = daifigure::placed(s, *pose, r.root).position, b = daifigure::placed(s, *pose, r.mid).position,
                       c = daifigure::placed(s, *pose, r.end).position;
        dai_vec3 bend = daifigure::sub(b, daifigure::scaled(daifigure::add(a, c), 0.5f));
        if (daifigure::length(bend) < 0.02f * legs[i].length) bend = { 0, 0, 1 };
        daifigure::reach(s, pose, r.root, r.mid, r.end, r.target, bend);
        daifigure::turn_end(s, pose, r.end, turns[i]);
    }
}

}  // namespace daigame
