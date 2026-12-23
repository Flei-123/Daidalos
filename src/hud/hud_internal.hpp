// Shared state between the HUD translation units. Not part of the public API.
#ifndef DAI_HUD_INTERNAL_HPP
#define DAI_HUD_INTERNAL_HPP

#include "dai_hud.h"

#include <string>
#include <vector>

namespace daihud {

// A node can have both an Image and a Text: two rectangles in two places, and
// both have to be selectable in the editor.
enum { KIND_IMAGE = 0, KIND_TEXT = 1 };
struct Rect { dai_node n; int kind; int editable; float x, y, w, h; };

enum { STYLE_BOLD = 1, STYLE_UNDERLINE = 2, STYLE_STRIKE = 4 };
struct Style { uint8_t f; uint32_t col; };   // col 0 = the label's own

void add_rect(dai_node n, int kind, float x, float y, float w, float h);
void begin_draw();

bool image_texture(const char *path, uint32_t *tex, float *w, float *h);
void expand_vars(dai_node n, const char *src, std::string &out);

uint32_t pack_rgb(const dai_vec3 &v);
int button_state(dai_ui *ui, dai_node id, float x, float y, float w, float h);
uint32_t button_tint(const dai_node_desc &r, int state, uint32_t base);

void parse_rich(const char *src, std::string &plain, std::vector<Style> &out);
void wrap_text(dai_ui *ui, const std::string &text, float maxw, float k,
               std::vector<std::string> &out);

}  // namespace daihud

#endif
