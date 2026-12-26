// Lengths are in cells of the coarse grid, times in seconds.
#include "flame_gas.hpp"

#include "dai_parallel.hpp"
#include "lattice_noise.hpp"

#include <algorithm>
#include <cmath>

namespace daiparticles {
namespace {

const float LIFT = 480;             // cells per second squared of the hottest gas
const float SWIRL = 13;             // how much of the small eddies is given back that the grid swallows
const float INFLOW = 55;            // cells per second of the gas that feeds the strip
const float EXPANSION = 4;          // per second, of burning gas: without it a flame is drawn out to a thread
const float BURNS = 1.7f;           // per second
const float SHAKES = 1500;          // cells per second squared, sideways in the strip
const float STRIP = 0.42f;          // half its width, share of half the grid
const int DEEP = 5;                 // cells
const int SOLVER_ROUNDS = 40;
const float OVERSHOOT = 1.75f;      // of the pressure solver, for its size of grid

float clamped(float v, float low, float high) { return std::min(std::max(v, low), high); }

// Where a value comes from, with the weights of a cubic that keeps edges sharp.
struct Origin {
    int x, y;
    float across[4], up[4];
    bool inside;

    Origin(const Field &f, float fx, float fy) : x((int)std::floor(fx)), y((int)std::floor(fy)) {
        inside = x >= 1 && y >= 1 && x < f.width - 2 && y < f.height - 2;
        weights(fx - x, across);
        weights(fy - y, up);
    }

    static void weights(float t, float *w) {
        w[0] = t * (-0.5f + t * (1 - 0.5f * t));
        w[1] = 1 + t * t * (-2.5f + 1.5f * t);
        w[2] = t * (0.5f + t * (2 - 1.5f * t));
        w[3] = t * t * (-0.5f + 0.5f * t);
    }

    // Kept within the four values around the place, or it would ring.
    float of(const Field &f) const {
        const float *row = &f.values[(size_t)(y - 1) * f.width + x - 1];
        const float *a = row + f.width, *b = a + f.width;
        float sum = 0;
        for (int j = 0; j < 4; ++j, row += f.width)
            sum += up[j] * (across[0] * row[0] + across[1] * row[1] + across[2] * row[2] + across[3] * row[3]);
        return clamped(sum, std::min(std::min(a[1], a[2]), std::min(b[1], b[2])),
                       std::max(std::max(a[1], a[2]), std::max(b[1], b[2])));
    }

