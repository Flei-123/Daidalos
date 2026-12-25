#include "screens.hpp"

#include "paths.hpp"
#include "video_time.hpp"

#include <algorithm>

namespace daifilm {
namespace {

// The picture in the middle of the canvas, black around it.
const uint8_t *centred(const Frame &frame, uint32_t width, uint32_t height, std::vector<uint8_t> &canvas) {
    if (frame.width == width && frame.height == height) return frame.rgb.data();
    canvas.assign((size_t)width * height * 3, 0);
    const size_t left = (width - frame.width) / 2, top = (height - frame.height) / 2;
    for (size_t y = 0; y < frame.height; ++y)
        std::copy_n(&frame.rgb[y * frame.width * 3], (size_t)frame.width * 3, &canvas[((top + y) * width + left) * 3]);
    return canvas.data();
}

}  // namespace

VideoSource *Screens::source(const Video &video, std::string *error) {
    Screen &screen = screens_[&video];
    if (!screen.source)
        screen.source = open_video(in_project(project_, video.file), video.fps > 0 ? video.fps : film_.fps, error);
    if (!screen.source) *error = "line " + std::to_string(video.line) + ": " + *error;
    return screen.source.get();
}

bool Screens::open_all(std::string *error) {
    for (const Video &video : film_.videos)
        if (!source(video, error)) return false;
    for (const Shot &shot : film_.shots) {
        for (const Video &video : shot.videos)
            if (!source(video, error)) return false;
        if (shot.footage && !source(*shot.footage, error)) return false;
    }
    return true;
}

bool Screens::size_display(const Video &video, float surface, Screen &screen, std::string *error) {
    uint32_t width = 0, height = 0;
    display_size(screen.source->width(), screen.source->height(), video.aspect > 0 ? video.aspect : surface, &width,
                 &height);
    if (screen.display && width == screen.width && height == screen.height) return true;
    if (screen.display) dai_render_texture_destroy(renderer_, screen.display);
    screen.width = width;
    screen.height = height;
    screen.picture = -1;
    screen.display = dai_render_display_create(renderer_, width, height, video.white);
    if (!screen.display) *error = std::string("video ") + video.file + ": " + dai_render_last_error(renderer_);
    return screen.display != 0;
}

bool Screens::update(const Video &video, double time, Screen &screen, std::string *error) {
    const float surface = dai_render_material_aspect(renderer_, video.material.c_str());
    if (surface < 0) return true;           // not in this scene, or not loaded yet
    screen.found = true;
    if (!size_display(video, surface, screen, error)) return false;
    const long wanted = video_picture(video, time, screen.source->count(), screen.source->rate());
    if (wanted != screen.picture) {
        const Frame *frame = screen.source->read(wanted, error);
        if (!frame) return false;
        dai_render_display_write(renderer_, screen.display, centred(*frame, screen.width, screen.height, canvas_));
        screen.picture = wanted;
    }
    dai_render_material_show(renderer_, video.material.c_str(), screen.display);
    return true;
}

bool Screens::show(dai_renderer *renderer, const Shot &shot, double time, std::string *error) {
    renderer_ = renderer;
    const std::vector<const Video *> playing = videos_of(film_, shot);
    // a material that another shot played on, and this one does not, has its
    // own look back; one that changes recordings is switched by the loop below
    for (const auto &entry : screens_) {
        const std::string &material = entry.first->material;
        if (entry.second.display &&
            std::none_of(playing.begin(), playing.end(), [&](const Video *v) { return v->material == material; }))
            dai_render_material_show(renderer_, material.c_str(), 0);
    }
    for (const Video *video : playing)
        if (!source(*video, error) || !update(*video, time, screens_[video], error)) return false;
    return true;
}

std::vector<const Video *> Screens::unseen() const {
    std::vector<const Video *> out;
    for (const auto &entry : screens_)
        if (entry.second.source && !entry.second.found && !entry.first->material.empty()) out.push_back(entry.first);
    return out;
}

void Screens::release() {
    for (auto &entry : screens_) {
        if (entry.second.display) dai_render_texture_destroy(renderer_, entry.second.display);
        entry.second.display = 0;
        entry.second.picture = -1;
    }
}

}  // namespace daifilm
