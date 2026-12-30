#include "api.hpp"

#include "clip_extras.hpp"
#include "edits.hpp"
#include "glb.hpp"
#include "glb_apply.hpp"

namespace daimotion {

namespace {

daigltf::Animation animation_of(const std::string &name, const Retargeted &r, const std::vector<int> &gltf_node) {
    daigltf::Animation a;
    a.name = name;
    a.extras = clip_extras(r.loop, r.speed_x, r.speed_z, r.contacts);
    for (const NodeTrack &t : r.tracks) {
        daigltf::Channel c;
        c.node = gltf_node[t.node];
        c.path = t.rotation ? 1 : 0;
        c.times = t.times;
        c.values = t.values;
        a.channels.push_back(c);
    }
    return a;
}

} // namespace

bool apply_to_glb(const std::string &model, const daijson::Value &clips, const std::string &out,
                  std::vector<Applied> &report, std::string *err) {
    Glb glb;
    Rig rig;
    std::vector<int> gltf_node;
    if (!glb.open(model, err) || !glb.rig(rig, &gltf_node, err)) return false;
    std::vector<daigltf::Animation> animations;
    for (size_t i = 0; i < clips.size(); ++i) {
        const daijson::Value &spec = *clips.at(i);
        const bool plain = spec.type == daijson::Value::STRING;
        const std::string name = plain ? spec.str : spec.str_at("motion");
        const std::string clip = plain ? name : spec.str_at("name", name.c_str());
        Motion motion;
        Retargeted result;
        const bool loaded = plain ? load_by_name(name, motion, err) : load_edited(spec, name, motion, err);
        if (!loaded || !retarget(motion, rig, result, err)) return false;
        animations.push_back(animation_of(clip, result, gltf_node));
        report.push_back({ clip, name, result.duration, result.speed_x, result.speed_z, result.loop, result.quality, result.path });
    }
    if (animations.empty()) { *err = "no clips asked for"; return false; }
    return add_animations(model, out, animations, err);
}

} // namespace daimotion
