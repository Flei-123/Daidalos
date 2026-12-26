// What a playtester may know about a running game: the things kit.usable
// announced, what was used, what is carried (store keys of include/kit/use.inl
// and inventory.inl), and whether one node can be seen from a spot.
#include "game_state.hpp"

#include "dai_json.hpp"
#include "dai_query.h"

#include <cmath>
#include <cstdlib>

namespace daigame {
namespace {

bool shared(const char *key, daijson::Document *doc) {
    const auto found = state().run.memory.find(key);
    if (found == state().run.memory.end()) return false;
    std::string error;
    return doc->parse(found->second.data(), found->second.size(), &error);
}

}  // namespace

std::vector<Usable> usables() {
    std::vector<Usable> out;
    daijson::Document doc;
    if (!shared("scene-usables", &doc)) return out;
    for (const daijson::Member &member : doc.root()->members) {
        Usable thing;
        thing.node = (dai_node)std::strtoul(member.key.c_str(), nullptr, 10);
        thing.needs = member.value->str_at("needs");
        thing.gives = member.value->str_at("gives");
        thing.hold = member.value->num_at("hold", 0);
        out.push_back(thing);
    }
    return out;
}

bool carries(const std::string &item) {
    daijson::Document doc;
    if (!shared("run-inventory", &doc)) return false;
    for (const daijson::Value *v : doc.root()->items)
        if (item == v->string()) return true;
    return false;
}

Use last_use(dai_node node) {
    Use use;
    daijson::Document doc;
    if (!shared("scene-uses", &doc)) return use;
    const daijson::Value *list = doc.root()->get("list");
    for (size_t i = 0; list && i < list->size(); ++i) {
        const daijson::Value *event = list->at(i);
        if ((dai_node)event->num_at("node", 0) != node) continue;
        use.seq = (uint64_t)event->num_at("seq", 0);
        use.locked = std::string(event->str_at("outcome")) == "locked";
    }
    return use;
}

const std::string &current_scene() { return state().scene_path; }

std::string node_name(dai_node node) {
    dai_node_desc desc{};
    if (!state().doc || dai_doc_get(state().doc, node, &desc) != DAI_OK) return std::string();
    return desc.name;
}

dai_node node_named(const std::string &name) {
    for (dai_node node : all_nodes(state().doc))
        if (name == node_name(node)) return node;
    return DAI_INVALID_NODE;
}

bool clear_line(dai_vec3 from, dai_node target, dai_node self) {
    dai_vec3 to{};
    if (!live_transform(target, &to, nullptr)) return false;
    const dai_vec3 along{ to.x - from.x, to.y - from.y, to.z - from.z };
    const float length = std::sqrt(along.x * along.x + along.y * along.y + along.z * along.z);
    std::vector<dai_body> ignored;
    bodies_under(target, &ignored);
    bodies_under(self, &ignored);
    const dai_ray_filter filter{ ignored.data(), (uint32_t)ignored.size(), 1 };
    dai_ray_hit hit{};
    return length <= 0 || !dai_raycast_filtered(state().world, from, along, length, &filter, &hit);
}

}  // namespace daigame
