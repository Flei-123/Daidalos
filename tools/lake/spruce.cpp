// A mountain spruce out of drooping branches, each a comb of flat twigs.

#include "geometry.hpp"

#include <cmath>
#include <random>

namespace lake {
namespace {

const float PI = 3.14159265f;
const float CROWN_RADIUS = 0.155f, TRUNK_RADIUS = 0.011f;

struct Detail { int whorls, twigs, fewest_branches, more_branches; float wider; };
// Fewer twigs have to be wider, or the forest thins out with distance.
const Detail DETAILS[SPRUCE_LEVELS] = { { 34, 6, 5, 4, 1.0f }, { 20, 3, 4, 3, 1.25f }, { 11, 1, 4, 1, 1.9f } };

struct Dice {
    std::mt19937 engine;
    explicit Dice(uint32_t seed) : engine(seed) {}
    // not std::uniform_real_distribution: its numbers differ between compilers
    float range(float low, float high) { return low + (high - low) * (float)(engine() >> 8) / (float)(1u << 24); }
};

dai_vec3 add(dai_vec3 a, dai_vec3 b, float k = 1.0f) { return { a.x + b.x * k, a.y + b.y * k, a.z + b.z * k }; }
dai_vec3 cross(dai_vec3 a, dai_vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

void face(Geometry *g, dai_vec3 a, dai_vec3 b, dai_vec3 c, dai_vec3 normal, float snow) {
    for (dai_vec3 p : { a, b, c }) {
        dai_vertex v = {};
        v.position = p; v.normal = normal; v.u = snow; v.v = 0.5f;
        g->idx.push_back((uint32_t)g->verts.size());
        g->verts.push_back(v);
    }
}

// Seen from both sides; the light side is the one that looks up.
void twig(Geometry *g, dai_vec3 a, dai_vec3 b, dai_vec3 c, float snow) {
    dai_vec3 n = cross(add(b, a, -1), add(c, a, -1));
    const float length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (length < 1e-12f) return;
    n = { n.x / length, n.y / length, n.z / length };
    if (n.y < 0) { std::swap(b, c); n = { -n.x, -n.y, -n.z }; }
    face(g, a, b, c, n, snow);
    face(g, a, c, b, { -n.x, -n.y, -n.z }, 0);
}

void branch(Geometry *g, Dice *dice, const Detail &d, float height, float heading, float length) {
    const dai_vec3 out = { std::cos(heading), 0, std::sin(heading) }, side = { -out.z, 0, out.x };
    const float droop = 0.75f * std::pow(1 - height, 0.8f) + 0.12f, width = length / d.twigs * 0.95f * d.wider;
    const float snow = dice->range(0, 1);
    for (int i = 0; i < d.twigs; ++i) {
        const float along = d.twigs > 1 ? 0.08f + 0.92f * i / (d.twigs - 1) : 0.35f;
        const float drop = -droop * (along - 0.42f * std::pow(along, 2.4f)) * length;
        dai_vec3 spine = add({ 0, height + drop, 0 }, out, along * length);
        const float reach = length * 0.42f * (1.12f - along) * dice->range(0.7f, 1.25f) * d.wider;
        for (float turn : { -1.0f, 1.0f }) {
            dai_vec3 tip = add(add(spine, side, reach * turn), out, reach * 0.75f);
            tip.y -= reach * dice->range(0.25f, 0.6f);
            twig(g, add(spine, out, -width * 0.5f), add(spine, out, width * 0.5f), tip, snow);
        }
    }
}

void trunk(Geometry *g) {
    const int sides = 5;
    for (int i = 0; i < sides; ++i) {
        const float a = 2 * PI * i / sides, b = 2 * PI * (i + 1) / sides, m = (a + b) / 2;
        face(g, { std::cos(b) * TRUNK_RADIUS, 0, std::sin(b) * TRUNK_RADIUS },
             { std::cos(a) * TRUNK_RADIUS, 0, std::sin(a) * TRUNK_RADIUS }, { 0, 1, 0 },
             { std::cos(m), 0, std::sin(m) }, 0);
    }
}

} // namespace

Geometry spruce(int variant, int detail) {
    const Detail &d = DETAILS[detail];
    Dice dice(100 + (uint32_t)variant);     // the same tree at every level
    Geometry g;
    const float radius = CROWN_RADIUS * dice.range(0.85f, 1.15f), first = dice.range(0.05f, 0.12f);
    for (int w = 0; w < d.whorls; ++w) {
        const float height = first + (0.985f - first) * w / (d.whorls - 1);
        const float crown = (radius * std::pow((1 - height) / (1 - first), 0.82f) + 0.006f) * dice.range(0.86f, 1.14f);
        const int count = d.fewest_branches + (int)(d.more_branches * (1 - height));
        const float offset = w * 2.4f + dice.range(0, 0.5f);
        for (int b = 0; b < count; ++b)
            branch(&g, &dice, d, height, offset + 2 * PI * b / count + dice.range(-0.25f, 0.25f),
                   crown * dice.range(0.62f, 1.12f));
    }
    trunk(&g);
    return g;
}

} // namespace lake
