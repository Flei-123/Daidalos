// Where rays go. Everything here is built from +, -, *, / and sqrt alone, which
// IEEE 754 rounds the same everywhere; sin and cos of the C library do not. So a
// scene bakes to the same bits on Linux and on Windows.
#ifndef DAI_LIGHT_SAMPLING_HPP
#define DAI_LIGHT_SAMPLING_HPP

#include "../../modelling/mesh.hpp"

#include <cmath>
#include <cstdint>

namespace dailight {

using daimodel::V3;
using daimodel::add;
using daimodel::cross;
using daimodel::dot;
using daimodel::length;
using daimodel::mul;
using daimodel::sub;
using daimodel::v3;

struct Rgb {
    float r = 0, g = 0, b = 0;
    Rgb &operator+=(const Rgb &o) { r += o.r; g += o.g; b += o.b; return *this; }
};
inline Rgb operator+(Rgb a, const Rgb &b) { return a += b; }
inline Rgb operator*(const Rgb &a, const Rgb &b) { return { a.r * b.r, a.g * b.g, a.b * b.b }; }
inline Rgb operator*(const Rgb &a, float k) { return { a.r * k, a.g * k, a.b * k }; }
inline float brightness(const Rgb &c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }

inline uint32_t scramble(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ x >> 16;
}
inline double unit(uint32_t x) { return x * (1.0 / 4294967296.0); }

/* Points that fill the square evenly from the first one on (R2 sequence, M.
 * Roberts). `seed` shifts the whole pattern, so neighbours do not repeat it. */
struct Pattern {
    double shift_u, shift_v;
    explicit Pattern(uint32_t seed) : shift_u(unit(scramble(seed))), shift_v(unit(scramble(seed ^ 0x9e3779b9u))) {}
    void at(uint32_t i, double *u, double *v) const {
        const double a = shift_u + (i + 1) * 0.7548776662466927, b = shift_v + (i + 1) * 0.5698402909980532;
        *u = a - std::floor(a);
        *v = b - std::floor(b);
    }
};

/* Of an angle in turns. The series is good to 6e-8 on the quarter it is used for. */
inline void turn_sincos(double turns, double *s, double *c) {
    const double x = (turns - std::floor(turns)) * 4;
    const int quarter = (int)x & 3;
    const double a = (x - std::floor(x)) * 1.5707963267948966, q = a * a;
    const double sine = a * (1 - q / 6 * (1 - q / 20 * (1 - q / 42 * (1 - q / 72 * (1 - q / 110)))));
    const double cosine = 1 - q / 2 * (1 - q / 12 * (1 - q / 30 * (1 - q / 56 * (1 - q / 90 * (1 - q / 132)))));
    *s = quarter == 0 ? sine : quarter == 1 ? cosine : quarter == 2 ? -sine : -cosine;
    *c = quarter == 0 ? cosine : quarter == 1 ? -sine : quarter == 2 ? -cosine : sine;
}

/* Two directions across `n` (Duff et al., "Building an Orthonormal Basis"). */
struct Frame {
    V3 n, t, b;
    explicit Frame(V3 normal) : n(normal) {
        const double sign = n.z < 0 ? -1.0 : 1.0, a = -1.0 / (sign + n.z), k = n.x * n.y * a;
        t = v3(1 + sign * n.x * n.x * a, sign * k, -sign * n.x);
        b = v3(k, sign + n.y * n.y * a, -n.y);
    }
    V3 world(double x, double y, double z) const { return add(add(mul(t, x), mul(b, y)), mul(n, z)); }
};

/* Denser towards the normal, by the cosine: the mean of what such rays see is
 * the irradiance over pi. */
inline V3 cosine_direction(const Frame &f, double u, double v) {
    double s, c;
    turn_sincos(v, &s, &c);
    const double radius = std::sqrt(u);
    return f.world(radius * c, radius * s, std::sqrt(1 - u));
}

inline V3 sphere_direction(double u, double v) {
    double s, c;
    turn_sincos(v, &s, &c);
    const double z = 1 - 2 * u, radius = std::sqrt(z * z < 1 ? 1 - z * z : 0);
    return v3(radius * c, radius * s, z);
}

} // namespace dailight

#endif
