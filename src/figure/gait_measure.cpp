#include "gait_measure.hpp"

#include <algorithm>

namespace daifigure {
namespace {

// All in leg lengths, so that a mouse and a horse are judged alike.
const float LOW = 0.05f;            // above its lowest a sole still touches the ground
const float TOUCHED = 0.03f;        // a foot this low before it comes to rest has struck already
const float LIFTS = 0.04f;          // a walking foot gets at least this high
const float OFF_FLOOR = 0.2f;       // a foot that never comes nearer its bind height swims or flies
const float SLOWEST = 0.25f;        // per second: below this it is shuffling, not travelling
const float STILL = 0.35f;          // per second: a standing foot of a clip without travel
const float AGREE = 0.6f;           // of the travel: how far a standing foot may differ from it
const float MOST_AGREE = 0.55f;     // share of low samples that have to move as one

struct Sample { int leg; size_t frame; float x, z; };

// A loop is differenced across its seam, anything else at its ends one sided.
dai_vec3 velocity(const LegSamples &leg, size_t i, int point, float frame_seconds) {
    const size_t n = leg.frames.size();
    const dai_vec3 first = leg.frames.front().at[point], last = leg.frames.back().at[point];
    const bool loops = length(sub(first, last)) < 0.15f * leg.length;
    const size_t before = i ? i - 1 : loops ? n - 1 : 0, after = i + 1 < n ? i + 1 : loops ? 0 : n - 1;
    const float frames = (i && i + 1 < n) || loops ? 2.0f : 1.0f;
    return scaled(sub(leg.frames[after].at[point], leg.frames[before].at[point]), 1 / (frames * frame_seconds));
}

float height_above(const SoleFloor &floor, const SolePoints &p, int point) { return p.at[point].y - floor.y[point]; }

bool near_floor(const LegSamples &leg, const SoleFloor &floor) {
    return floor.y[0] <= leg.rest_height + OFF_FLOOR * leg.length;
}

std::vector<Sample> low_samples(const std::vector<LegSamples> &legs, float frame_seconds) {
    std::vector<Sample> out;
    for (size_t l = 0; l < legs.size(); ++l) {
        const SoleFloor floor = sole_floor(legs[l]);
        if (!near_floor(legs[l], floor)) continue;
        for (size_t i = 0; i < legs[l].frames.size(); ++i) {
            const int point = support_point(floor, legs[l].frames[i]);
            if (height_above(floor, legs[l].frames[i], point) > LOW * legs[l].length) continue;
            const dai_vec3 v = velocity(legs[l], i, point, frame_seconds);
            out.push_back({ (int)l, i, v.x, v.z });
        }
    }
    return out;
}

bool every_leg_steps(const std::vector<LegSamples> &legs) {
    for (const LegSamples &leg : legs) {
        const SoleFloor floor = sole_floor(leg);
        float high = 0;
        for (const SolePoints &p : leg.frames) high = std::max(high, height_above(floor, p, support_point(floor, p)));
        if (high < LIFTS * leg.length) return false;
    }
    return true;
}

// A foot counts as still only some frames after it has struck: it is down from the strike on.
void begin_early(const LegSamples &leg, uint8_t bit, std::vector<uint8_t> *contacts) {
    const SoleFloor floor = sole_floor(leg);
    const size_t n = leg.frames.size();
    // backwards and twice round, so that a contact at the start of a loop reaches its end
    for (size_t step = 2 * n; step-- > 0;) {
        const size_t i = step % n, after = (step + 1) % n;
        const int point = support_point(floor, leg.frames[i]);
        if (((*contacts)[after] & bit) && height_above(floor, leg.frames[i], point) <= TOUCHED * leg.length)
            (*contacts)[i] |= bit;
    }
}

float median(std::vector<float> values) {
    std::nth_element(values.begin(), values.begin() + values.size() / 2, values.end());
    return values[values.size() / 2];
}

// The velocity low feet agree on; false when they do not.
bool drift_of(const std::vector<Sample> &low, float unit, float *x, float *z) {
    if (low.empty()) return false;
    std::vector<float> xs, zs;
    for (const Sample &s : low) { xs.push_back(s.x); zs.push_back(s.z); }
    *x = median(xs);
    *z = median(zs);
    const float drift = std::hypot(*x, *z);
    if (drift < SLOWEST * unit) return false;
    size_t agreeing = 0;
    for (const Sample &s : low) agreeing += std::hypot(s.x - *x, s.z - *z) < AGREE * drift;
    return agreeing >= MOST_AGREE * low.size();
}

}  // namespace

float share_until_planted(const std::vector<uint8_t> &contacts, size_t leg, float share, float pace) {
    const int n = (int)contacts.size();
    const int now = (int)std::lround(share * (n - 1)), way = pace < 0 ? -1 : 1;
    for (int ahead = 0; ahead < n; ++ahead)
        if ((contacts[(size_t)(((now + way * ahead) % n + n) % n)] >> leg) & 1) return (float)ahead / n;
    return 1;
}

SoleFloor sole_floor(const LegSamples &leg) {
    SoleFloor out{ { 1e9f, 1e9f } };
    for (const SolePoints &p : leg.frames)
        for (int k = 0; k < 2; ++k) out.y[k] = std::min(out.y[k], p.at[k].y);
    return out;
}

int support_point(const SoleFloor &floor, const SolePoints &p) {
    return p.at[1].y - floor.y[1] < p.at[0].y - floor.y[0] ? 1 : 0;
}

GaitMeasure measure_gait(const std::vector<LegSamples> &legs, float frame_seconds, const float *known) {
    GaitMeasure out;
    if (legs.empty() || legs[0].frames.empty()) return out;
    out.contacts.assign(legs[0].frames.size(), 0);
    const std::vector<Sample> low = low_samples(legs, frame_seconds);
    float unit = 0, x = 0, z = 0;
    for (const LegSamples &leg : legs) unit += leg.length / legs.size();
    bool travels = false;
    if (known) {
        x = -known[0];
        z = -known[1];
        travels = std::hypot(x, z) > 0;
    } else travels = every_leg_steps(legs) && drift_of(low, unit, &x, &z);
    const float allowed = travels ? std::max(std::hypot(x, z), SLOWEST * unit) : STILL * unit;
    float sum_x = 0, sum_z = 0;
    size_t standing = 0;
    for (const Sample &s : low) {
        if (std::hypot(s.x - (travels ? x : 0), s.z - (travels ? z : 0)) >= allowed) continue;
        out.contacts[s.frame] |= (uint8_t)(1 << s.leg);
        sum_x += s.x;
        sum_z += s.z;
        ++standing;
    }
    for (size_t l = 0; l < legs.size(); ++l) begin_early(legs[l], (uint8_t)(1 << l), &out.contacts);
    if (known) { out.speed[0] = known[0]; out.speed[1] = known[1]; }
    else if (travels && standing) { out.speed[0] = -sum_x / standing; out.speed[1] = -sum_z / standing; }
    return out;
}

}  // namespace daifigure
