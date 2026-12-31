// The solid makers: every one turns regions of a sketch into a closed body.
#ifndef DAI_CAD_BUILD_HPP
#define DAI_CAD_BUILD_HPP

#include "../sketch/sketch.hpp"
#include "body.hpp"

#include <string>

namespace daicad {

struct Build {
    SurfaceTable &table;
    double        tolerance;    /* chordal, of the working mesh */
};

/* A rounded or cut rim at one end of an extrusion. */
struct Rim {
    double size = 0;
    bool   round = false;       /* fillet, else 45 degree chamfer */
};

struct Extrusion {
    double from = 0, to = 1;    /* along the sketch normal, from < to */
    Rim    bottom, top;
    double draft = 0;           /* radians; the far end grows narrower when positive */
};

bool extrude(const Build &build, const Sketch &sketch, const Extrusion &how, Body &out, std::string *error);

/* A turn of meridian profiles (x = distance from the axis, y = height on it) around
 * the axis through `origin`, from angle `from` over `sweep` radians. */
struct Axis {
    V3 origin, direction, zero;     /* zero: unit, square to the axis, where angle 0 is */
};
bool revolve(const Build &build, const std::vector<Region> &regions, const Axis &axis, double from, double sweep,
             Body &out, std::string *error);

/* Carries the sketch's regions, drawn square to the start of the path, along it. */
bool sweep(const Build &build, const std::vector<Region> &regions, const Frame &plane, const Loop &path,
           Body &out, std::string *error);

struct Hole {
    double diameter = 0, depth = 0;
    bool   through = false;
    double tip = 0;                     /* point angle of a drill in radians, 0 = flat bottom */
    double bore = 0, bore_depth = 0;    /* counterbore */
    double sink = 0, sink_angle = 0;    /* countersink */
};

/* The tool that drills `hole` at `at`, pointing along `down`. */
bool hole_tool(const Build &build, const Hole &hole, V3 at, V3 down, Body &out, std::string *error);

/* The surface a meridian segment makes when turned around the axis. */
bool meridian_surface(const Segment &s, V3 origin, V3 axis, Surface &out, std::string *error);

}  // namespace daicad

#endif
