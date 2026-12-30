// What a player can walk into but not bump into, and hitboxes that do not fit.
#include "rules.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace daicheck {

using daimodel::sub;
using daiblock::v3;

namespace {

// A surface this close past a collider counts as covered: the player's eye stays a body
// radius (0.3 m and more) behind what is bumped into, so a block that ends a little inside
// the model lets the player brush it, never walk through it.
const double COVERED_WITHIN = 0.25;
const double AGENT_REACH = 0.45, LOWEST = 0.25, HIGHEST = 1.6;
const double LEAST_BARE = 0.5;             // share of the reachable surface
const size_t LEAST_SAMPLES = 20;
const double GRID = 0.5;
const double TOO_LARGE = 1.6, SLACK = 0.3;

// The distance from p to the shape, 0 inside.
double distance_to(const Collider &c, const V3 &p) {
    const double dx = p.x - c.centre.x, dy = p.y - c.centre.y, dz = p.z - c.centre.z;
    const dai_quat q{ -c.rotation.x, -c.rotation.y, -c.rotation.z, c.rotation.w };
    const double tx = 2 * (q.y * dz - q.z * dy), ty = 2 * (q.z * dx - q.x * dz), tz = 2 * (q.x * dy - q.y * dx);
    const double x = dx + q.w * tx + (q.y * tz - q.z * ty), y = dy + q.w * ty + (q.z * tx - q.x * tz),
                 z = dz + q.w * tz + (q.x * ty - q.y * tx);
    if (c.shape == DAI_SHAPE_SPHERE) return std::max(0.0, std::sqrt(x * x + y * y + z * z) - c.half.x);
    const double up = std::max(0.0, std::fabs(y) - c.half.y);
    if (c.shape == DAI_SHAPE_CAPSULE) {
        return std::max(0.0, std::sqrt(x * x + up * up + z * z) - c.half.x);
    }
    if (c.shape == DAI_SHAPE_CYLINDER) return std::hypot(std::max(0.0, std::hypot(x, z) - c.half.x), up);
    const double ox = std::max(0.0, std::fabs(x) - c.half.x), oz = std::max(0.0, std::fabs(z) - c.half.z);
    return std::sqrt(ox * ox + up * up + oz * oz);
}

// The walkable points, looked up by the column they stand in.
class Ground {
public:
    explicit Ground(const std::vector<V3> &points) {
        for (const V3 &p : points) columns_[key(cell(p.x), cell(p.z))].push_back(p);
    }

    bool reaches(const V3 &p) const {
        for (int dx = -1; dx <= 1; ++dx)
            for (int dz = -1; dz <= 1; ++dz) {
                const auto found = columns_.find(key(cell(p.x) + dx, cell(p.z) + dz));
                if (found == columns_.end()) continue;
                for (const V3 &g : found->second)
                    if (p.y - g.y >= LOWEST && p.y - g.y <= HIGHEST && std::hypot(p.x - g.x, p.z - g.z) <= AGENT_REACH)
                        return true;
            }
        return false;
    }

private:
    static int cell(double v) { return (int)std::floor(v / GRID); }
    static long long key(int x, int z) { return ((long long)x << 32) ^ (unsigned)z; }
    std::unordered_map<long long, std::vector<V3>> columns_;
};

struct Exposure {
    size_t reachable = 0, bare = 0;
    Bounds where;
};

bool is_covered(const V3 &p, const std::vector<Collider> &colliders) {
    return std::any_of(colliders.begin(), colliders.end(), [&](const Collider &c) {
        const double far = std::max({ c.half.x, c.half.y, c.half.z }) * 1.8 + COVERED_WITHIN;
        return std::fabs(p.x - c.centre.x) <= far && std::fabs(p.z - c.centre.z) <= far &&
               distance_to(c, p) <= COVERED_WITHIN;
    });
}

Exposure exposure_of(const Solid &solid, const Ground &ground, const std::vector<Collider> &colliders) {
    Exposure out;
    for (const Sample &s : solid.samples()) {
        if (!ground.reaches(s.point)) continue;
        ++out.reachable;
        if (is_covered(s.point, colliders)) continue;
        ++out.bare;
        out.where.take(s.point);
    }
    return out;
}

// Small or paper thin things do not stop anybody.
bool is_obstacle(const Solid &s) {
    const V3 size = s.bounds().size();
    double sides[3] = { size.x, size.y, size.z };
    std::sort(sides, sides + 3);
    return sides[2] >= 0.25 && sides[1] >= 0.05 && s.bounds().size().y >= 0.02;
}

}  // namespace

void find_missing_collision(const World &world, std::vector<Finding> *out) {
    if (world.walkable.empty()) return;
    const Ground ground(world.walkable);
    for (const Thing &thing : world.things) {
        size_t reachable = 0, bare = 0;
        Bounds where;
        for (const auto &s : thing.solids) {
            if (!is_obstacle(*s)) continue;
            const Exposure e = exposure_of(*s, ground, world.colliders);
            if (e.reachable < LEAST_SAMPLES || e.bare < LEAST_BARE * e.reachable) continue;
            reachable += e.reachable;
            bare += e.bare;
            where.take(e.where);
        }
        // A figure has no still bodies: its posed skin stands for it.
        for (const Limb &limb : thing.limbs)
            for (const V3 &p : limb.points) {
                if (!ground.reaches(p)) continue;
                ++reachable;
                if (is_covered(p, world.colliders)) continue;
                ++bare;
                where.take(p);
            }
        if (!bare || bare < LEAST_BARE * reachable) continue;
        Finding f;
        f.kind = "no_collision";
        f.node = thing.name;
        f.place = where;
        f.score = score::NO_COLLISION + std::min(99.0, bare * 0.1);
        f.toward = v3(0.6, 0.5, 0.6);
        f.message = "a player walks through '" + thing.name + "' (" + (thing.asset.empty() ? "shape" : thing.asset) +
                    "): give it a hitbox (model.hitbox, or a body on the node)";
        out->push_back(std::move(f));
    }
}

void find_wrong_hitboxes(const World &world, std::vector<Finding> *out) {
    for (const Thing &thing : world.things) {
        if (!thing.has_body || thing.asset.empty() || !thing.limbs.empty()) continue;
        const V3 seen = thing.bounds.size(), solid = thing.body_bounds.size();
        const double a[3] = { seen.x, seen.y, seen.z }, b[3] = { solid.x, solid.y, solid.z };
        bool large = false, small = false;
        for (int k = 0; k < 3; ++k) {
            large = large || b[k] > a[k] * TOO_LARGE + SLACK;
            small = small || a[k] > b[k] * TOO_LARGE + SLACK;
        }
        if (!large && !small) continue;
        Finding f;
        f.kind = "hitbox_size";
        f.node = thing.name;
        f.place = thing.bounds;
        f.score = score::HITBOX;
        f.toward = v3(0.6, 0.5, 0.6);
        f.message = "the hitbox of '" + thing.name + "' is far " + (large ? "larger" : "smaller") +
                    " than what is seen: fit it (model.hitbox)";
        out->push_back(std::move(f));
    }
}

}  // namespace daicheck
