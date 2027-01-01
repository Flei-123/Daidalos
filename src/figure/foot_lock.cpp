#include "foot_lock.hpp"

namespace daifigure {
namespace {

const float SETTLE_SECONDS = 0.15f;     // a foot the clip lifts loses its offset in the air
const float STEP_SECONDS_FORCED = 0.2f;

void let_go(FootLock *lock, float span, float lift) {
    lock->held = false;
    lock->leaving = lock->offset;
    lock->leaving_turn = lock->turn;
    lock->since = 0;
    lock->span = span;
    lock->lift = lift;
}

void die_out(FootLock *lock, float dt) {
    lock->since += dt;
    const float t = lock->span > 0 ? std::min(lock->since / lock->span, 1.0f) : 1.0f;
    const float left = 1 - t * t * (3 - 2 * t);
    lock->offset = scaled(lock->leaving, left);
    lock->turn = lock->leaving_turn * left;
    lock->offset.y += lock->lift * std::sin(3.14159265f * t);
}

float wrapped(float angle) { return std::remainder(angle, 6.28318531f); }

// A sole point as it lies with the foot turned about the ankle (point 0).
dai_vec3 turned_point(const SolePoints &sole, int point, float turn) {
    const dai_vec3 d = sub(sole.at[point], sole.at[0]);
    const float c = std::cos(turn), s = std::sin(turn);
    return add(sole.at[0], { d.x * c + d.z * s, d.y, d.z * c - d.x * s });
}

void take_hold(FootLock *lock, const FootTick &in) {
    lock->held = true;
    lock->point = in.point;
    lock->anchor = add(turned_point(in.sole, in.point, lock->turn), lock->offset);
    lock->heading = in.node_heading + lock->turn;
    lock->lift = 0;
}

void follow(FootLock *lock, const FootTick &in) {
    // the foot rolls: the new point inherits the old one's place
    if (in.point != lock->point) {
        lock->anchor = add(lock->anchor, sub(turned_point(in.sole, in.point, lock->turn),
                                             turned_point(in.sole, lock->point, lock->turn)));
        lock->point = in.point;
    }
    if (in.carried) {
        lock->anchor.x += in.moved.x;
        lock->anchor.z += in.moved.z;
    }
}

}  // namespace

FootShift foot_shift(const FootLock &lock, const SolePoints &sole, float node_heading) {
    if (!lock.held) return { lock.offset, lock.turn };
    const float turn = wrapped(lock.heading - node_heading);
    const dai_vec3 p = turned_point(sole, lock.point, turn);
    // the offset moves the ankle, so what turning the foot did to the point is part of it
    const dai_vec3 rolled = sub(p, sole.at[lock.point]);
    return { { lock.anchor.x - sole.at[lock.point].x - rolled.x, 0,
               lock.anchor.z - sole.at[lock.point].z - rolled.z }, turn };
}

void hold_foot(FootLock *lock, const FootTick &in) {
    if (!in.planted) {
        if (lock->held) let_go(lock, SETTLE_SECONDS, 0);
        // Gone when the foot is down again, however short this swing is: what is left over would
        // add up step by step until a planted foot has to shuffle.
        lock->span = std::min(lock->span, lock->since + std::max(in.air, in.dt));
        die_out(lock, in.dt);
        return;
    }
    if (!lock->held && foot_stepping(*lock)) {
        die_out(lock, in.dt);
        return;
    }
    if (!lock->held) take_hold(lock, in);
    else follow(lock, in);
    const FootShift shift = foot_shift(*lock, in.sole, in.node_heading);
    lock->offset = shift.offset;
    lock->turn = shift.turn;
    const float behind = std::hypot(lock->offset.x, lock->offset.z);
    if (in.beyond || (behind > in.limit && (in.may_step || behind > 2 * in.limit)))
        let_go(lock, STEP_SECONDS_FORCED, in.lift);
}

}  // namespace daifigure
