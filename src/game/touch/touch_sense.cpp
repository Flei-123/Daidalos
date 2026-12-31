// Turns the physics' contacts into touches, and only the ones worth noticing: a
// hit is a NEW contact with speed behind it, so a pile at rest stays silent.
#include "touch.hpp"

#include "../game_state.hpp"
#include "dai_query.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace daigame {
namespace {

const uint32_t MAX_CONTACTS = 512;
const float HIT_SPEED = 0.6f;          // m/s; a body settling under gravity stays below this
const float SLIDE_SPEED = 0.9f;
const float ROLL_SPEED = 0.6f;
const float ROLL_SLIP = 0.4f;          // of the centre's speed, else it skids
const uint64_t APART_TICKS = 8;        // contacts flicker: shorter gaps are the same contact
const uint64_t AGAIN_TICKS = 6;        // between two hits of one pair
const uint64_t DRAG_TICKS = 12;        // between two slide or roll sounds of one pair
const float BUDGET_PER_TICK = 0.6f;    // about 36 touches a second for the whole scene
const float BUDGET_MOST = 6.0f;
const uint64_t STEER_TICKS = 3;        // one write is a throw, writes that keep coming are steering

dai_vec3 minus(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
dai_vec3 plus(dai_vec3 a, dai_vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
float dot(dai_vec3 a, dai_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(dai_vec3 a) { return std::sqrt(dot(a, a)); }
dai_vec3 cross(dai_vec3 a, dai_vec3 b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

struct Side {
    dai_node node = DAI_INVALID_NODE;
    dai_vec3 center{};
    BodyMotion motion;

    dai_vec3 velocity_at(dai_vec3 point) const {
        return plus(motion.linear, cross(motion.angular, minus(point, center)));
    }
};

BodyMotion motion_of(dai_body body) {
    BodyMotion m;
    if (body) dai_body_get_velocity(state().world, body, &m.linear, &m.angular);
    return m;
}

struct Bodies {
    std::unordered_map<dai_body, dai_node> nodes;

    Bodies() {
        State &g = state();
        for (dai_node n : all_nodes(g.doc)) {
            const dai_entity e = dai_doc_sync_entity(g.sync, n);
            if (e) nodes.emplace(dai_scene_body(g.scene, e), n);
        }
    }

    // `before`: the velocity of the tick before, what the body flew in with.
    Side side(dai_body body, bool before) const {
        Side out;
        if (!body) return out;
        const auto found = nodes.find(body);
        if (found != nodes.end()) out.node = found->second;
        dai_transform t{};
        if (dai_body_get(state().world, body, &t) == DAI_OK) out.center = t.position;
        const auto known = state().run.touch.motion.find(body);
        out.motion = before && known != state().run.touch.motion.end() ? known->second : motion_of(body);
        return out;
    }
};

float strength_of(float speed, float impulse) {
    const float fast = std::min(1.0f, speed / 7.0f), heavy = std::min(1.0f, std::sqrt(impulse / 300.0f));
    return std::max(0.1f, 0.6f * fast + 0.4f * heavy);
}

bool rolls(const Side &s, dai_vec3 point) {
    const float speed = length(s.motion.linear);
    return speed > ROLL_SPEED && length(s.motion.angular) > 1.0f && length(s.velocity_at(point)) < ROLL_SLIP * speed;
}

bool steered(dai_body body, uint64_t now) {
    const auto &all = state().run.touch.steered;
    const auto found = all.find(body);
    return found != all.end() && now - found->second < STEER_TICKS;
}

// Figures scrape along the floor all the time and bump into each other: that is their scripts' sound.
bool walking(const dai_contact &c, TouchKind kind, uint64_t now) {
    const bool a = steered(c.a, now), b = steered(c.b, now);
    return kind == TouchKind::HIT ? a && b : a || b;
}

// false: nothing to notice.
bool judge(const dai_contact &c, const Bodies &bodies, TouchPair *pair, uint64_t now, Touch *t) {
    const bool fresh = !pair->seen || now - pair->seen > APART_TICKS;
    if (fresh) pair->since = now;
    pair->seen = now;
    if (!fresh && (now - pair->since < 3 || now - pair->sounded < DRAG_TICKS)) return false;
    if (fresh && pair->sounded && now - pair->sounded < AGAIN_TICKS) return false;
    const Side a = bodies.side(c.a, fresh), b = bodies.side(c.b, fresh);
    const dai_vec3 relative = minus(a.velocity_at(c.point), b.velocity_at(c.point));
    const float into = dot(relative, c.normal);
    const float along = length(minus(relative, { c.normal.x * into, c.normal.y * into, c.normal.z * into }));
    if (fresh) {
        if (std::fabs(into) < HIT_SPEED) return false;
        t->kind = TouchKind::HIT;
        t->speed = std::fabs(into);
    } else if (rolls(a, c.point) || rolls(b, c.point)) {
        t->kind = TouchKind::ROLL;
        t->speed = std::max(length(a.motion.linear), length(b.motion.linear));
    } else if (along > SLIDE_SPEED) {
        t->kind = TouchKind::SLIDE;
        t->speed = along;
    } else {
        return false;
    }
    if (walking(c, t->kind, now)) return false;
    t->a = a.node;
    t->b = b.node;
    t->point = c.point;
    t->normal = c.normal;
    t->impulse = c.impulse;
    t->strength = strength_of(t->speed, t->kind == TouchKind::HIT ? c.impulse : 0);
    return true;
}

struct Wishes {
    Matter matter;
    float sound, effect;
};

Wishes wishes_of(dai_node node) {
    State &g = state();
    const dai_node_desc *r = dai_doc_peek(g.doc, node);
    // a terrain node is the ground itself, not a thing with a material of its own
    if (r && !r->terrain)
        return { matter_of(r->touch_material, r->materials, r->name, Matter::WOOD), r->touch_sound, r->touch_effect };
    // the world is the ground: snow where the terrain carries it
    for (dai_node n : all_nodes(g.doc))
        if ((r = dai_doc_peek(g.doc, n)) && r->terrain)
            return { r->terrain_snow > 0 ? Matter::SNOW : Matter::EARTH, 1, 1 };
    return { Matter::STONE, 1, 1 };
}

dai_environment environment_of_scene() {
    State &g = state();
    dai_environment env = dai_environment_default();
    for (dai_node n : all_nodes(g.doc)) {
        const dai_node_desc *r = dai_doc_peek(g.doc, n);
        if (!r || !r->environment[0]) continue;
        dai_environment_parse(r->environment, &env, nullptr, 0);
        break;
    }
    return env;
}

void remember_motion(const Bodies &bodies) {
    std::map<dai_body, BodyMotion> &motion = state().run.touch.motion;
    motion.clear();
    for (const auto &entry : bodies.nodes) motion.emplace(entry.first, motion_of(entry.first));
}

}  // namespace

void allow_touch(Touch *t) {
    const Wishes a = wishes_of(t->a), b = wishes_of(t->b);
    const dai_environment env = environment_of_scene();
    t->matter = matter_of_pair(a.matter, b.matter);
    t->sound = a.sound * b.sound * env.touch_sound;
    t->effect = a.effect * b.effect * env.touch_effect;
}

Matter matter_of_node(dai_node node) { return wishes_of(node).matter; }

Touch step_touch(dai_node walker, dai_vec3 foot) {
    const float PROBE_UP = 0.4f, DEPTH = 1.5f;
    std::vector<dai_body> ignored;
    bodies_under(walker, &ignored);
    const dai_ray_filter filter{ ignored.data(), (uint32_t)ignored.size(), 1 };
    dai_ray_hit hit{};
    Touch t;
    t.kind = TouchKind::STEP;
    t.a = walker;
    t.point = foot;
    if (dai_raycast_filtered(state().world, { foot.x, foot.y + PROBE_UP, foot.z }, { 0, -1, 0 }, DEPTH, &filter, &hit)) {
        const Bodies bodies;
        const auto found = bodies.nodes.find(hit.body);
        if (found != bodies.nodes.end()) t.b = found->second;
        t.point = hit.point;
    }
    const Wishes ground = wishes_of(t.b), own = wishes_of(walker);
    t.matter = ground.matter;
    t.sound = ground.sound * own.sound * environment_of_scene().touch_sound;
    t.strength = 0.5f;
    return t;
}

std::vector<Touch> sense_touches() {
    State &g = state();
    TouchMemory &memory = g.run.touch;
    std::vector<dai_contact> contacts(MAX_CONTACTS);
    contacts.resize(std::min(dai_poll_contacts(g.world, contacts.data(), MAX_CONTACTS), MAX_CONTACTS));
    memory.budget = std::min(BUDGET_MOST, memory.budget + BUDGET_PER_TICK);
    std::vector<Touch> out;
    const uint64_t now = run_tick() + 1;
    const Bodies bodies;
    for (const dai_contact &c : contacts) {
        TouchPair &pair = memory.pairs[std::minmax(c.a, c.b)];     // one landing may name them either way round
        Touch t;
        if (!judge(c, bodies, &pair, now, &t)) continue;
        allow_touch(&t);
        if (t.sound <= 0 && t.effect <= 0) continue;
        pair.sounded = now;
        out.push_back(t);
    }
    std::stable_sort(out.begin(), out.end(), [](const Touch &a, const Touch &b) { return a.strength > b.strength; });
    out.resize(std::min(out.size(), (size_t)memory.budget));
    memory.budget -= (float)out.size();
    remember_motion(bodies);
    return out;
}

void note_steered(dai_body body) { state().run.touch.steered[body] = run_tick() + 1; }

void update_touches() {
    const std::vector<Touch> touches = sense_touches();
    sound_touches(touches);
    burst_touches(touches);
    burst_touches(wheel_touches());
}

}  // namespace daigame
