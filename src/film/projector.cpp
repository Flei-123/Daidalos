#include "projector.hpp"

#include "staging.hpp"
#include "video_time.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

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

void count_gpu(dai_renderer *r, Spent *spent) {
    double ms = 0;
    for (uint32_t i = 0; const char *name = dai_render_gpu_pass(r, i, &ms); ++i) spent->add_gpu(name, ms / 1000);
}

// The moment of frame `k` of the picture at `time`.
double moment_of(double time, const Exposure &exposure, int k) {
    const double offset = ((k + 0.5) / exposure.samples - 0.5) * exposure.shutter;
    return std::min(exposure.high, std::max(exposure.low, time + offset));
}

// While it lives, the renderer's frames are parts of the picture of that number.
class Gathering {
public:
    Gathering(dai_renderer *r, long picture) : r_(r) { daigame::seed_grain(picture); }
    ~Gathering() {
        dai_render_gather(r_, 0, 1);
        daigame::open_shutter(-1);
        daigame::seed_grain(-1);
    }
    Gathering(const Gathering &) = delete;
    Gathering &operator=(const Gathering &) = delete;
    void next(int index, int count, float smeared) {
        dai_render_gather(r_, (uint32_t)index, (uint32_t)count);
        daigame::open_shutter(smeared);
    }

private:
    dai_renderer *r_;
};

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

// How much of the way since the last moment is smeared, so that this one reaches as far as
// the next: `length` seconds of it. Between two pictures the shutter was closed for a while.
float Projector::smeared(const Shot &shot, double moment, double length) {
    const double since = moment - last_moment_;
    const bool goes_on = &shot == last_shot_ && since > 0 && since * film_.fps < 2;
    last_shot_ = &shot;
    last_moment_ = moment;
    return goes_on ? (float)std::min(length / since, 1.0) : 0.0f;
}

// Things are smeared from the last moment of the picture before, the one at `time`. When that
// was not drawn, it is looked at: a part of a film equals the whole.
bool Projector::pass_over_last(const Shot &shot, double time, const Exposure &exposure, std::string *error) {
    const double last = moment_of(time, exposure, exposure.samples - 1);
    if (shot.footage || time < shot.start || (&shot == last_shot_ && last == last_moment_)) return true;
    Moment moment;
    if (!stage_.show(shot, last, &moment, error)) return false;
    daigame::pass_over(moment.view.camera, moment.between);
    last_shot_ = &shot;
    last_moment_ = last;
    return true;
}

bool Projector::expose(const Shot &shot, double time, const Exposure &exposure, std::string *error) {
    dai_renderer *r = daigame::renderer();
    const int samples = exposure.samples;
    Gathering frames(r, std::lround(time * film_.fps));
    for (int k = 0; k < samples; ++k) {
        const double at = moment_of(time, exposure, k);
        Moment moment;
        {
            const Stopwatch playing(&spent_.play);
            if (!stage_.show(shot, at, &moment, error)) return false;
            if (!sources(shot, time, error) || !daigame::override_effects(moment.effects, error)) return false;
        }
        frames.next(k, samples, smeared(shot, at, exposure.shutter / samples));
        daigame::hold_screens(k > 0);
        const Stopwatch drawing(&spent_.draw);
        if (!daigame::render_frame(moment.view.camera, moment.between, false, true)) {
            *error = dai_render_last_error(r);
            return false;
        }
        count_gpu(r, &spent_);
    }
    return true;
}

bool Projector::collect(const Deliver &deliver, std::string *error) {
    dai_renderer *r = daigame::renderer();
    Plate plate;
    plate.index = on_the_way_.front().index;
    plate.beneath = on_the_way_.front().beneath;
    plate.rgba.resize((size_t)dai_render_width(r) * dai_render_height(r) * 4);
    on_the_way_.pop_front();
    {
        const Stopwatch fetching(&spent_.fetch);
        if (dai_render_readback_end(r, plate.rgba.data(), plate.rgba.size()) != DAI_OK) {
            *error = dai_render_last_error(r);
            return false;
        }
    }
    return deliver(std::move(plate), error);
}

bool Projector::take(const Shot &shot, double high, OnTheWay what, const Deliver &deliver, std::string *error) {
    dai_renderer *r = daigame::renderer();
    // footage stands still within a picture and has no edges to smooth
    const Exposure exposure{ shot.footage ? 1 : film_.samples, film_.shutter / film_.fps, shot.start, high - 1e-4 };
    if (!pass_over_last(shot, (what.index - 1) / (double)film_.fps, exposure, error)) return false;
    if (!expose(shot, what.index / (double)film_.fps, exposure, error)) return false;
    if (dai_render_readback_waiting(r) == DAI_READBACKS && !collect(deliver, error)) return false;
    if (dai_render_readback_begin(r) != DAI_OK) {
        *error = std::string("the picture did not come out of the graphics card: ") + dai_render_last_error(r);
        return false;
    }
    on_the_way_.push_back(what);
    return true;
}

// The shot before runs on while the next one fades in. Its pictures are all drawn
// before the first of the next, so the two takes are not swapped back and forth.
bool Projector::dissolving_away(const Shot &before, const Shot &after, int first, int last, const Deliver &deliver,
                                std::string *error) {
    for (int i = first; i < std::min(last, film_.dissolved_at(after)); ++i)
        if (!take(before, before.end + after.dissolve, { i, true }, deliver, error)) return false;
    return true;
}

bool Projector::draw(int first, int last, const Deliver &deliver, std::string *error) {
    const Shot *before = nullptr;
    for (int i = first; i < last; ++i) {
        const size_t at = film_.shot_at(i / (double)film_.fps);
        const Shot &shot = film_.shots[at];
        if (&shot != before && at > 0 && shot.dissolve > 0 &&
            !dissolving_away(film_.shots[at - 1], shot, i, last, deliver, error)) return false;
        before = &shot;
        if (!take(shot, shot.end, { i, false }, deliver, error)) return false;
    }
    while (!on_the_way_.empty())
        if (!collect(deliver, error)) return false;
    return true;
}

bool Projector::still(const Shot &shot, double time, const std::string &label, Picture *out, std::string *error) {
    const Exposure exposure{ 1, 0.0, shot.start, shot.end - 1e-4 };
    if (!expose(shot, time, exposure, error)) return false;
    dai_renderer *r = daigame::renderer();
    const int width = (int)dai_render_width(r), height = (int)dai_render_height(r);
    std::vector<uint8_t> rgba((size_t)width * height * 4);
    if (dai_render_readback(r, rgba.data(), rgba.size()) != DAI_OK) {
        *error = dai_render_last_error(r);
        return false;
    }
    *out = without_alpha(rgba);
    // with the film's own text: a sheet or a check has to see what the film shows
    if (!titles_.draw(time, width, height, out, error)) return false;
    return label.empty() || titles_.draw_one(label_title(label), 0.5, width, height, out, error);
}

}  // namespace daifilm
