// The document keeps an index of its structure (src/dai_doc_outline.cpp). After
// any edit it must answer what a walk over every record would.
#include "dai_doc.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { \
    if (cond) ++g_pass; \
    else { ++g_fail; std::printf("  FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

namespace {

const char *const NAMES[] = { "Crate", "Door", "Guard", "Lamp", "Lamp (1)" };
const int NAME_COUNT = 5;

struct Truth {
    std::map<dai_node, std::vector<dai_node>> children;
    std::vector<dai_node> order;                // roots, then breadth first; siblings by id
    std::map<std::string, dai_node> first_named;
};

Truth walk(const dai_doc *d, dai_node highest) {
    Truth t;
    std::map<dai_node, std::string> names;
    for (dai_node id = 1; id <= highest; ++id) {
        dai_node_desc rec{};
        if (dai_doc_get(d, id, &rec) != DAI_OK) continue;
        names[id] = rec.name;
        if (dai_doc_valid(d, rec.parent)) t.children[rec.parent].push_back(id);
        else t.order.push_back(id);
    }
    for (size_t i = 0; i < t.order.size(); ++i) {
        t.first_named.emplace(names[t.order[i]], t.order[i]);
        const auto below = t.children.find(t.order[i]);
        if (below != t.children.end()) t.order.insert(t.order.end(), below->second.begin(), below->second.end());
    }
    return t;
}

bool same(const dai_doc *d, dai_node highest) {
    const Truth t = walk(d, highest);
    std::vector<dai_node> got(dai_doc_nodes(d, nullptr, 0));
    dai_doc_nodes(d, got.data(), (uint32_t)got.size());
    if (got != t.order || dai_doc_count(d) != t.order.size()) return false;
    for (dai_node id : t.order) {
        std::vector<dai_node> kids(dai_doc_children(d, id, nullptr, 0));
        dai_doc_children(d, id, kids.data(), (uint32_t)kids.size());
        const auto truth = t.children.find(id);
        if (kids != (truth == t.children.end() ? std::vector<dai_node>() : truth->second)) return false;
    }
    for (const char *name : NAMES) {
        const auto truth = t.first_named.find(name);
        if (dai_doc_find(d, name) != (truth == t.first_named.end() ? DAI_INVALID_NODE : truth->second)) return false;
    }
    return true;
}

struct Random {
    uint32_t x = 12345;
    uint32_t below(uint32_t n) { x = x * 1664525u + 1013904223u; return (x >> 8) % n; }
};

const char *edit(dai_doc *d, Random &random, dai_node *highest) {
    const dai_node node = 1 + random.below(*highest), other = random.below(*highest + 1);
    dai_node_desc rec = dai_node_desc_default();
    switch (random.below(8)) {
        case 0: case 1: case 2: {
            std::snprintf(rec.name, sizeof(rec.name), "%s", NAMES[random.below(NAME_COUNT)]);
            rec.parent = dai_doc_valid(d, other) ? other : DAI_INVALID_NODE;
            *highest = std::max(*highest, dai_doc_add(d, &rec));
            return "add";
        }
        case 3: dai_doc_remove(d, node); return "remove";
        case 4: dai_doc_set_parent(d, node, other); return "set_parent";
        case 5:
            if (dai_doc_get(d, node, &rec) != DAI_OK) return "nothing";
            std::snprintf(rec.name, sizeof(rec.name), "%s", NAMES[random.below(NAME_COUNT)]);
            dai_doc_set(d, node, &rec);
            return "rename";
        case 6: dai_doc_undo(d); return "undo";
        default: dai_doc_redo(d); return "redo";
    }
}

void test_random_edits() {
    dai_doc *d = dai_doc_create();
    Random random;
    dai_node highest = 1;
    bool ok = true;
    for (int i = 0; ok && i < 3000; ++i) {
        const char *what = edit(d, random, &highest);
        ok = same(d, highest);
        CHECK(ok, "edit %d (%s): the index differs from the records", i, what);
    }
    std::printf("  3000 edits, %u nodes left of %u\n", dai_doc_count(d), highest);
    CHECK(dai_doc_count(d) > 20, "the edits left hardly anything to compare");
    dai_doc_destroy(d);
}

void test_a_loaded_document() {
    dai_doc *d = dai_doc_create(), *copy = dai_doc_create();
    Random random;
    dai_node highest = 1;
    for (int i = 0; i < 200; ++i) edit(d, random, &highest);
    const char *old = "Old";
    dai_node_desc rec = dai_node_desc_default();
    std::snprintf(rec.name, sizeof(rec.name), "%s", old);
    dai_doc_add(copy, &rec);
    CHECK(dai_doc_find(copy, old) != DAI_INVALID_NODE, "the node was not added");
    std::vector<char> text(dai_doc_to_text(d, nullptr, 0) + 1);
    dai_doc_to_text(d, text.data(), text.size());
    char err[256] = { 0 };
    CHECK(dai_doc_from_text(copy, text.data(), std::strlen(text.data()), err, sizeof(err)) == DAI_OK, "%s", err);
    CHECK(dai_doc_find(copy, old) == DAI_INVALID_NODE, "a node of the document before loading is still found");
    CHECK(same(copy, highest), "after loading the index differs from the records");
    dai_doc_destroy(d);
    dai_doc_destroy(copy);
}

}  // namespace

int main() {
    std::printf("document index\n");
    test_random_edits();
    test_a_loaded_document();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
