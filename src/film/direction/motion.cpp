#include "motion.hpp"

#include "../shake.hpp"
#include "vec.hpp"

#include <algorithm>

namespace daifilm {
namespace direction {
namespace {

const float SENSOR_HEIGHT_MM = 24.0f;
const double WHIP_SECONDS = 0.3;
const float REVEAL_PART = 0.7f;             // of the shot until the subject stands clear
const float HANDHELD_METRES_PER_METRE = 0.004f;
const float HANDHELD_RATE = 0.9f;

// speed= when the shot says none: percent of the distance, of the picture or of
// its height per second; degrees per second for orbit; percent strength for handheld.
float default_speed(Motion m) {
    switch (m) {
        case Motion::PUSH: case Motion::PULL: return 3;
        case Motion::PAN: return 7;
        case Motion::TILT: return 6;
        case Motion::TRACK: return 8;
        case Motion::ORBIT: return 6;
        case Motion::CRANE: return 10;
        case Motion::DOLLY_ZOOM: return 6;
        default: return 100;
    }
}

float smooth(float x) {
    x = std::max(0.0f, std::min(1.0f, x));
    return x * x * (3 - 2 * x);
}

struct Move {
    const Setup &s;
    daigame::Camera &c;
    dai_vec3 forward, right;

    void slide(dai_vec3 by) { c.eye = c.eye + by; c.look = c.look + by; }
    void turn(dai_vec3 by) { c.look = c.look + by; }
    // Nearer (below 1) or further along the line to the aim.
    void reach(float factor) {
        const dai_vec3 by = (s.eye - s.aim) * (factor - 1);
        slide(by);
    }
    float width() const { return s.picture * s.aspect; }
};

void orbit(Move &m, float degrees) {
    const dai_vec3 eye = m.c.eye - m.s.aim, look = m.c.look - m.s.aim;
    const float cs = std::cos(radians(degrees)), sn = std::sin(radians(degrees));
    const auto turned = [&](dai_vec3 v) { return dai_vec3{ v.x * cs + v.z * sn, v.y, v.z * cs - v.x * sn }; };
    m.c.eye = m.s.aim + turned(eye);
    m.c.look = m.s.aim + turned(look);
}

void move_camera(Move &m, const Frame &f, double local, double length) {
    const float speed = f.speed.value_or(default_speed(f.motion));
    const float middle = (float)(local - length / 2), rate = speed / 100;
    const float lead = m.s.gaze != 0 ? m.s.gaze : 1.0f;
    const float u = length > 0 ? (float)(local / length) : 0.0f;
    switch (f.motion) {
        case Motion::PUSH: m.reach(1 - rate * middle); break;
        case Motion::PULL: m.reach(1 + rate * middle); break;
        case Motion::PAN: m.turn(m.right * (lead * rate * middle * m.width())); break;
        case Motion::TILT: m.turn({ 0, rate * middle * m.s.picture, 0 }); break;
        case Motion::TRACK: m.slide(m.right * (lead * rate * middle * m.width())); break;
        case Motion::ORBIT: orbit(m, speed * middle); break;
        case Motion::CRANE: m.c.eye.y += rate * middle * m.s.distance; break;
        case Motion::WHIP: m.turn(m.right * ((1 - smooth((float)(local / WHIP_SECONDS))) * -1.5f * m.width())); break;
        case Motion::REVEAL:
            m.slide(m.right * (m.s.reveal * (1 - smooth(u / REVEAL_PART))));
            break;
        case Motion::DOLLY_ZOOM: {
            // the subject keeps its size while everything behind it swells or shrinks
            const float factor = std::max(0.4f, 1 - rate * middle);
            m.reach(factor);
            m.c.fov = 2 * std::atan(SENSOR_HEIGHT_MM / 2 / (m.s.lens * factor)) * 180 / PI;
            break;
        }
        case Motion::HANDHELD:
            shake_camera(&m.c, local, HANDHELD_METRES_PER_METRE * m.s.distance * rate, HANDHELD_RATE, 7);
            break;
        case Motion::STATIC: break;
    }
}

bool goes_with_subject(Motion m) {
    return m == Motion::TRACK || m == Motion::ORBIT || m == Motion::HANDHELD || m == Motion::WHIP ||
           m == Motion::DOLLY_ZOOM;
}

}  // namespace

daigame::Camera camera_at(const Setup &s, const Frame &f, double local, double length, dai_vec3 travelled) {
    daigame::Camera c;
    c.eye = s.eye;
    c.look = s.look;
    c.fov = 2 * std::atan(SENSOR_HEIGHT_MM / 2 / s.lens) * 180 / PI;
    c.roll = s.roll;
    Move move{ s, c, unit(s.look - s.eye), right_of(s.look - s.eye) };
    move_camera(move, f, local, length);
    if (f.motion == Motion::PAN || f.motion == Motion::TILT) move.turn(travelled);
    if (goes_with_subject(f.motion)) move.slide(travelled);
    return c;
}

}  // namespace direction
}  // namespace daifilm
