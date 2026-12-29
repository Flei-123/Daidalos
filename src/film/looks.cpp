// The render effects a film shot wears.
#include "stage.hpp"

#include "blink.hpp"
#include "moment.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace daifilm {
namespace {

const char *const EXACT = "plain", *const USUAL = "cinema";
// Metres up to which what is behind the subject blurs fully, and from which nothing does.
const float CLOSE = 10.0f, FAR_OFF = 25.0f, BLUR = 6.0f;

bool shows_recordings(const Film &film) {
    return !film.videos.empty() ||
           std::any_of(film.shots.begin(), film.shots.end(), [](const Shot &s) { return !s.videos.empty(); });
}

// The look a shot wears. Recordings and footage keep their exact colours unless the film names one.
std::string look_of(const Film &film, const Shot &shot) {
    std::istringstream in(film.effects + " " + shot.effects);
    std::string pair, look = shot.footage || shows_recordings(film) ? EXACT : USUAL;
    while (in >> pair)
        if (pair.compare(0, 5, "look=") == 0) look = pair.substr(5);
    return look;
}

}  // namespace

std::string subject_of(const Shot &shot) {
    if (!shot.subject.empty()) return shot.subject;
    for (const Track &track : shot.tracks) {
        if (track.target == "cam.target" && track.keys[0].value.follows_node) return track.keys[0].value.word;
        if (track.target == "cam.follow") return track.keys[0].value.word;
    }
    return "";
}

// Depth of field on the subject of a shot that says nothing about it.
std::string Stage::subject_focus(const Shot &shot, dai_vec3 eye) const {
    const std::string subject = subject_of(shot);
    float at[3];
    if (shot.footage || subject.empty() || !node_place(subject, at)) return "";
    const float away = std::hypot(at[0] - eye.x, std::hypot(at[1] - eye.y, at[2] - eye.z));
    const float blur = BLUR * std::min(1.0f, (FAR_OFF - away) / (FAR_OFF - CLOSE));
    if (blur <= 0) return "";
    char text[96];
    std::snprintf(text, sizeof(text), " depth_of_field=on focus_distance=%.4g blur_size=%.4g", away, blur);
    return text;
}

std::string Stage::effects_text(const Shot &shot, double local, const View &view) const {
    const std::string look = look_of(film_, shot);
    std::string text = "look=" + look;
    if (look != EXACT && !view.focus_named) text += subject_focus(shot, view.camera.eye);
    text += " " + film_.effects + " " + shot.effects;
    text += effect_values(bindings_, local);
    const float lids = lids_at(film_, shot.start + local);
    if (lids > 0) text += " lids=" + std::to_string(lids);
    bool antialias_named = text.find("antialias=") != std::string::npos;
    char part[96];
    if (director_.blur() > 0) text += " blur_size=" + std::to_string(director_.blur());
    if (view.focus > 0) {
        std::snprintf(part, sizeof(part), " depth_of_field=on focus_distance=%.4g", view.focus);
        text += part;
    }
    // the film averages shifted pictures itself; history over many pictures
    // would make a picture depend on what was rendered before it
    if (!antialias_named) text += film_.averages_edges() ? " antialias=off" : " antialias=fxaa";
    return text;
}

}  // namespace daifilm
