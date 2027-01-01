// The spread of a ground fire without a world (src/game/wildfire/spread.hpp).
#include "spread.hpp"

#include <cstdio>

static int passes = 0, failures = 0;
#define CHECK(what) do { if (what) ++passes; else { std::printf("FAIL line %d: %s\n", __LINE__, #what); ++failures; } } while (0)

namespace {

const int SIDE = 61, MIDDLE = 30;

daifire::Grid burn(float wind_x, float seconds) {
    daifire::Rules rules;
    rules.wind_x = wind_x;
    rules.burns = 8;
    daifire::Grid grid;
    grid.make(SIDE, SIDE, 1.5f, rules);
    grid.ignite(MIDDLE, MIDDLE);
    for (float t = 0; t < seconds; t += 0.1f) grid.step(0.1f);
    return grid;
}

int reach(const daifire::Grid &grid, int step) {
    int far = 0;
    for (int x = MIDDLE; x >= 0 && x < SIDE; x += step)
        if (grid.at(x, MIDDLE) != daifire::Cell::fresh) far = (x - MIDDLE) * step;
    return far;
}

}  // namespace

int main() {
    const daifire::Grid calm = burn(0, 10), blown = burn(4, 10), out = burn(0, 300);
    CHECK(calm.burning() + calm.burnt() > 20);
    CHECK(reach(blown, 1) > reach(calm, 1));
    CHECK(reach(blown, 1) > reach(blown, -1));
    CHECK(out.burning() == 0 && out.burnt() == SIDE * SIDE);
    CHECK(burn(4, 10).burnt() == blown.burnt());
    std::printf("%d passed, %d failed (10 s: calm %d m, downwind %d m, upwind %d m)\n", passes, failures,
                (int)(reach(calm, 1) * 1.5f), (int)(reach(blown, 1) * 1.5f), (int)(reach(blown, -1) * 1.5f));
    return failures ? 1 : 0;
}
