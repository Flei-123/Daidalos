// The 128 bits of one compressed block, least significant bit first.
#ifndef DAI_GPUTEX_BLOCK_BITS_HPP
#define DAI_GPUTEX_BLOCK_BITS_HPP

#include <cstdint>

namespace gputex {

class BlockBits {
public:
    explicit BlockBits(uint8_t *out) : out_(out) { for (int i = 0; i < 16; ++i) out_[i] = 0; }
    void put(uint32_t value, int count) {
        for (int i = 0; i < count; ++i, ++at_) out_[at_ >> 3] |= (uint8_t)(((value >> i) & 1u) << (at_ & 7));
    }

private:
    uint8_t *out_;
    int at_ = 0;
};

} // namespace gputex

#endif
