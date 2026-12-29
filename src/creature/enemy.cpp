// Patrol, investigate, chase, search, give up.
#include "creature/creature.hpp"

#include <cstdio>

namespace daicreature {
namespace {

const double ARRIVED = 0.8;             // m, at a place it wants to look around
const double LOOK_TURN = 2.5;           // rad/s
const double SEARCH_HASTE = 0.7;        // of the chase speed
const double PROBE_TIME = 1;            // s per place searched
const double PROBE_RADIUS = 3;
const double GOLDEN_ANGLE = 2.4;        // never twice the same way

struct Turn {                           // one tick of one enemy
    const World &world;
    Brain &brain;
    Trip &trip;
    double node;
    const Orders &orders;
    bool sees;

    void become(Mood mood) {
        if (brain.mood == mood) return;
        brain.mood = mood;
        brain.time = brain.waited = 0;
        brain.probe = 0;
    }

    void suspect(Mood mood, Point spot) {
        brain.spot = spot;
        brain.has_spot = true;
        become(mood);
    }

    Walk walk(Point goal, double speed, double reach = Pace().reach) {
        Pace pace = orders.ways;
        pace.speed = speed;
        pace.reach = reach;
        pace.dt = orders.dt > 0 ? orders.dt : pace.dt;
        return go_to(world, &trip, node, goal, pace);
    }

    Point route_point() const { return orders.route(brain.leg % orders.route_points); }

    void look_around() {
        const Point f = world.facing(node);
        halt(world, node);
        world.turn(node, std::atan2(-f.x, -f.z) + LOOK_TURN * orders.dt);
        brain.waited += orders.dt;
    }

    // The places tried after the last known one: a ring around it.
    Point probe_point() const {
        if (brain.probe == 0) return brain.spot;
        const double angle = brain.probe * GOLDEN_ANGLE;
        Point found = brain.spot;
        world.nearest_ground({ brain.spot.x + std::cos(angle) * PROBE_RADIUS, brain.spot.y,
                               brain.spot.z + std::sin(angle) * PROBE_RADIUS }, &found);
        return found;
    }

    void perceive();
    void patrol();
    void investigate();
    void chase();
    void search();
    void give_up();
};

void Turn::perceive() {
    const Temper &t = orders.temper;
    const View view{ t.sight, t.fov, t.eyes, View().top, t.near };
    sees = orders.target > 0 && daicreature::sees(world, node, orders.target, view);
    Noise noise;
    const bool heard = hears(world, node, &brain.ear, { t.hearing, Hearing().muffle, t.eyes }, &noise);
    if (sees) {
        brain.glimpse += orders.dt;
        brain.unseen = 0;
        const bool certain = brain.glimpse >= t.notice || brain.mood == Mood::chase || brain.mood == Mood::search;
        suspect(certain ? Mood::chase : Mood::investigate, world.position(orders.target));
        return;
    }
    brain.glimpse = 0;
    brain.unseen += orders.dt;
    if (heard && brain.mood != Mood::chase)
        suspect(brain.mood == Mood::search ? Mood::search : Mood::investigate, noise.at);
}

void Turn::patrol() {
    if (!orders.route_points) return halt(world, node);
    if (walk(route_point(), orders.temper.speed) != Walk::going) brain.leg++;
}

void Turn::investigate() {
    if (walk(brain.spot, orders.temper.speed, ARRIVED) == Walk::going) return;
    look_around();
    if (brain.waited >= orders.temper.look_time) become(Mood::giveup);
}

void Turn::chase() {
    if (!sees && brain.unseen >= orders.temper.memory) return become(Mood::search);
    brain.spot = world.position(orders.target);
    walk(brain.spot, orders.temper.chase_speed, orders.temper.reach);
}

void Turn::search() {
    if (brain.time >= orders.temper.search_time) return become(Mood::giveup);
    if (walk(probe_point(), orders.temper.chase_speed * SEARCH_HASTE, ARRIVED) == Walk::going) return;
    look_around();
    if (brain.waited < PROBE_TIME) return;
    brain.probe++;
    brain.waited = 0;
}

void Turn::give_up() {
    const Point back = orders.route_points ? route_point() : brain.home;
    if (walk(back, orders.temper.speed) != Walk::going) become(Mood::patrol);
}

void tell(const World &world, double node, Brain &brain, const Orders &orders) {
    brain.told = world.tick();
    char text[160];
    std::snprintf(text, sizeof(text), "%s %.0f %g %g %g %.0f", mood_name(brain.mood), orders.target, orders.temper.sight,
                  orders.temper.fov, orders.temper.hearing, brain.told);
    world.share(("scene-creature-" + std::to_string((uint32_t)node)).c_str(), text);
}

}  // namespace

const char *mood_name(Mood mood) {
    static const char *const names[] = { "patrol", "investigate", "chase", "search", "giveup" };
    return names[(int)mood];
}

Outcome think(const World &world, Memory *memory, double node, const Orders &orders) {
    const auto [entry, is_new] = memory->brains.try_emplace((uint32_t)node);
    Brain *brain = &entry->second;
    if (is_new) brain->home = world.position(node);
    const Mood before = brain->mood;
    Turn turn{ world, *brain, memory->trips[(uint32_t)node], node, orders, false };
    turn.perceive();
    switch (brain->mood) {
        case Mood::patrol: turn.patrol(); break;
        case Mood::investigate: turn.investigate(); break;
        case Mood::chase: turn.chase(); break;
        case Mood::search: turn.search(); break;
        case Mood::giveup: turn.give_up(); break;
    }
    brain->time += orders.dt;
    Outcome out;
    out.brain = brain;
    out.changed = brain->mood != before;
    if (is_new || out.changed || world.tick() - brain->told >= TELL_EVERY) tell(world, node, *brain, orders);
    out.sees = turn.sees;
    out.reached = brain->mood == Mood::chase &&
                  length(world.position(node) - world.position(orders.target)) <= orders.temper.reach;
    return out;
}

}  // namespace daicreature
