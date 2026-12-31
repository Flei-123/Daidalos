#include "placement.hpp"

#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace daicheck {

using daiblock::v3;

namespace {

const int ROUND_SIDES = 16, ROUND_RINGS = 8;

void add_quad(TriMesh *m, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    m->idx.insert(m->idx.end(), { a, b, c, a, c, d });
}

TriMesh box_mesh(const dai_vec3 &h) {
    TriMesh m;
    for (int i = 0; i < 8; ++i) m.pos.push_back(v3(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z));
    add_quad(&m, 0, 4, 6, 2);
    add_quad(&m, 1, 3, 7, 5);
    add_quad(&m, 0, 1, 5, 4);
    add_quad(&m, 2, 6, 7, 3);
    add_quad(&m, 0, 2, 3, 1);
    add_quad(&m, 4, 5, 7, 6);
    return m;
}

// Rings from bottom to top; `radius_at` gives radius and height of ring i.
template <class Ring> TriMesh lathe(int rings, Ring &&radius_at) {
    TriMesh m;
    for (int i = 0; i <= rings; ++i) {
        const auto [radius, y] = radius_at(i);
        for (int s = 0; s < ROUND_SIDES; ++s) {
            const double a = 2 * 3.14159265358979 * s / ROUND_SIDES;
            m.pos.push_back(v3(radius * std::cos(a), y, radius * std::sin(a)));
        }
    }
    for (int i = 0; i < rings; ++i)
        for (int s = 0; s < ROUND_SIDES; ++s) {
            const uint32_t a = i * ROUND_SIDES + s, b = i * ROUND_SIDES + (s + 1) % ROUND_SIDES;
            add_quad(&m, a, a + ROUND_SIDES, b + ROUND_SIDES, b);
        }
    return m;
}

}  // namespace

V3 Placement::turned(const V3 &v) const {
    const dai_quat &q = rotation;
    const double tx = 2 * (q.y * v.z - q.z * v.y), ty = 2 * (q.z * v.x - q.x * v.z), tz = 2 * (q.x * v.y - q.y * v.x);
    return v3(v.x + q.w * tx + (q.y * tz - q.z * ty), v.y + q.w * ty + (q.z * tx - q.x * tz),
              v.z + q.w * tz + (q.x * ty - q.y * tx));
}

V3 Placement::applied(const V3 &p) const {
    const V3 r = turned(v3(p.x * scale.x, p.y * scale.y, p.z * scale.z));
    return v3(position.x + r.x, position.y + r.y, position.z + r.z);
}

TriMesh Placement::applied(const TriMesh &mesh) const {
    TriMesh out;
    out.idx = mesh.idx;
    out.pos.reserve(mesh.pos.size());
    for (const V3 &p : mesh.pos) out.pos.push_back(applied(p));
    return out;
}

Writing Placement::applied(const Writing &w) const {
    const auto edge = [&](const V3 &e) { return turned(v3(e.x * scale.x, e.y * scale.y, e.z * scale.z)); };
    return { applied(w.centre), edge(w.u), edge(w.v), turned(w.normal) };
}

Collider Placement::collider(const dai_compound_part &p, const dai_vec3 &centre) const {
    Collider c;
    const V3 at = applied(v3(p.offset.x + centre.x / (scale.x ? scale.x : 1), p.offset.y + centre.y / (scale.y ? scale.y : 1),
                             p.offset.z + centre.z / (scale.z ? scale.z : 1)));
    c.centre = { (float)at.x, (float)at.y, (float)at.z };
    c.rotation = rotation;
    c.shape = p.shape;
    c.half = { p.half_extent.x * std::fabs(scale.x), p.half_extent.y * std::fabs(scale.y),
               p.half_extent.z * std::fabs(scale.z) };
    // Round shapes keep their radius in x alone.
    if (p.shape != DAI_SHAPE_BOX) c.half.z = c.half.x;
    if (p.shape == DAI_SHAPE_SPHERE) c.half.y = c.half.x;
    return c;
}

Placement placement_of(dai_node node) {
    Placement p;
    dai_doc_world_transform(daigame::document(), node, &p.position, &p.rotation, &p.scale);
    daigame::live_transform(node, &p.position, &p.rotation);
    return p;
}

TriMesh shape_mesh(int shape, const dai_vec3 &h) {
    if (shape == DAI_SHAPE_SPHERE)
        return lathe(ROUND_RINGS, [&](int i) {
            const double a = 3.14159265358979 * ((double)i / ROUND_RINGS - 0.5);
            return std::make_pair(h.x * std::cos(a), h.x * std::sin(a));
        });
    if (shape == DAI_SHAPE_CYLINDER || shape == DAI_SHAPE_CAPSULE)
        return lathe(3, [&](int i) {
            const double top = shape == DAI_SHAPE_CAPSULE ? h.y + h.x : h.y;
            return std::make_pair(i == 0 || i == 3 ? 0.0 : (double)h.x, i < 2 ? -top : top);
        });
    return box_mesh(h);
}

std::vector<Limb> posed_limbs(dai_node node, const ModelFile &file, const Placement &at) {
    std::vector<float> joints;
    Placement stand = at;
    const bool posed = daigame::posed_skin_matrices(node, &joints, &stand.position, &stand.rotation);
    std::map<int, Limb> limbs;
    for (const ModelPart &part : file.parts) {
        for (size_t v = 0; v < part.mesh.pos.size() && !part.joints.empty(); ++v) {
            const V3 &p = part.mesh.pos[v];
            V3 sum = v3(0, 0, 0);
            int lead = part.joints[v * 4];
            float heaviest = 0;
            for (int k = 0; k < 4; ++k) {
                const float w = part.weights[v * 4 + k];
                const size_t j = (size_t)part.joints[v * 4 + k];
                if (w > heaviest) { heaviest = w; lead = (int)j; }
                if (!posed || w <= 0 || (j + 1) * 16 > joints.size()) continue;
                const float *m = joints.data() + j * 16;
                sum = daimodel::add(sum, daimodel::mul(v3(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
                                                          m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                                                          m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]), w));
            }
            Limb &limb = limbs[lead];
            if (limb.joint.empty() && (size_t)lead < file.joint_names.size()) limb.joint = file.joint_names[lead];
            limb.points.push_back(stand.applied(posed ? sum : p));
        }
    }
    std::vector<Limb> out;
    for (auto &l : limbs) out.push_back(std::move(l.second));
    return out;
}

}  // namespace daicheck
