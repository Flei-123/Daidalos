// Creatures: what they perceive, how they walk, what they decide. The parts
// behind kit.sees, kit.noise, kit.hears, kit.goTo and kit.enemy.
#ifndef DAI_CREATURE_HPP
#define DAI_CREATURE_HPP

#include "creature/world.hpp"

#include <functional>
#include <unordered_map>

namespace daicreature {

// ---- senses.cpp ------------------------------------------------------------

struct View {
    double range = 12, fov = 110;       // metres, degrees
    double eyes = 0.5, top = 0.5;       // height above the node's origin: its eyes, the target's head
    double near = 1.2;                  // closer than this needs no angle
};
// What the target says of itself (kit.posture) counts more than view.top.
bool sees(const World &world, double viewer, double target, const View &view);

// How somebody stands who may be looked for: a head high above the node's origin,
// out of sight in a hiding place.
struct Posture {
    double top = -1;                    // < 0: it never said
    bool hidden = false;
};
Posture posture_of(const World &world, double node);
void take_posture(const World &world, double node, const Posture &posture);

struct Noise {
    double seq = 0, tick = 0, radius = 0, by = 0;       // by: the node that made it, 0 = none
    Point at;
    std::string kind;
};
void make_noise(const World &world, Noise noise);

struct Hearing {
    double hearing = 1, muffle = 0.5, eyes = 0.5;
};
// The loudest noise newer than `ear`, which moves on to the newest one heard of.
bool hears(const World &world, double listener, double *ear, const Hearing &how, Noise *loudest);

// ---- walk.cpp --------------------------------------------------------------

struct Trip {                           // the way a node is on
    double planned_at = 0;
    Point goal;
    std::vector<Point> points;
    size_t next = 0;
    bool complete = true;
};

struct Pace {
    double speed = 2.5, reach = 0.4;
};
enum class Walk { going, there, blocked };
// One tick towards `goal`, around walls. Blocked: no way further than here.
Walk go_to(const World &world, Trip *trip, double node, Point goal, const Pace &pace);
void halt(const World &world, double node);

// ---- enemy.cpp -------------------------------------------------------------

enum class Mood { patrol, investigate, chase, search, giveup };
const char *mood_name(Mood mood);

struct Temper {
    double speed = 1.8, chase_speed = 3.5, reach = 1.2;
    double sight = 12, fov = 110, eyes = 0.5, near = 1.2, hearing = 1;
    double notice = 0.25;               // s in view before it is certain
    double memory = 1;                  // s it still knows where the target went
    double look_time = 2;               // s spent looking around at a noise
    double search_time = 8;             // s of searching before giving up
};

struct Brain {
    Mood mood = Mood::patrol;
    Point home, spot;                   // spot: where it thinks the target is
    bool has_spot = false;
    double time = 0, waited = 0;        // in this mood, and looking around in it
    int probe = 0;                      // places searched so far
    size_t leg = 0;                     // of the route
    double glimpse = 0, unseen = 0;     // s the target has been in view, out of view
    double ear = 0;
    double told = 0;                    // tick at which the scene last heard of its mood
};

struct Orders {
    double target = 0;                  // node, 0 = none
    size_t route_points = 0;
    std::function<Point(size_t)> route; // asked only for the point it walks to
    Temper temper;
    double dt = 0;
};

// What the creatures of one behaviour remember, by node.
struct Memory {
    std::unordered_map<uint32_t, Trip> trips;
    std::unordered_map<uint32_t, Brain> brains;
};

struct Outcome {
    const Brain *brain = nullptr;
    bool changed = false, sees = false, reached = false;
};
// Also tells the scene of its mood (`scene-creature-<node>`), for whoever has to keep
// out of its way, the playtest bot for one. Told again every TELL_EVERY ticks: whoever
// has not been heard of for longer hunts no more.
const int TELL_EVERY = 15;
Outcome think(const World &world, Memory *memory, double node, const Orders &orders);

}  // namespace daicreature

#endif
