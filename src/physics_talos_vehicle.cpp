// Translates a dai_vehicle_desc into a Talos vehicle and its states back.

#include "physics_talos_vehicle.hpp"

#include <algorithm>
#include <cmath>

namespace dai::talos_vehicle {
namespace {

constexpr float cGravity = 9.81f;
constexpr float cDegrees = 3.14159265358979f / 180.0f;
constexpr float cMinSuspension = 0.05f;
constexpr float cHandbrakeFactor = 1.5f;     // of the foot brake, so it can lock a wheel
constexpr float cAxleTolerance = 0.05f;      // wheels this close along the car share an axle

float or_default(float value, float fallback) { return value > 0.0f ? value : fallback; }

struct Suspension { float max_length, frequency, damping, rest; };

// The desc places the wheel where it rests under load; Talos wants the upper
// mount, which is the sagged spring length above that.
Suspension suspension_of(const dai_vehicle_desc &d) {
    Suspension s;
    s.max_length = cMinSuspension + or_default(d.suspension_travel, 0.3f);
    s.frequency  = or_default(d.suspension_frequency, 1.6f);
    s.damping    = or_default(d.suspension_damping, 0.6f);
    const float omega = 2.0f * 3.14159265358979f * s.frequency;
    const float sag = cGravity / (omega * omega);
    s.rest = std::max(cMinSuspension, s.max_length - sag);
    return s;
}

tal_wheel_settings wheel_of(const dai_vehicle_desc &d, const dai_wheel_desc &w) {
    const Suspension s = suspension_of(d);
    const float brake = or_default(d.brake_torque, 2000.0f);
    tal_wheel_settings out;
    tal_wheel_settings_init(&out);
    out.position = tal_vec3{ w.position.x, w.position.y + s.rest, w.position.z };
    out.radius = or_default(w.radius, 0.35f);
    out.width = or_default(w.width, 0.25f);
    out.suspension_min_length = cMinSuspension;
    out.suspension_max_length = s.max_length;
    out.suspension_frequency = s.frequency;
    out.suspension_damping = s.damping;
    out.max_steer_angle = w.max_steer * cDegrees;
    out.max_brake_torque = brake;
    out.max_handbrake_torque = w.handbrake ? brake * cHandbrakeFactor : 0.0f;
    out.driven = w.driven;
    return out;
}

// One bar per pair of wheels facing each other across the car.
uint32_t anti_roll_bars(const dai_vehicle_desc &d, tal_anti_roll_bar *out) {
    uint32_t count = 0;
    if (d.anti_roll <= 0.0f) return count;
    for (uint32_t a = 0; a < d.wheel_count; ++a)
        for (uint32_t b = a + 1; b < d.wheel_count; ++b) {
            const dai_vec3 &pa = d.wheels[a].position, &pb = d.wheels[b].position;
            if (std::fabs(pa.z - pb.z) < cAxleTolerance && pa.x * pb.x < 0.0f && count < DAI_MAX_WHEELS / 2)
                out[count++] = tal_anti_roll_bar{ a, b, d.anti_roll };
        }
    return count;
}

}  // namespace

tal_vehicle *create(tal_world *world, tal_body_id chassis, const dai_vehicle_desc &desc) {
    tal_wheel_settings wheels[DAI_MAX_WHEELS];
    for (uint32_t i = 0; i < desc.wheel_count; ++i) wheels[i] = wheel_of(desc, desc.wheels[i]);
    tal_anti_roll_bar bars[DAI_MAX_WHEELS / 2];

    tal_vehicle_settings s;
    tal_vehicle_settings_init(&s);
    s.wheels = wheels;
    s.num_wheels = desc.wheel_count;
    s.anti_roll_bars = bars;
    s.num_anti_roll_bars = anti_roll_bars(desc, bars);
    s.forward = tal_vec3{ 0.0f, 0.0f, -1.0f };
    s.up = tal_vec3{ 0.0f, 1.0f, 0.0f };
    s.max_engine_torque = or_default(desc.engine_torque, 500.0f);
    return tal_vehicle_create(world, chassis, &s);
}

void drive(tal_world *world, tal_vehicle *vehicle, tal_body_id chassis, const dai_vehicle_input &input) {
    // Talos turns about the up axis, so its positive angle is a left turn.
    const tal_vehicle_input in{ input.throttle, -input.steer, input.brake, input.handbrake };
    tal_vehicle_set_input(vehicle, &in);
    if (input.throttle != 0.0f || input.steer != 0.0f) tal_body_activate(world, chassis);
}

void read_state(const tal_vehicle *vehicle, dai_vehicle_state &out) {
    tal_vehicle_state s;
    tal_vehicle_get_state(vehicle, &s);
    out = dai_vehicle_state{ s.speed, s.engine_rpm, s.gear, s.num_wheels };
}

bool read_wheel(const tal_world *world, const tal_vehicle *vehicle, tal_body_id chassis,
                uint32_t wheel, dai_wheel_state &out) {
    tal_wheel_state s;
    if (!tal_vehicle_get_wheel(vehicle, wheel, &s)) return false;
    const tal_quat steered = tal_quat_multiply(tal_body_get_rotation(world, chassis),
                                               tal_quat_from_axis_angle(tal_vec3{ 0, 1, 0 }, s.steer_angle));
    // Rolling forwards (-Z) turns the wheel negatively about its axle (+X).
    const tal_quat q = tal_quat_multiply(steered,
                                         tal_quat_from_axis_angle(tal_vec3{ 1, 0, 0 }, -s.rotation_angle));
    out.contact = s.contact;
    out.sliding = s.sliding;
    out.position = dai_vec3{ s.center.x, s.center.y, s.center.z };
    out.rotation = dai_quat{ q.x, q.y, q.z, q.w };
    out.load = s.load;
    out.slip = s.slip;
    return true;
}

}  // namespace dai::talos_vehicle
