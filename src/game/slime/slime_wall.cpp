// Slime running down a wall: a swollen edge it comes out of, runs with a heavy round front,
// and drops that part from those that have reached the bottom.
#include "slime_shape.hpp"
#include "slime_sheet.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const int RUN_ACROSS = 11, RUN_ROWS = 46, LIP_ROWS = 9;
const float RUN_APART = 0.15f;              // metres, on average
const float BEHIND_WALL = 0.004f;           // the rim of a run lies in the wall, not on it
const float GRAVITY = 9.81f;

struct Run {
    float x, width, thick, end;     // y of its front
    int number;
};

class Wetting {
public:
    explicit Wetting(const SlimeSpec &spec) : s_(spec) {}

    MeshData build() const {
        MeshData out;
        if (s_.level <= 0) return out;
        add_lip(&out);
        const int count = std::max((int)(s_.width / RUN_APART), 1);
        for (int i = 0; i < count; ++i) {
            const Run run = run_of(i, count);
            add_run(run, &out);
            if (run.end <= 0) add_drip(run, &out);
        }
        return out;
    }

private:
    // The runs set out one after the other and not at the same speed; `level` is how far
    // down the first ones have come.
    Run run_of(int i, int count) const {
        Run run;
        const float wide = slime_random(s_.seed, i, 1);
        run.number = i;
        run.x = s_.width * ((i + 0.5f + 0.7f * (slime_random(s_.seed, i, 2) - 0.5f)) / count - 0.5f);
        run.width = RUN_APART * (0.30f + 0.85f * wide * wide);
        run.thick = s_.depth * (0.35f + 0.65f * wide);
        const float share = 0.25f + 1.0f * slime_random(s_.seed, i, 3);
        run.end = std::max(s_.height * (1 - share * s_.level), 0.0f);
        return run;
    }

    // It hesitates and swerves, and always at the same places of the wall.
    float middle_of(const Run &run, float y) const {
        return run.x + 0.35f * RUN_APART * slime_noise(run.number * 7.3f, 1.9f * y, 0, s_.seed) +
               0.06f * RUN_APART * slime_noise(run.number * 3.1f, 9 * y, 5, s_.seed);
    }

    void add_run(const Run &run, MeshData *out) const {
        const float length = s_.height - run.end;
        if (length <= 0.01f) return;
        Sheet sheet(RUN_ACROSS, RUN_ROWS, false);
        const float head = std::min(0.9f * run.width, 0.5f * length);       // length of the round front
        for (int row = 0; row < RUN_ROWS; ++row) {
            // closer together at the front, which is round
            const float t = (float)row / (RUN_ROWS - 1), down = 1 - std::pow(1 - t, 1.6f);
            const float y = s_.height - length * down, to_front = y - run.end;
            const float round = std::sqrt(std::max(1 - std::pow(1 - std::min(to_front / head, 1.0f), 2.0f), 0.0f));
            const float swollen = 1 - between(0, 3.5f * head, to_front);
            // beads slide down the thread faster than its front does
            const float bead = std::max(slime_noise(run.number * 5.7f, 5 * (y + s_.travel), 3, s_.seed), 0.0f);
            const float half = 0.5f * run.width * round * (0.45f + 0.55f * swollen + 0.25f * bead);
            const float thick = run.thick * round * (0.30f + 0.70f * swollen + 0.55f * bead);
            const float x = middle_of(run, y);
            for (int i = 0; i < RUN_ACROSS; ++i) {
                const float side = 2.0f * i / (RUN_ACROSS - 1) - 1;
                sheet.at(i, row) = { x + half * side, y, thick * std::sqrt(std::max(1 - side * side, 0.0f)) - BEHIND_WALL };
            }
        }
        add_sheet(sheet, -s_.travel, out);
    }

    void add_lip(MeshData *out) const {
        const int across = std::max((int)(s_.width / 0.02f), 8);
        Sheet sheet(across, LIP_ROWS, false);
        for (int i = 0; i < across; ++i) {
            const float x = s_.width * ((float)i / (across - 1) - 0.5f), out_of_edge = 1 - std::pow(std::fabs(2 * x / s_.width), 8.0f);
            const float lobes = 0.5f + 0.5f * slime_noise(7 * x, 0.8f * s_.travel, 0, s_.seed + 3);
            const float tall = 0.03f + 0.09f * lobes * out_of_edge, thick = s_.depth * (0.4f + 0.7f * lobes) * out_of_edge;
            for (int row = 0; row < LIP_ROWS; ++row) {
                const float t = (float)row / (LIP_ROWS - 1);
                sheet.at(i, row) = { x, s_.height + 0.02f - tall * t, thick * std::sin(3.1415927f * std::pow(t, 0.7f)) - BEHIND_WALL };
            }
        }
        add_sheet(sheet, -s_.travel, out);
    }

    // It swells, pulls a thread, lets go and falls freely.
    void add_drip(const Run &run, MeshData *out) const {
        const float falls = std::sqrt(2 * s_.fall / GRAVITY), hangs = 1.2f + 2.6f * s_.thickness + 2 * slime_random(s_.seed, run.number, 11);
        const float age = std::fmod(s_.seconds + 9 * slime_random(s_.seed, run.number, 12), hangs + falls);
        const float size = 0.22f * run.width, x = middle_of(run, 0), z = 0.5f * run.thick;
        const float t = std::min(age / hangs, 1.0f), stretched = s_.thickness * 0.35f * t * t * t * t, swell = size * (0.35f + 0.65f * t);
        const float since = std::max(age - hangs, 0.0f), y = -swell - stretched - 0.5f * GRAVITY * since * since;
        add_ball({ x, y, z }, { swell, swell * (1.25f + 0.5f * std::min(since * 4, 1.0f)), swell }, -s_.travel, out);
        // what is left of the thread draws back up
        const float hangs_to = since > 0 ? -stretched * std::max(1 - 5 * since, 0.0f) : y;
        if (hangs_to > -1e-3f) return;
        const float thin = 0.5f * swell * (1 - 0.8f * t);
        add_thread([=](float s) { return dai_vec3{ x, hangs_to * (1 - s), z }; },
                   [=](float s) { return thin + (0.45f * swell - thin) * std::pow(std::fabs(2 * s - 1), 3.0f); }, -s_.travel, out);
    }

    const SlimeSpec &s_;
};

}  // namespace

MeshData slime_on_wall(const SlimeSpec &spec) { return Wetting(spec).build(); }

}  // namespace daigame
