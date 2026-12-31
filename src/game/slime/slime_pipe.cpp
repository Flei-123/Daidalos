// A column creeping up a pipe. Two reliefs that move at different speeds, the outer one
// slower because it sticks to the glass, look like the shear in a thick liquid; where they
// swell beyond the pipe the mass is pressed flat against the glass.
#include "slime_shape.hpp"
#include "slime_sheet.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const int SIDES = 96, CAP_ROWS = 12, MOST_ROWS = 200;
const float ROW = 0.035f;                   // metres
const float TURN = 6.2831853f;
const float LAGGING = 0.45f;                // speed of what sticks to the glass, the core moves at 1
const float BUBBLE_LIFE = 7.0f;             // seconds
const float CLEAR_OF_GLASS = 0.997f;        // of the radius: touching it would flicker
const int MOST_BUBBLES = 26, MOST_STRANDS = 11;

struct Bubble {
    float angle, y, radius;
    float turn = 0;             // metres along the glass to the line it is asked for
};

// A line up the glass: what the reliefs are there, and the bubbles that reach it.
struct Line {
    float x, z;                 // of the unit circle
    SlimeNoiseUp ropes, skin, swell;
    std::vector<Bubble> bubbles;
};

class Column {
public:
    explicit Column(const SlimeSpec &spec) : s_(spec), radius_(0.5f * spec.width), top_(spec.level * spec.height) { blow_bubbles(); }

    MeshData build() const {
        MeshData out;
        if (top_ <= 0) return out;
        add_side_and_cap(&out);
        add_strands(&out);
        add_foam(&out);
        return out;
    }

private:
    // Air caught at the glass: rises a little faster than the mass, grows, and is gone at once.
    void blow_bubbles() {
        const int count = (int)(s_.bubbles * MOST_BUBBLES + 0.5f);
        for (int i = 0; i < count; ++i) {
            const float age = s_.seconds / BUBBLE_LIFE + slime_random(s_.seed, i, 1);
            const int life = (int)std::floor(age);
            const float t = age - life, size = 0.018f + 0.05f * slime_random(s_.seed, i + 100 * life, 2);
            Bubble b;
            b.angle = TURN * slime_random(s_.seed, i + 100 * life, 3);
            b.y = top_ * slime_random(s_.seed, i + 100 * life, 4) + 0.10f * t;
            b.radius = size * std::sqrt(std::min(t * 1.6f, 1.0f)) * (1 - between(0.965f, 1.0f, t));
            bubbles_.push_back(b);
        }
    }

    Line line(float angle) const {
        // around the pipe the noise closes, because it is read on a circle
        const float x = std::cos(angle), z = std::sin(angle);
        const auto noise = [&](float finer, uint32_t other) { return SlimeNoiseUp(finer * x * radius_, finer * z * radius_, s_.seed + other); };
        Line l{ x, z, noise(4.6f, 0), noise(12, 7), noise(1.7f, 13), {} };
        for (Bubble b : bubbles_) {
            const float turn = std::fabs(angle - b.angle);
            b.turn = std::min(turn, TURN - turn) * radius_;
            if (b.turn < b.radius) l.bubbles.push_back(b);
        }
        return l;
    }

    static float dent(const Line &l, float y) {
        float deepest = 0;
        for (const Bubble &b : l.bubbles) {
            const float away = (b.turn * b.turn + (b.y - y) * (b.y - y)) / (b.radius * b.radius);
            if (away < 1) deepest = std::max(deepest, 0.8f * b.radius * std::sqrt(1 - away));
        }
        return deepest;
    }

    float relief(Line &l, float y) const {
        const float longer = 0.75f - 0.45f * s_.thickness;
        const float ropes = l.ropes.at(4.6f * longer * (y - s_.travel)), skin = l.skin.at(12 * longer * (y - LAGGING * s_.travel));
        const float swell = l.swell.at(1.5f * (y - s_.travel));
        return 0.97f + (0.09f + 0.08f * s_.thickness) * ropes + 0.045f * skin + 0.10f * swell;
    }

    float radius_at(Line &l, float y) const {
        // the smooth minimum rounds the edge where the mass lets go of the glass
        const float free = relief(l, y), soft = 0.03f, h = std::max(soft - std::fabs(free - 1), 0.0f) / soft;
        const float pressed = std::min(free, 1.0f) - 0.25f * h * h * soft;
        return std::max(radius_ * CLEAR_OF_GLASS * pressed - dent(l, y), 0.3f * radius_);
    }

    // Where the mass ends upwards: tongues that stick to the glass run ahead or fall behind.
    float front(const Line &l) const {
        if (s_.level >= 1) return top_;
        const float x = l.x, z = l.z;
        const float tongues = slime_noise(1.6f * x, 1.1f * s_.travel, 1.6f * z, s_.seed + 21) +
                              0.4f * slime_noise(4.5f * x, 2.0f * s_.travel, 4.5f * z, s_.seed + 22);
        return std::max(top_ + radius_ * (0.10f + 0.16f * s_.thickness) * tongues, 0.0f);
    }

