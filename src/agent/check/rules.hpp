// The rules of scene.check. A new kind of fault is one more function here and
// one more line in the table of rules.cpp.
#ifndef DAI_AGENT_CHECK_RULES_HPP
#define DAI_AGENT_CHECK_RULES_HPP

#include "world.hpp"

namespace daicheck {

// Higher is worse; a rule adds its depth or share on top.
namespace score {
constexpr double COVERED_TEXT = 1000, FIGURE = 800, THROUGH = 600, NO_COLLISION = 400, HITBOX = 300, BARE_END = 200,
                 SHARED_PLANE = 500, STRETCHED = 100;
}

typedef void (*Rule)(const World &, std::vector<Finding> *);

void find_covered_text(const World &world, std::vector<Finding> *out);
void find_figures_in_things(const World &world, std::vector<Finding> *out);
void find_shared_planes(const World &world, std::vector<Finding> *out);
void find_broken_layers(const World &world, std::vector<Finding> *out);
void find_missing_collision(const World &world, std::vector<Finding> *out);
void find_wrong_hitboxes(const World &world, std::vector<Finding> *out);
void find_bare_ends(const World &world, std::vector<Finding> *out);
void find_stretched_pictures(const World &world, std::vector<Finding> *out);

// Every rule, worst findings first, equal ones folded.
std::vector<Finding> run_rules(const World &world);

}  // namespace daicheck

#endif
