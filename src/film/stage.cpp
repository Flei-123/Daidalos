#include "stage.hpp"

#include "moment.hpp"

#include "dai_effects.h"
#include "dai_environment.h"
#include "staging.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {

// Metres at which a touch is half as loud as at the camera.
static const float HALF_AS_LOUD_AT = 8.0f;
// Seconds a touch may ring on into the shots after its own.
static const double RINGS_ON = 4.0;
namespace {

double tick_length() {
    const int hz = daigame::boot().tick_hz;
    return 1.0 / (hz > 0 ? hz : 60);
}

// A run nobody sees goes without particles: falling snow alone is most of its cost.
class Unseen {
public:
    Unseen() : before_(daigame::switch_particles(false)) {}
    ~Unseen() { daigame::switch_particles(before_); }
    Unseen(const Unseen &) = delete;
    Unseen &operator=(const Unseen &) = delete;
private:
    bool before_;
};

}  // namespace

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
    trail_.clear();
    if (!probing_) director_.forget();
    return (!follows() && !direction::Director::directs(shot)) || start_probed(shot, error);
}

bool Stage::follows() const { return !camera_word(bindings_, "follow", 0).empty(); }

bool Stage::check_following(const Shot &shot, std::string *error) const {
    if (!follows()) return true;
    const std::string name = camera_word(bindings_, "follow", 0);
    float at[3];
    if (!node_place(name, at)) {
        *error = "shot '" + shot.name + "': cam.follow: no node '" + name + "'";
        return false;
    }
    const std::string move = camera_word(bindings_, "move", 0);
    Move known = Move::CHASE;
    if (!move.empty() && !move_named(move, &known)) {
        *error = "shot '" + shot.name + "': cam.move is chase, low, flyby or impact, not '" + move + "'";
        return false;
    }
    return true;
}

// The take is run once to its middle to learn where a camera has to be, then
// loaded again. Deterministic, so the second run is the first.
bool Stage::start_probed(const Shot &shot, std::string *error) {
    if (!check_following(shot, error)) return false;
    if (probing_) return true;
    probing_ = true;
    const bool again = probe(shot, error) && start_take(shot, error);
    probing_ = false;
    if (again) director_.light();
    return again;
}

bool Stage::probe(const Shot &shot, std::string *error) {
    const Unseen unseen;
    const double half = (shot.end - shot.start) * 0.5;
    const long middle = (long)std::floor(simulated(half) / tick_length() + 1e-6);
    while (ticks_ < middle) {
        tick();
        sample_trail(daigame::take_heard());
    }
    if (follows()) {
        float at[3] = { 0, 0, 0 };
        node_place(camera_word(bindings_, "follow", 0), at);
        anchor_ = { at[0], at[1], at[2] };
        anchor_heading_ = trail_.heading();
    }
    if (!direction::Director::directs(shot)) return true;
    apply(half);
    if (director_.solve(shot, film_, scene_camera_.eye, error)) return true;
    *error = "shot '" + shot.name + "': " + *error;
    return false;
}

Follow Stage::follow_at(double local) const {
    Follow f;
    float at[3] = { 0, 0, 0 };
    node_place(camera_word(bindings_, "follow", local), at);
    f.subject = { at[0], at[1], at[2] };
    f.anchor = anchor_;
    const Move none = Move::CHASE;
    Move move = none;
    move_named(camera_word(bindings_, "move", local), &move);
    // a standing camera is set up once; a moving one turns with the node
    f.heading = move == Move::FLYBY || move == Move::IMPACT ? anchor_heading_ : trail_.heading();
    f.jolt = trail_.jolt(simulated(local));
    for (const std::string &name : comma_names(camera_word(bindings_, "frame", local)))
        if (node_place(name, at)) f.others.push_back({ at[0], at[1], at[2] });
    return f;
}

View Stage::view_at(double local) const {
    const float aspect = (float)film_.width / (float)film_.height;
    // a framed shot starts from the director's camera; cam.* lines still have the last word
    const daigame::Camera base = director_.frames() ? director_.camera(local) : scene_camera_;
    View view;
    if (!follows()) {
        view = film_view(bindings_, local, base, node_place, nullptr, aspect);
    } else {
        const Follow follow = follow_at(local);
        view = film_view(bindings_, local, base, node_place, &follow, aspect);
    }
    if (director_.frames() && !view.focus_named) {
        view.focus = director_.focus(view.camera);
        view.focus_named = true;
    }
    return view;
}

