#include "under_hat.hpp"

#include "skull.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

using namespace daimodel;

namespace {

const double PI = 3.14159265358979323846;
const double GAP = 0.003;          /* metres between hair and hat */
const double LEAST = 0.0025;       /* hair lies on the skin, not in it */
const double SNUG = 0.04;          /* one sees the hair in a hood that stands off further */
const double SPRING = 0.07;        /* so far below a rim hair is free again */
const double SIGHT = 0.015;        /* one looks so far in under a rim */
const double FAR = 0.4;
const int PULLS = 8;
const int AROUND = 120, UP = 90;   /* steps of the search for the rim: 3 and 2 degrees */

/* Hair keeps its layers: the outer ones are pressed most, none past `room`. */
double squeeze(double thick, double room) {
    const double half = 0.5 * room;
    return thick <= half ? thick : half + half * (1 - std::exp(-(thick - half) / half));
}

double ease(double t) { t = std::max(0.0, std::min(1.0, t)); return t * t * (3 - 2 * t); }

/* Per direction around the head: where the hat ends below, 0 = there is none. */
std::vector<double> find_rim(const Skull &skull, const Bvh &hat, std::vector<Bearing> *lowest) {
    std::vector<double> far(size_t(AROUND), 0);
    lowest->resize(far.size());
    daipar::for_rows(AROUND, [&](int a) {
        const double around = 2 * PI * a / AROUND;
        for (int u = UP; u > -UP / 2; --u) {
            const Bearing here = { around, 0.5 * PI * u / UP };
            Hit hit;
            if (hat.ray(skull.middle(), direction(here), FAR, &hit)) { far[size_t(a)] = hit.t; (*lowest)[size_t(a)] = here; }
            else if (far[size_t(a)] > 0) return;
        }
    }, 1);
    return far;
}

class Press {
public:
    Press(const Body &wearer, const Sheet &hat) : skull_(wearer), hat_(hat), mesh_(solid(hat)), surface_(mesh_), far_(find_rim(skull_, surface_, &rim_)) {}

    /* True where the hat hides the point. */
    bool operator()(V3 *p, Grip *grip) const {
        const V3 off = sub(*p, skull_.middle());
        const double far = length(off);
        if (far <= 0) return false;
        const V3 way = mul(off, 1 / far);
        const double skin = skull_.skin(way);
        Hit hit;
        if (!covers(way, skin, &hit)) { spring(way, far, skin, p); return false; }
        *p = add(skull_.middle(), mul(way, pressed(far, skin, hit.t)));
        *grip = hat_.grips[mesh_.idx[size_t(hit.triangle) * 3]];
        return hit.t < skin + SNUG;
    }

    /* A strand is straight between its points: one that comes out from under the hat and
     * springs free must not cut through the rim. Pulls `out` in until it does not. */
    void clear_rim(const V3 &in, V3 *out) const {
        for (int i = 0; i < PULLS; ++i) {
            const V3 way = sub(*out, in), off = sub(*out, skull_.middle());
            const double far = length(off), long_way = length(way);
            if (long_way <= 0 || far <= 0 || !surface_.occluded(in, mul(way, 1 / long_way), long_way)) return;
            const V3 up = mul(off, 1 / far);
            const double skin = skull_.skin(up) + LEAST;
            if (far <= skin) return;
            *out = add(skull_.middle(), mul(up, i + 1 == PULLS ? skin : lerp(far, skin, 0.3)));
        }
    }

private:
    /* The first layer off the skin. Some published hats dip into the head, whose skin they
     * hide there: then it is the last one below. */
    bool covers(V3 way, double skin, Hit *hit) const {
        if (surface_.ray(skull_.at(bearing_of(way), skin), way, FAR, hit)) { hit->t += skin; return true; }
        return surface_.ray(skull_.at(bearing_of(way), skin), mul(way, -1), skin, hit) && (hit->t = skin - hit->t, true);
    }

    static double pressed(double far, double skin, double hat) {
        const double room = hat - GAP - skin;
        if (room < LEAST) return std::min(far, hat - GAP);
        return far <= skin ? far : skin + squeeze(far - skin, room);
    }

    void spring(V3 way, double far, double skin, V3 *p) const {
        const double turn = bearing_of(way).around / (2 * PI);
        const size_t a = size_t(std::lround((turn - std::floor(turn)) * AROUND)) % size_t(AROUND);
        if (far_[a] <= 0 || bearing_of(way).up > rim_[a].up) return;
        const double free = ease(length(sub(*p, skull_.at(rim_[a], far_[a]))) / SPRING);
        *p = add(skull_.middle(), mul(way, lerp(pressed(far, skin, std::max(far_[a], skin + GAP + LEAST)), far, free)));
    }

    static double lerp(double a, double b, double t) { return a + (b - a) * t; }

    Skull skull_;
    const Sheet &hat_;
    TriMesh mesh_;
    Bvh surface_;
    std::vector<Bearing> rim_;
    std::vector<double> far_;
};

} // namespace

void press_under(const Body &wearer, const Sheet &hat, Sheet *hair) {
    const Press press(wearer, hat);
    std::vector<uint8_t> under(hair->points.size(), 0);
    daipar::for_rows(int(under.size()), [&](int i) { under[size_t(i)] = press(&hair->points[size_t(i)], &hair->grips[size_t(i)]); }, 64);
    for (const Quad &q : hair->quads)
        for (size_t a = 0; a < 4; ++a)
            for (size_t b = 0; b < 4; ++b)
                if (under[q.v[a]] && !under[q.v[b]]) press.clear_rim(hair->points[q.v[a]], &hair->points[q.v[b]]);
    if (!hat.opaque) return;
    hair->sight = SIGHT;
    hair->buried.resize(under.size(), false);
    for (size_t i = 0; i < under.size(); ++i) if (under[i]) hair->buried[i] = true;
}

} // namespace daihuman
