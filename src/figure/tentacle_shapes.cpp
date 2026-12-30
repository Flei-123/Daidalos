// What each behaviour would like the chain to look like. One row in SHAPES per Want.
#include "tentacle.hpp"

namespace daifigure {
namespace {

const float PI = 3.14159265f;
const int SAMPLES = 48;

struct Input {
    const ChainShape &shape;
    const Base &base;
    const Order &order;
    const TentacleState &state;
    float total;
};

dai_vec3 turned(dai_vec3 v, dai_vec3 axis, float angle) {
    return daimath::rotate(axis_angle(axis, angle), v);
}

// Walks a dense curve in steps of the segment lengths; past its end it goes straight on.
void follow(const std::vector<dai_vec3> &curve, const ChainShape &shape, Directions *out) {
    size_t next = 1;
    dai_vec3 at = curve.front(), last = unit(sub(curve[1], curve[0]));
    for (size_t i = 0; i < shape.length.size(); ++i) {
        while (next < curve.size() && length(sub(curve[next], at)) < shape.length[i]) ++next;
        if (next < curve.size()) last = unit(sub(curve[next], at), last);
        at = add(at, scaled(last, shape.length[i]));
        (*out)[i] = last;
    }
}

void idle(const Input &in, Directions *out) {
    const dai_vec3 first = in.base.side, second = unit(cross(in.base.along, in.base.side));
    const float t = (float)in.state.time, phase = in.state.phase;
    for (size_t i = 0; i < out->size(); ++i) {
        const float u = (i + 0.5f) / out->size(), sway = in.order.sway * u;
        // Two waves of unrelated periods that travel outwards: it never visibly repeats.
        const float a = sway * 0.75f * std::sin(1.7f * t - 4.2f * u + phase);
        const float b = sway * 0.55f * std::sin(1.1f * t - 3.1f * u + 2.3f * phase + 1.9f);
        const float curl = 0.9f * u * u * std::sin(0.45f * t + phase);
        (*out)[i] = turned(turned(in.base.along, first, a + curl), second, b);
    }
}

void retract(const Input &in, Directions *out) {
    for (size_t i = 0; i < out->size(); ++i) {
        const float u = (i + 0.5f) / out->size();
        // A flat spiral that tightens to the tip, rocking a little so it looks alive.
        const float angle = 4.4f * PI * u * u + 0.06f * std::sin(2.0f * (float)in.state.time - 5 * u);
        const dai_vec3 lift = turned(in.base.along, in.base.side, angle);
        (*out)[i] = unit(add(lift, scaled(in.base.side, 0.12f * u)));
    }
}

void bezier(dai_vec3 a, dai_vec3 b, dai_vec3 c, dai_vec3 d, std::vector<dai_vec3> *out) {
    for (int k = 0; k <= SAMPLES; ++k) {
        const float t = (float)k / SAMPLES, s = 1 - t;
        const dai_vec3 p = add(add(scaled(a, s * s * s), scaled(b, 3 * s * s * t)),
                               add(scaled(c, 3 * s * t * t), scaled(d, t * t * t)));
        out->push_back(p);
    }
}

float length_of(const std::vector<dai_vec3> &curve) {
    float sum = 0;
    for (size_t i = 1; i < curve.size(); ++i) sum += length(sub(curve[i], curve[i - 1]));
    return sum;
}

// Root to target with the whole length: what is too much bows out sideways.
void reach(const Input &in, Directions *out) {
    const dai_vec3 from = in.base.position, to = in.state.target;
    const float far = length(sub(to, from));
    if (far > 0.97f * in.total) {
        const dai_vec3 way = unit(sub(to, from), in.base.along);
        for (size_t i = 0; i < out->size(); ++i) {
            const float early = std::max(0.0f, 1 - 4.0f * i / out->size());
            (*out)[i] = unit(add(way, scaled(in.base.along, early)));
        }
        return;
    }
    std::vector<dai_vec3> straight, curve;
    bezier(from, add(from, scaled(in.base.along, 0.35f * far + 0.1f * in.total)),
           sub(to, scaled(unit(sub(to, from), in.base.along), 0.3f * far)), to, &straight);
    float low = 0, high = in.total;
    for (int round = 0; round < 10; ++round) {
        const float middle = 0.5f * (low + high);
        curve = straight;
        for (int k = 0; k <= SAMPLES; ++k)
            curve[k] = add(curve[k], scaled(in.state.bulge, middle * std::sin(PI * k / SAMPLES)));
        (length_of(curve) > in.total ? high : low) = middle;
    }
    follow(curve, in.shape, out);
}

// Out of the root, onto a tangent of the post, then round it in a helix.
void wrap(const Input &in, Directions *out) {
    const Post &post = in.state.post;
    const float turning = in.state.turning;
    const float thick = in.shape.radius[in.shape.radius.size() / 2];
    const float ring = post.radius + thick * 1.15f + 0.01f + in.state.loose * (post.radius + 4 * thick);
    const float pitch = post.pitch > 0 ? post.pitch : 2.3f * thick;
    const dai_vec3 flat{ in.base.position.x - post.centre.x, 0, in.base.position.z - post.centre.z };
    const float apart = std::max(length(flat), ring + 1e-3f);
    const float start = std::atan2(flat.z, flat.x) + turning * std::acos(ring / apart);
    const auto on_helix = [&](float angle) {
        const float a = start + turning * angle;
        return dai_vec3{ post.centre.x + ring * std::cos(a), post.centre.y + pitch * (angle / (2 * PI) - 0.5f),
                         post.centre.z + ring * std::sin(a) };
    };
    const dai_vec3 entry = on_helix(0);
    const dai_vec3 onward = unit(sub(on_helix(0.05f), entry));
    const float handle = 0.4f * length(sub(entry, in.base.position));
    std::vector<dai_vec3> curve;
    bezier(in.base.position, add(in.base.position, scaled(in.base.along, handle)), sub(entry, scaled(onward, handle)),
           entry, &curve);
    const float step = 0.6f * in.total / (SAMPLES * std::sqrt(ring * ring + pitch * pitch / (4 * PI * PI)));
    for (int k = 1; k <= 2 * SAMPLES; ++k) curve.push_back(on_helix(step * k));
    follow(curve, in.shape, out);
}

using Shape = void (*)(const Input &, Directions *);
const Shape SHAPES[WANT_COUNT] = { idle, reach, wrap, retract };

}  // namespace

void wanted_directions(Want want, const ChainShape &shape, const Base &base, const Order &order,
                       const TentacleState &state, Directions *out) {
    float total = 0;
    for (float l : shape.length) total += l;
    out->assign(shape.length.size(), base.along);
    SHAPES[(int)want]({ shape, base, order, state, total }, out);
}

}  // namespace daifigure
