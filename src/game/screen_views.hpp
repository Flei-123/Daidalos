// What a screen in the scene shows, and whether anybody sees it (docs/SCREENS.md).
#ifndef DAI_GAME_SCREEN_VIEWS_HPP
#define DAI_GAME_SCREEN_VIEWS_HPP

#include "game_state.hpp"

namespace daigame {

struct ScreenView {
    dai_side_view view{};
    Camera camera;                              // the same as `view`, for what is sorted by distance
    std::vector<dai_render_instance> own;       // of a thing that is shown alone
};

// The picture `screen` asks for. The UI alone when it has no source, or one that is gone.
ScreenView screen_view(const dai_node_desc &screen);

// The size of its picture, within what is sensible.
void screen_size(const dai_node_desc &screen, uint32_t *width, uint32_t *height);

// The finest level of a part and where one of its corners is in the space of the model.
bool read_part(const dai_render_part &part, std::vector<dai_vertex> *vertices, std::vector<uint32_t> *indices);
dai_vec3 point_of_part(const dai_render_part &part, const dai_vec3 &corner);

// Where the shining part of a model is, in its own space.
ScreenFace read_screen_face(const std::vector<dai_render_part> &parts);
// ...and where that is now; the box around the node when it is not a model.
ScreenFace face_in_world(dai_node node, const ScreenFace &face);
// In the picture, facing the camera and more than a few pixels large. What stands in
// front of it is not known here.
bool screen_seen(const ScreenFace &face, const Camera &camera, float picture_width, float picture_height);

}  // namespace daigame

#endif
