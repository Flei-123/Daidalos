// Thin layers that something comes through: a blanket, a plate, a sheet, inside
// one model or between two nodes. The measure is daimodel::broken_through.
#include "rules.hpp"

#include <algorithm>
#include <cmath>

namespace daicheck {
namespace {

struct Item {
    const Thing *thing;
    const Solid *solid;
    bool layer;                    // asked once: it walks every triangle
};

Finding finding_of(const Item &layer, const Item &other, const daimodel::Through &t) {
    Finding f;
    f.kind = "comes_through";
    f.node = other.thing->name;
    f.other = layer.thing->name;
    f.place.take(t.lo);
    f.place.take(t.hi);
    f.depth = t.depth;
    f.score = score::THROUGH + std::min(99.0, t.share * 100 + t.depth * 100);
    f.toward = daiblock::v3(0.4, 0.8, 0.4);
    const std::string share = std::to_string((int)std::lround(t.share * 100)) + " % of its area";
    if (layer.thing == other.thing)
        f.message = "in '" + f.node + "' part " + other.solid->material() + " comes through part " +
                    layer.solid->material() + ", " + share;
    else
        f.message = "'" + f.node + "' comes through '" + f.other + "', " + share;
    return f;
}

}  // namespace

void find_broken_layers(const World &world, std::vector<Finding> *out) {
    std::vector<Item> items;
    for (const Thing &thing : world.things)
        for (const auto &s : thing.solids) items.push_back({ &thing, s.get(), daimodel::is_layer(s->mesh()) });
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        return a.solid->bounds().lo.x < b.solid->bounds().lo.x;
    });
    // One finding per pair of nodes: the worst of its bodies.
    std::vector<std::pair<std::pair<const Thing *, const Thing *>, Finding>> pairs;
    const auto judge = [&](const Item &layer, const Item &other) {
        // Writing is the covered_text rule's business.
        if (!layer.layer || !layer.thing->writing.empty()) return;
        const daimodel::Through t = daimodel::broken_through({ layer.solid->material(), layer.solid->mesh() },
                                                             other.solid->bvh());
        if (t.share <= 0) return;
        Finding f = finding_of(layer, other, t);
        const auto key = std::make_pair(other.thing, layer.thing);
        const auto known = std::find_if(pairs.begin(), pairs.end(), [&](const auto &p) { return p.first == key; });
        if (known == pairs.end()) pairs.push_back({ key, std::move(f) });
        else if (f.score > known->second.score) known->second = std::move(f);
    };
    for (size_t i = 0; i < items.size(); ++i)
        for (size_t j = i + 1; j < items.size() && items[j].solid->bounds().lo.x < items[i].solid->bounds().hi.x; ++j) {
            if (!items[i].solid->bounds().meets(items[j].solid->bounds(), -0.005)) continue;
            judge(items[i], items[j]);
            judge(items[j], items[i]);
        }
    for (auto &p : pairs) out->push_back(std::move(p.second));
}

}  // namespace daicheck
