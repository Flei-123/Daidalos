// Paths over collision: around walls, up steps and ramps, through doors that
// close, over terrain, and the same answer for the same world.
//
//   ./build/test_nav

#include "dai_nav.h"
#include "dai_query.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

namespace {

const dai_quat LEVEL = { 0, 0, 0, 1 };

dai_world *make_world() {
    dai_config cfg{};
    cfg.backend = DAI_PHYSICS_TALOS;
    dai_world *w = nullptr;
    if (dai_create(&cfg, &w) != DAI_OK) return nullptr;
    return w;
}

dai_body box(dai_world *w, dai_vec3 at, dai_vec3 half, dai_motion motion = DAI_STATIC,
             dai_quat rotation = LEVEL, int sensor = 0) {
    dai_body_desc d{};
    d.shape = DAI_SHAPE_BOX;
    d.motion = motion;
    d.position = at;
    d.rotation = rotation;
    d.half_extent = half;
    d.sensor = sensor;
    return dai_body_create(w, &d);
}

struct Way {
    dai_nav_result result;
    std::vector<dai_vec3> points;
    float length = 0;
    float lowest_clearance_to_x0 = 1e9f;
};

Way path(dai_nav *nav, dai_vec3 from, dai_vec3 to) {
    Way way;
    uint32_t count = 0;
    way.points.resize(512);
    way.result = dai_nav_path(nav, from, to, way.points.data(), 512, &count);
    way.points.resize(count < 512 ? count : 512);
    dai_vec3 at = from;
    for (const dai_vec3 &p : way.points) {
        way.length += std::hypot(p.x - at.x, p.z - at.z);
        at = p;
    }
    return way;
}

bool ends_at(const Way &way, dai_vec3 to) {
    return !way.points.empty() && std::hypot(way.points.back().x - to.x, way.points.back().z - to.z) < 0.5f;
}

// Every straight segment keeps `radius` from the box (in the ground plane).
bool keeps_clear(const Way &way, dai_vec3 from, dai_vec3 at, dai_vec3 half, float radius) {
    dai_vec3 a = from;
    for (const dai_vec3 &b : way.points) {
        for (int i = 0; i <= 100; ++i) {
            const float x = a.x + (b.x - a.x) * i / 100, z = a.z + (b.z - a.z) * i / 100;
            const float gx = std::fmax(std::fabs(x - at.x) - half.x, 0.0f);
            const float gz = std::fmax(std::fabs(z - at.z) - half.z, 0.0f);
            if (std::hypot(gx, gz) < radius) return false;
        }
        a = b;
    }
    return true;
}

// Two halves of a 20 x 20 floor with a wall between them and a 1.5 m doorway.
struct Rooms {
    dai_world *w;
    dai_body door;
    Rooms() {
        w = make_world();
        box(w, { 0, -0.5f, 0 }, { 10, 0.5f, 10 });
        box(w, { -5.375f, 1.5f, 0 }, { 4.625f, 1.5f, 0.1f });
        box(w, { 5.375f, 1.5f, 0 }, { 4.625f, 1.5f, 0.1f });
        door = box(w, { 0, 1.25f, 0 }, { 0.75f, 1.25f, 0.05f }, DAI_KINEMATIC);
    }
    ~Rooms() { dai_destroy(w); }
};

void walls_and_doors() {
    Rooms rooms;
    dai_nav *nav = dai_nav_create(rooms.w);
    const dai_vec3 from{ -5, 0.9f, -5 }, to{ -5, 0.9f, 5 };

    Way shut = path(nav, from, to);
    CHECK(shut.result == DAI_NAV_PARTIAL, "a closed door gives a partial path, got %d", shut.result);
    CHECK(!shut.points.empty() && shut.points.back().z < 0, "the partial path stops before the wall");
    const uint64_t closed_sum = dai_nav_checksum(nav);

    dai_body_set_transform(rooms.w, rooms.door, { 0, 6, 0 }, LEVEL);       // lifted out of the way
    Way open = path(nav, from, to);
    CHECK(open.result == DAI_NAV_COMPLETE && ends_at(open, to), "the open door lets through (%d)", open.result);
    CHECK(keeps_clear(open, from, { -5.375f, 0, 0 }, { 4.625f, 0, 0.1f }, 0.2f) &&
          keeps_clear(open, from, { 5.375f, 0, 0 }, { 4.625f, 0, 0.1f }, 0.2f), "the path keeps off the wall");
    CHECK(open.length < 16.0f, "the way through the door is direct: %.1f m in %zu points", open.length, open.points.size());
    CHECK(open.points.size() <= 6, "a straight way has few corners: %zu", open.points.size());

    dai_nav_stats stats{};
    dai_nav_info(nav, &stats);
    CHECK(stats.builds == 1, "moving a door does not bake again: %u", stats.builds);

    dai_body_set_transform(rooms.w, rooms.door, { 0, 1.25f, 0 }, LEVEL);
    CHECK(path(nav, from, to).result == DAI_NAV_PARTIAL, "the door closes the path again");
    CHECK(dai_nav_checksum(nav) == closed_sum, "the same door position gives the same checksum");

    dai_vec3 end{};
    CHECK(!dai_nav_reach(nav, from, to, 1.5f, &end), "nothing beside a goal behind the door can be reached");
    CHECK(dai_nav_reach(nav, from, { -5, 0.9f, 0.5f }, 1.5f, &end) && end.z < 0,
          "close to the wall it is this side of it: %.2f", end.z);
    dai_body_set_transform(rooms.w, rooms.door, { 0, 6, 0 }, LEVEL);
    CHECK(dai_nav_reach(nav, from, to, 1.5f, &end) && std::hypot(end.x - to.x, end.z - to.z) < 0.3f, "through the open one it can");
    dai_body_set_transform(rooms.w, rooms.door, { 0, 1.25f, 0 }, LEVEL);
    CHECK(!dai_nav_reach(nav, from, to, 1.5f, &end), "and not once it is shut again");

    dai_nav_set_role(nav, rooms.door, DAI_NAV_IGNORE);
    CHECK(path(nav, from, to).result == DAI_NAV_COMPLETE, "an ignored body does not block");

    dai_nav *other = dai_nav_create(rooms.w);
    CHECK(dai_nav_checksum(other) == closed_sum, "a second bake of the same world is identical");
    dai_nav_destroy(other);
    dai_nav_destroy(nav);
}

void heights() {
    dai_world *w = make_world();
    box(w, { 0, -0.5f, 0 }, { 6, 0.5f, 3 });
    // A platform 1.2 m up, reached by four steps of 0.3 m.
    for (int i = 0; i < 4; ++i) {
        const float top = 0.3f * (i + 1);
        box(w, { 1.0f + 0.5f * i, top / 2, -1.5f }, { 0.25f, top / 2, 1.0f });
    }
    box(w, { 4.25f, 0.6f, -1.5f }, { 1.5f, 0.6f, 1.0f });          // flush with the last step
    // The same height with no way up.
    box(w, { -4.0f, 0.6f, 1.5f }, { 1.5f, 0.6f, 1.0f });
    dai_nav *nav = dai_nav_create(w);
    Way up = path(nav, { -1, 0, -1.5f }, { 4.5f, 1.2f, -1.5f });
    CHECK(up.result == DAI_NAV_COMPLETE, "steps lead up to the platform (%d)", up.result);
    CHECK(!up.points.empty() && up.points.back().y > 1.1f, "and the path ends up there");
    Way ledge = path(nav, { -1, 0, 1.5f }, { -4.0f, 1.2f, 1.5f });
    CHECK(ledge.result == DAI_NAV_PARTIAL, "a 1.2 m ledge is not climbed (%d)", ledge.result);
    dai_nav_destroy(nav);
    dai_destroy(w);
}

void ramps() {
    for (float degrees : { 25.0f, 60.0f }) {
        dai_world *w = make_world();
        box(w, { 0, -0.5f, 0 }, { 8, 0.5f, 3 });
        const float a = degrees * 3.14159265f / 180.0f, half = 1.5f;
        const float rise = 2 * half * std::sin(a), run = 2 * half * std::cos(a);
        const dai_quat tilt{ 0, 0, std::sin(a / 2), std::cos(a / 2) };
        // The ramp's upper face starts at x = 0 on the floor.
        box(w, { run / 2 + 0.1f * std::sin(a), rise / 2 - 0.1f * std::cos(a), 0 }, { half, 0.1f, 1.0f },
            DAI_STATIC, tilt);
        box(w, { run + 1.0f, rise - 0.1f, 0 }, { 1.0f, 0.1f, 1.0f });
        dai_nav *nav = dai_nav_create(w);
        Way way = path(nav, { -3, 0, 0 }, { run + 1.0f, rise, 0 });
        const bool walkable = degrees < 45;
        CHECK((way.result == DAI_NAV_COMPLETE) == walkable, "ramp of %.0f degrees: result %d", degrees, way.result);
        dai_nav_destroy(nav);
        dai_destroy(w);
    }
}

void terrain_and_rays() {
    dai_world *w = make_world();
    const uint32_t side = 41;
    std::vector<float> heights(side * side, 0.0f);
    for (uint32_t z = 0; z < side; ++z)             // a ridge across the middle with a gap
        for (uint32_t x = 0; x < side; ++x)
            if (z >= 19 && z <= 21 && x < 30) heights[z * side + x] = 4.0f;
    const dai_terrain_shape shape{ heights.data(), side, 0.5f, { -10, 0, -10 }, 0, 0, 0, 0, 0 };
    CHECK(dai_world_set_terrain(w, &shape) == DAI_OK, "terrain");
    dai_nav *nav = dai_nav_create(w);
    Way way = path(nav, { -5, 0, -5 }, { -5, 0, 5 });
    CHECK(way.result == DAI_NAV_COMPLETE, "around the ridge on terrain alone (%d)", way.result);
    CHECK(way.length > 16.0f, "not over it: %.1f m", way.length);

    // ---- the filtered ray
    const dai_body own = box(w, { 0, 1, -8 }, { 0.5f, 0.5f, 0.5f });
    const dai_body trigger = box(w, { 0, 1, -6 }, { 0.5f, 0.5f, 0.5f }, DAI_STATIC, LEVEL, 1);
    const dai_body wall = box(w, { 0, 1, -4 }, { 0.5f, 0.5f, 0.5f });
    dai_ray_hit hit{};
    CHECK(dai_raycast(w, { 0, 1, -8 }, { 0, 0, 1 }, 20, &hit) && hit.body == own, "unfiltered: the box itself");
    const dai_body ignored[] = { own };
    dai_ray_filter filter{ ignored, 1, 1 };
    CHECK(dai_raycast_filtered(w, { 0, 1, -8 }, { 0, 0, 1 }, 20, &filter, &hit) && hit.body == wall,
          "past the own body and the trigger");
    CHECK(std::fabs(hit.distance - 3.5f) < 0.05f && hit.normal.z < -0.99f,
          "distance %.2f and normal %.2f %.2f %.2f", hit.distance, hit.normal.x, hit.normal.y, hit.normal.z);
    filter.skip_sensors = 0;
    CHECK(dai_raycast_filtered(w, { 0, 1, -8 }, { 0, 0, 1 }, 20, &filter, &hit) && hit.body == trigger,
          "a trigger stops the ray when asked to");
    CHECK(!dai_raycast_filtered(w, { 0, 1, -8 }, { 0, 0, 1 }, 1, &filter, &hit), "nothing within one metre");
    dai_nav_destroy(nav);
    dai_destroy(w);
}

// Not a check: the numbers for the report.
void timing() {
    dai_world *w = make_world();
    box(w, { 0, -0.5f, 0 }, { 40, 0.5f, 40 });
    for (int i = 0; i < 12; ++i)
        for (int j = 0; j < 12; ++j)
            box(w, { -33.0f + 6 * i + (j % 2), 1, -33.0f + 6.0f * j }, { 1.5f, 1, 0.3f });
    dai_nav *nav = dai_nav_create(w);
    dai_nav_stats stats{};
    dai_nav_info(nav, &stats);
    const auto start = std::chrono::steady_clock::now();
    const int asked = 100;
    for (int i = 0; i < asked; ++i) path(nav, { -38, 0, -38.0f + i * 0.3f }, { 38, 0, 38.0f - i * 0.3f });
    const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("  80 x 80 m, 145 boxes, %u x %u cells, %u nodes: bake %.1f ms, path %.2f ms (mean of %d, ~100 m)\n",
                stats.columns_x, stats.columns_z, stats.nodes, stats.build_ms, ms / asked, asked);
    dai_nav_destroy(nav);
    dai_destroy(w);
}

}  // namespace

int main() {
    std::printf("navigation\n");
    dai_world *probe = make_world();
    if (!probe) { std::printf("  skipped: no Talos backend\n"); return 0; }
    dai_destroy(probe);
    walls_and_doors();
    heights();
    ramps();
    terrain_and_rays();
    timing();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
