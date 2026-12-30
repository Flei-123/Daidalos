// What a playtester may know about a running game: the things kit.usable
// announced, what was used, what is carried (store keys of include/kit/use.inl
// and inventory.inl), and whether one node can be seen from a spot.
#include "game_state.hpp"
#include "creature/creature.hpp"

#include "dai_json.hpp"
#include "dai_query.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace daigame {
namespace {

bool shared(const char *key, daijson::Document *doc) {
    const auto found = state().run.memory.find(key);
    if (found == state().run.memory.end()) return false;
    std::string error;
    return doc->parse(found->second.data(), found->second.size(), &error);
}

bool yes_at(const daijson::Value *object, const char *name) {
    const daijson::Value *v = object->get(name);
    return v && v->boolean;
}

// A word or a list of them.
std::vector<std::string> words_at(const daijson::Value *object, const char *name) {
    std::vector<std::string> out;
    const daijson::Value *v = object->get(name);
    if (!v) return out;
    if (v->type == daijson::Value::STRING) out.push_back(v->string());
    for (const daijson::Value *item : v->items) out.push_back(item->string());
    return out;
}

}  // namespace

std::vector<Usable> usables() {
    std::vector<Usable> out;
    daijson::Document doc;
    if (!shared("scene-usables", &doc)) return out;
    for (const daijson::Member &member : doc.root()->members) {
        Usable thing;
        thing.node = (dai_node)std::strtoul(member.key.c_str(), nullptr, 10);
        thing.needs = words_at(member.value, "needs");
        thing.gives = member.value->str_at("gives");
        thing.key = member.value->str_at("key", "e");
        thing.hold = member.value->num_at("hold", 0);
        thing.tune = member.value->str_at("tune");
        thing.range = member.value->num_at("range", 0);
        thing.hides = yes_at(member.value, "hides");
        thing.extra = yes_at(member.value, "extra");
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

std::vector<Creature> creatures() {
    static const std::string PREFIX = "scene-creature-";
    std::vector<Creature> out;
    const auto &memory = state().run.memory;
    for (auto it = memory.lower_bound(PREFIX); it != memory.end() && !it->first.compare(0, PREFIX.size(), PREFIX); ++it) {
        Creature c;
        char mood[32] = "";
        double target = 0, told = 0;
        if (std::sscanf(it->second.c_str(), "%31s %lf %lf %lf %lf %lf", mood, &target, &c.sight, &c.fov, &c.hearing, &told) != 6) continue;
        if ((double)run_tick() - told > 2 * daicreature::TELL_EVERY) continue;
        c.node = (dai_node)std::strtoul(it->first.c_str() + PREFIX.size(), nullptr, 10);
        c.target = (dai_node)target;
        c.mood = mood;
        out.push_back(c);
    }
    return out;
}

dai_node held_by() {
    daijson::Document doc;
    return shared("scene-held", &doc) ? (dai_node)doc.root()->num_at("by", 0) : DAI_INVALID_NODE;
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
    return live_transform(target, &to, nullptr) && clear_line(from, to, { target, self });
}

bool clear_line(dai_vec3 from, dai_vec3 to, const std::vector<dai_node> &ignoring) {
    return first_hit(from, to, ignoring) < 0;
}

float first_hit(dai_vec3 from, dai_vec3 to, const std::vector<dai_node> &ignoring) {
    const dai_vec3 along{ to.x - from.x, to.y - from.y, to.z - from.z };
    const float length = std::sqrt(along.x * along.x + along.y * along.y + along.z * along.z);
    std::vector<dai_body> ignored;
    for (dai_node node : ignoring) bodies_under(node, &ignored);
    const dai_ray_filter filter{ ignored.data(), (uint32_t)ignored.size(), 1 };
    dai_ray_hit hit{};
    if (length <= 0 || !dai_raycast_filtered(state().world, from, along, length, &filter, &hit)) return -1;
    return hit.distance;
}

}  // namespace daigame
