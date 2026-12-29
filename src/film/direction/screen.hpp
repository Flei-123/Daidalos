// Where points of the world land in the picture of a camera.
#ifndef DAI_FILM_DIRECTION_SCREEN_HPP
#define DAI_FILM_DIRECTION_SCREEN_HPP

#include "game.hpp"
#include "subject.hpp"
#include "vec.hpp"

namespace daifilm {
namespace direction {

// -1..1 across (left to right) and up. false behind the camera.
inline bool project(const daigame::Camera &camera, float aspect, dai_vec3 point, float *x, float *y) {
    const dai_vec3 forward = unit(camera.look - camera.eye), level = right_of(forward), rise = cross(level, forward);
    const float roll = radians(camera.roll);
    const dai_vec3 right = level * std::cos(roll) - rise * std::sin(roll), up = rise * std::cos(roll) + level * std::sin(roll);
    const dai_vec3 to = point - camera.eye;
    const float depth = dot(to, forward), tall = std::tan(radians(camera.fov) / 2);
    if (depth <= camera.near_plane) return false;
    *x = dot(to, right) / (depth * tall * aspect);
    *y = dot(to, up) / (depth * tall) - camera.shift;
    return true;
}

struct Frame2d {
    float left = 1, right = -1, bottom = 1, top = -1;       // -1..1
};

// The subject's upright box in the picture. false if all of it is behind the camera.
inline bool outline(const daigame::Camera &camera, float aspect, const Subject &s, Frame2d *out) {
    const float half = (s.joint ? s.height * 0.1f : s.width) / 2;
    const float low = s.joint ? s.eyes.y - half : s.base.y, high = s.joint ? s.eyes.y + half : s.base.y + s.height;
    const dai_vec3 middle = s.joint ? s.eyes : s.base, side = right_of(s.eyes - camera.eye) * half;
    bool any = false;
    Frame2d f{ 1e9f, -1e9f, 1e9f, -1e9f };
    for (float height : { low, high })
        for (float sign : { -1.0f, 1.0f }) {
            const dai_vec3 at{ middle.x + side.x * sign, height, middle.z + side.z * sign };
            float x = 0, y = 0;
            if (!project(camera, aspect, at, &x, &y)) continue;
            any = true;
            f = { std::min(f.left, x), std::max(f.right, x), std::min(f.bottom, y), std::max(f.top, y) };
        }
    *out = f;
    return any;
}

}  // namespace direction
}  // namespace daifilm

#endif
