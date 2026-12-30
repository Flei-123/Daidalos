// Reads the grid out of the document, runs a tick of it and tells behaviours.
#include "../game_state.hpp"
#include "dai_lights_host.inl"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace daigame {
namespace {

// Finding the nodes of the grid reads the whole document; their values are read every tick.
const int64_t RESCAN_TICKS = 30;

bool on_grid(const dai_node_desc &r) { return r.power_from[0] || r.power_supply > 0; }

void rescan(PowerRun *run) {
    run->parts.clear();
    run->hangers.clear();
    run->feed_of.clear();
    for (dai_node n : all_nodes(state().doc)) {
        const dai_node_desc *record = dai_doc_peek(state().doc, n);
        if (!record) continue;
        const dai_node_desc &r = *record;
        if (on_grid(r)) { run->parts.push_back(n); continue; }
        const dai_node feed = [&]() -> dai_node {
            const dai_node_desc *above = &r;
            for (dai_node at = above->parent; at; at = above->parent) {
                above = dai_doc_peek(state().doc, at);
                if (!above) break;
                if (on_grid(*above)) return at;
            }
            return DAI_INVALID_NODE;
        }();
        if (feed != DAI_INVALID_NODE) {
            run->hangers.push_back(n);
            run->feed_of.push_back(feed);
        }
    }
}

int64_t ticks(float seconds) { return seconds > 0 ? (int64_t)std::llround(seconds / tick_seconds()) : 0; }

std::vector<daipower::Part> read_parts(const PowerRun &run) {
    std::vector<daipower::Part> parts;
    parts.reserve(run.parts.size());
    for (dai_node n : run.parts) {
        const dai_node_desc *record = dai_doc_peek(state().doc, n);
        if (!record) continue;
        const dai_node_desc &r = *record;
        daipower::Part p;
        p.id = n;
        p.name = r.name;
        p.from = r.power_from;
        p.supply = r.power_supply;
        p.fuse = r.power_fuse;
        p.load = r.power_load;
        p.off = r.power_off != 0 || r.disabled;
        p.emergency = r.power_emergency != 0;
        p.battery = ticks(r.power_battery);
        p.delay = ticks(r.power_delay);
        p.start = ticks(r.power_start);
        parts.push_back(std::move(p));
    }
    return parts;
}

dai_node part_of(dai_node node) {
    const PowerRun &run = state().run.power;
    if (run.memory.count(node)) return node;
    for (size_t i = 0; i < run.hangers.size(); ++i)
        if (run.hangers[i] == node) return run.feed_of[i];
    return DAI_INVALID_NODE;
}

// powerChanged() of the behaviours on the part and below it.
void tell(const std::vector<uint32_t> &changed) {
    State &g = state();
    for (const RunningScript &s : g.scripts) {
        const dai_node part = part_of(s.node);
        if (std::find(changed.begin(), changed.end(), part) == changed.end()) continue;
        char err[512] = { 0 };
        const dai_result called = dai_script_call(s.script, "powerChanged", err, sizeof(err));
        if (called != DAI_OK && called != DAI_ERR_NOT_FOUND && err[0])
            record_script_error(s.path, "powerChanged", err);
    }
}

}  // namespace

void update_power() {
    PowerRun &run = state().run.power;
    const int64_t now = (int64_t)run_tick();
    if (run.scanned < 0 || now - run.scanned >= RESCAN_TICKS) {
        rescan(&run);
        run.scanned = now;
    }
    if (run.parts.empty()) return;
    const std::vector<uint32_t> changed = daipower::advance(read_parts(run), &run.memory);
    if (!changed.empty()) tell(changed);
}

float power_level(dai_node node) {
    const PowerRun &run = state().run.power;
    if (run.memory.empty()) return 1;
    const auto found = run.memory.find(part_of(node));
    return found == run.memory.end() ? 1.0f : daipower::level(found->second, found->first, (int64_t)run_tick());
}

bool node_powered(dai_node node) {
    const auto &memory = state().run.power.memory;
    const auto found = memory.find(part_of(node));
    return found == memory.end() || found->second.powered;
}

void power_lamps(std::vector<dai_light> *lamps, std::vector<dai_node> *owners) {
    size_t kept = 0;
    for (size_t i = 0; i < lamps->size(); ++i) {
        const float level = i < owners->size() ? power_level((*owners)[i]) : 1.0f;
        if (level <= 0) continue;
        (*lamps)[kept] = (*lamps)[i];
        (*lamps)[kept].intensity *= level;
        if (i < owners->size()) (*owners)[kept] = (*owners)[i];
        ++kept;
    }
    lamps->resize(kept);
    owners->resize(std::min(owners->size(), kept));
}

void power_surfaces() {
    State &g = state();
    const PowerRun &run = g.run.power;
    for (const std::vector<dai_node> *nodes : { &run.parts, &run.hangers })
        for (dai_node n : *nodes)
            if (const dai_entity e = dai_doc_sync_entity(g.sync, n))
                dai_scene_set_power(g.scene, e, power_level(n));
}

void power_digest(uint64_t *hash) {
    const auto add = [hash](int64_t value) {
        for (int i = 0; i < 8; ++i) { *hash ^= (uint8_t)(value >> (8 * i)); *hash *= 1099511628211ull; }
    };
    for (const auto &entry : state().run.power.memory) {
        const daipower::Memory &m = entry.second;
        add(entry.first);
        add(m.tripped * 2 + m.powered);
        add(m.lost);
        add(m.drained);
        add(m.starting);
    }
}

}  // namespace daigame
