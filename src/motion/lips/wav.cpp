#include "lips.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace daimotion {
namespace lips {

namespace {

const size_t kMostBytes = 64u << 20;   /* about ten minutes of CD stereo */
const int kPcm = 1, kFloat = 3, kExtensible = 0xFFFE;

uint32_t le(const uint8_t *p, int bytes) {
    uint32_t v = 0;
    for (int i = 0; i < bytes; ++i) v |= static_cast<uint32_t>(p[i]) << (8 * i);
    return v;
}

float sample_at(const uint8_t *p, int format, int bits) {
    if (format == kFloat && bits == 32) {
        float f;
        std::memcpy(&f, p, 4);
        return f;
    }
    if (bits == 16) return static_cast<int16_t>(le(p, 2)) / 32768.0f;
    if (bits == 24) return static_cast<int32_t>(le(p, 3) << 8) / 2147483648.0f;
    if (bits == 32) return static_cast<int32_t>(le(p, 4)) / 2147483648.0f;
    return (p[0] - 128) / 128.0f;
}

bool load(const std::string &path, std::vector<uint8_t> &out) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t chunk[1 << 14];
    for (size_t n; out.size() < kMostBytes && (n = std::fread(chunk, 1, sizeof(chunk), f)) > 0;)
        out.insert(out.end(), chunk, chunk + n);
    std::fclose(f);
    return true;
}

} // namespace

bool read_wav(const std::string &path, Sound &out, std::string *err) {
    std::vector<uint8_t> b;
    if (!load(path, b)) { *err = "cannot read " + path; return false; }
    int format = 0, channels = 0, bits = 0;
    out = Sound();
    for (size_t at = 12; b.size() >= 12 && !std::memcmp(b.data(), "RIFF", 4) && at + 8 <= b.size();) {
        const size_t size = le(&b[at + 4], 4), room = b.size() - at - 8, have = size < room ? size : room;
        const uint8_t *data = b.data() + at + 8;
        if (!std::memcmp(&b[at], "fmt ", 4) && have >= 16) {
            format = static_cast<int>(le(data, 2));
            channels = static_cast<int>(le(data + 2, 2));
            out.rate = static_cast<int>(le(data + 4, 4));
            bits = static_cast<int>(le(data + 14, 2));
            if (format == kExtensible && have >= 26) format = static_cast<int>(le(data + 24, 2));
        }
        const bool known = (format == kPcm || format == kFloat) && channels > 0 &&
                           (bits == 8 || bits == 16 || bits == 24 || bits == 32);
        if (!std::memcmp(&b[at], "data", 4) && known) {
            const size_t step = static_cast<size_t>(channels) * bits / 8;
            for (size_t i = 0; i + step <= have; i += step) {
                float sum = 0;
                for (int c = 0; c < channels; ++c) sum += sample_at(data + i + c * bits / 8, format, bits);
                out.samples.push_back(sum / channels);
            }
        }
        at += 8 + size + (size & 1);
    }
    if (out.samples.empty() || out.rate < 4000) { *err = path + " is not a PCM or float .wav"; return false; }
    return true;
}

} // namespace lips
} // namespace daimotion
