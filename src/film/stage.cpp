#include "stage.hpp"

#include "dai_effects.h"
#include "dai_environment.h"
#include "staging.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

double tick_length() {
    const int hz = daigame::boot().tick_hz;
    return 1.0 / (hz > 0 ? hz : 60);
}

// The first node with an environment keeps its text for the tracks to edit.
std::string environment_of(const std::vector<Binding> &bindings) {
    for (const Binding &b : bindings) {
        dai_node_desc r{};
        if (b.kind == TargetKind::ENVIRONMENT && dai_doc_get(daigame::document(), b.node, &r) == DAI_OK)
            return r.environment;
    }
    return "";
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

double Stage::simulated(double local) const {
    return std::max(0.0, shot_->warmup + local * shot_->speed);
}

bool Stage::start_take(const Shot &shot, std::string *error) {
    shot_ = nullptr;
    // a footage shot keeps whatever scene stands: its picture covers it
    if (!shot.footage && !daigame::restart_take(shot.scene, error)) {
        *error = "shot '" + shot.name + "': " + *error;
        return false;
    }
    if (!bind_shot(film_, shot, &bindings_, error)) return false;
    environment_ = environment_of(bindings_);
    scene_camera_ = shot.footage ? daigame::Camera{} : daigame::game_camera();
    shot_ = &shot;
    ticks_ = 0;
    return true;
}

// A change to the document (a new asset above all) may rebuild a node from it and
// drop the pose it has in the running game. So everything else is written and
// synced first, transforms are laid on afterwards.
void Stage::write_properties(double local, bool transforms) {
    for (const Binding &b : bindings_) {
        if (b.kind != TargetKind::PROPERTY || (!b.track && b.pulses.empty())) continue;
        if ((b.name.rfind("transform.", 0) == 0) != transforms) continue;
        if (b.word_valued) {
            daigame::write_property_word(b.node, b.name, b.word(local));
            continue;
        }
        std::vector<float> v = b.numbers(local, node_place);
        v.resize(3, 0.0f);
        daigame::write_property(b.node, b.name, v.data());
    }
}

// Writes everything that is not the camera or an effect into the running game.
void Stage::apply(double local) {
    daigame::clear_poses();
    write_properties(local, false);
    daigame::show_changes();
    write_properties(local, true);
    for (const Binding &b : bindings_) {
        if (b.kind != TargetKind::CLIP) continue;
        float seconds = (float)simulated(local);
        for (const Binding &other : bindings_) {
            if (other.node != b.node) continue;
            if (other.kind == TargetKind::CLIP_SPEED) seconds *= other.numbers(local, node_place)[0];
        }
        for (const Binding &other : bindings_)
            if (other.node == b.node && other.kind == TargetKind::CLIP_TIME) seconds = other.numbers(local, node_place)[0];
        daigame::set_pose(b.node, b.word(local), seconds);
    }
    // last, so that it aims from where the node has just been put
    for (const Binding &b : bindings_) {
        if (b.kind != TargetKind::AIM || !b.track) continue;
        const std::vector<float> point = b.numbers(local, node_place);
        daigame::aim_node(b.node, point.data());
    }
    write_environment(local);
    daigame::show_changes();
}

bool Stage::show(const Shot &shot, double time, Moment *out, std::string *error) {
    const double local = time - shot.start;
    if (shot.footage) {
        if (shot_ != &shot && !start_take(shot, error)) return false;
        out->view = View{ scene_camera_, 0 };
        out->effects = effects_text(shot, local, 0);
        return true;
    }
    const double length = tick_length();
    const auto ticks_at = [&](double seconds) { return (long)std::floor(seconds / length + 1e-6); };
    const bool other = shot_ != &shot;
    if (other || ticks_at(std::max(0.0, shot.warmup + local * shot.speed)) < ticks_)
        if (!start_take(shot, error)) return false;
    const long wanted = ticks_at(simulated(local));
    // tracks are written before each tick as playing would do it
    while (ticks_ < wanted) {
        apply(std::max(0.0, (ticks_ * length - shot.warmup) / shot.speed));
        daigame::step();
        ++ticks_;
    }
    apply(local);
    daigame::set_moment(simulated(local) - ticks_ * length);
    out->view = film_view(bindings_, local, scene_camera_, node_place);
    out->effects = effects_text(shot, local, out->view.focus);
    return true;
}

bool Stage::check_names(std::string *error) {
    for (const Shot &shot : film_.shots) {
        if (!start_take(shot, error)) return false;
        std::vector<std::string> texts{ effects_text(shot, 0, 0) };
        for (const Binding &b : bindings_) {
            if (b.kind == TargetKind::CLIP) {
                for (const Key &key : b.track->keys)
                    if (!daigame::set_pose(b.node, key.value.word, 0)) {
                        *error = "line " + std::to_string(b.track->line) + ": no skinned clip '" + key.value.word +
                                 "' on " + b.track->target;
                        return false;
                    }
                daigame::clear_poses();
            }
        }
        apply(0);
        dai_effects effects{};
        int quality = DAI_QUALITY_MEDIUM;
        char why[256] = { 0 };
        if (!dai_effects_parse(effects_text(shot, 0, 0).c_str(), &effects, &quality, why, sizeof(why))) {
            *error = "shot '" + shot.name + "': " + why;
            return false;
        }
        dai_node_desc r{};
        dai_environment environment = dai_environment_default();
        for (const Binding &b : bindings_)
            if (b.kind == TargetKind::ENVIRONMENT && dai_doc_get(daigame::document(), b.node, &r) == DAI_OK &&
                !dai_environment_parse(r.environment, &environment, why, sizeof(why))) {
                *error = "shot '" + shot.name + "': " + why;
                return false;
            }
    }
    shot_ = nullptr;
    return true;
}

}  // namespace daifilm
