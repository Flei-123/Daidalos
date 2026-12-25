#include "projector.hpp"

#include "staging.hpp"
#include "video_time.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

const double CAPTION_FADE = 0.2;    // seconds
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

size_t shot_at(const Film &film, double time) {
    size_t i = 0;
    while (i + 1 < film.shots.size() && time >= film.shots[i + 1].start - 1e-6) ++i;
    return i;
}

bool Projector::expose(const Shot &shot, double time, const Exposure &exposure, const std::vector<TextLine> &text,
                       Picture *out, std::string *error) {
    dai_renderer *r = daigame::renderer();
    std::vector<uint8_t> rgba((size_t)dai_render_width(r) * dai_render_height(r) * 4);
    Average average;
    average.start(rgba.size() / 4);
    if (!captions_.show(r, text, error)) return false;
    for (int k = 0; k < exposure.samples; ++k) {
        const double offset = ((k + 0.5) / exposure.samples - 0.5) * exposure.shutter;
        Moment moment;
        if (!stage_.show(shot, std::min(exposure.high, std::max(exposure.low, time + offset)), &moment, error))
            return false;
        // after the scene stands, so its materials exist; `time` and not the
        // sub frame's: a screen read between two pictures would be a double image
        if (!videos_of(film_, shot).empty()) daigame::paint_materials();
        if (!screens_.show(r, shot, time, error)) return false;
        if (!daigame::override_effects(moment.effects, error)) return false;
        daigame::Camera camera = moment.view.camera;
        if (exposure.samples > 1)
            camera = shifted(camera, halton(k + 1, 2) - 0.5f, halton(k + 1, 3) - 0.5f, dai_render_height(r));
        if (exposure.samples > 1 && film_.averages_edges()) dai_render_moment(r, k + 1);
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

std::vector<TextLine> Projector::subtitles(double time) const {
    std::vector<TextLine> lines;
    for (const Caption &c : film_.captions) {
        if (time < c.start || time >= c.end) continue;
        const float alpha = (float)std::min(1.0, std::min(time - c.start, c.end - time) / CAPTION_FADE + 0.15);
        lines.push_back({ c.text, c.size, c.height, { c.color[0], c.color[1], c.color[2] }, alpha });
    }
    return lines;
}

bool Projector::take(const Shot &shot, double time, double high, Picture *out, std::string *error) {
    const Exposure exposure{ film_.samples, film_.shutter / film_.fps, shot.start, high - 1e-4 };
    return expose(shot, time, exposure, subtitles(time), out, error);
}

// The shot before runs on while the next one fades in. Its pictures are all
// taken when the first of them is needed, so the two takes are not swapped back
// and forth.
bool Projector::outgoing(size_t shot, int index, Picture *out, std::string *error) {
    const Shot &before = film_.shots[shot - 1], &after = film_.shots[shot];
    if (tail_of_ != shot) {
        tail_.clear();
        const int first = film_.picture_at(after.start);
        for (int i = first; i / (double)film_.fps < after.start + after.dissolve; ++i)
            if (!take(before, i / (double)film_.fps, before.end + after.dissolve, &tail_[i], error)) return false;
        tail_of_ = shot;
    }
    const auto found = tail_.find(index);
    if (found == tail_.end()) return false;
    *out = found->second;
    return true;
}

bool Projector::picture(int index, Picture *out, std::string *error) {
    const double time = index / (double)film_.fps;
    const size_t at = shot_at(film_, time);
    const Shot &shot = film_.shots[at];
    const double local = time - shot.start, left = shot.end - time, frame = 1.0 / film_.fps;
    Picture under;
    const bool dissolving = shot.dissolve > 0 && local < shot.dissolve;
    if (dissolving && !outgoing(at, index, &under, error)) return false;
    if (!take(shot, time, shot.end, out, error)) return false;
    if (dissolving) {
        const Picture over = *out;
        crossfade(under, over, smooth((local + frame / 2) / shot.dissolve), out);
    }
    float level = 1;
    if (shot.fade_in > 0) level *= smooth(local / shot.fade_in);
    if (shot.fade_out > 0) level *= smooth((left - frame) / shot.fade_out);
    fade(out, level);
    return true;
}

bool Projector::still(const Shot &shot, double time, const std::string &label, Picture *out, std::string *error) {
    // with the film's own text: a sheet or a check has to see what the film shows
    std::vector<TextLine> text = subtitles(time);
    if (!label.empty()) text.push_back({ label, 0.085f, 0.07f, { 1.0f, 0.85f, 0.2f }, 1.0f });
    const Exposure exposure{ 1, 0.0, shot.start, shot.end - 1e-4 };
    return expose(shot, time, exposure, text, out, error);
}

}  // namespace daifilm
