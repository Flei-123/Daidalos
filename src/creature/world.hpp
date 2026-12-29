// The world as a creature meets it: the hosts a script is bound to. What a host
// does not have (an editor preview without a running game) answers "nothing there".
#ifndef DAI_CREATURE_WORLD_HPP
#define DAI_CREATURE_WORLD_HPP

#include "dai_script.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace daicreature {

struct Point {
    double x = 0, y = 0, z = 0;
};
inline Point operator-(Point a, Point b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline double length(Point v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
inline double flat_distance(Point a, Point b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

struct Step {
    Point point;
    int link = 0;                       // the special way that leads there, 0 = walk
};

class World {
public:
    World(const dai_script_node_host &nodes, const dai_script_play_host &play,
          const dai_script_game_host &game, const dai_script_store_host &store)
        : nodes_(nodes), play_(play), game_(game), store_(store) {}

    Point position(double node) const;
    Point facing(double node) const;        // where its -Z points
    void turn(double node, double yaw) const;
    Point velocity(double node) const;
    void set_velocity(double node, Point v) const;
    bool grounded(double node) const;

    double tick() const;
    // The first solid thing on the way, sensors and the `ignored` nodes left out.
    bool raycast(Point from, Point direction, double distance, std::initializer_list<double> ignored,
                 Point *hit = nullptr) const;
    // False without walkable ground at the start. Not complete: as close as it gets.
    // With the special ways `can` and `height` allow. `moving`: planned on a floor that moves.
    bool path(Point from, Point to, uint32_t can, double height, double walker,
              std::vector<Step> *steps, bool *complete, bool *moving) const;
    // A special way: its kind, the lift it needs (0 = none) and its points.
    bool way(double node, int *kind, double *lift, std::vector<Point> *points) const;
    void set_position(double node, Point p) const;
    double stands(double node) const;       // origin above the floor, 0 = no body
    bool nearest_ground(Point to, Point *found) const;

    // What scripts share for as long as the scene runs; empty = nothing.
    std::string shared(const char *key) const;
    void share(const char *key, const std::string &text) const;

private:
    const dai_script_node_host &nodes_;
    const dai_script_play_host &play_;
    const dai_script_game_host &game_;
    const dai_script_store_host &store_;
};

}  // namespace daicreature

#endif
