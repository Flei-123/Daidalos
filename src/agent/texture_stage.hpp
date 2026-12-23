// A baked texture on a ball and on an upright board, projected the way a
// material with `triplanar 1` wears it in a game.
#ifndef DAI_AGENT_TEXTURE_STAGE_HPP
#define DAI_AGENT_TEXTURE_STAGE_HPP

#include "dai_render.h"
#include "daitex/bake.hpp"

#include <string>
#include <vector>

namespace daiagent {

class TextureStage {
public:
    TextureStage() = default;
    TextureStage(const TextureStage &) = delete;
    TextureStage &operator=(const TextureStage &) = delete;
    ~TextureStage();

    bool open(uint32_t width, uint32_t height, const std::string &effects, std::string *error);
    // `tiling_m`: metres one tile covers. Ball and board are sized to it, so
    // every texture is shown at the same number of repeats.
    bool dress(const daitex::Bake &maps, float tiling_m, std::string *error);
    bool draw(std::vector<uint8_t> &rgba);

private:
    dai_texture upload(const std::vector<uint8_t> &pixels, uint32_t size, int use);

    dai_renderer *renderer_ = nullptr;
    dai_material  material_ = 0;
    float         tile_ = 1;
};

}  // namespace daiagent

#endif
