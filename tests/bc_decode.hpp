// Reads back the block modes src/gputex writes, straight from the format's
// specification and with nothing shared with the encoder.
#ifndef DAI_TESTS_BC_DECODE_HPP
#define DAI_TESTS_BC_DECODE_HPP

#include <cstdint>

namespace bcdecode {

class Bits {
public:
    explicit Bits(const uint8_t *in) : in_(in) {}
    int take(int count) {
        int v = 0;
        for (int i = 0; i < count; ++i, ++at_) v |= (in_[at_ / 8] >> (at_ % 8) & 1) << i;
        return v;
    }

private:
    const uint8_t *in_;
    int at_ = 0;
};

// Pixel (x, y) of the partitions the tests need: which half it is in.
inline int second_half(int partition, int x, int y) {
    switch (partition) {
        case 0: return x >= 2;           // left and right
        case 13: return y >= 2;          // above and below
        default: return -1;
    }
}

inline int mixed(int a, int b, int index, int count) {
    static const int W8[8] = { 0, 9, 18, 27, 37, 46, 55, 64 };
    static const int W16[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };
    const int w = count == 8 ? W8[index] : W16[index];
    return ((64 - w) * a + w * b + 32) >> 6;
}

inline int bc7_mode(const uint8_t *block) {
    int mode = 0;
    while (mode < 8 && !(block[0] >> mode & 1)) ++mode;
    return mode;
}

// 16 RGBA pixels; false for a mode or partition this reader does not know.
inline bool bc7(const uint8_t *block, uint8_t *rgba) {
    Bits bits(block);
    const int mode = bc7_mode(block);
    bits.take(mode + 1);
    if (mode == 6) {
        int end[4][2], p[2];
        for (auto &c : end) for (int &e : c) e = bits.take(7);
        for (int &v : p) v = bits.take(1);
        for (int i = 0; i < 16; ++i) {
            const int index = bits.take(i ? 4 : 3);
            for (int c = 0; c < 4; ++c)
                rgba[i * 4 + c] = (uint8_t)mixed(end[c][0] << 1 | p[0], end[c][1] << 1 | p[1], index, 16);
        }
        return true;
    }
    if (mode != 1) return false;
    const int partition = bits.take(6);
    if (second_half(partition, 0, 0) < 0) return false;
    int end[3][4], p[2];
    for (auto &c : end) for (int &e : c) e = bits.take(6);
    for (int &v : p) v = bits.take(1);
    for (int i = 0; i < 16; ++i) {
        const int half = second_half(partition, i % 4, i / 4);
        const int index = bits.take(i == 0 || i == 15 ? 2 : 3);
        for (int c = 0; c < 3; ++c) {
            int v[2];
            for (int e = 0; e < 2; ++e) {
                const int seven = end[c][half * 2 + e] << 1 | p[half];
                v[e] = seven << 1 | seven >> 6;
            }
            rgba[i * 4 + c] = (uint8_t)mixed(v[0], v[1], index, 8);
        }
        rgba[i * 4 + 3] = 255;
    }
    return true;
}

// One channel of BC5: 16 values.
inline void bc4(const uint8_t *block, uint8_t *out) {
    const int a = block[0], b = block[1];
    Bits bits(block + 2);
    for (int i = 0; i < 16; ++i) {
        const int k = bits.take(3);
        if (k < 2) { out[i] = (uint8_t)(k ? b : a); continue; }
        if (a > b) out[i] = (uint8_t)(((8 - k) * a + (k - 1) * b + 3) / 7);
        else out[i] = (uint8_t)(k == 6 ? 0 : k == 7 ? 255 : ((6 - k) * a + (k - 1) * b + 2) / 5);
    }
}

} // namespace bcdecode

#endif
