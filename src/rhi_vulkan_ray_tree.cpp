#include "rhi_vulkan_ray_tree.hpp"

#include <algorithm>
#include <cstring>
#include <numeric>

namespace dairays {

void Box::add(const float p[3]) {
    for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], p[a]); hi[a] = std::max(hi[a], p[a]); }
}

void Box::add(const Box &b) {
    for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], b.lo[a]); hi[a] = std::max(hi[a], b.hi[a]); }
}

float Box::half_area() const {
    const float x = hi[0] - lo[0], y = hi[1] - lo[1], z = hi[2] - lo[2];
    return x < 0 ? 0 : x * y + y * z + z * x;
}

namespace {

const uint32_t BINS = 16;

// Whether the items could still be halved down to single ones after one more free cut.
bool room_below(uint32_t depth, uint32_t count) {
    uint32_t levels = 1;
    while (count > 1) { count = (count + 1) / 2; ++levels; }
    return depth + levels < DEEPEST;
}

struct Bin { Box box; uint32_t count = 0; };
struct Split { int axis = -1; uint32_t bin = 0; float cost = 0; };

struct Builder {
    const std::vector<Box> &items;
    const uint32_t leaf_size;
    Tree tree;

    float centre(uint32_t item, int axis) const { return items[item].lo[axis] + items[item].hi[axis]; }

    uint32_t bin_of(uint32_t item, int axis, const Box &centres) const {
        const float size = centres.hi[axis] - centres.lo[axis];
        return std::min(BINS - 1, (uint32_t)((centre(item, axis) - centres.lo[axis]) / size * BINS));
    }

    // Where cutting makes a ray that enters the box test the fewest items (surface area heuristic).
    Split best_split(uint32_t begin, uint32_t end, const Box &centres) const {
        Split best;
        for (int axis = 0; axis < 3; ++axis) {
            if (!(centres.hi[axis] > centres.lo[axis])) continue;
            Bin bins[BINS];
            for (uint32_t i = begin; i < end; ++i) {
                Bin &b = bins[bin_of(tree.order[i], axis, centres)];
                b.box.add(items[tree.order[i]]);
                ++b.count;
            }
            float right_cost[BINS] = {};
            Box right;
            for (uint32_t b = BINS - 1, n = 0; b > 0; --b) {
                right.add(bins[b].box);
                n += bins[b].count;
                right_cost[b] = right.half_area() * n;
            }
            Box left;
            for (uint32_t b = 0, n = 0; b + 1 < BINS; ++b) {
                left.add(bins[b].box);
                n += bins[b].count;
                if (!n || n == end - begin) continue;
                const float cost = left.half_area() * n + right_cost[b + 1];
                if (best.axis < 0 || cost < best.cost) best = { axis, b, cost };
            }
        }
        return best;
    }

    uint32_t halve(uint32_t begin, uint32_t end, const Box &centres) {
        int axis = 0;
        for (int a = 1; a < 3; ++a)
            if (centres.hi[a] - centres.lo[a] > centres.hi[axis] - centres.lo[axis]) axis = a;
        const uint32_t mid = (begin + end) / 2;
        std::nth_element(tree.order.begin() + begin, tree.order.begin() + mid, tree.order.begin() + end,
                         [&](uint32_t a, uint32_t b) {
                             const float x = centre(a, axis), y = centre(b, axis);
                             return x != y ? x < y : a < b;
                         });
        return mid;
    }

    void fill(uint32_t node, uint32_t begin, uint32_t end, uint32_t depth) {
        Box box, centres;
        for (uint32_t i = begin; i < end; ++i) {
            const uint32_t item = tree.order[i];
            box.add(items[item]);
            const float c[3] = { centre(item, 0), centre(item, 1), centre(item, 2) };
            centres.add(c);
        }
        Node &n = tree.nodes[node];
        std::memcpy(n.lo, box.lo, sizeof(n.lo));
        std::memcpy(n.hi, box.hi, sizeof(n.hi));
        n.first = begin;
        n.count = end - begin;
        if (end - begin <= leaf_size) return;
        const Split split = room_below(depth, end - begin) ? best_split(begin, end, centres) : Split{};
        uint32_t mid;
        if (split.axis < 0) mid = halve(begin, end, centres);
        else mid = (uint32_t)(std::partition(tree.order.begin() + begin, tree.order.begin() + end, [&](uint32_t item) {
                       return bin_of(item, split.axis, centres) <= split.bin;
                   }) - tree.order.begin());
        const uint32_t left = (uint32_t)tree.nodes.size();
        n.first = left;
        n.count = 0;
        tree.nodes.resize(left + 2);        // `n` is gone from here on
        fill(left, begin, mid, depth + 1);
        fill(left + 1, mid, end, depth + 1);
    }
};

} // namespace

Tree build_tree(const std::vector<Box> &items, uint32_t leaf_size) {
    Builder b{ items, std::max(1u, leaf_size), {} };
    b.tree.order.resize(items.size());
    std::iota(b.tree.order.begin(), b.tree.order.end(), 0u);
    b.tree.nodes.resize(1);
    b.tree.nodes.reserve(items.size() * 2 / b.leaf_size + 2);
    if (!items.empty()) b.fill(0, 0, (uint32_t)items.size(), 0);
    return std::move(b.tree);
}

void refit_tree(const std::vector<Box> &items, Tree *tree) {
    if (items.empty()) return;
    for (size_t i = tree->nodes.size(); i--;) {
        Node &n = tree->nodes[i];
        Box box;
        if (n.count) {
            for (uint32_t k = 0; k < n.count; ++k) box.add(items[tree->order[n.first + k]]);
        } else {
            for (uint32_t k = 0; k < 2; ++k) {
                const Node &child = tree->nodes[n.first + k];
                box.add(child.lo);
                box.add(child.hi);
            }
        }
        std::memcpy(n.lo, box.lo, sizeof(n.lo));
        std::memcpy(n.hi, box.hi, sizeof(n.hi));
    }
}

} // namespace dairays
