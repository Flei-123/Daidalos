// The "draw" element: a list of shapes of its own, for a minimap or a gauge.
#ifndef DAI_UIKIT_PAINT_OPS_HPP
#define DAI_UIKIT_PAINT_OPS_HPP

#include "box.hpp"
#include "painter.hpp"

namespace daiui {

// Ops are relative to `area`; colours are "#rrggbb[aa]" or numbers 0xAABBGGRR.
void draw_ops(Painter &painter, FontBook &fonts, const Host &host, float scale, const Box &box, const Rect &area,
              float alpha);

}  // namespace daiui

#endif
