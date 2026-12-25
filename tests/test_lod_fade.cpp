// Daidalos - one level of detail gives way to the next without a jump.
//
//   DAI_SHADER_DIR=shaders ./build/test_lod_fade
//
//   [1] two levels of the same shape are, while they change, exactly that shape:
//       no hole, nothing twice, the same shadow
//   [2] a camera that backs away in small steps through the change finds no step
//       that adds much to what the same step does without a change - for an
//       object, a scattered copy and its far stage. The counter-check changes at
//       one step, which has to stand out
//   [3] a jump to a place shows what the way there shows

#include "dai_scatter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static const uint32_t W = 256, H = 144;
static const int SAMPLES = 8;           // pictures averaged into one, as in a film
static const float LIMIT = 0.3f;        // where the levels change, of half the picture
static const float FOV = 40, RADIUS = 1.7320508f;       // of a box of side 2

typedef std::vector<uint8_t> Picture;
typedef std::function<std::vector<dai_render_instance>()> Scene;

static float distance_of(float share) { return RADIUS / (share * std::tan(FOV * 3.14159265f / 360)); }

static Picture film_picture(dai_renderer *r, float distance, const Scene &scene) {
    dai_render_camera(r, { 0, 0.35f * distance, distance * 0.93675f }, { 0, 0, 0 }, { 0, 1, 0 }, FOV, 0.1f, 500);
    std::vector<uint32_t> sum((size_t)W * H * 4);
    Picture px(sum.size());
    for (int i = 0; i < SAMPLES; ++i) {
        dai_render_moment(r, (uint32_t)i + 1);
        const std::vector<dai_render_instance> list = scene();
        CHECK(dai_render_frame(r, list.data(), (uint32_t)list.size()) == DAI_OK, "%s", dai_render_last_error(r));
        dai_render_readback(r, px.data(), px.size());
        for (size_t k = 0; k < px.size(); ++k) sum[k] += px[k];
    }
    for (size_t k = 0; k < px.size(); ++k) px[k] = (uint8_t)((sum[k] + SAMPLES / 2) / SAMPLES);
    return px;
}

static double difference(const Picture &a, const Picture &b) {
    double sum = 0;
    for (size_t i = 0; i < a.size(); ++i) sum += std::abs((int)a[i] - (int)b[i]);
    return sum / (double)a.size();
}

struct Shape {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t> indices;
};
static Shape box(float half) {
    Shape s;
    const float sign[2] = { -1, 1 };
    for (int axis = 0; axis < 3; ++axis)
        for (float side : sign) {
            const uint32_t base = (uint32_t)s.vertices.size();
            for (int i = 0; i < 4; ++i) {
                const float u = sign[i == 1 || i == 2], v = sign[i >= 2];
                float p[3], n[3] = { 0, 0, 0 };
                p[axis] = side * half; p[(axis + 1) % 3] = u * half; p[(axis + 2) % 3] = v * half;
                n[axis] = side;
                dai_vertex vertex{};
                vertex.position = { p[0], p[1], p[2] };
                vertex.normal = { n[0], n[1], n[2] };
                s.vertices.push_back(vertex);
            }
            static const uint32_t OUTSIDE[2][6] = { { 0, 2, 1, 0, 3, 2 }, { 0, 1, 2, 0, 2, 3 } };
            for (uint32_t k : OUTSIDE[side > 0]) s.indices.push_back(base + k);
        }
    return s;
}

static dai_mesh levels(dai_renderer *r, const Shape &fine, const Shape &coarse) {
    const dai_mesh_lod_level l[2] = {
        { fine.vertices.data(), (uint32_t)fine.vertices.size(), fine.indices.data(), (uint32_t)fine.indices.size(), 0 },
        { coarse.vertices.data(), (uint32_t)coarse.vertices.size(), coarse.indices.data(), (uint32_t)coarse.indices.size(), LIMIT } };
    return dai_render_mesh_create_lods(r, l, 2);
}
static dai_mesh single(dai_renderer *r, const Shape &s) {
    return dai_render_mesh_create(r, s.vertices.data(), (uint32_t)s.vertices.size(), s.indices.data(), (uint32_t)s.indices.size());
}

static std::vector<dai_render_instance> on_floor(uint32_t mesh, dai_material material) {
    dai_render_instance floor = dai_render_instance_default(), in = floor;
    floor.mesh = DAI_MESH_PLANE;
    floor.position = { 0, -1.02f, 0 };
    floor.scale = { 100, 1, 100 };
    in.mesh = mesh;
    in.material = material;
    return { floor, in };
}

static void check_complement(dai_renderer *r, dai_material paint) {
    std::printf("[1] the same shape twice\n");
    const Shape shape = box(1);
    const dai_mesh fading = levels(r, shape, shape), plain = single(r, shape);
    for (const float share : { 1.10f, 1.0f, 0.93f }) {
        const float d = distance_of(LIMIT * share);
        const Picture a = film_picture(r, d, [&] { return on_floor(fading, paint); });
        const uint32_t twice = dai_render_last_triangles(r);
        const Picture b = film_picture(r, d, [&] { return on_floor(plain, paint); });
        CHECK(twice == dai_render_last_triangles(r) + 12, "both levels are drawn at %g: %u triangles", share, twice);
        CHECK(a == b, "at %g of the limit the pictures differ by %g", share, difference(a, b));
    }
}

