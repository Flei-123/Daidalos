// A car from a scene file, driven through the engine: rest, braking per
// surface, steering with locked wheels, and the same run twice.
#include "daidalos.h"
#include "dai_doc.h"
#include "dai_scene.h"
#include "dai_vehicle.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

namespace {

constexpr float kGravity = 9.81f;
constexpr float kSlideFriction = 0.9f;   // of the tyre; the ground's grip scales it

std::string wheel_node(int id, float x, float z, bool front) {
    char text[512];
    std::snprintf(text, sizeof(text),
                  "node %d\n  name Wheel%d\n  parent 2\n  pos %g -0.45 %g\n  rot 0 0 0.70710678 0.70710678\n"
                  "  shape %d\n  extent 0.35 0.12 0.35\n  wheel 1\n%s end\n\n",
                  id, id - 2, x, z, (int)DAI_SHAPE_CYLINDER,
                  front ? "  wheelsteer 25\n" : "  wheeldriven 1\n  wheelhandbrake 1\n");
    return text;
}

// A rear driven car facing -Z on a flat floor of the given surface.
std::string car_scene(const char *surface) {
    std::string text = std::string("daidalos-scene 1\n\nnode 1\n  name Floor\n  motion 0\n  pos 0 -0.5 0\n"
                                   "  extent 500 0.5 500\n  surface ") + surface +
                       "\nend\n\nnode 2\n  name Car\n  motion 2\n  pos 0 0.8 0\n  extent 0.9 0.25 2\n"
                       "  density 420\n  vehicle 1\nend\n\n";
    text += wheel_node(3, -0.85f, -1.35f, true) + wheel_node(4, 0.85f, -1.35f, true);
    text += wheel_node(5, -0.85f, 1.35f, false) + wheel_node(6, 0.85f, 1.35f, false);
    return text;
}

struct Car {
    dai_doc *doc = dai_doc_create();
    dai_world *world = nullptr;
    dai_scene *scene = nullptr;
    dai_doc_sync *sync = nullptr;
    dai_body body = DAI_INVALID_BODY;
    dai_vehicle vehicle = DAI_INVALID_VEHICLE;

    explicit Car(const char *surface) {
        dai_config cfg{};
        cfg.tick_hz = 60; cfg.max_bodies = 64; cfg.physics_threads = 1; cfg.seed = 7;
        cfg.snapshot_ring = 128;
        dai_create(&cfg, &world);
        const std::string text = car_scene(surface);
        char error[256] = { 0 };
        if (dai_doc_from_text(doc, text.data(), text.size(), error, sizeof(error)) != DAI_OK)
            std::printf("  scene refused: %s\n", error);
        scene = dai_scene_create(world);
        sync = dai_doc_sync_create(doc, scene);
        dai_doc_sync_apply(sync);
        body = dai_scene_body(scene, entity("Car"));
        vehicle = dai_doc_sync_vehicle(sync, dai_doc_find(doc, "Car"));
    }
    ~Car() {
        dai_doc_sync_destroy(sync);
        dai_scene_destroy(scene);
        dai_destroy(world);
        dai_doc_destroy(doc);
    }

    dai_entity entity(const char *name) const { return dai_doc_sync_entity(sync, dai_doc_find(doc, name)); }

    void drive(int ticks, float throttle, float steer, float brake, float handbrake = 0.0f) {
        const dai_vehicle_input input{ throttle, steer, brake, handbrake };
        dai_vehicle_drive(world, vehicle, &input);
        for (int i = 0; i < ticks; ++i) dai_step(world);
    }

    float speed() const {
        dai_vehicle_state state{};
        dai_vehicle_get_state(world, vehicle, &state);
        return state.speed;
    }

    dai_transform pose() const {
        dai_transform t{};
        dai_body_get(world, body, &t);
        return t;
    }

    dai_vec3 wheel_position(const char *name) const {
        dai_vec3 p{};
        dai_scene_follow_pose(scene, entity(name), &p, nullptr);
        return p;
    }

