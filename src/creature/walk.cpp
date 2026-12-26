// Walking somewhere on foot.
#include "creature/creature.hpp"

#include <algorithm>

namespace daicreature {
namespace {

const double REPLAN_TICKS = 15;     // doors open and targets move
const double GOAL_MOVED = 0.5;
const double NEAR_WAYPOINT = 0.3;
const double STEP_HEIGHT = 0.12;    // higher than this needs a hop, a body does not climb
const double HOP_DISTANCE = 0.9;    // to the waypoint on top of the step
const double HOP_CLEARANCE = 0.15;
const double GROUND_BELOW = 3;
const double GRAVITY = 9.81;

void plan(const World &world, Trip *trip, Point from, Point goal) {
    const double now = world.tick();
    if (!trip->points.empty() && now - trip->planned_at < REPLAN_TICKS &&
        flat_distance(trip->goal, goal) < GOAL_MOVED) return;
    trip->planned_at = now;
    trip->goal = goal;
    trip->next = 0;
    trip->complete = true;
    world.path(from, goal, &trip->points, &trip->complete);
    if (trip->points.empty()) trip->points.push_back(goal);
}

// Vertical speed that carries a walker up the step in front of it.
double climb(const World &world, double node, Point position, Point waypoint, double vy) {
    if (flat_distance(position, waypoint) > HOP_DISTANCE || !world.grounded(node)) return vy;
    Point ground;
    if (!world.raycast(position, { 0, -1, 0 }, GROUND_BELOW, { node }, &ground)) return vy;
    const double rise = waypoint.y - ground.y;
    return rise > STEP_HEIGHT ? std::max(vy, std::sqrt(2 * GRAVITY * (rise + HOP_CLEARANCE))) : vy;
}

}  // namespace

void halt(const World &world, double node) {
    world.set_velocity(node, { 0, world.velocity(node).y, 0 });
}

Walk go_to(const World &world, Trip *trip, double node, Point goal, const Pace &pace) {
    const Point position = world.position(node);
    if (flat_distance(position, goal) <= pace.reach) {
        halt(world, node);
        return Walk::there;
    }
    plan(world, trip, position, goal);
    const size_t last = trip->points.size() - 1;
    while (trip->next < last && flat_distance(position, trip->points[trip->next]) < NEAR_WAYPOINT) trip->next++;
    const Point waypoint = trip->points[trip->next];
    if (!trip->complete && trip->next == last && flat_distance(position, waypoint) < NEAR_WAYPOINT) {
        halt(world, node);
        return Walk::blocked;
    }
    const double x = waypoint.x - position.x, z = waypoint.z - position.z;
    double distance = std::sqrt(x * x + z * z);
    if (distance == 0) distance = 1;
    const double vy = climb(world, node, position, waypoint, world.velocity(node).y);
    world.set_velocity(node, { x / distance * pace.speed, vy, z / distance * pace.speed });
    world.turn(node, std::atan2(-x, -z));
    return Walk::going;
}

}  // namespace daicreature
