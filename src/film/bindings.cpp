#include "bindings.hpp"

#include "dai_effects.h"
#include "dai_environment.h"
#include "staging.hpp"

#include <algorithm>
#include <cstring>

namespace daifilm {
namespace {

const char *const CAMERA_NAMES[] = { "eye", "target", "follow", "move", "frame", "fov", "lens", "roll", "shift", "focus", "near", "far",
                                     "shake", "shake_rate", "seed", "orbit", "angle", "radius", "height", "space" };

bool one_of(const std::string &name, const char *const *list, size_t n) {
    return std::any_of(list, list + n, [&](const char *entry) { return name == entry; });
}

bool effect_name(const std::string &name) {
    for (uint32_t i = 0; const char *key = dai_effects_key(i); ++i)
        if (name == key) return true;
    return name == "quality";
}

// "key=value" of a scene's environment text, "" when it does not name it.
std::string environment_value(const std::string &text, const std::string &key) {
    const std::string wanted = " " + key + "=", spaced = " " + text;
    const size_t at = spaced.find(wanted);
    if (at == std::string::npos) return "";
    const size_t from = at + wanted.size();
    return spaced.substr(from, spaced.find(' ', from) - from);
}

dai_node environment_node() {
    const dai_doc *doc = daigame::document();
    std::vector<dai_node> ids(dai_doc_count(doc));
    if (!ids.empty()) dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    for (dai_node n : ids) {
        dai_node_desc r{};
        if (dai_doc_get(doc, n, &r) == DAI_OK && r.environment[0]) return n;
    }
    return DAI_INVALID_NODE;
}

bool bind_environment(Binding *b, std::string *why) {
    b->node = environment_node();
    dai_node_desc r{};
    if (!b->node || dai_doc_get(daigame::document(), b->node, &r) != DAI_OK) {
        *why = "the scene has no node with an environment";
        return false;
    }
    const std::string text = environment_value(r.environment, b->name);
    std::vector<float> numbers;
    size_t at = 0;
    for (std::string part; at <= text.size() && !text.empty(); ) {
        const size_t comma = std::min(text.find(',', at), text.size());
        char *end = nullptr;
        part = text.substr(at, comma - at);
        numbers.push_back(std::strtof(part.c_str(), &end));
        if (*end) { numbers.clear(); b->base_word = text; b->word_valued = true; break; }
        at = comma + 1;
    }
    b->base = numbers;
    return true;
}

// "Lamp.light.intensity": the longest leading part that is a node's name.
bool bind_node(const std::string &target, Binding *b, std::string *why) {
    for (size_t dot = target.rfind('.'); dot != std::string::npos && dot > 0; dot = target.rfind('.', dot - 1)) {
        const dai_node node = dai_doc_find(daigame::document(), target.substr(0, dot).c_str());
        if (!node) continue;
        b->node = node;
        b->name = target.substr(dot + 1);
        if (b->name == "anim" || b->name == "anim_upper") {
            b->kind = b->name == "anim" ? TargetKind::CLIP : TargetKind::CLIP_UPPER;
            return true;
        }
        if (b->name == "anim_speed" || b->name == "anim_time" || b->name == "anim_fade") {
            b->kind = b->name == "anim_speed" ? TargetKind::CLIP_SPEED
                      : b->name == "anim_time" ? TargetKind::CLIP_TIME : TargetKind::CLIP_FADE;
            if (b->kind == TargetKind::CLIP_SPEED) b->base = { 1.0f };
            if (b->kind == TargetKind::CLIP_FADE) b->base = { CLIP_FADE_SECONDS };
            return true;
        }
        if (b->name == "aim") {
            b->kind = TargetKind::AIM;
            b->base = { 0, 0, 0 };      // a point, only ever set by a track
            return true;
        }
        float value[3] = { 0, 0, 0 };
        const daigame::PropertyKind kind = daigame::read_property(node, b->name, value, &b->base_word);
        if (kind == daigame::PropertyKind::NONE) {
            *why = "unknown property '" + b->name + "' (names as in scene.set)";
            return false;
        }
        b->word_valued = kind == daigame::PropertyKind::WORD;
        if (kind == daigame::PropertyKind::NUMBER) b->base = { value[0] };
        if (kind == daigame::PropertyKind::VECTOR) b->base = { value[0], value[1], value[2] };
        return true;
    }
    *why = "no node of the scene begins '" + target + "' (cam., fx., env. or <node>.<property>)";
    return false;
}

bool bind_target(const std::string &target, Binding *b, std::string *why) {
    const size_t dot = target.find('.');
    const std::string head = target.substr(0, dot), tail = target.substr(dot + 1);
    b->name = tail;
    if (head == "cam") {
        b->kind = TargetKind::CAMERA;
        if (one_of(tail, CAMERA_NAMES, sizeof(CAMERA_NAMES) / sizeof(CAMERA_NAMES[0]))) return true;
        *why = "unknown camera value '" + tail + "'";
        return false;
    }
    if (head == "fx") {
        b->kind = TargetKind::EFFECT;
        if (effect_name(tail)) return true;
        *why = "unknown effect '" + tail + "' (docs/RENDERING.md)";
        return false;
    }
    if (head == "env") {
        b->kind = TargetKind::ENVIRONMENT;
        return bind_environment(b, why);
    }
    return bind_node(target, b, why);
}

bool names_effect(const std::string &target) { return target.compare(0, 3, "fx.") == 0; }

bool names_node(const std::string &target) {
    for (size_t dot = target.rfind('.'); dot != std::string::npos && dot > 0; dot = target.rfind('.', dot - 1))
        if (dai_doc_find(daigame::document(), target.substr(0, dot).c_str())) return true;
    return false;
}

// The film block's tracks on the scene simply do not reach a footage shot; the
// shot's own would be a mistake.
bool only_effects(const Shot &shot, std::string *error) {
    const auto refuse = [&](const std::string &target, int line) {
        if (names_effect(target)) return false;
        *error = "line " + std::to_string(line) + ": a footage shot takes only fx.* tracks, not '" + target + "'";
        return true;
    };
    for (const Track &track : shot.tracks)
        if (refuse(track.target, track.line)) return false;
    for (const Pulse &pulse : shot.pulses)
        if (refuse(pulse.target, pulse.line)) return false;
    return true;
}

struct Builder {
    std::vector<Binding> *out;
    std::vector<std::string> targets;
    bool effects_only = false;      // of a footage shot

