// The far stage of a scattered model: a picture of it from every side.
#ifndef DAI_LAND_FAR_CARD_HPP
#define DAI_LAND_FAR_CARD_HPP

#include "dai_scatter.h"

#include <functional>

namespace dailand {

struct FarCard {
    dai_render_part side{};         // turned to the eye; mesh 0 = there is no card
    dai_render_part top{};          // lies, shows the model from above
    dai_render_part shadow{};       // a solid of the same outline that lets the light through its holes
    dai_texture picture = 0, normals = 0, shares = 0;
    // Makes it the far stage of a scatter; the card has to stay until that is created.
    void describe(dai_scatter_desc *out) const;
};

// Draws the model from SIDES sides and from above into one picture (card_drawing.hpp).
// A copy is two of its triangles, or a few more while the eye goes round it. false: nothing of it can be seen.
/* `run` is handed the drawing, which touches no renderer, so that a caller can keep its own picture
 * moving meanwhile. Empty: drawn right here. */
bool make_far_card(dai_renderer *r, const dai_render_part *parts, uint32_t count, FarCard *out,
                   const std::function<void(const std::function<void()> &)> &run = {});
void release_far_card(dai_renderer *r, FarCard *card);

}  // namespace dailand

#endif
