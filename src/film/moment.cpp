#include "moment.hpp"

#include "follow.hpp"
#include "staging.hpp"

#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>

namespace daifilm {
namespace {

std::string number_text(const std::vector<float> &v) {
    std::string out;
    char part[32];
    for (float n : v) {
        std::snprintf(part, sizeof(part), "%s%.6g", out.empty() ? "" : ",", n);
        out += part;
    }
    return out;
}

std::string value_text(const Binding &b, double local) {
    return b.word_valued ? b.word(local) : number_text(b.numbers(local, node_place));
}

// The pairs of `text` without those of `keys`.
std::string without(const std::string &text, const std::vector<std::string> &keys) {
    std::istringstream in(text);
    std::string pair, out;
    while (in >> pair) {
        bool named = false;
        for (const std::string &key : keys) named |= pair.compare(0, key.size() + 1, key + "=") == 0;
        if (!named) out += (out.empty() ? "" : " ") + pair;
    }
    return out;
}

void write_environment(const std::vector<Binding> &bindings, const std::string &environment, double local) {
    std::vector<std::string> keys;
    std::string pairs;
    dai_node node = DAI_INVALID_NODE;
    for (const Binding &b : bindings) {
        if (b.kind != TargetKind::ENVIRONMENT) continue;
        const std::string value = value_text(b, local);
        node = b.node;
        keys.push_back(b.name);
        if (!value.empty()) pairs += " " + b.name + "=" + value;
    }
    if (node) daigame::write_property_word(node, "environment", without(environment, keys) + pairs);
}

// Whether the author said when in its clip a node is, or how fast the clip runs.
bool timed(const std::vector<Binding> &bindings, dai_node node) {
    for (const Binding &b : bindings)
        if (b.node == node && (b.kind == TargetKind::CLIP_TIME || b.kind == TargetKind::CLIP_SPEED) &&
            (b.track || !b.pulses.empty()))
            return true;
    return false;
}

// Somebody who walks as a shot begins was already walking through its warmup, or he would
// set off in the first picture: the way is carried back at the pace it starts with.
void walk_in(const std::vector<Binding> &bindings, const Binding &place, double lead, std::vector<float> *value) {
    const double LOOK_AHEAD = 0.1, MOVING = 0.05;
    if (lead >= 0 || place.name != "transform.position" || timed(bindings, place.node)) return;
    bool walks = false;
    for (const Binding &b : bindings)
        if (b.node == place.node && b.kind == TargetKind::CLIP) walks = daigame::clip_travel(b.node, b.word(0)) > 0;
    if (!walks) return;
    const std::vector<float> from = place.numbers(0, node_place), to = place.numbers(LOOK_AHEAD, node_place);
    if (from.size() < 3 || to.size() < 3 || std::hypot(to[0] - from[0], to[2] - from[2]) < MOVING * LOOK_AHEAD) return;
    for (int i = 0; i < 3; ++i) (*value)[i] = from[i] + (float)((to[i] - from[i]) * lead / LOOK_AHEAD);
}

// A change to the document (a new asset above all) may rebuild a node from it and
// drop the pose it has in the running game. So everything else is written and
// synced first, transforms are laid on afterwards.
// `lead` is the time before the first picture (<= 0), only a walk uses it.
void write_properties(const std::vector<Binding> &bindings, double local, double lead, bool transforms) {
    for (const Binding &b : bindings) {
        if (b.kind != TargetKind::PROPERTY || (!b.track && b.pulses.empty())) continue;
        if ((b.name.rfind("transform.", 0) == 0) != transforms) continue;
        if (b.word_valued) {
            daigame::write_property_word(b.node, b.name, b.word(local));
            continue;
        }
        std::vector<float> v = b.numbers(local, node_place);
        v.resize(3, 0.0f);
        walk_in(bindings, b, lead, &v);
        daigame::write_property(b.node, b.name, v.data());
    }
}

// The value of another track on the same node, `fallback` without one.
float clip_setting(const std::vector<Binding> &bindings, dai_node node, TargetKind kind, double local, float fallback) {
    for (const Binding &b : bindings)
        if (b.node == node && b.kind == kind) return b.numbers(local, node_place)[0];
    return fallback;
}

void write_clips(const std::vector<Binding> &bindings, double local, double simulated) {
    for (const Binding &b : bindings) {
        if (b.kind != TargetKind::CLIP) continue;
        const float run = (float)simulated * clip_setting(bindings, b.node, TargetKind::CLIP_SPEED, local, 1.0f);
        const float seconds = clip_setting(bindings, b.node, TargetKind::CLIP_TIME, local, run);
        daigame::set_pose(b.node, b.word(local), seconds);
        if (timed(bindings, b.node)) daigame::keep_clip_time(b.node);
        std::string before;
        double since = 0;
        const float fade = clip_setting(bindings, b.node, TargetKind::CLIP_FADE, local, CLIP_FADE_SECONDS);
        if (b.previous_word(local, &before, &since) && since < fade) {
            const float at_switch = seconds - (float)since;
            daigame::fade_from(b.node, before, at_switch, at_switch, (float)since, fade);
        }
        for (const Binding &other : bindings)
            if (other.node == b.node && other.kind == TargetKind::CLIP_UPPER && other.word(local) != NO_CLIP)
                daigame::set_upper(b.node, other.word(local), run);
    }
}

}  // namespace

bool node_place(const std::string &name, float out[3]) {
    const dai_node node = dai_doc_find(daigame::document(), name.c_str());
    dai_vec3 position{};
    if (!node || !daigame::live_transform(node, &position, nullptr)) return false;
    out[0] = position.x;
    out[1] = position.y;
    out[2] = position.z;
    return true;
}

bool shown_place(const std::string &name, float out[3]) {
    const dai_node node = dai_doc_find(daigame::document(), name.c_str());
    dai_vec3 position{};
    if (!node || !daigame::shown_transform(node, &position, nullptr)) return false;
    out[0] = position.x;
    out[1] = position.y;
    out[2] = position.z;
    return true;
}

std::string subject_of(const Shot &shot) {
    if (!shot.subject.empty()) return shot.subject;
    for (const Track &track : shot.tracks) {
        if (track.target == "cam.target" && track.keys[0].value.follows_node) return track.keys[0].value.word;
        if (track.target == "cam.follow") return track.keys[0].value.word;
    }
    return "";
}

std::vector<dai_node> watched_nodes(const Shot &shot, const std::vector<Binding> &bindings) {
    std::set<std::string> names{ subject_of(shot) };
    if (shot.frame)
        for (const std::string &name : shot.frame->subjects) names.insert(name.substr(0, name.find('.')));
    for (const direction::LightSpec &light : shot.lights) names.insert(light.subject.substr(0, light.subject.find('.')));
    for (const Binding &b : bindings) {
        if (b.kind != TargetKind::CAMERA || !b.track) continue;
        for (const Key &key : b.track->keys)
            for (const std::string &name : comma_names(key.value.word)) names.insert(name);
    }
    std::vector<dai_node> nodes;
    for (const std::string &name : names)       // some are words, as "low" of cam.move
        if (const dai_node node = dai_doc_find(daigame::document(), name.c_str())) nodes.push_back(node);
    return nodes;
}

std::string environment_of(const std::vector<Binding> &bindings) {
    for (const Binding &b : bindings) {
        dai_node_desc r{};
        if (b.kind == TargetKind::ENVIRONMENT && dai_doc_get(daigame::document(), b.node, &r) == DAI_OK)
            return r.environment;
    }
    return "";
}

void apply_bindings(const std::vector<Binding> &bindings, const std::string &environment, double local,
                    double simulated) {
    const double lead = std::min(local, 0.0);
    local = std::max(local, 0.0);
    // Only what the film poses itself: a behaviour's figure or tentacle keeps its pose.
    for (const Binding &b : bindings)
        if (b.kind == TargetKind::CLIP) daigame::clear_pose(b.node);
    write_properties(bindings, local, lead, false);
    daigame::show_changes();
    write_properties(bindings, local, lead, true);
    write_clips(bindings, local, simulated);
    // last, so that it aims from where the node has just been put
    for (const Binding &b : bindings) {
        if (b.kind != TargetKind::AIM || !b.track) continue;
        const std::vector<float> point = b.numbers(local, node_place);
        daigame::aim_node(b.node, point.data());
    }
    write_environment(bindings, environment, local);
    daigame::show_changes();
}

std::string effect_values(const std::vector<Binding> &bindings, double local) {
    std::string text;
    for (const Binding &b : bindings) {
        if (b.kind != TargetKind::EFFECT) continue;
        const bool word = b.track && b.track->keys[0].value.numbers.empty();
        const std::vector<float> v = word ? std::vector<float>() : b.numbers(local, node_place);
        if (!word && v.empty()) continue;
        text += " " + b.name + "=" + (word ? b.word(local) : number_text(v));
    }
    return text;
}

}  // namespace daifilm
