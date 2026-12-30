// Little-endian bytes. A Reader that ran past its end stays failed and answers
// zeros, so a decoder checks once at the end.
#ifndef DAI_NET_WIRE_HPP
#define DAI_NET_WIRE_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace dainet {

struct Writer {
    std::vector<uint8_t> bytes;

    void raw(uint64_t v, int size) {
        for (int i = 0; i < size; ++i) bytes.push_back((uint8_t)(v >> (8 * i)));
    }
    void u8(uint8_t v) { raw(v, 1); }
    void u32(uint32_t v) { raw(v, 4); }
    void f32(float v) { uint32_t u; std::memcpy(&u, &v, 4); u32(u); }
    void f64(double v) { uint64_t u; std::memcpy(&u, &v, 8); raw(u, 8); }
};

struct Reader {
    const std::vector<uint8_t> &bytes;
    size_t at = 0;
    bool ok = true;

    uint64_t raw(int size) {
        if (!ok || bytes.size() - at < (size_t)size) { ok = false; return 0; }
        uint64_t v = 0;
        for (int i = 0; i < size; ++i) v |= (uint64_t)bytes[at++] << (8 * i);
        return v;
    }
    uint8_t u8() { return (uint8_t)raw(1); }
    uint32_t u32() { return (uint32_t)raw(4); }
    float f32() { const uint32_t u = u32(); float v; std::memcpy(&v, &u, 4); return v; }
    double f64() { const uint64_t u = raw(8); double v; std::memcpy(&v, &u, 8); return v; }
    bool done() const { return ok && at == bytes.size(); }
};

}  // namespace dainet

#endif