    Binding *find(const std::string &target) {
        for (size_t i = 0; i < targets.size(); ++i)
            if (targets[i] == target) return &(*out)[i];
        return nullptr;
    }

    Binding *get(const std::string &target, int line, std::string *error) {
        if (Binding *known = find(target)) return known;
        Binding b;
        std::string why;
        if (!bind_target(target, &b, &why)) {
            *error = "line " + std::to_string(line) + ": " + why;
            return nullptr;
        }
        targets.push_back(target);
        out->push_back(std::move(b));
        return &out->back();
    }

    bool add_lane(const Lane &lane, double shift, std::string *error) {
        for (const Track &track : lane.tracks) {
            if (effects_only && !names_effect(track.target)) continue;
            if (track.if_there && !names_node(track.target)) continue;
            Binding *b = get(track.target, track.line, error);
            if (!b) return false;
            b->track = &track;
            b->track_shift = shift;
        }
        for (const Pulse &pulse : lane.pulses) {
            if (effects_only && !names_effect(pulse.target)) continue;
            Binding *b = get(pulse.target, pulse.line, error);
            if (!b) return false;
            // a pulse needs a number to add to
            const bool free = b->kind == TargetKind::CAMERA || b->kind == TargetKind::EFFECT;
            if (!free && !b->track && b->base.size() != pulse.amount.size()) {
                *error = "line " + std::to_string(pulse.line) + ": '" + pulse.target +
                         "' has no value of that size to pulse on: give it a track or set it in the scene";
                return false;
            }
            b->pulses.push_back({ &pulse, shift });
        }
        return true;
    }
};

// Words and numbers must not be mixed up: a track of words on a number would
// write zeros into the scene.
bool check_values(const std::vector<Binding> &bindings, std::string *error) {
    for (const Binding &b : bindings) {
        if (!b.track || b.kind == TargetKind::CAMERA) continue;
        const bool words = b.kind == TargetKind::CLIP || b.kind == TargetKind::CLIP_UPPER || (b.kind == TargetKind::PROPERTY && b.word_valued) ||
                           (b.kind == TargetKind::EFFECT && b.track->keys[0].value.numbers.empty());
        for (const Key &key : b.track->keys) {
            const size_t size = key.value.numbers.size();
            const bool fits = key.value.follows_node ? b.base.size() == 3
                              : words ? size == 0
                              : size && (b.base.empty() || size == b.base.size());
            if (fits) continue;
            *error = "line " + std::to_string(b.track->line) + ": '" + b.track->target + "' takes " +
                     (words ? std::string("a word") : std::to_string(std::max<size_t>(1, b.base.size())) + " number(s)");
            return false;
        }
    }
    return true;
}

}  // namespace

std::vector<float> Binding::numbers(double time, const NodePlace &place) const {
    std::vector<float> out = base;
    if (track) sample_track(*track, time + track_shift, place, &out);
    for (const auto &entry : pulses) {
        const float level = pulse_level(*entry.first, time + entry.second);
        if (out.size() < entry.first->amount.size()) out.resize(entry.first->amount.size(), 0.0f);
        for (size_t i = 0; i < entry.first->amount.size(); ++i) out[i] += entry.first->amount[i] * level;
    }
    return out;
}

bool Binding::previous_word(double time, std::string *word, double *since) const {
    if (!track) return false;
    const double at = time + track_shift;
    for (size_t i = track->keys.size(); i-- > 1;) {
        const Key &key = track->keys[i], &before = track->keys[i - 1];
        if (key.time > at || key.value.word == before.value.word) continue;
        *word = before.value.word;
        *since = at - key.time;
        return true;
    }
    return false;
}

std::string Binding::word(double time) const {
    return track ? sample_word(*track, time + track_shift) : base_word;
}

bool bind_shot(const Film &film, const Shot &shot, std::vector<Binding> *out, std::string *error) {
    out->clear();
    Builder builder{ out, {} };
    builder.effects_only = shot.footage.has_value();
    if (builder.effects_only && !only_effects(shot, error)) return false;
    return builder.add_lane(film, shot.start, error) && builder.add_lane(shot, 0, error) &&
           check_values(*out, error);
}

}  // namespace daifilm
