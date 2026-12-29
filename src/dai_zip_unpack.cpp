// Apart from dai_zip.cpp: only this needs the inflater, so a program that writes
// archives and reads its own back links without it.
#include "dai_zip.hpp"

#include "dai_crc32.hpp"
#include "dai_png.hpp"

namespace daizip {

namespace {

bool fail(std::string *why, const std::string &what) {
    if (why) *why = what;
    return false;
}

} // namespace

bool unpack(const Entry &entry, size_t limit, std::vector<uint8_t> *out, std::string *why) {
    out->clear();
    if (entry.size > limit) return fail(why, entry.name + " is too large");
    if (entry.data) { out->assign(entry.data, entry.data + entry.size); return true; }
    if (!entry.packed) return fail(why, entry.name + " is packed in a way that is not read here");
    out->reserve(entry.size);
    if (!daiimg::inflate_raw(entry.packed, entry.packed_size, *out, entry.size) || out->size() != entry.size ||
        dai_crc32(out->data(), out->size()) != entry.crc)
        return fail(why, entry.name + " is damaged");
    return true;
}

} // namespace daizip
