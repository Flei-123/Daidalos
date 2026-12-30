// When a part is wanted, and the fixed schedule on which it arrives. Everything
// that decides here comes from the simulation, never from how fast the disk was.
#include "parts.hpp"
#include "part_refresh.hpp"
#include "../game_state.hpp"

#include <algorithm>
#include <chrono>

namespace daigame {
namespace {

const uint64_t LEAD_TICKS = 30;         // the worker and the model prewarm have this long
const size_t NODES_PER_TICK = 64;       // keeps a tick of attaching within a few milliseconds
const float LEAVE_FACTOR = 1.25f;       // hysteresis: no loading and unloading on the border
const uint32_t ID_BLOCK = 1u << 20;     // ids per anchor, far above what dai_doc_add reaches
const float VOICE_FADE = 0.2f;

bool watched_from(dai_vec3 *at) {
    State &g = state();
    if (g.run.goal.player == DAI_INVALID_NODE) node_camera();     // finds the camera node, also headless
    const dai_node eye = g.run.goal.player != DAI_INVALID_NODE ? g.run.goal.player : g.camera;
    return eye != DAI_INVALID_NODE && live_transform(eye, at, nullptr);
}

bool wanted(const Part &part) {
    if (part.asked >= 0) return part.asked == 1;
    dai_vec3 eye{}, at{};
    if (part.reach <= 0 || !watched_from(&eye) || !live_transform(part.anchor, &at, nullptr)) return false;
    const float reach = part.stage == PartStage::UNLOADED ? part.reach : part.reach * LEAVE_FACTOR;
    const float dx = eye.x - at.x, dy = eye.y - at.y, dz = eye.z - at.z;
    return dx * dx + dy * dy + dz * dz <= reach * reach;
}

void request(Part *part, uint64_t lead) {
    part->job = read_part(part->file);
    part->stage = PartStage::READING;
    part->attach_at = run_tick() + lead;
}

// Fixed bodies first, so that nothing falls through a floor that is a tick late.
std::vector<dai_node> attach_order(const dai_doc *d) {
    std::vector<dai_node> order = all_nodes(d);
    std::set<dai_node> loose;
    for (dai_node n : order) {
        const dai_node_desc *r = dai_doc_peek(d, n);
        const bool driven = r && !r->no_body && !r->no_rigidbody && r->motion == DAI_DYNAMIC;
        if (driven || (r && loose.count(r->parent))) loose.insert(n);
    }
    std::stable_partition(order.begin(), order.end(), [&](dai_node n) { return !loose.count(n); });
    return order;
}

// Blocks when the worker is late: the tick of arrival never moves.
bool take_source(Part *part) {
    if (part->job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) ++state().run.parts.late;
    part->source = part->job.get();
    if (!part->source.doc) {
        record_script_error("part " + part->name, "load", part->source.error);
        part->stage = PartStage::FAILED;
        return false;
    }
    part->order = attach_order(part->source.doc.get());
    part->next = 0;
    part->pristine.clear();
    part->stage = PartStage::ATTACHING;
    return true;
}

bool has_reflections(const Part &part) {
    return std::any_of(part.pristine.begin(), part.pristine.end(),
                       [](const auto &n) { return n.second.reflection_box.x > 0; });
}

void start_sounds(Part *part) {
    for (const auto &[id, pristine] : part->pristine) {
        const dai_node_desc *record = dai_doc_peek(state().doc, id);
        if (!record || !record->audio_autoplay || !record->audio_event[0]) continue;
        const dai_node_desc &r = *record;
        dai_vec3 at{};
        live_transform(id, &at, nullptr);
        const double pos[3] = { at.x, at.y, at.z };
        const dai_script_sound sound = { pos, r.audio_volume, 1.0, nullptr, nullptr, nullptr, -1.0 };
        part->sounds.push_back((uint32_t)play_sound(r.audio_event, sound));
    }
}

void arrived(Part *part) {
    part->stage = PartStage::READY;
    fix_blockout_extents(state().doc);
    refresh_after_parts(has_reflections(*part));
    state().baked.parts_changed = true;
    if (state().run.playing) {
        std::vector<dai_node> nodes;
        for (const auto &n : part->pristine) nodes.push_back(n.first);
        start_node_scripts(nodes);
        start_sounds(part);
    }
    log("part '%s': ready, %zu nodes", part->name.c_str(), part->pristine.size());
}

void leave(Part *part) {
    State &g = state();
    const bool was_whole = part->stage == PartStage::READY;
    if (part->stage == PartStage::READING) part->job.get();
    else {
        if (was_whole) capture_memory(*part);
        std::set<dai_node> ids;
        for (const auto &n : part->pristine) ids.insert(n.first);
        stop_node_scripts(ids);
        for (uint32_t voice : part->sounds)
            if (g.audio && voice) dai_audio_stop(g.audio, voice, VOICE_FADE);
        const bool reflective = has_reflections(*part);
        remove_part_nodes(*part);
        refresh_after_parts(reflective);
        dai_doc_purge(g.doc);
        g.baked.parts_changed = true;
    }
    part->sounds.clear();
    part->pristine.clear();
    part->source = PartSource();
    part->stage = PartStage::UNLOADED;
    log("part '%s': gone", part->name.c_str());
}

void advance(Part *part) {
    if (part->stage == PartStage::READING) {
        if (run_tick() < part->attach_at || !take_source(part)) return;
    }
    if (part->stage != PartStage::ATTACHING) return;
    attach_batch(part, NODES_PER_TICK);
    if (part->next >= part->order.size()) arrived(part);
    else dai_doc_sync_apply(state().sync);
}

void find_anchors() {
    State &g = state();
    std::vector<dai_node> anchors;
    for (dai_node n : all_nodes(g.doc)) {
        const dai_node_desc *r = dai_doc_peek(g.doc, n);
        if (r && r->part[0]) anchors.push_back(n);
    }
    std::sort(anchors.begin(), anchors.end());
    for (dai_node n : anchors) {
        const dai_node_desc *r = dai_doc_peek(g.doc, n);
        Part part;
        part.anchor = n;
        part.name = r->name;
        part.file = r->part;
        part.reach = r->part_reach;
        part.first_id = ID_BLOCK * (uint32_t)(g.run.parts.list.size() + 1);
        g.run.parts.list.push_back(std::move(part));
    }
}

}  // namespace

Part *part_named(const std::string &name) {
    for (Part &p : state().run.parts.list)
        if (p.name == name) return &p;
    return nullptr;
}

// Before the first picture, so whoever starts next to a part sees it at once.
void start_parts() {
    find_anchors();
    for (Part &part : state().run.parts.list) {
        if (!wanted(part)) continue;
        request(&part, 0);
        if (!take_source(&part)) continue;
        attach_batch(&part, part.order.size());
        arrived(&part);
    }
}

void update_parts() {
    for (Part &part : state().run.parts.list) {
        if (part.stage == PartStage::FAILED) continue;
        const bool want = wanted(part);
        if (want && part.stage == PartStage::UNLOADED) request(&part, LEAD_TICKS);
        else if (!want && part.stage != PartStage::UNLOADED) leave(&part);
        if (part.stage != PartStage::UNLOADED) advance(&part);
    }
}

void release_parts() { state().run.parts = PartsRun(); }

void preload_part_looks() {
    for (const Part &part : state().run.parts.list) {
        const PartSource source = read_part(part.file).get();
        if (!source.doc) continue;      // the arrival reports it
        for (dai_node n : all_nodes(source.doc.get())) {
            const dai_node_desc *r = dai_doc_peek(source.doc.get(), n);
            if (!r) continue;
            if (r->asset[0]) prewarm_asset(r->asset);
            if (r->materials[0]) prewarm_material(r->materials);
        }
    }
}

void prewarm_part_assets() {
    for (Part &part : state().run.parts.list) {
        if (part.stage != PartStage::READING ||
            part.job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
        // peeked and put back: taking it for good is the schedule's decision
        PartSource source = part.job.get();
        for (dai_node n : source.doc ? all_nodes(source.doc.get()) : std::vector<dai_node>()) {
            const dai_node_desc *r = dai_doc_peek(source.doc.get(), n);
            if (r && r->asset[0] && prewarm_asset(r->asset)) break;
        }
        std::promise<PartSource> again;
        again.set_value(std::move(source));
        part.job = again.get_future();
        return;
    }
}

}  // namespace daigame
