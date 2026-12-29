#include "lean.hpp"

namespace daifigure {
namespace {

using daimath::conjugate;
using daimath::qmul;
using daimath::rotate;

const float PER_ACCEL = 0.02f;          // radians per m/s^2
const float MOST = 0.2f;
const float MOST_ACCEL = 10.0f;         // scripts move nodes in jumps
const float FREQUENCY = 8.0f;           // rad/s, critically damped
const float PER_BLOW = 1.5f;            // rad/s of rocking per m/s
const float TELEPORT = 3.0f;

float clamped(float v, float most) { return std::max(-most, std::min(most, v)); }

void settle_towards(float target, float dt, float *angle, float *speed) {
    *speed += (FREQUENCY * FREQUENCY * (target - *angle) - 2 * FREQUENCY * *speed) * dt;
    *angle = clamped(*angle + *speed * dt, MOST);
}

}  // namespace

void lean_step(const Root &root, float dt, LeanState *s) {
    if (s->seen && length(sub(root.position, s->position)) > TELEPORT) *s = LeanState();
    const dai_vec3 velocity = s->seen ? scaled(sub(root.position, s->position), 1 / dt) : dai_vec3{ 0, 0, 0 };
    dai_vec3 accel = s->seen > 1 ? scaled(sub(velocity, s->velocity), 1 / dt) : dai_vec3{ 0, 0, 0 };
    accel = rotate(conjugate(root.rotation), accel);
    s->position = root.position;
    s->velocity = velocity;
    s->seen = std::min(s->seen + 1, 2);
    // Models face +z: speeding up tips them forwards, a pull to +x rolls them to +x.
    settle_towards(clamped(accel.z, MOST_ACCEL) * PER_ACCEL, dt, &s->pitch, &s->pitch_speed);
    settle_towards(-clamped(accel.x, MOST_ACCEL) * PER_ACCEL, dt, &s->roll, &s->roll_speed);
}

void lean_push(LeanState *s, const Root &root, dai_vec3 velocity) {
    const dai_vec3 local = rotate(conjugate(root.rotation), velocity);
    s->pitch_speed += local.z * PER_BLOW;
    s->roll_speed -= local.x * PER_BLOW;
}

void lean_apply(const Skeleton &skeleton, const LeanState &s, int joint, Pose *pose) {
    if (joint < 0 || (s.pitch == 0 && s.roll == 0)) return;
    const dai_quat pitch{ std::sin(s.pitch / 2), 0, 0, std::cos(s.pitch / 2) };
    const dai_quat roll{ 0, 0, std::sin(s.roll / 2), std::cos(s.roll / 2) };
    const int parent = skeleton.parents[joint];
    const dai_quat above = parent < 0 ? dai_quat{ 0, 0, 0, 1 } : placed(skeleton, *pose, parent).rotation;
    const dai_quat global = qmul(qmul(pitch, roll), qmul(above, pose->rotation(joint)));
    pose->set_rotation(joint, qmul(conjugate(above), global));
}

}  // namespace daifigure