// A wood always has a tree on its way to another level: that must not cost its shadow maps anew.
static void check_kept_shadows(dai_renderer *r, dai_material paint) {
    std::printf("[2] shadow maps are kept while levels change\n");
    const Shape shape = box(1);
    const std::vector<dai_render_instance> list = on_floor(levels(r, shape, shape), paint);
    const float d = distance_of(LIMIT);
    dai_render_camera(r, { 0, 0.35f * d, d * 0.93675f }, { 0, 0, 0 }, { 0, 1, 0 }, FOV, 0.1f, 500);
    uint32_t draws[2] = {};
    for (uint32_t i = 0; i < 2; ++i) {
        dai_render_moment(r, i + 1);
        CHECK(dai_render_frame(r, list.data(), (uint32_t)list.size()) == DAI_OK, "%s", dai_render_last_error(r));
        draws[i] = dai_render_last_draws(r);
    }
    CHECK(draws[1] < draws[0], "drawn again in the next picture: %u, then %u", draws[0], draws[1]);
}

typedef std::vector<double> Steps;      // how much each step changes the picture

// Backs away through the change in 48 steps.
static Steps walk(dai_renderer *r, const std::function<Scene(float)> &scene_at) {
    Steps steps;
    Picture before;
    for (int i = 0; i <= 48; ++i) {
        const float share = LIMIT * (1.25f - 0.5f * (float)i / 48);
        const Picture now = film_picture(r, distance_of(share), scene_at(share));
        if (i) steps.push_back(difference(before, now));
        before = now;
    }
    return steps;
}

// The most a step adds to the same step past the finer or the coarser shape alone:
// the shadow's grid moves with the camera, so some steps are large without a change.
static double jump(const Steps &way, const Steps &fine, const Steps &coarse) {
    double most = 0;
    for (size_t i = 0; i < way.size(); ++i) most = std::max(most, way[i] - std::max(fine[i], coarse[i]));
    return most;
}

static const double SMOOTH = 1.0 / 6;   // of what the change adds when it comes at once

static void check_steps(dai_renderer *r, dai_material paint) {
    std::printf("[3] small steps through the change\n");
    const Shape fine = box(1), coarse = box(0.8f);
    const dai_mesh both = levels(r, fine, coarse), finer = single(r, fine), coarser = single(r, coarse);
    const auto way_of = [&](const std::function<dai_mesh(float)> &mesh_at) {
        return walk(r, [&](float share) { return Scene([&, share] { return on_floor(mesh_at(share), paint); }); });
    };
    const Steps fine_only = way_of([&](float) { return finer; }), coarse_only = way_of([&](float) { return coarser; });
    const auto added = [&](const Steps &way) { return jump(way, fine_only, coarse_only); };
    const double hard = added(way_of([&](float share) { return share < LIMIT ? coarser : finer; }));
    const double object = added(way_of([&](float) { return both; }));
    std::printf("  a hard change adds %.3f, an object %.3f\n", hard, object);
    CHECK(hard > 0.5, "a hard change would not be seen: %.3f", hard);
    CHECK(object < SMOOTH * hard, "an object: one step adds %.3f of %.3f", object, hard);

    const dai_scatter_place place{ { 0, 0, 0 }, 0, 1, 1, 1, 0, 0 };
    const dai_vec3 none{ 0, 0, 0 }, one{ 1, 1, 1 };
    const dai_render_part near{ both, paint, none, { 0, 0, 0, 1 }, one }, solid{ finer, paint, none, { 0, 0, 0, 1 }, one },
        far{ coarser, paint, none, { 0, 0, 0, 1 }, one };
    const Scene floor = [] { return std::vector<dai_render_instance>{ on_floor(0, 0)[0] }; };
    const dai_scatter_desc by_level{ &place, 1, &near, 1, nullptr, 0, nullptr, nullptr, 0 },
        by_card{ &place, 1, &solid, 1, &far, 0, nullptr, &far, distance_of(LIMIT) };
    for (const dai_scatter_desc *d : { &by_level, &by_card }) {
        const dai_scatter s = dai_render_scatter_create(r, d);
        const Steps way = walk(r, [&](float) { return floor; });
        const double copy = added(way);
        std::printf("  a scattered copy (%s) %.3f\n", d == &by_card ? "far stage" : "levels", copy);
        CHECK(*std::min_element(way.begin(), way.end()) > 0, "the copy is not there");
        CHECK(copy < SMOOTH * hard, "a scattered copy: one step adds %.3f of %.3f", copy, hard);
        dai_render_scatter_destroy(r, s);
    }
}

static void check_jump(dai_renderer *r, dai_material paint) {
    std::printf("[4] a jump\n");
    const dai_mesh both = levels(r, box(1), box(0.8f));
    const Scene scene = [&] { return on_floor(both, paint); };
    Picture there;
    for (const float share : { 1.2f, 1.1f, 1.05f, 1.0f }) there = film_picture(r, distance_of(LIMIT * share), scene);
    film_picture(r, distance_of(LIMIT * 3), scene);
    CHECK(film_picture(r, distance_of(LIMIT), scene) == there, "not the same picture");
}

int main() {
    char err[256] = { 0 };
    const dai_render_desc desc{ W, H, 0, 1024, 0, 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("no renderer: %s\n", err); return 1; }
    dai_render_sky(r, 0);
    dai_render_clear_color(r, 0.5f, 0.6f, 0.9f);
    dai_render_sun(r, { 0.6f, 0.7f, 0.3f }, { 1, 1, 1 }, 2);
    dai_render_shadow_extent(r, 60);
    dai_material_desc look = dai_material_desc_default();
    look.base_color = { 0.8f, 0.2f, 0.1f };
    const dai_material paint = dai_render_material_create(r, &look);
    check_complement(r, paint);
    check_kept_shadows(r, paint);
    check_steps(r, paint);
    check_jump(r, paint);
    dai_render_destroy(r);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
