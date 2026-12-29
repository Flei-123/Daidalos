#include "fringe.hpp"

#include "raster.hpp"
#include "sheet.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

using daimodel::V3;

namespace {

const double STRAND = 1.6;             /* pixels */
const double WIDEST = 0.6;             /* of the way to the middle */
const double SHORTEST = 0.12, TIP = 0.18;      /* of the width */

std::vector<double> metres_inside(const ObjMesh &mesh) {
    std::vector<Quad> quads;
    for (const auto &g : mesh.groups) quads.insert(quads.end(), g.second.begin(), g.second.end());
    const std::vector<V3> ends = open_ends(mesh.points, quads);
    std::vector<double> out;
    for (const V3 &p : mesh.points) {
        double nearest = 1;
        for (const V3 &e : ends) nearest = std::min(nearest, daimodel::length(daimodel::sub(p, e)));
        out.push_back(nearest);
    }
    return out;
}

double chance(uint32_t n) {
    n = (n ^ (n >> 15)) * 2246822519u;
    n = (n ^ (n >> 13)) * 3266489917u;
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0;
}

/* The share of a strand that is left that far inside the edge. */
double left_of_strand(int x, double inside) {
    const double at = x / STRAND;
    const uint32_t strand = uint32_t(at);
    const double mix = at - strand, ends = SHORTEST + (1 - SHORTEST - TIP) * (chance(strand) * (1 - mix) + chance(strand + 1) * mix);
    const double t = std::max(0.0, std::min(1.0, (inside - ends) / TIP));
    return t * t * (3 - 2 * t);
}

} // namespace

void fray(const ObjMesh &mesh, double width, Bitmap *hair) {
    const std::vector<double> metres = metres_inside(mesh);
    width = std::min(width, WIDEST * *std::max_element(metres.begin(), metres.end()));      /* a moustache is all edge */
    std::vector<double> inside;
    for (double m : metres) inside.push_back(m / width);
    each_pixel(mesh, inside, hair, [](int x, double in, uint8_t *pixel) {
        if (in < 1) pixel[3] = std::min(pixel[3], uint8_t(255 * left_of_strand(x, in)));
    });
}

} // namespace daihuman
