#include "director.hpp"

#include "motion.hpp"
#include "vec.hpp"
#include "vocabulary.hpp"

namespace daifilm {
namespace direction {
namespace {

bool find(const std::string &name, int line, Subject *out, std::string *error) {
    if (find_subject(name, out, error)) return true;
    *error = "line " + std::to_string(line) + ": " + *error;
    return false;
}

dai_vec3 eyes_now(const Subject &then) {
    Subject now;
    std::string unused;
    return find_subject(then.name, &now, &unused) ? now.eyes : then.eyes;
}

}  // namespace

bool Director::find_all(const Shot &shot, std::string *error) {
    subjects_.clear();
    lit_.clear();
    if (shot.frame) {
        for (const std::string &name : shot.frame->subjects) {
            Subject s;
            if (!find(name, shot.frame->line, &s, error)) return false;
            subjects_.push_back(s);
        }
    }
    for (const LightSpec &spec : shot.lights) {
        Subject s;
        if (!find(spec.subject, spec.line, &s, error)) return false;
        lit_.push_back(s);
    }
    return true;
}

bool Director::solve(const Shot &shot, const Film &film, dai_vec3 scene_eye, std::string *error) {
    forget();
    if (!find_all(shot, error)) return false;
    shot_ = &shot;
    Obstacles obstacles;
    if (shot.frame) {
        const Frame &f = *shot.frame;
        const std::string &other = !f.over.empty() ? f.over : f.toward;
        Subject partner;
        if (!other.empty()) {
            if (!find(other, f.line, &partner, error)) return false;
        }
        // the partner stays an obstacle: over its shoulder it must not cover the subject
        obstacles.gather(subjects_);
        setup_ = solve_frame(f, subjects_, other.empty() ? nullptr : &partner, (float)film.width / film.height,
                             obstacles);
    } else {
        obstacles.gather(lit_);
        setup_ = Setup{};
        setup_.eye = scene_eye;
    }
    for (size_t i = 0; i < shot.lights.size(); ++i) {
        plan_lamps(shot.lights[i], lit_[i], setup_.eye, obstacles, &lamps_);
        lamp_of_.resize(lamps_.size(), (int)i);
    }
    return true;
}

void Director::light() {
    nodes_ = set_lamps(lamps_);
}

dai_vec3 Director::travelled() const {
    return subjects_.empty() ? dai_vec3{ 0, 0, 0 } : eyes_now(subjects_[0]) - subjects_[0].eyes;
}

void Director::follow() const {
    for (size_t i = 0; i < nodes_.size(); ++i) {
        const Subject &s = lit_[(size_t)lamp_of_[i]];
        const dai_vec3 at = lamps_[i].at + (eyes_now(s) - s.eyes);
        const float position[3] = { at.x, at.y, at.z };
        daigame::write_property(nodes_[i], "transform.position", position);
    }
    if (!nodes_.empty()) daigame::show_changes();
}

daigame::Camera Director::camera(double local) const {
    return camera_at(setup_, *shot_->frame, local, shot_->end - shot_->start, travelled());
}

float Director::blur() const {
    return !frames() || shot_->frame->deep ? 0.0f : rule_of(shot_->frame->size).blur;
}

float Director::focus(const daigame::Camera &camera) const {
    if (blur() <= 0 || subjects_.empty()) return 0;
    return length(eyes_now(subjects_[0]) - camera.eye);
}

}  // namespace direction
}  // namespace daifilm
