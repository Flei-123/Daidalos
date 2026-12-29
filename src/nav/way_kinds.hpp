// The kinds of special ways (ladder, vent ...). One row per kind: the scene, the
// search and the walker all read this table.
#pragma once

#include <cstdint>
#include <cstring>

namespace dainav {

struct WayKind {
    const char *name;
    float cost;             // of one metre, in metres of walking
    float speed;            // metres a second; 0 = the walker's own pace
    float arc;              // share of the length the way bulges upwards
    const char *posture;    // what the body does meanwhile
};

// Order is the bit of the kind in an agent's mask: append, never reorder.
inline constexpr WayKind kWayKinds[] = {
    { "stairs", 0.8f, 0.0f, 0.0f, "walk" },
    { "ladder", 2.0f, 1.2f, 0.0f, "climb" },
    { "vent",   1.4f, 1.0f, 0.0f, "crawl" },
    { "jump",   1.3f, 4.0f, 0.3f, "jump" },
    { "ledge",  2.2f, 1.0f, 0.0f, "mantle" },
    { "lift",   2.5f, 0.0f, 0.0f, "ride" },
};
inline constexpr int kWayKindCount = (int)(sizeof(kWayKinds) / sizeof(kWayKinds[0]));
inline constexpr uint32_t kAllWays = (1u << kWayKindCount) - 1;

inline int way_kind(const char *name) {
    for (int i = 0; i < kWayKindCount; ++i)
        if (!std::strcmp(kWayKinds[i].name, name)) return i;
    return -1;
}

}  // namespace dainav
