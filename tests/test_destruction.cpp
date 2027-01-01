// The support solver of breakable structures without a world
// (src/game/destruction/support.hpp).
#include "support.hpp"

#include <cmath>
#include <cstdio>

using daidestruct::Frame;
using daidestruct::Piece;
using daidestruct::Rules;

static int passes = 0, failures = 0;
#define CHECK(what) do { if (what) ++passes; else { std::printf("FAIL line %d: %s\n", __LINE__, #what); ++failures; } } while (0)

namespace {

const int AROUND = 24, HIGH = 12;
const float RADIUS = 8, ROW = 2;

// A hollow round tower of panels; every other row is turned half a panel.
std::vector<Piece> tower() {
    std::vector<Piece> out;
    const float step = 6.2831853f / AROUND;
    for (int row = 0; row < HIGH; ++row)
        for (int i = 0; i < AROUND; ++i) {
            const float a = (i + (row % 2) * 0.5f) * step;
            Piece p;
            p.center = { RADIUS * std::cos(a), ROW * (row + 0.5f), RADIUS * std::sin(a) };
            p.turn = { 0, std::sin(-a / 2), 0, std::cos(-a / 2) };
            p.half = { 0.3f, ROW / 2, RADIUS * step / 2 };
            out.push_back(p);
        }
    return out;
}

// Removes what the solver names until it names nothing; returns how many pieces stay.
uint32_t settle(Frame &f, int *waves) {
    for (*waves = 0; *waves < 100; ++*waves) {
        const auto verdict = f.judge();
        if (verdict.crushed.empty() && verdict.loose.empty()) break;
        for (uint32_t i : verdict.crushed) f.remove(i);
        for (uint32_t i : verdict.loose) f.remove(i);
    }
    uint32_t left = 0;
    for (uint32_t i = 0; i < f.size(); ++i) left += f.alive(i);
    return left;
}

// Knocks out the bottom rows over a share of the circle.
uint32_t breach(float share, int rows, int *waves) {
    Frame f;
    f.build(tower(), Rules{});
    for (int row = 0; row < rows; ++row)
        for (int i = 0; i < (int)(AROUND * share); ++i) f.remove(row * AROUND + i);
    return settle(f, waves);
}

}  // namespace

int main() {
    int waves = 0;
    Frame whole;
    whole.build(tower(), Rules{});
    CHECK(whole.neighbours(AROUND + 3).size() >= 4);
    CHECK(settle(whole, &waves) == AROUND * HIGH);

    const uint32_t scratched = breach(0.1f, 2, &waves);
    CHECK(scratched > AROUND * HIGH * 0.9f);

    const uint32_t gutted = breach(0.65f, 2, &waves);
    CHECK(gutted < AROUND * HIGH / 5);

    Frame floating;
    floating.build({ Piece{ { 0, 0.5f, 0 } }, Piece{ { 0, 5, 0 } } }, Rules{});
    CHECK(floating.judge().loose.size() == 1);

    const auto groups = whole.clusters({ 0, 1, 2, 100 }, 2);
    CHECK(groups.size() == 3);
    for (const auto &g : whole.clusters({ 0, 1, 2, 3, 4, 5 }, 4)) CHECK(g.size() <= 4);

    std::printf("%d passed, %d failed (breach of 10%% leaves %u, of 65%% leaves %u)\n",
                passes, failures, scratched, gutted);
    return failures ? 1 : 0;
}
