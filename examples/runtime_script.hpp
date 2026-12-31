// A headless run with somebody at the controls: keys held for stretches of frames and the path
// of one node in the log. Native and browser runs print the same lines, so they can be compared.
#ifndef DAI_RUNTIME_SCRIPT_HPP
#define DAI_RUNTIME_SCRIPT_HPP

#include "game.hpp"

#include <cstdio>
#include <string>
#include <vector>

struct KeyHold {
    std::string key;
    int from = 0, to = 0;               // frames, `to` excluded
};

// "<key>:<from>-<to>"
inline bool parse_hold(const char *text, std::vector<KeyHold> *holds) {
    char key[32] = { 0 };
    KeyHold hold;
    if (!text || std::sscanf(text, "%31[^:]:%d-%d", key, &hold.from, &hold.to) != 3) return false;
    hold.key = key;
    holds->push_back(hold);
    return true;
}

inline void apply_holds(const std::vector<KeyHold> &holds, int frame) {
    for (const KeyHold &hold : holds) {
        if (frame == hold.from) daigame::set_key(hold.key.c_str(), true);
        if (frame == hold.to) daigame::set_key(hold.key.c_str(), false);
    }
}

// Null while the node is not there (a menu is still open).
inline const char *trace_line(const std::string &name, int frame, char *out, size_t len) {
    const dai_node node = daigame::node_named(name);
    dai_vec3 at;
    dai_quat turn;
    if (node == DAI_INVALID_NODE || !daigame::live_transform(node, &at, &turn)) return nullptr;
    std::snprintf(out, len, "TRACE %d %.3f %.3f %.3f", frame, (double)at.x, (double)at.y, (double)at.z);
    return out;
}

#endif
