#include "composition.hpp"

#include "vec.hpp"
#include "vocabulary.hpp"

#include <algorithm>

namespace daifilm {
namespace direction {
namespace {

const float UPPER_THIRD = 1.0f / 3.0f;
const float THREE_QUARTER = 35.0f;      // the angle of a shot that names none
const float TOWARD_LINE = 28.0f;        // off the line to the partner a single looks along
const float TWO_SHOT_MARGIN = 0.8f;     // metres beside two subjects
const float TWO_SHOT_AIR = 1.25f;       // picture height over the span of two whole figures
const float DUTCH_ROLL = 12.0f;
const float HIGH_ELEVATION = 28.0f, TOP_ELEVATION = 80.0f;

// The picture height that has room for all of it: somebody may lie.
float whole_of(const Subject &s, float aspect) { return std::max(s.height, s.width / aspect); }

float visible_height(const Frame &f, const Subject &s, float aspect) {
    const SizeRule &rule = rule_of(f.size);
    if (!s.person && !s.joint) return rule.thing * whole_of(s, aspect);
    return std::max(rule.person * (f.size <= Size::FULL ? whole_of(s, aspect) : s.height), rule.heads * s.head);
}

// The whole figure sits in the middle; a closer one hangs by its eyes on the upper third.
void place_vertically(const Frame &f, const Subject &s, float aspect, Composition *c) {
    c->aim = s.eyes;
    if (s.joint) return;
    if (!s.person) {
        c->aim = s.base + dai_vec3{ 0, s.height / 2, 0 };
        c->aim_y = f.size <= Size::WIDE ? -0.15f : 0.0f;
        return;
    }
    if (c->picture < whole_of(s, aspect)) {
        c->aim_y = f.size == Size::DETAIL ? 0.0f : UPPER_THIRD;
        return;
    }
    c->aim = s.base + dai_vec3{ 0, s.height / 2, 0 };
    c->aim_y = f.size == Size::EXTREME_WIDE ? -0.25f : 0.0f;
}

void two_subjects(const Frame &f, const Subject &a, const Subject &b, float aspect, Composition *c) {
    const dai_vec3 between = b.eyes - a.eyes;
    const float apart = std::hypot(between.x, between.z);
    c->picture = std::max(c->picture, (apart + TWO_SHOT_MARGIN) / aspect);
    Composition other = *c;
    place_vertically(f, b, aspect, &other);
    place_vertically(f, a, aspect, c);
    c->aim = (c->aim + other.aim) * 0.5f;
    if (f.size <= Size::FULL) {
        // the taller head and the lower feet both belong into the picture
        const float top = std::max(a.base.y + a.height, b.base.y + b.height), bottom = std::min(a.base.y, b.base.y);
        c->picture = std::max(c->picture, (top - bottom) * TWO_SHOT_AIR);
        c->aim.y = (top + bottom) / 2;
        c->aim_y = 0;
    }
    c->yaw = heading_of(line_side(a, b, f.other_side)) + f.angle.value_or(0);
}

float yaw_toward(const Subject &subject, const Subject &partner, const Frame &f) {
    const float line = heading_of(partner.eyes - subject.eyes);
    const dai_vec3 side = line_side(subject, partner, f.other_side);
    const float turn = dot(heading(line + TOWARD_LINE), side) > 0 ? TOWARD_LINE : -TOWARD_LINE;
    return line + turn;
}

void place_height(const Frame &f, const Subject &s, Composition *c) {
    const float eye_level = s.person || s.joint ? s.eyes.y : s.base.y + s.height * 0.6f;
    c->camera_y = eye_level;
    if (f.height == Height::LOW) c->camera_y = s.base.y + s.height * (s.person ? 0.5f : 0.15f);
    if (f.height == Height::KNEE) c->camera_y = s.base.y + s.height * (s.person ? 0.28f : 0.08f);
    if (f.height == Height::HIGH) c->elevation = HIGH_ELEVATION;
    if (f.height == Height::TOP) c->elevation = TOP_ELEVATION;
    if (f.height == Height::DUTCH) c->roll = DUTCH_ROLL;
}

}  // namespace

dai_vec3 line_side(const Subject &a, const Subject &b, bool other_side) {
    // ordered by name, so "A over B" and "B over A" stand on the same side
    const dai_vec3 way = a.name < b.name ? b.eyes - a.eyes : a.eyes - b.eyes;
    return right_of(dai_vec3{ way.x, 0, way.z }) * (other_side ? -1.0f : 1.0f);
}

Composition compose(const Frame &f, const std::vector<Subject> &subjects, const Subject *partner, float aspect) {
    const Subject &first = subjects[0];
    Composition c;
    c.picture = visible_height(f, first, aspect);
    const float side = f.angle.value_or(THREE_QUARTER);
    c.yaw = first.facing + side;
    if (subjects.size() > 1) {
        two_subjects(f, first, subjects[1], aspect, &c);
    } else {
        place_vertically(f, first, aspect, &c);
        if (partner) c.yaw = yaw_toward(first, *partner, f);
    }
    place_height(f, first, &c);
    return c;
}

}  // namespace direction
}  // namespace daifilm
