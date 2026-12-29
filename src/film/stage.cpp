#include "stage.hpp"

#include "moment.hpp"
#include "speech.hpp"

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
// Of a tick: closer than that is the same moment.
static const double EPSILON = 1e-5;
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

bool check_upper(const std::vector<Binding> &bindings, const Binding &upper, std::string *error) {
    for (const Binding &b : bindings) {
        if (b.kind != TargetKind::CLIP || b.node != upper.node) continue;
        bool fits = daigame::set_pose(b.node, b.word(0), 0);
        for (const Key &key : upper.track->keys)
            fits = fits && (key.value.word == NO_CLIP || daigame::set_upper(upper.node, key.value.word, 0));
        daigame::clear_poses();
        if (fits) return true;
        break;
    }
    *error = "line " + std::to_string(upper.track->line) + ": '" + upper.track->target +
             "' needs an 'anim' track on a figure with a spine and clips of its model";
    return false;
}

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
    kept_ = false;
    between_ = 1;
    trail_.clear();
    daigame::watch(watched_nodes(shot, bindings_));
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

// The way the followed node travels, level and of length 1.
dai_vec3 Stage::heading() const {
    if (between_ >= 1) return trail_.heading();
    const dai_vec3 &a = heading_before_, &b = heading_after_;
    const dai_vec3 way{ a.x + (b.x - a.x) * between_, a.y + (b.y - a.y) * between_, a.z + (b.z - a.z) * between_ };
    const float length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
    return length > 1e-3f ? dai_vec3{ way.x / length, way.y / length, way.z / length } : b;
}

Follow Stage::follow_at(double local) const {
    Follow f;
    float at[3] = { 0, 0, 0 };
    shown_place(camera_word(bindings_, "follow", local), at);
    f.subject = { at[0], at[1], at[2] };
    f.anchor = anchor_;
    const Move none = Move::CHASE;
    Move move = none;
    move_named(camera_word(bindings_, "move", local), &move);
    // a standing camera is set up once; a moving one turns with the node
    f.heading = move == Move::FLYBY || move == Move::IMPACT ? anchor_heading_ : heading();
    f.jolt = trail_.jolt(simulated(local));
    for (const std::string &name : comma_names(camera_word(bindings_, "frame", local)))
        if (shown_place(name, at)) f.others.push_back({ at[0], at[1], at[2] });
    return f;
}

View Stage::view_at(double local) const {
    const float aspect = (float)film_.width / (float)film_.height;
    // a framed shot starts from the director's camera; cam.* lines still have the last word
    const daigame::Camera base = director_.frames() ? director_.camera(local) : scene_camera_;
    const Follow follow = follows() ? follow_at(local) : Follow();
    View view = film_view(bindings_, local, base, shown_place, follows() ? &follow : nullptr, aspect);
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
    daigame::set_viewer(view_at(std::max(local, 0.0)).camera.eye);
}

bool Stage::show(const Shot &shot, double time, Moment *out, std::string *error) {
    const double local = time - shot.start;
    if (shot.footage) {
        if (shot_ != &shot && !start_take(shot, error)) return false;
        out->view = View{ scene_camera_, 0 };
        out->effects = effects_text(shot, local, out->view);
        return true;
    }
    const double tick = std::max(0.0, shot.warmup + local * shot.speed) / tick_length();
    if (shot_ != &shot || tick < ticks_ - (kept_ ? 1 : 0) - EPSILON)
        if (!start_take(shot, error)) return false;
    run_to(tick);
    apply(local);
    director_.follow();
    out->between = between_;
    out->view = view_at(local);
    out->effects = effects_text(shot, local, out->view);
    return true;
}

double Stage::local_at(long tick) const {
    // below 0 = in the warmup, which lets walkers come up to the first picture
    return (tick * tick_length() - shot_->warmup) / shot_->speed;
}

// Tracks are written before each tick, as playing would do it.
void Stage::tick() {
    stand_at_tick();
    daigame::step();
    ++ticks_;
}

void Stage::stand_at_tick() {
    between_ = 1;
    daigame::show_between(1);
    apply(local_at(ticks_));
}

void Stage::keep() {
    stand_at_tick();
    daigame::keep_tick();
    heading_before_ = heading_after_;
    heading_after_ = trail_.heading();
    kept_ = true;
}

// Stops at the first tick that is not before `tick`: with the one before it, the two the
// moment lies between.
void Stage::run_to(double tick_wanted) {
    const long wanted = (long)std::ceil(tick_wanted - EPSILON);
    if (!kept_) keep();
    while (ticks_ < wanted) {
        tick();
        sample_trail(daigame::take_heard());
        if (ticks_ >= wanted - 1) keep();
    }
    between_ = ticks_ > 0 ? (float)std::min(std::max(tick_wanted - (ticks_ - 1), 0.0), 1.0) : 1.0f;
    daigame::show_between(between_);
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
    SpeakerSearch speakers(film_);
    for (const Shot &shot : film_.shots) {
        if (!span.meets(shot)) continue;
        if (!start_take(shot, error) || !speakers.look_in(shot, error)) return false;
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
            if (b.kind == TargetKind::CLIP_UPPER && !check_upper(bindings_, b, error)) return false;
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
    return speakers.found_all(error);
}

}  // namespace daifilm
