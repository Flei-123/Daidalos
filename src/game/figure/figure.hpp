// Figures (kit.figure): a skinned node whose feet, hands and head follow the
// world. Gait advances with the ticks, the joints are solved when it is drawn.
#pragma once

#include "figure/gait.hpp"
#include "figure/rig.hpp"

#include "dai_doc.h"
#include "dai_gltf.h"

#include <map>
#include <string>
#include <vector>

namespace daigame {

// The numbers are what include/kit/figure.inl passes.
enum class Limbs { walking = 0, rungs = 1, pulled_up = 2 };

struct FigureLimb { std::string root, mid, end; };

struct Figure {
    std::string spec;                       // as last given, parsed when it changes
    std::vector<FigureLimb> legs, hands;    // legs follow the gait, hands reach
    std::string head, upper_from, upper_clip, clip;
    daifigure::Gait gait;
    std::vector<dai_vec3> hand_targets;     // world; empty: the clip's arms
    bool looking = false;
    dai_vec3 look_at{};
    float sole = 0.08f, origin = 0, time = 0;
    Limbs mode = Limbs::walking;
    std::vector<dai_vec3> held_feet;        // world, per leg while off the ground
    dai_vec3 last{};                        // node position of the last tick
    dai_vec3 floor_at{};
    dai_node floor = 0;
};

using Figures = std::map<dai_node, Figure>;

// Model space of a figure in the world.
struct FigureFrame {
    dai_vec3 position;
    dai_quat rotation;
    float scale = 1;
    dai_vec3 local(dai_vec3 world) const;
    dai_vec3 world(dai_vec3 model) const;
};
FigureFrame figure_frame(dai_node node, const Figure &figure);

// The clip's pose with the figure's feet, hands and head applied.
bool figure_pose(dai_model *model, const Figure &figure, const FigureFrame &frame,
                 daifigure::Skeleton *skeleton, daifigure::Pose *pose);

}  // namespace daigame
