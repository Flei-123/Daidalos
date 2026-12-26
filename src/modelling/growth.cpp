// Space colonisation: places in the crown pull at the nearest wood, which grows
// a step towards them; a place that has been reached is taken. Branches keep
// clear of each other by themselves, and where there are no places stays a gap.
#include "growth.hpp"

#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const int    kMaxPlaces = 20000, kMaxNodes = 20000, kMaxRounds = 400;
const int    kTriesPerPlace = 40;       /* a crown that is all gap ends */
const double kNoiseSpread = 0.45;       /* most of gradient_noise lies within this of 0 */
const int    kSmoothingRounds = 2;
const double kFlareReach = 2.5;         /* times the radius of the foot */

struct Settings {
    std::vector<Path> stems;
    std::vector<CrownBall> crown;
    int      places = 800;
    double   hollow = 0;                /* share of each ball's radius without places */
    double   gaps = 0, gap_size = 2;    /* share of the crown that stays empty, metres */
    double   step = 0.3, reach = 4, clear = 0.6;
    double   bare = 0;                  /* share of each stem without branches */
    double   lift = 0, crooked = 0.1;
    double   foot = 0.2, tip = 0.005;
    double   flare = 0;                 /* how much wider the foot is where it meets the ground */
    uint32_t seed = 1;
};

bool read_settings(const Json &j, const std::string &name, Settings &s, std::string *err) {
    const std::string where = "growth " + name + ": ";
    const Skeleton none;
    const Json *stems = j.get("stems"), *crown = j.get("crown");
    for (size_t i = 0; stems && i < stems->size(); ++i) {
        Path p;
        if (!read_path(stems->at(i), none, p, err)) return fail(err, where + *err);
        p.smooth = true;
        s.stems.push_back(p);
    }
    if (s.stems.empty()) return fail(err, where + "needs \"stems\", a list of paths");
    for (size_t i = 0; crown && i < crown->size(); ++i) {
        const CrownBall b{ vector3(*crown->at(i), "at", v3(0, 0, 0)), vector3(*crown->at(i), "radii", v3(0, 0, 0)) };
        if (b.radii.x <= 0 || b.radii.y <= 0 || b.radii.z <= 0) return fail(err, where + "a \"crown\" is a list of { at, radii }");
        s.crown.push_back(b);
    }
    s.places = std::max(0, std::min(kMaxPlaces, integer(j, "places", s.places)));
    s.hollow = std::max(0.0, std::min(0.95, number(j, "hollow", s.hollow)));
    s.gaps = number(j, "gaps", s.gaps);
    s.gap_size = number(j, "gap_size", s.gap_size);
    s.step = number(j, "step", s.step);
    s.reach = number(j, "reach", s.reach);
    s.clear = number(j, "clear", s.clear);
    s.bare = number(j, "bare", s.bare);
    s.lift = number(j, "lift", s.lift);
    s.crooked = number(j, "crooked", s.crooked);
    range(j, "radius", &s.foot, &s.tip);
    s.flare = number(j, "flare", s.flare);
    s.seed = static_cast<uint32_t>(integer(j, "seed", 1));
    if (s.step <= 0 || s.gap_size <= 0) return fail(err, where + "\"step\" and \"gap_size\" are lengths");
    /* wood that stops before a place is taken would circle around it */
    if (s.clear < s.step) return fail(err, where + "\"clear\" may not be shorter than \"step\"");
    if (s.tip <= 0 || s.foot < s.tip) return fail(err, where + "\"radius\" is [foot, tip], thinner at the tip");
    return true;
}

struct Node {
    V3     at;
    int    parent = -1;
    double radius = 0;
    double along = 1e9;         /* metres from the foot of its stem */
    int    thickest = -1;       /* the child that carries on the branch */
    bool   buds = true, given = false;
};

struct Place { V3 at; int nearest = -1; double distance = 1e30; bool taken = false; };

class Grower {
public:
    explicit Grower(const Settings &s) : s_(s) {}

    Growth grow() {
        plant();
        strew();
        for (int round = 0; round < kMaxRounds && nodes_.size() < kMaxNodes; ++round)
            if (!sprout(round)) break;
        thicken();
        for (int i = 0; i < kSmoothingRounds; ++i) smooth();
        return branches();
    }

private:
    double random(int i, int what) const { return hash01(hash3(i, what, 11, s_.seed)); }

    /* The wood a stem forks from, if it begins at another one. */
    int fork_at(V3 p) const {
        for (size_t i = 0; i < nodes_.size(); ++i)
            if (length(sub(nodes_[i].at, p)) < s_.step) return static_cast<int>(i);
        return -1;
    }

    void plant() {
        for (const Path &stem : s_.stems) {
            const int count = std::max(1, static_cast<int>(std::lround(stem.length() / s_.step)));
            const int fork = fork_at(stem.position(0));
            for (int i = fork < 0 ? 0 : 1; i <= count; ++i) {
                Node n;
                const double u = static_cast<double>(i) / count;
                n.at = stem.position(u);
                n.parent = i == (fork < 0 ? 0 : 1) ? fork : static_cast<int>(nodes_.size()) - 1;
                n.buds = u >= s_.bare;
                n.given = true;
                if (fork < 0) n.along = u * stem.length();
                nodes_.push_back(n);
            }
        }
    }

    bool in_a_gap(V3 p) const {
        if (s_.gaps <= 0) return false;
        return gradient_noise(mul(p, 1 / s_.gap_size), s_.seed + 101) < (2 * s_.gaps - 1) * kNoiseSpread;
    }

    /* Even over the volume of all balls together. */
    void strew() {
        double total = 0;
        for (const CrownBall &b : s_.crown) total += b.radii.x * b.radii.y * b.radii.z;
        const double core = std::pow(s_.hollow, 3);
        for (int i = 0; static_cast<int>(places_.size()) < s_.places && i < s_.places * kTriesPerPlace && total > 0; ++i) {
            double which = random(i, 0) * total;
            size_t b = 0;
            while (b + 1 < s_.crown.size() && which > volume(b)) which -= volume(b++);
            const double y = 2 * random(i, 1) - 1, turn = 6.28318530717958647692 * random(i, 2), level = std::sqrt(1 - y * y);
            const double r = std::cbrt(core + (1 - core) * random(i, 3));
            const CrownBall &ball = s_.crown[b];
            Place p;
            p.at = add(ball.at, v3(ball.radii.x * r * level * std::cos(turn), ball.radii.y * r * y, ball.radii.z * r * level * std::sin(turn)));
            if (!in_a_gap(p.at)) places_.push_back(p);
        }
        for (size_t n = 0; n < nodes_.size(); ++n) pull(static_cast<int>(n));
    }
    double volume(size_t b) const { const V3 &r = s_.crown[b].radii; return r.x * r.y * r.z; }

    /* Tells every place about new wood. */
    void pull(int node) {
        if (!nodes_[node].buds) return;
        for (Place &p : places_) {
            if (p.taken) continue;
            const double d = length(sub(p.at, nodes_[node].at));
            if (d < p.distance) { p.distance = d; p.nearest = node; }
            p.taken = p.distance < s_.clear;
        }
    }

    bool sprout(int round) {
        std::map<int, V3> pulls;            /* ordered: the result may not depend on addresses */
        for (const Place &p : places_)
            if (!p.taken && p.nearest >= 0 && p.distance < s_.reach) {
                V3 &sum = pulls.emplace(p.nearest, v3(0, 0, 0)).first->second;
                sum = add(sum, normalise(sub(p.at, nodes_[p.nearest].at)));
            }
        const size_t before = nodes_.size();
        for (const auto &entry : pulls) {
            const int i = static_cast<int>(nodes_.size()) + round;
            const V3 stray = v3(random(i, 5) - 0.5, random(i, 6) - 0.5, random(i, 7) - 0.5);
            const V3 way = normalise(add(normalise(entry.second), add(v3(0, s_.lift, 0), mul(stray, 2 * s_.crooked))));
            Node n;
            n.at = add(nodes_[entry.first].at, mul(way, s_.step));
            n.parent = entry.first;
            if (!crowded(n)) nodes_.push_back(n);
        }
        for (size_t n = before; n < nodes_.size(); ++n) pull(static_cast<int>(n));
        return nodes_.size() > before;
    }

    /* Two places on opposite sides pull the same bud out again and again. */
    bool crowded(const Node &n) const {
        for (const Node &other : nodes_)
            if (length(sub(other.at, n.at)) < 0.3 * s_.step) return true;
        return false;
    }

