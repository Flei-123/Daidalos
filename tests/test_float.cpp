// Floating on waves a test makes itself (src/game/float).
#include "float/float.hpp"

#include <cmath>
#include <cstdio>

namespace {

int checks = 0, failures = 0;

void check(bool ok, const char *what) {
    ++checks;
    if (ok) return;
    ++failures;
    std::printf("  FAIL %s\n", what);
}

// A swell running along x, as steep as about 15 degrees at its steepest.
float swell(float x, float t) { return 1.0f * std::sin(0.27f * x - 1.2f * t); }

struct Run {
    daifloat::Floating boat;
    dai_quat rotation{ 0, 0, 0, 1 };
    float most_roll = 0;
};

Run sail(float seconds) {
    const daifloat::Hull hull{ { 2, 0.5f, 3 }, 12, 4, 0.5f };
    const float dt = 1.0f / 60;
    Run run;
    for (int tick = 0; tick < (int)(seconds / dt); ++tick) {
        const float t = tick * dt;
        daifloat::advance(run.boat, hull, [t](float x, float, float *y) { *y = swell(x, t); return true; },
                          dt, &run.rotation);
        run.most_roll = std::fmax(run.most_roll, std::fabs(run.boat.roll));
    }
    return run;
}

}  // namespace

int main() {
    const Run run = sail(30);
    check(run.most_roll > 0.12f && run.most_roll < 0.35f, "the boat rolls with the swell");
    check(std::fabs(run.boat.position.y) < 1.2f, "and stays with the surface");
    const Run again = sail(30);
    check(again.boat.position.y == run.boat.position.y && again.rotation.z == run.rotation.z,
          "the same run gives the same boat");

    const daifloat::Hull hull{ { 1, 1, 1 } };
    daifloat::Floating dry;
    dry.position.y = 3;
    dai_quat rotation{};
    daifloat::advance(dry, hull, [](float, float, float *) { return false; }, 1.0f / 60, &rotation);
    check(dry.position.y == 3, "without water nothing moves");

    std::printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "ok", checks, failures);
    return failures ? 1 : 0;
}
