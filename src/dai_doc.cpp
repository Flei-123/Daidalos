// Scene document: plain records, stable ids, generic undo. See include/dai_doc.h.
//
// No physics, no renderer, no Vulkan - this file must stay linkable on its own,
// which is what keeps the editor frontend agnostic. The reconciliation against
// a live world lives in dai_doc_sync.cpp.

#include "dai_doc.h"
#include "dai_doc_internal.hpp"
#include "dai_emitter_presets.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <unordered_map>

namespace daidoc {

dai_quat qmul(dai_quat a, dai_quat b) {
    return { a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
             a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
             a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
             a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z };
}
dai_quat qconj(dai_quat q) { return { -q.x, -q.y, -q.z, q.w }; }

dai_vec3 qrot(dai_quat q, dai_vec3 v) {
    dai_vec3 u{ q.x, q.y, q.z };
    dai_vec3 uv{ u.y*v.z - u.z*v.y, u.z*v.x - u.x*v.z, u.x*v.y - u.y*v.x };
    dai_vec3 uuv{ u.y*uv.z - u.z*uv.y, u.z*uv.x - u.x*uv.z, u.x*uv.y - u.y*uv.x };
    return { v.x + 2.0f*(q.w*uv.x + uuv.x),
             v.y + 2.0f*(q.w*uv.y + uuv.y),
             v.z + 2.0f*(q.w*uv.z + uuv.z) };
}

Node *find(dai_doc *d, dai_node n) {
    if (!d || n == DAI_INVALID_NODE) return nullptr;
    auto it = d->nodes.find(n);
    return (it != d->nodes.end() && it->second.alive) ? &it->second : nullptr;
}
const Node *find(const dai_doc *d, dai_node n) {
    if (!d || n == DAI_INVALID_NODE) return nullptr;
    auto it = d->nodes.find(n);
    return (it != d->nodes.end() && it->second.alive) ? &it->second : nullptr;
}

// Records the "before" state once per node per transaction. Calling it twice
// for the same node in one step must not overwrite the original state, or undo
// would only walk back the last mutation instead of the whole step.
void touch(dai_doc *d, dai_node n) {
    if (d->tx_seen.find(n) != d->tx_seen.end()) return;
    Change c{};
    c.id = n;
    auto it = d->nodes.find(n);
    c.had_before = (it != d->nodes.end() && it->second.alive);
    if (c.had_before) c.before = it->second.d;
    d->tx_seen.insert(n);
    d->tx_changes.push_back(c);
}

// A node's world transform depends on its ancestors, so moving a parent
// invalidates every descendant even though their records did not change.
// The sync layer keys off `rev`, so it has to be bumped down the whole subtree.
void bump_subtree(dai_doc *d, dai_node n) {
    Node *node = find(d, n);
    if (!node) return;
    node->rev = ++d->rev_counter;
    for (dai_node child : children_of(d, n)) bump_subtree(d, child);
}

bool is_descendant(const dai_doc *d, dai_node candidate, dai_node of) {
    // Bounded by the node count so a corrupted parent cycle cannot hang us.
    uint32_t guard = (uint32_t)d->nodes.size() + 1;
    dai_node p = candidate;
    while (p != DAI_INVALID_NODE && guard--) {
        if (p == of) return true;
        const Node *n = find(d, p);
        if (!n) break;
        p = n->d.parent;
    }
    return false;
}

void apply_record(dai_doc *d, dai_node id, bool exists, const dai_node_desc &rec) {
    structure_changed(d);
    d->lamp_revision++;
    if (exists) {
        Node &n = d->nodes[id];
        n.d = rec;
        n.alive = true;
        n.rev = ++d->rev_counter;
    } else {
        auto it = d->nodes.find(id);
        if (it != d->nodes.end()) {
            it->second.alive = false;
            it->second.rev = ++d->rev_counter;
        }
    }
}

} // namespace daidoc

