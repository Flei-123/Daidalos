#include "slime_sheet.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const int THREAD_SIDES = 7, THREAD_ROWS = 14, BALL_SIDES = 10, BALL_ROWS = 8;
const float TURN = 6.2831853f;

dai_vec3 minus(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
dai_vec3 cross(dai_vec3 a, dai_vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
dai_vec3 unit(dai_vec3 a, dai_vec3 instead) {
    const float length = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
    return length > 1e-9f ? dai_vec3{ a.x / length, a.y / length, a.z / length } : instead;
}

dai_vec3 normal_at(const Sheet &s, int i, int row) {
    const int left = s.closed ? (i + s.across - 1) % s.across : std::max(i - 1, 0);
    const int right = s.closed ? (i + 1) % s.across : std::min(i + 1, s.across - 1);
    const dai_vec3 up = minus(s.at(i, std::min(row + 1, s.rows - 1)), s.at(i, std::max(row - 1, 0)));
    return unit(cross(up, minus(s.at(right, row), s.at(left, row))), { 0, row * 2 < s.rows ? -1.0f : 1.0f, 0 });
}

// At least twice as much each time: many small sheets follow each other, and room for
// exactly the next one would copy all of them every time.
template <class T> void make_room(std::vector<T> *of, size_t more) {
    if (of->capacity() - of->size() < more) of->reserve(std::max(of->size() + more, 2 * of->capacity()));
}

}  // namespace

void add_sheet(const Sheet &sheet, float carried, MeshData *out) {
    const uint32_t first = (uint32_t)out->vertices.size();
    const int steps = sheet.closed ? sheet.across : sheet.across - 1;
    make_room(&out->vertices, sheet.points.size());
    make_room(&out->indices, (size_t)steps * (sheet.rows - 1) * 6);
    for (int row = 0; row < sheet.rows; ++row)
        for (int i = 0; i < sheet.across; ++i) {
            dai_vertex v{};
            v.position = sheet.at(i, row);
            v.normal = normal_at(sheet, i, row);
            v.v = v.position.y - carried;       // read by shaders/include/slime.glsl
            out->vertices.push_back(v);
        }
    for (int row = 0; row + 1 < sheet.rows; ++row)
        for (int i = 0; i < steps; ++i) {
            const uint32_t a = first + row * sheet.across + i, c = first + row * sheet.across + (i + 1) % sheet.across;
            const uint32_t b = a + sheet.across, d = c + sheet.across;
            out->indices.insert(out->indices.end(), { a, b, c, c, b, d });
        }
}

void add_thread(const std::function<dai_vec3(float)> &path, const std::function<float(float)> &radius, float carried,
                MeshData *out) {
    Sheet s(THREAD_SIDES, THREAD_ROWS, true);
    for (int row = 0; row < s.rows; ++row) {
        const float t = (float)row / (s.rows - 1), step = 0.5f / s.rows, r = radius(t);
        const dai_vec3 middle = path(t), way = unit(minus(path(t + step), path(t - step)), { 0, 1, 0 });
        const dai_vec3 side = unit(cross(way, std::fabs(way.z) < 0.9f ? dai_vec3{ 0, 0, 1 } : dai_vec3{ 1, 0, 0 }), { 1, 0, 0 });
        const dai_vec3 other = cross(side, way);
        for (int i = 0; i < s.across; ++i) {
            const float x = r * std::cos(TURN * i / s.across), z = r * std::sin(TURN * i / s.across);
            s.at(i, row) = { middle.x + x * side.x + z * other.x, middle.y + x * side.y + z * other.y,
                             middle.z + x * side.z + z * other.z };
        }
    }
    add_sheet(s, carried, out);
}

void add_ball(dai_vec3 middle, dai_vec3 radii, float carried, MeshData *out) {
    Sheet s(BALL_SIDES, BALL_ROWS, true);
    for (int row = 0; row < s.rows; ++row) {
        const float up = -std::cos(0.5f * TURN * row / (s.rows - 1)), wide = std::sqrt(std::max(1 - up * up, 0.0f));
        for (int i = 0; i < s.across; ++i)
            s.at(i, row) = { middle.x + radii.x * wide * std::cos(TURN * i / s.across), middle.y + radii.y * up,
                             middle.z + radii.z * wide * std::sin(TURN * i / s.across) };
    }
    add_sheet(s, carried, out);
}

float slime_random(uint32_t seed, int which, int use) { return daiparticles::lattice((int)seed, which, use); }

static float shift_of(uint32_t seed) { return (float)(seed % 977) * 13.7f; }

float slime_noise(float x, float y, float z, uint32_t seed) {
    const float apart = shift_of(seed);
    return 2 * daiparticles::smooth_noise(x + apart, y + 0.5f * apart, z - apart) - 1;
}

SlimeNoiseUp::SlimeNoiseUp(float x, float z, uint32_t seed)
    : higher_(0.5f * shift_of(seed)), noise_(x + shift_of(seed), z - shift_of(seed)) {}

float between(float from, float to, float x) {
    const float t = std::min(std::max((x - from) / (to - from), 0.0f), 1.0f);
    return t * t * (3 - 2 * t);
}

}  // namespace daigame
