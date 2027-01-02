#include "rubble_meshes.hpp"

#include "dai_fracture.h"
#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace daimath;

namespace daidestruct {
namespace {

const uint32_t SHARDS = 7;
const float FLATNESS = 0.22f;        // thickness to width of the slab that is cut, so shards go through it
const float RAGGED = 0.07f;          // how far a point of the broken surface strays, half extents
const float OPEN = 0.07f;            // share of a shard the crack takes
const float SKEW = 0.5f;             // how far shards stand out of the slab's plane, in its half thickness

struct Dice {
    uint32_t state;
    float next() {                   // -1..1
        state = state * 1664525u + 1013904223u;
        return (float)(state >> 8) / 8388607.5f - 1.0f;
    }
};

// A box of half extents `half`, its corners and face middles each pushed by up to `stray`.
daigame::MeshData clod_of(dai_vec3 half, float stray, Dice *dice) {
    dai_vec3 corner[8], face[6];
    const auto pushed = [&](dai_vec3 p) {
        if (!dice) return p;
        return dai_vec3{ p.x * (1 + stray * dice->next()), p.y * (1 + stray * dice->next()),
                         p.z * (1 + stray * dice->next()) };
    };
    for (int i = 0; i < 8; ++i)
        corner[i] = pushed({ i & 1 ? half.x : -half.x, i & 2 ? half.y : -half.y, i & 4 ? half.z : -half.z });
    const dai_vec3 axes[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (int i = 0; i < 6; ++i)
        face[i] = pushed(scaled(mul(axes[i], half), dice ? 1.43f : 1.0f));
    const int around[6][4] = { { 1, 3, 7, 5 }, { 0, 4, 6, 2 }, { 2, 6, 7, 3 },
                               { 0, 1, 5, 4 }, { 4, 5, 7, 6 }, { 0, 2, 3, 1 } };
    daigame::MeshData mesh;
    for (int f = 0; f < 6; ++f)
        for (int i = 0; i < 4; ++i) mesh.flat(face[f], corner[around[f][i]], corner[around[f][(i + 1) % 4]]);
    return mesh;
}

// Slab coordinates (in plane a, b, across c) to mesh axes, keeping the winding.
dai_vec3 placed(int thin, dai_vec3 p) {
    if (thin == 0) return { p.z, p.x, p.y };
    if (thin == 1) return { p.y, p.z, p.x };
    return p;
}

// A function of the place alone: corners that two triangles share stay together.
dai_vec3 roughened(dai_vec3 p) {
    const auto stray = [&](float a, float b, float c) {
        return RAGGED * std::sin(a * 11.3f + b * 7.9f) * std::cos(c * 9.1f - a * 5.7f);
    };
    return { p.x + stray(p.y, p.z, p.x), p.y + stray(p.z, p.x, p.y), p.z + stray(p.x, p.y, p.z) * FLATNESS };
}

dai_vec3 middle_of(dai_vec3 a, dai_vec3 b) { return scaled(sum(a, b), 0.5f); }

// A box as the fracture takes it: two triangles a face, wound outwards.
void cut_box(int pieces, uint32_t seed, std::vector<dai_mesh_data> *out) {
    const daigame::MeshData box = clod_of({ 1, 1, FLATNESS }, 0, nullptr);
    std::vector<dai_vertex> vertices = box.vertices;
    std::vector<uint32_t> indices = box.indices;
    const dai_mesh_data in{ vertices.data(), (uint32_t)vertices.size(), indices.data(), (uint32_t)indices.size() };
    dai_fracture_opts opts = dai_fracture_opts_default();
    opts.pieces = (uint32_t)pieces;
    opts.seed = seed + 1;
    opts.inset = 0.08f;
    out->resize((size_t)pieces);
    out->resize(dai_fracture(&in, 1, &opts, out->data(), (uint32_t)pieces, nullptr, 0));
}

// One shard of the fracture, drawn back from its crack, roughened and a little tipped.
void add_shard(daigame::MeshData &mesh, const dai_mesh_data &shard, int thin, Dice &dice) {
    dai_vec3 middle{};
    for (uint32_t i = 0; i < shard.vertex_count; ++i)
        middle = sum(middle, scaled(shard.vertices[i].position, 1.0f / shard.vertex_count));
    const float shift = dice.next() * SKEW, tip_a = dice.next() * SKEW, tip_b = dice.next() * SKEW;
    const auto moved = [&](dai_vec3 p) {
        p = roughened(p);
        p = sum(p, scaled(difference(middle, p), OPEN));
        p.z = p.z / FLATNESS + shift + tip_a * (p.x - middle.x) + tip_b * (p.y - middle.y);
        return placed(thin, p);
    };
    for (uint32_t i = 0; i + 2 < shard.index_count; i += 3) {
        const dai_vec3 a = shard.vertices[shard.indices[i]].position, b = shard.vertices[shard.indices[i + 1]].position,
                       c = shard.vertices[shard.indices[i + 2]].position;
        const dai_vec3 ab = middle_of(a, b), bc = middle_of(b, c), ca = middle_of(c, a);
        mesh.flat(moved(a), moved(ab), moved(ca));
        mesh.flat(moved(ab), moved(b), moved(bc));
        mesh.flat(moved(ca), moved(bc), moved(c));
        mesh.flat(moved(ab), moved(bc), moved(ca));
    }
}

}  // namespace

daigame::MeshData cracked_slab(int thin, uint32_t seed) {
    Dice dice{ seed * 2654435761u + 7u };
    std::vector<dai_mesh_data> shards;
    cut_box((int)SHARDS, seed, &shards);
    daigame::MeshData mesh;
    for (const dai_mesh_data &shard : shards) add_shard(mesh, shard, thin, dice);
    dai_gltf_free_geometry(shards.data(), (uint32_t)shards.size());
    return mesh;
}

daigame::MeshData clod(uint32_t seed) {
    Dice dice{ seed * 2246822519u + 11u };
    return clod_of({ 0.7f, 0.7f, 0.7f }, 0.45f, &dice);
}

int thin_axis(dai_vec3 half) {
    if (half.x <= half.y && half.x <= half.z) return 0;
    return half.y <= half.z ? 1 : 2;
}

}  // namespace daidestruct
