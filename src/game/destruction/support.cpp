#include "support.hpp"

#include "contact.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numeric>
#include <queue>

namespace daidestruct {
namespace {

const float UNHELD = 1e9f;
const float OWN_WEIGHTS = 3;     // a light top piece may take a few of its neighbours

}  // namespace

void Frame::build(std::vector<Piece> pieces, const Rules &rules) {
    pieces_ = std::move(pieces);
    rules_ = rules;
    const uint32_t n = size();
    reach_.resize(n);
    near_.assign(n, {});
    alive_.assign(n, true);
    anchored_.assign(n, false);
    weight_.resize(n);
    level_.assign(n, 0);
    float floor = UNHELD, thinnest = UNHELD;
    for (uint32_t i = 0; i < n; ++i) {
        reach_[i] = world_reach(pieces_[i]);
        weight_[i] = 8 * pieces_[i].half.x * pieces_[i].half.y * pieces_[i].half.z;
        floor = std::min(floor, pieces_[i].center.y - reach_[i].y);
        thinnest = std::min(thinnest, reach_[i].y);
    }
    for (uint32_t i = 0; i < n; ++i) anchored_[i] = pieces_[i].center.y - reach_[i].y <= floor + rules_.touch;

    // Sweep along x so a thousand pieces do not mean a million box tests.
    std::vector<uint32_t> order(n);
    std::iota(order.begin(), order.end(), 0u);
    const auto left = [this](uint32_t i) { return pieces_[i].center.x - reach_[i].x; };
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return left(a) < left(b); });
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t a = order[i];
        const float right = pieces_[a].center.x + reach_[a].x + rules_.touch;
        for (uint32_t j = i + 1; j < n && left(order[j]) <= right; ++j) {
            const uint32_t b = order[j];
            if (!touching(pieces_[a], pieces_[b], rules_.touch)) continue;
            near_[a].push_back(b);
            near_[b].push_back(a);
        }
    }
    for (auto &list : near_) std::sort(list.begin(), list.end());

    std::sort(order.begin(), order.end(),
              [this](uint32_t a, uint32_t b) { return pieces_[a].center.y < pieces_[b].center.y; });
    levels_ = 0;
    float from = -UNHELD;
    for (uint32_t i : order) {
        if (pieces_[i].center.y > from + thinnest) { from = pieces_[i].center.y; ++levels_; }
        level_[i] = levels_ - 1;
    }
    intact_ = loads(steps_from_ground());
}

bool Frame::below(uint32_t lower, uint32_t upper) const {
    return pieces_[lower].center.y < pieces_[upper].center.y - 0.25f * std::min(reach_[lower].y, reach_[upper].y);
}

float Frame::overlap(uint32_t a, uint32_t b) const {
    const auto along = [&](float ca, float ra, float cb, float rb) {
        return std::max(0.0f, std::min(ca + ra, cb + rb) - std::max(ca - ra, cb - rb)) + rules_.touch;
    };
    return along(pieces_[a].center.x, reach_[a].x, pieces_[b].center.x, reach_[b].x)
         * along(pieces_[a].center.z, reach_[a].z, pieces_[b].center.z, reach_[b].z);
}

// Resting on something costs nothing, hanging sideways one step, hanging from above two.
std::vector<float> Frame::steps_from_ground() const {
    std::vector<float> steps(size(), UNHELD);
    using Entry = std::pair<float, uint32_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    for (uint32_t i = 0; i < size(); ++i)
        if (alive_[i] && anchored_[i]) { steps[i] = 0; open.push({ 0, i }); }
    while (!open.empty()) {
        const Entry at = open.top();
        open.pop();
        if (at.first > steps[at.second]) continue;
        for (uint32_t next : near_[at.second]) {
            if (!alive_[next]) continue;
            const float cost = below(at.second, next) ? 0.0f : below(next, at.second) ? 2.0f : 1.0f;
            const float total = at.first + cost;
            if (total < steps[next]) { steps[next] = total; open.push({ total, next }); }
        }
    }
    return steps;
}

