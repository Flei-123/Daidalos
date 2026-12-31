// Lengths, bend limit and obstacles: relaxation that lets a contact be felt up the
// chain, then one root to tip pass that makes lengths and bends exact.
#include "tentacle.hpp"

namespace daifigure {
namespace {

const int ROUNDS = 4;
const int PUSHES = 6;
const float ROOT_BEND = 0.8f;       // rad the first segment may leave the base direction
const int RINGS = 3;
const int SPOKES = 8;
const float RING_STEP = 0.1f;       // rad; a segment turned by this moves the tail a few cm
const float TOUCH = 0.008f;         // m into the skin a move may end with
const float FREE_BEND = 0.85f;      // of the limit; the rest is kept for getting out of contacts
const float LEAN = 0.05f;           // rad or so per retry, away from what was hit
const size_t BACK = 6;
const int RETRIES = 6;
const float EVEN = 0.12f;          // of the way to between its neighbours, per round: spreads a corner
const float SKIN = 0.003f;          // m kept clear, or rounding leaves points inside

// Deepest contact of a ball; 0: clear.
float push_of(const Obstacles &o, dai_vec3 p, float radius, dai_vec3 *way) {
    float deepest = 0;
    dai_vec3 n;
    for (const Solid &solid : o.solids) {
        const float d = depth_in(solid, p, radius, &n);
        if (d > deepest) { deepest = d; *way = n; }
    }
    float height;
    if (o.ground && o.ground({ p.x, p.y + 0.5f, p.z }, &height) && height + radius - p.y > deepest) {
        deepest = height + radius - p.y;
        *way = { 0, 1, 0 };
    }
    return deepest;
}

void keep_apart(dai_vec3 *a, dai_vec3 *b, float wanted, bool only_push, float share_a) {
    const dai_vec3 d = sub(*b, *a);
    const float now = length(d);
    if (now < 1e-6f || (only_push && now >= wanted)) return;
    const dai_vec3 fix = scaled(d, (now - wanted) / now);
    *a = add(*a, scaled(fix, share_a));
    *b = sub(*b, scaled(fix, 1 - share_a));
}

void relax(const ChainShape &s, const Obstacles &o, std::vector<dai_vec3> &p) {
    const float open = std::cos(0.5f * s.max_bend);
    // Smoothing per round shrinks a curve the more, the longer its segments are.
    const float fine = std::min(1.f, s.length.size() / 24.f), even = EVEN * fine * fine;
    dai_vec3 way;
    for (size_t i = 1; i < p.size(); ++i) {
        // Segments are never shorter than allowed, nor two of them folded tighter.
        keep_apart(&p[i - 1], &p[i], s.length[i - 1], false, i == 1 ? 0.f : 0.5f);
        if (i >= 2)
            keep_apart(&p[i - 2], &p[i], (s.length[i - 2] + s.length[i - 1]) * open, true, i == 2 ? 0.f : 0.5f);
        if (i >= 2 && i + 1 < p.size())
            p[i] = add(p[i], scaled(sub(scaled(add(p[i - 1], p[i + 1]), 0.5f), p[i]), even));
        const float point = push_of(o, p[i], s.radius[i] + SKIN, &way);
        if (point > 0) p[i] = add(p[i], scaled(way, point));
        const float middle = push_of(o, scaled(add(p[i - 1], p[i]), 0.5f),
                                     0.5f * (s.radius[i - 1] + s.radius[i]) + SKIN, &way);
        if (middle <= 0) continue;
        p[i] = add(p[i], scaled(way, middle));
        if (i > 1) p[i - 1] = add(p[i - 1], scaled(way, middle));
    }
}

// The direction nearest to `wanted` that is within `limit` of `before`.
dai_vec3 within(dai_vec3 before, dai_vec3 wanted, float limit) {
    const float c = std::max(-1.f, std::min(1.f, dot(before, wanted)));
    if (std::acos(c) <= limit) return wanted;
    const dai_vec3 across = unit(sub(wanted, scaled(before, c)), unit(cross(before, { 0.3f, 0.5f, 0.8f })));
    return unit(add(scaled(before, std::cos(limit)), scaled(across, std::sin(limit))));
}

// How deep the segment that leaves `from` towards `dir` sits; `way` leads out.
float segment_depth(const ChainShape &s, const Obstacles &o, size_t i, dai_vec3 from, dai_vec3 dir, dai_vec3 *way) {
    const float len = s.length[i - 1];
    const float end = push_of(o, add(from, scaled(dir, len)), s.radius[i] + SKIN, way);
    if (end > 0) return end;
    // Turning about `from` moves the middle half as far as the end.
    return 2 * push_of(o, add(from, scaled(dir, 0.5f * len)), 0.5f * (s.radius[i - 1] + s.radius[i]) + SKIN, way);
}

// The clear direction nearest to `dir` on widening rings around it; `dir` if none is.
dai_vec3 way_round(const ChainShape &s, const Obstacles &o, size_t i, dai_vec3 from, dai_vec3 dir, dai_vec3 before,
                   float limit, float *depth) {
    const dai_vec3 u = unit(cross(dir, std::fabs(dir.y) < 0.9f ? dai_vec3{ 0, 1, 0 } : dai_vec3{ 1, 0, 0 }));
    const dai_vec3 v = cross(dir, u);
    dai_vec3 way;
    for (int ring = 1; ring <= RINGS; ++ring)
        for (int k = 0; k < SPOKES; ++k) {
            const float out = RING_STEP * ring, a = 6.2831853f * k / SPOKES;
            const dai_vec3 aside = add(scaled(u, std::cos(a)), scaled(v, std::sin(a)));
            const dai_vec3 tried = within(before, unit(add(scaled(dir, std::cos(out)), scaled(aside, std::sin(out)))), limit);
            const float found = segment_depth(s, o, i, from, tried, &way);
            if (found > 0) continue;
            *depth = found;
            return tried;
        }
    return dir;
}

// Root to tip: each segment points at its relaxed place, which makes lengths and bends
// exact. A segment with no way out sends the pass a few back to lean away earlier.
void exact(const ChainShape &s, const Base &base, const Obstacles &o, const std::vector<dai_vec3> &old, float turn,
           const std::vector<dai_vec3> &relaxed, std::vector<dai_vec3> &p) {
    std::vector<dai_vec3> lean(p.size(), { 0, 0, 0 });
    dai_vec3 way;
    int retries = 0;
    p[0] = base.position;
    for (size_t i = 1; i < p.size(); ++i) {
        const float len = s.length[i - 1], limit = i == 1 ? ROOT_BEND : s.max_bend;
        const float easy = i == 1 ? ROOT_BEND : FREE_BEND * s.max_bend;
        const dai_vec3 before = i > 1 ? unit(sub(p[i - 1], p[i - 2]), base.along) : base.along;
        const dai_vec3 was = unit(sub(old[i], old[i - 1]), before);
        const dai_vec3 aim = within(was, unit(sub(relaxed[i], p[i - 1]), was), turn);
        dai_vec3 dir = within(before, unit(add(aim, lean[i])), easy);
        float depth = segment_depth(s, o, i, p[i - 1], dir, &way);
        for (int push = 0; push < PUSHES && depth > 0; ++push) {
            dir = within(before, unit(add(scaled(dir, len), scaled(way, depth)), dir), limit);
            depth = segment_depth(s, o, i, p[i - 1], dir, &way);
        }
        if (depth > TOUCH && i > 1) dir = way_round(s, o, i, p[i - 1], dir, before, limit, &depth);
        p[i] = add(p[i - 1], scaled(dir, len));
        // The root segment sits in whatever the chain grows from.
        if (depth <= TOUCH || i == 1 || retries++ >= RETRIES) continue;
        const size_t back = i > BACK ? i - BACK : 1;
        for (size_t j = back; j <= i; ++j) lean[j] = add(lean[j], scaled(way, LEAN));
        i = back - 1;
    }
}

}  // namespace

void tentacle_solve(const ChainShape &shape, const Base &base, const Obstacles &obstacles,
                    const std::vector<dai_vec3> &old, float turn, float most, std::vector<dai_vec3> *point) {
    std::vector<dai_vec3> relaxed = *point;
    for (int round = 0; round < ROUNDS; ++round) {
        relaxed[0] = base.position;
        relax(shape, obstacles, relaxed);
    }
    // A shape that leapt or ended inside something is tried again in smaller steps;
    // no step at all leaves the last clear shape.
    std::vector<dai_vec3> &p = *point;
    for (float part : { 1.f, 0.4f, 0.1f }) {
        exact(shape, base, obstacles, old, turn * part, relaxed, p);
        float leapt = 0;
        for (size_t i = 1; i < p.size(); ++i) leapt = std::max(leapt, length(sub(p[i], old[i])));
        if (leapt <= most && tentacle_depth(shape, obstacles, p) <= TOUCH) return;
    }
    p = old;
    p[0] = base.position;
}

float tentacle_depth(const ChainShape &shape, const Obstacles &obstacles, const std::vector<dai_vec3> &p) {
    float deepest = 0;
    dai_vec3 way;
    // The root is where the host put it, inside whatever it grows from.
    for (size_t i = 2; i < p.size(); ++i) {
        deepest = std::max(deepest, push_of(obstacles, p[i], shape.radius[i], &way));
        deepest = std::max(deepest, push_of(obstacles, scaled(add(p[i - 1], p[i]), 0.5f),
                                            0.5f * (shape.radius[i - 1] + shape.radius[i]), &way));
    }
    return deepest;
}

}  // namespace daifigure