    bool nothing(const Field &f) const {
        const float *a = &f.values[(size_t)y * f.width + x], *b = a + f.width;
        return a[0] + a[1] + b[0] + b[1] <= 0;
    }
};

}  // namespace

FlameGas::FlameGas(int width, int height)
    : u_(width, height), v_(width, height), pressure_(width, height), curl_(width, height), source_(width, height),
      next_u_(width, height), next_v_(width, height), way_x_(width, height), way_y_(width, height), gas_(width * FINER, height * FINER),
      folds_(width * FINER, height * FINER), next_gas_(width * FINER, height * FINER),
      next_folds_(width * FINER, height * FINER) {}

void FlameGas::step(float seconds) {
    time_ += seconds;
    feed(seconds);
    lift_and_swirl(seconds);
    swell_and_solve();
    push_apart();
    look_back(seconds);
    carry_gas(seconds);
    carry_speed();
}

// The strip burns in patches that wander and flare up.
void FlameGas::feed(float seconds) {
    for (int y = 0; y < DEEP * FINER; ++y)
        for (int x = 0; x < gas_.width; ++x) {
            const float cx = (float)x / FINER, cy = (float)y / FINER;
            const float strip = clamped((STRIP - std::fabs((x + 0.5f) / gas_.width * 2 - 1)) * 6, 0, 1);
            const float patch = layered_noise(cx * 0.1f, cy * 0.1f - time_ * 3, time_ * 1.4f, 3);
            const float burning = strip * clamped((patch - 0.38f) * 5, 0, 1);
            gas_.at(x, y) = std::max(gas_.at(x, y), burning);
            // hardly changes upwards: folds are born as streaks, not as rings
            const float mark = layered_noise(cx * 0.085f + 40, cy * 0.02f - time_ * 1.2f, 7 + time_ * 0.6f, 2);
            folds_.at(x, y) = mix(folds_.at(x, y), mark, burning);
            if (x % FINER || y % FINER) continue;
            float &u = u_.at(x / FINER, y / FINER), &v = v_.at(x / FINER, y / FINER);
            v = mix(v, INFLOW * (0.4f + patch), burning);
            u += (smooth_noise(cx * 0.11f, cy * 0.11f, time_ * 9) - 0.5f) * SHAKES * seconds * burning;
        }
}

float FlameGas::gas_in(int x, int y) const {
    float sum = 0;
    for (int j = 0; j < FINER; ++j)
        for (int i = 0; i < FINER; ++i) sum += gas_.at(x * FINER + i, y * FINER + j);
    return sum / (FINER * FINER);
}

void FlameGas::lift_and_swirl(float seconds) {
    for (int y = 1; y < u_.height - 1; ++y)
        for (int x = 1; x < u_.width - 1; ++x)
            curl_.at(x, y) = 0.5f * (v_.at(x + 1, y) - v_.at(x - 1, y) - u_.at(x, y + 1) + u_.at(x, y - 1));
    for (int y = 2; y < u_.height - 2; ++y)
        for (int x = 2; x < u_.width - 2; ++x) {
            const float gx = std::fabs(curl_.at(x + 1, y)) - std::fabs(curl_.at(x - 1, y));
            const float gy = std::fabs(curl_.at(x, y + 1)) - std::fabs(curl_.at(x, y - 1));
            const float push = SWIRL * seconds * curl_.at(x, y) / (std::sqrt(gx * gx + gy * gy) + 1e-3f);
            u_.at(x, y) += push * gy;
            v_.at(x, y) += LIFT * gas_in(x, y) * seconds - push * gx;
        }
}

// Air flows freely at the sides and the top; from below comes what feeds the fire.
void FlameGas::swell_and_solve() {
    const int w = u_.width, h = u_.height;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float sideways = u_.at(std::min(x + 1, w - 1), y) - u_.at(std::max(x - 1, 0), y);
            const float upwards = v_.at(x, std::min(y + 1, h - 1)) - v_.at(x, std::max(y - 1, 0));
            source_.at(x, y) = 0.5f * (sideways + upwards) - EXPANSION * gas_in(x, y);
        }
    for (int round = 0; round < SOLVER_ROUNDS; ++round)
        for (int y = 0; y < h; ++y)
            for (int x = (y + round) & 1; x < w; x += 2) {
                float &p = pressure_.at(x, y);
                const float around = (x + 1 < w ? pressure_.at(x + 1, y) : 0) + (x > 0 ? pressure_.at(x - 1, y) : 0) +
                                     (y + 1 < h ? pressure_.at(x, y + 1) : 0) + (y > 0 ? pressure_.at(x, y - 1) : p);
                p += OVERSHOOT * ((around - source_.at(x, y)) * 0.25f - p);
            }
}

void FlameGas::push_apart() {
    const int w = u_.width, h = u_.height;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            u_.at(x, y) -= 0.5f * ((x + 1 < w ? pressure_.at(x + 1, y) : 0) - (x > 0 ? pressure_.at(x - 1, y) : 0));
            v_.at(x, y) -= 0.5f * ((y + 1 < h ? pressure_.at(x, y + 1) : 0) - pressure_.at(x, std::max(y - 1, 0)));
        }
}

void FlameGas::look_back(float seconds) {
    for (int y = 0; y < u_.height; ++y)
        for (int x = 0; x < u_.width; ++x) {
            const float half_x = x - 0.5f * seconds * u_.at(x, y), half_y = y - 0.5f * seconds * v_.at(x, y);
            way_x_.at(x, y) = seconds * u_.between(half_x, half_y);
            way_y_.at(x, y) = seconds * v_.between(half_x, half_y);
        }
}

void FlameGas::carry_gas(float seconds) {
    daipar::for_rows(gas_.height, [&](int y) {
        for (int x = 0; x < gas_.width; ++x) {
            const float cx = (x + 0.5f) / FINER - 0.5f, cy = (y + 0.5f) / FINER - 0.5f;
            const Origin from(gas_, x - way_x_.between(cx, cy) * FINER, y - way_y_.between(cx, cy) * FINER);
            const bool air = !from.inside || from.nothing(gas_);
            const float gas = air ? 0 : from.of(gas_);
            next_gas_.at(x, y) = std::max(gas - BURNS * seconds * (0.35f + 0.65f * gas), 0.0f);
            next_folds_.at(x, y) = air ? 0 : from.of(folds_);
        }
    }, 16);
    gas_.values.swap(next_gas_.values);
    folds_.values.swap(next_folds_.values);
}

void FlameGas::carry_speed() {
    for (int y = 0; y < u_.height; ++y)
        for (int x = 0; x < u_.width; ++x) {
            const float fx = x - way_x_.at(x, y), fy = y - way_y_.at(x, y);
            const Origin from(u_, fx, fy);
            next_u_.at(x, y) = from.inside ? from.of(u_) : u_.between(fx, fy);
            next_v_.at(x, y) = from.inside ? from.of(v_) : v_.between(fx, fy);
        }
    u_.values.swap(next_u_.values);
    v_.values.swap(next_v_.values);
}

}  // namespace daiparticles
