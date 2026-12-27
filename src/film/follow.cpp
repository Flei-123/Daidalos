#include "follow.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

const float PI = 3.14159265f;
const size_t TRAIL_TICKS = 18;          // long enough that a rattling thing keeps a steady heading
const float MOVED = 0.08f;              // metres over the trail below which it stands
const float BLOW_REACH = 3.0f;          // metres around the node a touch is felt
const float BLOW_SHAKE = 0.1f;          // metres of camera shake of a full blow
const double BLOW_FADE = 0.25;          // seconds
const float ROOM = 1.15f;               // air around what must stay in the picture
const float WIDEST = 70.0f;             // degrees; beyond it the camera steps back instead
const float SENSOR_HEIGHT_MM = 24.0f;

const struct { const char *name; Move move; FollowOffsets offsets; } MOVES[] = {
    { "chase", Move::CHASE, { 7.0f, 0, 2.2f, 32 } },
    { "low", Move::LOW, { 4.5f, 25, 0.3f, 22 } },
    { "flyby", Move::FLYBY, { 3.0f, 90, 1.1f, 35 } },
    { "impact", Move::IMPACT, { 6.0f, 75, 0.9f, 40 } },
};

dai_vec3 sum(dai_vec3 a, dai_vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
dai_vec3 minus(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
dai_vec3 times(dai_vec3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
float dot(dai_vec3 a, dai_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(dai_vec3 a) { return std::sqrt(dot(a, a)); }
dai_vec3 unit(dai_vec3 a) { const float l = length(a); return l > 1e-5f ? times(a, 1 / l) : dai_vec3{ 0, 0, 1 }; }
dai_vec3 cross(dai_vec3 a, dai_vec3 b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

// How far off the view's axis the widest point is, as a tangent of the vertical half angle.
float needed_tangent(const std::vector<dai_vec3> &points, float aspect, const daigame::Camera &camera) {
    const dai_vec3 forward = unit(minus(camera.look, camera.eye));
    const dai_vec3 right = unit(cross(forward, { 0, 1, 0 })), up = cross(right, forward);
    float most = 0;
    for (const dai_vec3 &p : points) {
        const dai_vec3 to = minus(p, camera.eye);
        const float deep = std::max(0.5f, dot(to, forward));
        most = std::max({ most, std::fabs(dot(to, up)) / deep, std::fabs(dot(to, right)) / deep / aspect });
    }
    return most * ROOM;
}

}  // namespace

bool move_named(const std::string &name, Move *out) {
    for (const auto &m : MOVES)
        if (name == m.name) { *out = m.move; return true; }
    return false;
}

FollowOffsets offsets_of(Move move) { return MOVES[(int)move].offsets; }

std::vector<std::string> comma_names(const std::string &list) {
    std::vector<std::string> out;
    for (size_t at = 0; at < list.size();) {
        const size_t comma = std::min(list.find(',', at), list.size());
        if (comma > at) out.push_back(list.substr(at, comma - at));
        at = comma + 1;
    }
    return out;
}

void place_follow_camera(Move move, const Follow &follow, const FollowOffsets &offsets, daigame::Camera *camera) {
    const bool stays = move == Move::FLYBY || move == Move::IMPACT;
    const dai_vec3 ahead = follow.heading, right = cross(ahead, { 0, 1, 0 });
    const float a = offsets.angle * PI / 180.0f;
    const dai_vec3 away = sum(times(ahead, -std::cos(a)), times(right, std::sin(a)));
    camera->eye = sum(stays ? follow.anchor : follow.subject, times(away, offsets.radius));
    camera->eye.y += offsets.height;
    camera->look = follow.subject;
    // a chasing camera looks a little past it, so the way ahead is in the picture
    if (!stays) camera->look = sum(follow.subject, times(ahead, 1.5f));
    camera->fov = 2 * std::atan(SENSOR_HEIGHT_MM / 2 / offsets.lens) * 180 / PI;
}

void keep_in_picture(const Follow &follow, float aspect, daigame::Camera *camera) {
    std::vector<dai_vec3> points = follow.others;
    points.push_back(follow.subject);
    dai_vec3 middle{};
    for (const dai_vec3 &p : points) middle = sum(middle, times(p, 1.0f / points.size()));
    camera->look = middle;
    const float widest = std::tan(WIDEST * PI / 360.0f);
    for (int step = 0; step < 24 && needed_tangent(points, aspect, *camera) > widest; ++step)
        camera->eye = sum(middle, times(minus(camera->eye, middle), 1.15f));
    const float fov = 2 * std::atan(needed_tangent(points, aspect, *camera)) * 180 / PI;
    camera->fov = std::max(camera->fov, std::min(fov, WIDEST));
}

void Trail::sample(dai_vec3 position, const std::vector<daigame::Heard> &heard, double seconds) {
    past_.push_back(position);
    if (past_.size() > TRAIL_TICKS) past_.pop_front();
    dai_vec3 way = minus(past_.back(), past_.front());
    way.y = 0;
    if (length(way) > MOVED) heading_ = unit(way);
    for (const daigame::Heard &h : heard)
        if (length(minus(h.point, position)) < BLOW_REACH) blows_.push_back({ seconds, h.volume });
}

float Trail::jolt(double seconds) const {
    float out = 0;
    for (const auto &blow : blows_)
        if (seconds >= blow.first)
            out = std::max(out, blow.second * BLOW_SHAKE * (float)std::exp(-(seconds - blow.first) / BLOW_FADE));
    return out;
}

}  // namespace daifilm
