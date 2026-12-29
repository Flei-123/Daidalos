// What walkers ask through their world (src/creature/world.cpp).
#include "ways.hpp"

#include "../game_state.hpp"
#include "../script_calls.hpp"

#include "nav/way_kinds.hpp"

namespace daigame {
namespace {

dai_vec3 vec3_at(const CallArgs &a, int first) {
    return { (float)a.at(first), (float)a.at(first + 1), (float)a.at(first + 2) };
}

void push(std::vector<double> *out, dai_vec3 p) { out->insert(out->end(), { p.x, p.y, p.z }); }

// values: from, to, kind mask, height, walker. Answers status, moving, then x y z link per step.
void route(const CallArgs &a, std::vector<double> *out) {
    const dai_nav_agent agent{ (uint32_t)a.at(6), (float)a.at(7) };
    const FigureRoute found = find_figure_route(vec3_at(a, 0), vec3_at(a, 3), agent, (dai_node)(uint32_t)a.at(8));
    if (found.result == DAI_NAV_NONE) return;
    out->insert(out->end(), { (double)found.result, found.moving ? 1.0 : 0.0 });
    for (const dai_nav_step &step : found.steps) {
        push(out, step.point);
        out->push_back(step.link);
    }
}

// values: a way node. Answers kind, lift node, then its points.
void way(const CallArgs &a, std::vector<double> *out) {
    const dai_node node = (dai_node)(uint32_t)a.at(0);
    dai_node_desc record{};
    if (dai_doc_get(state().doc, node, &record) != DAI_OK) return;
    const int kind = dainav::way_kind(record.way_kind);
    if (kind < 0) return;
    const dai_node lift = record.way_lift[0] ? dai_doc_find(state().doc, record.way_lift) : 0;
    out->insert(out->end(), { (double)kind, (double)lift });
    for (const dai_vec3 &p : way_points(node, record)) push(out, p);
}

const ListCall LISTS[] = { { "way.route", route }, { "way.get", way } };

}  // namespace

CallTable way_calls() {
    CallTable table;
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame
