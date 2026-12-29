// The run as data: checksum, state text, loading and rewinding.
#include "game_state.hpp"
#include "staging.hpp"

#include <cstdio>

namespace daigame {
namespace {

const int STATE_VERSION = 2;

void mix(uint64_t *hash, const void *data, size_t n) {
    const unsigned char *bytes = (const unsigned char *)data;
    for (size_t i = 0; i < n; ++i) { *hash ^= bytes[i]; *hash *= 1099511628211ull; }
}

void mix_text(uint64_t *hash, const std::string &text) { mix(hash, text.c_str(), text.size() + 1); }

// Starts the same scene over, with the store as it was at the first tick.
bool restart(std::string *error) {
    State &g = state();
    const bool playing = g.run.playing;
    unload_run();
    write_store(g.save_dir, g.store_origin);
    g.timeline.rewind();
    g.tick_base = 0;
    if (!load_run(g.boot.scene, error)) return false;
    finish_load();
    if (playing) begin_play();
    return true;
}

}  // namespace

bool restart_take(const std::string &scene, std::string *error) {
    State &g = state();
    if (!scene.empty() && scene.size() >= sizeof(g.boot.scene)) {
        *error = "scene path too long: " + scene;
        return false;
    }
    if (!scene.empty()) std::snprintf(g.boot.scene, sizeof(g.boot.scene), "%s", scene.c_str());
    // taken again from the fresh scene, so a take does not depend on the one before
    release_reflections();
    release_baked_light();
    forget_ticks();
    g.filming = true;
    g.timeline = Timeline();
    return restart(error);
}

void restart_fresh() {
    std::string error;
    state().timeline = Timeline();
    state().store_origin = read_store(state().save_dir);
    if (!restart(&error)) log("restart: %s", error.c_str());
}

void fast_forward(uint64_t tick) {
    State &g = state();
    g.run.replaying = true;
    g.run.paused = false;               // a pause has no ticks to go through
    while (run_tick() < tick) step();
    apply_due_inputs();
    g.run.replaying = false;
}

std::string state_checksum() {
    State &g = state();
    uint64_t hash = 1469598103934665603ull;
    const uint64_t physics = dai_checksum(g.world);
    mix(&hash, &physics, sizeof(physics));
    for (dai_node n : all_nodes(g.doc)) {
        dai_vec3 pos{};
        dai_quat rot{ 0, 0, 0, 1 };
        live_transform(n, &pos, &rot);
        mix(&hash, &pos, sizeof(pos));
        mix(&hash, &rot, sizeof(rot));
        dai_node_desc r{};
        if (dai_doc_get(g.doc, n, &r) == DAI_OK) mix_text(&hash, r.text);
    }
    for (const auto &entry : read_store(g.save_dir)) {
        mix_text(&hash, entry.first);
        mix_text(&hash, entry.second);
    }
    power_digest(&hash);
    flood_digest(&hash);
    eyes_digest(&hash);
    mix(&hash, &g.run.goal.outcome, sizeof(g.run.goal.outcome));
    mix(&hash, &g.run.goal.progress, sizeof(g.run.goal.progress));
    char text[20];
    std::snprintf(text, sizeof(text), "%016llx", (unsigned long long)hash);
    return text;
}

std::string save_state() {
    State &g = state();
    daijson::Json store = daijson::Json::object();
    for (const auto &entry : g.store_origin) store.set(entry.first, entry.second);
    daijson::Json events = daijson::Json::array();
    for (const InputEvent &event : g.timeline.events()) {
        // The recorded future of a rewound run is not part of this moment.
        if (event.tick > run_tick()) break;
        events.push(event_to_json(event));
    }
    daijson::Json out = daijson::Json::object();
    out.set("version", STATE_VERSION).set("scene", g.boot.scene).set("seed", g.options.seed)
       .set("feel", g.options.feel).set("tick", (uint64_t)run_tick())
       .set("checksum", state_checksum()).set("store", store).set("events", events);
    return out.dump() + "\n";
}

bool load_state(const std::string &text, LoadReport *report, std::string *error) {
    State &g = state();
    daijson::Document doc;
    std::string parse_error;
    const bool parsed = doc.parse(text.data(), text.size(), &parse_error);
    const daijson::Value *root = parsed ? doc.root() : nullptr;
    if (!root || !root->get("events") || root->int_at("version", 0) != STATE_VERSION) {
        *error = "not a state of this engine (version " + std::to_string(STATE_VERSION) + ")";
        return false;
    }
    std::vector<InputEvent> events;
    for (const daijson::Value *v : root->get("events")->items) events.push_back(event_from_json(v));
    g.store_origin.clear();
    if (const daijson::Value *store = root->get("store"))
        for (const daijson::Member &m : store->members) g.store_origin[m.key] = m.value->string();
    std::snprintf(g.boot.scene, sizeof(g.boot.scene), "%s", root->str_at("scene"));
    g.options.seed = (uint32_t)root->num_at("seed", 1);
    g.options.feel = root->str_at("feel");
    parse_feel(g.options.feel);
    g.timeline.replace(std::move(events));
    if (!restart(error)) return false;
    report->tick = (uint64_t)root->num_at("tick", 0);
    report->expected = root->str_at("checksum");
    fast_forward(report->tick);
    report->actual = state_checksum();
    return true;
}

bool seek(uint64_t tick, std::string *error) {
    if (tick < run_tick() && !restart(error)) return false;
    fast_forward(tick);
    return true;
}

}  // namespace daigame
