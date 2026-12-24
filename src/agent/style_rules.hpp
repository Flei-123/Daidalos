// A game's look as data (<project>/style.json) and what in a scene breaks it.
#ifndef DAI_AGENT_STYLE_RULES_HPP
#define DAI_AGENT_STYLE_RULES_HPP

#include "scene_file.hpp"

#include <string>
#include <vector>

namespace daiagent {

struct Range {
    double min = 0, max = 0;
    bool set = false;
    bool holds(double v) const { return !set || (v >= min && v <= max); }
};

struct StyleRules {
    std::vector<dai_vec3> palette;          // 0..1 like node colours
    double palette_tolerance = 0.12;        // largest distance to the nearest palette colour
    Range sun_intensity, object_size, texels_per_metre;

    Result parse(const std::string &text);
    // Array of {node, rule, message}.
    Json deviations(const SceneFile &scene) const;
};

}  // namespace daiagent

#endif
