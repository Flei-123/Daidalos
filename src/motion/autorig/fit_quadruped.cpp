// Fits a four legged animal standing on its feet, head towards +Z. The joints
// keep the house names: front legs are arms, hind legs are legs, the spine lies.
#include "autorig.hpp"
#include "points.hpp"

namespace daimotion {
namespace autorig {

using daimodel::Skeleton;

namespace {

/* Shoulder and hip sit below the backbone. Put at its height, the leg swings on
 * a long lever and tears the skin of chest and belly. */
const double kLegTop = 0.75;   /* share of the backbone's height over the floor */

struct Animal {
    std::vector<V3> points;
    Box             box;
    double          h = 0, length_z = 0, cx = 0;
};

/* Where a leg meets the floor: the middle of the low points of one quarter. */
V3 foot(const Animal &a, double side, double front, double mid_z) {
    V3 f = centre_of(a.points, v3(a.cx + side * 0.15 * a.h, a.box.low.y, mid_z + front * 0.3 * a.length_z),
                     [&](const V3 &p) {
                         return p.y < a.box.low.y + 0.12 * a.h && side * (p.x - a.cx) > 0 && front * (p.z - mid_z) > 0;
                     });
    f.y = a.box.low.y;
    return f;
}

void add_joint(Skeleton &sk, const std::string &name, const std::string &parent, V3 at, double radius) {
    sk.joints.push_back({ name, parent.empty() ? -1 : sk.find(parent), at, radius });
}

/* Three joints and a tip between a point on the trunk and the floor. */
void add_leg(Skeleton &sk, const Animal &a, const std::string names[4], const std::string &parent, V3 top, V3 floor) {
    const auto down = [&](double share) {
        V3 guess = add(top, mul(sub(floor, top), share));
        const V3 found = centre_of(a.points, guess, [&](const V3 &p) {
            return std::fabs(p.y - guess.y) < 0.02 * a.h && std::fabs(p.x - floor.x) < 0.12 * a.h &&
                   std::fabs(p.z - floor.z) < 0.14 * a.h;
        });
        return v3(found.x, guess.y, share > 0.3 ? found.z : guess.z);
    };
    add_joint(sk, names[0], parent, v3(floor.x, floor.y + kLegTop * (top.y - floor.y), top.z), 0.09 * a.h);
    add_joint(sk, names[1], names[0], down(0.5), 0.05 * a.h);
    add_joint(sk, names[2], names[1], down(0.88), 0.035 * a.h);
    add_joint(sk, names[3], names[2], v3(floor.x, floor.y + 0.02 * a.h, floor.z + 0.04 * a.h), 0.03 * a.h);
}

} // namespace

bool fit_quadruped(const TriMesh &mesh, Skeleton &out, std::string *err) {
    Animal a;
    a.box = box_of(mesh.pos);
    a.h = a.box.high.y - a.box.low.y;
    a.length_z = a.box.high.z - a.box.low.z;
    if (a.h <= 0 || a.length_z <= 0) { if (err) *err = "the model is flat"; return false; }
    a.points = surface_points(mesh, a.h * 0.012);
    a.cx = (a.box.low.x + a.box.high.x) / 2;
    const double mid_z = centre_of(a.points, v3(0, 0, 0), [&](const V3 &p) { return p.y < a.box.low.y + 0.12 * a.h; }).z;
    const V3 front = foot(a, 1, 1, mid_z), hind = foot(a, 1, -1, mid_z);
    const auto spine_at = [&](double z) {
        double low = a.box.high.y, high = a.box.low.y;
        for (const V3 &p : a.points)
            if (std::fabs(p.z - z) < 0.03 * a.length_z && std::fabs(p.x - a.cx) < 0.06 * a.h) {
                low = std::min<double>(low, p.y);
                high = std::max<double>(high, p.y);
            }
        return v3(a.cx, high > low ? low + 0.6 * (high - low) : a.box.low.y + 0.65 * a.h, z);
    };
    out.joints.clear();
    const double rear = hind.z, fore = front.z, span = fore - rear;
    add_joint(out, "hips", "", spine_at(rear), 0.12 * a.h);
    add_joint(out, "spine", "hips", spine_at(rear + span / 3), 0.13 * a.h);
    add_joint(out, "chest", "spine", spine_at(rear + span * 2 / 3), 0.14 * a.h);
    add_joint(out, "upper_chest", "chest", spine_at(fore), 0.13 * a.h);
    /* the head is what reaches furthest up and forward */
    V3 nose = spine_at(fore);
    for (const V3 &p : a.points)
        if (p.z + p.y > nose.z + nose.y && p.z > fore) nose = p;
    const V3 base = spine_at(fore), neck = add(base, mul(sub(nose, base), 0.25));
    add_joint(out, "neck", "upper_chest", neck, 0.07 * a.h);
    add_joint(out, "head", "neck", add(base, mul(sub(nose, base), 0.65)), 0.08 * a.h);
    add_joint(out, "crown", "head", nose, 0.04 * a.h);
    V3 tail = spine_at(rear);
    for (const V3 &p : a.points)
        if (p.z < tail.z && p.y > a.box.low.y + 0.3 * a.h) tail = p;
    add_joint(out, "tail", "hips", add(spine_at(rear), mul(sub(tail, spine_at(rear)), 0.5)), 0.04 * a.h);
    add_joint(out, "tail_tip", "tail", tail, 0.02 * a.h);
    for (double side : { 1.0, -1.0 }) {
        const std::string s = side > 0 ? "_l" : "_r";
        const std::string fore_names[4] = { "shoulder" + s, "elbow" + s, "wrist" + s, "hand" + s };
        const std::string hind_names[4] = { "thigh" + s, "knee" + s, "ankle" + s, "toe" + s };
        const V3 f = foot(a, side, 1, mid_z), h = foot(a, side, -1, mid_z);
        add_leg(out, a, fore_names, "upper_chest", spine_at(f.z), f);
        add_leg(out, a, hind_names, "hips", spine_at(h.z), h);
    }
    return true;
}

} // namespace autorig
} // namespace daimotion
