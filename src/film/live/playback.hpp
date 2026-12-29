// A film file played inside the running game: the same shots, tracks, camera,
// titles and sounds, on the scene as it stands. Unlike the renderer it loads no
// scene and ticks nothing; the game does both (src/game/game_cutscene.cpp).
#ifndef DAI_FILM_PLAYBACK_HPP
#define DAI_FILM_PLAYBACK_HPP

#include "../direction/director.hpp"
#include "../bindings.hpp"
#include "../film.hpp"
#include "../follow.hpp"
#include "../rig.hpp"

#include <string>
#include <vector>

namespace daifilm {

class Playback {
public:
    // Reads `path` of the project and resolves every name of every shot, so a
    // typo is reported when the sequence starts and not in its middle.
    bool open(const std::string &path, std::string *error);

    double duration() const { return film_.duration(); }
    int shot_index() const { return shot_; }

    // Writes the tracks of `time` into the running scene.
    void write(double time);
    // The camera of `time`, handed over from or to the `player`'s.
    daigame::Camera view(double time, const daigame::Camera &player);
    // What the renderer wears at `time`, as dai_effects_parse() reads it.
    std::string effects(double time) const;

    // Titles and sounds that have started by `time`, each of them once.
    std::vector<int> due_titles(double time);
    std::vector<int> due_sounds(double time);
    const Title &title(int i) const { return film_.titles[i]; }
    const Sound &sound(int i) const { return film_.sounds[i]; }
    int title_count() const { return (int)film_.titles.size(); }
    int sound_count() const { return (int)film_.sounds.size(); }

private:
    void enter(int shot);
    View shot_view(double time) const;

    Film film_;
    int shot_ = -1;
    std::vector<Binding> bindings_;
    std::string environment_;
    daigame::Camera fallback_;
    Trail trail_;
    direction::Director director_;     // of a shot with a frame line; set lamps are for films only
    dai_vec3 anchor_{}, heading_{ 0, 0, 1 };
    std::string focus_;             // of the lens, as render effects
    size_t titles_told_ = 0, sounds_told_ = 0;
};

}  // namespace daifilm

#endif
