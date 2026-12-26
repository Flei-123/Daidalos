// Draws triangles from all sides and from above into one picture: what the far
// card of a model shows (far_card.cpp).
#ifndef DAI_LAND_CARD_DRAWING_HPP
#define DAI_LAND_CARD_DRAWING_HPP

#include "daidalos.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace dailand {

// The first ones look at the model from around it, view i from 360 / SIDES * i degrees:
// 0 from +z, a quarter turn on from +x. The last one looks down.
const uint32_t SIDES = 8, ABOVE = SIDES, VIEWS = SIDES + 1;
typedef uint32_t View;
const uint32_t PICTURE = 256;           // pixels per view and side
const uint32_t SKIN_PICTURE = 256;
const float LEAST_STRAY = 0.05f;        // dai_material_desc::foliage: 0 would mean there is none

// What a surface looks like: a colour, times a picture if it has one.
struct Skin {
    dai_vec3 color{ 1, 1, 1 };          // linear
    std::vector<uint8_t> picture;       // sRGB RGBA8, SKIN_PICTURE per side
    bool cutout = false;
    float translucency = 0;
};

struct Corner {
    dai_vec3 position, normal;
    float u, v;
};

struct Piece {
    std::vector<Corner> corners;
    std::vector<uint32_t> indices;      // three per triangle
    Skin skin;
};

// Where the model reaches: its height and how far from its axis.
struct Reach {
    float low = 1e30f, high = -1e30f, wide = 0;
    float height() const { return high - low; }
};

// A slice of the model across its height: a disc as wide as its outline, and the share
// of the light that it stops.
struct Slice {
    float x = 0, z = 0, radius = 0, share = 0;
};
const uint32_t SLICES = 8;

class CardDrawing {
public:
    explicit CardDrawing(const Reach &reach);
    void draw(const std::vector<Piece> &pieces);
    // The views side by side, RGBA8: colour (sRGB) whose alpha is the share of a pixel
    // that is covered, and the normals as a tangent space map. false: no sample was hit.
    bool finish(std::vector<uint8_t> *color, std::vector<uint8_t> *normal) const;
    // How far the normals of neighbours stray, see dai_material_desc::foliage.
    float stray() const;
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
    struct Band {
        float middle = 0, width = 0, hits = 0;
        float share() const { return width > 0 ? hits / width : 0; }
    };
    static constexpr float NOTHING = -1e30f;

    Band band(View view, uint32_t first, uint32_t end) const;
    Spot project(View view, const dai_vec3 &p) const;
    void draw(View view, const Piece &piece);
    void fill(View view, const Corner c[3], const Skin &skin);
    static void shade(View view, const Corner c[3], const Weights &w, const Skin &skin, float depth, Sample *out);
    // Of the `side` x `side` samples at x, y; its normal has not the length 1.
    Sample average(View view, uint32_t x, uint32_t y, uint32_t side, uint32_t *hits) const;

    Reach reach_;
    std::vector<Sample> samples_;       // view by view
};

}  // namespace dailand

#endif
