// The native side of kit.figure (include/kit/figure.inl).
#include "figure.hpp"
#include "ways.hpp"

#include "../game_state.hpp"
#include "../script_calls.hpp"
#include "../staging.hpp"

#include "dai_query.h"

#include <cmath>
#include <sstream>

namespace daigame {
namespace {

const float GROUND_DEPTH = 2.5f;
const float INSIDE = 1e-3f;
const float TUCK = 0.35f;                   // m the limbs are pulled up in the air
const float RUNG = 0.3f;                    // m between two places on a ladder

// "leg a b c;hand a b c;head n;upper bone clip"
void parse(const std::string &text, Figure *f) {
    f->spec = text;
    f->legs.clear();
    f->hands.clear();
    f->head.clear();
    f->upper_from.clear();
    std::istringstream items(text);
    for (std::string item; std::getline(items, item, ';');) {
        std::istringstream words(item);
        std::string what, a, b, c;
        words >> what >> a >> b >> c;
        if (what == "leg") f->legs.push_back({ a, b, c });
        else if (what == "hand") f->hands.push_back({ a, b, c });
        else if (what == "head") f->head = a;
        else if (what == "upper") { f->upper_from = a; f->upper_clip = b; }
        else if (what == "clip") f->clip = a;
    }
}

struct Reader {
    const CallArgs &args;
    int at = 1;
    float next() { return (float)args.at(at++); }
    dai_vec3 vec3() {
        const float x = next(), y = next(), z = next();
        return { x, y, z };
    }
};

daifigure::Ground ground_without(dai_node node) {
    return [node](dai_vec3 from, float *height) {
        // Nobody plants a foot on another figure.
        std::vector<dai_body> ignored;
        bodies_under(node, &ignored);
        for (const auto &other : state().run.figures)
            if (other.first != node) bodies_under(other.first, &ignored);
        const dai_ray_filter filter{ ignored.data(), (uint32_t)ignored.size(), 1 };
        dai_ray_hit hit{};
        if (!dai_raycast_filtered(state().world, from, { 0, -1, 0 }, GROUND_DEPTH, &filter, &hit)) return false;
        // Started inside a wall: that hit is the probe itself, not ground.
        if (from.y - hit.point.y < INSIDE) return false;
        *height = hit.point.y;
        return true;
    };
}

// Whoever stands on a floor that moves takes its planted feet with it.
void ride_along(dai_node node, Figure *f, dai_vec3 position) {
    const dai_node floor = floor_under(position, node);
    dai_vec3 at{};
    if (floor) {
        dai_vec3 scale{};
        dai_quat turn{};
        dai_doc_world_transform(state().doc, floor, &at, &turn, &scale);
        live_transform(floor, &at, &turn);
        if (floor == f->floor) f->gait.carry(daifigure::sub(at, f->floor_at));
    }
    f->floor = floor;
    f->floor_at = at;
}

// On a ladder each limb holds the rung nearest to where it belongs.
void climb(const std::vector<dai_vec3> &homes, dai_vec3 position, float yaw, std::vector<dai_vec3> *places) {
    const float s = std::sin(yaw), c = std::cos(yaw);
    places->clear();
    for (size_t i = 0; i < homes.size(); ++i) {
        const dai_vec3 home = homes[i];
        // Every other limb is half a rung behind: hand over hand.
        const float offset = (i % 2) * RUNG / 2;
        const float y = std::floor((position.y + home.y + offset) / RUNG + 0.5f) * RUNG - offset;
        places->push_back({ position.x + home.x * c + home.z * s, y, position.z - home.x * s + home.z * c });
    }
}

// Limbs that do not touch the ground; they plant anew once it is under them again.
void hold_off_ground(dai_vec3 position, float yaw, Figure *f) {
    std::vector<dai_vec3> homes;
    for (auto &limb : f->gait.limbs) {
        homes.push_back(limb.home);
        limb.set = false;
    }
    if (f->mode == Limbs::rungs) {
        climb(homes, position, yaw, &f->held_feet);
        // While climbing the hands come in the body's frame, like the legs.
        const std::vector<dai_vec3> hands = f->hand_targets;
        climb(hands, position, yaw, &f->hand_targets);
        return;
    }
    const float s = std::sin(yaw), c = std::cos(yaw);
    f->held_feet.clear();
    for (const dai_vec3 &home : homes)
        f->held_feet.push_back({ position.x + home.x * c + home.z * s, position.y + home.y + TUCK,
                                 position.z - home.x * s + home.z * c });
}

// text: the parts. values: node, stride, lift, swing time, sole, origin, dt, limb mode,
// look flag xyz, leg count, [x y z group]*, hand count, [x y z]*.
double update(const CallArgs &a) {
    const dai_node node = (dai_node)(uint32_t)a.at(0);
    Figure &f = state().run.figures[node];
    if (f.spec != a.text) parse(a.text, &f);
    Reader in{ a };
    f.gait.stride = in.next();
    f.gait.lift = in.next();
    f.gait.swing_time = in.next();
    f.sole = in.next();
    f.origin = in.next();
    const float dt = in.next();
    f.mode = (Limbs)(int)in.next();
    f.looking = in.next() != 0;
    f.look_at = in.vec3();
    const size_t legs = (size_t)in.next();
    f.gait.limbs.resize(legs);
    for (size_t i = 0; i < legs; ++i) {
        f.gait.limbs[i].home = in.vec3();
        f.gait.limbs[i].group = (int)in.next();
    }
    f.hand_targets.resize((size_t)in.next());
    for (dai_vec3 &target : f.hand_targets) target = in.vec3();

    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, node, &position, &rotation, &scale);
    live_transform(node, &position, &rotation);
    const dai_vec3 ahead = daimath::rotate(rotation, { 0, 0, -1 });
    const float yaw = std::atan2(-ahead.x, -ahead.z);
    ride_along(node, &f, position);
    const bool fresh = f.time == 0;
    const dai_vec3 velocity = fresh || dt <= 0 ? dai_vec3{} : daifigure::scaled(daifigure::sub(position, f.last), 1 / dt);
    f.last = position;
    f.time += dt;
    if (f.mode != Limbs::walking) hold_off_ground(position, yaw, &f);
    else f.gait.update(position, yaw, velocity, dt, ground_without(node));
    set_pose(node, f.clip, f.time);
    return 1;
}

// values: node. Answers x y z down(1/0) height_above_ground per leg.
void feet(const CallArgs &a, std::vector<double> *out) {
    const dai_node node = (dai_node)(uint32_t)a.at(0);
    const auto found = state().run.figures.find(node);
    if (found == state().run.figures.end()) return;
    const Figure &f = found->second;
    const daifigure::Ground ground = ground_without(node);
    for (size_t i = 0; i < f.gait.limbs.size(); ++i) {
        const dai_vec3 p = f.mode != Limbs::walking && i < f.held_feet.size() ? f.held_feet[i] : f.gait.foot(i);
        float height = p.y;
        ground({ p.x, p.y + 0.3f, p.z }, &height);
        out->insert(out->end(), { p.x, p.y, p.z, f.mode == Limbs::walking && f.gait.limbs[i].swing >= 1 ? 1.0 : 0.0, p.y - height });
    }
}

// text: a joint. values: node. Answers where the drawn pose has it; needs a renderer.
void joint(const CallArgs &a, std::vector<double> *out) {
    const dai_node node = (dai_node)(uint32_t)a.at(0);
    const auto found = state().run.figures.find(node);
    dai_model *model = node_model(node);
    if (found == state().run.figures.end() || !model) return;
    const FigureFrame frame = figure_frame(node, found->second);
    daifigure::Skeleton skeleton;
    daifigure::Pose pose;
    if (!figure_pose(model, found->second, frame, &skeleton, &pose)) return;
    const int index = skeleton.find(a.text);
    if (index < 0) return;
    const dai_vec3 p = frame.world(daifigure::placed(skeleton, pose, index).position);
    out->assign({ p.x, p.y, p.z });
}

const NumberCall NUMBERS[] = { { "figure.update", update } };
const ListCall LISTS[] = { { "figure.feet", feet }, { "figure.joint", joint } };

}  // namespace

CallTable figure_calls() {
    CallTable table;
    table.numbers = NUMBERS;
    table.number_count = sizeof(NUMBERS) / sizeof(NUMBERS[0]);
    table.lists = LISTS;
    table.list_count = sizeof(LISTS) / sizeof(LISTS[0]);
    return table;
}

}  // namespace daigame
