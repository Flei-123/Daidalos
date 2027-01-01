#include "posture.hpp"

#include "../modelling/clips.hpp"
#include "../modelling/json_read.hpp"

#include <cstdio>
#include <utility>

namespace daihuman {
namespace {

const double LOOP = 6;          // seconds, one slow breath and a half
const double HIP_ROLL = 8;      // degrees the pelvis drops on the free side
const double ARM_DOWN = 23;     // degrees from the bind pose to the sides

class Dice {
public:
    explicit Dice(unsigned seed) : state_(seed * 2654435761u + 12345u) {}
    double between(double low, double high) {
        state_ = state_ * 1664525u + 1013904223u;
        return low + (high - low) * ((state_ >> 8) / double(1u << 24));
    }

private:
    unsigned state_;
};

struct Angles { double x, y, z; };

// A joint that drifts from `rest` to `rest + breath` and back.
void joint(std::string &out, const std::string &name, Angles rest, Angles breath) {
    char text[320];
    std::snprintf(text, sizeof(text),
                  "%s{\"joint\":\"%s\",\"keys\":[[0,%.2f,%.2f,%.2f],[%g,%.2f,%.2f,%.2f],[%g,%.2f,%.2f,%.2f]]}",
                  out.empty() ? "" : ",", name.c_str(), rest.x, rest.y, rest.z, LOOP / 2, rest.x + breath.x,
                  rest.y + breath.y, rest.z + breath.z, LOOP, rest.x, rest.y, rest.z);
    out += text;
}

double side_of(const daimodel::Skeleton &skeleton, const char *name) {
    for (const daimodel::Joint &j : skeleton.joints)
        if (j.name == name) return j.pos.x < 0 ? -1 : 1;
    return 1;
}

void legs(std::string &out, const daimodel::Skeleton &skeleton, Dice &dice) {
    const bool left_carries = dice.between(0, 1) < 0.5;
    const char *carries = left_carries ? "_l" : "_r", *rests = left_carries ? "_r" : "_l";
    const double carrying = side_of(skeleton, left_carries ? "thigh_l" : "thigh_r");
    const double roll = carrying * HIP_ROLL * dice.between(0.6, 1.2);
    joint(out, "hips", { 0, dice.between(-4, 4), roll }, { 0, 0.6, -0.15 * roll });
    joint(out, "spine", { 1, dice.between(-2, 2), -0.65 * roll }, { 0.5, 0, 0.1 * roll });
    joint(out, "chest", { 0, dice.between(-3, 3), -0.6 * roll }, { -1.2, 0, 0 });
    joint(out, std::string("thigh") + carries, { 0, 0, -roll }, { 0, 0, 0.15 * roll });
    const double bend = dice.between(11, 21), turned_out = -carrying * dice.between(7, 16);
    joint(out, std::string("thigh") + rests, { -0.75 * bend, turned_out, -roll - carrying * 3 },
          { 0, 0, 0.15 * roll });
    joint(out, std::string("knee") + rests, { bend, 0, 0 }, { 0, 0, 0 });
    joint(out, std::string("ankle") + rests, { -0.25 * bend, 0, carrying * 3 }, { 0, 0, 0 });
}

// One arm hangs, the other is a little forward and bent; never back, where a wide
// jacket would swallow the hand.
void arms(std::string &out, Dice &dice) {
    const bool left_bends = dice.between(0, 1) < 0.5;
    for (const auto &[twin, sign] : { std::pair<const char *, double>{ "_l", -1 }, { "_r", 1 } }) {
        const std::string t = twin;
        joint(out, "clavicle" + t, { 0, 0, sign * dice.between(0.3, 1.6) }, { 0, 0, -sign * 0.6 });
        const bool bends = (twin[1] == 'l') == left_bends;
        joint(out, "shoulder" + t, { bends ? -dice.between(5, 11) : dice.between(-2, 2), 0, sign * (ARM_DOWN + dice.between(-2.5, 1.5)) },
              { dice.between(-1, 1), 0, -sign * 0.5 });
        joint(out, "elbow" + t, { -(bends ? dice.between(26, 42) : dice.between(5, 13)), 0, 0 }, { -1.2, 0, 0 });
        joint(out, "wrist" + t, { dice.between(-6, 8), -sign * dice.between(10, 26), -sign * dice.between(2, 11) },
              { 0, 0, 0 });
    }
}

std::string standing_clips(const daimodel::Skeleton &skeleton, unsigned seed) {
    Dice dice(seed);
    std::string tracks;
    legs(tracks, skeleton, dice);
    arms(tracks, dice);
    const Angles head = { dice.between(-2, 4), dice.between(-9, 9), dice.between(-7, 7) };
    joint(tracks, "head", head, { dice.between(-1, 1), dice.between(-1.5, 1.5), 0 });
    return "[{\"name\":\"stand\",\"duration\":6,\"mirror\":false,\"tracks\":[" + tracks + "]}]";
}

} // namespace

bool add_standing(const Figure &figure, double floor, daimodel::Recipe &out, std::string *err) {
    for (const daimodel::Clip &clip : out.clips)
        if (clip.name == "stand") return true;
    const std::string text = standing_clips(out.skeleton, figure.seed);
    daijson::Document list;
    if (!list.parse(text.data(), text.size(), err)) return false;
    return daimodel::read_clips(list.root(), out.skeleton, floor, out.clips, err);
}

} // namespace daihuman
