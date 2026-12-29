#include "review.hpp"

#include "../moment.hpp"
#include "picture_stats.hpp"
#include "screen.hpp"
#include "vocabulary.hpp"

#include <cstdio>

namespace daifilm {
namespace direction {
namespace {

const float SMALL_SHARE = 0.12f;        // of the picture's height
const float HIDDEN_BELOW = 0.85f;
const float ALIKE_COLOUR = 0.045f, BUSY_ENOUGH = 0.09f;
const float FLAT_SPREAD = 0.055f, DARK = 0.03f;
const float MOST_AIR = 0.05f;           // highest point of a figure, -1..1, below which there is too much above
const float EDGE = 1.02f;               // -1..1, with a hair of tolerance
const float EYES_AT_THE_EDGE = 0.92f;
const float DETAIL_PART = 0.4f;         // less of a body in the picture is a detail of it: hands, feet
const float SOFT_PART = 0.2f;           // focus off by this part of the distance
const float SECONDS_PER_WIDTH = 7.0f;   // the fastest a camera may turn and the eye still follow
const float BRIGHT_GROUND = 0.62f, BUSY_GROUND = 0.24f;

std::string percent(float part) { return std::to_string((int)std::lround(part * 100)) + " %"; }

Area area_of(const Frame2d &f, int width, int height) {
    const auto px = [&](float x) { return (int)((x + 1) / 2 * width); };
    const auto py = [&](float y) { return (int)((1 - y) / 2 * height); };
    return { px(f.left), py(f.top), px(f.right), py(f.bottom) };
}

// The subject against what is around it.
bool lost_in_background(const Picture &picture, int width, int height, const Frame2d &f) {
    const float w = f.right - f.left, h = f.top - f.bottom;
    const Frame2d core{ f.left + w * 0.2f, f.right - w * 0.2f, f.bottom + h * 0.2f, f.top - h * 0.1f };
    const Frame2d around{ f.left - w * 0.35f, f.right + w * 0.35f, f.bottom - h * 0.15f, f.top + h * 0.2f };
    const Stats in = stats_of(picture, width, height, area_of(core, width, height));
    const Stats out = stats_of(picture, width, height, area_of(around, width, height), area_of(f, width, height));
    if (!in.count || !out.count) return false;
    float apart = 0;
    for (int i = 0; i < 3; ++i) apart = std::max(apart, std::fabs(in.rgb[i] - out.rgb[i]));
    return apart < ALIKE_COLOUR && std::fabs(in.spread - out.spread) < BUSY_ENOUGH / 3 && in.spread < BUSY_ENOUGH;
}

// A shot set by hand names no size: a close one cuts the crown on purpose, but none its eyes.
bool loses_eyes(const daigame::Camera &camera, float aspect, const Subject &s, const Frame2d &f) {
    const float part = (std::min(f.top, 1.0f) - std::max(f.bottom, -1.0f)) / (f.top - f.bottom);
    float x = 0, y = 0;
    return f.top > EDGE && part > DETAIL_PART && project(camera, aspect, s.eyes, &x, &y) && y > EYES_AT_THE_EDGE;
}

void judge_room(const Shot &shot, double time, const daigame::Camera &camera, float aspect, const Subject &s,
                const Frame2d &f, Report &report) {
    const Size size = shot.frame ? shot.frame->size : Size::FULL;
    const float share = (f.top - f.bottom) / 2;
    if (share < SMALL_SHARE && (!shot.frame || size != Size::EXTREME_WIDE))
        report.add("small", shot.name, time, "'" + s.name + "' is only " + percent(share) +
                   " of the picture high: go closer or take a longer lens");
    if (!s.person || s.joint || size >= Size::CLOSE) return;
    if (shot.frame ? f.top > EDGE && f.bottom < -1.0f && size <= Size::FULL : loses_eyes(camera, aspect, s, f))
        report.add("headroom", shot.name, time, "the head of '" + s.name + "' is cut off: tilt up or widen the shot");
    else if (f.top > EDGE && size == Size::MEDIUM)
        report.add("headroom", shot.name, time, "the head of '" + s.name + "' is cut off: aim higher");
    else if (f.top < MOST_AIR && size >= Size::FULL)
        report.add("headroom", shot.name, time, "too much air above '" + s.name + "': aim lower or go closer");
}

void judge_solver(const Shot &shot, const Director &director, Report &report) {
    if (!director.frames()) return;
    const Setup &setup = director.setup();
    if (!setup.blocked.empty())
        report.add("blocked", shot.name, shot.start, setup.blocked + ": move the subject or what hides it, or change size=");
    else if (!setup.moved.empty() && (shot.frame->angle || shot.frame->lens))
        report.add("moved", shot.name, shot.start, setup.moved + "; write that angle= or lens= or clear the way");
}

}  // namespace

void Review::compose(const Shot &shot, double time, const Picture &picture, int width, int height,
                     const Moment &moment, const Director &director, ShotRecord *record) {
    judge_solver(shot, director, report_);
    const Stats all = stats_of(picture, width, height, { 0, 0, width, height });
    if (all.spread < FLAT_SPREAD && all.luma > DARK && !shot.footage)
        report_.add("flat", shot.name, time,
                    "everything is equally bright: add a light line (ratio=4) or lower env.ambient");
    const std::string name = shot.frame ? shot.frame->subjects[0] : subject_of(shot);
    Subject s;
    std::string unused;
    if (name.empty() || shot.footage || !find_subject(name, &s, &unused)) return;
    const float aspect = (float)film_.width / film_.height;
    const daigame::Camera &camera = moment.view.camera;
    record->subject = s.name;
    record->bearing = heading_of(camera.eye - s.eyes);
    Frame2d f;
    if (!outline(camera, aspect, s, &f)) return;
    record->share = (f.top - f.bottom) / 2;
    judge_room(shot, time, camera, aspect, s, f, report_);
    Subject other;
    const std::string partner = !shot.frame ? "" : !shot.frame->over.empty() ? shot.frame->over
                              : !shot.frame->toward.empty() ? shot.frame->toward
                              : shot.frame->subjects.size() > 1 ? shot.frame->subjects[1] : "";
    if (!partner.empty() && find_subject(partner, &other, &unused)) {
        const Subject &a = s.name < other.name ? s : other, &b = s.name < other.name ? other : s;
        record->line = a.name + "|" + b.name;
        record->line_side = dot(camera.eye - a.eyes, right_of(b.eyes - a.eyes)) < 0 ? -1.0f : 1.0f;
    }
    Obstacles obstacles;
    obstacles.gather({ s });      // a partner covering the subject counts too
    std::string by;
    const float seen = obstacles.seen(camera.eye, shown(camera, aspect, s.points), &by);
    if (seen < HIDDEN_BELOW)
        report_.add("hidden", shot.name, time, percent(1 - seen) + " of '" + s.name + "' is behind '" + by +
                    "': turn angle= or move what is in the way");
    if (lost_in_background(picture, width, height, f))
        report_.add("background", shot.name, time, "'" + s.name +
                    "' has the colour and brightness of what is behind: light it from behind (style=rim)");
    const float away = metres_ahead(camera, s.eyes), focus = moment.view.focus;
    if (focus > 0 && std::fabs(away - focus) > SOFT_PART * away)
        report_.add("soft", shot.name, time, "'" + s.name + "' is out of focus: set cam.focus @" +
                    s.name.substr(0, s.name.find('.')));
}

void Review::speed(const Shot &shot, double time, const daigame::Camera &camera, ShotRecord *record) {
    const dai_vec3 forward = unit(camera.look - camera.eye);
    const double since = time - record->time;
    const bool meant = shot.frame && (shot.frame->motion == Motion::WHIP || shot.frame->motion == Motion::HANDHELD);
    bool shaking = false;
    for (const Track &t : shot.tracks) shaking = shaking || t.target == "cam.shake" || t.target == "cam.follow";
    if (record->seen && since > 0 && !meant && !shaking) {
        const float turned = std::acos(std::min(1.0f, std::max(-1.0f, dot(forward, record->forward))));
        const float across = 2 * std::atan(std::tan(radians(camera.fov) / 2) * film_.width / film_.height);
        if (turned / since > across / SECONDS_PER_WIDTH * 1.1)
            report_.add("speed", shot.name, time,
                        "the camera sweeps faster than a picture width in 7 s: lower speed= or use move=whip");
    }
    record->forward = forward;
    record->time = time;
}

void Review::titles(const Shot &shot, double time, const Picture &picture, int width, int height) {
    for (const Title &title : film_.titles) {
        if (time < title.start || time >= title.end) continue;
        Layout layout;
        std::string unused;
        if (title.style.ground > 0 || !lay_out(title, time - title.start, width, height, fonts_, &layout, &unused))
            continue;
        const Box &b = layout.block;
        if (b.empty()) continue;
        const Area text{ (int)b.left, (int)b.top, (int)b.right, (int)b.bottom };
        const int pad = std::max(2, (text.bottom - text.top) / 3);
        const Area wider{ text.left - pad * 3, text.top - pad, text.right + pad * 3, text.bottom + pad };
        const Stats ground = stats_of(picture, width, height, wider, text);
        if (ground.luma > BRIGHT_GROUND || ground.spread > BUSY_GROUND)
            report_.add("title", shot.name, time,
                        "a title stands on a bright or busy picture and is hard to read: give it ground=0.6");
    }
}

void Review::look(size_t index, double time, const Picture &picture, int width, int height, const Moment &moment,
                  const Director &director) {
    const Shot &shot = film_.shots[index];
    ShotRecord &record = records_[index];
    const float luma = stats_of(picture, width, height, { 0, 0, width, height }).luma;
    if (!record.seen) record.first_luma = luma;
    record.last_luma = luma;
    if (!shot.footage) speed(shot, time, moment.view.camera, &record);
    record.seen = true;
    if (record.composed || time < (shot.start + shot.end) / 2 - 0.5 / film_.fps) return;
    record.composed = true;
    compose(shot, time, picture, width, height, moment, director, &record);
    titles(shot, time, picture, width, height);
}

void Review::finish() { judge_sequence(film_, records_, report_); }

}  // namespace direction
}  // namespace daifilm
