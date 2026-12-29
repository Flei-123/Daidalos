#include "blend.hpp"

#include <cmath>
#include <cstring>
#include <unordered_map>

namespace daibetween {
namespace {

const float JUMP = 2.0f;            // metres in a tick, faster than anything drives
const float TURN_AWAY = 0.707f;     // cosine of half a right angle in a tick
const size_t MATRIX = 16;

float mix(float a, float b, float t) { return a + (b - a) * t; }
dai_vec3 mix(const dai_vec3 &a, const dai_vec3 &b, float t) { return { mix(a.x, b.x, t), mix(a.y, b.y, t), mix(a.z, b.z, t) }; }
float dot(const dai_quat &a, const dai_quat &b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

bool jumps(const Pose &a, const Pose &b) {
    const dai_vec3 way{ b.position.x - a.position.x, b.position.y - a.position.y, b.position.z - a.position.z };
    return way.x * way.x + way.y * way.y + way.z * way.z > JUMP * JUMP || std::fabs(dot(a.rotation, b.rotation)) < TURN_AWAY;
}

// So few degrees apart that a straight line will do; q and -q are the same turn.
dai_quat turned(const dai_quat &a, const dai_quat &b, float t) {
    const float to = dot(a, b) < 0 ? -t : t, from = 1 - t;
    dai_quat q{ a.x * from + b.x * to, a.y * from + b.y * to, a.z * from + b.z * to, a.w * from + b.w * to };
    const float length = std::sqrt(dot(q, q));
    return length < 1e-6f ? b : dai_quat{ q.x / length, q.y / length, q.z / length, q.w / length };
}

class Blender {
public:
    Blender(const Drawn &before, const Drawn &after, float alpha, Drawn *out)
        : before_(before), after_(after), alpha_(alpha), out_(out) {}

    void run() {
        const bool same = before_.owners == after_.owners;
        if (!same) index_before();
        std::vector<bool> found(same ? 0 : before_.things.size());
        size_t first = 0;           // of the owner's things
        for (size_t i = 0; i < after_.things.size(); ++i) {
            if (i && after_.owners[i] != after_.owners[i - 1]) first = i;
            const size_t partner = same ? i : partner_of(i, i - first);
            if (partner == NONE) {
                if (late()) keep(after_, i);
                continue;
            }
            if (!same) found[partner] = true;
            pair(partner, i);
        }
        for (size_t i = 0; i < found.size(); ++i)
            if (!found[i] && !late()) keep(before_, i);
    }

private:
    static const size_t NONE = (size_t)-1;

    bool late() const { return alpha_ >= 0.5f; }

    void index_before() {
        for (size_t i = 0; i < before_.owners.size(); ++i) first_before_.emplace(before_.owners[i], i);
    }

    size_t partner_of(size_t i, size_t place) const {
        const auto first = first_before_.find(after_.owners[i]);
        if (first == first_before_.end()) return NONE;
        const size_t at = first->second + place;
        return at < before_.owners.size() && before_.owners[at] == after_.owners[i] ? at : NONE;
    }

    void keep(const Drawn &from, size_t i) { add(from.things[i], from, from.things[i].joint_offset, nullptr, 0); }

    void pair(size_t b, size_t a) {
        const dai_render_instance &was = before_.things[b], &is = after_.things[a];
        const Pose from{ was.position, was.rotation }, to{ is.position, is.rotation };
        if (was.mesh != is.mesh || was.joint_count != is.joint_count || jumps(from, to))
            return late() ? keep(after_, a) : keep(before_, b);
        dai_render_instance o = late() ? is : was;
        const Pose pose = blend(from, to, alpha_);
        o.position = pose.position;
        o.rotation = pose.rotation;
        o.scale = mix(was.scale, is.scale, alpha_);
        o.param = mix(was.param, is.param, alpha_);
        o.color = mix(was.color, is.color, alpha_);
        o.emissive = mix(was.emissive, is.emissive, alpha_);
        add(o, before_, was.joint_offset, &after_, is.joint_offset);
    }

    // The parts of one figure share its joints: those are blended once.
    void add(dai_render_instance o, const Drawn &from, uint32_t from_offset, const Drawn *to, uint32_t to_offset) {
        if (o.joint_count) {
            const float *a = from.joints.data() + from_offset * MATRIX, *b = to ? to->joints.data() + to_offset * MATRIX : a;
            if (a != joints_from_ || b != joints_to_) {
                joints_at_ = (uint32_t)(out_->joints.size() / MATRIX);
                for (size_t i = 0; i < o.joint_count * MATRIX; ++i) out_->joints.push_back(mix(a[i], b[i], alpha_));
                joints_from_ = a;
                joints_to_ = b;
            }
            o.joint_offset = joints_at_;
        }
        out_->things.push_back(o);
    }

    const Drawn &before_, &after_;
    const float alpha_;
    Drawn *out_;
    std::unordered_map<uint32_t, size_t> first_before_;     // of each owner's things
    const float *joints_from_ = nullptr, *joints_to_ = nullptr;
    uint32_t joints_at_ = 0;
};

}  // namespace

Pose blend(const Pose &before, const Pose &after, float alpha) {
    if (jumps(before, after)) return alpha < 0.5f ? before : after;
    return { mix(before.position, after.position, alpha), turned(before.rotation, after.rotation, alpha) };
}

void blend(const Drawn &before, const Drawn &after, float alpha, Drawn *out) {
    out->things.clear();
    out->owners.clear();
    out->joints.clear();
    Blender(before, after, alpha, out).run();
}

}  // namespace daibetween
