#include "rules.hpp"

#include <algorithm>
#include <map>

namespace daicheck {
namespace {

const Rule RULES[] = { find_covered_text, find_figures_in_things, find_broken_layers,
                       find_shared_planes,
                       find_missing_collision, find_wrong_hitboxes, find_bare_ends,
                       find_stretched_pictures };

const std::string &asset_of(const World &world, const std::string &node) {
    static const std::string none;
    for (const Thing &t : world.things)
        if (t.name == node) return t.asset.empty() ? t.name : t.asset;
    return none;
}

// The same fault of the same models is one finding, however often they stand.
std::vector<Finding> folded(const World &world, std::vector<Finding> all) {
    std::vector<Finding> out;
    std::map<std::string, size_t> seen;
    for (Finding &f : all) {
        const std::string key = f.kind + "|" + asset_of(world, f.node) + "|" + asset_of(world, f.other);
        const auto found = seen.emplace(key, out.size());
        if (found.second) out.push_back(std::move(f));
        else ++out[found.first->second].count;
    }
    return out;
}

}  // namespace

std::vector<Finding> run_rules(const World &world) {
    std::vector<Finding> all;
    for (Rule rule : RULES) rule(world, &all);
    std::stable_sort(all.begin(), all.end(), [](const Finding &a, const Finding &b) { return a.score > b.score; });
    return folded(world, std::move(all));
}

}  // namespace daicheck
