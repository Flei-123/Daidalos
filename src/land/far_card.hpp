// The far stage of a scattered model: three crossed pictures of it.
#ifndef DAI_LAND_FAR_CARD_HPP
#define DAI_LAND_FAR_CARD_HPP

#include "dai_render.h"

namespace dailand {

struct FarCard {
    dai_mesh mesh = 0;              // 0 = there is none
    dai_material material = 0;
    dai_texture picture = 0, normals = 0;
    dai_mesh caster = 0;
    dai_render_part part() const;
    // Its shadow: a solid of the same outline, since a shadow map sees no holes.
    dai_render_part shadow() const;
};

// Draws the model from the front, the side and above into one cut out picture
// and stands it up as ten triangles. false: nothing of it can be seen.
bool make_far_card(dai_renderer *r, const dai_render_part *parts, uint32_t count, FarCard *out);
void release_far_card(dai_renderer *r, FarCard *card);

}  // namespace dailand

#endif
