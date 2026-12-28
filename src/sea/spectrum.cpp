#include "spectrum.hpp"

#include <algorithm>
#include <cmath>

namespace daisea {

const Tile TILE[TILES] = {
    { 887.0f, 0.00f, 900.0f, 40.0f },
    { 149.0f, 0.71f, 40.0f, 8.0f },
    { 29.0f, -0.53f, 8.0f, 1.1f },
};

namespace {

const float TAU = 6.28318531f, GRAVITY = 9.81f;
const float PEAKEDNESS = 3.3f;          // of a young sea (JONSWAP, Hasselmann et al. 1973)
const float SPREAD_AT_PEAK = 7.0f, SPREAD_OF_SHORT = 1.3f;     // the longest waves run with the wind, short ones all ways
const float AGAINST_WIND = 0.03f;       // of the energy: none at all looks combed

uint32_t scrambled(uint32_t v) {
    v ^= v >> 16; v *= 0x7feb352du;
    v ^= v >> 15; v *= 0x846ca68bu;
    return v ^ (v >> 16);
}
float share(uint32_t v) { return ((float)(scrambled(v) >> 8) + 0.5f) / 16777216.0f; }

// Of index 0..SIDE-1, the upper half counts from below zero.
float wave_number(int index, const Tile &tile) {
    return (float)(index < SIDE / 2 ? index : index - SIDE) * TAU / tile.metres;
}

// Energy over the angular frequency, up to a factor (JONSWAP).
float energy(float omega, float peak) {
    const float ratio = peak / omega, r4 = ratio * ratio * ratio * ratio;
    const float width = omega <= peak ? 0.07f : 0.09f, off = (omega - peak) / (width * peak);
    return std::pow(omega, -5.0f) * std::exp(-1.25f * r4) * std::pow(PEAKEDNESS, std::exp(-0.5f * off * off));
}

// `along`: cosine between a wave's way and the wind.
float spread(float along, float omega, float peak) {
    const float narrow = SPREAD_OF_SHORT + (SPREAD_AT_PEAK - SPREAD_OF_SHORT) *
                         std::min(1.0f, std::pow(omega < peak ? omega / peak : peak / omega, 1.6f));
    const float half = std::sqrt(std::max(0.0f, 0.5f + 0.5f * along));     // cosine of half the angle
    // over the full circle this sums to about the same for every width
    return (std::pow(half, 2.0f * narrow) + AGAINST_WIND) * std::sqrt(narrow);
}

struct Wind { float x, z, peak; };      // unit vector in the tile's axes, frequency of the main waves

float raise_tile(const Tile &tile, const Wind &wind, uint32_t seed, Waves *w) {
    const float step = TAU / tile.metres;
    double sum = 0;
    for (int i = 0; i < CELLS; ++i) {
        w->re[i] = w->im[i] = 0;
        const float omega = (float)w->rounds[i] * TAU;
        if (omega <= 0) continue;
        const float k = omega * omega / GRAVITY, metres = TAU / k;
        if (metres > tile.longest || metres <= tile.shortest) continue;     // another tile has it
        const float per_wave = energy(omega, wind.peak) * GRAVITY / (2.0f * omega) / k * step * step;
        const float height = std::sqrt(2.0f * per_wave *
                                       spread(w->way_x[i] * wind.x + w->way_z[i] * wind.z, omega, wind.peak));
        // a random height as well as phase: with even heights groups of waves look alike
        const uint32_t at = seed + (uint32_t)i * 2u;
        const float high = height * std::sqrt(-std::log(share(at)));
        const float phase = share(at + 1) * TAU;
        w->re[i] = high * std::cos(phase);
        w->im[i] = high * std::sin(phase);
        sum += 0.5 * height * height;
    }
    return (float)sum;
}

}  // namespace

void lay_out_waves(int index, Waves *out) {
    const Tile &tile = TILE[index];
    for (int i = 0; i < SIDE; ++i)
        for (int j = 0; j < SIDE; ++j) {
            const float kx = wave_number(i, tile), kz = wave_number(j, tile), k = std::sqrt(kx * kx + kz * kz);
            const int at = i * SIDE + j;
            // the outermost row has no counterpart on the other side
            const bool used = k > 0 && i != SIDE / 2 && j != SIDE / 2;
            out->way_x[at] = used ? kx / k : 0;
            out->way_z[at] = used ? kz / k : 0;
            out->rounds[at] = used ? std::sqrt((double)(GRAVITY * k)) / TAU : 0;    // deep water
        }
}

void raise_waves(const SeaState &state, Waves waves[TILES]) {
    const float speed = std::hypot(state.toward_x, state.toward_z);
    const float x = speed > 0 ? state.toward_x / speed : 0, z = speed > 0 ? state.toward_z / speed : 1;
    const float peak = std::sqrt(GRAVITY * TAU / std::max(state.length, 1.0f));
    float energy_of_all = 0;
    for (int t = 0; t < TILES; ++t) {
        const float c = std::cos(TILE[t].turn), s = std::sin(TILE[t].turn);
        const Wind wind{ c * x + s * z, c * z - s * x, peak };
        energy_of_all += raise_tile(TILE[t], wind, scrambled(state.seed * 31u + (uint32_t)t), &waves[t]);
    }
    // the higher third of the waves is four times the standard deviation of the surface
    const float scale = energy_of_all > 0 ? state.height * 0.25f / std::sqrt(energy_of_all) : 0;
    for (int t = 0; t < TILES; ++t)
        for (int i = 0; i < CELLS; ++i) {
            waves[t].re[i] *= scale;
            waves[t].im[i] *= scale;
        }
}

}  // namespace daisea
