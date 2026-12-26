// A two-dimensional fire: hot gas from a burning strip at the bottom, driven by its
// own lift. Lengths are in cells of the grid, times in seconds.
#include "pictures.hpp"

#include "lattice_noise.hpp"

#include <algorithm>
#include <cmath>

namespace daiparticles {
namespace {

const int BESIDE = 32;              // cells of air on each side that the pictures leave out
const int W = (int)FLAME_WIDTH + 2 * BESIDE, H = (int)FLAME_HEIGHT + 12;
const int STEPS_PER_PICTURE = 3;
const float DT = 1.0f / (FLAME_PICTURES_PER_SECOND * STEPS_PER_PICTURE);
const int PICTURES = (int)(FLAME_COLUMNS * FLAME_ROWS);
const int OVERLAP = 8;              // pictures over which the end melts into the beginning
const int BEFORE = 24;              // and those until the fire has caught

const float LIFT = 1150.0f;         // cells per second squared of the hottest gas
const float COOLING = 2.5f;        // of 1 per second
const float SWIRL = 16.0f;           // how much of the small eddies is given back that the grid swallows
const float INFLOW = 130.0f;        // cells per second of the gas that feeds the strip
const float EXPANSION = 2.3f;       // per second, of burning gas: without it a flame is drawn out to a thread
const float SOOT_THINS = 0.8f;      // per second
const int SOLVER_ROUNDS = 16;
const float OVERSHOOT = 1.75f;      // of the pressure solver, for its size of grid

typedef std::vector<float> Field;
int cell(int x, int y) { return y * W + x; }

float sample(const Field &f, float x, float y) {
    x = std::min(std::max(x, 0.0f), W - 1.001f);
    y = std::min(std::max(y, 0.0f), H - 1.001f);
    const int ix = (int)x, iy = (int)y;
    const float *p = &f[cell(ix, iy)];
    const float u = x - ix, v = y - iy;
    return mix(mix(p[0], p[1], u), mix(p[W], p[W + 1], u), v);
}

class Fire {
public:
    Fire() : u_(W * H), v_(W * H), heat_(W * H), soot_(W * H), pressure_(W * H), curl_(W * H), next_(W * H) {}

    void step() {
        time_ += DT;
        feed();
        lift_and_swirl();
        make_incompressible();
        carry(&heat_, true);
        carry(&soot_, false);
        carry_speed();
        for (float &t : heat_) t = std::max(t - COOLING * DT * (0.45f + 0.55f * t), 0.0f);
        for (float &s : soot_) s *= 1 - SOOT_THINS * DT;
    }

    const Field &heat() const { return heat_; }
    const Field &soot() const { return soot_; }

private:
    // The strip burns in patches that wander and flare up.
    void feed() {
        const int DEEP = 7;
        for (int y = 0; y < DEEP; ++y)
            for (int x = 0; x < W; ++x) {
                const float across = (x + 0.5f) / W * 2 - 1;
                const float strip = std::min(std::max((0.36f - std::fabs(across)) * 6, 0.0f), 1.0f);
                const float patch = layered_noise(x * 0.085f, time_ * 3.4f, 2.0f, 3);
                const float burn = strip * std::min(std::max((patch - 0.40f) * 5.0f, 0.0f), 1.0f);
                float &t = heat_[cell(x, y)];
                t = std::max(t, burn);
                soot_[cell(x, y)] = std::max(soot_[cell(x, y)], burn);
                v_[cell(x, y)] = mix(v_[cell(x, y)], INFLOW * (0.4f + patch), burn);
                u_[cell(x, y)] += (smooth_noise(x * 0.11f, y * 0.11f, time_ * 9) - 0.5f) * 2600 * DT * burn;
            }
    }

    void lift_and_swirl() {
        for (int y = 1; y < H - 1; ++y)
            for (int x = 1; x < W - 1; ++x)
                curl_[cell(x, y)] = 0.5f * (v_[cell(x + 1, y)] - v_[cell(x - 1, y)] - u_[cell(x, y + 1)] + u_[cell(x, y - 1)]);
        for (int y = 2; y < H - 2; ++y)
            for (int x = 2; x < W - 2; ++x) {
                const int c = cell(x, y);
                v_[c] += LIFT * heat_[c] * DT;
                const float gx = std::fabs(curl_[c + 1]) - std::fabs(curl_[c - 1]);
                const float gy = std::fabs(curl_[c + W]) - std::fabs(curl_[c - W]);
                const float steep = std::sqrt(gx * gx + gy * gy) + 1e-3f;
                u_[c] += SWIRL * DT * gy / steep * curl_[c];
                v_[c] -= SWIRL * DT * gx / steep * curl_[c];
            }
    }

