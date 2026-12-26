// Turns the gas of a fire into pictures of flames. What glows is a skin around the gas,
// thin and folded: bright where it is seen edge on, clear in between. Several such fires
// stand behind each other, each at another moment.
#include "pictures.hpp"

#include "flame_gas.hpp"
#include "lattice_noise.hpp"

#include <algorithm>
#include <cmath>

namespace daiparticles {
namespace {

const int PICTURES = (int)(FLAME_COLUMNS * FLAME_ROWS);
const int WIDTH = (int)FLAME_WIDTH, HEIGHT = (int)FLAME_HEIGHT;
const int CELL = 2;                         // pixels per cell of the air
const int SAMPLES = FlameGas::FINER / CELL; // of the gas per pixel, each way
const int BESIDE = 16, ABOVE = 12;          // cells of air that the pictures leave out
const int STEPS_PER_PICTURE = 3;
const int BEFORE = 30;                      // pictures until the fire has caught

const float EDGE = 0.10f;                   // how much gas the outermost skin takes
const float SKIN = 0.08f, RIM = 0.35f, FOLDS = 0.60f;   // light of a skin seen flat, at its edge, along its folds
const float FOLDS_PER_MARK = 4;
const int LAYERS = 3, LATER[LAYERS] = { 0, 14, 31 };       // pictures; no two pairs the same distance apart

struct Glow { float light = 0, heat = 0, gas = 0, across = 0, upward = 0; };     // speeds times light
typedef std::vector<Glow> Shot;             // of one picture

float ramp(float low, float high, float v) {
    const float t = std::min(std::max((v - low) / (high - low), 0.0f), 1.0f);
    return t * t * (3 - 2 * t);
}

// A fold begins at once and fades to one side, as a curtain does that turns away.
float light_of_skin(float gas, float mark) {
    const float along = 1 - (mark * FOLDS_PER_MARK - std::floor(mark * FOLDS_PER_MARK));
    const float rim = std::exp(-7 * std::max(gas - EDGE, 0.0f));
    return ramp(EDGE - 0.02f, EDGE + 0.03f, gas) * (SKIN + RIM * rim + FOLDS * along * along * ramp(0, 0.3f, gas));
}

// A flame narrows upwards: its outer gas is taken for burnt the sooner the higher it is, and
// some of it sooner than the rest. So it ends in torn skin, where a fade would show the square.
float burnt_outside(int x, int y) {
    const float aside = std::fabs((x + 0.5f) / WIDTH * 2 - 1), high = (y + 0.5f) / HEIGHT, low = 1 - high;
    const float rounded_top = high + 0.35f * aside * aside;
    return std::max(aside - 0.95f + 0.55f * high * high, 0.0f) + 0.9f * ramp(0.70f, 1.25f, rounded_top) +
           1.2f * std::max(aside - 0.55f, 0.0f) * low * low * low * low;
}

Glow glow_at(const FlameGas &fire, int x, int y) {
    const int left = x * SAMPLES + BESIDE * FlameGas::FINER, bottom = y * SAMPLES;
    const float burnt = burnt_outside(x, y);
    Glow mean;
    for (int j = 0; j < SAMPLES; ++j)
        for (int i = 0; i < SAMPLES; ++i) {
            const float mark = fire.folds().at(left + i, bottom + j);
            const float gas = fire.gas().at(left + i, bottom + j) - burnt * (0.2f + 3 * ramp(0.3f, 0.8f, mark));
            if (gas <= 0) continue;
            const float light = light_of_skin(gas, mark);
            mean.light += light / (SAMPLES * SAMPLES);
            mean.heat += light * gas / (SAMPLES * SAMPLES);
            mean.gas += gas / (SAMPLES * SAMPLES);
        }
    const float cx = (x + 0.5f) / CELL - 0.5f + BESIDE, cy = (y + 0.5f) / CELL - 0.5f;
    mean.across = fire.across().between(cx, cy) * CELL * mean.light;
    mean.upward = fire.upward().between(cx, cy) * CELL * mean.light;
    return mean;
}

Shot shot_of(const FlameGas &fire) {
    Shot shot;
    shot.reserve((size_t)WIDTH * HEIGHT);
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) shot.push_back(glow_at(fire, x, y));
    return shot;
}

// Each layer runs through all shots and is dark where it starts over: so the pictures
// end where they began, and no seam shows.
Glow layered(const std::vector<Shot> &shots, int number, int x, int y) {
    Glow all;
    for (int layer = 0; layer < LAYERS; ++layer) {
        const int shot = (number + LATER[layer]) % PICTURES;
        const float wave = std::sin(3.14159265f * (shot + 0.5f) / PICTURES), weight = wave * wave;
        const bool turned = layer % 2 == 1;
        const Glow &one = shots[shot][y * WIDTH + (turned ? WIDTH - 1 - x : x)];
        all.light += weight * one.light;
        all.heat += weight * one.heat;
        all.gas = std::max(all.gas, weight * one.gas);
        all.across += (turned ? -weight : weight) * one.across;
        all.upward += weight * one.upward;
    }
    return all;
}

// A flame must end inside its picture, or the edge of the square shows.
float inside(int x, int y) {
    const float middle = (x + 0.5f) / WIDTH * 2 - 1;
    const float side = std::min(x, WIDTH - 1 - x) / (0.12f * WIDTH), top = (HEIGHT - 1 - y) / (0.18f * HEIGHT),
                bottom = (y + 1) / (0.16f * HEIGHT) - 0.45f * middle * middle;      // round, not a strip
    return ramp(0, 1, std::min(std::min(side, top), bottom));
}

uint8_t byte(float v) { return (uint8_t)(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f); }

void paint(const std::vector<Shot> &shots, int number, Picture *out) {
    const uint32_t left = (uint32_t)number % FLAME_COLUMNS * FLAME_WIDTH, bottom = (uint32_t)number / FLAME_COLUMNS * FLAME_HEIGHT;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            const Glow glow = layered(shots, number, x, y);
            const float seen = inside(x, y), light = std::max(glow.light, 1e-3f);
            uint8_t *px = &out->rgba[((size_t)(bottom + y) * out->width + left + x) * 4];
            px[0] = byte((0.35f * glow.light + 0.9f * glow.heat) * seen);
            px[1] = byte(glow.gas * seen);
            px[2] = byte(0.5f + 0.5f * glow.across / light / FLAME_FASTEST);
            px[3] = byte(0.5f + 0.5f * glow.upward / light / FLAME_FASTEST);
        }
}

}  // namespace

Picture flame_pictures() {
    FlameGas fire(WIDTH / CELL + 2 * BESIDE, HEIGHT / CELL + ABOVE);
    const float seconds = 1.0f / (FLAME_PICTURES_PER_SECOND * STEPS_PER_PICTURE);
    for (int i = 0; i < BEFORE * STEPS_PER_PICTURE; ++i) fire.step(seconds);
    std::vector<Shot> shots;
    for (int i = 0; i < PICTURES; ++i) {
        for (int k = 0; k < STEPS_PER_PICTURE; ++k) fire.step(seconds);
        shots.push_back(shot_of(fire));
    }
    Picture out;
    out.width = FLAME_COLUMNS * FLAME_WIDTH;
    out.height = FLAME_ROWS * FLAME_HEIGHT;
    out.rgba.resize((size_t)out.width * out.height * 4);
    for (int i = 0; i < PICTURES; ++i) paint(shots, i, &out);
    return out;
}

}  // namespace daiparticles
