#include "model_clip.hpp"

#include "edits.hpp"
#include "retarget.hpp"

namespace daimotion {

namespace {

bool rig_of(const daimodel::Skeleton &skeleton, double floor, Rig &out, std::string *err) {
    for (const daimodel::Joint &j : skeleton.joints) {
        V3 pos = j.pos;
        pos.y -= floor;
        out.nodes.push_back({ j.name, j.parent, pos, Quat{}, j.radius, 1 });
    }
    return finish_rig(out, err);
}

} // namespace

bool model_clip(const daimodel::Json &spec, const daimodel::Skeleton &skeleton, double floor, daimodel::Clip &out,
                std::string *err) {
    Rig rig;
    Motion motion;
    Retargeted result;
    if (!load_edited(spec, daimodel::text(spec, "motion"), motion, err)) return false;
    if (!rig_of(skeleton, floor, rig, err) || !retarget(motion, rig, result, err)) return false;
    out.duration = result.duration;
    out.loop = result.loop;
    out.contacts = result.contacts;
    out.speed_x = result.speed_x;
    out.speed_z = result.speed_z;
    for (const NodeTrack &t : result.tracks) {
        daimodel::Track track;
        track.joint = t.node;
        track.rotation = t.rotation;
        track.times = t.times;
        track.values = t.values;
        /* The rig stood on y = 0; the recipe's bind pose does not have to. */
        if (!t.rotation && rig.nodes[t.node].parent < 0)
            for (size_t i = 1; i < track.values.size(); i += 3) track.values[i] += static_cast<float>(floor);
        out.tracks.push_back(track);
    }
    return true;
}

} // namespace daimotion
