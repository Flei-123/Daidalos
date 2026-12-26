// Questions about the document's structure: who is whose child, in which order,
// under which name. Behaviours ask them every tick, so the answers are kept
// until a node comes, goes, moves in the tree or is renamed.
#include "dai_doc_internal.hpp"

#include <algorithm>

using namespace daidoc;

namespace {

const Outline &outline(const dai_doc *d) {
    Outline &o = d->outline;
    if (o.valid) return o;
    o.order.clear();
    o.children.clear();
    o.first_named.clear();
    // Parents before children, ids ascending: a stable order means saved files
    // and test expectations do not shuffle between runs of an unordered_map.
    for (const auto &kv : d->nodes) {
        if (!kv.second.alive) continue;
        o.children[kv.second.d.parent].push_back(kv.first);
        if (!find(d, kv.second.d.parent)) o.order.push_back(kv.first);   // parentless = root
    }
    std::sort(o.order.begin(), o.order.end());
    for (auto &kv : o.children) std::sort(kv.second.begin(), kv.second.end());
    for (size_t i = 0; i < o.order.size(); ++i) {
        const dai_node id = o.order[i];
        o.first_named.emplace(find(d, id)->d.name, id);     // keeps the first of two
        const auto kids = o.children.find(id);
        if (kids != o.children.end()) o.order.insert(o.order.end(), kids->second.begin(), kids->second.end());
    }
    o.valid = true;
    return o;
}

uint32_t copy_out(const std::vector<dai_node> &ids, dai_node *out, uint32_t max) {
    if (!out) return (uint32_t)ids.size();
    const uint32_t count = std::min((uint32_t)ids.size(), max);
    std::copy(ids.begin(), ids.begin() + count, out);
    return count;
}

} // namespace

namespace daidoc {

const std::vector<dai_node> &children_of(const dai_doc *d, dai_node parent) {
    static const std::vector<dai_node> NONE;
    const Outline &o = outline(d);
    const auto kids = o.children.find(parent);
    return kids == o.children.end() ? NONE : kids->second;
}

void structure_changed(dai_doc *d) { d->outline.valid = false; }

} // namespace daidoc

extern "C" {

uint32_t dai_doc_count(const dai_doc *d) {
    if (!d) return 0;
    uint32_t c = 0;
    for (const auto &kv : d->nodes) if (kv.second.alive) ++c;
    return c;
}

uint32_t dai_doc_children(const dai_doc *d, dai_node parent, dai_node *out, uint32_t max) {
    return d ? copy_out(children_of(d, parent), out, max) : 0;
}

uint32_t dai_doc_nodes(const dai_doc *d, dai_node *out, uint32_t max) {
    return d ? copy_out(outline(d).order, out, max) : 0;
}

dai_node dai_doc_find(const dai_doc *d, const char *name) {
    if (!d || !name) return DAI_INVALID_NODE;
    const Outline &o = outline(d);
    const auto found = o.first_named.find(name);
    return found == o.first_named.end() ? DAI_INVALID_NODE : found->second;
}

} // extern "C"
