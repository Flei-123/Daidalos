// Position based dynamics: points fly on by themselves, then the threads and
// whatever is in the way put them back, a little per pass.
#include "cloth.hpp"

#include "bvh.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kStep = 1.0 / 60;         /* seconds */
const double kDamping = 0.03;          /* speed lost per step */
const double kBlow = 40;               /* m/s^2 the filling presses with at most */
const double kFriction = 0.85;         /* share of a slide that lying cloth takes back */
/* A point may not travel further than the search for the body reaches, or it
 * passes through a thin arm rest between two steps. */
const double kReach = 0.03, kFastest = 0.5 * kReach;

double volume_of(const Cloth &c) {
    double six = 0;
    for (size_t i = 0; i < c.idx.size(); i += 3)
        six += dot(c.pos[c.idx[i]], cross(c.pos[c.idx[i + 1]], c.pos[c.idx[i + 2]]));
    return six / 6;
}

std::vector<V3> normals_of(const Cloth &c) {
    std::vector<V3> n(c.pos.size(), v3(0, 0, 0));
    for (size_t i = 0; i < c.idx.size(); i += 3) {
        const V3 a = c.pos[c.idx[i]];
        const V3 face = cross(sub(c.pos[c.idx[i + 1]], a), sub(c.pos[c.idx[i + 2]], a));
        for (int k = 0; k < 3; ++k) n[c.idx[i + k]] = add(n[c.idx[i + k]], face);
    }
    for (V3 &v : n) v = normalise(v);
    return n;
}

/* Presses hard while the filling lacks room and lets go when it has it. */
void fly(Cloth &c, const Settling &how, std::vector<V3> &before) {
    std::vector<V3> out;
    double blow = 0;
    if (how.volume > 0) {
        blow = kBlow * std::max(-1.0, std::min(1.0, 10 * (1 - volume_of(c) / how.volume)));
        out = normals_of(c);
    }
    for (size_t i = 0; i < c.pos.size(); ++i) {
        if (c.pinned[i]) continue;
        V3 move = mul(sub(c.pos[i], before[i]), 1 - kDamping);
        move.y -= how.gravity * kStep * kStep;
        if (blow != 0) move = add(move, mul(out[i], blow * kStep * kStep));
        const double far = length(move);
        if (far > kFastest) move = mul(move, kFastest / far);
        before[i] = c.pos[i];
        c.pos[i] = add(c.pos[i], move);
    }
}

void tighten(Cloth &c) {
    for (const Thread &t : c.threads) {
        const double wa = c.pinned[t.a] ? 0 : 1, wb = c.pinned[t.b] ? 0 : 1;
        if (wa + wb == 0) continue;
        const V3 d = sub(c.pos[t.b], c.pos[t.a]);
        const double now = length(d);
        if (now < 1e-9) continue;
        const double share = (now > t.rest ? t.pull : t.push) * (now - t.rest) / now / (wa + wb);
        c.pos[t.a] = add(c.pos[t.a], mul(d, share * wa));
        c.pos[t.b] = sub(c.pos[t.b], mul(d, share * wb));
    }
}

/* Puts a point back outside, most of the way it slid along the surface too:
 * without that a blanket creeps off the arm rest it was thrown over. */
void rest_on(V3 &p, V3 &before, V3 place, V3 normal) {
    const V3 way = sub(place, before);
    const V3 slide = sub(way, mul(normal, dot(way, normal)));
    p = before = sub(place, mul(slide, kFriction));
}

void collide(Cloth &c, const Settling &how, std::vector<V3> &before) {
    for (size_t i = 0; i < c.pos.size(); ++i) {
        if (c.pinned[i]) continue;
        V3 &p = c.pos[i];
        Hit hit;
        if (how.body && how.body->closest(p, kReach, &hit)) {
            const V3 face = normalise(face_normal(how.body->mesh(), hit.triangle)), away = sub(p, hit.point);
            const bool outside = dot(away, face) > 0;
            if (!outside || length(away) < how.gap)
                rest_on(p, before[i], add(hit.point, mul(outside ? normalise(away) : face, how.gap)), face);
        }
        if (how.has_floor && p.y < how.floor) rest_on(p, before[i], v3(p.x, how.floor, p.z), v3(0, 1, 0));
    }
}

} // namespace

void settle(Cloth &cloth, const Settling &how) {
    std::vector<V3> before = cloth.pos;
    for (int step = 0; step < how.steps; ++step) {
        fly(cloth, how, before);
        for (int pass = 0; pass < how.passes; ++pass) tighten(cloth);
        if (how.body || how.has_floor) collide(cloth, how, before);
    }
}

} // namespace daimodel
