// The render effects a film shot wears.
#include "stage.hpp"

#include "blink.hpp"
#include "dai_effects.h"
#include "moment.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace daifilm {
namespace {

const char *const EXACT = "plain", *const USUAL = "cinema";
const float PI = 3.14159265f;
// The opening of the lens unless the film names one: a wide picture stays nearly sharp
// everywhere, a face close by stands out.
const float USUAL_STOP = 4.0f;
// 1/1000 of the picture's height: closed further before the distance blurs more than that.
const float MOST_BLUR = 12.0f;

// Blur grows as the inverse of the opening, the distance and the squared field of view
// (blur_of_lens in src/rhi_vulkan_effects.cpp).
float usual_stop(float fov, float focus) {
    const float half = std::tan(fov * PI / 360);
    return std::max(USUAL_STOP, 1000 * DAI_SENSOR_HEIGHT / (8 * MOST_BLUR * focus * half * half));
}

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

std::string focus_text(const daigame::Camera &camera, float metres) {
    if (metres <= 0) return "";
    char text[96];
    std::snprintf(text, sizeof(text), " depth_of_field=on focus_distance=%.4g fstop=%.4g", metres,
                  usual_stop(camera.fov, metres));
    return text;
}

// Metres to the subject of a shot that says nothing about its focus, 0 = there is none.
float Stage::subject_focus(const Shot &shot, const daigame::Camera &camera) const {
    const std::string subject = subject_of(shot);
    float at[3];
    if (shot.footage || subject.empty() || !shown_place(subject, at)) return 0;
    return metres_ahead(camera, { at[0], at[1], at[2] });
}

std::string Stage::effects_text(const Shot &shot, double local, const View &view) const {
    const std::string look = look_of(film_, shot);
    std::string text = "look=" + look;
    text += focus_text(view.camera, view.focus);
    if (look != EXACT && !view.focus_named) text += focus_text(view.camera, subject_focus(shot, view.camera));
    const std::string named = " " + film_.effects + " " + shot.effects + effect_values(bindings_, local);
    if (named.find(" blur_size=") != std::string::npos) text += " fstop=0";     // which would say it again
    text += named;
    const float lids = lids_at(film_, shot.start + local);
    if (lids > 0) text += " lids=" + std::to_string(lids);
    // where a picture is gathered from too few moments for smooth edges; an average over
    // many pictures would make each depend on what was rendered before it
    if (text.find("antialias=") == std::string::npos) text += " antialias=fxaa";
    return text;
}

}  // namespace daifilm
