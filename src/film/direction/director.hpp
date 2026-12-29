// The camera and the set lamps of one take, from the shot's frame and light
// lines. Callers: ../stage.cpp (films) and ../live/playback.cpp (in the game).
#ifndef DAI_FILM_DIRECTION_DIRECTOR_HPP
#define DAI_FILM_DIRECTION_DIRECTOR_HPP

#include "../film.hpp"
#include "lamps.hpp"
#include "solver.hpp"

#include <string>
#include <vector>

namespace daifilm {
namespace direction {

class Director {
public:
    static bool directs(const Shot &shot) { return shot.frame.has_value() || !shot.lights.empty(); }

    // Measures the scene as it stands and decides camera and lamps. false with
    // "line N: reason" for a subject that is not there.
    bool solve(const Shot &shot, const Film &film, dai_vec3 scene_eye, std::string *error);
    // Puts the decided lamps into the freshly loaded scene.
    void light();
    // Lamps go along with a subject that moves.
    void follow() const;

    bool frames() const { return shot_ && shot_->frame; }
    daigame::Camera camera(double local) const;
    // Metres that are sharp and how soft the rest gets, 0 = all sharp.
    float focus(const daigame::Camera &camera) const;
    float blur() const;
    const Setup &setup() const { return setup_; }
    const std::vector<Subject> &subjects() const { return subjects_; }
    void forget() { shot_ = nullptr; lamps_.clear(); nodes_.clear(); }

private:
    bool find_all(const Shot &shot, std::string *error);
    dai_vec3 travelled() const;

    const Shot *shot_ = nullptr;
    std::vector<Subject> subjects_;
    Setup setup_;
    std::vector<Lamp> lamps_;
    std::vector<int> lamp_of_;          // which subject each lamp lights
    std::vector<Subject> lit_;
    std::vector<dai_node> nodes_;
};

}  // namespace direction
}  // namespace daifilm

#endif
