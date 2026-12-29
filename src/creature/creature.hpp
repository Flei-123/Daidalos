// Creatures: what they perceive, how they walk, what they decide. The parts
// behind kit.sees, kit.noise, kit.hears, kit.goTo and kit.enemy.
#ifndef DAI_CREATURE_HPP
#define DAI_CREATURE_HPP

#include "creature/world.hpp"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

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

// ---- walk.cpp, traverse.cpp ------------------------------------------------

struct Pace {
    double speed = 2.5, reach = 0.4;
    uint32_t can = 0;                   // way kinds it may use, bits of dainav::kWayKinds
    double height = 0;                  // how tall it is, 0 = fits everywhere
    double dt = 1.0 / 60;
};
enum class Walk { going, there, blocked };

// Taking a special way: the body is carried along it, physics only watches.
struct Crossing {
    int link = 0;                       // the way's node, negative: from its far end; 0 = none
    int kind = -1;
    double lift = 0;                    // node of the lift it rides
    std::vector<Point> points;
    size_t leg = 0;                     // towards points[leg]
    double travelled = 0;               // metres of this leg
    double stands = 0;                  // height of the node's origin above its feet
    double waited = 0, still = 0;       // s at a lift in all, and with its floor there
};

struct Trip {
    Point goal;
    std::vector<Step> points;
    size_t next = 0;
    double planned_at = -1e9;           // tick
    bool complete = true;
    bool moving = false;                // on a floor that moves
    Crossing crossing;
};

bool begin_crossing(const World &world, Crossing *crossing, double node, int link);
// One tick along the way; false once it is over.
bool cross(const World &world, Crossing *crossing, double node, const Pace &pace);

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
    Pace ways;                          // only what it can use and how tall it is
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
