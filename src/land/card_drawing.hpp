// Draws triangles from the front, the side and above into one picture: what the
// far card of a model shows (far_card.cpp).
#ifndef DAI_LAND_CARD_DRAWING_HPP
#define DAI_LAND_CARD_DRAWING_HPP

#include "daidalos.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace dailand {

enum View { FRONT, SIDE, ABOVE, VIEWS };
const uint32_t PICTURE = 256;           // pixels per view and side
const uint32_t SKIN_PICTURE = 256;

// What a surface looks like: a colour, times a picture if it has one.
struct Skin {
    dai_vec3 color{ 1, 1, 1 };          // linear
    std::vector<uint8_t> picture;       // sRGB RGBA8, SKIN_PICTURE per side
    bool cutout = false;
};

struct Corner {
    dai_vec3 position, normal;
    float u, v;
};

// Where the model reaches: its height and how far from its axis.
struct Reach {
    float low = 1e30f, high = -1e30f, wide = 0;
    float height() const { return high - low; }
};

// A slice of the model across its height: a disc that covers as much.
struct Slice {
    float x = 0, z = 0, radius = 0;
};
const uint32_t SLICES = 8;

class CardDrawing {
public:
    explicit CardDrawing(const Reach &reach);
    void triangle(const Corner corners[3], const Skin &skin);
    // The views side by side, RGBA8: colour (sRGB) cut out by its alpha, and the
    // normals as a tangent space map. false: not one sample was hit.
    bool finish(std::vector<uint8_t> *color, std::vector<uint8_t> *normal) const;
    void slices(Slice out[SLICES]) const;           // from the bottom up

private:
    struct Sample {
        dai_vec3 color{ 0, 0, 0 }, normal{ 0, 0, 0 };
        float depth = NOTHING;          // the nearest wins; larger = nearer
    };
    struct Spot {
        float x, y, depth;
    };
    struct Weights {
        float a, b, c;
    };
    static constexpr float NOTHING = -1e30f;

    Spot project(View view, const dai_vec3 &p) const;
    void fill(View view, const Corner c[3], const Skin &skin);
    static void shade(View view, const Corner c[3], const Weights &w, const Skin &skin, float depth, Sample *out);
    Sample average(uint32_t x, uint32_t y, uint32_t *hits) const;

    Reach reach_;
    std::vector<Sample> samples_;       // view by view
};

}  // namespace dailand

#endif
