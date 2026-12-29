// Where points of the world land in the picture of a camera.
#ifndef DAI_FILM_DIRECTION_SCREEN_HPP
#define DAI_FILM_DIRECTION_SCREEN_HPP

#include "game.hpp"
#include "subject.hpp"
#include "vec.hpp"

#include <algorithm>
#include <vector>

namespace daifilm {
namespace direction {

// The three directions of a picture.
struct Axes {
    dai_vec3 forward, right, up;
    explicit Axes(const daigame::Camera &camera) : forward(unit(camera.look - camera.eye)) {
        const dai_vec3 level = right_of(forward), rise = cross(level, forward);
        const float roll = radians(camera.roll);
        right = level * std::cos(roll) - rise * std::sin(roll);
        up = rise * std::cos(roll) + level * std::sin(roll);
    }
};

// -1..1 across (left to right) and up. false behind the camera.
inline bool project(const daigame::Camera &camera, float aspect, dai_vec3 point, float *x, float *y) {
    const Axes axes(camera);
    const dai_vec3 to = point - camera.eye;
    const float depth = dot(to, axes.forward), tall = std::tan(radians(camera.fov) / 2);
    if (depth <= camera.near_plane) return false;
    *x = dot(to, axes.right) / (depth * tall * aspect);
    *y = dot(to, axes.up) / (depth * tall) - camera.shift;
    return true;
}

// The way the camera looks through a place of its picture, one metre deep.
inline dai_vec3 look_through(const daigame::Camera &camera, float aspect, float x, float y) {
    const Axes axes(camera);
    const float tall = std::tan(radians(camera.fov) / 2);
    return axes.forward + axes.right * (x * tall * aspect) + axes.up * ((y + camera.shift) * tall);
}

// Those of the points that land in the picture.
inline std::vector<dai_vec3> shown(const daigame::Camera &camera, float aspect, const std::vector<dai_vec3> &points) {
    std::vector<dai_vec3> out;
    float x = 0, y = 0;
    for (const dai_vec3 &p : points)
        if (project(camera, aspect, p, &x, &y) && std::fabs(x) <= 1 && std::fabs(y) <= 1) out.push_back(p);
    return out;
}

// A rectangle of the picture, -1..1; holds nothing until it takes something in.
struct Frame2d {
    float left = 1e9f, right = -1e9f, bottom = 1e9f, top = -1e9f;
    void take_in(float x, float y) {
        left = std::min(left, x);
        right = std::max(right, x);
        bottom = std::min(bottom, y);
        top = std::max(top, y);
    }
};

// Takes off the ends of an upright line that are behind the camera. false if all of it is.
inline bool cut_behind(const daigame::Camera &camera, dai_vec3 *low, dai_vec3 *high) {
    const dai_vec3 forward = unit(camera.look - camera.eye), way = *high - *low;
    const float nearest = camera.near_plane * 1.01f;
    const float at_low = dot(*low - camera.eye, forward) - nearest, at_high = dot(*high - camera.eye, forward) - nearest;
    if (at_low < 0 && at_high < 0) return false;
    if (at_low < 0) *low = *low + way * (at_low / (at_low - at_high));
    if (at_high < 0) *high = *high - way * (at_high / (at_high - at_low));
    return true;
}

// The subject's upright box in the picture. false if all of it is behind the camera.
inline bool outline(const daigame::Camera &camera, float aspect, const Subject &s, Frame2d *out) {
    const float half = (s.joint ? s.height * 0.1f : s.width) / 2;
    const float low = s.joint ? s.eyes.y - half : s.base.y, high = s.joint ? s.eyes.y + half : s.base.y + s.height;
    const dai_vec3 middle = s.joint ? s.eyes : s.base, side = right_of(s.eyes - camera.eye) * half;
    bool any = false;
    *out = Frame2d();
    for (float sign : { -1.0f, 1.0f }) {
        dai_vec3 foot{ middle.x + side.x * sign, low, middle.z + side.z * sign }, crown{ foot.x, high, foot.z };
        if (!cut_behind(camera, &foot, &crown)) continue;
        for (const dai_vec3 &at : { foot, crown }) {
            float x = 0, y = 0;
            if (!project(camera, aspect, at, &x, &y)) continue;
            any = true;
            out->take_in(x, y);
        }
    }
    return any;
}

}  // namespace direction
}  // namespace daifilm

#endif