void Stage::sample_trail(const std::vector<daigame::Heard> &heard) {
    if (!follows()) return;
    float at[3];
    if (node_place(camera_word(bindings_, "follow", 0), at))
        trail_.sample({ at[0], at[1], at[2] }, heard, ticks_ * tick_length());
}

// Writes everything that is not the camera or an effect into the running game.
void Stage::apply(double local) {
    apply_bindings(bindings_, environment_, local, simulated(local));
    daigame::set_viewer(view_at(local).camera.eye);
}

bool Stage::show(const Shot &shot, double time, Moment *out, std::string *error) {
    const double local = time - shot.start;
    if (shot.footage) {
        if (shot_ != &shot && !start_take(shot, error)) return false;
        out->view = View{ scene_camera_, 0 };
        out->effects = effects_text(shot, local, out->view);
        return true;
    }
    const double length = tick_length();
    const auto ticks_at = [&](double seconds) { return (long)std::floor(seconds / length + 1e-6); };
    const bool other = shot_ != &shot;
    if (other || ticks_at(std::max(0.0, shot.warmup + local * shot.speed)) < ticks_)
        if (!start_take(shot, error)) return false;
    const long wanted = ticks_at(simulated(local));
    while (ticks_ < wanted) {
        tick();
        sample_trail(daigame::take_heard());
    }
    apply(local);
    daigame::set_moment(simulated(local) - ticks_ * length);
    director_.follow();
    out->view = view_at(local);
    out->effects = effects_text(shot, local, out->view);
    return true;
}

// Tracks are written before each tick, as playing would do it.
void Stage::tick() {
    apply(std::max(0.0, (ticks_ * tick_length() - shot_->warmup) / shot_->speed));
    daigame::step();
    ++ticks_;
}

bool Stage::listen(const Shot &shot, std::vector<Sound> *out, std::string *error) {
    if (shot.footage) return true;
    const Unseen unseen;
    if (!start_take(shot, error)) return false;
    daigame::take_heard();
    const double length = tick_length();
    const long last = (long)std::floor(simulated(shot.end - shot.start) / length + 1e-6);
    while (ticks_ < last) {
        tick();
        const double local = (ticks_ * length - shot.warmup) / shot.speed;
        const std::vector<daigame::Heard> heard = daigame::take_heard();
        sample_trail(heard);
        for (const daigame::Heard &h : heard) {
            if (local < 0) continue;            // warmup is not in the film
            const dai_vec3 eye = view_at(local).camera.eye;
            const float away = std::hypot(h.point.x - eye.x, std::hypot(h.point.y - eye.y, h.point.z - eye.z));
            Sound s;
            s.event = h.event;
            s.time = shot.start + local;
            s.volume = h.volume / (1.0f + away / HALF_AS_LOUD_AT);
            s.pitch = h.pitch;
            s.optional = true;
            out->push_back(s);
        }
    }
    shot_ = nullptr;
    return true;
}

bool with_touch_sounds(const Film &film, Stage &stage, Span span, Film *out, std::string *error) {
    *out = film;
    span.from -= RINGS_ON;
    for (const Shot &shot : film.shots)
        if (span.meets(shot) && !stage.listen(shot, &out->sounds, error)) return false;
    std::stable_sort(out->sounds.begin(), out->sounds.end(),
                     [](const Sound &a, const Sound &b) { return a.time < b.time; });
    return true;
}

bool Stage::check_names(std::string *error, Span span) {
    const Unseen unseen;
    for (const Shot &shot : film_.shots) {
        if (!span.meets(shot)) continue;
        if (!start_take(shot, error)) return false;
        std::vector<std::string> texts{ effects_text(shot, 0, View{}) };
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
        if (!dai_effects_parse(effects_text(shot, 0, View{}).c_str(), &effects, &quality, why, sizeof(why))) {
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
