#include "projector.hpp"

#include "staging.hpp"
#include "video_time.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

const float PI = 3.14159265f;

float halton(uint32_t index, uint32_t base) {
    float result = 0.0f, part = 1.0f;
    for (; index; index /= base) {
        part /= (float)base;
        result += part * (float)(index % base);
    }
    return result;
}

float smooth(double x) {
    const float u = (float)std::min(1.0, std::max(0.0, x));
    return u * u * (3 - 2 * u);
}

dai_vec3 cross(dai_vec3 a, dai_vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

// How a picture of the contact sheet is named in its corner.
Title label_title(const std::string &text) {
    Title title;
    title.end = 1;
    title.rows = { text };
    title.style.enter.cut = title.style.exit.cut = true;
    const auto one = [](float a) { return Track{ "", Ease::LINEAR, { { 0, { { a }, "", false } } }, 0 }; };
    title.style.align = Align::LEFT;    // in the corner, out of the titles' way
    title.style.size = one(0.075f);
    title.style.x = one(0.015f);
    title.style.y = one(0.06f);
    title.style.color = Track{ "", Ease::LINEAR, { { 0, { { 1.0f, 0.85f, 0.2f }, "", false } } }, 0 };
    return title;
}

dai_vec3 unit(dai_vec3 v) {
    const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return length > 0 ? dai_vec3{ v.x / length, v.y / length, v.z / length } : v;
}

// Turns the camera by a part of a pixel, so that the averaged pictures sample
// different points of every edge.
daigame::Camera shifted(daigame::Camera camera, float x, float y, uint32_t height) {
    const dai_vec3 to{ camera.look.x - camera.eye.x, camera.look.y - camera.eye.y, camera.look.z - camera.eye.z };
    const float distance = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
    const dai_vec3 forward = unit(to), right = unit(cross(forward, daigame::camera_up(camera)));
    const dai_vec3 up = cross(right, forward);
    const float step = 2 * std::tan(camera.fov * PI / 360) / (float)height * distance;
    camera.look.x += (right.x * x + up.x * y) * step;
    camera.look.y += (right.y * x + up.y * y) * step;
    camera.look.z += (right.z * x + up.z * y) * step;
    return camera;
}

}  // namespace

// What has to lie on materials or over the frame before the picture is drawn.
// By the picture's `time` and not a sub frame's: a recording read between two of
// its pictures would be a double image.
bool Projector::sources(const Shot &shot, double time, std::string *error) {
    dai_renderer *r = daigame::renderer();
    if (shot.footage) return footage_.show(r, screens_, *shot.footage, time, error);
    footage_.hide();
    // after the scene stands, so its materials exist
    if (!videos_of(film_, shot).empty()) daigame::paint_materials();
    return screens_.show(r, shot, time, error);
}

bool Projector::expose(const Shot &shot, double time, const Exposure &exposure, Picture *out, std::string *error) {
    dai_renderer *r = daigame::renderer();
    std::vector<uint8_t> rgba((size_t)dai_render_width(r) * dai_render_height(r) * 4);
    Average average;
    average.start(rgba.size() / 4);
    // footage stands still within a picture and has no edges to smooth
    const int samples = shot.footage ? 1 : exposure.samples;
    for (int k = 0; k < samples; ++k) {
        const double offset = ((k + 0.5) / samples - 0.5) * exposure.shutter;
        Moment moment;
        if (!stage_.show(shot, std::min(exposure.high, std::max(exposure.low, time + offset)), &moment, error))
            return false;
        if (!sources(shot, time, error) || !daigame::override_effects(moment.effects, error)) return false;
        daigame::Camera camera = moment.view.camera;
        if (samples > 1)
            camera = shifted(camera, halton(k + 1, 2) - 0.5f, halton(k + 1, 3) - 0.5f, dai_render_height(r));
        if (samples > 1 && film_.averages_edges()) dai_render_moment(r, k + 1);
        daigame::hold_screens(k > 0);
        if (!daigame::render_frame(camera, 1.0f, false, true) ||
            dai_render_readback(r, rgba.data(), rgba.size()) != DAI_OK) {
            *error = dai_render_last_error(r);
            return false;
        }
        average.add(rgba);
    }
    dai_render_moment(r, 0);
    average.finish(out);
    return true;
}

bool Projector::add_titles(double time, Picture *picture, std::string *error) {
    dai_renderer *r = daigame::renderer();
    return titles_.draw(time, dai_render_width(r), dai_render_height(r), picture, error);
}

bool Projector::take(const Shot &shot, double time, double high, Picture *out, std::string *error) {
    const Exposure exposure{ film_.samples, film_.shutter / film_.fps, shot.start, high - 1e-4 };
    return expose(shot, time, exposure, out, error);
}

// The shot before runs on while the next one fades in. Its pictures are all
// taken when the first of them is needed, so the two takes are not swapped back
// and forth.
bool Projector::outgoing(size_t shot, int index, Picture *out, std::string *error) {
    const Shot &before = film_.shots[shot - 1], &after = film_.shots[shot];
    if (tail_of_ != shot) {
        tail_.clear();
        for (int i = film_.picture_at(after.start); i < film_.dissolved_at(after); ++i)
            if (!take(before, i / (double)film_.fps, before.end + after.dissolve, &tail_[i], error)) return false;
        tail_of_ = shot;
    }
    const auto found = tail_.find(index);
    if (found == tail_.end()) {
        *error = "picture " + std::to_string(index) + " of the dissolve into '" + after.name + "' was not taken";
        return false;
    }
    *out = found->second;
    return true;
}

bool Projector::picture(int index, Picture *out, std::string *error) {
    const double time = index / (double)film_.fps;
    const size_t at = film_.shot_at(time);
    const Shot &shot = film_.shots[at];
    const double local = time - shot.start, left = shot.end - time, frame = 1.0 / film_.fps;
    Picture under;
    const bool dissolving = shot.dissolve > 0 && index < film_.dissolved_at(shot);
    if (dissolving && !outgoing(at, index, &under, error)) return false;
    if (!take(shot, time, shot.end, out, error)) return false;
    if (dissolving) {
        const Picture over = *out;
        crossfade(under, over, smooth((local + frame / 2) / shot.dissolve), out);
    }
    if (!add_titles(time, out, error)) return false;
    // over the titles too: a fade is the last thing that happens to a picture
    if (shot.fade_in > 0) fade(out, smooth(local / shot.fade_in), shot.fade_in_from);
    if (shot.fade_out > 0) fade(out, smooth((left - frame) / shot.fade_out), shot.fade_out_to);
    return true;
}

bool Projector::still(const Shot &shot, double time, const std::string &label, Picture *out, std::string *error) {
    const Exposure exposure{ 1, 0.0, shot.start, shot.end - 1e-4 };
    // with the film's own text: a sheet or a check has to see what the film shows
    if (!expose(shot, time, exposure, out, error) || !add_titles(time, out, error)) return false;
    if (label.empty()) return true;
    dai_renderer *r = daigame::renderer();
    return titles_.draw_one(label_title(label), 0.5, dai_render_width(r), dai_render_height(r), out, error);
}

}  // namespace daifilm