std::vector<float> Frame::loads(const std::vector<float> &steps) const {
    std::vector<float> load(weight_);
    std::vector<uint32_t> order;
    for (uint32_t i = 0; i < size(); ++i)
        if (alive_[i] && steps[i] < UNHELD) order.push_back(i);
    const auto farther = [&](uint32_t a, uint32_t b) {
        if (steps[a] != steps[b]) return steps[a] > steps[b];
        if (pieces_[a].center.y != pieces_[b].center.y) return pieces_[a].center.y > pieces_[b].center.y;
        return a < b;
    };
    std::sort(order.begin(), order.end(), farther);

    std::vector<std::pair<uint32_t, float>> holders;
    for (uint32_t i : order) {
        if (anchored_[i]) continue;
        holders.clear();
        bool resting = false;
        for (uint32_t j : near_[i]) {
            if (!alive_[j] || steps[j] >= UNHELD || !farther(i, j)) continue;
            const bool under = below(j, i);
            if (under && !resting) { holders.clear(); resting = true; }
            if (under == resting) holders.push_back({ j, overlap(i, j) });
        }
        float total = 0;
        for (const auto &h : holders) total += h.second;
        for (const auto &h : holders) load[h.first] += load[i] * h.second / total;
    }
    return load;
}

Verdict Frame::judge() const {
    Verdict out;
    const std::vector<float> steps = steps_from_ground();
    const std::vector<float> load = loads(steps);
    std::vector<bool> loose(size(), false);
    for (uint32_t i = 0; i < size(); ++i)
        if (alive_[i] && steps[i] > rules_.span) loose[i] = true;
    for (uint32_t i : tipping()) loose[i] = true;
    for (uint32_t i = 0; i < size(); ++i) {
        if (!alive_[i]) continue;
        if (loose[i]) out.loose.push_back(i);
        else if (load[i] > rules_.reserve * intact_[i] + OWN_WEIGHTS * weight_[i]) out.crushed.push_back(i);
    }
    return out;
}

std::vector<std::vector<uint32_t>> Frame::clusters(const std::vector<uint32_t> &set, size_t most) const {
    std::vector<uint8_t> state(size(), 0);     // 1: in the set, 2: taken
    for (uint32_t i : set) state[i] = 1;
    std::vector<std::vector<uint32_t>> out;
    for (uint32_t first : set) {
        if (state[first] != 1) continue;
        std::vector<uint32_t> found{ first };
        state[first] = 2;
        for (size_t at = 0; at < found.size(); ++at)
            for (uint32_t next : near_[found[at]])
                if (state[next] == 1) { state[next] = 2; found.push_back(next); }
        compact(std::move(found), most, &out);
    }
    return out;
}

// Halves along the longest side: lumps, not strips that wrap around each other.
void Frame::compact(std::vector<uint32_t> group, size_t most, std::vector<std::vector<uint32_t>> *out) const {
    if (group.size() <= most) { out->push_back(std::move(group)); return; }
    dai_vec3 low{ UNHELD, UNHELD, UNHELD }, high{ -UNHELD, -UNHELD, -UNHELD };
    for (uint32_t i : group) {
        const dai_vec3 &c = pieces_[i].center;
        low = { std::min(low.x, c.x), std::min(low.y, c.y), std::min(low.z, c.z) };
        high = { std::max(high.x, c.x), std::max(high.y, c.y), std::max(high.z, c.z) };
    }
    const float x = high.x - low.x, y = high.y - low.y, z = high.z - low.z;
    const int axis = x >= y && x >= z ? 0 : y >= z ? 1 : 2;
    const auto along = [&](uint32_t i) {
        const dai_vec3 &c = pieces_[i].center;
        return axis == 0 ? c.x : axis == 1 ? c.y : c.z;
    };
    std::sort(group.begin(), group.end(), [&](uint32_t a, uint32_t b) {
        return along(a) != along(b) ? along(a) < along(b) : a < b;
    });
    const auto middle = group.begin() + group.size() / 2;
    compact({ group.begin(), middle }, most, out);
    compact({ middle, group.end() }, most, out);
}

}  // namespace daidestruct
