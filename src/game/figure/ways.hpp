// The special ways of the running scene (way.* on nodes) and the routes over them.
#pragma once

#include "dai_nav.h"
#include "dai_doc.h"

#include <vector>

namespace daigame {

// World points of a way node, from its first end to its last; fewer than two: no way.
std::vector<dai_vec3> way_points(dai_node node, const dai_node_desc &record);

// Hands the scene's usable ways to the navigation: a lift without power is none.
void update_way_links(dai_nav *nav);

// The moving floor under a point, 0 if it stands on ground that stays.
dai_node floor_under(dai_vec3 point, dai_node ignore);

struct FigureRoute {
    dai_nav_result result = DAI_NAV_NONE;
    bool moving = false;                    // planned on a moving floor: ask again every tick
    std::vector<dai_nav_step> steps;
};
FigureRoute find_figure_route(dai_vec3 from, dai_vec3 to, const dai_nav_agent &agent, dai_node walker);

}  // namespace daigame
