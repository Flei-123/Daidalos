#include "ktx2.hpp"

#include <algorithm>
#include <cstring>

namespace gputex {

namespace {

const uint8_t IDENTIFIER[12] = { 0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n' };
const size_t HEADER = 80, LEVEL_ENTRY = 24, LEVEL_ALIGNMENT = 16;
const uint32_t MAX_EDGE = 16384;

/* A channel in the data format descriptor. */
struct Channel { uint16_t offset; uint8_t bits, id; };

struct FormatInfo {
    Format   format;
    bool     srgb;
    uint32_t vk_format;
    uint8_t  colour_model;        /* Khronos Data Format: KHR_DF_MODEL_* */
    uint8_t  block_edge, block_bytes;
    uint32_t largest;             /* the stored value that means 1.0 */
    std::vector<Channel> channels;
};

const uint8_t ALPHA = 15, ALPHA_NOT_SRGB = 15 | 0x10;

const std::vector<FormatInfo> &formats() {
    static const std::vector<FormatInfo> list = {
        { Format::RGBA8, false, 37, 1, 1, 4, 255, { { 0, 8, 0 }, { 8, 8, 1 }, { 16, 8, 2 }, { 24, 8, ALPHA } } },
        { Format::RGBA8, true, 43, 1, 1, 4, 255, { { 0, 8, 0 }, { 8, 8, 1 }, { 16, 8, 2 }, { 24, 8, ALPHA_NOT_SRGB } } },
        { Format::BC5, false, 141, 132, 4, 16, 0xFFFFFFFFu, { { 0, 64, 0 }, { 64, 64, 1 } } },
        { Format::BC7, false, 145, 134, 4, 16, 0xFFFFFFFFu, { { 0, 128, 0 } } },
        { Format::BC7, true, 146, 134, 4, 16, 0xFFFFFFFFu, { { 0, 128, 0 } } },
    };
    return list;
}

class Writer {
public:
    explicit Writer(std::vector<uint8_t> &out) : out_(out) {}
    void u8(uint32_t v) { out_.push_back((uint8_t)v); }
    void u16(uint32_t v) { u8(v); u8(v >> 8); }
    void u32(uint32_t v) { u16(v); u16(v >> 16); }
    void u64(uint64_t v) { u32((uint32_t)v); u32((uint32_t)(v >> 32)); }
    void align(size_t to) { while (out_.size() % to) out_.push_back(0); }

private:
    std::vector<uint8_t> &out_;
};

uint32_t u32_at(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
uint64_t u64_at(const uint8_t *p) { return u32_at(p) | (uint64_t)u32_at(p + 4) << 32; }

size_t descriptor_bytes(const FormatInfo &f) { return 4 + 24 + 16 * f.channels.size(); }

void put_descriptor(Writer &w, const FormatInfo &f) {
    const uint32_t BT709 = 1, LINEAR = 1, SRGB = 2, VERSION = 2;
    w.u32((uint32_t)descriptor_bytes(f));
    w.u32(0);                                        /* the basic descriptor of Khronos itself */
    w.u16(VERSION);
    w.u16((uint32_t)descriptor_bytes(f) - 4);
    w.u8(f.colour_model); w.u8(BT709); w.u8(f.srgb ? SRGB : LINEAR); w.u8(0);
    w.u8(f.block_edge - 1u); w.u8(f.block_edge - 1u); w.u16(0);
    w.u8(f.block_bytes); w.u8(0); w.u16(0); w.u32(0);
    for (const Channel &c : f.channels) {
        w.u16(c.offset); w.u8(c.bits - 1u); w.u8(c.id);
        w.u32(0);                                    /* sample position */
        w.u32(0); w.u32(f.largest);
    }
}

bool refuse(std::string *err, const std::string &why) {
    if (err) *err = "KTX2: " + why;
    return false;
}

} // namespace

bool is_ktx2(const uint8_t *file, size_t size) {
    return size >= sizeof(IDENTIFIER) && !std::memcmp(file, IDENTIFIER, sizeof(IDENTIFIER));
}

std::vector<uint8_t> write_ktx2(const TextureData &texture) {
    const FormatInfo &info = *std::find_if(formats().begin(), formats().end(), [&](const FormatInfo &f) {
        return f.format == texture.format && (f.srgb == texture.srgb || f.format == Format::BC5);
    });
    const size_t count = texture.levels.size(), descriptor = HEADER + LEVEL_ENTRY * count;
    /* the smallest level comes first, so that a stream shows something early */
    std::vector<size_t> offset(count);
    size_t end = descriptor + descriptor_bytes(info);
    for (size_t i = count; i-- > 0; end = offset[i] + texture.levels[i].size)
        offset[i] = (end + LEVEL_ALIGNMENT - 1) / LEVEL_ALIGNMENT * LEVEL_ALIGNMENT;

    std::vector<uint8_t> out(IDENTIFIER, IDENTIFIER + sizeof(IDENTIFIER));
    out.reserve(end);
    Writer w(out);
    w.u32(info.vk_format);
    w.u32(1);                                        /* bytes per word, for swapping */
    w.u32(texture.levels[0].w); w.u32(texture.levels[0].h);
    w.u32(0); w.u32(0); w.u32(1);                    /* depth, layers, faces */
    w.u32((uint32_t)count);
    w.u32(0);                                        /* no supercompression */
    w.u32((uint32_t)descriptor); w.u32((uint32_t)descriptor_bytes(info));
    w.u32(0); w.u32(0); w.u64(0); w.u64(0);          /* no key values, no global data */
    for (size_t i = 0; i < count; ++i) { w.u64(offset[i]); w.u64(texture.levels[i].size); w.u64(texture.levels[i].size); }
    put_descriptor(w, info);
    for (size_t i = count; i-- > 0;) {
        w.align(LEVEL_ALIGNMENT);
        out.insert(out.end(), texture.level(i), texture.level(i) + texture.levels[i].size);
    }
    return out;
}

bool read_ktx2(const uint8_t *file, size_t size, TextureData *out, std::string *err) {
    if (!is_ktx2(file, size) || size < HEADER) return refuse(err, "not a KTX2 file");
    const uint32_t vk_format = u32_at(file + 12), w = u32_at(file + 20), h = u32_at(file + 24);
    const auto info = std::find_if(formats().begin(), formats().end(),
                                   [&](const FormatInfo &f) { return f.vk_format == vk_format; });
    if (u32_at(file + 44)) return refuse(err, "supercompressed (Basis, zstd), store it plain");
    if (info == formats().end())
        return refuse(err, "VkFormat " + std::to_string(vk_format) + ", known are RGBA8, BC5 and BC7");
    if (!w || !h || w > MAX_EDGE || h > MAX_EDGE) return refuse(err, "not a 2D picture");
    if (u32_at(file + 28) > 1 || u32_at(file + 32) > 1 || u32_at(file + 36) != 1)
        return refuse(err, "a volume, an array or a cube map");
    /* 0 asks the reader to make the mips itself */
    const size_t count = std::max(1u, u32_at(file + 40));
    if (count > 15 || size < HEADER + LEVEL_ENTRY * count) return refuse(err, "the level index is cut off");
    *out = TextureData();
    out->format = info->format;
    out->srgb = info->srgb;
    for (size_t i = 0; i < count; ++i) {
        const uint8_t *entry = file + HEADER + LEVEL_ENTRY * i;
        const uint64_t offset = u64_at(entry), length = u64_at(entry + 8);
        out->add_level(std::max(1u, w >> i), std::max(1u, h >> i));
        if (length != out->levels[i].size || offset > size || length > size - offset)
            return refuse(err, "level " + std::to_string(i) + " is cut off");
        std::memcpy(out->level(i), file + offset, (size_t)length);
    }
    return true;
}

} // namespace gputex