using namespace daidoc;

namespace {

struct AutoTx {
    dai_doc *d;
    bool owned;
    AutoTx(dai_doc *doc, const char *name) : d(doc), owned(doc->tx_depth == 0) {
        dai_doc_begin(d, name);
    }
    ~AutoTx() { dai_doc_commit(d); }
};

bool same_record(const dai_node_desc &a, const dai_node_desc &b) {
    return std::memcmp(&a, &b, sizeof(dai_node_desc)) == 0;
}

} // namespace

struct dai_doc_state {
    std::vector<std::pair<dai_node, dai_node_desc>> nodes;
};

extern "C" {

dai_doc_state *dai_doc_state_capture(const dai_doc *d) {
    if (!d) return nullptr;
    dai_doc_state *s = new dai_doc_state();
    s->nodes.reserve(d->nodes.size());
    for (const auto &kv : d->nodes)
        if (kv.second.alive) s->nodes.push_back({ kv.first, kv.second.d });
    return s;
}

void dai_doc_state_free(dai_doc_state *s) { delete s; }

uint32_t dai_doc_state_restore(dai_doc *d, const dai_doc_state *s) {
    if (!d || !s) return 0;
    uint32_t changed = 0;
    std::unordered_set<dai_node> wanted;
    for (const auto &kv : s->nodes) {
        wanted.insert(kv.first);
        auto it = d->nodes.find(kv.first);
        if (it != d->nodes.end() && it->second.alive && same_record(it->second.d, kv.second))
            continue;
        daidoc::Node &n = d->nodes[kv.first];
        n.d = kv.second;
        n.alive = true;
        n.rev = ++d->rev_counter;      // the sync layer keys off this
        ++changed;
    }
    // Anything created after the snapshot goes away again.
    for (auto &kv : d->nodes) {
        if (!kv.second.alive || wanted.count(kv.first)) continue;
        kv.second.alive = false;
        kv.second.rev = ++d->rev_counter;
        ++changed;
    }
    if (changed) structure_changed(d);
    return changed;
}

dai_node_desc dai_node_desc_default(void) {
    dai_node_desc d{};
    d.rotation = { 0, 0, 0, 1 };
    d.scale = { 1, 1, 1 };
    d.half_extent = { 0.5f, 0.5f, 0.5f };
    d.mesh = 0xFFFFFFFFu;
    d.roughness = 1.0f;
    // Zero means "no colour chosen": the object wears the default material,
    // and what that looks like is the scene's business - a shade derived from
    // the id, so twenty untouched boxes are twenty distinguishable boxes.
    // A material file that wants black gets one 255th above zero when it is
    // applied, which is how both meanings fit in one field.
    d.shape = DAI_SHAPE_BOX;
    d.motion = DAI_STATIC;

    d.terrain_high = 100.0f;
    d.water_color = { 0.060f, 0.130f, 0.105f };
    d.water_deep_color = { 0.006f, 0.028f, 0.040f };
    d.water_deep_at = 4.0f;
    d.water_shore_fade = 0.6f;
    d.water_wave_size = 9.0f;
    d.water_wave_strength = 0.045f;
    d.water_flow = { 0.15f, 0.0f, 0.45f };
    d.storm_strength = 1.0f;
    d.storm_wind = { 20.0f, 0.0f, 24.0f };
    d.storm_rain = 1.0f;
    d.storm_fog = 0.0015f;
    d.storm_lightning = 8.0f;
    d.storm_spray = 1.0f;
    d.storm_seed = 1;
    d.scatter_density = 100.0f;
    d.scatter_slope = 40.0f;
    d.scatter_smallest = 0.8f;
    d.scatter_largest = 1.2f;
    d.scatter_tint = 0.3f;
    d.scatter_seed = 1;
    d.glow_brightness = 1.0f;
    d.glow_body = { 0.0f, 0.34f, 0.90f };
    d.glow_edge = { 0.11f, 0.56f, 1.25f };
    d.glow_rim = 1.0f;
    d.glow_front = 1.0f;
    d.glow_back = 1.0f;
    d.glow_range = 100.0f;
    dai_emitter_preset_apply(DAI_EMITTER_PRESETS[0], DAI_EMITTER_PRESETS[0].box, &d);
    d.emitter = 0;
    d.emitter_seed = 1;
    d.touch_sound = 1.0f;
    d.reverb_size = { 10.0f, 4.0f, 10.0f };
    d.reverb_decay = 1.8f;
    d.reverb_level = 0.35f;
    d.reverb_fade = 2.0f;
    d.touch_effect = 1.0f;
    d.lights_sag = 0.3f;
    d.lights_spacing = 0.4f;
    d.lights_size = 0.05f;
    d.lights_color = { 1.0f, 0.42f, 0.1f };
    d.lights_brightness = 2.4f;
    d.lights_lit = 1.0f;
    d.lights_lamps = 2;
    d.lights_range = 8.0f;
    d.dirt_size = { 8.0f, 0.0f, 8.0f };
    d.dirt_width = 4.0f;
    d.dirt_mud = 0.5f;
    d.dirt_puddles = 0.3f;
    d.dirt_ruts = 0.5f;
    d.dirt_litter = 0.6f;
    d.dirt_seed = 1;
    d.swarm_count = 20;
    std::snprintf(d.swarm_target, sizeof(d.swarm_target), "camera");
    std::snprintf(d.swarm_clip, sizeof(d.swarm_clip), "walk");
    std::snprintf(d.swarm_idle, sizeof(d.swarm_idle), "idle");
    d.swarm_area = { 8.0f, 0.0f, 8.0f };
    d.swarm_speed = 1.2f;
    d.swarm_spacing = 0.8f;
    d.swarm_stop = 2.0f;
    d.swarm_seed = 1;
    d.float_buoyancy = 6.0f;
    d.float_damping = 1.5f;
    d.float_draft = 0.5f;
    d.water_clarity = 14.0f;
    d.water_motes = 0.5f;
    d.water_caustics = 0.6f;
    d.opening_size = { 1.0f, 2.0f, 0.0f };
    d.opening_holds = 600.0f;       // about what a person can push
    d.screen_width = 640;
    d.screen_height = 480;
    d.screen_fps = 25.0f;
    d.screen_brightness = 1.0f;
    std::snprintf(d.slime_shape, sizeof(d.slime_shape), "pipe");
    d.slime_size = { 1.0f, 2.0f, 0.05f };
    d.slime_level = 1.0f;
    d.slime_thickness = 0.6f;
    d.slime_bubbles = 0.4f;
    d.slime_strands = 0.5f;
    d.slime_fall = 2.0f;
    d.slime_color = { 0.006f, 0.005f, 0.0035f };
    d.slime_roughness = 0.12f;
    d.slime_seed = 1;
    d.decal_size = { 1.0f, 1.0f, 0.2f };
    d.decal_color = { 1.0f, 1.0f, 1.0f };
    d.decal_opacity = 1.0f;
    d.face_amount = 1.0f;
    d.face_life = 1.0f;
    d.face_attention = 1.0f;
    return d;
}

dai_surface dai_node_surface(const dai_node_desc *r) {
    dai_surface preset{};
    if (r->surface[0] && dai_surface_preset(r->surface, &preset)) return preset;
    return { r->friction, r->friction_kinetic, r->friction_rolling, 0.0f };
}

dai_doc *dai_doc_create(void) { return new dai_doc(); }
void dai_doc_destroy(dai_doc *d) { delete d; }

void dai_doc_clear(dai_doc *d) {
    if (!d) return;
    d->nodes.clear();
    structure_changed(d);
    d->undo.clear();
    d->redo.clear();
    d->tx_changes.clear();
    d->tx_seen.clear();
    d->tx_depth = 0;
    d->next_id = 1;
    d->rev_counter++;
    d->revision++;
}

// ------------------------------------------------------------ transactions

void dai_doc_begin(dai_doc *d, const char *name) {
    if (!d) return;
    if (d->tx_depth == 0) {
        d->tx_changes.clear();
        d->tx_seen.clear();
        d->tx_name = name ? name : "Edit";
    }
    ++d->tx_depth;
}

void dai_doc_commit(dai_doc *d) {
    if (!d || d->tx_depth == 0) return;
    if (--d->tx_depth > 0) return;              // inner bracket, keep collecting

    std::vector<Change> kept;
    kept.reserve(d->tx_changes.size());
    for (Change &c : d->tx_changes) {
        auto it = d->nodes.find(c.id);
        c.has_after = (it != d->nodes.end() && it->second.alive);
        if (c.has_after) c.after = it->second.d;
        if (c.had_before == c.has_after &&
            (!c.had_before || same_record(c.before, c.after))) continue;   // no-op
        kept.push_back(c);
    }
    d->tx_changes.clear();
    d->tx_seen.clear();
    if (kept.empty()) return;                   // a click that changed nothing is not a step

    Step s;
    s.name = d->tx_name;
    s.changes = std::move(kept);
    d->undo.push_back(std::move(s));
    d->redo.clear();                            // the classic rule: editing forks the future
    d->revision++;
}

void dai_doc_abort(dai_doc *d) {
    if (!d || d->tx_depth == 0) return;
    if (--d->tx_depth > 0) return;
    for (size_t i = d->tx_changes.size(); i-- > 0; ) {
        const Change &c = d->tx_changes[i];
        apply_record(d, c.id, c.had_before, c.before);
    }
    d->tx_changes.clear();
    d->tx_seen.clear();
}

int dai_doc_undo(dai_doc *d) {
    if (!d || d->undo.empty() || d->tx_depth != 0) return 0;
    Step s = d->undo.back();
    d->undo.pop_back();
    for (size_t i = s.changes.size(); i-- > 0; ) {
        const Change &c = s.changes[i];
        apply_record(d, c.id, c.had_before, c.before);
    }
    for (const Change &c : s.changes) bump_subtree(d, c.id);
    d->redo.push_back(std::move(s));
    d->revision++;
    return 1;
}

int dai_doc_redo(dai_doc *d) {
    if (!d || d->redo.empty() || d->tx_depth != 0) return 0;
    Step s = d->redo.back();
    d->redo.pop_back();
    for (const Change &c : s.changes) apply_record(d, c.id, c.has_after, c.after);
    for (const Change &c : s.changes) bump_subtree(d, c.id);
    d->undo.push_back(std::move(s));
    d->revision++;
    return 1;
}

uint32_t dai_doc_undo_depth(const dai_doc *d) { return d ? (uint32_t)d->undo.size() : 0; }
uint32_t dai_doc_redo_depth(const dai_doc *d) { return d ? (uint32_t)d->redo.size() : 0; }
const char *dai_doc_undo_name(const dai_doc *d) {
    return (d && !d->undo.empty()) ? d->undo.back().name.c_str() : "";
}
const char *dai_doc_redo_name(const dai_doc *d) {
    return (d && !d->redo.empty()) ? d->redo.back().name.c_str() : "";
}
uint64_t dai_doc_revision(const dai_doc *d) { return d ? d->revision : 0; }
uint64_t dai_doc_lamp_revision(const dai_doc *d) { return d ? d->lamp_revision : 0; }

// ------------------------------------------------------------------ nodes

// Unity never lets two siblings share a name, and neither do we: a second
// "Box" becomes "Box (1)" the moment it is created, and a script that looks
// up by name always finds exactly one.
// Strips EVERY trailing " (N)", not just the last one. "Cylinder (3)" gives
// "Cylinder"; "Mark (2019)" gives "Mark" too, and that is the right trade:
// the alternative is that duplicating a copy appends a second suffix, and
// then a third, until the hierarchy reads "Cylinder (1) (1) (1) (1)".
// Copying a copy means "another one of those", not "a copy of the copy".
//
// One pass was not enough. Names made by the builds BEFORE this loop existed
// are already "Box (2) (1) (1)", and stripping a single suffix off those left
// "Box (2) (1)" as the base - so the next copy was "Box (2) (1) (1)" again and
// the hierarchy never recovered. The loop repairs those on the next copy.
// It terminates because every pass makes the string strictly shorter.
static void strip_copy_suffix(char *name) {
    for (;;) {
        size_t n = std::strlen(name);
        if (n < 4 || name[n - 1] != ')') return;
        size_t i = n - 2;
        if (name[i] < '0' || name[i] > '9') return;      // "(  )" or "(a)" is a name
        while (i > 0 && name[i] >= '0' && name[i] <= '9') --i;
        if (name[i] != '(') return;
        if (i == 0 || name[i - 1] != ' ') return;        // "Box(2)" is somebody's name
        name[i - 1] = 0;
    }
}

static void make_unique_name(dai_doc *d, dai_node_desc *desc, dai_node parent) {
    if (!desc->name[0]) return;
    char base[DAI_NODE_NAME_MAX];
    std::snprintf(base, sizeof(base), "%s", desc->name);
    strip_copy_suffix(base);
    if (!base[0]) std::snprintf(base, sizeof(base), "%s", desc->name);   // "(2)" alone
    // The loop must NOT run to a thousand silently: a load that mis-parses a
    // name would spin here forever and the editor would look "dead" on start
    // with a white window, which is exactly the bug it just had. Give up after
    // a sane count and keep the base name - a duplicate is a warning, not a hang.
    for (int suffix = 0; suffix < 1000; ++suffix) {
        char want[DAI_NODE_NAME_MAX];
        if (suffix == 0) std::snprintf(want, sizeof(want), "%s", base);
        else             std::snprintf(want, sizeof(want), "%s (%d)", base, suffix);
        bool taken = false;
        for (auto &kv : d->nodes) {
            if (!kv.second.alive) continue;
            if (kv.second.d.parent != parent) continue;      // uniqueness is PER LEVEL
            if (std::strcmp(kv.second.d.name, want) == 0) { taken = true; break; }
        }
        if (!taken) {
            std::snprintf(desc->name, sizeof(desc->name), "%s", want);
            return;
        }
    }
    // Give up with the base name rather than hang the editor's startup.
    std::snprintf(desc->name, sizeof(desc->name), "%s", base);
}

dai_node dai_doc_add(dai_doc *d, const dai_node_desc *desc) {
    if (!d || !desc) return DAI_INVALID_NODE;
    if (desc->parent != DAI_INVALID_NODE && !find(d, desc->parent)) return DAI_INVALID_NODE;

    dai_node_desc unique = *desc;
    make_unique_name(d, &unique, desc->parent);
    desc = &unique;

    AutoTx tx(d, "Add");
    dai_node id = d->next_id++;
    touch(d, id);
    Node n;
    n.d = *desc;
    n.d.name[DAI_NODE_NAME_MAX - 1] = 0;
    n.d.asset[sizeof(n.d.asset) - 1] = 0;
    n.alive = true;
    n.rev = ++d->rev_counter;
    d->nodes[id] = n;
    structure_changed(d);
    return id;
}

dai_node dai_doc_add_at(dai_doc *d, dai_node id, const dai_node_desc *desc) {
    if (!d || !desc || id == DAI_INVALID_NODE || find(d, id)) return DAI_INVALID_NODE;
    if (desc->parent != DAI_INVALID_NODE && !find(d, desc->parent)) return DAI_INVALID_NODE;
    Node &n = d->nodes[id];
    n.d = *desc;
    n.alive = true;
    n.rev = ++d->rev_counter;
    d->revision++;
    d->lamp_revision++;
    structure_changed(d);
    return id;
}

void dai_doc_purge(dai_doc *d) {
    if (!d || d->tx_depth != 0) return;
    d->undo.clear();
    d->redo.clear();
    for (auto it = d->nodes.begin(); it != d->nodes.end();)
        it = it->second.alive ? std::next(it) : d->nodes.erase(it);
    structure_changed(d);
}

dai_result dai_doc_remove(dai_doc *d, dai_node n) {
    if (!find(d, n)) return DAI_ERR_NOT_FOUND;
    AutoTx tx(d, "Delete");

    // Collect the subtree first; deleting while walking children invalidates
    // the walk, and a child left behind would be an orphan pointing at a dead
    // parent - which is exactly the kind of thing undo cannot repair later.
    std::vector<dai_node> doomed{ n };
    for (size_t i = 0; i < doomed.size(); ++i) {
        const std::vector<dai_node> &children = children_of(d, doomed[i]);
        doomed.insert(doomed.end(), children.begin(), children.end());
    }

    for (dai_node id : doomed) {
        touch(d, id);
        Node &node = d->nodes[id];
        node.alive = false;
        node.rev = ++d->rev_counter;
    }
    structure_changed(d);
    return DAI_OK;
}

dai_result dai_doc_get(const dai_doc *d, dai_node n, dai_node_desc *out) {
    const Node *node = find(d, n);
    if (!node || !out) return DAI_ERR_NOT_FOUND;
    *out = node->d;
    return DAI_OK;
}

const dai_node_desc *dai_doc_peek(const dai_doc *d, dai_node n) {
    const Node *node = find(d, n);
    return node ? &node->d : nullptr;
}

dai_result dai_doc_set(dai_doc *d, dai_node n, const dai_node_desc *desc) {
    Node *node = find(d, n);
    if (!node || !desc) return DAI_ERR_NOT_FOUND;
    if (desc->parent != DAI_INVALID_NODE) {
        if (!find(d, desc->parent)) return DAI_ERR_INVALID_ARG;
        if (is_descendant(d, desc->parent, n)) return DAI_ERR_INVALID_ARG;   // no cycles
    }
    if (same_record(node->d, *desc)) return DAI_OK;

    dai_node_desc fixed = *desc;
    // A rename obeys the same rule as a create: no two siblings share a name.
    // Only when the name actually changed and actually collides - every
    // property edit passes through here, and "Box" staying "Box" is not a
    // collision with itself.
    if (fixed.name[0] && std::strcmp(fixed.name, node->d.name) != 0) {
        bool clash = false;
        for (auto &kv : d->nodes) {
            if (!kv.second.alive || kv.first == n) continue;
            if (kv.second.d.parent != desc->parent) continue;
            if (std::strcmp(kv.second.d.name, fixed.name) == 0) { clash = true; break; }
        }
        if (clash) make_unique_name(d, &fixed, desc->parent);
    }

    AutoTx tx(d, "Edit");
    touch(d, n);
    fixed.name[DAI_NODE_NAME_MAX - 1] = 0;
    fixed.asset[sizeof(fixed.asset) - 1] = 0;
    if (fixed.parent != node->d.parent || std::strcmp(fixed.name, node->d.name) != 0) structure_changed(d);
    if (fixed.light != node->d.light) d->lamp_revision++;
    node->d = fixed;
    bump_subtree(d, n);
    return DAI_OK;
}

dai_result dai_doc_set_parent(dai_doc *d, dai_node n, dai_node parent) {
    Node *node = find(d, n);
    if (!node) return DAI_ERR_NOT_FOUND;
    dai_node_desc rec = node->d;
    rec.parent = parent;
    AutoTx tx(d, "Reparent");
    return dai_doc_set(d, n, &rec);
}

int dai_doc_valid(const dai_doc *d, dai_node n) { return find(d, n) != nullptr; }

// -------------------------------------------------------------- transforms

dai_result dai_doc_world_transform(const dai_doc *d, dai_node n,
                                   dai_vec3 *pos, dai_quat *rot, dai_vec3 *scale) {
    const Node *node = find(d, n);
    if (!node) return DAI_ERR_NOT_FOUND;

    // Walk up to the root, then compose downwards.
    std::vector<const Node *> chain;
    const Node *cur = node;
    uint32_t guard = (uint32_t)d->nodes.size() + 1;
    while (cur && guard--) {
        chain.push_back(cur);
        cur = find(d, cur->d.parent);
    }
    dai_vec3 p{ 0, 0, 0 }, s{ 1, 1, 1 };
    dai_quat r{ 0, 0, 0, 1 };
    for (size_t i = chain.size(); i-- > 0; ) {
        const dai_node_desc &l = chain[i]->d;
        dai_vec3 scaled{ l.position.x * s.x, l.position.y * s.y, l.position.z * s.z };
        dai_vec3 rotated = qrot(r, scaled);
        p = { p.x + rotated.x, p.y + rotated.y, p.z + rotated.z };
        r = qmul(r, l.rotation);
        s = { s.x * l.scale.x, s.y * l.scale.y, s.z * l.scale.z };
    }
    if (pos) *pos = p;
    if (rot) *rot = r;
    if (scale) *scale = s;
    return DAI_OK;
}

dai_result dai_doc_move(dai_doc *d, dai_node n, const dai_vec3 *position, const dai_quat *rotation) {
    Node *node = find(d, n);
    if (!node) return DAI_ERR_NOT_FOUND;
    dai_node_desc &rec = node->d;
    const bool moves = position && std::memcmp(position, &rec.position, sizeof(rec.position)) != 0;
    const bool turns = rotation && std::memcmp(rotation, &rec.rotation, sizeof(rec.rotation)) != 0;
    if (!moves && !turns) return DAI_OK;
    if (d->tx_depth > 0) touch(d, n);           // somebody else's step has to take this back as well
    if (moves) rec.position = *position;
    if (turns) rec.rotation = *rotation;
    bump_subtree(d, n);
    d->revision++;
    return DAI_OK;
}

dai_result dai_doc_set_world_position(dai_doc *d, dai_node n, dai_vec3 world_pos) {
    Node *node = find(d, n);
    if (!node) return DAI_ERR_NOT_FOUND;
    dai_vec3 pp{ 0, 0, 0 }, ps{ 1, 1, 1 };
    dai_quat pr{ 0, 0, 0, 1 };
    if (node->d.parent != DAI_INVALID_NODE)
        dai_doc_world_transform(d, node->d.parent, &pp, &pr, &ps);

    dai_vec3 rel{ world_pos.x - pp.x, world_pos.y - pp.y, world_pos.z - pp.z };
    dai_vec3 local = qrot(qconj(pr), rel);
    dai_node_desc rec = node->d;
    rec.position = { local.x / (ps.x != 0 ? ps.x : 1.0f),
                     local.y / (ps.y != 0 ? ps.y : 1.0f),
                     local.z / (ps.z != 0 ? ps.z : 1.0f) };
    return dai_doc_set(d, n, &rec);
}

dai_result dai_doc_set_world_rotation(dai_doc *d, dai_node n, dai_quat world_rot) {
    Node *node = find(d, n);
    if (!node) return DAI_ERR_NOT_FOUND;
    dai_quat pr{ 0, 0, 0, 1 };
    if (node->d.parent != DAI_INVALID_NODE)
        dai_doc_world_transform(d, node->d.parent, nullptr, &pr, nullptr);
    dai_node_desc rec = node->d;
    rec.rotation = qmul(qconj(pr), world_rot);
    return dai_doc_set(d, n, &rec);
}

} // extern "C"