    // Air flows freely at the sides and the top; from below comes what feeds the fire.
    void make_incompressible() {
        Field &source = next_;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int c = cell(x, y);
                const float right = x + 1 < W ? u_[c + 1] : u_[c], left = x > 0 ? u_[c - 1] : u_[c];
                const float up = y + 1 < H ? v_[c + W] : v_[c], down = y > 0 ? v_[c - W] : v_[c];
                source[c] = 0.5f * (right - left + up - down) - EXPANSION * heat_[c];
            }
        for (int round = 0; round < SOLVER_ROUNDS * 2; ++round)
            for (int y = 0; y < H; ++y)
                for (int x = (y + round) & 1; x < W; x += 2) {
                    const int c = cell(x, y);
                    const float around = (x + 1 < W ? pressure_[c + 1] : 0) + (x > 0 ? pressure_[c - 1] : 0) +
                                         (y + 1 < H ? pressure_[c + W] : 0) + (y > 0 ? pressure_[c - W] : pressure_[c]);
                    pressure_[c] += OVERSHOOT * ((around - source[c]) * 0.25f - pressure_[c]);
                }
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const int c = cell(x, y);
                u_[c] -= 0.5f * ((x + 1 < W ? pressure_[c + 1] : 0) - (x > 0 ? pressure_[c - 1] : 0));
                v_[c] -= 0.5f * ((y + 1 < H ? pressure_[c + W] : 0) - (y > 0 ? pressure_[c - W] : pressure_[c]));
            }
    }

    void come_from(int x, int y, float *fx, float *fy) const {
        const int c = cell(x, y);
        const float mx = x - 0.5f * DT * u_[c], my = y - 0.5f * DT * v_[c];
        *fx = x - DT * sample(u_, mx, my);
        *fy = y - DT * sample(v_, mx, my);
    }

    // `sharp` takes back what the interpolation blurs (MacCormack), within the values
    // around the place, or it would ring.
    void carry(Field *f, bool sharp) {
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                float fx, fy;
                come_from(x, y, &fx, &fy);
                float value = sample(*f, fx, fy);
                if (sharp) {
                    const float low = 0.72f * value, high = 1.28f * value + 0.02f;
                    const float blurred = 0.25f * (sample(*f, fx + 1, fy) + sample(*f, fx - 1, fy) + sample(*f, fx, fy + 1) +
                                                   sample(*f, fx, fy - 1));
                    value = std::min(std::max(value + 0.35f * (value - blurred), low), high);
                }
                const bool from_outside = fx < 0 || fx > W - 1 || fy > H - 1;   // clean air
                next_[cell(x, y)] = from_outside ? 0 : value;
            }
        f->swap(next_);
    }

    void carry_speed() {
        Field u(W * H), v(W * H);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                float fx, fy;
                come_from(x, y, &fx, &fy);
                u[cell(x, y)] = sample(u_, fx, fy);
                v[cell(x, y)] = sample(v_, fx, fy);
            }
        u_.swap(u);
        v_.swap(v);
    }

    Field u_, v_, heat_, soot_, pressure_, curl_, next_;
    float time_ = 0;
};

struct Shot { Field heat, soot; };

// A flame must end inside its picture, or the edge of the square shows.
float inside(int x, int y) {
    const int width = (int)FLAME_WIDTH, height = (int)FLAME_HEIGHT;
    const float across = (x + 0.5f) / width * 2 - 1;
    const float side = std::min(x, width - 1 - x) / (0.12f * width), top = (height - 1 - y) / (0.18f * height),
                bottom = (y + 1) / (0.16f * height) - 0.45f * across * across;     // round, not a strip
    const float least = std::max(std::min(std::min(side, top), std::min(bottom, 1.0f)), 0.0f);
    return least * least * (3 - 2 * least);
}

uint8_t byte(float v) { return (uint8_t)(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f); }

void paint(const std::vector<Shot> &shots, int number, Picture *out) {
    const uint32_t left = (uint32_t)number % FLAME_COLUMNS * FLAME_WIDTH, bottom = (uint32_t)number / FLAME_COLUMNS * FLAME_HEIGHT;
    const float old = number < OVERLAP ? 1 - (number + 0.5f) / OVERLAP : 0;
    const Shot &now = shots[number], &late = shots[number < OVERLAP ? PICTURES + number : number];
    for (int y = 0; y < (int)FLAME_HEIGHT; ++y)
        for (int x = 0; x < (int)FLAME_WIDTH; ++x) {
            const int c = cell(x + BESIDE, y);
            uint8_t *px = &out->rgba[((size_t)(bottom + y) * out->width + left + x) * 4];
            px[0] = byte(mix(now.heat[c], late.heat[c], old) * inside(x, y));
            px[1] = byte(mix(now.soot[c], late.soot[c], old) * inside(x, y));
            px[2] = 0;
            px[3] = 255;
        }
}

}  // namespace

Picture flame_pictures() {
    Fire fire;
    for (int i = 0; i < BEFORE * STEPS_PER_PICTURE; ++i) fire.step();
    std::vector<Shot> shots;
    for (int i = 0; i < PICTURES + OVERLAP; ++i) {
        for (int k = 0; k < STEPS_PER_PICTURE; ++k) fire.step();
        shots.push_back({ fire.heat(), fire.soot() });
    }
    Picture out;
    out.width = FLAME_COLUMNS * FLAME_WIDTH;
    out.height = FLAME_ROWS * FLAME_HEIGHT;
    out.rgba.resize((size_t)out.width * out.height * 4);
    for (int i = 0; i < PICTURES; ++i) paint(shots, i, &out);
    return out;
}

}  // namespace daiparticles
