#include "splash.hpp"

#include "../game_state.hpp"
#include "../staging.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float WITHIN = 140;               // metres of the eye; farther ones cannot be told apart
const size_t MOST_SITES = 256;
const float SITE_WIDTH = 3.5f;          // metres of wall
const int MOST_PER_WALL = 5;
const float LEAST_HEIGHT = 0.15f;       // metres; a plank breaks no wave

float up_part(const NodeBox &box, dai_vec3 axis, float half) { return std::fabs(rotate(box.rotation, axis).y) * half; }

// Half of what the box measures from top to bottom as it stands.
float half_upright(const NodeBox &box) {
    return up_part(box, dai_vec3{ 1, 0, 0 }, box.half.x) + up_part(box, dai_vec3{ 0, 1, 0 }, box.half.y) +
           up_part(box, dai_vec3{ 0, 0, 1 }, box.half.z);
}

bool can_be_hit(dai_node node, NodeBox *box, dai_vec3 eye, float level, float waves) {
    const dai_node_desc *record = dai_doc_peek(state().doc, node);
    if (!record || dai_node_is_land(record) || record->emitter) return false;
    if (!node_box(node, box)) return false;
    const float half = half_upright(*box);
    const float reach = std::hypot(box->half.x, box->half.z);
    return half > LEAST_HEIGHT && box->centre.y - half < level + waves && box->centre.y + half > level - waves * 0.5f &&
           std::hypot(box->centre.x - eye.x, box->centre.z - eye.z) - reach < WITHIN;
}

// One wall of the box: `out` is its axis, `far` the distance to it, `half` half its width.
void add_wall(dai_node node, const NodeBox &box, dai_vec3 out, float far, float half, std::vector<SplashSite> *sites) {
    const int count = std::max(1, std::min(MOST_PER_WALL, (int)std::lround(2 * half / SITE_WIDTH)));
    for (int i = 0; i < count; ++i) {
        const float along = half * ((2 * i + 1) / (float)count - 1);
        SplashSite s;
        s.node = node;
        s.out = out;
        s.local = dai_vec3{ out.x * far + out.z * along, 0, out.z * far + out.x * along };
        s.half_height = half_upright(box);
        s.wide = 2 * half / (float)count;
        sites->push_back(s);
    }
}

// What was known about the water at a site stays known.
void keep_memory(const std::vector<SplashSite> &before, std::vector<SplashSite> *sites) {
    for (SplashSite &s : *sites)
        for (const SplashSite &b : before)
            if (b.node == s.node && b.local.x == s.local.x && b.local.z == s.local.z) s = b;
}

}  // namespace

std::vector<SplashSite> find_splash_sites(dai_vec3 eye, float level, float waves) {
    std::vector<SplashSite> sites;
    for (dai_node n : all_nodes(state().doc)) {
        NodeBox box;
        if (sites.size() >= MOST_SITES) break;
        if (!can_be_hit(n, &box, eye, level, waves)) continue;
        for (float side : { -1.0f, 1.0f }) {
            add_wall(n, box, dai_vec3{ side, 0, 0 }, box.half.x, box.half.z, &sites);
            add_wall(n, box, dai_vec3{ 0, 0, side }, box.half.z, box.half.x, &sites);
        }
    }
    keep_memory(state().run.land.splashes.sites, &sites);
    return sites;
}

}  // namespace daigame
