// One light out of the scene's and a part's: rectangles, pages, groups, probes.
#include "light/light_merge.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

static int checks = 0;
static void check(bool ok, const char *what) {
    ++checks;
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    std::exit(1);
}

static dailight::BakedLight one(uint32_t node, float brightness, const char *group) {
    dailight::BakedLight b;
    b.key = node + 1;
    b.page_size = 2;
    b.pages = 1;
    b.irradiance.assign(4, node);
    b.direction.assign(16, 1);
    b.meshes.resize(1);
    dailight::LitPart part;
    part.node = node;
    part.position = { 1, 0, 0 };
    b.parts.push_back(part);
    b.probes.count[0] = b.probes.count[1] = b.probes.count[2] = 2;
    b.probes.spacing = 1;
    b.probes.values.assign(8 * 12, brightness);
    b.groups.push_back({ group, 1, std::vector<uint32_t>(4, 7), std::vector<float>(8 * 12, brightness) });
    return b;
}

static float probe_at(const dailight::BakedLight &b, float x, const std::vector<float> &values) {
    const uint32_t i = (uint32_t)std::lround((x - b.probes.origin.x) / b.probes.spacing);
    return values[12 * i];
}

int main() {
    const dailight::BakedLight scene = one(3, 1.0f, "hall"), part = one(5, 2.0f, "cellar");
    const dailight::BakedLight all = dailight::merge_lights({ { &scene, {}, 0 }, { &part, { 10, 0, 0 }, 100 } });
    check(all.pages == 2 && all.irradiance.size() == 8 && all.irradiance[4] == 5, "pages are appended");
    check(all.parts.size() == 2 && all.parts[1].node == 105 && all.parts[1].page == 1 && all.parts[1].mesh == 1,
          "a part's pieces point at its own page, mesh and world node");
    check(all.parts[1].position.x == 11, "and stand where its anchor is");
    check(all.groups.size() == 2 && all.groups[0].irradiance.size() == 8 && all.groups[0].irradiance[4] == 0 &&
          all.groups[1].irradiance[0] == 0 && all.groups[1].irradiance[4] == 7, "a group is dark on other pages");
    check(all.probes.count[0] == 12, "one grid around both");
    check(probe_at(all, 0, all.probes.values) == 1 && probe_at(all, 11, all.probes.values) == 2,
          "each keeps its probes");
    check(probe_at(all, 11, all.groups[1].probes) == 2 && probe_at(all, 0, all.groups[1].probes) == 0,
          "group probes too");
    check(dailight::merge_lights({}).key == 0, "nothing gives no light");
    std::printf("test_light_merge: %d checks passed\n", checks);
    return 0;
}
