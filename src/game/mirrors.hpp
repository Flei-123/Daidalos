// Flat mirrors (docs/MIRRORS.md): a screen that shows the scene from the player's eye
// behind the glass, through the glass as through a window.
#ifndef DAI_GAME_MIRRORS_HPP
#define DAI_GAME_MIRRORS_HPP

#include "game_state.hpp"

namespace daigame {

struct ScreenView;

// The glass among `parts`: its flat side, the one towards +z if there are two. It gets
// meshes of its own whose picture coordinates span it. false: no triangle in it.
bool lay_mirror(const std::vector<dai_render_part *> &parts, MirrorPane *pane, std::vector<dai_mesh> *made);

// Where the pane is now; the +z side of its box for a node without a model.
MirrorPane pane_in_world(dai_node node, const MirrorPane &pane);

// Pixels of a picture that is `height` tall.
uint32_t mirror_width(const MirrorPane &pane, uint32_t height);

// What `camera` sees in it. false: it is on the wrong side.
bool mirror_view(const MirrorPane &pane, const Camera &camera, uint32_t height, ScreenView *out);

}  // namespace daigame

#endif
