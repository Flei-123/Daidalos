// Brings the running game to a moment of the film. A shot is a take of its
// own: its scene is loaded again and simulated from its first tick, so jumping
// to a moment and playing up to it give the same picture.
#ifndef DAI_FILM_STAGE_HPP
#define DAI_FILM_STAGE_HPP

#include "bindings.hpp"
#include "direction/director.hpp"
#include "rig.hpp"

#include <string>
#include <vector>

namespace daifilm {

// Seconds of the film; by default all of it.
struct Span {
    double from = 0, to = 1e9;
    bool meets(const Shot &shot) const { return shot.start < to && shot.end > from; }
};

struct Moment {
    View view;
    std::string effects;            // for daigame::override_effects()
};

class Stage {
public:
    explicit Stage(const Film &film) : film_(film) {}

    // Loads every shot's scene once and resolves every name in the film, so a
    // typo is found before the first picture and not after ten minutes.
    bool check_names(std::string *error, Span span = Span());

    // `time` is in film seconds; it may lie outside the shot (dissolves).
    bool show(const Shot &shot, double time, Moment *out, std::string *error);

    // What the shot makes heard by itself, as sounds of the film.
    bool listen(const Shot &shot, std::vector<Sound> *out, std::string *error);

    // Camera and lamps of the running take when the shot is written in film language.
    const direction::Director &director() const { return director_; }

    // Forget the running take, so the next show() starts over.
    void reset() { shot_ = nullptr; }

private:
    bool start_take(const Shot &shot, std::string *error);
    void apply(double local);
    std::string effects_text(const Shot &shot, double local, const View &view) const;
    std::string subject_focus(const Shot &shot, dai_vec3 eye) const;
    double simulated(double local) const;
    void tick();
    bool follows() const;
    // Runs the take to its middle first, for cameras that need to know what happens there.
    bool start_probed(const Shot &shot, std::string *error);
    bool check_following(const Shot &shot, std::string *error) const;
    bool probe(const Shot &shot, std::string *error);
    Follow follow_at(double local) const;
    View view_at(double local) const;
    void sample_trail(const std::vector<daigame::Heard> &heard);

    const Film &film_;
    const Shot *shot_ = nullptr;
    std::vector<Binding> bindings_;
    std::string environment_;       // the scene's own text, before any track
    daigame::Camera scene_camera_;
    long ticks_ = 0;
    bool probing_ = false;
    Trail trail_;
    direction::Director director_;
    dai_vec3 anchor_{}, anchor_heading_{ 0, 0, 1 };   // of the followed node, mid shot
};

// `film` plus what its shots make heard by themselves, for the mix.
// The node a shot is about: subject=, else what cam.target or cam.follow names. "" for none.
std::string subject_of(const Shot &shot);

bool with_touch_sounds(const Film &film, Stage &stage, Span span, Film *out, std::string *error);

}  // namespace daifilm

#endif
