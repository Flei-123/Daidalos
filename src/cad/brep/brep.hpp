// What the kernel hands out: exact faces, edges and vertices, and the triangles
// that show them. Exporters and measurements read only this, so another kernel
// could take the place of the one that fills it.
#ifndef DAI_CAD_BREP_HPP
#define DAI_CAD_BREP_HPP

#include "../solid/surface.hpp"

#include <array>
#include <vector>

namespace daicad {

struct Curve {
    enum Kind { LINE, CIRCLE, ELLIPSE, SPLINE };
    Kind kind = LINE;
    /* Circle and ellipse run counter clockwise around `axis`, from `xdir`. */
    V3     centre = v3(0, 0, 0), axis = v3(0, 0, 1), xdir = v3(1, 0, 0);
    double radius = 0, minor = 0;
    /* A cubic B-spline: clamped, inner knots three times. */
    std::vector<V3>     control;
    std::vector<double> knots;
};

struct Edge {
    int   start = 0, end = 0;
    Curve curve;
};

struct EdgeUse {
    int  edge;
    bool forward;
};

struct Face {
    int  surface = 0;
    bool outward = true;                        /* the surface's normal leaves the solid */
    std::vector<std::vector<EdgeUse>> loops;    /* the outer one first, material on the left */
};

struct Shell {
    std::vector<int> faces;
    bool cavity = false;                        /* a closed hollow inside another shell */
};

struct Brep {
    std::vector<Surface> surfaces;
    std::vector<V3>      vertices;
    std::vector<Edge>    edges;
    std::vector<Face>    faces;
    std::vector<Shell>   shells;
};

struct Triangle {
    std::array<int, 3> v;
    int face;
};

struct FaceMesh {
    std::vector<V3>       points;
    std::vector<Triangle> triangles;
};

}  // namespace daicad

#endif
