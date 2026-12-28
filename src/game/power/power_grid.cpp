#include "power_grid.hpp"

#include <algorithm>

namespace daipower {
namespace {

const int NO_FEED = -1;
// A battery refills this much slower than it runs out.
const int64_t CHARGE_SLOWNESS = 4;

struct Node {
    int  feed = NO_FEED, depth = 0;
    bool fed = false;       // the feed is really there, without the delay
    bool mains = false;     // what it has and passes on, the delay included
};

bool is_source(const Part &p) { return p.from.empty() && p.supply > 0; }

std::vector<Node> wire(const std::vector<Part> &parts) {
    std::map<std::string, int> named;
    for (int i = (int)parts.size() - 1; i >= 0; --i) named[parts[i].name] = i;   // the first of a name wins
    std::vector<Node> nodes(parts.size());
    for (size_t i = 0; i < parts.size(); ++i) {
        const auto found = named.find(parts[i].from);
        if (!parts[i].from.empty() && found != named.end()) nodes[i].feed = found->second;
    }
    for (size_t i = 0; i < parts.size(); ++i) {
        int at = nodes[i].feed, depth = 0;
        while (at != NO_FEED && depth <= (int)parts.size()) { at = nodes[at].feed; ++depth; }
        nodes[i].depth = depth;
        if (depth > (int)parts.size()) nodes[i].feed = NO_FEED;     // a ring of cables feeds nothing
    }
    return nodes;
}

// Feeds before what hangs on them.
std::vector<int> by_depth(const std::vector<Node> &nodes) {
    std::vector<int> order(nodes.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int)i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return nodes[a].depth < nodes[b].depth; });
    return order;
}

void energise(const std::vector<Part> &parts, const std::vector<int> &order, const Memories &memories,
              std::vector<Node> *nodes) {
    for (int i : order) {
        Node &n = (*nodes)[i];
        const Part &p = parts[i];
        const Memory &m = memories.at(p.id);
        const bool closed = !p.off && !m.tripped;
        n.fed = closed && (is_source(p) || (n.feed != NO_FEED && (*nodes)[n.feed].mains));
        // the delay holds a branch up only when the feed goes, not its own switch
        const bool holding = closed && m.known && !n.fed && m.lost < p.delay;
        n.mains = n.fed || holding;
    }
}

void count_demand(const std::vector<Part> &parts, const std::vector<int> &order, const std::vector<Node> &nodes,
                  Memories *memories) {
    for (size_t i = 0; i < parts.size(); ++i)
        (*memories)[parts[i].id].demand = nodes[i].fed && !parts[i].emergency ? parts[i].load : 0;
    for (auto it = order.rbegin(); it != order.rend(); ++it)
        if (nodes[*it].fed && nodes[*it].feed != NO_FEED)
            (*memories)[parts[nodes[*it].feed].id].demand += (*memories)[parts[*it].id].demand;
}

// Trips one overloaded part, the deepest; false when none is.
bool trip_one(const std::vector<Part> &parts, const std::vector<int> &order, Memories *memories) {
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        const Part &p = parts[*it];
        const float carries = p.fuse > 0 ? p.fuse : p.supply;
        Memory &m = (*memories)[p.id];
        if (carries <= 0 || m.demand <= carries) continue;
        m.tripped = true;
        return true;
    }
    return false;
}

bool supplied(const Part &p, const Node &n, Memory *m) {
    if (n.mains) {
        if (m->drained > 0 && ++m->charging % CHARGE_SLOWNESS == 0) --m->drained;
        return !p.emergency;
    }
    if (p.off || m->tripped || m->drained >= p.battery) return false;
    ++m->drained;
    return true;
}

}  // namespace

std::vector<uint32_t> advance(const std::vector<Part> &parts, Memories *memories) {
    for (const Part &p : parts) (*memories)[p.id];
    std::vector<Node> nodes = wire(parts);
    const std::vector<int> order = by_depth(nodes);
    do {
        energise(parts, order, *memories, &nodes);
        count_demand(parts, order, nodes, memories);
    } while (trip_one(parts, order, memories));

    std::vector<uint32_t> changed;
    for (size_t i = 0; i < parts.size(); ++i) {
        const Part &p = parts[i];
        Memory &m = (*memories)[p.id];
        const bool powered = supplied(p, nodes[i], &m);
        m.lost = nodes[i].fed ? 0 : m.lost + 1;
        if (m.starting > 0) --m.starting;
        if (m.known && powered != m.powered) {
            changed.push_back(p.id);
            m.starting = powered ? p.start : 0;
        }
        m.powered = powered;
        m.known = true;
    }
    return changed;
}

float level(const Memory &memory, uint32_t id, int64_t tick) {
    if (!memory.powered) return 0;
    if (memory.starting <= 0) return 1;
    // a tube catching: short dark gaps, three ticks each, hashed so every run has the same
    uint32_t x = id * 374761393u + (uint32_t)(tick / 3) * 2654435761u;
    x = (x ^ (x >> 13)) * 1274126177u;
    const uint32_t roll = (x ^ (x >> 16)) & 0xFF;
    return roll < 96 ? 0.08f : roll < 144 ? 0.45f : 1.0f;
}

}  // namespace daipower
