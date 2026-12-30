#include "layers.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>

namespace daimodel {
namespace {

const double WELD = 1e-4;
const int MAX_CROSSINGS = 64;
// A layer is thin for its size: twice volume over surface is its thickness, however
// it is draped. LEAST_FACE and WIDTHS keep rods and tubes out.
const double THICKEST = 0.07, WIDTHS = 15, LEAST_FACE = 0.2;
// What counts as broken through.
const double LEAST_SHARE = 0.05, MOST_SHARE = 0.9, LEAST_DEPTH = 0.004;   // above MOST the layer is embedded, not pierced
const double SPACING = 0.025;
// Broken only along its rim, a plate is let into a post or a corner: a join.
const double RIM = 0.08, LEAST_AMID = 0.25;
// What tells a fault from construction (a beam through a plate, a lid on a crate, a door
// in a wall): a cover lies on what comes through it, that body is on both its sides, and
// it only just stands out. A post or chimney that rises further is meant to be there.
const double LEAST_RESTING = 0.15;                  // of the outer face, free but on the body
const double REST_GAP = 0.05, BEHIND_GAP = 0.005;   // under the layer's far side
const double MOST_STANDING_OUT = 0.1;               // metres, mean over what is broken
const int MAX_SAMPLES = 1600;

uint32_t root_of(std::vector<uint32_t> &parent, uint32_t i) {
    while (parent[i] != i) i = parent[i] = parent[parent[i]];
    return i;
}

struct Key {
    long long x, y, z;
    bool operator==(const Key &o) const { return x == o.x && y == o.y && z == o.z; }
};
struct KeyHash {
    size_t operator()(const Key &k) const { return (size_t)(k.x * 73856093LL ^ k.y * 19349663LL ^ k.z * 83492791LL); }
};

struct Box {
    V3 lo{ 1e30, 1e30, 1e30 }, hi{ -1e30, -1e30, -1e30 };
    void take(const V3 &p) {
        lo = v3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
        hi = v3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
    }
    bool meets(const Box &o) const {
        return lo.x < o.hi.x && o.lo.x < hi.x && lo.y < o.hi.y && o.lo.y < hi.y && lo.z < o.hi.z && o.lo.z < hi.z;
    }
};

Box box_of(const TriMesh &m) {
    Box b;
    for (const V3 &p : m.pos) b.take(p);
    return b;
}

// Away from the edges of the box in its two longest directions.
bool amid(const Box &b, const V3 &p) {
    const double size[3] = { b.hi.x - b.lo.x, b.hi.y - b.lo.y, b.hi.z - b.lo.z };
    const double at[3] = { p.x - b.lo.x, p.y - b.lo.y, p.z - b.lo.z };
    const int thin = (int)(std::min_element(size, size + 3) - size);
    for (int k = 0; k < 3; ++k)
        if (k != thin && (at[k] < RIM || size[k] - at[k] < RIM)) return false;
    return true;
}

V3 corner(const TriMesh &m, size_t i) { return m.pos[m.idx[i]]; }

V3 area_normal(const TriMesh &m, size_t t) {       /* length = twice the area */
    return cross(sub(corner(m, t * 3 + 1), corner(m, t * 3)), sub(corner(m, t * 3 + 2), corner(m, t * 3)));
}

struct Shape {
    double area = 0, thick = 0;
};

Shape shape_of(const TriMesh &m) {
    Shape out;
    double volume = 0;
    for (size_t t = 0; t < m.triangle_count(); ++t) {
        out.area += 0.5 * length(area_normal(m, t));
        volume += dot(corner(m, t * 3), cross(corner(m, t * 3 + 1), corner(m, t * 3 + 2))) / 6;
    }
    out.thick = out.area > 0 ? 2 * std::fabs(volume) / out.area : 0;
    return out;
}

struct Sample {
    V3 point, normal;
};

// Both faces, evenly by area.
std::vector<Sample> faces_of(const TriMesh &m, double area) {
    std::vector<Sample> out;
    const double step = std::max(SPACING * SPACING, area / MAX_SAMPLES);
    double due = step * 0.5, seen = 0;
    for (size_t t = 0; t < m.triangle_count(); ++t) {
        const V3 a = corner(m, t * 3), ab = sub(corner(m, t * 3 + 1), a), ac = sub(corner(m, t * 3 + 2), a);
        seen += 0.5 * length(area_normal(m, t));
        for (; due <= seen; due += step) {
            double u = std::fmod(0.5 + out.size() * 0.7548776662, 1.0), v = std::fmod(0.5 + out.size() * 0.5698402910, 1.0);
            if (u + v > 1) { u = 1 - u; v = 1 - v; }
            out.push_back({ add(a, add(mul(ab, u), mul(ac, v))), normalise(area_normal(m, t)) });
        }
    }
    return out;
}

}  // namespace

bool is_layer(const TriMesh &m) {
    // The area counts both faces.
    const Shape shape = shape_of(m);
    const double face = shape.area / 2;
    return !m.empty() && shape.thick <= THICKEST && face >= LEAST_FACE && face >= std::pow(WIDTHS * shape.thick, 2);
}

std::vector<NamedMesh> split_bodies(const std::vector<NamedMesh> &parts) {
    std::unordered_map<Key, uint32_t, KeyHash> welded;
    std::vector<uint32_t> parent;
    std::vector<std::vector<uint32_t>> ids(parts.size());
    for (size_t p = 0; p < parts.size(); ++p)
        for (const V3 &v : parts[p].mesh.pos) {
            const Key key{ std::llround(v.x / WELD), std::llround(v.y / WELD), std::llround(v.z / WELD) };
            const auto found = welded.emplace(key, (uint32_t)parent.size());
            if (found.second) parent.push_back(found.first->second);
            ids[p].push_back(found.first->second);
        }
    for (size_t p = 0; p < parts.size(); ++p) {
        const std::vector<uint32_t> &idx = parts[p].mesh.idx;
        for (size_t i = 0; i + 2 < idx.size(); i += 3)
            for (int k = 1; k < 3; ++k)
                parent[root_of(parent, ids[p][idx[i + k]])] = root_of(parent, ids[p][idx[i]]);
    }
    std::unordered_map<uint32_t, size_t> body_of;
    std::vector<NamedMesh> bodies;
    for (size_t p = 0; p < parts.size(); ++p) {
        const TriMesh &m = parts[p].mesh;
        std::unordered_map<uint64_t, uint32_t> remap;
        for (uint32_t index : m.idx) {
            const uint32_t root = root_of(parent, ids[p][index]);
            const size_t b = body_of.emplace(root, bodies.size()).first->second;
            if (b == bodies.size()) bodies.push_back({ parts[p].name, TriMesh() });
            const auto at = remap.emplace(((uint64_t)b << 32) | index, (uint32_t)bodies[b].mesh.pos.size());
            if (at.second) bodies[b].mesh.pos.push_back(m.pos[index]);
            bodies[b].mesh.idx.push_back(at.first->second);
        }
    }
    return bodies;
}

bool inside_mesh(const Bvh &body, V3 p) {
    // Skewed directions, so rays do not run along the edges of boxes.
    const V3 ways[3] = { normalise(v3(1, 0.0137, 0.0071)), normalise(v3(-0.0093, 1, 0.0119)),
                         normalise(v3(0.0113, -0.0061, -1)) };
    int votes = 0;
    for (const V3 &dir : ways) {
        V3 from = p;
        int crossings = 0;
        Hit hit;
        while (crossings < MAX_CROSSINGS && body.ray(from, dir, 1e4, &hit)) {
            ++crossings;
            from = add(hit.point, mul(dir, 1e-5));
        }
        votes += crossings & 1;
    }
    return votes >= 2;
}

Through broken_through(const NamedMesh &layer, const Bvh &other) {
    Through out;
    const Box mine = box_of(layer.mesh);
    if (!mine.meets(box_of(other.mesh())) || !is_layer(layer.mesh)) return out;
    const Shape shape = shape_of(layer.mesh);
    const std::vector<Sample> samples = faces_of(layer.mesh, shape.area);
    size_t broken = 0, inner = 0, resting = 0, behind = 0;
    double standing = 0;
    Box where;
    for (const Sample &s : samples) {
        Hit hit;
        if (!inside_mesh(other, s.point)) {
            // Not at the rim: a band round a box is free only where it overhangs.
            resting += amid(mine, s.point) && other.ray(s.point, mul(s.normal, -1), shape.thick + REST_GAP, &hit);
            continue;
        }
        if (!other.closest(s.point, 10, &hit) || hit.t < LEAST_DEPTH) continue;
        // Buried although it looks toward the way out: that face should be seen.
        // A face looking the other way only rests on the body.
        if (dot(s.normal, sub(hit.point, s.point)) <= 0) continue;
        ++broken;
        inner += amid(mine, s.point);
        behind += inside_mesh(other, sub(s.point, mul(s.normal, shape.thick + BEHIND_GAP)));
        standing += other.way_out(s.point, s.normal, 1e4);
        out.depth = std::max(out.depth, hit.t);
        where.take(s.point);
    }
    const double outer = samples.size() * 0.5;
    if (!broken || inner < LEAST_AMID * broken || broken < LEAST_SHARE * outer || broken > MOST_SHARE * outer) return Through();
    if (resting < LEAST_RESTING * outer || 2 * behind < broken || standing > MOST_STANDING_OUT * broken) return Through();
    out.share = broken / outer;
    out.layer = layer.name;
    out.lo = where.lo;
    out.hi = where.hi;
    return out;
}

std::vector<Through> parts_through(const std::vector<NamedMesh> &parts) {
    const std::vector<NamedMesh> bodies = split_bodies(parts);
    // Plants and gratings are thousands of bodies: only layers are asked, and a
    // tree is built only for a body that reaches into one.
    std::vector<const NamedMesh *> layers;
    std::vector<Box> boxes;
    for (const NamedMesh &body : bodies)
        if (is_layer(body.mesh)) {
            layers.push_back(&body);
            boxes.push_back(box_of(body.mesh));
        }
    std::vector<Through> out;
    for (const NamedMesh &other : bodies) {
        const Box box = box_of(other.mesh);
        std::unique_ptr<Bvh> tree;
        for (size_t i = 0; i < layers.size(); ++i) {
            const NamedMesh &layer = *layers[i];
            if (layer.name == other.name || !boxes[i].meets(box)) continue;
            if (!tree) tree.reset(new Bvh(other.mesh));
            Through t = broken_through(layer, *tree);
            if (t.share <= 0) continue;
            t.part = other.name;
            const auto known = std::find_if(out.begin(), out.end(), [&](const Through &o) {
                return o.part == t.part && o.layer == t.layer;
            });
            if (known == out.end()) out.push_back(t);
            else if (t.share > known->share) *known = t;
        }
    }
    std::sort(out.begin(), out.end(), [](const Through &a, const Through &b) { return a.share > b.share; });
    return out;
}

}  // namespace daimodel
