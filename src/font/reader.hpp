// Big endian numbers out of a font file; reading past the end gives 0.
#ifndef DAI_FONT_READER_HPP
#define DAI_FONT_READER_HPP

#include <cstddef>
#include <cstdint>

namespace daifont {

struct Reader {
    const uint8_t *p = nullptr;
    size_t size = 0;
    bool ok = true;

    uint8_t  u8(size_t off) const { return off < size ? p[off] : 0; }
    uint16_t u16(size_t off) const { return off + 1 < size ? (uint16_t)((p[off] << 8) | p[off + 1]) : 0; }
    int16_t  s16(size_t off) const { return (int16_t)u16(off); }
    uint32_t u32(size_t off) const {
        return off + 3 < size ? ((uint32_t)p[off] << 24) | ((uint32_t)p[off+1] << 16) |
                                ((uint32_t)p[off+2] << 8) | p[off+3] : 0;
    }
};

}  // namespace daifont

#endif
