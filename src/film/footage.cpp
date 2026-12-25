#include "footage.hpp"

#include "video_time.hpp"

#include "dai_ui.h"

#include <algorithm>

namespace daifilm {

bool Footage::upload(const Frame &frame, std::string *error) {
    const uint32_t width = (uint32_t)dai_render_width(renderer_), height = (uint32_t)dai_render_height(renderer_);
    // a canvas of the film's shape that just holds the whole picture
    uint32_t canvas_width = 0, canvas_height = 0;
    display_size(frame.width, frame.height, (double)width / height, &canvas_width, &canvas_height);
    const uint32_t left = (canvas_width - frame.width) / 2, top = (canvas_height - frame.height) / 2;
    rgba_.assign((size_t)canvas_width * canvas_height * 4, 0);
    for (size_t i = 3; i < rgba_.size(); i += 4) rgba_[i] = 255;
    for (uint32_t y = 0; y < frame.height; ++y) {
        const uint8_t *from = &frame.rgb[(size_t)y * frame.width * 3];
        uint8_t *to = &rgba_[((size_t)(top + y) * canvas_width + left) * 4];
        for (uint32_t x = 0; x < frame.width; ++x) std::copy_n(from + x * 3, 3, to + x * 4);
    }
    if (texture_) dai_render_texture_destroy(renderer_, texture_);
    texture_ = dai_render_texture_create(renderer_, rgba_.data(), canvas_width, canvas_height, DAI_TEXTURE_VALUES);
    if (!texture_) *error = dai_render_last_error(renderer_);
    return texture_ != 0;
}

bool Footage::show(dai_renderer *renderer, Screens &screens, const Video &video, double time, std::string *error) {
    if (renderer_ != renderer) release();
    renderer_ = renderer;
    VideoSource *source = screens.source(video, error);
    if (!source) return false;
    const long wanted = video_picture(video, time, source->count(), source->rate());
    if (video_ != &video || picture_ != wanted) {
        const Frame *frame = source->read(wanted, error);
        if (!frame || !upload(*frame, error)) return false;
        video_ = &video;
        picture_ = wanted;
    }
    const float w = (float)dai_render_width(renderer), h = (float)dai_render_height(renderer);
    const uint32_t white = 0xFFFFFFFF;
    const dai_ui_vertex quad[6] = { { 0, 0, 0, 0, white }, { w, 0, 1, 0, white }, { w, h, 1, 1, white },
                                    { 0, 0, 0, 0, white }, { w, h, 1, 1, white }, { 0, h, 0, 1, white } };
    const uint32_t count = 6, texture = texture_;
    dai_render_ui(renderer, quad, count, &count, &texture, 1);
    return true;
}

void Footage::hide() {
    if (renderer_) dai_render_ui(renderer_, nullptr, 0, nullptr, nullptr, 0);
}

void Footage::release() {
    hide();
    if (texture_) dai_render_texture_destroy(renderer_, texture_);
    texture_ = 0;
    video_ = nullptr;
    picture_ = -1;
    renderer_ = nullptr;
}

}  // namespace daifilm