    float dome(const Line &l, float inwards) const {
        if (s_.level >= 1) return 0;        // the pipe goes on
        const float x = l.x * inwards, z = l.z * inwards;
        const float boils = slime_noise(2.2f * x, 2.2f * z, 0.35f * s_.seconds + 1.5f * s_.travel, s_.seed + 31);
        return radius_ * (0.05f + 0.14f * s_.thickness) * (1 - inwards * inwards) + 0.09f * radius_ * boils;
    }

    // `end` and `edge`: how high the mass reaches along the line, and how far out up there.
    dai_vec3 on_cap(const Line &l, float end, float edge, float t) const {
        const float inwards = std::cos(0.25f * TURN * t), bulge = s_.level < 1 ? 0.12f * radius_ * std::sin(0.25f * TURN * t) : 0;
        const float y = top_ + (end - top_) * inwards * inwards + dome(l, inwards) + bulge;
        return { l.x * edge * inwards, y, l.z * edge * inwards };
    }

    dai_vec3 on_cap(float angle, float t) const {
        Line l = line(angle);
        const float end = front(l);
        return on_cap(l, end, radius_at(l, end), t);
    }

    void add_side_and_cap(MeshData *out) const {
        const int side_rows = std::min(std::max((int)(top_ / ROW), 2), MOST_ROWS);
        Sheet sheet(SIDES, side_rows + CAP_ROWS, true);
        for (int i = 0; i < SIDES; ++i) {
            Line l = line(TURN * i / SIDES);
            const float up = front(l), edge = radius_at(l, up), end = up + dome(l, 1);
            for (int row = 0; row < side_rows; ++row) {
                const float y = end * row / side_rows, r = radius_at(l, y);
                sheet.at(i, row) = { l.x * r, y, l.z * r };
            }
            for (int row = 0; row < CAP_ROWS; ++row) sheet.at(i, side_rows + row) = on_cap(l, up, edge, (float)row / (CAP_ROWS - 1));
        }
        add_sheet(sheet, s_.travel, out);
    }

    // A thread hangs between the glass, where it was left, and the mass. The mass rises, the
    // place on the glass does not: that is why its length follows the travel alone.
    void add_strands(MeshData *out) const {
        if (s_.level >= 1) return;
        const int count = (int)(s_.strands * MOST_STRANDS + 0.5f);
        for (int i = 0; i < count; ++i) {
            const float reach = radius_ * (0.35f + 0.8f * slime_random(s_.seed, i, 41));
            const float turns = s_.travel / reach + slime_random(s_.seed, i, 42);
            const int life = (int)std::floor(turns);
            const float left = 1 - (turns - life), high = reach * left;
            const float angle = TURN * slime_random(s_.seed, i + 100 * life, 43);
            const float inwards = 0.25f + 0.5f * slime_random(s_.seed, i + 100 * life, 44), drift = angle + 0.7f * (inwards - 0.5f);
            const dai_vec3 up{ std::cos(angle) * radius_ * 0.985f, top_ + high, std::sin(angle) * radius_ * 0.985f };
            dai_vec3 down = on_cap(drift, 0.35f + 0.5f * inwards);
            down.y -= 0.02f;
            hang_thread(up, down, (0.006f + 0.010f * s_.thickness) * between(0, 0.12f, 1 - left), out);
        }
    }

    void hang_thread(dai_vec3 up, dai_vec3 down, float thick, MeshData *out) const {
        const float sag = 0.10f * std::hypot(up.x - down.x, up.z - down.z);
        add_thread([=](float t) {
            return dai_vec3{ down.x + (up.x - down.x) * t, down.y + (up.y - down.y) * t - sag * 4 * t * (1 - t),
                             down.z + (up.z - down.z) * t };
        }, [=](float t) {
            const float from_middle = std::fabs(2 * t - 1);
            return thick * (0.35f + 2.4f * from_middle * from_middle * from_middle * from_middle);
        }, s_.travel, out);
    }

    // Domes on top that swell and burst.
    void add_foam(MeshData *out) const {
        if (s_.level >= 1) return;
        const int count = (int)(s_.bubbles * 14 + 0.5f);
        for (int i = 0; i < count; ++i) {
            const float age = s_.seconds / (0.45f * BUBBLE_LIFE) + slime_random(s_.seed, i, 51);
            const int life = (int)std::floor(age);
            const float t = age - life, size = radius_ * (0.05f + 0.13f * slime_random(s_.seed, i + 100 * life, 52));
            const dai_vec3 at = on_cap(TURN * slime_random(s_.seed, i + 100 * life, 53), 0.25f + 0.7f * slime_random(s_.seed, i + 100 * life, 54));
            const float grown = size * std::sqrt(t) * (1 - between(0.95f, 1.0f, t));
            if (grown > 1e-3f) add_ball({ at.x, at.y - 0.1f * grown, at.z }, { grown, 0.8f * grown, grown }, s_.travel, out);
        }
    }

    const SlimeSpec &s_;
    const float radius_, top_;
    std::vector<Bubble> bubbles_;
};

}  // namespace

MeshData slime_in_pipe(const SlimeSpec &spec) { return Column(spec).build(); }

}  // namespace daigame
