// The .light file: a short header, then one zlib stream with everything in it.
#include "baked_light.hpp"

#include "../dai_deflate.hpp"
#include "../dai_png.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "dai_baked_light.h"

namespace dailight {

namespace {

const char     MAGIC[8] = { 'D', 'A', 'I', 'L', 'I', 'G', 'H', 'T' };
const uint32_t WITHOUT_GROUPS = 1;          // what a scene without lamp groups gets
const uint32_t WITH_GROUPS = 2;             // the same, then the groups

struct Header {
    char     magic[8];
    uint32_t version, reserved;
    uint64_t key;
    uint64_t unpacked;
};

/* The same walk writes and reads, so the two cannot disagree about the order. */
class Writer {
public:
    std::vector<uint8_t> bytes;

    template <class T> void value(T &v) {
        const uint8_t *p = reinterpret_cast<const uint8_t *>(&v);
        bytes.insert(bytes.end(), p, p + sizeof(T));
    }
    template <class T> void list(std::vector<T> &v) {
        uint32_t count = (uint32_t)v.size();
        value(count);
        const uint8_t *p = reinterpret_cast<const uint8_t *>(v.data());
        bytes.insert(bytes.end(), p, p + v.size() * sizeof(T));
    }
    template <class T, class Each> void items(std::vector<T> &v, const Each &each) {
        uint32_t count = (uint32_t)v.size();
        value(count);
        for (T &item : v) each(item);
    }
    bool ok() const { return true; }
};

class Reader {
public:
    explicit Reader(const std::vector<uint8_t> &bytes) : bytes_(bytes) {}

