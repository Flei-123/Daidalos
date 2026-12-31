#include "quadruped_posture.hpp"

namespace daimotion {

int node_named(const Rig &rig, const std::string &name) {
    for (size_t i = 0; i < rig.nodes.size(); ++i)
        if (rig.nodes[i].name == name) return static_cast<int>(i);
    return -1;
}

Posture::Posture(const Rig &rig)
    : rig_(rig), turns_(rig.nodes.size()), turned_(rig.nodes.size()), shifts_(rig.nodes.size()),
      pos_(rig.nodes.size()) {}

void Posture::turn(int node, const Quat &turn) {
    turns_[node] = turn;
    turned_[node] = true;
}

void Posture::shift(int node, V3 by) { shifts_[node] = by; }

/* Relies on parents coming before their children in a Rig. */
void Posture::resolve() {
    for (size_t i = 0; i < rig_.nodes.size(); ++i) {
        const int p = rig_.nodes[i].parent;
        if (!turned_[i]) turns_[i] = p < 0 ? Quat{} : turns_[p];
        const V3 from = p < 0 ? rig_.nodes[i].pos
                              : add(pos_[p], rotate(turns_[p], sub(rig_.nodes[i].pos, rig_.nodes[p].pos)));
        pos_[i] = add(from, shifts_[i]);
    }
}

Quat Posture::world_rotation(int node) const {
    return node < 0 ? Quat{} : turns_[node] * rig_.nodes[node].rot;
}

void Posture::key_rotation(int node, double time, NodeTrack &track) const {
    const Quat q = normalised(conj(world_rotation(rig_.nodes[node].parent)) * world_rotation(node));
    track.node = node;
    track.times.push_back(static_cast<float>(time));
    for (double v : { q.x, q.y, q.z, q.w }) track.values.push_back(static_cast<float>(v));
}

void Posture::key_translation(int node, double time, NodeTrack &track) const {
    const int p = rig_.nodes[node].parent;
    V3 at = pos_[node];
    if (p >= 0) at = rotate(conj(world_rotation(p)), sub(at, pos_[p]));
    at = mul(at, 1 / rig_.nodes[node].scale);
    track.node = node;
    track.rotation = false;
    track.times.push_back(static_cast<float>(time));
    for (double v : { at.x, at.y, at.z }) track.values.push_back(static_cast<float>(v));
}

} // namespace daimotion
