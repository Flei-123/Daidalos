// What stands in the way: the boxes of the scene's nodes, the ground and the water.
#ifndef DAI_FILM_DIRECTION_SIGHT_HPP
#define DAI_FILM_DIRECTION_SIGHT_HPP

#include "staging.hpp"
#include "subject.hpp"

#include <functional>
#include <string>
#include <vector>

namespace daifilm {
namespace direction {

class Obstacles {
public:
    // The name of the surface a point is below ("the ground"), null above all.
    typedef std::function<const char *(dai_vec3)> Surfaces;
    void add(const std::string &name, const daigame::NodeBox &box) { blocks_.push_back({ name, box }); }
    void surfaces(Surfaces below) { below_ = below; }
    // Every visible node but the subjects, their children and the sets around them.
    void gather(const std::vector<Subject> &subjects);
    // Name of what the segment hits first, "" if it is free. `at`: the part of the way, 0..1.
    std::string blocks(dai_vec3 from, dai_vec3 to, float *at = nullptr) const;
    // "the ground", "the water" or the node a camera at `eye` would stick in, "" if none.
    std::string holds(dai_vec3 eye) const;
    // Part of the points seen from `eye`, 0..1, and the name of what hides the others.
    float seen(dai_vec3 eye, const std::vector<dai_vec3> &points, std::string *by = nullptr) const;

private:
    struct Block {
        std::string name;
        daigame::NodeBox box;
    };
    bool under(dai_vec3 p, const char **which) const;
    std::vector<Block> blocks_;
    Surfaces below_;
};

}  // namespace direction
}  // namespace daifilm

#endif