    template <class T> void value(T &v) {
        if (!has(sizeof(T))) return;
        std::memcpy(&v, bytes_.data() + at_, sizeof(T));
        at_ += sizeof(T);
    }
    template <class T> void list(std::vector<T> &v) {
        uint32_t count = 0;
        value(count);
        if (!ok_ || !has((size_t)count * sizeof(T))) return;
        v.resize(count);
        if (count) std::memcpy(v.data(), bytes_.data() + at_, count * sizeof(T));
        at_ += count * sizeof(T);
    }
    template <class T, class Each> void items(std::vector<T> &v, const Each &each) {
        uint32_t count = 0;
        value(count);
        v.clear();
        for (uint32_t i = 0; i < count && ok_; ++i) {
            v.emplace_back();
            each(v.back());
        }
    }
    bool ok() const { return ok_; }

private:
    bool has(size_t size) {
        if (size > bytes_.size() - at_) ok_ = false;
        return ok_;
    }
    const std::vector<uint8_t> &bytes_;
    size_t at_ = 0;
    bool   ok_ = true;
};

template <class Stream> void walk(Stream &s, BakedLight &light) {
    s.value(light.settings);
    s.value(light.page_size);
    s.value(light.pages);
    s.list(light.irradiance);
    s.list(light.direction);
    s.items(light.meshes, [&](ChartedMesh &m) {
        s.items(m.levels, [&](ChartedMesh::Level &l) {
            s.list(l.source);
            s.list(l.uv);
            s.list(l.idx);
        });
    });
    s.list(light.parts);
    s.value(light.probes.count);
    s.value(light.probes.origin);
    s.value(light.probes.spacing);
    s.list(light.probes.values);
}

template <class Stream> void walk_groups(Stream &s, BakedLight &light) {
    s.items(light.groups, [&](LightGroup &g) {
        std::vector<char> name(g.name.begin(), g.name.end());
        s.list(name);
        g.name.assign(name.begin(), name.end());
        s.value(g.power);
        s.list(g.irradiance);
        s.list(g.probes);
    });
}

/* A file is untrusted: every index has to land inside what came with it. */
bool consistent(const BakedLight &l) {
    const size_t texels = (size_t)l.page_size * l.page_size * l.pages;
    if (l.irradiance.size() != texels || l.direction.size() != texels * 4) return false;
    if (l.probes.values.size() != l.probes.size() * 12) return false;
    if (l.groups.size() > DAI_LIGHT_GROUPS) return false;
    for (const LightGroup &g : l.groups)
        if (g.irradiance.size() != texels || g.probes.size() != l.probes.values.size()) return false;
    for (const ChartedMesh &m : l.meshes)
        for (const ChartedMesh::Level &level : m.levels) {
            if (level.uv.size() != level.source.size() * 2 || level.idx.size() % 3) return false;
            for (uint32_t i : level.idx) if (i >= level.source.size()) return false;
        }
    return std::all_of(l.parts.begin(), l.parts.end(), [&](const LitPart &p) {
        return p.mesh < l.meshes.size() && p.page < l.pages;
    });
}

} // namespace

uint32_t pack_rgb9e5(const float rgb[3]) {
    const float LARGEST = 65408.0f;         /* 511/512 * 2^16 */
    float c[3];
    for (int i = 0; i < 3; ++i) c[i] = rgb[i] > 0.0f ? std::min(rgb[i], LARGEST) : 0.0f;
    const float top = std::max({ c[0], c[1], c[2] });
    int exponent = 0;
    std::frexp(top, &exponent);             /* top = m * 2^exponent, m in 0.5..1 */
    exponent = std::max(exponent, -15);
    auto mantissa = [&](float v) { return (uint32_t)std::floor(std::ldexp(v, 9 - exponent) + 0.5f); };
    if (mantissa(top) == 512) ++exponent;   /* rounding carried over */
    return mantissa(c[0]) | mantissa(c[1]) << 9 | mantissa(c[2]) << 18 | (uint32_t)(exponent + 15) << 27;
}

void unpack_rgb9e5(uint32_t packed, float rgb[3]) {
    const int exponent = (int)(packed >> 27) - 15 - 9;
    for (int i = 0; i < 3; ++i) rgb[i] = std::ldexp((float)(packed >> (9 * i) & 511), exponent);
}

std::vector<uint8_t> write_light(const BakedLight &light) {
    BakedLight copy = light;                /* the walk is shared with reading, which writes */
    Writer body;
    walk(body, copy);
    if (!copy.groups.empty()) walk_groups(body, copy);
    const std::vector<uint8_t> packed = daiimg::zlib_compress(body.bytes.data(), body.bytes.size());
    Header h{};
    std::memcpy(h.magic, MAGIC, sizeof(MAGIC));
    h.version = light.groups.empty() ? WITHOUT_GROUPS : WITH_GROUPS;
    h.key = light.key;
    h.unpacked = body.bytes.size();
    std::vector<uint8_t> out(sizeof(Header) + packed.size());
    std::memcpy(out.data(), &h, sizeof(h));
    std::memcpy(out.data() + sizeof(h), packed.data(), packed.size());
    return out;
}

bool read_light(const uint8_t *data, size_t size, BakedLight *out, std::string *error) {
    Header h{};
    auto fail = [&](const char *why) { if (error) *error = why; return false; };
    if (size < sizeof(h) || std::memcmp(data, MAGIC, sizeof(MAGIC))) return fail("not a light file");
    std::memcpy(&h, data, sizeof(h));
    if (h.version != WITHOUT_GROUPS && h.version != WITH_GROUPS) return fail("made by another version, bake again");
    std::vector<uint8_t> body;
    if (!daiimg::inflate_zlib(data + sizeof(h), size - sizeof(h), body) || body.size() != h.unpacked)
        return fail("damaged");
    *out = BakedLight();
    Reader reader(body);
    walk(reader, *out);
    if (h.version == WITH_GROUPS) walk_groups(reader, *out);
    out->key = h.key;
    if (!reader.ok() || !consistent(*out)) return fail("damaged");
    return true;
}

std::string light_path(const std::string &scene_path) {
    const size_t dot = scene_path.find_last_of('.'), slash = scene_path.find_last_of('/');
    const bool has_extension = dot != std::string::npos && (slash == std::string::npos || dot > slash);
    return (has_extension ? scene_path.substr(0, dot) : scene_path) + ".light";
}

} // namespace dailight
