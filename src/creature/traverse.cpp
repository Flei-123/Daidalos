// Special ways: climbing, crawling, jumping, riding a lift. The body is moved
// along the way, so it cannot snag on a rung or a duct wall.
#include "creature/creature.hpp"

#include "nav/way_kinds.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace daicreature {
namespace {

const double PLATFORM_ABOVE = 1.0, PLATFORM_DEPTH = 1.5, PLATFORM_TOLERANCE = 0.15;
const double DOOR_TIME = 1.2;       // s a cabin has to stand before anybody moves
const double GIVE_UP = 40;          // s at a lift that does not come
const double PI = 3.14159265358979323846;

double span(Point a, Point b) { return length(b - a); }

Point mix(Point a, Point b, double t) {
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}

void face(const World &world, double node, Point from, Point to) {
    const double x = to.x - from.x, z = to.z - from.z;
    if (std::fabs(x) + std::fabs(z) > 1e-3) world.turn(node, std::atan2(-x, -z));
}

void hold(const World &world, double node, Point at) {
    world.set_velocity(node, { 0, 0, 0 });
    world.set_position(node, at);
}

// Moves the body towards points[leg]; true when it is there.
bool advance(const World &world, Crossing *c, double node, const Pace &pace) {
    const dainav::WayKind &kind = dainav::kWayKinds[c->kind];
    const Point a = c->points[c->leg - 1], b = c->points[c->leg];
    const double total = std::max(span(a, b), 1e-3);
    c->travelled += (kind.speed > 0 ? kind.speed : pace.speed) * pace.dt;
    const double t = std::min(c->travelled / total, 1.0);
    Point at = mix(a, b, t);
    at.y += c->stands + kind.arc * total * std::sin(PI * t);
    hold(world, node, at);
    // On a ladder it faces the wall the whole way, up or down.
    if (!std::strcmp(kind.posture, "climb")) face(world, node, c->points.front(), c->points.back());
    else face(world, node, a, b);
    if (t < 1) return false;
    c->travelled = 0;
    return true;
}

bool platform_at(const World &world, double node, Point p) {
    Point hit;
    return world.raycast({ p.x, p.y + PLATFORM_ABOVE, p.z }, { 0, -1, 0 }, PLATFORM_DEPTH, { node }, &hit) &&
           std::fabs(hit.y - p.y) < PLATFORM_TOLERANCE;
}

void call_lift(const World &world, double lift, double height) {
    char key[40], text[96];
    std::snprintf(key, sizeof(key), "scene-lift-%u", (unsigned)lift);
    const std::string last = world.shared(key);
    double seq = 0;
    const size_t at = last.find("\"seq\":");
    if (at != std::string::npos) seq = std::atof(last.c_str() + at + 6);
    std::snprintf(text, sizeof(text), "{\"seq\":%.0f,\"at\":%g}", seq + 1, height);
    world.share(key, text);
}

// kit.lift says when its door is not fully open; a platform of another kind says nothing.
bool door_shut(const World &world, double lift) {
    char key[40];
    std::snprintf(key, sizeof(key), "scene-lift-open-%u", (unsigned)lift);
    return world.shared(key) == "false";
}

// Waits until a floor has stood at `spot` long enough for its doors.
bool arrived(const World &world, Crossing *c, double node, Point spot, const Pace &pace) {
    c->still = platform_at(world, node, spot) ? c->still + pace.dt : 0;
    return c->still >= DOOR_TIME && !door_shut(world, c->lift);
}

// points: waiting place, cabin here, cabin there, way out. leg 1: walk in (after
// the call), leg 2: ride, leg 3: walk out.
bool ride_lift(const World &world, Crossing *c, double node, const Pace &pace) {
    c->waited += pace.dt;
    if (c->waited > GIVE_UP) return false;
    if (c->leg == 1 && c->travelled == 0) {
        if (c->still == 0) call_lift(world, c->lift, c->points[1].y);
        if (!arrived(world, c, node, c->points[1], pace)) {
            world.set_velocity(node, { 0, world.velocity(node).y, 0 });
            return true;
        }
    }
    if (c->leg == 2) {
        // The cabin carries the body; it only stands.
        world.set_velocity(node, { 0, world.velocity(node).y, 0 });
        const bool there = std::fabs(world.position(node).y - c->stands - c->points[2].y) < PLATFORM_TOLERANCE;
        c->still = there ? c->still + pace.dt : 0;
        if (c->still >= DOOR_TIME && !door_shut(world, c->lift)) c->leg = 3;
        return true;
    }
    if (!advance(world, c, node, pace)) return true;
    if (c->leg == 1) {
        call_lift(world, c->lift, c->points[2].y);
        c->still = 0;
    }
    return ++c->leg < c->points.size();
}

}  // namespace

bool begin_crossing(const World &world, Crossing *c, double node, int link) {
    *c = Crossing();
    if (!world.way(std::abs(link), &c->kind, &c->lift, &c->points)) return false;
    if (link < 0) std::reverse(c->points.begin(), c->points.end());
    const Point at = world.position(node);
    c->stands = world.stands(node);
    c->link = link;
    // First onto the way's own start, from wherever the walker is.
    const Point feet{ at.x, at.y - c->stands, at.z };
    if (c->lift) {
        if (c->points.size() != 4) return c->link = 0, false;
        c->leg = 1;
    } else {
        c->points.insert(c->points.begin(), feet);
        c->leg = 1;
    }
    return true;
}

bool cross(const World &world, Crossing *c, double node, const Pace &pace) {
    bool more;
    if (c->lift) more = ride_lift(world, c, node, pace);
    else more = !advance(world, c, node, pace) || ++c->leg < c->points.size();
    if (!more) c->link = 0;
    return more;
}

}  // namespace daicreature
