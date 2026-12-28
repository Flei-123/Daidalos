#include "field.hpp"

#include "sine.hpp"

#include <algorithm>
#include <cmath>

namespace daisea {
namespace {

const float SHARPNESS = 1.15f;      // of the crests: 1 = the way water really goes sideways
const int SEARCH_STEPS = 5;

// The waves of a tile turned to a moment.
void turn(const Waves &w, double seconds, float *__restrict re, float *__restrict im) {
    for (int i = 0; i < CELLS; ++i) {
        const double rounds = w.rounds[i] * seconds;
        float s, c;
        sine_cosine((float)(rounds - (double)(int)rounds), &s, &c);
        re[i] = w.re[i] * c + w.im[i] * s;
        im[i] = w.im[i] * c - w.re[i] * s;
    }
}

// Four real pictures out of two transforms: height with its speed, and both sideways ways.
void mix(const Waves &w, const Plane &now, Plane *up, Plane *aside) {
    const float TAU = 6.28318531f;
    for (int i = 0; i < SIDE; ++i)
        for (int j = 0; j < SIDE; ++j) {
            const int at = i * SIDE + j, other = ((SIDE - i) % SIDE) * SIDE + (SIDE - j) % SIDE;
            const float ar = now.re[at], ai = now.im[at], cr = now.re[other], ci = -now.im[other];
            const float yr = 0.5f * (ar + cr), yi = 0.5f * (ai + ci), omega = (float)w.rounds[at] * TAU;
            up->re[at] = yr + omega * 0.5f * (ar - cr);
            up->im[at] = yi + omega * 0.5f * (ai - ci);
            aside->re[at] = -w.way_z[at] * yr - w.way_x[at] * yi;
            aside->im[at] = -w.way_z[at] * yi + w.way_x[at] * yr;
        }
}

void to_world(const Tile &tile, const Plane &up, const Plane &aside, Moved *out) {
    const float c = std::cos(tile.turn) * SHARPNESS, s = std::sin(tile.turn) * SHARPNESS;
    for (int i = 0; i < CELLS; ++i) {
        out->y[i] = up.re[i];
        out->rise[i] = up.im[i];
        out->x[i] = c * aside.re[i] - s * aside.im[i];
        out->z[i] = s * aside.re[i] + c * aside.im[i];
    }
}

// Reads one tile between its points.
struct Reader {
    int at[4];
    float part[4];
    Reader(const Tile &tile, float x, float z) {
        const float c = std::cos(tile.turn), s = std::sin(tile.turn), per_metre = (float)SIDE / tile.metres;
        const float u = (c * x + s * z) * per_metre, v = (c * z - s * x) * per_metre;
        const float left = std::floor(u), front = std::floor(v), fu = u - left, fv = v - front;
        const int i = (int)left & (SIDE - 1), j = (int)front & (SIDE - 1);
        const int i1 = (i + 1) & (SIDE - 1), j1 = (j + 1) & (SIDE - 1);
        const int corners[4] = { j * SIDE + i, j * SIDE + i1, j1 * SIDE + i, j1 * SIDE + i1 };
        const float parts[4] = { (1 - fu) * (1 - fv), fu * (1 - fv), (1 - fu) * fv, fu * fv };
        std::copy(corners, corners + 4, at);
        std::copy(parts, parts + 4, part);
    }
    float operator()(const float *v) const {
        return v[at[0]] * part[0] + v[at[1]] * part[1] + v[at[2]] * part[2] + v[at[3]] * part[3];
    }
};

SurfacePoint point_from(const Moment &moment, float x, float z) {
    SurfacePoint p;
    for (int t = 0; t < TILES; ++t) {
        const Reader read(TILE[t], x, z);
        const Moved &m = moment.tile[t];
        p.y += read(m.y);
        p.rise += read(m.rise);
        p.drift_x += read(m.x);
        p.drift_z += read(m.z);
    }
    return p;
}

}  // namespace

Field::Field() : waves_(new Waves[TILES]()), kept_(new Moment[KEPT]), planes_(new Plane[3]) {
    for (int t = 0; t < TILES; ++t) lay_out_waves(t, &waves_[t]);
}

void Field::set(const SeaState &state) {
    if (revision_ && state == state_) return;
    state_ = state;
    ++revision_;
    raise_waves(state, waves_.get());
    for (int i = 0; i < KEPT; ++i) kept_[i].seconds = -1;
}

const Moment &Field::at(double seconds) {
    for (int i = 0; i < KEPT; ++i)
        if (kept_[i].seconds == seconds) return kept_[i];
    Moment &moment = kept_[next_];
    next_ = (next_ + 1) % KEPT;
    move(seconds, &moment);
    return moment;
}

void Field::move(double seconds, Moment *out) {
    out->seconds = seconds;
    Plane &now = planes_[0], &up = planes_[1], &aside = planes_[2];
    for (int t = 0; t < TILES; ++t) {
        turn(waves_[t], seconds, now.re, now.im);
        mix(waves_[t], now, &up, &aside);
        to_places(&up);
        to_places(&aside);
        to_world(TILE[t], up, aside, &out->tile[t]);
    }
}

SurfacePoint surface_at(const Moment &moment, float x, float z) {
    SurfacePoint p = point_from(moment, x, z);
    for (int i = 1; i < SEARCH_STEPS; ++i) p = point_from(moment, x - p.drift_x, z - p.drift_z);
    return p;
}

}  // namespace daisea
