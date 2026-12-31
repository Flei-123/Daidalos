// The 2D shape a solid is made from: closed loops of lines and circular arcs.
// Outlines run counter clockwise and holes clockwise, so the material is always on
// the left of the way a segment is travelled.
#ifndef DAI_CAD_PROFILE_HPP
#define DAI_CAD_PROFILE_HPP

#include <string>
#include <vector>

namespace daicad {

struct P2 { double x = 0, y = 0; };
inline P2 operator+(P2 a, P2 b) { return { a.x + b.x, a.y + b.y }; }
inline P2 operator-(P2 a, P2 b) { return { a.x - b.x, a.y - b.y }; }
inline P2 operator*(P2 a, double s) { return { a.x * s, a.y * s }; }
double dot2(P2 a, P2 b);
double cross2(P2 a, P2 b);
double length2(P2 a);
P2 unit2(P2 a);

struct Segment {
    P2     a, b;
    bool   arc = false;
    P2     centre;          /* arcs only */
    double sweep = 0;       /* arcs only: radians from a to b, positive = counter clockwise */

    double radius() const;
    P2 point(double t) const;       /* t = 0 is a, t = 1 is b */
    P2 tangent(double t) const;     /* unit, in the direction of travel */
};

Segment line_segment(P2 a, P2 b);
/* The arc from a to b around `centre`; `ccw` picks the way round. */
Segment arc_segment(P2 a, P2 b, P2 centre, bool ccw);

using Loop = std::vector<Segment>;

/* One outline with the holes cut into it. */
struct Region {
    Loop              outline;
    std::vector<Loop> holes;
};

/* A full circle as two half arcs: closed surfaces are easier to exchange split. */
Loop circle_loop(P2 centre, double radius);
double signed_area(const Loop &loop);
void reverse(Loop &loop);
/* Sorts closed loops into outlines and holes by how they nest, and orients them. */
bool nest(std::vector<Loop> loops, std::vector<Region> &out, std::string *error);

/* Rounds (`fillet`) or cuts (`chamfer`) the corner where segment `at - 1` meets
 * segment `at`. Both have to be straight. */
bool round_corner(Loop &loop, size_t at, double radius, bool chamfer, std::string *error);

/* The loop moved `by` into the material, segment for segment. Arcs need tangent
 * neighbours; straight neighbours meet in a mitre. */
bool offset(const Loop &loop, double by, Loop &out, std::string *error);

}  // namespace daicad

#endif
