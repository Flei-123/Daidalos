// Daidalos - the waves of a sea, without a renderer.
//
//   ./build/test_sea
//
//   [1] the transform is the plain sum of the waves
//   [2] waves are as high as asked, in any wind, and run with it
//   [3] the same moment gives the same bits, in any order
//   [4] the height at a place is that of the point which is there now
//   [5] between two moments nothing jumps
//   [6] foam depends on the moment, not on which pictures were drawn before
//   [7] what a tick costs (printed; the limit is generous, for a loaded machine)

#include "sea/field.hpp"
#include "sea/picture.hpp"
#include "sea/sine.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

using namespace daisea;

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static SeaState storm(float height, float length) {
    SeaState s;
    s.height = height; s.length = length;
    s.toward_x = 0.6f; s.toward_z = 0.8f;
    return s;
}

static void check_transform() {
    std::unique_ptr<Plane> p(new Plane());
    struct { int i, j; float re, im; } waves[] = { { 3, 125, 1.0f, 0.5f }, { 60, 7, -0.3f, 0.8f }, { 0, 1, 0.2f, 0.0f } };
    for (const auto &w : waves) { p->re[w.i * SIDE + w.j] = w.re; p->im[w.i * SIDE + w.j] = w.im; }
    to_places(p.get());
    float worst = 0;
    for (int z = 0; z < SIDE; z += 5)
        for (int x = 0; x < SIDE; x += 3) {
            double re = 0, im = 0;
            for (const auto &w : waves) {
                const double phase = 2 * M_PI * (double)(w.i * x + w.j * z) / SIDE;
                re += w.re * std::cos(phase) - w.im * std::sin(phase);
                im += w.re * std::sin(phase) + w.im * std::cos(phase);
            }
            worst = std::max(worst, (float)std::fabs(re - p->re[z * SIDE + x]));
            worst = std::max(worst, (float)std::fabs(im - p->im[z * SIDE + x]));
        }
    CHECK(worst < 1e-4f, "the transform is off by %g", worst);
    for (float r = 0; r < 1; r += 0.013f) {
        float s, c;
        sine_cosine(r, &s, &c);
        CHECK(std::fabs(s - std::sin(r * 2 * M_PI)) < 3e-6 && std::fabs(c - std::cos(r * 2 * M_PI)) < 3e-6, "sine of %g", r);
    }
}

// Four times the standard deviation over a wide area and some time.
static float measured_height(Field &f) {
    double sum = 0, sum2 = 0;
    int n = 0;
    for (double t = 0; t < 60; t += 7.3) {
        const Moment &m = f.at(t);
        for (int i = 0; i < 6000; ++i) {
            const float y = surface_at(m, (float)(i % 80) * 23.0f, (float)(i / 80) * 27.0f).y;
            sum += y; sum2 += (double)y * y; ++n;
        }
    }
    return 4.0f * (float)std::sqrt(sum2 / n - (sum / n) * (sum / n));
}

static void check_height_and_way() {
    Field f;
    for (const SeaState &s : { storm(0.5f, 25), storm(3, 90), storm(9, 170) }) {
        f.set(s);
        const float got = measured_height(f);
        std::printf("  waves of %.1f m asked, %.2f m measured\n", s.height, got);
        CHECK(std::fabs(got / s.height - 1) < 0.15f, "asked for %g m, got %g", s.height, got);
    }
    // water rises in front of a crest that comes: speed and slope along the wind have opposite signs
    const Moment &m = f.at(10);
    double with_wind = 0;
    for (int i = 0; i < 4000; ++i) {
        const float x = (float)(i % 60) * 31.0f, z = (float)(i / 60) * 29.0f, step = 2.0f;
        const float slope = surface_at(m, x + 0.6f * step, z + 0.8f * step).y - surface_at(m, x - 0.6f * step, z - 0.8f * step).y;
        with_wind -= slope * surface_at(m, x, z).rise;
    }
    CHECK(with_wind > 0, "the waves run against the wind");
}

