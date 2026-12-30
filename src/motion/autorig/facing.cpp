// Which way a foreign model looks and whether it stands on two legs or four.
// Files come turned by any quarter; every test here is a share of the body's own size.
#include "autorig.hpp"
#include "points.hpp"

namespace daimotion {
namespace autorig {

namespace {

struct Shape {
    std::vector<V3> points;
    Box             box;
    double          h = 0;
};

double along(const V3 &p, bool x_axis) { return x_axis ? p.x : p.z; }

/* Extent of the points below a share of the height, along one horizontal axis. */
double spread_below(const Shape &s, double share, bool x_axis) {
    double low = 1e30, high = -1e30;
    for (const V3 &p : s.points)
        if (p.y < s.box.low.y + share * s.h) {
            low = std::min(low, along(p, x_axis));
            high = std::max(high, along(p, x_axis));
        }
    return high > low ? high - low : 0;
}

double mean_between(const Shape &s, double from, double to, bool x_axis) {
    double sum = 0;
    size_t count = 0;
    for (const V3 &p : s.points)
        if (p.y >= s.box.low.y + from * s.h && p.y < s.box.low.y + to * s.h) { sum += along(p, x_axis); ++count; }
    return count ? sum / count : 0;
}

/* A biped's arms make it as wide as an animal is long, so the feet decide:
 * an animal's stand near both ends of that length, a person's near the middle. */
bool on_four_legs(const Shape &s, bool x_long) {
    const double length = along(s.box.high, x_long) - along(s.box.low, x_long);
    const double width = along(s.box.high, !x_long) - along(s.box.low, !x_long);
    const double feet = spread_below(s, 0.12, x_long);
    return length > 0.9 * s.h && length > 1.2 * width && feet > 0.42 * length && feet > spread_below(s, 0.12, !x_long);
}

/* Head and neck reach further past the feet, and higher, than a tail does. */
double head_side(const Shape &s, bool x_axis) {
    double low = 1e30, high = -1e30;
    for (const V3 &p : s.points)
        if (p.y < s.box.low.y + 0.12 * s.h) {
            low = std::min(low, along(p, x_axis));
            high = std::max(high, along(p, x_axis));
        }
    double front = 0, back = 0;
    for (const V3 &p : s.points) {
        const double rise = p.y - s.box.low.y - 0.45 * s.h;
        if (rise <= 0) continue;
        if (along(p, x_axis) > high) front += rise;
        if (along(p, x_axis) < low) back += rise;
    }
    return front >= back ? 1 : -1;
}

/* Feet point forward of the ankles above them. */
double toe_side(const Shape &s, bool x_axis) {
    return mean_between(s, 0, 0.03, x_axis) >= mean_between(s, 0.05, 0.12, x_axis) ? 1 : -1;
}

} // namespace

Stance stance_of(const TriMesh &mesh) {
    Shape s;
    s.box = box_of(mesh.pos);
    s.h = s.box.high.y - s.box.low.y;
    s.points = surface_points(mesh, std::max(s.h, 1e-9) * 0.012);
    const bool x_long = s.box.high.x - s.box.low.x > s.box.high.z - s.box.low.z;
    const Kind kind = on_four_legs(s, x_long) ? Kind::QUADRUPED : Kind::BIPED;
    /* an animal looks along its length, a person across the line of its arms */
    const bool x_forward = kind == Kind::QUADRUPED ? x_long : !x_long;
    const double side = kind == Kind::QUADRUPED ? head_side(s, x_forward) : toe_side(s, x_forward);
    const double yaw = x_forward ? 90 * side : side > 0 ? 0 : 180;
    return { kind, yaw };
}

} // namespace autorig
} // namespace daimotion
