// The broken-concrete meshes (src/game/destruction/rubble_meshes.hpp).
#include "game/destruction/rubble_meshes.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

// mesh_data.cpp can upload; nothing here does.
extern "C" dai_mesh dai_render_mesh_create(dai_renderer *, const dai_vertex *, uint32_t, const uint32_t *, uint32_t) {
    return 0;
}

static int passes = 0, failures = 0;
#define CHECK(what) do { if (what) ++passes; else { std::printf("FAIL line %d: %s\n", __LINE__, #what); ++failures; } } while (0)

namespace {

float most(const daigame::MeshData &mesh, int axis) {
    float out = 0;
    for (const dai_vertex &v : mesh.vertices) {
        const float at[3] = { v.position.x, v.position.y, v.position.z };
        out = std::max(out, std::fabs(at[axis]));
    }
    return out;
}

// Faces turned away from the slab's two broad sides: the broken edges that catch the light.
int edge_faces(const daigame::MeshData &mesh, int thin) {
    int count = 0;
    for (const dai_vertex &v : mesh.vertices) {
        const float n[3] = { v.normal.x, v.normal.y, v.normal.z };
        count += std::fabs(n[thin]) < 0.5f;
    }
    return count / 3;
}

// Six times the volume inside the faces: positive when they look outwards.
float volume(const daigame::MeshData &mesh) {
    float sum = 0;
    for (size_t i = 0; i + 2 < mesh.vertices.size(); i += 3) {
        const dai_vec3 a = mesh.vertices[i].position, b = mesh.vertices[i + 1].position, c = mesh.vertices[i + 2].position;
        sum += a.x * (b.y * c.z - b.z * c.y) + a.y * (b.z * c.x - b.x * c.z) + a.z * (b.x * c.y - b.y * c.x);
    }
    return sum;
}

bool same(const daigame::MeshData &a, const daigame::MeshData &b) {
    if (a.vertices.size() != b.vertices.size()) return false;
    for (size_t i = 0; i < a.vertices.size(); ++i)
        if (a.vertices[i].position.x != b.vertices[i].position.x) return false;
    return true;
}

}  // namespace

int main() {
    for (int thin = 0; thin < 3; ++thin) {
        const daigame::MeshData slab = daidestruct::cracked_slab(thin, 3);
        CHECK(slab.vertices.size() > 600);                       // shards, not a box
        CHECK(edge_faces(slab, thin) > 100);
        CHECK(most(slab, thin) < 2.5f);
        CHECK(most(slab, (thin + 1) % 3) > 0.8f && most(slab, (thin + 1) % 3) < 1.15f);
        CHECK(volume(slab) > 6 * 4.0f);                          // a box of half extent 1 has 6 * 8
        CHECK(same(slab, daidestruct::cracked_slab(thin, 3)));
        CHECK(!same(slab, daidestruct::cracked_slab(thin, 4)));
    }
    CHECK(volume(daidestruct::clod(1)) > 6 * 1.0f);
    CHECK(daidestruct::thin_axis({ 2, 1, 0.1f }) == 2 && daidestruct::thin_axis({ 0.1f, 1, 2 }) == 0);
    std::printf("test_rubble_meshes: %d passed, %d failed\n", passes, failures);
    return failures != 0;
}
