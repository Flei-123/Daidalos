// A .daitex surface laid onto a model without UVs: projected along the three
// axes and blended by the normal.
#ifndef DAI_MODELLING_TEXTURE_HPP
#define DAI_MODELLING_TEXTURE_HPP

#include "json_read.hpp"

#include "daitex/bake.hpp"

#include <map>
#include <memory>

namespace daimodel {

/* What a material is at one point. */
struct Sample {
    V3     color = v3(0.7, 0.7, 0.7);
    double roughness = 0.8, metallic = 0, occlusion = 1;
    double height = 0;                    /* metres */
    V3     emissive = v3(0, 0, 0);
    double charred = 0;
};

/* The surface at full size and at every half of it, so that a coarse atlas
 * reads an average instead of picking single pixels. */
struct Texture {
    std::vector<daitex::Surface> levels;
    bool glows() const { return levels[0].glows; }
};

struct Projection {
    double tile = 1;                      /* metres one repeat covers              */
    int    along = 1;                     /* axis the texture's top points to      */
};

/* `texel` is the size in metres of one pixel of the map being baked. */
Sample sample(const Texture &t, const Projection &projection, V3 p, V3 normal, double texel);

/* Each texture is baked once, however many layers use it. */
class TextureCache {
public:
    explicit TextureCache(const std::string &base_dir) : base_dir_(base_dir) {}
    std::shared_ptr<const Texture> load(const std::string &reference, std::string *err);

private:
    std::string base_dir_;
    std::map<std::string, std::shared_ptr<const Texture>> loaded_;
};

} // namespace daimodel

#endif
