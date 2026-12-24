// The two settings a scene keeps as text: render effects and environment.
#include "stage.hpp"

#include "staging.hpp"

#include <cstdio>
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

std::string value_text(const Binding &b, double local, const NodePlace &place) {
    return b.word_valued ? b.word(local) : number_text(b.numbers(local, place));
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

}  // namespace

std::string Stage::effects_text(const Shot &shot, double local, float focus) const {
    std::string text = film_.effects + " " + shot.effects;
    bool antialias_named = text.find("antialias=") != std::string::npos;
    for (const Binding &b : bindings_) {
        if (b.kind != TargetKind::EFFECT) continue;
        const bool word = b.track && b.track->keys[0].value.numbers.empty();
        const std::vector<float> v = word ? std::vector<float>() : b.numbers(local, node_place);
        if (!word && v.empty()) continue;
        text += " " + b.name + "=" + (word ? b.word(local) : number_text(v));
        antialias_named |= b.name == "antialias";
    }
    char part[96];
    if (focus > 0) {
        std::snprintf(part, sizeof(part), " depth_of_field=on focus_distance=%.4g", focus);
        text += part;
    }
    // the film averages shifted pictures itself; history over many pictures
    // would make a picture depend on what was rendered before it
    if (!antialias_named) text += film_.averages_edges() ? " antialias=off" : " antialias=fxaa";
    return text;
}

void Stage::write_environment(double local) {
    std::vector<std::string> keys;
    std::string pairs;
    dai_node node = DAI_INVALID_NODE;
    for (const Binding &b : bindings_) {
        if (b.kind != TargetKind::ENVIRONMENT) continue;
        const std::string value = value_text(b, local, node_place);
        node = b.node;
        keys.push_back(b.name);
        if (!value.empty()) pairs += " " + b.name + "=" + value;
    }
    if (node) daigame::write_property_word(node, "environment", without(environment_, keys) + pairs);
}

}  // namespace daifilm
