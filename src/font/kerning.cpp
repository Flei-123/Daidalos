// Pair kerning: the "kern" feature of GPOS, else the old kern table.
#include "font_data.hpp"

#include <cstring>

namespace daifont {
namespace {

const int LOOKUP_PAIR = 2, LOOKUP_EXTENSION = 9;
const uint16_t VALUE_X_ADVANCE = 0x0004;

// Position of `gid` in a coverage table, -1 when it is not in it.
int coverage_index(const Reader &r, size_t at, uint32_t gid) {
    const uint16_t format = r.u16(at), count = r.u16(at + 2);
    for (uint16_t i = 0; i < count; ++i) {
        if (format == 1 && r.u16(at + 4 + (size_t)i * 2) == gid) return i;
        const size_t range = at + 4 + (size_t)i * 6;
        if (format == 2 && gid >= r.u16(range) && gid <= r.u16(range + 2))
            return r.u16(range + 4) + (int)(gid - r.u16(range));
    }
    return -1;
}

uint32_t class_of(const Reader &r, size_t at, uint32_t gid) {
    const uint16_t format = r.u16(at);
    if (format == 1) {
        const uint32_t first = r.u16(at + 2), count = r.u16(at + 4);
        return gid >= first && gid < first + count ? r.u16(at + 6 + (size_t)(gid - first) * 2) : 0;
    }
    const uint16_t count = r.u16(at + 2);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t range = at + 4 + (size_t)i * 6;
        if (gid >= r.u16(range) && gid <= r.u16(range + 2)) return r.u16(range + 4);
    }
    return 0;
}

size_t value_size(uint16_t format) {
    size_t n = 0;
    for (; format; format &= (uint16_t)(format - 1)) n += 2;
    return n;
}

int x_advance(const Reader &r, size_t value, uint16_t format) {
    if (!(format & VALUE_X_ADVANCE)) return 0;
    return r.s16(value + value_size((uint16_t)(format & (VALUE_X_ADVANCE - 1))));
}

bool glyph_pair(const Reader &r, size_t at, uint32_t left_index, uint32_t right, int *out) {
    const uint16_t first = r.u16(at + 4), second = r.u16(at + 6);
    const size_t set = at + r.u16(at + 10 + (size_t)left_index * 2);
    const size_t record = 2 + value_size(first) + value_size(second);
    for (uint16_t i = 0, n = r.u16(set); i < n; ++i) {
        const size_t pair = set + 2 + (size_t)i * record;
        if (r.u16(pair) != right) continue;
        *out = x_advance(r, pair + 2, first);
        return true;
    }
    return false;
}

bool class_pair(const Reader &r, size_t at, uint32_t left, uint32_t right, int *out) {
    const uint16_t first = r.u16(at + 4), second = r.u16(at + 6);
    const uint32_t a = class_of(r, at + r.u16(at + 8), left), b = class_of(r, at + r.u16(at + 10), right);
    const uint32_t rows = r.u16(at + 12), columns = r.u16(at + 14);
    if (a >= rows || b >= columns) return false;
    const size_t record = value_size(first) + value_size(second);
    *out = x_advance(r, at + 16 + ((size_t)a * columns + b) * record, first);
    return true;
}

// The first subtable of a lookup that knows the pair decides.
int lookup_pair(const Reader &r, size_t lookup, uint32_t left, uint32_t right) {
    const uint16_t type = r.u16(lookup), count = r.u16(lookup + 4);
    for (uint16_t i = 0; i < count; ++i) {
        size_t at = lookup + r.u16(lookup + 6 + (size_t)i * 2);
        if (type == LOOKUP_EXTENSION) {
            if (r.u16(at + 2) != LOOKUP_PAIR) return 0;
            at += r.u32(at + 4);
        } else if (type != LOOKUP_PAIR) {
            return 0;
        }
        const int covered = coverage_index(r, at + r.u16(at + 2), left);
        if (covered < 0) continue;
        int value = 0;
        if (r.u16(at) == 1 ? glyph_pair(r, at, (uint32_t)covered, right, &value)
                           : class_pair(r, at, left, right, &value))
            return value;
    }
    return 0;
}

// Scripts share their kern lookups, so each one counts once.
std::vector<uint16_t> kern_lookups(const Reader &r, size_t features) {
    std::vector<uint16_t> out;
    for (uint16_t i = 0, n = r.u16(features); i < n; ++i) {
        const size_t record = features + 2 + (size_t)i * 6;
        if (record + 6 > r.size || std::memcmp(r.p + record, "kern", 4)) continue;
        const size_t feature = features + r.u16(record + 4);
        for (uint16_t k = 0, m = r.u16(feature + 2); k < m; ++k) {
            const uint16_t lookup = r.u16(feature + 4 + (size_t)k * 2);
            bool known = false;
            for (uint16_t o : out) known = known || o == lookup;
            if (!known) out.push_back(lookup);
        }
    }
    return out;
}

int old_kern_table(const Reader &r, size_t table, uint32_t left, uint32_t right) {
    if (r.u16(table) != 0 || !r.u16(table + 2) || (r.u16(table + 8) >> 8) != 0) return 0;   // format 0 only
    const size_t pairs = table + 18;
    const uint32_t wanted = left << 16 | right;
    for (uint16_t i = 0, n = r.u16(table + 10); i < n; ++i)
        if (r.u32(pairs + (size_t)i * 6) == wanted) return r.s16(pairs + (size_t)i * 6 + 4);
    return 0;
}

}  // namespace

int pair_adjustment(const dai_font *f, uint32_t left, uint32_t right) {
    const Reader &r = f->r;
    if (!f->gpos) return f->kern ? old_kern_table(r, f->kern, left, right) : 0;
    const size_t features = f->gpos + r.u16(f->gpos + 6), lookups = f->gpos + r.u16(f->gpos + 8);
    int total = 0;
    for (uint16_t index : kern_lookups(r, features))
        total += lookup_pair(r, lookups + r.u16(lookups + 2 + (size_t)index * 2), left, right);
    return total;
}

}  // namespace daifont
