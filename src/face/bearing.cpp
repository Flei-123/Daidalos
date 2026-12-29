#include "bearing.hpp"

#include "../dai_vecmath.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace daiface {
namespace {

using daimath::conjugate;
using daimath::difference;
using daimath::qmul;
using daimath::rotate;

const float DEGREE = 0.017453293f;
const float HEAD_SHARE = 0.72f;                     // of the way the head goes, the eyes do the rest
const float HEAD_YAW = 62, HEAD_PITCH = 28;         // degrees, as far as it is comfortable
const float EYE_YAW = 30, EYE_PITCH = 20;
const float NECK_SHARE = 0.4f;                      // of the turn of the head
const float BEHIND_FROM = 110, BEHIND_TO = 150;     // nobody follows a thing behind his back
const float BREATH_CHEST = 1.1f, BREATH_SHOULDER = 1.4f;       // degrees

float smooth(float t) {
    t = std::min(std::max(t, 0.0f), 1.0f);
    return t * t * (3 - 2 * t);
}

float within(float v, float limit) { return std::min(std::max(v, -limit), limit); }

struct Angles { float yaw, pitch; };

Angles angles_of(dai_vec3 d) {
    return { std::atan2(d.x, d.z) / DEGREE, std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) / DEGREE };
}

dai_quat about(dai_vec3 axis, float degrees) {
    const float half = degrees * DEGREE / 2, s = std::sin(half);
    return { axis.x * s, axis.y * s, axis.z * s, std::cos(half) };
}

// Left is +X, ahead +Z: looking up turns about -X.
dai_quat turned(Angles a, float roll = 0) {
    return qmul(qmul(about({ 0, 1, 0 }, a.yaw), about({ 1, 0, 0 }, -a.pitch)), about({ 0, 0, 1 }, roll));
}

class Body {
public:
    Body(const dai_model *model, std::vector<float> *trs) : trs_(*trs) {
        const uint32_t count = std::min(dai_model_hierarchy_count(model), (uint32_t)(trs->size() / 10));
        names_.resize(count);
        parents_.assign(count, -1);
        for (uint32_t i = 0; i < count; ++i) {
            const char *name = "";
            dai_model_hierarchy_node(model, i, &name, &parents_[i]);
            names_[i] = name;
        }
    }

    int find(const char *name) const {
        const auto found = std::find(names_.begin(), names_.end(), name);
        return found == names_.end() ? -1 : (int)(found - names_.begin());
    }

    dai_quat turn_of(int joint) const {
        dai_quat out{ 0, 0, 0, 1 };
        for (int j = joint; j >= 0; j = parents_[(size_t)j]) out = qmul(local(j), out);
        return out;
    }

    dai_vec3 place_of(int joint) const {
        dai_vec3 out{ 0, 0, 0 };
        for (int j = joint; j >= 0; j = parents_[(size_t)j]) {
            const float *t = &trs_[(size_t)j * 10];
            out = rotate(local(j), out);
            out = { out.x + t[0], out.y + t[1], out.z + t[2] };
        }
        return out;
    }

    // In the joint's own frame, on top of what the clip did.
    void turn(int joint, dai_quat by) {
        if (joint < 0) return;
        const dai_quat q = qmul(local(joint), by);
        float *r = &trs_[(size_t)joint * 10 + 3];
        r[0] = q.x; r[1] = q.y; r[2] = q.z; r[3] = q.w;
    }

private:
    dai_quat local(int joint) const {
        const float *r = &trs_[(size_t)joint * 10 + 3];
        return { r[0], r[1], r[2], r[3] };
    }

    std::vector<float> &trs_;
    std::vector<std::string> names_;
    std::vector<int32_t> parents_;
};

Angles seen_from(const Body &body, int joint, int head, dai_vec3 at) {
    const dai_vec3 way = difference(at, body.place_of(joint));
    return angles_of(rotate(conjugate(body.turn_of(head)), way));
}

void breathe(Body &body, float breath) {
    const float in = breath - 0.5f;
    for (const char *joint : { "chest", "upper_chest" }) body.turn(body.find(joint), about({ 1, 0, 0 }, -BREATH_CHEST * in));
    body.turn(body.find("neck"), about({ 1, 0, 0 }, 1.6f * BREATH_CHEST * in));     // the look stays where it was
    body.turn(body.find("clavicle_l"), about({ 0, 0, 1 }, BREATH_SHOULDER * in));
    body.turn(body.find("clavicle_r"), about({ 0, 0, 1 }, -BREATH_SHOULDER * in));
}

void turn_head(Body &body, int head, Angles by, float roll) {
    const int neck = body.find("neck");
    const float share = neck < 0 ? 0 : NECK_SHARE;
    body.turn(neck, turned({ by.yaw * share, by.pitch * share }, roll * share));
    body.turn(head, turned({ by.yaw * (1 - share), by.pitch * (1 - share) }, roll * (1 - share)));
}

}  // namespace

bool joint_place(dai_model *model, const char *name, dai_vec3 *out) {
    std::vector<float> trs((size_t)dai_model_hierarchy_count(model) * 10);
    dai_model_sample(model, -1, 0, trs.data(), (uint32_t)(trs.size() / 10));
    const Body body(model, &trs);
    const int joint = body.find(name);
    if (joint >= 0) *out = body.place_of(joint);
    return joint >= 0;
}

Bearing bear(const dai_model *model, const Gaze &gaze, const Life &life, float amount, std::vector<float> *trs) {
    Body body(model, trs);
    const int head = body.find("head"), eyes[] = { body.find("eye_l"), body.find("eye_r") };
    if (head < 0) return {};
    breathe(body, 0.5f + (life.breath - 0.5f) * amount);
    Angles head_way{ life.head_yaw * amount, life.head_pitch * amount };
    float eyes_on = 0;
    if (gaze.on) {
        const Angles all = seen_from(body, eyes[0] >= 0 ? eyes[0] : head, head, gaze.at);
        const float seen = 1 - smooth((std::fabs(all.yaw) - BEHIND_FROM) / (BEHIND_TO - BEHIND_FROM));
        const float follows = seen * smooth((gaze.attention - 0.2f) / 0.8f) * HEAD_SHARE;
        eyes_on = seen * smooth(gaze.attention / 0.35f);
        head_way.yaw += within(all.yaw * follows, HEAD_YAW);
        head_way.pitch += within(all.pitch * follows, HEAD_PITCH);
    }
    turn_head(body, head, head_way, life.head_roll * amount);
    Bearing out;
    for (int eye : eyes) {
        if (eye < 0) continue;
        Angles way{ 0, 0 };
        if (gaze.on) way = seen_from(body, eye, head, gaze.at);
        way.yaw = within(way.yaw, EYE_YAW) * eyes_on + life.eye_yaw * amount;
        way.pitch = within(way.pitch, EYE_PITCH) * eyes_on + life.eye_pitch * amount;
        body.turn(eye, turned(way));
        out.eyes_up += 0.5f * way.pitch / EYE_PITCH;
    }
    return out;
}

}  // namespace daiface
