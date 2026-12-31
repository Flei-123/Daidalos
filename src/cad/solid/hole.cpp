#include "build.hpp"

#include <algorithm>

namespace daicad {
namespace {

/* Half the cross section of the tool: x from the axis, y downwards from the face. */
bool outline(const Hole &h, std::vector<P2> &out, std::string *error) {
    const double r = h.diameter / 2;
    if (r <= 0 || h.depth <= 0) { *error = "a hole needs a diameter and a depth above 0"; return false; }
    if (h.bore > 0 && h.sink > 0) { *error = "a hole has a counterbore or a countersink, not both"; return false; }
    out = { { 0, 0 } };
    if (h.bore > 0) {
        if (h.bore <= h.diameter || h.bore_depth <= 0 || h.bore_depth >= h.depth) {
            *error = "a counterbore is wider than the hole and less deep than it";
            return false;
        }
        out.insert(out.end(), { { h.bore / 2, 0 }, { h.bore / 2, h.bore_depth }, { r, h.bore_depth } });
    } else if (h.sink > 0) {
        const double depth = (h.sink / 2 - r) / std::tan(h.sink_angle / 2);
        if (h.sink <= h.diameter || h.sink_angle <= 0 || h.sink_angle >= PI || depth >= h.depth) {
            *error = "a countersink is wider than the hole and less deep than it";
            return false;
        }
        out.insert(out.end(), { { h.sink / 2, 0 }, { r, depth } });
    } else {
        out.push_back({ r, 0 });
    }
    out.push_back({ r, h.depth });
    if (h.tip > 0 && h.tip < PI && !h.through) out.push_back({ 0, h.depth + r / std::tan(h.tip / 2) });
    else out.push_back({ 0, h.depth });
    return true;
}

}  // namespace

bool hole_tool(const Build &build, const Hole &hole, V3 at, V3 down, Body &out, std::string *error) {
    std::vector<P2> points;
    if (!outline(hole, points, error)) return false;
    Region region;
    for (size_t i = 0; i < points.size(); ++i)
        region.outline.push_back(line_segment(points[i], points[(i + 1) % points.size()]));
    const V3 axis = normalise(down);
    return revolve(build, { region }, { at, axis, reference_direction(axis) }, 0, TAU, out, error);
}

}  // namespace daicad
