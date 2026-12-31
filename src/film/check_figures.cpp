#include "check_figures.hpp"

#include "staging.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

namespace daifilm {
namespace {

const float HEAD_DEGREES_PER_SECOND = 240;      // 10 degrees a picture at 24
const float EYE_DEGREES_PER_SECOND = 700;       // a quick saccade is just under this
const float PLANTED = 0.015f;                   // m above its lowest a foot still stands on the ground
// A flat foot slides when it has crept this far AND this fast; a foot settling into a
// stand or a sway of the hips stays below one of the two.
const float SLIDE = 0.02f;                      // m
const float DRIFT = 0.1f;                       // m/s
const float STANDING = 0.03f;                   // m/s of the node
const double TICKS_PER_SECOND = 60;             // for the moment between two ticks only

enum Joint { HEAD, EYE, ANKLE_L, ANKLE_R, TOE_L, TOE_R, WRIST_L, WRIST_R, HAND_L, HAND_R, JOINTS };
const char *const NAMES[JOINTS] = { "head", "eye_l", "ankle_l", "ankle_r", "toe_l", "toe_r",
                                   "wrist_l", "wrist_r", "hand_l", "hand_r" };

struct Sample {
    double time = 0;
    dai_vec3 node{};
    std::vector<daigame::JointNow> joints;
};
using Tracks = std::map<dai_node, std::vector<Sample>>;

float degrees_between(dai_quat a, dai_quat b) {
    const float dot = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return 2 * std::acos(std::min(dot, 1.0f)) * 57.29578f;
}

dai_quat eye_in_head(const Sample &s) {
    const dai_quat h = s.joints[HEAD].turn, e = s.joints[EYE].turn;
    const float x = -h.x, y = -h.y, z = -h.z, w = h.w;
    return { w * e.x + x * e.w + y * e.z - z * e.y, w * e.y - x * e.z + y * e.w + z * e.x,
             w * e.z + x * e.y - y * e.x + z * e.w, w * e.w - x * e.x - y * e.y - z * e.z };
}

bool record(const Film &film, const Shot &shot, Stage &stage, Tracks *out, std::string *error) {
    const std::vector<std::string> names(NAMES, NAMES + JOINTS);
    Moment moment;
    for (int i = film.picture_at(shot.start); i < film.picture_at(shot.end); ++i) {
        const double time = i / (double)film.fps;
        if (!stage.show(shot, time, &moment, error)) return false;
        for (dai_node node : daigame::posed_nodes()) {
            Sample s;
            s.time = time;
            dai_quat rotation{};
            if (!daigame::shown_transform(node, &s.node, &rotation)) continue;
            if (daigame::posed_joints(node, (moment.between - 1) / TICKS_PER_SECOND, names, &s.joints))
                (*out)[node].push_back(std::move(s));
        }
    }
    return true;
}

struct Worst {
    float value = 0;
    double time = 0;
    void take(float v, double t) {
        if (v > value) *this = { v, t };
    }
};

void judge_snaps(const std::string &shot, const std::string &who, const std::vector<Sample> &samples, Report &report) {
    Worst head, eyes;
    for (size_t i = 1; i < samples.size(); ++i) {
        const Sample &a = samples[i - 1], &b = samples[i];
        const float dt = (float)(b.time - a.time);
        if (!b.joints[HEAD].there) continue;
        const float turned = degrees_between(a.joints[HEAD].turn, b.joints[HEAD].turn);
        if (turned > HEAD_DEGREES_PER_SECOND * dt) head.take(turned, b.time);
        if (!b.joints[EYE].there) continue;
        const float looked = degrees_between(eye_in_head(a), eye_in_head(b));
        if (looked > EYE_DEGREES_PER_SECOND * dt) eyes.take(looked, b.time);
    }
    char text[220];
    if (head.value > 0) {
        std::snprintf(text, sizeof(text), "%s: the head jumps %.0f degrees in one picture: change what it looks at with "
                      "face.look (it turns by itself), or give the clip switch a longer anim_fade", who.c_str(), head.value);
        report.add("snap", shot, head.time, text);
    }
    if (eyes.value > 0) {
        std::snprintf(text, sizeof(text), "%s: the eyes jump %.0f degrees in one picture: move the thing looked at "
                      "over several pictures instead of placing it elsewhere", who.c_str(), eyes.value);
        report.add("snap", shot, eyes.time, text);
    }
}

bool stands(const Sample &a, const Sample &b) {
    return std::hypot(b.node.x - a.node.x, b.node.z - a.node.z) < STANDING * (float)(b.time - a.time);
}

float floor_of(const std::vector<Sample> &samples, Joint joint) {
    float floor = 1e9f;
    for (const Sample &s : samples)
        if (s.joints[joint].there) floor = std::min(floor, s.joints[joint].model.y);
    return floor;
}

// How far the ankle of a flat foot creeps, apart for a node that goes and one that stands.
// Flat only: heel strike and push-off move the joints of a foot that does not slide.
void creep_of(const std::vector<Sample> &samples, Joint ankle, Joint toe, Worst *going, Worst *standing) {
    const float low = floor_of(samples, ankle) + PLANTED, toe_low = floor_of(samples, toe) + PLANTED;
    int down = 0;
    bool stood = false;
    dai_vec3 landed{};
    double since = 0;
    for (size_t i = 1; i < samples.size(); ++i) {
        const Sample &s = samples[i];
        const daigame::JointNow &at = s.joints[ankle], &front = s.joints[toe];
        const bool flat = at.there && at.model.y < low && (!front.there || front.model.y < toe_low);
        const bool still = stands(samples[i - 1], s);
        if (!flat || still != stood) down = 0;
        stood = still;
        if (!flat) continue;
        // the first flat picture still belongs to the touchdown
        if (++down == 2) {
            landed = at.world;
            since = s.time;
        }
        if (down <= 2) continue;
        const float crept = std::hypot(at.world.x - landed.x, at.world.z - landed.z);
        if (crept > DRIFT * (float)(s.time - since)) (still ? standing : going)->take(crept, s.time);
    }
}

void judge_feet(const std::string &shot, const std::string &who, const std::vector<Sample> &samples, Report &report) {
    Worst going, standing;
    creep_of(samples, ANKLE_L, TOE_L, &going, &standing);
    creep_of(samples, ANKLE_R, TOE_R, &going, &standing);
    char text[280];
    if (going.value > SLIDE) {
        std::snprintf(text, sizeof(text), "%s: a planted foot slides %.0f cm: leave out anim_speed and anim_time so that "
                      "the walk follows the way, turn the node the way it goes, and give a shot that begins with a walk "
                      "warmup=1", who.c_str(), going.value * 100);
        report.add("slide", shot, going.time, text);
    }
    if (standing.value > SLIDE) {
        std::snprintf(text, sizeof(text), "%s: walks on the spot, a planted foot slides %.0f cm: give anim idle, or leave "
                      "out anim_speed and anim_time so that the walk stops with the node", who.c_str(), standing.value * 100);
        report.add("treadmill", shot, standing.time, text);
    }
}

void keep_feet(const std::string &shot, const std::string &who, const std::vector<Sample> &samples,
               std::vector<FootTrack> *out) {
    for (int joint = ANKLE_L; joint < JOINTS; ++joint) {
        FootTrack track{ shot, who, NAMES[joint], {} };
        for (const Sample &s : samples)
            if (s.joints[joint].there) track.samples.push_back({ s.time, s.node, s.joints[joint].world });
        if (!track.samples.empty()) out->push_back(std::move(track));
    }
}

}  // namespace

bool judge_figures(const Film &film, const Shot &shot, Stage &stage, Report &report, std::vector<FootTrack> *feet,
                   std::string *error) {
    if (shot.footage) return true;
    Tracks tracks;
    if (!record(film, shot, stage, &tracks, error)) return false;
    for (const auto &entry : tracks) {
        dai_node_desc r{};
        if (dai_doc_get(daigame::document(), entry.first, &r) != DAI_OK) continue;
        judge_snaps(shot.name, r.name, entry.second, report);
        judge_feet(shot.name, r.name, entry.second, report);
        if (feet) keep_feet(shot.name, r.name, entry.second, feet);
    }
    return true;
}

}  // namespace daifilm
