# src/film/title

The titles of a film (`say`, `style`; format in docs/FILM.md). Painted on the
CPU onto the finished picture, so they are sharp at any size and untouched by
grade and motion blur. Callers: `src/film/projector.cpp` (pictures, contact
sheet) and `src/film/check_titles.cpp` (`film.check`).

| File | |
|---|---|
| `title.hpp` | a title as data |
| `parse_title.cpp` | the two statements; a new option goes into the `OPTIONS` table |
| `font_cache.cpp` | fonts at the sizes and letters needed (`include/dai_font.h`) |
| `layout.cpp` | where letters stand at one moment |
| `motion.cpp` | how words arrive and leave |
| `mask.cpp` | coverage: stamping glyphs, blur, compositing |
| `paint.cpp` | ground, shadows and letters of one title |

Everything is a function of the title's local time, so jumping to a moment and
playing up to it give the same picture.

Test: `tests/test_titles.cpp`.
