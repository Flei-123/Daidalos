// The heights of a terrain node: read from its file, asked by whoever stands on it.
#ifndef DAI_LAND_HEIGHTMAP_HPP
#define DAI_LAND_HEIGHTMAP_HPP

#include "daidalos.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace dailand {

// As many as dai_render_terrain draws.
const uint32_t MAX_SAMPLES = 4097;

struct HeightRange {
    float size = 0;                 // metres per side, 0 = 1 m per sample
    float low = 0, high = 100;      // metres of black and white in a .png
};

struct Heights {
    std::vector<float> values;      // samples * samples, metres above the node
    uint32_t samples = 0;
    float spacing = 1;              // metres between samples
    float lowest = 0, highest = 0;
    float size() const { return (float)(samples - 1) * spacing; }
};

// `name` tells the format: a grey .png, or .r32 with square rows of floats in
// metres. A picture that is not square is stretched over the square ground.
bool read_heights(const std::string &name, const uint8_t *file, size_t bytes, const HeightRange &range, Heights *out,
                  std::string *error);

// An RGBA .png as one weight per layer and sample, stretched over the ground.
bool read_weights(const uint8_t *file, size_t bytes, uint32_t samples, std::vector<uint8_t> *out, std::string *error);

// The ground where it lies: the node stands in the middle of it.
struct Ground {
    const Heights *map = nullptr;
    dai_vec3 node{ 0, 0, 0 };

    dai_vec3 origin() const;        // of sample (0,0)
    // On the very triangles that are drawn and collided with. false beside it.
    bool height_at(float x, float z, float *y) const;
    float steepness_at(float x, float z) const;     // degrees
};

}  // namespace dailand

#endif