    /* A branch is as thick as what it carries: everything that grows out of it,
     * counted in steps, on a power that gives foot and tip the thickness asked for. */
    void thicken() {
        std::vector<double> load(nodes_.size(), 1);
        double most = 2;
        for (size_t i = nodes_.size(); i-- > 0;) {
            most = std::max(most, load[i]);
            if (nodes_[i].parent < 0) continue;
            load[nodes_[i].parent] += load[i];
            int &thickest = nodes_[nodes_[i].parent].thickest;
            /* a stem goes on to its given end, whatever leaves it */
            const auto rank = [&](size_t n) { return (nodes_[n].given ? kMaxNodes : 0) + load[n]; };
            if (thickest < 0 || rank(i) >= rank(thickest)) thickest = static_cast<int>(i);
        }
        const double power = std::log(s_.foot / s_.tip) / std::log(most);
        for (size_t i = 0; i < nodes_.size(); ++i)
            nodes_[i].radius = s_.tip * std::pow(load[i], power) * (1 + s_.flare * std::exp(-nodes_[i].along / (kFlareReach * s_.foot)));
    }

    void smooth() {
        std::vector<V3> at;
        for (const Node &n : nodes_) at.push_back(n.at);
        for (size_t i = 0; i < nodes_.size(); ++i) {
            const Node &n = nodes_[i];
            if (n.given || n.parent < 0 || n.thickest < 0) continue;
            nodes_[i].at = add(mul(at[i], 0.5), mul(add(at[n.parent], at[n.thickest]), 0.25));
        }
    }

    Growth branches() const {
        Growth out;
        out.crown = s_.crown;
        std::vector<int> first;
        for (size_t i = 0; i < nodes_.size(); ++i)
            if (nodes_[i].parent < 0) first.push_back(static_cast<int>(i));
        for (size_t i = 0; i < nodes_.size(); ++i)
            if (nodes_[i].parent >= 0 && nodes_[nodes_[i].parent].thickest != static_cast<int>(i)) first.push_back(static_cast<int>(i));
        for (int start : first) {
            Branch b;
            if (nodes_[start].parent >= 0) {        /* begins inside the wood it leaves */
                b.points.push_back(nodes_[nodes_[start].parent].at);
                b.radii.push_back(nodes_[start].radius);
            }
            for (int i = start; i >= 0; i = nodes_[i].thickest) {
                b.points.push_back(nodes_[i].at);
                b.radii.push_back(nodes_[i].radius);
            }
            if (b.points.size() > 1) out.branches.push_back(b);
        }
        return out;
    }

    const Settings    &s_;
    std::vector<Node>  nodes_;          /* parents before children */
    std::vector<Place> places_;
};

/* The point of a branch at a fractional index. */
V3 between(const Branch &b, double at) {
    const size_t i = std::min(b.points.size() - 2, static_cast<size_t>(at));
    return lerp(b.points[i], b.points[i + 1], at - i);
}

/* The index at which the branch, thinning, passes the radius. */
double passes(const Branch &b, double radius) {
    for (size_t i = 0; i < b.radii.size(); ++i) {
        if (b.radii[i] > radius) continue;
        if (i == 0) return 0;
        return i - 1 + (b.radii[i - 1] - radius) / (b.radii[i - 1] - b.radii[i]);
    }
    return static_cast<double>(b.radii.size() - 1);
}

} // namespace

bool read_growths(const Json *table, Growths &out, std::string *err) {
    if (!table) return true;
    for (const daijson::Member &m : table->members) {
        Settings s;
        if (!read_settings(*m.value, m.key, s, err)) return false;
        out[m.key] = Grower(s).grow();
    }
    return true;
}

const Growth *growth_of(const Json &spec, const Growths *growths, std::string *err) {
    const std::string name = text(spec, "growth");
    if (growths) {
        const auto found = growths->find(name);
        if (found != growths->end()) return &found->second;
    }
    fail(err, "no growth is named \"" + name + "\"");
    return nullptr;
}

std::vector<Path> stretches(const Growth &growth, double lo, double hi) {
    std::vector<Path> out;
    for (const Branch &b : growth.branches) {
        const double from = passes(b, hi), to = b.radii.back() >= lo ? b.radii.size() - 1.0 : passes(b, lo);
        if (to - from < 1e-6) continue;
        Path p;
        p.points.push_back(between(b, from));
        for (size_t i = static_cast<size_t>(from) + 1; i < to; ++i) p.points.push_back(b.points[i]);
        p.points.push_back(between(b, to));
        p.joints.assign(p.points.size(), -1);
        out.push_back(p);
    }
    return out;
}

} // namespace daimodel
