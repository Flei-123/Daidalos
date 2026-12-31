// The native side of kit.tentacle (include/kit/tentacle.inl).
#include "tentacle.hpp"
#include "tentacle_world.hpp"

#include "../game_state.hpp"
#include "../script_calls.hpp"
#include "../staging.hpp"

#include "dai_query.h"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float GOLDEN = 2.3999632f;            // rad; spreads the idle phases of neighbouring nodes

struct Reader {
    const CallArgs &args;
    int at = 0;
    float next() { return (float)args.at(at++); }
    dai_vec3 vec3() {
        const float x = next(), y = next(), z = next();
        return { x, y, z };
    }
};

struct Stance {
    dai_vec3 position{};
    dai_quat rotation{ 0, 0, 0, 1 };
    float scale = 1;
};

Stance stance_of(dai_node node) {
    Stance out;
    dai_vec3 scale{ 1, 1, 1 };
    dai_doc_world_transform(state().doc, node, &out.position, &out.rotation, &scale);
    live_transform(node, &out.position, &out.rotation);
    out.scale = scale.x;
    return out;
}

// A wrapped node is as thick as its collider.
float thickness_of(dai_node node) {
    std::vector<dai_body> bodies;
    bodies_under(node, &bodies);
    float radius = 0;
    dai_body_info info{};
    for (dai_body body : bodies)
        if (dai_body_get_info(state().world, body, &info))
            radius = std::max({ radius, info.half_extent.x, info.half_extent.z });
    return radius;
}

daifigure::Order read_order(Reader &r) {
    daifigure::Order order;
    order.want = (daifigure::Want)std::max(0, std::min(daifigure::WANT_COUNT - 1, (int)r.next()));
    order.target = r.vec3();
    order.post.centre = r.vec3();
    order.post.radius = r.next();
    order.post.pitch = r.next();
    const dai_node wrapped = (dai_node)(uint32_t)r.next();
    if (order.post.radius <= 0 && wrapped) order.post.radius = thickness_of(wrapped);
    if (order.post.radius <= 0) order.post.radius = 0.2f;
    order.sway = r.next();
    order.speed = r.next();
    return order;
}

// text: the joint prefix. values: node, dt, want, target, post centre, post radius, pitch,
// wrapped node, sway, speed, root radius, tip radius, bend, exact, number of path points,
// x y z of each, count (-1: all), nodes passed through.
double update(const CallArgs &a) {
    Reader r{ a };
    const dai_node node = (dai_node)(uint32_t)r.next();
    const float dt = r.next();
    daifigure::Order order = read_order(r);
    const float root_radius = r.next(), tip_radius = r.next(), bend = r.next();
    order.exact = r.next() != 0;
    order.path.resize((size_t)std::max(0.0f, r.next()));
    for (dai_vec3 &p : order.path) p = r.vec3();
    const float passed = r.next();
    std::vector<dai_node> through((size_t)std::max(0.0f, passed));
    for (dai_node &other : through) other = (dai_node)(uint32_t)r.next();

    dai_model *model = node_model(node);
    if (!model) return 0;
    const Stance stance = stance_of(node);
    Tentacle &t = state().run.tentacles[node];
    if (t.model != model || t.prefix != a.text) {
        if (!build_tentacle(model, a.text, stance.scale, root_radius, tip_radius, &t)) {
            state().run.tentacles.erase(node);
            return 0;
        }
        t.state.phase = std::fmod((float)node * GOLDEN, 6.2831853f);
    }
    t.shape.max_bend = bend > 0 ? bend : daifigure::tentacle_bend(t.shape.length.size());
    const daifigure::Base base = tentacle_base(t, stance.position, stance.rotation, stance.scale);
    const daifigure::Obstacles obstacles = passed < 0 ? daifigure::Obstacles() : tentacle_obstacles(node, t, base, through);
    daifigure::tentacle_step(t.shape, base, order, obstacles, dt, &t.state);
    return set_pose(node, "", (float)t.state.time) ? 1 : 0;
}

// values: node. Answers x y z per joint, root to tip.
void joints(const CallArgs &a, std::vector<double> *out) {
    const auto found = state().run.tentacles.find((dai_node)(uint32_t)a.at(0));
    if (found == state().run.tentacles.end()) return;
    for (const dai_vec3 &p : found->second.state.point) out->insert(out->end(), { p.x, p.y, p.z });
}

const NumberCall NUMBERS[] = { { "tentacle.update", update } };
const ListCall LISTS[] = { { "tentacle.joints", joints } };

}  // namespace

CallTable tentacle_calls() {
    CallTable table;
    table.numbers = NUMBERS;
    table.number_count = sizeof(NUMBERS) / sizeof(NUMBERS[0]);
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame
