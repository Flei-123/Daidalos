#include "gorge_meshes.hpp"
#include "gorge_land.hpp"

namespace gorge {
namespace {

dai_vec3 sub(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
dai_vec3 cross(dai_vec3 a, dai_vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
dai_vec3 normalized(dai_vec3 v) {
    float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return l > 1e-8f ? dai_vec3{ v.x / l, v.y / l, v.z / l } : dai_vec3{ 0, 1, 0 };
}

// Flat shaded triangle: facets are what makes rock and needles read as such.
void facet(Geometry *g, dai_vec3 a, dai_vec3 b, dai_vec3 c) {
    dai_vec3 n = normalized(cross(sub(b, a), sub(c, a)));
    for (dai_vec3 p : { a, b, c }) {
        dai_vertex v = {};
        v.position = p; v.normal = n;
        g->idx.push_back((uint32_t)g->verts.size());
        g->verts.push_back(v);
    }
}

dai_vec3 lump(dai_vec3 p) {
    dai_vec3 d = normalized(p);
    float r = 0.65f + 0.7f * value_noise(d.x * 2.3f + d.y * 1.7f, d.z * 2.3f - d.y);
    return { d.x * r, d.y * r * 0.8f, d.z * r };
}

void split(Geometry *g, dai_vec3 a, dai_vec3 b, dai_vec3 c, int depth) {
    if (!depth) { facet(g, lump(a), lump(b), lump(c)); return; }
    dai_vec3 ab = normalized({ a.x + b.x, a.y + b.y, a.z + b.z });
    dai_vec3 bc = normalized({ b.x + c.x, b.y + c.y, b.z + c.z });
    dai_vec3 ca = normalized({ c.x + a.x, c.y + a.y, c.z + a.z });
    split(g, a, ab, ca, depth - 1); split(g, ab, b, bc, depth - 1);
    split(g, ca, bc, c, depth - 1); split(g, ab, bc, ca, depth - 1);
}

void cone(Geometry *g, float base_y, float tip_y, float radius, int sides) {
    for (int i = 0; i < sides; ++i) {
        float a = 6.2831853f * i / sides, b = 6.2831853f * (i + 1) / sides;
        dai_vec3 pa = { radius * std::cos(a), base_y, radius * std::sin(a) };
        dai_vec3 pb = { radius * std::cos(b), base_y, radius * std::sin(b) };
        facet(g, pb, pa, { 0, tip_y, 0 });
    }
}

} // namespace

Geometry rock(int detail) {
    const dai_vec3 x = { 1, 0, 0 }, y = { 0, 1, 0 }, z = { 0, 0, 1 };
    const dai_vec3 mx = { -1, 0, 0 }, my = { 0, -1, 0 }, mz = { 0, 0, -1 };
    const dai_vec3 faces[8][3] = { { x, y, z }, { z, y, mx }, { mx, y, mz }, { mz, y, x },
                                   { z, my, x }, { mx, my, z }, { mz, my, mx }, { x, my, mz } };
    Geometry g;
    for (const auto &f : faces) split(&g, f[0], f[1], f[2], detail);
    return g;
}

Geometry conifer(int sides) {
    Geometry g;
    cone(&g, -0.65f, 0.25f, 0.55f, sides);
    cone(&g, -0.20f, 0.65f, 0.43f, sides);
    cone(&g, 0.25f, 1.00f, 0.30f, sides);
    cone(&g, -1.00f, -0.20f, 0.10f, sides);
    return g;
}

Geometry land(float step) {
    Geometry g;
    int nx = (int)(2 * kHalfWidth / step), nz = (int)((kNearZ - kFarZ) / step);
    for (int j = 0; j <= nz; ++j)
        for (int i = 0; i <= nx; ++i) {
            float x = -kHalfWidth + i * step, z = kNearZ - j * step;
            dai_vertex v = {};
            v.position = { x, height(x, z), z };
            v.normal = normalized({ height(x - 1, z) - height(x + 1, z), 2.0f,
                                    height(x, z - 1) - height(x, z + 1) });
            g.verts.push_back(v);
        }
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            uint32_t a = j * (nx + 1) + i, b = a + 1, c = a + nx + 1, d = c + 1;
            for (uint32_t k : { a, b, c, b, d, c }) g.idx.push_back(k);
        }
    return g;
}

dai_mesh upload(dai_renderer *r, const Geometry &g) {
    return dai_render_mesh_create(r, g.verts.data(), (uint32_t)g.verts.size(),
                                  g.idx.data(), (uint32_t)g.idx.size());
}

} // namespace gorge
