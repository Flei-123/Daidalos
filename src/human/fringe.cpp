#include "fringe.hpp"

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

struct Corner { double x, y, inside; };

void fray_triangle(const Corner &a, const Corner &b, const Corner &c, Bitmap *hair) {
    if (std::min({ a.inside, b.inside, c.inside }) >= 1) return;
    const double area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (std::fabs(area) < 1e-9) return;
    const int x1 = std::min(hair->width - 1, int(std::max({ a.x, b.x, c.x }))), y1 = std::min(hair->height - 1, int(std::max({ a.y, b.y, c.y })));
    for (int y = std::max(0, int(std::min({ a.y, b.y, c.y }))); y <= y1; ++y)
        for (int x = std::max(0, int(std::min({ a.x, b.x, c.x }))); x <= x1; ++x) {
            const double px = x + 0.5 - a.x, py = y + 0.5 - a.y;
            const double s = (px * (c.y - a.y) - (c.x - a.x) * py) / area, t = ((b.x - a.x) * py - px * (b.y - a.y)) / area;
            if (s < 0 || t < 0 || s + t > 1) continue;
            uint8_t &alpha = hair->rgba[(size_t(y) * size_t(hair->width) + size_t(x)) * 4 + 3];
            const double inside = a.inside + s * (b.inside - a.inside) + t * (c.inside - a.inside);
            alpha = std::min(alpha, uint8_t(255 * left_of_strand(x, inside)));
        }
}

} // namespace

void fray(const ObjMesh &mesh, double width, Bitmap *hair) {
    const std::vector<double> metres = metres_inside(mesh);
    width = std::min(width, WIDEST * *std::max_element(metres.begin(), metres.end()));      /* a moustache is all edge */
    for (const auto &g : mesh.groups)
        for (const Quad &q : g.second) {
            Corner c[4];
            for (size_t k = 0; k < 4; ++k)
                c[k] = { mesh.uvs[q.uv[k]][0] * hair->width, mesh.uvs[q.uv[k]][1] * hair->height, metres[q.v[k]] / width };
            fray_triangle(c[0], c[1], c[2], hair);
            if (q.v[2] != q.v[3]) fray_triangle(c[0], c[2], c[3], hair);
        }
}

} // namespace daihuman
