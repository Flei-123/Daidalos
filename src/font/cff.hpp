// OpenType outlines (the "CFF " table): Type 2 charstrings with cubic curves.
#ifndef DAI_FONT_CFF_HPP
#define DAI_FONT_CFF_HPP

#include "outline.hpp"
#include "reader.hpp"

#include <vector>

namespace daifont {

// A CFF INDEX: `count` byte strings one behind the other.
struct CffIndex {
    size_t offsets = 0, data = 0;       // of the offset array / one before the first byte
    uint32_t count = 0;
    uint8_t offset_size = 0;
    size_t end = 0;                     // first byte behind the INDEX
};

struct CffTable {
    CffIndex charstrings, global_subrs;
    std::vector<CffIndex> local_subrs;  // one per font DICT; CID fonts have several
    size_t fd_select = 0;               // which DICT a glyph uses, 0 = the only one
};

bool cff_open(const Reader &r, size_t table, CffTable *out);
// One glyph in font units; an unknown glyph has no contours.
bool cff_contours(const Reader &r, const CffTable &cff, uint32_t gid, std::vector<Contour> &out);

}  // namespace daifont

#endif