    void launch(float forward) {
        drive(90, 0, 0, 0);
        dai_body_set_velocity(world, body, { 0, 0, -forward }, { 0, 0, 0 });
        drive(30, 0, 0, 0);
    }
};

void test_rest() {
    std::printf("[1] the car rests where the scene drew it, on four wheels\n");
    Car car("asphalt");
    CHECK(car.vehicle != DAI_INVALID_VEHICLE, "no vehicle: %s", dai_last_error(car.world));
    car.drive(240, 0, 0, 0);
    const float height = car.pose().position.y;
    std::printf("  chassis height %.3f m (drawn 0.8), speed %.4f m/s\n", height, car.speed());
    CHECK(std::fabs(height - 0.8f) < 0.03f, "chassis at %f", height);
    CHECK(std::fabs(car.speed()) < 0.05f, "car creeps: %f", car.speed());
    dai_vehicle_state state{};
    dai_vehicle_get_state(car.world, car.vehicle, &state);
    CHECK(state.wheel_count == 4, "%u wheels", state.wheel_count);
    for (uint32_t i = 0; i < state.wheel_count; ++i) {
        dai_wheel_state wheel{};
        dai_vehicle_get_wheel(car.world, car.vehicle, i, &wheel);
        CHECK(wheel.contact == 1, "wheel %u is in the air", i);
    }
    const dai_vec3 wheel = car.wheel_position("Wheel1");
    CHECK(std::fabs(wheel.y - 0.35f) < 0.06f, "wheel centre %f above the floor, radius 0.35", wheel.y);
}

// Full brake from 15 m/s; returns the metres to standstill.
float braking_distance(const char *surface) {
    Car car(surface);
    car.launch(15.0f);
    const float start = car.pose().position.z, speed = car.speed();
    for (int i = 0; i < 3000 && car.speed() > 0.05f; ++i) car.drive(1, 0, 0, 1);
    dai_surface ground{};
    dai_surface_preset(surface, &ground);
    const float distance = start - car.pose().position.z;
    const float computed = speed * speed / (2.0f * kSlideFriction * ground.tire_grip * kGravity);
    std::printf("  %-8s %.2f m (v^2 / 2 mu g = %.2f)\n", surface, distance, computed);
    CHECK(std::fabs(distance - computed) < 0.15f * computed, "%s: %f, computed %f", surface, distance, computed);
    return distance;
}

void test_braking() {
    std::printf("[2] braking distance per surface\n");
    const float asphalt = braking_distance("asphalt"), gravel = braking_distance("gravel");
    const float wet = braking_distance("wet"), grass = braking_distance("grass"), ice = braking_distance("ice");
    CHECK(asphalt < gravel && asphalt < wet && gravel < grass && grass < ice, "surfaces are not ordered");
}

// Radians of heading gained in one second of full steering to the right.
float turn(float brake) {
    Car car("gravel");
    car.launch(14.0f);
    car.drive(60, 0, 1.0f, brake);
    const dai_quat q = car.pose().rotation;
    return 2.0f * std::atan2(q.y, q.w);
}

void test_steering() {
    std::printf("[3] positive steering turns right, locked wheels barely turn\n");
    const float free_wheels = turn(0.0f), locked = turn(1.0f);
    std::printf("  heading change: rolling %.3f rad, full brake %.3f rad\n", free_wheels, locked);
    // Facing -Z, a right turn is a negative rotation about +Y.
    CHECK(free_wheels < -0.15f, "did not turn right: %f", free_wheels);
    CHECK(std::fabs(locked) < 0.3f * std::fabs(free_wheels), "locked wheels still steer: %f", locked);
}

void drive_a_lap(Car &car) {
    car.drive(60, 0, 0, 0);
    car.drive(90, 1.0f, 0, 0);
    car.drive(60, 0.5f, -0.6f, 0);
    car.drive(30, 0, 0, 0, 1.0f);
}

void test_determinism() {
    std::printf("[4] the same pedals give the same checksum, also after rewinding\n");
    Car a("wet"), b("wet");
    drive_a_lap(a);
    drive_a_lap(b);
    CHECK(dai_checksum(a.world) == dai_checksum(b.world), "two equal runs differ");
    const dai_tick mark = dai_current_tick(a.world);
    a.drive(60, 1.0f, 0.4f, 0);
    const uint64_t first = dai_checksum(a.world);
    CHECK(dai_rollback_to(a.world, mark) == DAI_OK, "rollback: %s", dai_last_error(a.world));
    CHECK(dai_checksum(a.world) == first, "replay after rollback differs");
    CHECK(dai_seek_to(a.world, mark) == DAI_OK, "seek failed");
    CHECK(dai_checksum(a.world) == dai_checksum(b.world), "rewound state differs from the other run");
}

void test_lifetime() {
    std::printf("[5] destroying the chassis takes the vehicle, a save file keeps it\n");
    Car car("asphalt");
    drive_a_lap(car);
    const char *path = "test_vehicle.save";
    CHECK(dai_world_save(car.world, path) == DAI_OK, "save failed");
    dai_config cfg{};
    cfg.tick_hz = 60; cfg.max_bodies = 64; cfg.physics_threads = 1;
    dai_world *loaded = nullptr;
    CHECK(dai_world_load(&cfg, path, &loaded) == DAI_OK, "load failed");
    dai_vehicle_state state{};
    if (loaded) {
        CHECK(dai_vehicle_get_state(loaded, car.vehicle, &state) == DAI_OK && state.wheel_count == 4,
              "vehicle missing after load");
        dai_destroy(loaded);
    }
    std::remove(path);
    CHECK(dai_body_destroy(car.world, car.body) == DAI_OK, "destroy failed");
    CHECK(dai_vehicle_get_state(car.world, car.vehicle, &state) == DAI_ERR_NOT_FOUND, "vehicle outlived its chassis");
    for (int i = 0; i < 10; ++i) dai_step(car.world);
}

void test_acceleration() {
    std::printf("[6] full throttle from a standstill: one gear at a time, past the first shift\n");
    Car car("asphalt");
    car.drive(90, 0, 0, 0);
    int gear = 1, jumps = 0;
    for (int i = 0; i < 900; ++i) {
        car.drive(1, 1.0f, 0, 0);
        dai_vehicle_state state{};
        dai_vehicle_get_state(car.world, car.vehicle, &state);
        jumps += state.gear < gear || state.gear > gear + 1;
        gear = state.gear;
    }
    std::printf("  after 15 s: %.1f m/s in gear %d\n", car.speed(), gear);
    CHECK(jumps == 0, "the gearbox hunted %d times", jumps);
    CHECK(car.speed() > 30.0f, "top speed %f", car.speed());
}

}  // namespace

int main() {
    test_rest();
    test_braking();
    test_steering();
    test_determinism();
    test_lifetime();
    test_acceleration();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
