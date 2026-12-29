// The .dmc format: "DMC1", counts, joint ids, then contacts, hips and rotations
// quantised to 16 bits.
#include "joints.hpp"
#include "store.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace daimotion {

namespace {

const double kHipsUnit = 4096, kQuatUnit = 32767;
const size_t kHeader = 20;

void put16(std::vector<uint8_t> &out, double v) {
    const int n = static_cast<int>(std::floor(std::max(-32767.0, std::min(32767.0, v)) + 0.5));
    out.push_back(static_cast<uint8_t>(n & 0xff));
    out.push_back(static_cast<uint8_t>((n >> 8) & 0xff));
}

double get16(const uint8_t *p) { return static_cast<int16_t>(p[0] | (p[1] << 8)); }

void put_float(std::vector<uint8_t> &out, float v) {
    uint8_t b[4];
    std::memcpy(b, &v, 4);
    out.insert(out.end(), b, b + 4);
}

std::vector<uint8_t> encode(const Motion &m) {
    std::vector<uint8_t> out = { 'D', 'M', 'C', '1' };
    put16(out, static_cast<double>(m.frames()));
    put16(out, static_cast<double>(m.joints.size()));
    put16(out, m.loop ? 1 : 0);
    put16(out, 0);
    put_float(out, static_cast<float>(m.vx));
    put_float(out, static_cast<float>(m.vz));
    for (int j : m.joints) out.push_back(static_cast<uint8_t>(j));
    out.insert(out.end(), m.contacts.begin(), m.contacts.end());
    for (const V3 &h : m.hips) {
        put16(out, h.x * kHipsUnit);
        put16(out, h.y * kHipsUnit);
        put16(out, h.z * kHipsUnit);
    }
    for (Quat q : m.rot) {
        /* w is left out: q and -q are the same turn, so it can be kept positive. */
        const double sign = q.w < 0 ? -1 : 1;
        put16(out, sign * q.x * kQuatUnit);
        put16(out, sign * q.y * kQuatUnit);
        put16(out, sign * q.z * kQuatUnit);
    }
    return out;
}

bool decode(const std::vector<uint8_t> &in, Motion &m) {
    if (in.size() < kHeader || std::memcmp(in.data(), "DMC1", 4)) return false;
    const int frames = static_cast<int>(get16(&in[4])), joints = static_cast<int>(get16(&in[6]));
    if (frames < 2 || joints < 1 || joints > static_cast<int>(house_joints().size())) return false;
    const size_t need = kHeader + joints + static_cast<size_t>(frames) * (1 + 6 + 6 * joints);
    if (in.size() < need) return false;
    m.loop = get16(&in[8]) != 0;
    float vx, vz;
    std::memcpy(&vx, &in[12], 4);
    std::memcpy(&vz, &in[16], 4);
    m.vx = vx;
    m.vz = vz;
    const uint8_t *p = in.data() + kHeader;
    for (int i = 0; i < joints; ++i, ++p) {
        if (*p >= house_joints().size()) return false;
        m.joints.push_back(*p);
    }
    m.contacts.assign(p, p + frames);
    p += frames;
    for (int i = 0; i < frames; ++i, p += 6)
        m.hips.push_back(v3(get16(p) / kHipsUnit, get16(p + 2) / kHipsUnit, get16(p + 4) / kHipsUnit));
    for (int i = 0; i < frames * joints; ++i, p += 6) {
        const double x = get16(p) / kQuatUnit, y = get16(p + 2) / kQuatUnit, z = get16(p + 4) / kQuatUnit;
        m.rot.push_back(normalised({ x, y, z, std::sqrt(std::max(0.0, 1 - x * x - y * y - z * z)) }));
    }
    return true;
}

} // namespace

bool save_motion(const std::string &path, const Motion &m, std::string *err) {
    if (m.frames() < 2 || m.frames() > 32767) { *err = m.name + ": between 2 and 32767 frames"; return false; }
    const std::vector<uint8_t> bytes = encode(m);
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) { *err = "cannot write " + path; return false; }
    const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (std::fclose(f) != 0 || !ok) { *err = "cannot write " + path; return false; }
    return true;
}

bool load_motion(const std::string &path, Motion &out, std::string *err) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) { *err = "cannot read " + path; return false; }
    std::vector<uint8_t> bytes;
    uint8_t chunk[1 << 14];
    for (size_t n; (n = std::fread(chunk, 1, sizeof(chunk), f)) > 0;) bytes.insert(bytes.end(), chunk, chunk + n);
    std::fclose(f);
    out = Motion();
    if (!decode(bytes, out)) { *err = path + " is not a motion file"; return false; }
    return true;
}

} // namespace daimotion
