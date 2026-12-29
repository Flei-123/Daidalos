#include "solver.hpp"

#include "../lens.hpp"
#include "composition.hpp"
#include "screen.hpp"
#include "vec.hpp"
#include "vocabulary.hpp"

#include <algorithm>
#include <cstdio>

namespace daifilm {
namespace direction {
namespace {

const float ENOUGH_SEEN = 0.85f;
const float WIDEST_LENS = 18.0f;
const float THIRD = 0.17f;              // off the middle, towards a third
const float EDGE_AIR = 0.05f;           // of the picture, beside a whole subject
const float SIDEWAYS = 0.25f;           // gaze below this counts as looking at the camera
// Tried in this order: what was asked, then ever further from it.
const float TURNS[] = { 0, 15, -15, 30, -30, 45, -45, 65, -65, 90, -90, 120, -120, 150, -150, 180 };
const float CLOSER[] = { 1.0f, 0.75f, 0.55f };      // a wider lens from nearer keeps the size
const float RAISES[] = { 0, 14 };
// The camera behind a shoulder, in heads of that partner. Beside it at least by the
// partner's width, or a wide one covers who the shot is about.
const float SHOULDER_BACK = 3.0f, SHOULDER_SIDE = 1.5f, SHOULDER_UP = 0.4f;
const float SMALLEST_HEAD = 0.2f, BIGGEST_HEAD = 0.6f;       // metres
// Further out and higher until the partner no longer covers the subject.
const float SHOULDER_SIDES[] = { 0.65f, 1.0f, 1.4f, 1.9f };
const float SHOULDER_RISES[] = { 1.0f, 3.0f };

struct Candidate {
    dai_vec3 eye{};
    float lens = 0, seen = 0, turn = 0;
    std::string held, hidden_by;
    bool good() const { return held.empty() && seen >= ENOUGH_SEEN; }
    float score() const { return seen - (held.empty() ? 0 : 1) - std::fabs(turn) / 720; }
};

float distance_for(float picture, float lens) { return picture * lens / SENSOR_HEIGHT_MM; }

dai_vec3 eye_at(const Composition &c, float turn, float distance, float raise) {
    float elevation = c.elevation;
    if (elevation == 0) {
        const float up = std::max(-0.8f * distance, std::min(0.8f * distance, c.camera_y - c.aim.y));
        elevation = std::asin(up / distance) * 180 / PI;
    }
    elevation = std::min(85.0f, elevation + raise);
    const dai_vec3 out = heading(c.yaw + turn) * std::cos(radians(elevation));
    return c.aim + (out + dai_vec3{ 0, std::sin(radians(elevation)), 0 }) * distance;
}

// The aim lands `aim_x`, `aim_y` (-1..1) in the picture of a camera at `eye`.
dai_vec3 look_for(dai_vec3 eye, dai_vec3 aim, float lens, float aspect, float aim_x, float aim_y) {
    const dai_vec3 forward = unit(aim - eye), right = right_of(forward), up = cross(right, forward);
    const float far_off = length(aim - eye), tall = SENSOR_HEIGHT_MM / 2 / lens;
    return aim - right * (aim_x * tall * aspect * far_off) - up * (aim_y * tall * far_off);
}

daigame::Camera camera_with(dai_vec3 eye, dai_vec3 look, float lens) {
    daigame::Camera camera;
    camera.eye = eye;
    camera.look = look;
    camera.fov = fov_of_lens(lens);
    return camera;
}

// Only what the picture shows has to be seen: a table may hide the legs of a close shot.
void judge(const Composition &c, const std::vector<Subject> &subjects, float aspect, const Obstacles &obstacles,
           Candidate *k) {
    const daigame::Camera camera = camera_with(k->eye, look_for(k->eye, c.aim, k->lens, aspect, 0, c.aim_y), k->lens);
    k->held = obstacles.holds(k->eye);
    k->seen = 1;
    for (const Subject &s : subjects)
        k->seen = std::min(k->seen, obstacles.seen(k->eye, shown(camera, aspect, s.points), &k->hidden_by));
}

Candidate search(const Composition &c, const std::vector<Subject> &subjects, float lens, float aspect,
                 const Obstacles &obstacles) {
    Candidate best;
    best.seen = -10;
    for (float turn : TURNS)
        for (float closer : CLOSER)
            for (float raise : RAISES) {
                Candidate k;
                k.turn = turn;
                k.lens = std::max(WIDEST_LENS, lens * closer);
                k.eye = eye_at(c, turn, distance_for(c.picture, k.lens), raise);
                judge(c, subjects, aspect, obstacles, &k);
                if (k.good()) return k;
                if (k.score() > best.score()) best = k;
            }
    return best;
}

Candidate over_shoulder(const Composition &c, const std::vector<Subject> &subjects, const Subject &shoulder,
                        const Frame &f, float aspect, const Obstacles &obstacles) {
    const dai_vec3 way = shoulder.eyes - subjects[0].eyes;
    const dai_vec3 back = unit(dai_vec3{ way.x, 0, way.z }), side = line_side(subjects[0], shoulder, f.other_side);
    const float head = std::max(SMALLEST_HEAD, std::min(BIGGEST_HEAD, shoulder.head));
    const float beside = std::max(SHOULDER_SIDE * head, shoulder.width);
    Candidate best;
    bool have = false;
    for (float rise : SHOULDER_RISES)
        for (float out : SHOULDER_SIDES) {
            Candidate k;
            k.eye = shoulder.eyes + back * (SHOULDER_BACK * head) + side * (beside * out) +
                    dai_vec3{ 0, SHOULDER_UP * head * rise, 0 };
            // the place is given by the shoulder, so the lens makes the size
            const float fitting = length(k.eye - c.aim) * SENSOR_HEIGHT_MM / c.picture;
            k.lens = f.lens.value_or(std::max(WIDEST_LENS, std::min(200.0f, fitting)));
            judge(c, subjects, aspect, obstacles, &k);
            if (k.good()) return k;
            if (!have || k.score() > best.score()) best = k;
            have = true;
        }
    return best;
}

float gaze_of(const Subject &s, const Subject *partner, dai_vec3 eye, float least) {
    const dai_vec3 right = right_of(s.eyes - eye);
    const dai_vec3 looks = partner ? unit(partner->eyes - s.eyes) : heading(s.facing);
    const float across = dot(looks, right);
    return std::fabs(across) < least ? 0.0f : across > 0 ? 1.0f : -1.0f;
}

// How far off the middle: a wide subject shown whole must not lose a side to the third.
float third_for(const Frame &f, const Subject &s, float across) {
    if (f.size > Size::FULL) return THIRD;
    return std::clamp(0.5f - EDGE_AIR - s.width / 2 / across, 0.0f, THIRD);
}

// How far to the side the camera has to start so that something hides the subject.
float hiding_shift(const Setup &s, const Subject &subject, const Obstacles &obstacles) {
    const dai_vec3 right = right_of(s.look - s.eye);
    const float width = s.picture * s.aspect;
    const std::vector<dai_vec3> points = shown(camera_with(s.eye, s.look, s.lens), s.aspect, subject.points);
    for (int step = 3; step <= 12; ++step)
        for (float sign : { 1.0f, -1.0f }) {
            const dai_vec3 from = s.eye + right * (sign * width * step * 0.1f);
            if (obstacles.holds(from).empty() && obstacles.seen(from, points) < 0.5f)
                return sign * width * step * 0.1f;
        }
    return width * 0.6f;
}

std::string what_gave(const Candidate &k, const Candidate &wanted, float lens) {
    char text[200];
    const std::string &why = !wanted.held.empty() ? wanted.held : wanted.hidden_by;
    if (std::fabs(k.turn) > 0.5f)
        std::snprintf(text, sizeof(text), "the camera stands %.0f degrees to the %s: %s is in the way",
                      std::fabs(k.turn), k.turn > 0 ? "subject's left" : "subject's right", why.c_str());
    else if (lens - k.lens > 0.5f)
        std::snprintf(text, sizeof(text), "the lens is %.0f mm instead of %.0f from closer up: %s is in the way",
                      k.lens, lens, why.c_str());
    else
        std::snprintf(text, sizeof(text), "the camera looks from higher: %s is in the way", why.c_str());
    return text;
}

}  // namespace

Setup solve_frame(const Frame &f, const std::vector<Subject> &subjects, const Subject *partner, float aspect,
            const Obstacles &obstacles) {
    const Composition c = compose(f, subjects, partner, aspect);
    const bool over = partner && !f.over.empty();
    const float lens = f.lens.value_or(rule_of(f.size).lens);
    Candidate wanted;
    wanted.lens = lens;
    wanted.eye = eye_at(c, 0, distance_for(c.picture, lens), 0);
    judge(c, subjects, aspect, obstacles, &wanted);
    const Candidate k = over ? over_shoulder(c, subjects, *partner, f, aspect, obstacles)
                        : wanted.good() ? wanted : search(c, subjects, lens, aspect, obstacles);
    Setup s;
    s.eye = k.eye;
    s.lens = k.lens;
    s.aim = c.aim;
    s.roll = c.roll;
    s.picture = c.picture;
    s.aspect = aspect;
    s.distance = length(k.eye - c.aim);
    s.gaze = subjects.size() > 1 ? 0 : gaze_of(subjects[0], partner, k.eye, over ? 0.0f : SIDEWAYS);
    s.at = f.at.value_or(0.5f - third_for(f, subjects[0], c.picture * aspect) * s.gaze);
    s.look = look_for(k.eye, c.aim, k.lens, aspect, 2 * s.at - 1, c.aim_y);
    if (!k.good())
        s.blocked = "no free view: " + (k.held.empty() ? k.hidden_by + " hides the subject" : "the camera is in " + k.held);
    else if (!over && !wanted.good())
        s.moved = what_gave(k, wanted, lens);
    if (f.motion == Motion::REVEAL) s.reveal = hiding_shift(s, subjects[0], obstacles);
    return s;
}

}  // namespace direction
}  // namespace daifilm
