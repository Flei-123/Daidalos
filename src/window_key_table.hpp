// Which keys of a window are held, indexed by engine key code (dai_key).
#ifndef DAI_WINDOW_KEY_TABLE_HPP
#define DAI_WINDOW_KEY_TABLE_HPP

#include <cstdint>

struct KeyTable {
    // Folds the 0xFFxx function keys and ASCII into one byte without collisions among the named keys.
    static uint32_t slot(uint32_t keysym) { return (keysym ^ (keysym >> 8)) & 0xFF; }

    bool held[256] = {};

    void set(uint32_t keysym, bool down) { if (keysym) held[slot(keysym)] = down; }
    bool down(uint32_t keysym) const { return held[slot(keysym)]; }
    void clear() { for (bool &k : held) k = false; }
};

#endif
