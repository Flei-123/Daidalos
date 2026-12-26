# src/font

Reading font files for `src/dai_font.cpp` (API: `include/dai_font.h`), used by
the UI, the HUD and the titles of films, and for the letters of models
(`src/modelling/shape_text.cpp`, by `contours_of`).

| File | |
|---|---|
| `font_data.hpp`, `reader.hpp` | what the parts share |
| `cmap.cpp` | codepoint to glyph |
| `glyf.cpp` | TrueType outlines (quadratic) |
| `cff.cpp` | OpenType outlines (CFF, cubic) |
| `kerning.cpp` | pair kerning (GPOS, `kern`) |
| `raster.cpp` | outlines to coverage |

Test: `tests/test_font.cpp`.
