// Sound bends around edges, low notes easily and high ones hardly. How much is lost depends on how
// much longer the way around is (Maekawa): a pole costs millimetres and is not heard, a wall metres.
// The shortest way around is looked for beside the obstacle, near ones first.
#include "sound_path.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

// Source and ear usually sit inside a body of their own.
constexpr float END_MARGIN = 0.5f;
// In front of the obstacle: a ray that begins inside of it would not find it.
constexpr float BEFORE_OBSTACLE = 0.05f;
// Walls and floors answer as well, so an open way never sounds as dull as a closed one.
constexpr float MOST_AROUND = 0.7f;
constexpr float HALF_DETOUR = 0.6f;         // m, costs half of that

// Metres to the right of the straight line and up from it.
struct Around { float right, up; };
const Around WAYS[] = {
    { 0.15f, 0 }, { -0.15f, 0 }, { 0, 0.15f }, { 0, -0.15f }, { 0.35f, 0 }, { -0.35f, 0 }, { 0, 0.35f }, { 0, -0.35f },
    { 0.7f, 0 },  { -0.7f, 0 },  { 0, 0.7f },  { 0, -0.7f },  { 1.1f, 0 },  { -1.1f, 0 },  { 0, 1.2f },  { 1.5f, 0 },
    { -1.5f, 0 }, { 2, 0 },      { -2, 0 },    { 0, 2 },      { 2.5f, 0 },  { -2.5f, 0 },  { 3, 0 },     { -3, 0 },
    { 0, 3 },     { 3.5f, 0 },   { -3.5f, 0 }, { 4, 0 },      { -4, 0 },
};
const int WAY_COUNT = sizeof(WAYS) / sizeof(WAYS[0]);

dai_vec3 add(dai_vec3 a, dai_vec3 b, float share) { return { a.x + b.x * share, a.y + b.y * share, a.z + b.z * share }; }
float distance(dai_vec3 a, dai_vec3 b) { return std::hypot(std::hypot(a.x - b.x, a.y - b.y), a.z - b.z); }

void finish(SoundPath *path, float muffled) {
    path->muffled = muffled;
    path->next = 0;
}

// The straight line. True when that settles it.
bool straight(SoundPath *path, const FirstHit &first_hit) {
    const float length = distance(path->ear, path->source);
    if (length <= 2 * END_MARGIN) return true;
    const dai_vec3 to = add(path->source, path->ear, -1);
    const dai_vec3 along{ to.x / length, to.y / length, to.z / length };
    path->ear = add(path->ear, along, END_MARGIN);
    path->source = add(path->source, along, -END_MARGIN);
    const float hit = first_hit(path->ear, path->source);
    if (hit < 0) return true;
    path->corner = add(path->ear, along, std::max(0.0f, hit - BEFORE_OBSTACLE));
    const float flat = std::hypot(along.x, along.z);
    path->side = flat > 1e-3f ? dai_vec3{ -along.z / flat, 0, along.x / flat } : dai_vec3{ 1, 0, 0 };
    return false;
}

}  // namespace

float muffled_by_detour(float detour) {
    const float longer = std::max(0.0f, detour);
    return MOST_AROUND * longer / (longer + HALF_DETOUR);
}

int search_sound_path(SoundPath *path, dai_vec3 ear, dai_vec3 source, const FirstHit &first_hit, int rays) {
    int cast = 0;
    if (path->next == 0) {
        path->ear = ear;
        path->source = source;
        ++cast;
        if (straight(path, first_hit)) {
            finish(path, 0);
            return cast;
        }
        path->next = 1;
    }
    while (cast < rays) {
        if (path->next > WAY_COUNT) {
            finish(path, 1);
            return cast;
        }
        const Around &way = WAYS[path->next++ - 1];
        const dai_vec3 via = add(add(path->corner, path->side, way.right), { 0, 1, 0 }, way.up);
        ++cast;
        if (first_hit(path->ear, via) >= 0) continue;
        ++cast;
        if (first_hit(via, path->source) >= 0) continue;
        finish(path, muffled_by_detour(distance(path->ear, via) + distance(via, path->source) -
                                       distance(path->ear, path->source)));
        return cast;
    }
    return cast;
}

}  // namespace daigame
