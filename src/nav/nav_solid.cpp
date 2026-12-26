// Collision shapes as triangles, and triangles as spans in grid columns.
#include "nav_solid.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

namespace dainav {
namespace {

using daimath::qmul;
using daimath::rotate;

const int ROUND_SIDES = 16;
const float TWO_PI = 6.28318530718f;
// Shapes that only touch a cell's border do not fill it.
const float CELL_MARGIN = 0.001f;
// Two surfaces this close in height count as the same top.
const float SAME_HEIGHT = 0.001f;

dai_vec3 add(dai_vec3 a, dai_vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
dai_vec3 sub(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }

struct Pose {
    dai_vec3 position;
    dai_quat rotation;
    dai_vec3 apply(dai_vec3 local) const { return add(position, rotate(rotation, local)); }
};

void triangle(Solid *s, dai_vec3 a, dai_vec3 b, dai_vec3 c) {
    s->triangles.push_back(a);
    s->triangles.push_back(b);
    s->triangles.push_back(c);
}

void quad(Solid *s, dai_vec3 a, dai_vec3 b, dai_vec3 c, dai_vec3 d) {
    triangle(s, a, b, c);
    triangle(s, a, c, d);
}

void box(const Pose &pose, dai_vec3 h, Solid *s) {
    dai_vec3 p[8];
    for (int i = 0; i < 8; ++i)
        p[i] = pose.apply({ (i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z });
    quad(s, p[2], p[3], p[7], p[6]);    // top
    quad(s, p[0], p[1], p[5], p[4]);    // bottom
    quad(s, p[0], p[1], p[3], p[2]);
    quad(s, p[4], p[5], p[7], p[6]);
    quad(s, p[0], p[2], p[6], p[4]);
    quad(s, p[1], p[3], p[7], p[5]);
}

// Rings from bottom to top, joined and capped: cylinders, spheres, capsules.
struct Ring { float y, radius; };

void lathe(const Pose &pose, const std::vector<Ring> &rings, Solid *s) {
    // Circumscribed, so the polygon never lets a path closer than the circle.
    const float outer = 1.0f / std::cos(TWO_PI / (2 * ROUND_SIDES));
    auto corner = [&](const Ring &r, int i) {
        const float angle = TWO_PI * (float)i / ROUND_SIDES;
        return pose.apply({ std::cos(angle) * r.radius * outer, r.y, std::sin(angle) * r.radius * outer });
    };
    const Ring &first = rings.front(), &last = rings.back();
    for (int i = 0; i < ROUND_SIDES; ++i) {
        for (size_t r = 0; r + 1 < rings.size(); ++r)
            quad(s, corner(rings[r], i), corner(rings[r], i + 1), corner(rings[r + 1], i + 1),
                 corner(rings[r + 1], i));
        triangle(s, pose.apply({ 0, first.y, 0 }), corner(first, i), corner(first, i + 1));
        triangle(s, pose.apply({ 0, last.y, 0 }), corner(last, i), corner(last, i + 1));
    }
}

std::vector<Ring> round_rings(float radius, float half_straight) {
    const int steps = 3;
    std::vector<Ring> rings;
    for (int half = -1; half <= 1; half += 2)
        for (int k = 0; k <= steps; ++k) {
            const float a = TWO_PI / 4 * (float)(half < 0 ? steps - k : k) / steps;
            rings.push_back({ half * (half_straight + radius * std::sin(a)), radius * std::cos(a) });
        }
    return rings;
}

void one_shape(int shape, dai_vec3 he, const Pose &pose, std::vector<Solid> *out) {
    Solid s;
    s.centre = pose.position;
    const float r = he.x > 0 ? he.x : 0.5f, hh = he.y > 0 ? he.y : 0.5f;
    if (shape == DAI_SHAPE_SPHERE) lathe(pose, round_rings(r, 0), &s);
    else if (shape == DAI_SHAPE_CAPSULE) lathe(pose, round_rings(r, hh), &s);
    else if (shape == DAI_SHAPE_CYLINDER) lathe(pose, { { -hh, r }, { hh, r } }, &s);
    else box(pose, { r, hh, he.z > 0 ? he.z : 0.5f }, &s);
    out->push_back(std::move(s));
}

// Keeps what lies on the inner side of value = limit along one axis.
void clip(std::vector<dai_vec3> *polygon, std::vector<dai_vec3> *scratch,
          int axis, float limit, float inward) {
    std::vector<dai_vec3> &kept = *scratch;
    kept.clear();
    auto depth = [&](dai_vec3 p) { return ((axis == 0 ? p.x : p.z) - limit) * inward; };
    for (size_t i = 0; i < polygon->size(); ++i) {
        const dai_vec3 a = (*polygon)[i], b = (*polygon)[(i + 1) % polygon->size()];
        const float da = depth(a), db = depth(b);
        if (da >= 0) kept.push_back(a);
        if ((da < 0) != (db < 0)) {
            const float t = da / (da - db);
            kept.push_back(add(a, { (b.x - a.x) * t, (b.y - a.y) * t, (b.z - a.z) * t }));
        }
    }
    polygon->swap(kept);
}

float level_of(dai_vec3 a, dai_vec3 b, dai_vec3 c, dai_vec3 centre) {
    const dai_vec3 u = sub(b, a), v = sub(c, a);
    dai_vec3 n{ u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
    const float length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (length <= 0) return 0;
    // The winding is not relied on: outward is away from the centre of the solid.
    const dai_vec3 out = sub(a, centre);
    const float sign = n.x * out.x + n.y * out.y + n.z * out.z < 0 ? -1.0f : 1.0f;
    return std::max(0.0f, sign * n.y / length);
}

struct Interval {
    float low = 0, high = 0, level = 0;
    bool used = false;
    void take(float lo, float hi, float lv) {
        if (!used) { low = lo; high = hi; level = lv; used = true; return; }
        low = std::min(low, lo);
        if (hi > high + SAME_HEIGHT) level = lv;
        else if (hi > high - SAME_HEIGHT) level = std::max(level, lv);
        high = std::max(high, hi);
    }
};

// The columns a set of points covers, limited to the frame.
struct Rect {
    int x0, z0, x1, z1;
    bool empty() const { return x1 < x0 || z1 < z0; }
};

Rect cover(const Frame &f, const dai_vec3 *points, size_t count) {
    float lo_x = points[0].x, hi_x = lo_x, lo_z = points[0].z, hi_z = lo_z;
    for (size_t i = 1; i < count; ++i) {
        lo_x = std::min(lo_x, points[i].x); hi_x = std::max(hi_x, points[i].x);
        lo_z = std::min(lo_z, points[i].z); hi_z = std::max(hi_z, points[i].z);
    }
    return { std::max(0, f.cell_x(lo_x + CELL_MARGIN)), std::max(0, f.cell_z(lo_z + CELL_MARGIN)),
             std::min(f.nx - 1, f.cell_x(hi_x - CELL_MARGIN)), std::min(f.nz - 1, f.cell_z(hi_z - CELL_MARGIN)) };
}

}  // namespace

int Frame::cell_x(float x) const { return (int)std::floor((x - x0) / cell); }
int Frame::cell_z(float z) const { return (int)std::floor((z - z0) / cell); }

void append_solids(const dai_body_desc &body, const dai_compound_part *parts, uint32_t part_count,
                   dai_vec3 position, dai_quat rotation, std::vector<Solid> *out) {
    if (body.shape != DAI_SHAPE_COMPOUND || !part_count) {
        one_shape(body.shape, body.half_extent, { position, rotation }, out);
        return;
    }
    const Pose whole{ position, rotation };
    for (uint32_t i = 0; i < part_count; ++i) {
        const dai_compound_part &p = parts[i];
        const dai_quat local = p.rotation.w || p.rotation.x || p.rotation.y || p.rotation.z
                                   ? p.rotation : dai_quat{ 0, 0, 0, 1 };
        one_shape(p.shape, p.half_extent, { whole.apply(p.offset), qmul(rotation, local) }, out);
    }
}

void rasterize(const Solid &solid, const Frame &f,
               const std::function<void(int, float, float, float)> &emit) {
    if (solid.triangles.empty()) return;
    const Rect all = cover(f, solid.triangles.data(), solid.triangles.size());
    if (all.empty()) return;
    const int width = all.x1 - all.x0 + 1;
    std::vector<Interval> columns((size_t)width * (all.z1 - all.z0 + 1));
    std::vector<dai_vec3> polygon, scratch;
    for (size_t t = 0; t + 2 < solid.triangles.size(); t += 3) {
        const dai_vec3 *c = &solid.triangles[t];
        const Rect r = cover(f, c, 3);
        const float level = level_of(c[0], c[1], c[2], solid.centre);
        for (int z = std::max(r.z0, all.z0); z <= std::min(r.z1, all.z1); ++z)
            for (int x = std::max(r.x0, all.x0); x <= std::min(r.x1, all.x1); ++x) {
                polygon.assign(c, c + 3);
                clip(&polygon, &scratch, 0, f.x0 + x * f.cell + CELL_MARGIN, 1);
                clip(&polygon, &scratch, 0, f.x0 + (x + 1) * f.cell - CELL_MARGIN, -1);
                clip(&polygon, &scratch, 2, f.z0 + z * f.cell + CELL_MARGIN, 1);
                clip(&polygon, &scratch, 2, f.z0 + (z + 1) * f.cell - CELL_MARGIN, -1);
                if (polygon.empty()) continue;
                float low = polygon[0].y, high = low;
                for (const dai_vec3 &p : polygon) { low = std::min(low, p.y); high = std::max(high, p.y); }
                columns[(size_t)(z - all.z0) * width + (x - all.x0)].take(low, high, level);
            }
    }
    // Solids are convex: from the lowest to the highest point of its faces in a
    // column is all the solid takes of it, so walls are filled, not hollow.
    for (size_t i = 0; i < columns.size(); ++i)
        if (columns[i].used)
            emit(f.column(all.x0 + (int)(i % width), all.z0 + (int)(i / width)),
                 columns[i].low, columns[i].high, columns[i].level);
}

}  // namespace dainav
