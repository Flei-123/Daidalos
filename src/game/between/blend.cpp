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

// Whether a thing is still the same one, a little further on.
bool goes_on(const dai_render_instance &was, const dai_render_instance &is) {
    return was.mesh == is.mesh && was.joint_count == is.joint_count &&
           !jumps({ was.position, was.rotation }, { is.position, is.rotation });
}

// Finds what was drawn at one time among what was drawn at another: by its owner, and by
// its place among the owner's things.
class Partners {
public:
    static const size_t NONE = (size_t)-1;

    Partners(const std::vector<uint32_t> &there, const std::vector<uint32_t> &here)
        : there_(there), here_(here), same_(there == here) {
        for (size_t i = 0; !same_ && i < there.size(); ++i) first_there_.emplace(there[i], i);
    }

    // Of thing `i`; to be asked one after the other.
    size_t of(size_t i) {
        if (same_) return i;
        if (i && here_[i] != here_[i - 1]) first_here_ = i;
        const auto first = first_there_.find(here_[i]);
        if (first == first_there_.end()) return NONE;
        const size_t at = first->second + i - first_here_;
        return at < there_.size() && there_[at] == here_[i] ? at : NONE;
    }

private:
    const std::vector<uint32_t> &there_, &here_;
    const bool same_;
    std::unordered_map<uint32_t, size_t> first_there_;      // of each owner's things
    size_t first_here_ = 0;
};

class Blender {
public:
    Blender(const Drawn &before, const Drawn &after, float alpha, Drawn *out)
        : before_(before), after_(after), alpha_(alpha), out_(out) {}

    void run() {
        Partners partners(before_.owners, after_.owners);
        std::vector<bool> found(before_.things.size());
        for (size_t i = 0; i < after_.things.size(); ++i) {
            const size_t partner = partners.of(i);
            if (partner == Partners::NONE) {
                if (late()) keep(after_, i);
                continue;
            }
            found[partner] = true;
            pair(partner, i);
        }
        for (size_t i = 0; i < found.size(); ++i)
            if (!found[i] && !late()) keep(before_, i);
    }

private:
    bool late() const { return alpha_ >= 0.5f; }

    void keep(const Drawn &from, size_t i) {
        add(from.things[i], from.owners[i], from, from.things[i].joint_offset, nullptr, 0);
    }

    void pair(size_t b, size_t a) {
        const dai_render_instance &was = before_.things[b], &is = after_.things[a];
        if (!goes_on(was, is)) return late() ? keep(after_, a) : keep(before_, b);
        dai_render_instance o = late() ? is : was;
        const Pose pose = blend(Pose{ was.position, was.rotation }, Pose{ is.position, is.rotation }, alpha_);
        o.position = pose.position;
        o.rotation = pose.rotation;
        o.scale = mix(was.scale, is.scale, alpha_);
        o.param = mix(was.param, is.param, alpha_);
        o.color = mix(was.color, is.color, alpha_);
        o.emissive = mix(was.emissive, is.emissive, alpha_);
        add(o, after_.owners[a], before_, was.joint_offset, &after_, is.joint_offset);
    }

    // The parts of one figure share its joints: those are blended once.
    void add(dai_render_instance o, uint32_t owner, const Drawn &from, uint32_t from_offset, const Drawn *to,
             uint32_t to_offset) {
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
        out_->owners.push_back(owner);
    }

    const Drawn &before_, &after_;
    const float alpha_;
    Drawn *out_;
    const float *joints_from_ = nullptr, *joints_to_ = nullptr;
    uint32_t joints_at_ = 0;
};

// Where a face has come or gone, the others hold still for half a tick: which weights are
// whose is not known then.
void blend_faces(const std::vector<float> &before, const std::vector<float> &after, float alpha, std::vector<float> *out) {
    *out = alpha >= 0.5f ? after : before;
    if (before.size() != after.size()) return;
    for (size_t i = 0; i < out->size(); ++i) (*out)[i] = mix(before[i], after[i], alpha);
}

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
    blend_faces(before.faces, after.faces, alpha, &out->faces);
}

std::vector<dai_render_instance> earlier(const Drawn &last, const dai_render_instance *things,
                                         const std::vector<uint32_t> &owners, const Behind *now) {
    std::vector<dai_render_instance> out(things, things + owners.size());
    Partners partners(last.owners, owners);
    for (size_t i = 0; i < out.size(); ++i) {
        const size_t partner = partners.of(i);
        if (partner == Partners::NONE || !goes_on(last.things[partner], out[i])) continue;
        dai_render_instance was = last.things[partner];
        was.joint_offset = now ? was.joint_offset + now->joints : out[i].joint_offset;
        was.face = !now || !was.face ? out[i].face : was.face + now->faces;
        out[i] = was;
    }
    return out;
}

}  // namespace daibetween
