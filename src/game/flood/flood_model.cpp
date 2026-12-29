#include "flood_model.hpp"

#include <algorithm>
#include <cmath>

namespace daiflood {
namespace {

const double GRAVITY = 9.81;
const double DENSITY = 1025;            // kg/m^3, sea water
const double DISCHARGE = 0.6;           // of a sharp edged hole

// Surface height on one side; below every sill when there is no water.
double surface(const std::vector<Room> &rooms, const Opening &o, int side, double dry) {
    if (side == OUTSIDE) return o.has_sea ? o.sea : dry;
    const Room &room = rooms[(size_t)side];
    return room.volume > 0 ? room.level() : dry;
}

// How much may move from `high` to `low` without the lower one ending up higher.
double until_level(const std::vector<Room> &rooms, const Opening &o, int high, int low, double top, double bottom) {
    const double head = top - std::max(bottom, o.sill);
    const double area_high = high == OUTSIDE ? 0 : rooms[(size_t)high].area;
    const double area_low = low == OUTSIDE ? 0 : rooms[(size_t)low].area;
    // below the sill the lower room gets nothing back, only the upper one sinks
    if (bottom < o.sill) return high == OUTSIDE ? head * area_low : head * area_high;
    if (high == OUTSIDE) return head * area_low;
    if (low == OUTSIDE) return head * area_high;
    return head * area_high * area_low / (area_high + area_low);
}

void flow_through(std::vector<Room> *rooms, Opening *o, double dt) {
    o->flow = 0;
    if (o->open <= 0 || o->width <= 0 || o->height <= 0 || o->a == o->b) return;
    const double dry = o->sill - 1;
    const double at_a = surface(*rooms, *o, o->a, dry), at_b = surface(*rooms, *o, o->b, dry);
    const bool down = at_a >= at_b;     // a -> b
    const int high = down ? o->a : o->b, low = down ? o->b : o->a;
    const double top = std::max(at_a, at_b), bottom = std::min(at_a, at_b);
    const double wet = std::min(std::max(top - o->sill, 0.0), o->height);
    if (wet <= 0) return;
    const double head = top - std::max(bottom, o->sill + wet * 0.5);
    if (head <= 0) return;
    double moved = DISCHARGE * o->width * std::min(o->open, 1.0) * wet * std::sqrt(2 * GRAVITY * head) * dt;
    moved = std::min(moved, until_level(*rooms, *o, high, low, top, bottom));
    if (high != OUTSIDE) moved = std::min(moved, (*rooms)[(size_t)high].volume);
    // water that runs out of the model (into air outside) has no limit
    if (low != OUTSIDE) moved = std::min(moved, (*rooms)[(size_t)low].room_left());
    moved = std::max(moved, 0.0);
    if (high != OUTSIDE) (*rooms)[(size_t)high].volume -= moved;
    if (low != OUTSIDE) (*rooms)[(size_t)low].volume += moved;
    o->flow = (down ? moved : -moved) / dt;
}

void pump(std::vector<Room> *rooms, const Pump &p, double dt) {
    if (p.from == OUTSIDE || p.rate <= 0) return;
    Room &from = (*rooms)[(size_t)p.from];
    double moved = std::min(p.rate * dt, from.volume);
    if (p.to != OUTSIDE) moved = std::min(moved, (*rooms)[(size_t)p.to].room_left());
    moved = std::max(moved, 0.0);
    from.volume -= moved;
    if (p.to != OUTSIDE) (*rooms)[(size_t)p.to].volume += moved;
}

double push_of(double surface, const Opening &o) {
    const double wet = std::min(std::max(surface - o.sill, 0.0), o.height);
    const double above = std::max(surface - (o.sill + o.height), 0.0);      // presses the whole leaf
    return DENSITY * GRAVITY * o.width * wet * (wet * 0.5 + above);
}

}  // namespace

void step(std::vector<Room> *rooms, std::vector<Opening> *openings, const std::vector<Pump> &pumps, double dt) {
    if (dt <= 0) return;
    for (Opening &o : *openings) flow_through(rooms, &o, dt);
    for (const Pump &p : pumps) pump(rooms, p, dt);
}

double load(const std::vector<Room> &rooms, const Opening &o) {
    const double dry = o.sill - 1;
    return std::fabs(push_of(surface(rooms, o, o.a, dry), o) - push_of(surface(rooms, o, o.b, dry), o));
}

}  // namespace daiflood
