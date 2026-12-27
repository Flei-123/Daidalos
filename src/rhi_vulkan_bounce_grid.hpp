// Where the probes of the live grid stand (include/dai_effects.h, `bounce`). No
// Vulkan in here: a grid of fixed places in the world that slides with the eye.
#ifndef DAI_RHI_VULKAN_BOUNCE_GRID_HPP
#define DAI_RHI_VULKAN_BOUNCE_GRID_HPP

struct ProbeLevel {
    float spacing;              // metres between probes
    int   most[3];              // probes per axis, multiples of 4
    int   probes_per_frame;     // how many are computed anew in one picture
    int   rays;                 // sent out by each of them
};

struct ProbeGrid {
    int   first[3] = { 0, 0, 0 };   // world cell of the lowest corner
    int   count[3] = { 0, 0, 0 };   // 0 = no grid yet
    float spacing = 1.0f;
};

// `high` is the larger grid; both fit into textures of its size.
const ProbeLevel &probe_level(bool high);

// Around the box of the scene while it fits, around the eye along the axes where
// it does not. `last` keeps the counts from shrinking while things move about.
ProbeGrid place_probes(const ProbeLevel &level, const float low[3], const float high[3], const float eye[3],
                       const ProbeGrid &last);

// Whether what was computed for `last` is of no use for `next`.
bool probe_grid_replaced(const ProbeGrid &last, const ProbeGrid &next);

#endif
