#include "source.hpp"

#include "glb.hpp"

namespace daimotion {

Pose world_pose(const Rig &rig, const std::vector<V3> &local_pos, const std::vector<Quat> &local_rot) {
    Pose out;
    out.pos.resize(rig.nodes.size());
    out.rot.resize(rig.nodes.size());
    for (size_t i = 0; i < rig.nodes.size(); ++i) {
        const int p = rig.nodes[i].parent;
        out.rot[i] = p < 0 ? local_rot[i] : normalised(out.rot[p] * local_rot[i]);
        out.pos[i] = p < 0 ? local_pos[i] : add(out.pos[p], rotate(out.rot[p], local_pos[i]));
    }
    return out;
}

bool read_sources(const std::string &path, const std::string &only, std::vector<Source> &out, std::string *err) {
    const bool bvh = path.size() > 4 && (path.compare(path.size() - 4, 4, ".bvh") == 0 ||
                                         path.compare(path.size() - 4, 4, ".BVH") == 0);
    if (bvh) {
        out.push_back(Source());
        return read_bvh(path, out.back(), err);
    }
    Glb glb;
    Source base;
    std::vector<int> nodes;
    if (!glb.open(path, err) || !glb.rig(base.rig, &nodes, err)) return false;
    const std::vector<std::string> names = glb.animation_names();
    for (size_t i = 0; i < names.size(); ++i) {
        if (!only.empty() && names[i] != only) continue;
        Source s = base;
        s.name = names[i];
        if (!glb.sample(i, s.rig, nodes, s.frames, err)) return false;
        out.push_back(std::move(s));
    }
    if (out.empty()) *err = only.empty() ? path + " holds no animation" : path + " has no animation " + only;
    return !out.empty();
}

} // namespace daimotion