static void check_repeatable() {
    Field a, b;
    a.set(storm(8, 160)); b.set(storm(8, 160));
    for (double t = 0; t < 2; t += 1.0 / 60) a.at(t);
    b.at(500);
    const Moment &x = a.at(1.5), &y = b.at(1.5);
    CHECK(!std::memcmp(x.tile, y.tile, sizeof(x.tile)), "the same moment differs");
    b.set(storm(2, 60)); b.set(storm(8, 160));
    CHECK(!std::memcmp(a.at(1.5).tile, b.at(1.5).tile, sizeof(x.tile)), "a storm that came and went leaves traces");
    a.set(SeaState());
    CHECK(surface_at(a.at(3), 5, 5).y == 0, "no wind and still waves");
}

static void check_place() {
    Field f;
    f.set(storm(9, 170));
    const Moment &m = f.at(33);
    float worst = 0;
    int off = 0, all = 0;
    for (float x = 0; x < 300; x += 7.7f)
        for (float z = 0; z < 300; z += 7.1f) {
            const SurfacePoint p = surface_at(m, x, z);
            // the point found started here; where it is now must be the place asked for
            const float from_x = x - p.drift_x, from_z = z - p.drift_z;
            float now_x = from_x, now_z = from_z;
            for (int t = 0; t < TILES; ++t) {
                const float c = std::cos(TILE[t].turn), s = std::sin(TILE[t].turn), k = SIDE / TILE[t].metres;
                const float u = (c * from_x + s * from_z) * k, v = (c * from_z - s * from_x) * k;
                const int i = (int)std::floor(u), j = (int)std::floor(v);
                const float fu = u - (float)i, fv = v - (float)j;
                for (int corner = 0; corner < 4; ++corner) {
                    const int cx = (i + (corner & 1)) & (SIDE - 1), cz = (j + (corner >> 1)) & (SIDE - 1);
                    const float part = ((corner & 1) ? fu : 1 - fu) * ((corner >> 1) ? fv : 1 - fv);
                    now_x += m.tile[t].x[cz * SIDE + cx] * part;
                    now_z += m.tile[t].z[cz * SIDE + cx] * part;
                }
            }
            const float away = std::hypot(now_x - x, now_z - z);
            worst = std::max(worst, away);
            if (away > 0.1f) ++off;
            ++all;
        }
    std::printf("  place of the surface point: worst %.3f m, more than 10 cm off %.2f %%\n", worst, 100.0f * off / all);
    CHECK(off * 50 < all, "%d of %d places were not found", off, all);
}

static void check_smooth() {
    Field f;
    f.set(storm(9, 170));
    float worst = 0;
    for (int tick = 1; tick < 240; ++tick) {
        const float a = surface_at(f.at((tick - 1) / 60.0), 12, 34).y, b = surface_at(f.at(tick / 60.0), 12, 34).y;
        worst = std::max(worst, std::fabs(b - a));
    }
    CHECK(worst < 0.35f, "the surface jumped %g m in a tick", worst);
}

static void check_foam() {
    Field a, b;
    a.set(storm(9, 170)); b.set(storm(9, 170));
    Picture played, jumped;
    for (int tick = 0; tick <= 300; ++tick) played.draw(&a, tick / 60.0, (tick + 1) / 60.0, 0.0f);
    jumped.draw(&b, 5.0, 5.0 + 1 / 60.0, 0.0f);
    CHECK(!std::memcmp(played.slopes(), jumped.slopes(), sizeof(float) * TILES * CELLS * 4), "foam remembers how it was watched");
}

static void check_cost() {
    Field f;
    f.set(storm(9, 170));
    Picture p;
    p.draw(&f, 0, 1 / 60.0, 0);
    double fastest = 1e9;
    for (int round = 0; round < 12; ++round) {
        const auto start = std::chrono::steady_clock::now();
        f.at(100 + round / 60.0);
        fastest = std::min(fastest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    double drawing = 1e9;
    for (int round = 1; round < 12; ++round) {
        f.at(200 + round / 60.0); f.at(200 + (round + 1) / 60.0);
        const auto start = std::chrono::steady_clock::now();
        p.draw(&f, 200 + round / 60.0, 200 + (round + 1) / 60.0, 0.5f);
        if (round > 1) drawing = std::min(drawing, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    std::printf("  a moment %.2f ms, its picture %.2f ms\n", fastest, drawing);
    CHECK(fastest < 20, "a moment takes %g ms", fastest);
}

int main() {
    check_transform();
    check_height_and_way();
    check_repeatable();
    check_place();
    check_smooth();
    check_foam();
    check_cost();
    std::printf("sea: %d checks, %d failures\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
