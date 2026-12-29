#include "dai_zip.hpp"

#include "dai_crc32.hpp"
#include "dai_png.hpp"

#include <algorithm>
#include <cstring>

namespace daizip {

namespace {

const size_t LOCAL_HEADER = 30, CENTRAL_HEADER = 46, END_RECORD = 22, MAX_COMMENT = 65535;
const uint32_t STORED = 0, DEFLATED = 8;

void put16(std::string &s, uint32_t v) { s += (char)(v & 0xFF); s += (char)((v >> 8) & 0xFF); }
void put32(std::string &s, uint32_t v) { put16(s, v & 0xFFFF); put16(s, (v >> 16) & 0xFFFF); }
uint32_t get16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
uint32_t get32(const uint8_t *p) { return get16(p) | get16(p + 2) << 16; }

bool fail(std::string *why, const std::string &what) {
    if (why) *why = what;
    return false;
}

const uint8_t *find_end_record(const uint8_t *file, size_t size) {
    if (size < END_RECORD) return nullptr;
    const size_t last = size - END_RECORD, first = last - std::min(last, MAX_COMMENT);
    for (size_t at = last + 1; at-- > first;)
        if (std::memcmp(file + at, "PK\5\6", 4) == 0) return file + at;
    return nullptr;
}

/* `at` is the entry's place in the central directory, already inside the file. */
bool read_entry(const uint8_t *file, size_t size, const uint8_t *at, Entry *entry, std::string *why) {
    const uint32_t method = get16(at + 10), crc = get32(at + 16), length = get32(at + 24);
    const size_t local = get32(at + 42), packed = get32(at + 20);
    if (method != STORED && method != DEFLATED) return true;
    if (local + LOCAL_HEADER > size || std::memcmp(file + local, "PK\3\4", 4) != 0) return fail(why, "damaged archive");
    const size_t data = local + LOCAL_HEADER + get16(file + local + 26) + get16(file + local + 28);
    if (data > size || packed > size - data || (method == STORED && length != packed))
        return fail(why, entry->name + " is cut off");
    entry->size = length;
    entry->crc = crc;
    if (method == DEFLATED) {
        entry->packed = file + data;
        entry->packed_size = packed;
        return true;
    }
    entry->data = file + data;
    if (dai_crc32(entry->data, entry->size) != crc) return fail(why, entry->name + " is damaged");
    return true;
}

} // namespace

std::string build(const std::vector<Member> &members) {
    std::string out, central;
    for (const Member &m : members) {
        const uint32_t crc = dai_crc32((const uint8_t *)m.data.data(), m.data.size()), offset = (uint32_t)out.size();
        out += "PK\3\4";
        put16(out, 20); put16(out, 0); put16(out, 0);        // version, flags, stored
        put16(out, 0);  put16(out, 0x21);                    // 1980-01-01: a clock would change the bytes
        put32(out, crc); put32(out, (uint32_t)m.data.size());
        put32(out, (uint32_t)m.data.size());
        put16(out, (uint32_t)m.name.size()); put16(out, 0);
        out += m.name;
        out += m.data;

        central += "PK\1\2";
        put16(central, 20); put16(central, 20); put16(central, 0); put16(central, 0);
        put16(central, 0);  put16(central, 0x21);
        put32(central, crc); put32(central, (uint32_t)m.data.size());
        put32(central, (uint32_t)m.data.size());
        put16(central, (uint32_t)m.name.size());
        put16(central, 0); put16(central, 0); put16(central, 0); put16(central, 0);
        put32(central, 0); put32(central, offset);
        central += m.name;
    }
    const uint32_t directory = (uint32_t)out.size();
    out += central;
    out += "PK\5\6";
    put16(out, 0); put16(out, 0);
    put16(out, (uint32_t)members.size()); put16(out, (uint32_t)members.size());
    put32(out, (uint32_t)central.size()); put32(out, directory);
    put16(out, 0);
    return out;
}

bool read(const uint8_t *file, size_t size, std::vector<Entry> *out, std::string *why) {
    out->clear();
    const uint8_t *end = find_end_record(file, size);
    if (!end) return fail(why, "not a zip archive");
    size_t at = get32(end + 16);
    for (uint32_t left = get16(end + 10); left; --left) {
        if (at + CENTRAL_HEADER > size || std::memcmp(file + at, "PK\1\2", 4) != 0) return fail(why, "damaged archive");
        const size_t name = get16(file + at + 28), extra = get16(file + at + 30), comment = get16(file + at + 32);
        if (at + CENTRAL_HEADER + name > size) return fail(why, "damaged archive");
        Entry entry{ std::string((const char *)file + at + CENTRAL_HEADER, name), nullptr, 0 };
        if (!read_entry(file, size, file + at, &entry, why)) return false;
        out->push_back(entry);
        at += CENTRAL_HEADER + name + extra + comment;
    }
    return true;
}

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
